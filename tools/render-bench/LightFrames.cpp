#include "tools/render-bench/Light.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "engine/math/cmath.h"
#include "engine/storm/storm.h"
#include "game/data/db/DBClient.h"
#include "game/data/tables/ClientTables.h"
#include "game/data/tables/TableRules.h"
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

/**
 * The sets whose light moves at once, from one half minute to the next, by more than the eye takes for a passing day.
 * One line a set names the first jump and how far apart the two rows around it are: two rows a few half minutes apart
 * are a change the file asks for.
 */
void CountJumps(FILE* file) {
    static constexpr const char* NAMES[] = { "direct", "ambient", "horizon and ground", "sky", "fog", "sun and clouds", "water", "end of the fog" };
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
            parts[7] = parts[7] || std::fabs(before.FogEnd - now.FogEnd) > 0.1f * std::max(before.FogEnd, now.FogEnd);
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

                fprintf(file, "  set %u jumps at %d, between the rows at %d and %d: direct %02x%02x%02x to %02x%02x%02x, sun %02x%02x%02x to %02x%02x%02x, lit cloud %02x%02x%02x to %02x%02x%02x, fog ends at %.1f then %.1f\n",
                    params->id, time, last, next, before.diffuse.r, before.diffuse.g, before.diffuse.b, now.diffuse.r, now.diffuse.g, now.diffuse.b, before.sunCloudColors[0].r, before.sunCloudColors[0].g,
                    before.sunCloudColors[0].b, now.sunCloudColors[0].r, now.sunCloudColors[0].g, now.sunCloudColors[0].b, before.sunCloudColors[1].r, before.sunCloudColors[1].g, before.sunCloudColors[1].b,
                    now.sunCloudColors[1].r, now.sunCloudColors[1].g, now.sunCloudColors[1].b, before.FogEnd, now.FogEnd);
            }

            before = now;
        }

        jumping += std::find(std::begin(parts), std::end(parts), true) != std::end(parts);

        for (size_t i = 0; i < std::size(NAMES); i++) {
            byPart[i] += parts[i];
        }
    }

    fprintf(file, "sets whose light jumps from one half minute to the next: %u of %u", jumping, sets);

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
    uint32_t base = 0;      ///< the base light or its weight is not what the spheres leave
    uint32_t liquid = 0;    ///< a liquid with a light of its own is not told as one

    uint32_t All() const {
        return this->numbers + this->direction + this->rows + this->blend + this->covers + this->base + this->liquid;
    }
};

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
        SameColor(state.fog.color, bands.skyColors[5]) && SameColor(state.sun, bands.sunCloudColors[0]) && state.fog.end == bands.FogEnd);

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
    }

    now.base += !(state.baseLight == base && state.baseParams == baseSets.clear);

    if (liquidHasLight) {
        now.liquid += !(state.liquidLight && state.lightId == 0 && !state.light && state.baseWeight == 0.0f && state.params);
    } else {
        now.liquid += state.liquidLight;
        now.base += !(std::fabs(state.baseWeight - left) < 1.0e-4f);
        now.base += middle && askedIsLit && state.baseWeight != 0.0f;

        if (baseSets.clear) {
            DayNight::CurrentLight expected;
            DayNight::BlendAreaLightColors(&expected, base, liquid);
            DayNight::DoAreaLights(&expected, liquid);
            now.blend += !(!memcmp(&expected.ambient, &bands.ambient, sizeof(CImVector)) && !memcmp(&expected.diffuse, &bands.diffuse, sizeof(CImVector)) &&
                !memcmp(expected.skyColors, bands.skyColors, sizeof(expected.skyColors)) && !memcmp(expected.waterColors, bands.waterColors, sizeof(expected.waterColors)) &&
                !memcmp(expected.sunCloudColors, bands.sunCloudColors, sizeof(expected.sunCloudColors)) && !memcmp(&expected.horizonAmbient, &bands.horizonAmbient, sizeof(CImVector)) &&
                !memcmp(&expected.groundAmbient, &bands.groundAmbient, sizeof(CImVector)) && Bits(expected.FogEnd) == Bits(bands.FogEnd) && expected.lightId == bands.lightId && expected.params == bands.params);
        }
    }

    // The covers.
    now.covers += state.coverCount > DayNight::LightState::COVERS;
    const uint32_t count = std::min(state.coverCount, DayNight::LightState::COVERS);
    const bool wholeIsNewer = state.newerMap && base && DayNight::MapHasNewerLights(base->map) && baseSets.clear;
    const uint32_t sphereCovers = count - (wholeIsNewer && count ? 1 : 0);
    bool askedIsCovered = false;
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

        for (const auto& column : NOT_GIVEN_COLORS) {
            now.covers += ((cover.given & column.bit) != 0) != ((cover.data.*column.member & 0x00FFFFFF) != 0);
        }
    }

    // The light asked for covers its own middle, and its ring, unless twelve others cover the place more.
    now.covers += state.newerMap && askedIsLit && !askedIsCovered && (middle ? fullSpheres : spheres) < DayNight::LightState::COVERS;

    faults.numbers += now.numbers;
    faults.direction += now.direction;
    faults.rows += now.rows;
    faults.blend += now.blend;
    faults.covers += now.covers;
    faults.base += now.base;
    faults.liquid += now.liquid;

    fprintf(file, "%u %s %08x %s %s %d: light %u set %u skybox %u direct %06x ambient %06x horizon %06x ground %06x fog %06x end %08x shadow %08x sun %08x %08x %08x base %u set %u left %08x covers %u", asked ? asked->id : 0,
        middle ? "middle" : "ring", Bits(progression), weather > 0.0f ? "storm" : "clear", liquidHasLight ? "liquid-light" : underWater ? "under" : "above", liquid, state.lightId, state.paramsId, state.skybox, Hex(state.direct),
        Hex(state.ambient), Hex(state.horizonAmbient), Hex(state.groundAmbient), Hex(state.fog.color), Bits(state.fog.end), Bits(state.shadowOpacity), Bits(state.sunDirection.x), Bits(state.sunDirection.y),
        Bits(state.sunDirection.z), state.baseLight ? state.baseLight->id : 0, state.baseParams ? state.baseParams->id : 0, Bits(state.baseWeight), count);

    for (uint32_t i = 0; i < count; i++) {
        fprintf(file, " %u:%u:%08x:%llx", state.covers[i].light ? state.covers[i].light->id : 0, state.covers[i].params ? state.covers[i].params->id : 0, Bits(state.covers[i].weight),
            static_cast<unsigned long long>(state.covers[i].given));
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

    CountMixedSets(file, map);
    CountJumps(file);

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
    DayNight::DNInfo& info = *DayNight::GetInfo();
    info.farClip = 777.0f;
    DayNight::SetFogMode(0);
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

    Faults faults;
    uint32_t frames = 0;

    for (uint32_t i = 1; i <= lights; i++) {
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
    for (const float weather : { 0.0f, 1.0f }) {
        for (const int32_t liquid : { 0, plainLiquid }) {
            for (const float time : TIMES) {
                Frame(file, faults, nullptr, false, C3Vector(15000.0f, -15000.0f, 900.0f), time, weather, liquid, false);
                frames++;
            }
        }
    }

    // A base light with no set in the tables: the lights of the place are then over the light of a map that has none.
    if (base) {
        LightRow bare = *base;
        std::fill(std::begin(bare.params), std::end(bare.params), 0u);
        DayNight::g_areaLights.m_data[0].m_rec = &bare;

        for (uint32_t i = 0; i <= std::min(lights, 8u); i++) {
            const LightRow* light = i ? DayNight::g_areaLights.m_data[i].m_rec : nullptr;
            const C3Vector place = light ? C3Vector(light->position[0], light->position[1], light->position[2]) : C3Vector(15000.0f, -15000.0f, 900.0f);

            for (const float weather : { 0.0f, 1.0f }) {
                Frame(file, faults, light, light != nullptr, place, 0.5f, weather, 0, false);
                frames++;
            }
        }

        DayNight::g_areaLights.m_data[0].m_rec = base;
    }

    DayNight::UnloadMap();
    DayNight::g_areaLights.SetCount(0);
    char summary[512];
    snprintf(summary, sizeof(summary), "light of frames: %u frames on map %d, %u lights; faults: %u numbers, %u direction, %u rows, %u blend, %u covers, %u base, %u liquid", frames, map, lights, faults.numbers,
        faults.direction, faults.rows, faults.blend, faults.covers, faults.base, faults.liquid);
    fprintf(file, "%s\n", summary);
    printf("%s\n", summary);
    return fclose(file) == 0 && faults.All() == 0;
}
