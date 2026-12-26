#include "tools/render-bench/Light.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "engine/math/cmath.h"
#include "engine/storm/storm.h"
#include "game/data/db2/ClientTables.h"
#include "game/data/db2/TableRules.h"
#include "game/data/dbc/DBClient.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/LightFromData.h"
#include "game/world/lighting/LightState.h"

// See Light.h: the light of the frame at every light of a map, read from the state the world publishes.

namespace {

namespace Column = DayNight::LightColumn;

constexpr const char* COLUMN_NAMES[] = {
    "DirectColor", "AmbientColor", "SkyTopColor", "SkyMiddleColor", "SkyBand1Color", "SkyBand2Color", "SkySmogColor", "SkyFogColor", "SunColor", "CloudSunColor", "CloudEmissiveColor",
    "CloudLayer1AmbientColor", "CloudLayer2AmbientColor", "OceanCloseColor", "OceanFarColor", "RiverCloseColor", "RiverFarColor", "ShadowOpacity", "HorizonAmbientColor", "GroundAmbientColor",
    "EndFogColor", "SunFogColor", "FogHeightColor", "EndFogHeightColor", "FogEnd", "FogScaler", "FogDensity", "FogHeight", "FogHeightScaler", "FogHeightDensity", "FogZScalar", "MainFogStartDist",
    "MainFogEndDist", "SunFogAngle", "CloudDensity", "EndFogColorDistance", "FogStartOffset", "SunFogStrength", "FogHeightCoefficients", "MainFogCoefficients", "HeightDensityFogCoefficients",
    "ColorGradingFileDataID", "DarkerColorGradingFileDataID",
};

/** The colour columns of a cover a 0 says "not given" in, with their bits. */
constexpr struct {
    uint32_t LightDataRow::* member;
    uint64_t bit;
} NOT_GIVEN_COLORS[] = {
    { &LightDataRow::skyTop, Column::SKY_TOP },
    { &LightDataRow::sun, Column::SUN },
    { &LightDataRow::oceanClose, Column::OCEAN_CLOSE },
    { &LightDataRow::shadowOpacity, Column::SHADOW_OPACITY },
    { &LightDataRow::horizonAmbient, Column::HORIZON_AMBIENT },
    { &LightDataRow::groundAmbient, Column::GROUND_AMBIENT },
    { &LightDataRow::endFog, Column::END_FOG },
    { &LightDataRow::fogHeightColor, Column::FOG_HEIGHT_COLOR },
    { &LightDataRow::endFogHeightColor, Column::END_FOG_HEIGHT_COLOR },
};

uint32_t Bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

uint32_t Hex(const C3Vector& color) {
    const auto byte = [](float value) { return static_cast<uint32_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
    return byte(color.x) << 16 | byte(color.y) << 8 | byte(color.z);
}

bool SameColor(const C3Vector& state, CImVector band) {
    return state.x == band.r * (1.0f / 255.0f) && state.y == band.g * (1.0f / 255.0f) && state.z == band.b * (1.0f / 255.0f);
}

bool Usable(const C3Vector& color) {
    return std::isfinite(color.x) && std::isfinite(color.y) && std::isfinite(color.z) && color.x >= 0.0f && color.x <= 1.0f && color.y >= 0.0f && color.y <= 1.0f && color.z >= 0.0f && color.z <= 1.0f;
}

int32_t MapOf(const char* name) {
    if (name[0] && strspn(name, "0123456789") == strlen(name)) {
        return atoi(name);
    }

    for (int32_t i = 0; i < g_mapDB.GetNumRecords(); i++) {
        const MapRec* map = g_mapDB.GetRecordByIndex(i);

        if (!SStrCmpI(map->m_Directory, name, STORM_MAX_STR)) {
            return map->m_ID;
        }
    }

    return -1;
}

/**
 * Loads a table again as if its newer file were not in the archives, or were of a layout its reader was not written
 * for. The 3.3.5 file of the table is read as before.
 */
template <class Row>
void LoadWithout(Formats::Table<Row>& table, bool refused, FILE* file, const Formats::TableRule<Row>& rule = {}) {
    std::vector<Formats::TableSource> sources = ClientTables::ReadSources(Row::LAYOUT.name, Formats::ReadsStock<Row>, ClientTables::Locale());
    std::vector<Formats::TableSource> kept;

    for (Formats::TableSource& source : sources) {
        const bool newer = source.file.size() > 4 && !SStrCmpI(source.file.c_str() + source.file.size() - 4, ".db2", 4);

        if (newer && !refused) {
            continue;
        }

        if (newer) {
            // The number of the layout: after the magic, the version and the text of a WDC5 file, the sixth number.
            const size_t at = source.bytes.size() >= 4 && !memcmp(source.bytes.data(), "WDC5", 4) ? 156 : 24;

            if (source.bytes.size() >= at + 4) {
                source.bytes[at] ^= std::byte{ 0xFF };
            }
        }

        kept.push_back(std::move(source));
    }

    std::vector<Formats::ReadReport> reports;
    table = Formats::Table<Row>();

    if (!kept.empty()) {
        table.Load(std::move(kept), rule, reports);
    }

    fprintf(file, "%s: loaded again %s its newer file: %u rows\n", Row::LAYOUT.name, refused ? "with a wrong layout number in" : "without", static_cast<uint32_t>(table.Rows().size()));

    for (const Formats::ReadReport& report : reports) {
        fprintf(file, "  refused: %s\n", report.Text().c_str());
    }
}

/** The sets whose rows mix a 0 that says "not given" with a value, from one time of the day to the next. */
void CountMixedSets(FILE* file, int32_t map) {
    std::map<uint32_t, std::vector<const LightDataRow*>> sets;

    for (const LightDataRow& row : g_lightDataTable.Rows()) {
        sets[row.paramsId].push_back(&row);
    }

    std::vector<uint32_t> ofMap;

    for (const LightRow& light : g_lightTable.Rows()) {
        if (light.map == map) {
            ofMap.insert(ofMap.end(), std::begin(light.params), std::end(light.params));
        }
    }

    uint32_t mixed = 0, mixedOfMap = 0, withSeveral = 0, pairs = 0, mixedPairs = 0;
    uint32_t byColumn[std::size(COLUMN_NAMES)] = {};

    for (auto& [id, rows] : sets) {
        std::stable_sort(rows.begin(), rows.end(), [](const LightDataRow* a, const LightDataRow* b) { return (a->time & 0xFFFF) < (b->time & 0xFFFF); });

        if (rows.size() < 2) {
            continue;
        }

        withSeveral++;
        uint64_t columns = 0;

        // Each row with the next, the last with the first: the day goes round.
        for (size_t i = 0; i < rows.size(); i++) {
            const uint64_t differ = (DayNight::GivenColumns(*rows[i]) ^ DayNight::GivenColumns(*rows[(i + 1) % rows.size()])) & Column::ZERO_IS_NOT_GIVEN;
            pairs++;
            mixedPairs += differ != 0;
            columns |= differ;
        }

        if (!columns) {
            continue;
        }

        mixed++;
        mixedOfMap += std::find(ofMap.begin(), ofMap.end(), id) != ofMap.end();

        for (size_t bit = 0; bit < std::size(COLUMN_NAMES); bit++) {
            byColumn[bit] += (columns >> bit) & 1;
        }
    }

    fprintf(file, "sets of LightData: %u, %u with more than one row; %u of those have a column that is 0 in a row and a value in the next (%u of %u pairs of rows), %u of them are sets of the lights of map %d\n",
        static_cast<uint32_t>(sets.size()), withSeveral, mixed, mixedPairs, pairs, mixedOfMap, map);

    for (size_t bit = 0; bit < std::size(COLUMN_NAMES); bit++) {
        if (byColumn[bit]) {
            fprintf(file, "  %s: %u sets\n", COLUMN_NAMES[bit], byColumn[bit]);
        }
    }
}

/** How far two colours are apart in the part that differs most. */
int32_t Apart(CImVector a, CImVector b) {
    return std::max({ std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b) });
}

/** What a fog leaves of a colour at a depth, in yards, as the programs of the world draw it. */
double LeftOfColor(double end, double startFraction, double rate, double depth) {
    const double start = startFraction * end;
    return std::pow(std::clamp((end - depth) / (end - start), 0.0, 1.0), rate);
}

/**
 * The fog of the sets with a density, against what the density means: e^(-density / 1000 * d) is left of a colour at
 * d yards. The power of e is compared at an eighth of the far clip, where the curve may be a twelfth thicker at most,
 * and told at a quarter and at a half.
 *
 * @return    how many half minutes have a fog that is not near enough
 */
uint32_t CheckDensities(FILE* file) {
    const double farClip = DayNight::GetInfo()->farClip;
    uint32_t sets = 0, faults = 0;
    double apart[3] = {};

    for (const LightParamsRow& row : g_lightParamsTable.Rows()) {
        const LightParamsRow* params = g_lightParamsTable.FindOf(Formats::SourceKind::Modern, row.id);
        bool dense = false;

        for (int32_t time = 0; params && time < 2880; time++) {
            DayNight::CurrentLight now;

            // Between a row with a density and one without, the fog is a mix of two shapes: only its start tells.
            if (!DayNight::LoadLightData(time, &now, params) || !(now.givenFog.density > 0.0f) || now.fogStartMul != 0.0f) {
                continue;
            }

            dense = true;

            for (uint32_t i = 0; i < std::size(apart); i++) {
                const double depth = farClip * (0.125 * (1 << i));
                const double ratio = std::log(LeftOfColor(now.FogEnd, now.fogStartMul, now.fogRate, depth)) / (-now.givenFog.density / 1000.0 * depth);
                apart[i] = std::max(apart[i], std::fabs(ratio - 1.0));
                faults += i == 0 && !(ratio > 0.99 && ratio < 1.0 + 1.0 / 12.0);
            }
        }

        sets += dense;
    }

    fprintf(file, "sets with a density: %u; the power of e is %.1f%% off at most at an eighth of the far clip, %.1f%% at a quarter, %.1f%% at a half; %u faults\n", sets, apart[0] * 100.0, apart[1] * 100.0,
        apart[2] * 100.0, faults);
    return faults;
}

/**
 * The sets whose light moves at once, from one half minute to the next, by more than the eye takes for a passing day.
 * One line a set names the first jump and how far apart the two rows around it are: two rows a few half minutes apart
 * are a change the file asks for.
 */
void CountJumps(FILE* file) {
    static constexpr const char* NAMES[] = { "direct", "ambient", "horizon and ground", "sky", "fog", "sun and clouds", "water", "curve of the fog" };
    constexpr int32_t DAY = 2880, SEEN = 16;
    uint32_t sets = 0, jumping = 0;
    uint32_t byPart[std::size(NAMES)] = {};

    for (const LightParamsRow& row : g_lightParamsTable.Rows()) {
        const LightParamsRow* params = g_lightParamsTable.FindOf(Formats::SourceKind::Modern, row.id);
        DayNight::CurrentLight before;

        if (!params || !DayNight::LoadLightData(DAY - 1, &before, params)) {
            continue;
        }

        sets++;
        bool parts[std::size(NAMES)] = {};
        bool told = false;

        for (int32_t time = 0; time < DAY; time++) {
            DayNight::CurrentLight now;
            DayNight::LoadLightData(time, &now, params);
            parts[0] = parts[0] || Apart(before.diffuse, now.diffuse) > SEEN;
            parts[1] = parts[1] || Apart(before.ambient, now.ambient) > SEEN;
            parts[2] = parts[2] || Apart(before.horizonAmbient, now.horizonAmbient) > SEEN || Apart(before.groundAmbient, now.groundAmbient) > SEEN;

            for (uint32_t i = 0; i < 5; i++) {
                parts[3] = parts[3] || Apart(before.skyColors[i], now.skyColors[i]) > SEEN;
                parts[5] = parts[5] || Apart(before.sunCloudColors[i], now.sunCloudColors[i]) > SEEN;
            }

            for (uint32_t i = 0; i < 4; i++) {
                parts[6] = parts[6] || Apart(before.waterColors[i], now.waterColors[i]) > SEEN;
            }

            parts[4] = parts[4] || Apart(before.skyColors[5], now.skyColors[5]) > SEEN;
            parts[7] = parts[7] || std::fabs(before.FogEnd - now.FogEnd) > 0.1f * std::max(before.FogEnd, now.FogEnd) || std::fabs(before.fogRate - now.fogRate) > 0.1f * std::max(before.fogRate, now.fogRate) ||
                std::fabs(before.fogStartMul - now.fogStartMul) > 0.05f;

            if (!told && std::find(std::begin(parts), std::end(parts), true) != std::end(parts)) {
                told = true;
                int32_t last = -DAY, next = 2 * DAY;

                for (const LightDataRow& data : g_lightDataTable.Rows()) {
                    if (data.paramsId == params->id) {
                        const int32_t at = static_cast<int32_t>(data.time & 0xFFFF);
                        last = at < time ? std::max(last, at) : last;
                        next = at >= time ? std::min(next, at) : next;
                    }
                }

                fprintf(file, "  set %u jumps at %d, between the rows at %d and %d: direct %02x%02x%02x to %02x%02x%02x, sun %02x%02x%02x to %02x%02x%02x, lit cloud %02x%02x%02x to %02x%02x%02x, fog ends at %.1f then %.1f, rate %.2f then %.2f\n",
                    params->id, time, last, next, before.diffuse.r, before.diffuse.g, before.diffuse.b, now.diffuse.r, now.diffuse.g, now.diffuse.b, before.sunCloudColors[0].r, before.sunCloudColors[0].g,
                    before.sunCloudColors[0].b, now.sunCloudColors[0].r, now.sunCloudColors[0].g, now.sunCloudColors[0].b, before.sunCloudColors[1].r, before.sunCloudColors[1].g, before.sunCloudColors[1].b,
                    now.sunCloudColors[1].r, now.sunCloudColors[1].g, now.sunCloudColors[1].b, before.FogEnd, now.FogEnd, before.fogRate, now.fogRate);
            }

            before = now;
        }

        jumping += std::find(std::begin(parts), std::end(parts), true) != std::end(parts);

        for (size_t i = 0; i < std::size(NAMES); i++) {
            byPart[i] += parts[i];
        }
    }

    fprintf(file, "fog mode %d: sets whose light jumps from one half minute to the next: %u of %u", DayNight::GetFogMode(), jumping, sets);

    for (size_t i = 0; i < std::size(NAMES); i++) {
        fprintf(file, "%s %s %u", i ? "," : ":", NAMES[i], byPart[i]);
    }

    fprintf(file, "\n");
}

struct Faults {
    uint32_t numbers = 0;   ///< a colour or a number of the state is not one
    uint32_t direction = 0; ///< the direction is not of length 1, or not the one of the time of this frame
    uint32_t rows = 0;      ///< an id and its row do not agree
    uint32_t blend = 0;     ///< the colours are not those the blend gives when it is asked step by step
    uint32_t covers = 0;    ///< a cover is not what the rows say
    uint32_t shares = 0;    ///< a cover does not tell what is left of its light in the blend
    uint32_t base = 0;      ///< the base light or its weight is not what the spheres leave
    uint32_t liquid = 0;    ///< a liquid with a light of its own is not told as one
    uint32_t fog = 0;       ///< the fog is not of the shape its mode has, or not what the rows give
    uint32_t given = 0;     ///< the fog the state says the rows give is not the one they give
    uint32_t override = 0;  ///< a set that takes the place of the light is not told, or its colours are not the frame's
    uint32_t newer = 0;     ///< a set both files have, with LightData rows, is not the row of the newer file, or not the set with the most left
    uint32_t sky = 0;       ///< the sun, the moons or the stars are shown against the flags of the set, or hidden without them

    uint32_t All() const {
        return this->numbers + this->direction + this->rows + this->blend + this->covers + this->shares + this->base + this->liquid + this->fog + this->given + this->override + this->newer + this->sky;
    }
};

/**
 * The row of a set, read from the tables alone and not asked of the day and night code: the row of the newer file
 * when a LightData row names the id, else the row of the 3.3.5 file when the id has its bands, else none.
 */
const LightParamsRow* OwnSet(uint32_t id) {
    static const std::vector<uint32_t> withData = [] {
        std::vector<uint32_t> ids;

        for (const LightDataRow& row : g_lightDataTable.Rows()) {
            ids.push_back(row.paramsId);
        }

        std::sort(ids.begin(), ids.end());
        return ids;
    }();

    if (!id) {
        return nullptr;
    }

    const LightParamsRow* newer = g_lightParamsTable.FindOf(Formats::SourceKind::Modern, id);

    if (newer && std::binary_search(withData.begin(), withData.end(), id)) {
        return newer;
    }

    const LightParamsRow* older = g_lightParamsTable.FindOf(Formats::SourceKind::Stock, id);
    return older && g_lightIntBandDB.RecordExists(static_cast<int32_t>(18 * id - 17)) && g_lightFloatBandDB.RecordExists(static_cast<int32_t>(6 * id - 5)) ? older : nullptr;
}

/** The set a light is lit by in a frame, read from the tables alone: under water, and in a storm at its strongest. */
const LightParamsRow* OwnSetOfLight(const LightRow& light, bool underWater, bool storm) {
    const LightParamsRow* clear = underWater ? OwnSet(light.params[1]) : nullptr;
    clear = clear ? clear : OwnSet(light.params[0]);
    const LightParamsRow* stormy = clear && storm ? OwnSet(light.params[underWater ? 3 : 2]) : nullptr;
    return stormy ? stormy : clear;
}

/**
 * The ids both files have a set for, with LightData rows: the set asked by the id is the row of the newer file, and
 * its colours at the time of a row are those of that row.
 *
 * @return    how many ids give another row, or other colours
 */
uint32_t CheckSetsOfBothFiles(FILE* file) {
    uint32_t both = 0, faults = 0;

    for (const LightParamsRow& row : g_lightParamsTable.Rows()) {
        const LightParamsRow* newer = g_lightParamsTable.FindOf(Formats::SourceKind::Modern, row.id);

        if (!newer || !g_lightParamsTable.FindOf(Formats::SourceKind::Stock, row.id) || OwnSet(row.id) != newer) {
            continue;
        }

        both++;
        bool wrong = DayNight::ParamsOfId(row.id) != newer;

        for (const LightDataRow& data : g_lightDataTable.Rows()) {
            const int32_t time = static_cast<int32_t>(data.time & 0xFFFF);
            DayNight::CurrentLight now;

            // A colour at 0 may be filled from another column: only one the row gives is compared.
            if (wrong || data.paramsId != row.id || time >= 2880 || !data.direct || !data.ambient) {
                continue;
            }

            DayNight::CalcColors(time, &now, DayNight::ParamsOfId(row.id));
            const uint32_t direct = static_cast<uint32_t>(now.diffuse.r) << 16 | static_cast<uint32_t>(now.diffuse.g) << 8 | now.diffuse.b;
            const uint32_t ambient = static_cast<uint32_t>(now.ambient.r) << 16 | static_cast<uint32_t>(now.ambient.g) << 8 | now.ambient.b;
            wrong = direct != (data.direct & 0x00FFFFFF) || ambient != (data.ambient & 0x00FFFFFF) || now.params != newer;
        }

        faults += wrong;
    }

    fprintf(file, "sets both files have, with LightData rows: %u, %u faults\n", both, faults);
    return faults;
}

/** How many frames asked for a fog without an end, for one the covers alone tell to have none, and for an end by part. */
uint32_t g_noEnd, g_noEndInCovers, g_partEnd;
/** How many shares were compared, and how many of them were neither 0 nor the weight of the cover. */
uint32_t g_shares, g_partShares;

float WeightOf(const LightRow& light, const C3Vector& place) {
    const float dx = place.x - light.position[0], dy = place.y - light.position[1], dz = place.z - light.position[2];
    const float distance = CMath::sqrt_(dx * dx + dz * dz + dy * dy);

    // A sphere of less than three yards is a zone light: the ground of the map gives it, not the place.
    if (light.falloffEnd < 3.0f || light.falloffEnd * light.falloffEnd <= dx * dx + dz * dz + dy * dy) {
        return 0.0f;
    }

    if (light.falloffStart < distance) {
        return std::max(1.0f - (distance - light.falloffStart) / (light.falloffEnd - light.falloffStart), 0.0f);
    }

    return 1.0f;
}

bool SameFog(const DayNight::GivenFog& a, const DayNight::GivenFog& b) {
    return Bits(a.end) == Bits(b.end) && Bits(a.startFraction) == Bits(b.startFraction) && Bits(a.density) == Bits(b.density) && Bits(a.endPart) == Bits(b.endPart);
}

/** The fog the rows of a place give, added up light by light, each by what is left of it in the end. */
struct FogSum {
    double part = 0.0;    ///< the parts of the rows that give an end
    double end = 0.0;     ///< their ends, each by its part
    double start = 0.0;   ///< their starts, each by its part
    double density = 0.0; ///< the densities of all rows, each by its part

    void Add(double share, double rowEnd, double rowStart, double rowDensity) {
        if (rowEnd > 0.0) {
            this->part += share;
            this->end += share * rowEnd;
            this->start += share * rowStart;
        }

        this->density += share * std::max(rowDensity, 0.0);
    }

    /** A set at a time of the day, in half minutes. */
    void AddSet(const LightParamsRow& params, int32_t time, double share) {
        if (g_lightParamsTable.KindOf(params) != Formats::SourceKind::Modern) {
            this->Add(share, DayNight::CalcIndividualColorFromDBRec(time, &params, 0), std::clamp(DayNight::CalcIndividualColorFromDBRec(time, &params, 1), -1.0f, 1.0f), 0.0);
            return;
        }

        // The last row at or before the time, and the first after it: the day goes round. Midnight may be asked as -1.
        time = std::max(time, 0);
        const LightDataRow *before = nullptr, *after = nullptr;
        int32_t since = 0, until = 0;

        for (const LightDataRow& row : g_lightDataTable.Rows()) {
            if (row.paramsId != params.id) {
                continue;
            }

            const int32_t at = static_cast<int32_t>(row.time & 0xFFFF);
            const int32_t ago = (time - at + 2880) % 2880;
            const int32_t ahead = 2880 - ago;

            if (!before || ago < since) {
                before = &row;
                since = ago;
            }

            if (!after || ahead < until) {
                after = &row;
                until = ahead;
            }
        }

        if (!before) {
            return;
        }

        const double t = before == after ? 0.0 : static_cast<double>(since) / (since + until);

        for (const auto& [row, part] : { std::pair(before, 1.0 - t), std::pair(after, t) }) {
            this->Add(share * part, row->fogEnd > 0.0f ? row->fogEnd : row->mainFogEndDist, row->fogScaler, row->fogDensity);
        }
    }

    /** A light, in clear weather and in the storm of the frame. */
    void AddLight(const DayNight::LightSets& sets, int32_t time, double share) {
        const double storm = sets.storm ? DayNight::GetInfo()->stormBlend : 0.0;
        this->AddSet(*sets.clear, time, share * (1.0 - storm));

        if (storm > 0.0) {
            this->AddSet(*sets.storm, time, share * storm);
        }
    }

    bool Agrees(const DayNight::GivenFog& given) const {
        if (std::fabs(given.density - this->density) > 1.0e-4 * std::max(this->density, 1.0) || std::fabs(given.endPart - this->part) > 1.0e-5) {
            return false;
        }

        // Nothing left that gives an end: no end, to the last bit.
        if (this->part <= 0.0) {
            return given.end == 0.0f && given.startFraction == 0.0f && given.endPart == 0.0f;
        }

        // A part near 0 is what the rounding leaves of numbers near 1: the mean over it is less exact.
        const double loose = this->part < 1.0e-3 ? 0.01 : 1.0e-4;
        return std::fabs(given.end - this->end / this->part) <= loose * this->end / this->part && std::fabs(given.startFraction - this->start / this->part) <= loose;
    }
};

/** How many frames had a set read from the tables alone, a newer one of an id both files have, and one that hides a part of the sky. */
uint32_t g_ownSets, g_ownNewerOfBoth, g_hidingFrames;

/** How many covers had a shape of the fog, or its end, from one of their two rows only. */
uint32_t g_heldShapes;
/** How many had a curve by height in one of their two rows and four zeros in the other. */
uint32_t g_lineShapes;

/** Whether the numbers that shape the fog of a cover are those of its rows: mixed, or held when one row has none. */
bool ShapesAgree(const DayNight::LightCover& cover) {
    const LightDataRow& before = *cover.before;
    const LightDataRow& after = *cover.after;
    bool agree = true, held = false;
    // `from` and `to` tell whether the two rows have what the number is a part of. A held number is the row's own, to the bit.
    const auto compare = [&](float number, float first, float second, bool from, bool to) {
        const float mixed = first + (second - first) * cover.t;
        held = held || from != to;
        agree = agree && (from != to ? number == (from ? first : second) : std::fabs(number - mixed) <= 1.0e-4f * std::max({ std::fabs(first), std::fabs(second), 1.0e-6f }));
    };

    const bool scaled = before.fogHeightScaler != 0.0f, scaledAfter = after.fogHeightScaler != 0.0f;
    compare(cover.data.fogHeightScaler, before.fogHeightScaler, after.fogHeightScaler, scaled, scaledAfter);
    compare(cover.data.fogHeight, before.fogHeight, after.fogHeight, scaled, scaledAfter);
    compare(cover.data.endFogDistance, before.endFogDistance, after.endFogDistance, before.endFogDistance != 0.0f, after.endFogDistance != 0.0f);
    // The density by height fades, so it is mixed with a 0 too.
    compare(cover.data.fogHeightDensity, before.fogHeightDensity, after.fogHeightDensity, true, true);

    const auto isCurve = [](const float (&list)[4]) { return list[0] != 0.0f || list[1] != 0.0f || list[2] != 0.0f || list[3] != 0.0f; };
    const bool curved = isCurve(before.fogHeightCoefficients), curvedAfter = isCurve(after.fogHeightCoefficients);
    agree = agree && ((cover.given & Column::FOG_HEIGHT_COEFFICIENTS) != 0) == (curved || curvedAfter);
    g_lineShapes += curved != curvedAfter;

    // The curve by height: four zeros beside a curve are the straight line, whose second number is 1. It is never held.
    for (uint32_t i = 0; i < 4; i++) {
        const float line = i == 1 && curved != curvedAfter ? 1.0f : 0.0f;
        compare(cover.data.fogHeightCoefficients[i], curved ? before.fogHeightCoefficients[i] : line, curvedAfter ? after.fogHeightCoefficients[i] : line, true, true);
    }

    for (const auto list : { &LightDataRow::mainFogCoefficients, &LightDataRow::heightDensityFogCoefficients }) {
        const auto shaped = [&](const LightDataRow& row) { return isCurve(row.*list); };

        for (uint32_t i = 0; i < 4; i++) {
            compare((cover.data.*list)[i], (before.*list)[i], (after.*list)[i], shaped(before), shaped(after));
        }
    }

    g_heldShapes += held;
    return agree;
}

/** What a reader of a cover counts on: two rows and a part from 0 to 1 with data, no rows and 0 without. */
bool RowsAreThere(const DayNight::LightCover& cover) {
    return cover.hasData ? cover.before && cover.after && cover.t >= 0.0f && cover.t <= 1.0f : !cover.before && !cover.after && cover.t == 0.0f;
}

/** Whether the rows of a cover and the part between them are those of the time, and give the numbers of the cover. */
bool RowsAgree(const DayNight::LightCover& cover, int32_t time) {
    if (!RowsAreThere(cover) || !cover.hasData) {
        return RowsAreThere(cover);
    }

    const LightDataRow& before = *cover.before;
    const LightDataRow& after = *cover.after;
    const float from = static_cast<float>(before.time & 0xFFFF);
    const float span = std::fmod(static_cast<float>(after.time & 0xFFFF) - from + 2880.0f, 2880.0f);
    const float asked = static_cast<float>(std::max(time, 0));
    const float away = std::fmod(from + span * cover.t - asked + 2880.0f, 2880.0f);
    const bool density = before.fogDensity > 0.0f && after.fogDensity > 0.0f;
    const float mixed = before.fogDensity + (after.fogDensity - before.fogDensity) * cover.t;
    return before.paramsId == cover.params->id && after.paramsId == cover.params->id && (&before != &after || cover.t == 0.0f) && (&before == &after || away < 0.01f || away > 2879.99f) &&
        cover.given == (DayNight::GivenColumns(before) | DayNight::GivenColumns(after)) && (!density || std::fabs(cover.data.fogDensity - mixed) <= 1.0e-4f * mixed) && ShapesAgree(cover);
}

/**
 * The curve by height as the time passes each row of every set: just before the row and just after it, read the way
 * LightCover asks for, 0, 1, 0, 0 when neither row has one.
 *
 * @return    how many rows the curve changes at once at
 */
uint32_t CheckCurvesMeet(FILE* file) {
    std::map<uint32_t, std::vector<const LightDataRow*>> sets;

    for (const LightDataRow& row : g_lightDataTable.Rows()) {
        sets[row.paramsId].push_back(&row);
    }

    uint32_t asked = 0, bare = 0, jumps = 0, jumpingSets = 0;

    for (auto& [id, rows] : sets) {
        std::stable_sort(rows.begin(), rows.end(), [](const LightDataRow* a, const LightDataRow* b) { return (a->time & 0xFFFF) < (b->time & 0xFFFF); });
        bool jumping = false;

        for (size_t i = 0; rows.size() > 1 && i < rows.size(); i++) {
            const LightDataRow& row = *rows[i];
            uint64_t givenBefore = 0, givenAfter = 0;
            const LightDataRow before = DayNight::ColumnsBetween(*rows[(i + rows.size() - 1) % rows.size()], row, 1.0f, givenBefore);
            const LightDataRow after = DayNight::ColumnsBetween(row, *rows[(i + 1) % rows.size()], 0.0f, givenAfter);
            bool apart = false;

            for (uint32_t number = 0; number < 4; number++) {
                const float line = number == 1 ? 1.0f : 0.0f;
                const float last = givenBefore & Column::FOG_HEIGHT_COEFFICIENTS ? before.fogHeightCoefficients[number] : line;
                const float next = givenAfter & Column::FOG_HEIGHT_COEFFICIENTS ? after.fogHeightCoefficients[number] : line;
                apart = apart || !(std::fabs(last - next) <= 1.0e-5f * std::max({ std::fabs(last), std::fabs(next), 1.0f }));
            }

            asked++;
            bare += !(DayNight::GivenColumns(row) & Column::FOG_HEIGHT_COEFFICIENTS) && ((givenBefore | givenAfter) & Column::FOG_HEIGHT_COEFFICIENTS);
            jumps += apart;
            jumping = jumping || apart;
        }

        jumpingSets += jumping;
    }

    fprintf(file, "curves by height at the rows of every set: %u asked, %u without a curve beside one that has; %u jump, in %u sets\n", asked, bare, jumps, jumpingSets);
    return jumps;
}

/**
 * The covers at the middle of each light of the map, above and under water, at a quarter and at a half of the way
 * from each row of its set to the next: the frames ask a few hours only, and the rows that leave a column out may be
 * at others.
 *
 * @return    how many covers do not give what their rows give
 */
uint32_t CheckBetweenRows(FILE* file) {
    uint32_t asked = 0, faults = 0;
    const uint32_t heldBefore = g_heldShapes, linesBefore = g_lineShapes;

    for (uint32_t i = 1; i < DayNight::g_areaLights.m_count; i++) {
        const LightRow& light = *DayNight::g_areaLights.m_data[i].m_rec;
        const C3Vector middle(light.position[0], light.position[1], light.position[2]);

        for (const bool underWater : { false, true }) {
            const LightParamsRow* params = DayNight::SetsOfLight(light, underWater).clear;
            std::vector<int32_t> times;

            for (const LightDataRow& row : g_lightDataTable.Rows()) {
                if (params && row.paramsId == params->id) {
                    times.push_back(static_cast<int32_t>(row.time & 0xFFFF));
                }
            }

            std::sort(times.begin(), times.end());

            for (size_t row = 0; row < times.size(); row++) {
                const int32_t span = (times[(row + 1) % times.size()] - times[row] + 2880) % 2880;

                for (const int32_t part : { span / 4, span / 2 }) {
                    const int32_t time = (times[row] + part) % 2880;
                    DayNight::LightCover covers[DayNight::LightState::COVERS];
                    const uint32_t count = DayNight::LightCoversAt(middle, time, underWater, covers, DayNight::LightState::COVERS);
                    asked += count;

                    for (uint32_t cover = 0; cover < count; cover++) {
                        faults += !RowsAgree(covers[cover], time);
                    }
                }
            }
        }
    }

    fprintf(file, "covers between the rows of their sets: %u asked, %u of them with a shape or an end of the fog from one row only, %u with a curve by height in one row only, %u faults\n", asked,
        g_heldShapes - heldBefore, g_lineShapes - linesBefore, faults);
    return faults;
}

/**
 * The covers when rows of the table have a time past the end of the day, which no file seen so far has: all the rows, then
 * those of the afternoon, then those of the morning are put a day later. The table is as before at the end.
 *
 * @return    how many covers have no rows or a part that is not from 0 to 1
 */
uint32_t CheckRowsPastTheDay(FILE* file) {
    uint32_t asked = 0, faults = 0;

    for (const auto& [from, to] : { std::pair(0u, 2880u), std::pair(1440u, 2880u), std::pair(0u, 1440u) }) {
        std::vector<LightDataRow*> moved;

        for (const LightDataRow& row : g_lightDataTable.Rows()) {
            const uint32_t time = row.time & 0xFFFF;

            if (time >= from && time < to) {
                moved.push_back(const_cast<LightDataRow*>(&row));
                moved.back()->time += 2880;
            }
        }

        DayNight::IndexLightData();

        for (uint32_t i = 1; i < DayNight::g_areaLights.m_count; i++) {
            const LightRow& light = *DayNight::g_areaLights.m_data[i].m_rec;

            for (int32_t time = 0; time < 2880; time += 90) {
                DayNight::LightCover covers[DayNight::LightState::COVERS];
                const uint32_t count = DayNight::LightCoversAt(C3Vector(light.position[0], light.position[1], light.position[2]), time, false, covers, DayNight::LightState::COVERS);
                asked += count;
                faults += static_cast<uint32_t>(std::count_if(covers, covers + count, [](const DayNight::LightCover& cover) { return !RowsAreThere(cover); }));
            }
        }

        for (LightDataRow* row : moved) {
            row->time -= 2880;
        }
    }

    DayNight::IndexLightData();
    fprintf(file, "covers with rows past the end of the day: %u asked, %u faults\n", asked, faults);
    return faults;
}

/** One frame: the light as the world updates it, then the state against what it must say. */
void Frame(FILE* file, Faults& faults, const LightRow* asked, bool middle, const C3Vector& place, float progression, float weather, int32_t liquid, bool liquidHasLight) {
    DayNight::DNInfo& info = *DayNight::GetInfo();
    info.dayProgression = progression;
    info.lightRefPos = place;
    info.cameraPos = place;
    info.weatherIntensity = weather;
    DayNight::UpdateLightingIn(liquid, 0.0f);
    const DayNight::LightState& state = DayNight::State();
    const DayNight::CurrentLight bands = info.bands;
    const bool underWater = liquid != 0;
    // A set asked in place of the light is taken when the base light has one, and never in a liquid with its own light.
    const LightRow* asksOverride = DayNight::g_areaLights.m_count && info.overrideLightParamsId != -1 && !liquidHasLight ? DayNight::g_areaLights.m_data[0].m_rec : nullptr;
    const LightParamsRow* override = asksOverride ? DayNight::GetLightParams(asksOverride, info.overrideLightParamsId) : nullptr;
    Faults now;

    // Numbers.
    bool usable = Usable(state.direct) && Usable(state.ambient) && Usable(state.horizonAmbient) && Usable(state.groundAmbient) && Usable(state.sun) && Usable(state.fog.color) && Usable(state.riverShallow) &&
        Usable(state.riverDeep) && Usable(state.oceanShallow) && Usable(state.oceanDeep) && std::isfinite(state.fog.end) && state.fog.end > 0.0f && std::isfinite(state.fog.startFraction) &&
        std::isfinite(state.fog.rate) && std::isfinite(state.glow) && state.shadowOpacity >= 0.0f && state.shadowOpacity <= 1.0f;

    for (const C3Vector& color : state.sky) {
        usable = usable && Usable(color);
    }

    for (const C3Vector& color : state.clouds) {
        usable = usable && Usable(color);
    }

    now.numbers += !usable;
    now.numbers += !(SameColor(state.direct, bands.diffuse) && SameColor(state.ambient, bands.ambient) && SameColor(state.horizonAmbient, bands.horizonAmbient) && SameColor(state.groundAmbient, bands.groundAmbient) &&
        SameColor(state.fog.color, bands.skyColors[5]) && SameColor(state.sun, bands.sunCloudColors[0]) && state.fog.end == bands.FogEnd && state.fog.startFraction == bands.fogStartMul && state.fog.rate == bands.fogRate && SameFog(state.fog.given, bands.givenFog));

    // The direction: of this frame, not of the one before.
    const C3Vector direction = DayNight::SunDirection(progression);
    const float askedLength = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
    const float length = std::sqrt(state.sunDirection.x * state.sunDirection.x + state.sunDirection.y * state.sunDirection.y + state.sunDirection.z * state.sunDirection.z);
    now.direction += !(std::fabs(length - 1.0f) < 1.0e-5f && std::fabs(state.sunDirection.x - direction.x / askedLength) < 1.0e-5f && std::fabs(state.sunDirection.y - direction.y / askedLength) < 1.0e-5f &&
        std::fabs(state.sunDirection.z - direction.z / askedLength) < 1.0e-5f && info.light1.dir.x == direction.x && info.light1.dir.y == direction.y && info.light1.dir.z == direction.z);

    // Ids and rows.
    now.rows += !((state.params ? state.params->id : 0) == state.paramsId && (state.light ? state.light->id : 0) == state.lightId && (state.skyboxRow ? state.skyboxRow->id : 0) == state.skybox);
    now.rows += state.lightId != 0 && !state.light;

    // The base light and what the spheres leave of it; the blend, asked step by step.
    const LightRow* base = DayNight::g_areaLights.m_count ? DayNight::g_areaLights.m_data[0].m_rec : nullptr;
    const DayNight::LightSets baseSets = base ? DayNight::SetsOfLight(*base, underWater) : DayNight::LightSets();
    float left = 1.0f;
    uint32_t spheres = 0, fullSpheres = 0;
    bool askedIsLit = false;
    const uint32_t room[2] = { 32, 32 };
    DayNight::LightQueue order(room);

    for (uint32_t i = 1; i < DayNight::g_areaLights.m_count; i++) {
        const LightRow& light = *DayNight::g_areaLights.m_data[i].m_rec;
        const float weight = WeightOf(light, place);

        if (weight <= 0.0f || !DayNight::SetsOfLight(light, underWater).clear) {
            continue;
        }

        left *= 1.0f - weight;
        spheres++;
        fullSpheres += weight >= 1.0f;
        askedIsLit = askedIsLit || &light == asked;
        const float dx = place.x - light.position[0], dy = place.y - light.position[1], dz = place.z - light.position[2];
        DayNight::LightQE entry;
        entry.dist = dx * dx + dz * dz + dy * dy;
        entry.subscript = &DayNight::g_areaLights.m_data[i];
        order.Push(entry);
    }

    // What is left of each light once those blended after it are over it: none of them under a liquid with its own.
    std::vector<std::pair<const LightRow*, double>> shares;

    // The fog the rows give: the sums of the rows by those shares.
    if (!liquidHasLight) {
        const int32_t time = CMath::fint_(progression * 2880.0f - 0.5f);
        shares.emplace_back(baseSets.clear ? base : nullptr, 1.0);

        while (!order.Empty()) {
            const LightRow* light = order.Pop().subscript->m_rec;
            const double weight = WeightOf(*light, place);

            for (auto& share : shares) {
                share.second *= 1.0 - weight;
            }

            shares.emplace_back(light, weight);
        }

        FogSum sum;

        if (override) {
            sum.AddSet(*override, time, 1.0);
        } else {
            for (const auto& [light, share] : shares) {
                if (light && share > 0.0) {
                    sum.AddLight(DayNight::SetsOfLight(*light, underWater), time, share);
                }
            }
        }

        now.given += !sum.Agrees(state.fog.given);
        g_noEnd += sum.part <= 0.0;
        g_partEnd += sum.part > 0.0 && sum.part < 1.0;
    }

    // The set of the frame, read from the tables alone: the set in place of the light, else the set of the light with
    // the most left in the blend, of two with as much the one blended last. Then what the sky shows, by its flags.
    if (!liquidHasLight) {
        const bool storm = weather > 0.0f && info.stormBlend >= 0.5f;
        const LightRow* most = nullptr;
        double mostShare = -1.0;

        for (const auto& [light, share] : shares) {
            if (share >= mostShare && (share > 0.0 || mostShare < 0.0)) {
                most = light;
                mostShare = share;
            }
        }

        const LightParamsRow* own = asksOverride ? OwnSet(asksOverride->params[info.overrideLightParamsId]) : nullptr;
        own = own ? own : most ? OwnSetOfLight(*most, underWater, storm) : nullptr;
        g_ownSets += own != nullptr;
        g_ownNewerOfBoth += own && g_lightParamsTable.KindOf(*own) == Formats::SourceKind::Modern && g_lightParamsTable.FindOf(Formats::SourceKind::Stock, own->id);
        now.newer += (most || asksOverride) && state.params != own;
        const uint32_t flags = own ? own->flags : 0;
        const DayNight::SkyParts shown = DayNight::ShownInSky();
        g_hidingFrames += (flags & 0x1C) != 0;
        now.sky += shown.sun != !(flags & 0x4) || shown.moons != !(flags & 0x8) || shown.stars != !(flags & 0x10);
    }

    // The same from the covers alone: with nothing left of the base light and no row that gives an end, there is none.
    if (!liquidHasLight && !override && state.newerMap && weather == 0.0f && state.baseWeight == 0.0f && state.coverCount < DayNight::LightState::COVERS) {
        const auto givesEnd = [](const DayNight::LightCover& cover) { return !cover.hasData || (cover.given & (Column::FOG_END | Column::MAIN_FOG_END_DIST)) != 0; };

        if (std::none_of(state.covers, state.covers + state.coverCount, givesEnd)) {
            now.given += state.fog.given.end != 0.0f || state.fog.given.startFraction != 0.0f || state.fog.given.endPart != 0.0f;
            g_noEndInCovers++;
        }
    }

    now.base += !(state.baseLight == base && state.baseParams == baseSets.clear);

    if (liquidHasLight) {
        now.liquid += !(state.liquidLight && state.lightId == 0 && !state.light && state.baseWeight == 0.0f && state.params);
    } else {
        now.liquid += state.liquidLight;
        now.base += !(std::fabs(state.baseWeight - left) < 1.0e-4f);
        now.base += middle && askedIsLit && state.baseWeight != 0.0f;

        if (override) {
            DayNight::CurrentLight expected;
            DayNight::CalcColors(CMath::fint_(progression * 2880.0f - 0.5f), &expected, override);
            const LightSkyboxRow* skybox = DayNight::SkyboxOfParams(*override);
            now.override += !(state.params == override && (!skybox || state.skyboxRow == skybox));
            now.override += !(!memcmp(&expected.ambient, &bands.ambient, sizeof(CImVector)) && !memcmp(&expected.diffuse, &bands.diffuse, sizeof(CImVector)) &&
                !memcmp(expected.skyColors, bands.skyColors, sizeof(expected.skyColors)) && Bits(expected.FogEnd) == Bits(bands.FogEnd) && Bits(expected.fogRate) == Bits(bands.fogRate) &&
                SameFog(expected.givenFog, bands.givenFog));
        } else if (baseSets.clear) {
            DayNight::CurrentLight expected;
            DayNight::BlendAreaLightColors(&expected, base, liquid);
            DayNight::DoAreaLights(&expected, liquid);
            now.blend += !(!memcmp(&expected.ambient, &bands.ambient, sizeof(CImVector)) && !memcmp(&expected.diffuse, &bands.diffuse, sizeof(CImVector)) &&
                !memcmp(expected.skyColors, bands.skyColors, sizeof(expected.skyColors)) && !memcmp(expected.waterColors, bands.waterColors, sizeof(expected.waterColors)) &&
                !memcmp(expected.sunCloudColors, bands.sunCloudColors, sizeof(expected.sunCloudColors)) && !memcmp(&expected.givenSun, &bands.givenSun, sizeof(CImVector)) && !memcmp(&expected.horizonAmbient, &bands.horizonAmbient, sizeof(CImVector)) &&
                !memcmp(&expected.groundAmbient, &bands.groundAmbient, sizeof(CImVector)) && Bits(expected.FogEnd) == Bits(bands.FogEnd) && Bits(expected.fogStartMul) == Bits(bands.fogStartMul) && Bits(expected.fogRate) == Bits(bands.fogRate) &&
                SameFog(expected.givenFog, bands.givenFog) && expected.lightId == bands.lightId && expected.params == bands.params);
        }
    }

    now.override += state.overrideLight != (override != nullptr);

    // The fog has the shape of its mode, unless it is made over the light of a map that has none.
    if (baseSets.clear || liquidHasLight || override) {
        const DayNight::FogCurve& fog = state.fog;
        const bool curve = DayNight::GetFogMode() == 1;
        now.fog += curve ? !(fog.startFraction >= 0.0f && fog.startFraction <= 1.0f && fog.rate > 0.0f && fog.end <= std::max(info.farClip, 27.777779f) * 1.00001f)
                         : !(fog.startFraction >= -1.0f && fog.startFraction <= 1.0f && fog.rate == 1.0f && fog.end >= 9.999f);
        // A density comes from LightData rows alone: those of a light of the map, of a liquid, or of the set that takes
        // the place of the light, which may be a row of the newer file on a map whose lights are all of the 3.3.5 one.
        const bool newerOverride = override && g_lightParamsTable.KindOf(*override) == Formats::SourceKind::Modern;
        now.fog += !(fog.given.density >= 0.0f && fog.given.end >= 0.0f) || (!state.newerMap && !liquidHasLight && !newerOverride && fog.given.density != 0.0f);
    }

    // The covers.
    now.covers += state.coverCount > DayNight::LightState::COVERS;
    const uint32_t count = std::min(state.coverCount, DayNight::LightState::COVERS);
    const bool wholeIsNewer = state.newerMap && base && base->map == DayNight::s_mapId && DayNight::MapHasNewerLights(base->map) && baseSets.clear;
    const uint32_t sphereCovers = count - (wholeIsNewer && count ? 1 : 0);
    bool askedIsCovered = false;
    double added = 0.0;
    now.covers += !state.newerMap && count != 0;
    now.covers += state.newerMap && sphereCovers != std::min(spheres, DayNight::LightState::COVERS - 1);

    for (uint32_t i = 0; i < count; i++) {
        const DayNight::LightCover& cover = state.covers[i];

        if (!cover.light || !cover.params) {
            now.covers++;
            continue;
        }

        const bool whole = wholeIsNewer && i == count - 1;
        askedIsCovered = askedIsCovered || (cover.light == asked && (!middle || cover.weight == 1.0f));
        now.covers += cover.params != DayNight::SetsOfLight(*cover.light, underWater).clear;
        now.covers += !(cover.weight > 0.0f && cover.weight <= 1.0f) || (whole ? cover.light != base || cover.weight != 1.0f : std::fabs(cover.weight - WeightOf(*cover.light, place)) > 1.0e-4f);
        now.covers += i > 0 && !whole && state.covers[i - 1].weight < cover.weight;
        // A set of the newer file has LightData rows, or SetsOfLight would not give it; a set of the 3.3.5 file has bands.
        now.covers += cover.hasData != (g_lightParamsTable.KindOf(*cover.params) == Formats::SourceKind::Modern);
        now.covers += !cover.hasData && cover.given != 0;
        now.covers += !RowsAgree(cover, CMath::fint_(progression * 2880.0f - 0.5f));

        for (const auto& column : NOT_GIVEN_COLORS) {
            now.covers += ((cover.given & column.bit) != 0) != ((cover.data.*column.member & 0x00FFFFFF) != 0);
        }

        const auto own = std::find_if(shares.begin(), shares.end(), [&](const auto& share) { return share.first == cover.light; });
        const double expected = own != shares.end() ? own->second : 0.0;
        now.shares += !(std::fabs(cover.share - expected) <= 1.0e-5) || (expected == 0.0 && cover.share != 0.0f) || (whole && cover.share != state.baseWeight);
        added += cover.share;
        g_shares++;
        g_partShares += expected > 0.0 && std::fabs(expected - cover.weight) > 1.0e-5;
    }

    // The shares and what the base light has beside them make the whole, when each sphere of the place has a cover.
    if (state.newerMap && !liquidHasLight && sphereCovers == spheres) {
        now.shares += !(std::fabs(added + (wholeIsNewer ? 0.0 : state.baseWeight) - 1.0) <= 1.0e-5);
    }

    now.shares += liquidHasLight && added != 0.0;

    // The light asked for covers its own middle, and its ring, unless twelve others cover the place more.
    now.covers += state.newerMap && askedIsLit && !askedIsCovered && (middle ? fullSpheres : spheres) < DayNight::LightState::COVERS;

    faults.numbers += now.numbers;
    faults.direction += now.direction;
    faults.rows += now.rows;
    faults.blend += now.blend;
    faults.covers += now.covers;
    faults.shares += now.shares;
    faults.base += now.base;
    faults.liquid += now.liquid;
    faults.fog += now.fog;
    faults.given += now.given;
    faults.override += now.override;
    faults.newer += now.newer;
    faults.sky += now.sky;

    fprintf(file, "mode %d ", DayNight::GetFogMode());

    if (info.overrideLightParamsId != -1) {
        fprintf(file, "set %d in place of the light%s ", static_cast<int32_t>(info.overrideLightParamsId), state.overrideLight ? "" : " (none)");
    }

    fprintf(file, "%u %s %08x %s %s %d: light %u set %u skybox %u direct %06x ambient %06x horizon %06x ground %06x fog %06x end %08x start %08x rate %08x given %g %g %g %g shadow %08x sun %08x %08x %08x base %u set %u left %08x covers %u", asked ? asked->id : 0,
        middle ? "middle" : "ring", Bits(progression), weather > 0.0f ? "storm" : "clear", liquidHasLight ? "liquid-light" : underWater ? "under" : "above", liquid, state.lightId, state.paramsId, state.skybox, Hex(state.direct),
        Hex(state.ambient), Hex(state.horizonAmbient), Hex(state.groundAmbient), Hex(state.fog.color), Bits(state.fog.end), Bits(state.fog.startFraction), Bits(state.fog.rate), state.fog.given.end, state.fog.given.startFraction,
        state.fog.given.density, state.fog.given.endPart, Bits(state.shadowOpacity), Bits(state.sunDirection.x), Bits(state.sunDirection.y),
        Bits(state.sunDirection.z), state.baseLight ? state.baseLight->id : 0, state.baseParams ? state.baseParams->id : 0, Bits(state.baseWeight), count);

    for (uint32_t i = 0; i < count; i++) {
        fprintf(file, " %u:%u:%08x:%08x:%llx", state.covers[i].light ? state.covers[i].light->id : 0, state.covers[i].params ? state.covers[i].params->id : 0, Bits(state.covers[i].weight),
            Bits(state.covers[i].share), static_cast<unsigned long long>(state.covers[i].given));
    }

    fprintf(file, "%s\n", now.All() ? " FAULT" : "");
}

} // namespace

bool LightFramesWrite(const char* path, const char* mapName, const char* less) {
    // In half hours and odd minutes: midnight, the hours of the rows, and times between two rows.
    static const float TIMES[] = { 0.0f, 0.1071f, 0.25f, 0.3713f, 0.5f, 0.6289f, 0.75f, 0.9577f };

    FILE* file = fopen(path, "wb");

    if (!file) {
        return false;
    }

    const std::string without = less ? less : "";
    const bool refused = without.find(":refused") != std::string::npos;
    const std::string table = without.substr(0, without.find(':'));

    if (!SStrCmpI(table.c_str(), "LightParams", STORM_MAX_STR)) {
        LoadWithout(g_lightParamsTable, refused, file);
    } else if (!SStrCmpI(table.c_str(), "LightData", STORM_MAX_STR)) {
        LoadWithout(g_lightDataTable, refused, file);
    } else if (!SStrCmpI(table.c_str(), "LightSkybox", STORM_MAX_STR)) {
        LoadWithout(g_lightSkyboxTable, refused, file);
    } else if (!table.empty()) {
        fprintf(file, "%s: not a table this check loads again\n", table.c_str());
        fclose(file);
        return false;
    }

    if (!table.empty()) {
        DayNight::IndexLightData();
    }

    const int32_t map = MapOf(mapName);

    if (map < 0) {
        fprintf(file, "map %s: not in the table of maps\n", mapName);
        fclose(file);
        return false;
    }

    Faults faults;
    DayNight::DNInfo& info = *DayNight::GetInfo();
    info.farClip = 777.0f;
    CountMixedSets(file, map);

    for (const int32_t mode : { 0, 1 }) {
        DayNight::SetFogMode(mode);
        CountJumps(file);
    }

    faults.fog += CheckDensities(file);
    faults.newer += CheckSetsOfBothFiles(file);

    // A liquid without a light of its own, and one with.
    int32_t plainLiquid = 0, litLiquid = 0;

    for (int32_t i = 0; i < g_liquidTypeDB.GetNumRecords(); i++) {
        const LiquidTypeRec* liquid = g_liquidTypeDB.GetRecordByIndex(i);

        if (!liquid->m_lightID && !plainLiquid) {
            plainLiquid = liquid->m_id;
        } else if (liquid->m_lightID && !litLiquid && DayNight::ParamsOfId(static_cast<uint32_t>(liquid->m_lightID))) {
            litLiquid = liquid->m_id;
        }
    }

    DayNight::LoadMap(map);
    info.farClip = 777.0f;
    const uint32_t lights = DayNight::g_areaLights.m_count ? DayNight::g_areaLights.m_count - 1 : 0;
    const LightRow* base = DayNight::g_areaLights.m_count ? DayNight::g_areaLights.m_data[0].m_rec : nullptr;
    uint32_t leftOut = 0, noStorm = 0, noUnderWater = 0, noStormUnderWater = 0;
    std::string leftOutIds;

    for (uint32_t i = 1; i <= lights; i++) {
        const LightRow& light = *DayNight::g_areaLights.m_data[i].m_rec;
        const DayNight::LightSets above = DayNight::SetsOfLight(light, false);
        const DayNight::LightSets under = DayNight::SetsOfLight(light, true);

        if (!above.clear) {
            leftOut++;
            leftOutIds += (leftOutIds.empty() ? "" : " ") + std::to_string(light.id);
            continue;
        }

        noStorm += !above.storm;
        noUnderWater += under.clear == above.clear && light.params[1] != light.params[0];
        noStormUnderWater += !under.storm;
    }

    fprintf(file, "map %d (%s): %u spheres; the base light is light %u of map %d; the lights of the map are rows of the %s table\n", map, mapName, lights, base ? base->id : 0, base ? base->map : -1,
        DayNight::MapHasNewerLights(map) ? "newer" : "3.3.5");
    fprintf(file, "sets: %u lights left out (no set of clear weather with colours)%s%s; of the others %u have no set for a storm, %u none under water, %u none for a storm under water\n", leftOut,
        leftOutIds.empty() ? "" : ": ", leftOutIds.c_str(), noStorm, noUnderWater, noStormUnderWater);
    fprintf(file, "liquids: %d has no light of its own, %d has one\n", plainLiquid, litLiquid);

    faults.covers += CheckBetweenRows(file);
    faults.covers += CheckCurvesMeet(file);
    faults.covers += CheckRowsPastTheDay(file);
    uint32_t frames = 0;

    // The maps from 530 up are drawn with the fog of mode 1, those under it with mode 0: every map is asked in both.
    for (uint32_t which = 0; which < 2 * lights; which++) {
        const uint32_t i = which % lights + 1;
        DayNight::SetFogMode(which < lights ? 0 : 1);
        const LightRow& light = *DayNight::g_areaLights.m_data[i].m_rec;
        const C3Vector middle(light.position[0], light.position[1], light.position[2]);
        const C3Vector ring(middle.x + (light.falloffStart + light.falloffEnd) * 0.5f, middle.y, middle.z);

        for (const bool atMiddle : { true, false }) {
            for (const float weather : { 0.0f, 1.0f }) {
                for (const int32_t liquid : { 0, plainLiquid }) {
                    for (const float time : TIMES) {
                        Frame(file, faults, &light, atMiddle, atMiddle ? middle : ring, time, weather, liquid, false);
                        frames++;
                    }
                }
            }
        }

        // In a liquid that has its own light: a few lights are enough.
        if (litLiquid && i <= 8) {
            for (const float time : TIMES) {
                Frame(file, faults, &light, true, middle, time, i & 1 ? 1.0f : 0.0f, litLiquid, true);
                frames++;
            }
        }
    }

    // A place no sphere reaches.
    for (const int32_t mode : { 0, 1 }) {
        DayNight::SetFogMode(mode);

        for (const float weather : { 0.0f, 1.0f }) {
            for (const int32_t liquid : { 0, plainLiquid }) {
                for (const float time : TIMES) {
                    Frame(file, faults, nullptr, false, C3Vector(15000.0f, -15000.0f, 900.0f), time, weather, liquid, false);
                    frames++;
                }
            }
        }
    }

    // A set in place of the light, as for a ghost: each of the eight, above and under water and in a liquid with its light.
    for (uint32_t which = 0; which < 2 * std::min(lights, 8u); which++) {
        const LightRow& light = *DayNight::g_areaLights.m_data[which / 2 + 1].m_rec;
        DayNight::SetFogMode(which & 1);

        for (uint32_t id = 0; id < 8; id++) {
            DayNight::SetOverrideLightParamsID(id);

            for (const int32_t liquid : { 0, plainLiquid, litLiquid }) {
                Frame(file, faults, &light, true, C3Vector(light.position[0], light.position[1], light.position[2]), TIMES[id], 0.0f, liquid, liquid && liquid == litLiquid);
                frames++;
            }
        }

        DayNight::ClearOverrideLightParamsID();
    }

    // A base light with no set in the tables: the lights of the place are then over the light of a map that has none.
    // Then one of the lights of the map as the light of the whole of it, as a newer map may have: it is a cover then.
    for (uint32_t stand = 0; base && stand < (lights && DayNight::MapHasNewerLights(map) ? 2u : 1u); stand++) {
        LightRow standIn = stand ? *DayNight::g_areaLights.m_data[1].m_rec : *base;

        if (!stand) {
            std::fill(std::begin(standIn.params), std::end(standIn.params), 0u);
        }

        DayNight::g_areaLights.m_data[0].m_rec = &standIn;

        for (uint32_t which = 0; which < 2 * (std::min(lights, 8u) + 1); which++) {
            const uint32_t i = which / 2;
            DayNight::SetFogMode(which & 1);
            const LightRow* light = i ? DayNight::g_areaLights.m_data[i].m_rec : nullptr;
            // Under the light of the whole map the rings: there something is left of it.
            const float away = light && stand ? (light->falloffStart + light->falloffEnd) * 0.5f : 0.0f;
            const C3Vector place = light ? C3Vector(light->position[0] + away, light->position[1], light->position[2]) : C3Vector(15000.0f, -15000.0f, 900.0f);

            for (const float weather : { 0.0f, 1.0f }) {
                Frame(file, faults, light, light && !stand, place, 0.5f, weather, 0, false);
                frames++;
            }
        }

        DayNight::g_areaLights.m_data[0].m_rec = base;
    }

    DayNight::SetFogMode(0);
    DayNight::UnloadMap();
    DayNight::g_areaLights.SetCount(0);
    char summary[512];
    snprintf(summary, sizeof(summary), "light of frames: %u frames on map %d, %u lights; faults: %u numbers, %u direction, %u rows, %u blend, %u covers, %u shares, %u base, %u liquid, %u fog, %u given fog, %u override, %u newer set, %u sky", frames, map, lights, faults.numbers,
        faults.direction, faults.rows, faults.blend, faults.covers, faults.shares, faults.base, faults.liquid, faults.fog, faults.given, faults.override, faults.newer, faults.sky);
    fprintf(file, "%s\n", summary);
    fprintf(file, "sets of the frames read from the tables alone: %u frames with one, %u of them a newer row of an id both files have, %u with a flag that hides a part of the sky\n", g_ownSets, g_ownNewerOfBoth, g_hidingFrames);
    fprintf(file, "shares of the covers: %u compared, %u of them neither 0 nor the weight of the cover\n", g_shares, g_partShares);
    fprintf(file, "the fog the rows give: %u frames without an end, %u of them told by the covers alone; %u with an end for a part of the blend\n", g_noEnd, g_noEndInCovers, g_partEnd);
    printf("%s\n", summary);
    return fclose(file) == 0 && faults.All() == 0;
}
