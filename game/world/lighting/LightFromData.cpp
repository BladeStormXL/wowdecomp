#include "game/world/lighting/LightFromData.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/db2/ClientTables.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/LightState.h"
#include "engine/services/WorldFileNames.h"

// See LightFromData.h.

namespace {

constexpr float HALF_MINUTES_OF_A_DAY = 2880.0f;
/** The shadows of a set whose rows give none: the opacity most sets of the 3.3.5 bands have. */
constexpr uint8_t SHADOW_OPACITY = 0x4D;

struct Stamp {
    uint32_t paramsId;
    uint32_t time;
    const LightDataRow* row;
};

/** Every LightData row, by set then by time. */
std::vector<Stamp> s_stamps;
/** The maps that have a light whose set of clear weather, above or under water, has LightData rows, in order. */
std::vector<int32_t> s_newerMaps;
/** The model of each skybox of the newer file that was asked for, an empty text for none. */
std::unordered_map<const LightSkyboxRow*, std::string> s_models;
/** The lights the console was told are left out, in order. */
std::vector<uint32_t> s_leftOut;
/** The sets the console was told keep the light of the 3.3.5 bands, in order. */
std::vector<uint32_t> s_keptBands;

std::span<const Stamp> StampsOf(uint32_t paramsId) {
    const auto first = std::lower_bound(s_stamps.begin(), s_stamps.end(), paramsId, [](const Stamp& stamp, uint32_t id) { return stamp.paramsId < id; });
    auto last = first;

    while (last != s_stamps.end() && last->paramsId == paramsId) {
        ++last;
    }

    return std::span<const Stamp>(first, last);
}

/** A colour as three numbers from 0 to 1. */
struct Rgb {
    float r, g, b;
};

/** The tables have a colour as one number, red in its third byte. */
Rgb ColorOf(uint32_t value) {
    return { static_cast<float>((value >> 16) & 0xFF) / 255.0f, static_cast<float>((value >> 8) & 0xFF) / 255.0f, static_cast<float>(value & 0xFF) / 255.0f };
}

float Mix(float from, float to, float t) {
    return from + (to - from) * t;
}

uint8_t Byte(float value) {
    return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

CImVector Pack(uint8_t r, uint8_t g, uint8_t b) {
    return CImVector(b, g, r, 0xFF);
}

/** A colour of a column, 0x00RRGGBB, as the day and night code holds one. */
CImVector ColorOfColumn(uint32_t value) {
    return Pack(static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value));
}

/** The rows around a time, and how far the time is from the first to the second, from 0 to 1. */
struct Around {
    const LightDataRow* before;
    const LightDataRow* after;
    float t;
};

Around RowsAround(std::span<const Stamp> stamps, float time) {
    const Stamp* before = &stamps.back();
    const Stamp* after = &stamps.front();

    for (const Stamp& stamp : stamps) {
        const float stampTime = static_cast<float>(stamp.time);

        if (stampTime <= time) {
            before = &stamp;
        }

        if (stampTime > time) {
            after = &stamp;
            break;
        }
    }

    Around around = { before->row, after->row, 0.0f };

    if (before != after) {
        const float from = static_cast<float>(before->time);
        const float to = static_cast<float>(after->time);
        const float span = to > from ? to - from : to + HALF_MINUTES_OF_A_DAY - from;
        const float elapsed = time >= from ? time - from : time + HALF_MINUTES_OF_A_DAY - from;
        // Nothing keeps a file from giving a row a time past the end of the day, and the time asked is then before both.
        around.t = span > 0.0f ? std::clamp(elapsed / span, 0.0f, 1.0f) : 0.0f;
    }

    return around;
}

uint32_t MixColor(uint32_t from, uint32_t to, float t) {
    const Rgb a = ColorOf(from);
    const Rgb b = ColorOf(to);
    return static_cast<uint32_t>(Byte(Mix(a.r, b.r, t))) << 16 | static_cast<uint32_t>(Byte(Mix(a.g, b.g, t))) << 8 | Byte(Mix(a.b, b.b, t));
}

namespace Column = DayNight::LightColumn;

struct ColorColumn {
    uint32_t LightDataRow::* member;
    uint64_t bit;
};

struct NumberColumn {
    float LightDataRow::* member;
    uint64_t bit;
};

struct ListColumn {
    float (LightDataRow::* member)[4];
    uint64_t bit;
};

constexpr ColorColumn COLORS[] = {
    { &LightDataRow::direct, Column::DIRECT },
    { &LightDataRow::ambient, Column::AMBIENT },
    { &LightDataRow::skyTop, Column::SKY_TOP },
    { &LightDataRow::skyMiddle, Column::SKY_MIDDLE },
    { &LightDataRow::skyBand1, Column::SKY_BAND_1 },
    { &LightDataRow::skyBand2, Column::SKY_BAND_2 },
    { &LightDataRow::skySmog, Column::SKY_SMOG },
    { &LightDataRow::skyFog, Column::SKY_FOG },
    { &LightDataRow::sun, Column::SUN },
    { &LightDataRow::cloudSun, Column::CLOUD_SUN },
    { &LightDataRow::cloudEmissive, Column::CLOUD_EMISSIVE },
    { &LightDataRow::cloudLayer1Ambient, Column::CLOUD_LAYER_1_AMBIENT },
    { &LightDataRow::cloudLayer2Ambient, Column::CLOUD_LAYER_2_AMBIENT },
    { &LightDataRow::oceanClose, Column::OCEAN_CLOSE },
    { &LightDataRow::oceanFar, Column::OCEAN_FAR },
    { &LightDataRow::riverClose, Column::RIVER_CLOSE },
    { &LightDataRow::riverFar, Column::RIVER_FAR },
    { &LightDataRow::shadowOpacity, Column::SHADOW_OPACITY },
    { &LightDataRow::horizonAmbient, Column::HORIZON_AMBIENT },
    { &LightDataRow::groundAmbient, Column::GROUND_AMBIENT },
    { &LightDataRow::endFog, Column::END_FOG },
    { &LightDataRow::sunFog, Column::SUN_FOG },
    { &LightDataRow::fogHeightColor, Column::FOG_HEIGHT_COLOR },
    { &LightDataRow::endFogHeightColor, Column::END_FOG_HEIGHT_COLOR },
};

constexpr NumberColumn NUMBERS[] = {
    { &LightDataRow::fogEnd, Column::FOG_END },
    { &LightDataRow::fogScaler, Column::FOG_SCALER },
    { &LightDataRow::fogDensity, Column::FOG_DENSITY },
    { &LightDataRow::fogHeight, Column::FOG_HEIGHT },
    { &LightDataRow::fogHeightScaler, Column::FOG_HEIGHT_SCALER },
    { &LightDataRow::fogHeightDensity, Column::FOG_HEIGHT_DENSITY },
    { &LightDataRow::fogZScalar, Column::FOG_Z_SCALAR },
    { &LightDataRow::mainFogStartDist, Column::MAIN_FOG_START_DIST },
    { &LightDataRow::mainFogEndDist, Column::MAIN_FOG_END_DIST },
    { &LightDataRow::sunFogAngle, Column::SUN_FOG_ANGLE },
    { &LightDataRow::cloudDensity, Column::CLOUD_DENSITY },
    { &LightDataRow::endFogDistance, Column::END_FOG_DISTANCE },
    { &LightDataRow::fogStartOffset, Column::FOG_START_OFFSET },
    { &LightDataRow::sunFogStrength, Column::SUN_FOG_STRENGTH },
};

constexpr ListColumn LISTS[] = {
    { &LightDataRow::fogHeightCoefficients, Column::FOG_HEIGHT_COEFFICIENTS },
    { &LightDataRow::mainFogCoefficients, Column::MAIN_FOG_COEFFICIENTS },
    { &LightDataRow::heightDensityFogCoefficients, Column::HEIGHT_DENSITY_FOG_COEFFICIENTS },
};

/** The files of a row: they do not mix. */
constexpr ColorColumn FILES[] = {
    { &LightDataRow::colorGradingFile, Column::COLOR_GRADING_FILE },
    { &LightDataRow::darkerColorGradingFile, Column::DARKER_COLOR_GRADING_FILE },
};

constexpr uint32_t COLOR_PARTS = 0x00FFFFFF;

/** The columns that are held at the value of one row when the other has 0. */
constexpr uint64_t NOT_MIXED_WITH_ZERO = Column::ZERO_IS_NOT_GIVEN | Column::ZERO_IS_NO_SHAPE;

/** The columns of LightData at a time, and which of them the rows give: see LightCover. */
struct Mixed {
    LightDataRow row;
    uint64_t given = 0;
};

/** What four zeros stand for in the coefficients by height: the straight line over the band of the scaler. */
constexpr float STRAIGHT_LINE[4] = { 0.0f, 1.0f, 0.0f, 0.0f };

/** Whether a list of coefficients makes a curve: four zeros make none. */
bool HasCurve(const float (&list)[4]) {
    return std::any_of(std::begin(list), std::end(list), [](float number) { return number != 0.0f; });
}

/**
 * A column where 0 says "not given" is mixed only when both rows give it. When one row leaves it out the value is
 * that of the other row, for the whole of the time between the two: a colour never fades to a black that no row
 * means, and a distance never shrinks to nothing. The numbers that make a shape together are held together, so the
 * shape stays one that a row has: the height with its scaler, and the four of a list. The coefficients by height are
 * mixed all the same, a row without them having the straight line. The density by height is mixed with a 0 as well,
 * so that fog fades towards a row that has none.
 */
Mixed MixRows(const Around& rows, float time) {
    const LightDataRow& before = *rows.before;
    const LightDataRow& after = *rows.after;
    // The columns nothing names yet do not mix: those of the nearer row.
    const bool beforeIsNearer = rows.t < 0.5f;
    Mixed mixed;
    mixed.row = beforeIsNearer ? before : after;
    mixed.row.id = before.id;
    mixed.row.paramsId = before.paramsId;
    mixed.row.time = static_cast<uint32_t>(time);

    for (const ColorColumn& column : COLORS) {
        const uint32_t from = before.*column.member;
        const uint32_t to = after.*column.member;
        const bool hasFrom = (from & COLOR_PARTS) != 0, hasTo = (to & COLOR_PARTS) != 0;
        mixed.given |= hasFrom || hasTo ? column.bit : 0;
        mixed.row.*column.member = (column.bit & NOT_MIXED_WITH_ZERO) && hasFrom != hasTo ? (hasFrom ? from : to) : MixColor(from, to, rows.t);
    }

    for (const NumberColumn& column : NUMBERS) {
        const float from = before.*column.member;
        const float to = after.*column.member;
        const bool hasFrom = from != 0.0f, hasTo = to != 0.0f;
        mixed.given |= hasFrom || hasTo ? column.bit : 0;
        mixed.row.*column.member = (column.bit & NOT_MIXED_WITH_ZERO) && hasFrom != hasTo ? (hasFrom ? from : to) : Mix(from, to, rows.t);
    }

    // The scaler was held above; its height is that of the same row, a 0 too.
    if ((before.fogHeightScaler != 0.0f) != (after.fogHeightScaler != 0.0f)) {
        mixed.row.fogHeight = before.fogHeightScaler != 0.0f ? before.fogHeight : after.fogHeight;
    }

    for (const ListColumn& column : LISTS) {
        const bool hasFrom = HasCurve(before.*column.member), hasTo = HasCurve(after.*column.member);
        mixed.given |= hasFrom || hasTo ? column.bit : 0;
        const bool line = column.bit == Column::FOG_HEIGHT_COEFFICIENTS && hasFrom != hasTo;

        for (uint32_t i = 0; i < 4; i++) {
            const float from = line && !hasFrom ? STRAIGHT_LINE[i] : (before.*column.member)[i];
            const float to = line && !hasTo ? STRAIGHT_LINE[i] : (after.*column.member)[i];
            (mixed.row.*column.member)[i] = (column.bit & NOT_MIXED_WITH_ZERO) && hasFrom != hasTo ? (hasFrom ? from : to) : Mix(from, to, rows.t);
        }
    }

    for (const ColorColumn& column : FILES) {
        const uint32_t nearer = (beforeIsNearer ? before : after).*column.member;
        const uint32_t other = (beforeIsNearer ? after : before).*column.member;
        mixed.given |= nearer || other ? column.bit : 0;
        mixed.row.*column.member = nearer ? nearer : other;
    }

    return mixed;
}

/** Whether a set has what a light is worked out from: LightData rows, or bands for a row of the 3.3.5 file. */
bool HasColors(const LightParamsRow& params) {
    if (g_lightParamsTable.KindOf(params) == Formats::SourceKind::Modern) {
        return !StampsOf(params.id).empty();
    }

    // The bands of a set are rows of two tables, at ids made of the id of the set: the first of each is enough to tell.
    return g_lightIntBandDB.RecordExists(static_cast<int32_t>(18 * params.id - 17)) && g_lightFloatBandDB.RecordExists(static_cast<int32_t>(6 * params.id - 5));
}

CImVector Scaled(CImVector color, float scale) {
    return Pack(Byte(color.r * scale / 255.0f), Byte(color.g * scale / 255.0f), Byte(color.b * scale / 255.0f));
}

/** The colour with its strongest part at 255. */
CImVector Peak(CImVector color) {
    const uint8_t top = std::max({ color.r, color.g, color.b });
    return top ? Scaled(color, 255.0f / top) : color;
}

uint32_t ColumnOf(CImVector color) {
    return static_cast<uint32_t>(color.r) << 16 | static_cast<uint32_t>(color.g) << 8 | color.b;
}

/**
 * A row with a value in every column this client draws with. What the row leaves at 0 for newer ways of drawing is
 * worked out from its other columns. Two rows are filled before they are mixed, so the light passes from one to the
 * other without a jump, whichever of them leaves a column out.
 */
LightDataRow Filled(const LightDataRow& row) {
    LightDataRow full = row;
    const auto black = [](uint32_t color) { return (color & COLOR_PARTS) == 0; };
    const CImVector direct = ColorOfColumn(row.direct);
    const CImVector fog = ColorOfColumn(row.skyFog);

    // A row that gives no ambient for the horizon or the ground means the ambient itself.
    full.horizonAmbient = black(row.horizonAmbient) ? row.ambient : row.horizonAmbient;
    full.groundAmbient = black(row.groundAmbient) ? row.ambient : row.groundAmbient;

    // The sky: a row leaves the colours of the dome at 0 where a skybox or the fog is to show. The dome of this client
    // is drawn all the same: it then takes the colour of the fog, so the horizon meets the fog without a seam, or the
    // ambient when the fog is black too.
    for (const auto member : { &LightDataRow::skyTop, &LightDataRow::skyMiddle, &LightDataRow::skyBand1, &LightDataRow::skyBand2, &LightDataRow::skySmog }) {
        if (black(row.*member)) {
            full.*member = black(row.skyFog) ? row.ambient : row.skyFog;
        }
    }

    // The shadows: the red of the colour is their opacity. Many rows have 0 there and still cast shadows at full
    // strength in the client they are made for: 0 is not "no shadow", and what the column means there is not known.
    // Such a row gets the opacity of the 3.3.5 bands.
    if (!ColorOfColumn(row.shadowOpacity).r) {
        full.shadowOpacity = ColumnOf(Pack(SHADOW_OPACITY, SHADOW_OPACITY, SHADOW_OPACITY));
    }

    // The sun and the clouds: a row leaves them at 0 when its sun is in the skybox. The sun then has the colour of the
    // light it casts, at full strength, and the lit side of a cloud the light itself. The shades of the clouds keep
    // their values: 0 is common in the 3.3.5 bands as well.
    if (black(row.sun)) {
        full.sun = ColumnOf(Peak(direct));
    }

    if (black(row.cloudSun)) {
        full.cloudSun = row.direct;
    }

    // The water: a colour at 0 would draw black water. The far colour then follows the fog, the near one is darker.
    for (const auto member : { &LightDataRow::oceanClose, &LightDataRow::riverClose }) {
        if (black(row.*member)) {
            full.*member = ColumnOf(Scaled(fog, 0.6f));
        }
    }

    for (const auto member : { &LightDataRow::oceanFar, &LightDataRow::riverFar }) {
        if (black(row.*member)) {
            full.*member = row.skyFog;
        }
    }

    return full;
}

/** The fog a row gives. */
DayNight::GivenFog GivenFogOf(const LightDataRow& row) {
    const float end = row.fogEnd > 0.0f ? row.fogEnd : std::max(row.mainFogEndDist, 0.0f);
    return { end, end > 0.0f ? row.fogScaler : 0.0f, std::max(row.fogDensity, 0.0f), end > 0.0f ? 1.0f : 0.0f };
}

/** The three numbers the programs of this client draw a fog with: see FogCurve. */
struct DrawnFog {
    float end;
    float startFraction;
    float rate;
};

/**
 * The fog of a row in the shape of the fog mode. The density is the fog of a row, and its end only an outer cut: a row
 * with a density starts at the eye and thickens by it, and its end is not drawn. A row without one has a fog like that
 * of the 3.3.5 bands. Two rows take their shape before they are mixed, so a density one of them leaves out does not
 * make the fog jump.
 */
DrawnFog DrawnFogOf(const LightDataRow& row) {
    const bool curve = DayNight::GetFogMode() == 1;
    const float farClip = DayNight::GetInfo()->farClip;

    if (row.fogDensity > 0.0f) {
        // (1 - d / far)^(k * far) is e^(-k * d) near the eye. A straight line can only have as much fog in all.
        return curve ? DrawnFog{ farClip, 0.0f, row.fogDensity / 1000.0f * farClip } : DrawnFog{ std::max(2000.0f / row.fogDensity, 10.0f), 0.0f, 1.0f };
    }

    const DayNight::GivenFog given = GivenFogOf(row);
    const float end = given.end > 0.0f ? std::max(given.end, 10.0f) : 1500.0f;
    const float startFraction = given.startFraction > 0.0f && given.startFraction < 0.999f ? given.startFraction : 0.2f;

    if (curve && end >= 27.777779f) {
        return { farClip, startFraction, DayNight::CalcFogRate(startFraction * end, end) };
    }

    return { end, startFraction, 1.0f };
}

bool IsModelPath(const char* name) {
    const size_t length = strlen(name);
    return length > 3 && (!SStrCmpI(name + length - 3, ".m2", 3) || (length > 4 && (!SStrCmpI(name + length - 4, ".mdx", 4) || !SStrCmpI(name + length - 4, ".mdl", 4))));
}

bool Exists(const char* path) {
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(path, &file)) {
        return false;
    }

    SFileCloseFile(file);
    return true;
}

} // namespace

void DayNight::IndexLightData() {
    s_stamps.clear();
    s_newerMaps.clear();
    s_models.clear();
    s_leftOut.clear();
    s_keptBands.clear();

    for (const LightDataRow& row : g_lightDataTable.Rows()) {
        // The time is in the low half of its field; the files have one more bit set above it on every row.
        s_stamps.push_back({ row.paramsId, row.time & 0xFFFF, &row });
    }

    std::stable_sort(s_stamps.begin(), s_stamps.end(), [](const Stamp& a, const Stamp& b) { return a.paramsId != b.paramsId ? a.paramsId < b.paramsId : a.time < b.time; });

    for (const LightRow& row : g_lightTable.Rows()) {
        for (const uint32_t set : { 0u, 1u }) {
            const LightParamsRow* params = ParamsOfLight(row, set);

            if (params && g_lightParamsTable.KindOf(*params) == Formats::SourceKind::Modern) {
                s_newerMaps.push_back(row.map);
                break;
            }
        }
    }

    std::sort(s_newerMaps.begin(), s_newerMaps.end());
    s_newerMaps.erase(std::unique(s_newerMaps.begin(), s_newerMaps.end()), s_newerMaps.end());
}

bool DayNight::MapHasNewerLights(int32_t map) {
    return std::binary_search(s_newerMaps.begin(), s_newerMaps.end(), map);
}

const LightParamsRow* DayNight::ParamsOfLight(const LightRow& light, uint32_t set) {
    const uint32_t id = light.params[set];

    return id ? ParamsOfId(id) : nullptr;
}

const LightParamsRow* DayNight::ParamsOfId(uint32_t id) {
    const LightParamsRow* params = g_lightParamsTable.Find(id);

    if (!params || HasColors(*params)) {
        return params;
    }

    // A row of the newer file without a LightData row has no light of its own: the row the 3.3.5 file has for the
    // id, and its bands, stay the light.
    const LightParamsRow* older = g_lightParamsTable.FindOf(Formats::SourceKind::Stock, id);

    if (!older || older == params || !HasColors(*older)) {
        return nullptr;
    }

    const auto at = std::lower_bound(s_keptBands.begin(), s_keptBands.end(), id);

    if (at == s_keptBands.end() || *at != id) {
        s_keptBands.insert(at, id);
        ConsoleWriteA("Set of light %u: its row of the newer table has no LightData row, the bands of the 3.3.5 tables stay its light", WARNING_COLOR, id);
    }

    return older;
}

DayNight::LightSets DayNight::SetsOfLight(const LightRow& light, bool underWater) {
    LightSets sets;
    sets.clear = underWater ? ParamsOfLight(light, 1) : nullptr;

    if (!sets.clear) {
        sets.clear = ParamsOfLight(light, 0);
    }

    if (!sets.clear) {
        const auto at = std::lower_bound(s_leftOut.begin(), s_leftOut.end(), light.id);

        if (at == s_leftOut.end() || *at != light.id) {
            s_leftOut.insert(at, light.id);
            ConsoleWriteA("Light %u of map %d is left out: its set of light %u is not in the tables, or has no colours", WARNING_COLOR, light.id, light.map, light.params[0]);
        }

        return sets;
    }

    sets.storm = ParamsOfLight(light, underWater ? 3 : 2);
    return sets;
}

const LightSkyboxRow* DayNight::SkyboxOfParams(const LightParamsRow& params) {
    if (!params.lightSkyboxId) {
        return nullptr;
    }

    // The row of the same kind of file as the set first: a set of the 3.3.5 file names its skybox by a path.
    if (const LightSkyboxRow* skybox = g_lightSkyboxTable.FindOf(g_lightParamsTable.KindOf(params), params.lightSkyboxId)) {
        return skybox;
    }

    return g_lightSkyboxTable.Find(params.lightSkyboxId);
}

void DayNight::SkyboxModel(const LightSkyboxRow& skybox, char* out, size_t outSize) {
    out[0] = '\0';

    if (g_lightSkyboxTable.KindOf(skybox) == Formats::SourceKind::Stock) {
        SStrCopy(out, skybox.name, outSize);
        return;
    }

    // The sky asks on every frame: the archives are searched once for a row.
    const auto known = s_models.find(&skybox);

    if (known != s_models.end()) {
        SStrCopy(out, known->second.c_str(), outSize);
        return;
    }

    char path[MAX_PATH] = "";

    if (!(skybox.model && WorldFileNames::Find(skybox.model, "m2", path, sizeof(path)) && Exists(path))) {
        path[0] = '\0';

        if (IsModelPath(skybox.name) && Exists(skybox.name)) {
            SStrCopy(path, skybox.name, sizeof(path));
        }
    }

    s_models.emplace(&skybox, path);
    SStrCopy(out, path, outSize);
}

uint64_t DayNight::GivenColumns(const LightDataRow& row) {
    return MixRows({ &row, &row, 0.0f }, static_cast<float>(row.time & 0xFFFF)).given;
}

LightDataRow DayNight::ColumnsBetween(const LightDataRow& before, const LightDataRow& after, float t, uint64_t& given) {
    const Mixed mixed = MixRows({ &before, &after, t }, static_cast<float>(before.time & 0xFFFF));
    given = mixed.given;
    return mixed.row;
}

uint32_t DayNight::LightCoversAt(const C3Vector& place, int32_t time, bool underWater, LightCover* out, uint32_t max) {
    const float now = std::fmod(std::max(static_cast<float>(time), 0.0f), HALF_MINUTES_OF_A_DAY);
    uint32_t count = 0;
    const auto fill = [&](LightCover& cover, const LightRow& light, const LightParamsRow& params, float weight) {
        cover = LightCover();
        cover.light = &light;
        cover.weight = weight;
        cover.params = &params;
        cover.skybox = SkyboxOfParams(params);
        const std::span<const Stamp> stamps = g_lightParamsTable.KindOf(params) == Formats::SourceKind::Modern ? StampsOf(params.id) : std::span<const Stamp>();

        if (!stamps.empty()) {
            const Around rows = RowsAround(stamps, now);
            const Mixed mixed = MixRows(rows, now);
            cover.hasData = true;
            cover.before = rows.before;
            cover.after = rows.after;
            cover.t = rows.t;
            cover.data = mixed.row;
            cover.given = mixed.given;
        }
    };

    if (max == 0 || DayNight::g_areaLights.m_count == 0) {
        return 0;
    }

    // The spheres, the one that covers the place most first; one place is kept for the light of the whole map.
    const uint32_t room = max - 1;

    for (uint32_t i = 1; i < DayNight::g_areaLights.m_count; i++) {
        const LightRow* light = DayNight::g_areaLights.m_data[i].m_rec;

        // A sphere of less than three yards is a zone light: the blend takes it from the ground of the map, not from here.
        if (!MapHasNewerLights(light->map) || light->falloffEnd < 3.0f) {
            continue;
        }

        const float dx = place.x - light->position[0], dy = place.y - light->position[1], dz = place.z - light->position[2];
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        float weight = 0.0f;

        if (distance <= light->falloffStart) {
            weight = 1.0f;
        } else if (distance < light->falloffEnd) {
            weight = 1.0f - (distance - light->falloffStart) / (light->falloffEnd - light->falloffStart);
        }

        if (weight <= 0.0f) {
            continue;
        }

        // The same sets as the blend: a light the blend leaves out covers nothing.
        const LightSets sets = SetsOfLight(*light, underWater);

        if (!sets.clear) {
            continue;
        }

        uint32_t at = count;

        while (at > 0 && out[at - 1].weight < weight) {
            at--;
        }

        if (at >= room) {
            continue;
        }

        for (uint32_t move = std::min(count, room - 1); move > at; move--) {
            out[move] = out[move - 1];
        }

        fill(out[at], *light, *sets.clear, weight);
        count = std::min(count + 1, room);
    }

    const LightRow* whole = DayNight::g_areaLights.m_data[0].m_rec;

    // The light of the whole map when it is one of the map itself: light 1 stands in on a map that has none.
    if (whole && whole->map == DayNight::s_mapId && MapHasNewerLights(whole->map)) {
        const LightSets sets = SetsOfLight(*whole, underWater);

        if (sets.clear) {
            fill(out[count++], *whole, *sets.clear, 1.0f);
        }
    }

    return count;
}

bool DayNight::LoadLightData(int32_t time, CurrentLight* light, const LightParamsRow* params) {
    if (g_lightParamsTable.KindOf(*params) != Formats::SourceKind::Modern) {
        return false;
    }

    const std::span<const Stamp> stamps = StampsOf(params->id);

    if (stamps.empty()) {
        return false;
    }

    const Around rows = RowsAround(stamps, std::fmod(std::max(static_cast<float>(time), 0.0f), HALF_MINUTES_OF_A_DAY));
    const LightDataRow before = Filled(*rows.before);
    const LightDataRow after = Filled(*rows.after);
    const auto color = [&](uint32_t LightDataRow::* member) { return ColorOfColumn(MixColor(before.*member, after.*member, rows.t)); };
    const auto number = [&](float LightDataRow::* member) { return Mix(before.*member, after.*member, rows.t); };

    light->diffuse = color(&LightDataRow::direct);
    light->ambient = color(&LightDataRow::ambient);
    light->horizonAmbient = color(&LightDataRow::horizonAmbient);
    light->groundAmbient = color(&LightDataRow::groundAmbient);
    light->skyColors[0] = color(&LightDataRow::skyTop);
    light->skyColors[1] = color(&LightDataRow::skyMiddle);
    light->skyColors[2] = color(&LightDataRow::skyBand1);
    light->skyColors[3] = color(&LightDataRow::skyBand2);
    light->skyColors[4] = color(&LightDataRow::skySmog);
    light->skyColors[5] = color(&LightDataRow::skyFog);

    const uint8_t opacity = color(&LightDataRow::shadowOpacity).r;
    light->ShadowOpacity = Pack(opacity, opacity, opacity);

    light->sunCloudColors[0] = color(&LightDataRow::sun);
    light->givenSun = ColorOfColumn(MixColor(rows.before->sun, rows.after->sun, rows.t));
    light->sunCloudColors[1] = color(&LightDataRow::cloudSun);
    light->sunCloudColors[2] = color(&LightDataRow::cloudEmissive);
    light->sunCloudColors[3] = color(&LightDataRow::cloudLayer1Ambient);
    light->sunCloudColors[4] = color(&LightDataRow::cloudLayer2Ambient);
    light->waterColors[0] = color(&LightDataRow::oceanClose);
    light->waterColors[1] = color(&LightDataRow::oceanFar);
    light->waterColors[2] = color(&LightDataRow::riverClose);
    light->waterColors[3] = color(&LightDataRow::riverFar);

    const DrawnFog fogBefore = DrawnFogOf(*rows.before);
    const DrawnFog fogAfter = DrawnFogOf(*rows.after);
    light->FogEnd = Mix(fogBefore.end, fogAfter.end, rows.t);
    light->fogStartMul = Mix(fogBefore.startFraction, fogAfter.startFraction, rows.t);
    light->fogRate = Mix(fogBefore.rate, fogAfter.rate, rows.t);
    light->givenFog = GivenFogOf(*rows.before);
    light->givenFog.BlendTowards(GivenFogOf(*rows.after), rows.t);
    light->floatBand2 = 1.0f;
    light->cloudDensity = number(&LightDataRow::cloudDensity);
    light->floatBand4 = 0.95f;
    light->floatBand5 = 1.0f;
    light->highlightSky = static_cast<float>(params->highlightSky);
    light->glow = params->glow;
    light->waterShallowAlpha = params->waterShallowAlpha;
    light->waterDeepAlpha = params->waterDeepAlpha;
    light->oceanShallowAlpha = params->oceanShallowAlpha;
    light->oceanDeepAlpha = params->oceanDeepAlpha;

    const LightSkyboxRow* skybox = SkyboxOfParams(*params);
    light->skyboxes[0].m_row = skybox;
    light->skyboxes[0].m_id = skybox ? skybox->id : 0;
    light->skyboxes[0].m_weight = 1.0f;
    // The clouds of a newer row are those of its skybox: this client has no row of its own for the id.
    light->cloudTypeId = 0;
    light->cloudWeight = 1.0f;
    return true;
}
