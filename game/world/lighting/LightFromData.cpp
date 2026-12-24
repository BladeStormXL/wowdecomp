#include "game/world/lighting/LightFromData.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/storm.h"
#include "game/data/tables/ClientTables.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/LightState.h"
#include "game/world/map/WorldFileNames.h"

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
/** The maps whose lights are rows of the newer table, in order. */
std::vector<int32_t> s_newerMaps;
/** The model of each skybox of the newer file that was asked for, an empty text for none. */
std::unordered_map<const LightSkyboxRow*, std::string> s_models;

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

/** The rows around a time, and how far the time is from the first to the second. */
struct Around {
    const LightDataRow* before;
    const LightDataRow* after;
    float t;

    CImVector Color(uint32_t LightDataRow::* member) const {
        const Rgb from = ColorOf(this->before->*member);
        const Rgb to = ColorOf(this->after->*member);
        return Pack(Byte(Mix(from.r, to.r, this->t)), Byte(Mix(from.g, to.g, this->t)), Byte(Mix(from.b, to.b, this->t)));
    }

    float Number(float LightDataRow::* member) const {
        return Mix(this->before->*member, this->after->*member, this->t);
    }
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
        around.t = span > 0.0f ? elapsed / span : 0.0f;
    }

    return around;
}

uint32_t MixColor(uint32_t from, uint32_t to, float t) {
    const Rgb a = ColorOf(from);
    const Rgb b = ColorOf(to);
    return static_cast<uint32_t>(Byte(Mix(a.r, b.r, t))) << 16 | static_cast<uint32_t>(Byte(Mix(a.g, b.g, t))) << 8 | Byte(Mix(a.b, b.b, t));
}

/** The columns of LightData at a time, as the rows have them: see LightCover. */
LightDataRow MixRows(const Around& rows, float time) {
    static constexpr uint32_t LightDataRow::* COLORS[] = {
        &LightDataRow::direct, &LightDataRow::ambient, &LightDataRow::skyTop, &LightDataRow::skyMiddle, &LightDataRow::skyBand1, &LightDataRow::skyBand2, &LightDataRow::skySmog,
        &LightDataRow::skyFog, &LightDataRow::sun, &LightDataRow::cloudSun, &LightDataRow::cloudEmissive, &LightDataRow::cloudLayer1Ambient, &LightDataRow::cloudLayer2Ambient,
        &LightDataRow::oceanClose, &LightDataRow::oceanFar, &LightDataRow::riverClose, &LightDataRow::riverFar, &LightDataRow::shadowOpacity, &LightDataRow::horizonAmbient,
        &LightDataRow::groundAmbient, &LightDataRow::endFog, &LightDataRow::sunFog, &LightDataRow::fogHeightColor, &LightDataRow::endFogHeightColor,
    };
    static constexpr float LightDataRow::* NUMBERS[] = {
        &LightDataRow::fogEnd, &LightDataRow::fogScaler, &LightDataRow::fogDensity, &LightDataRow::fogHeight, &LightDataRow::fogHeightScaler, &LightDataRow::fogHeightDensity,
        &LightDataRow::fogZScalar, &LightDataRow::mainFogStartDist, &LightDataRow::mainFogEndDist, &LightDataRow::sunFogAngle, &LightDataRow::cloudDensity,
        &LightDataRow::endFogDistance, &LightDataRow::fogStartOffset, &LightDataRow::sunFogStrength,
    };

    // The files and the columns nothing names yet do not mix: those of the nearer row.
    LightDataRow mixed = rows.t < 0.5f ? *rows.before : *rows.after;
    mixed.id = rows.before->id;
    mixed.paramsId = rows.before->paramsId;
    mixed.time = static_cast<uint32_t>(time);

    for (const auto member : COLORS) {
        mixed.*member = MixColor(rows.before->*member, rows.after->*member, rows.t);
    }

    for (const auto member : NUMBERS) {
        mixed.*member = Mix(rows.before->*member, rows.after->*member, rows.t);
    }

    for (uint32_t i = 0; i < 4; i++) {
        mixed.fogHeightCoefficients[i] = Mix(rows.before->fogHeightCoefficients[i], rows.after->fogHeightCoefficients[i], rows.t);
        mixed.mainFogCoefficients[i] = Mix(rows.before->mainFogCoefficients[i], rows.after->mainFogCoefficients[i], rows.t);
        mixed.heightDensityFogCoefficients[i] = Mix(rows.before->heightDensityFogCoefficients[i], rows.after->heightDensityFogCoefficients[i], rows.t);
    }

    return mixed;
}

bool Black(CImVector color) {
    return !color.r && !color.g && !color.b;
}

CImVector Scaled(CImVector color, float scale) {
    return Pack(Byte(color.r * scale / 255.0f), Byte(color.g * scale / 255.0f), Byte(color.b * scale / 255.0f));
}

/** The colour with its strongest part at 255. */
CImVector Peak(CImVector color) {
    const uint8_t top = std::max({ color.r, color.g, color.b });
    return top ? Scaled(color, 255.0f / top) : color;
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

    for (const LightDataRow& row : g_lightDataTable.Rows()) {
        // The time is in the low half of its field; the files have one more bit set above it on every row.
        s_stamps.push_back({ row.paramsId, row.time & 0xFFFF, &row });
    }

    std::stable_sort(s_stamps.begin(), s_stamps.end(), [](const Stamp& a, const Stamp& b) { return a.paramsId != b.paramsId ? a.paramsId < b.paramsId : a.time < b.time; });

    for (const LightRow& row : g_lightTable.Rows()) {
        if (g_lightTable.KindOf(row) == Formats::SourceKind::Modern) {
            s_newerMaps.push_back(row.map);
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

    if (MapHasNewerLights(light.map)) {
        if (const LightParamsRow* params = g_lightParamsTable.FindOf(Formats::SourceKind::Modern, id)) {
            return params;
        }
    }

    return g_lightParamsTable.Find(id);
}

const LightSkyboxRow* DayNight::SkyboxOfParams(const LightParamsRow& params) {
    if (!params.lightSkyboxId) {
        return nullptr;
    }

    if (g_lightParamsTable.KindOf(params) == Formats::SourceKind::Modern) {
        if (const LightSkyboxRow* skybox = g_lightSkyboxTable.FindOf(Formats::SourceKind::Modern, params.lightSkyboxId)) {
            return skybox;
        }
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

uint32_t DayNight::LightCoversAt(const C3Vector& place, int32_t time, uint32_t set, LightCover* out, uint32_t max) {
    const float now = std::fmod(std::max(static_cast<float>(time), 0.0f), HALF_MINUTES_OF_A_DAY);
    uint32_t count = 0;
    const auto fill = [&](LightCover& cover, const LightRow& light, float weight) {
        cover = LightCover();
        cover.light = &light;
        cover.weight = weight;
        cover.params = ParamsOfLight(light, set);

        if (!cover.params) {
            return;
        }

        cover.skybox = SkyboxOfParams(*cover.params);
        const std::span<const Stamp> stamps = g_lightParamsTable.KindOf(*cover.params) == Formats::SourceKind::Modern ? StampsOf(cover.params->id) : std::span<const Stamp>();

        if (!stamps.empty()) {
            cover.hasData = true;
            cover.data = MixRows(RowsAround(stamps, now), now);
        }
    };

    if (max == 0 || DayNight::g_areaLights.m_count == 0) {
        return 0;
    }

    // The spheres, the one that covers the place most first; one place is kept for the light of the whole map.
    const uint32_t room = max - 1;

    for (uint32_t i = 1; i < DayNight::g_areaLights.m_count; i++) {
        const LightRow* light = DayNight::g_areaLights.m_data[i].m_rec;

        if (!MapHasNewerLights(light->map)) {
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

        fill(out[at], *light, weight);
        count = std::min(count + 1, room);
    }

    const LightRow* whole = DayNight::g_areaLights.m_data[0].m_rec;

    if (whole && MapHasNewerLights(whole->map)) {
        fill(out[count++], *whole, 1.0f);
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
    light->diffuse = rows.Color(&LightDataRow::direct);
    light->ambient = rows.Color(&LightDataRow::ambient);

    // A row that gives no ambient for the horizon or the ground means the ambient itself.
    light->horizonAmbient = rows.Color(&LightDataRow::horizonAmbient);
    light->groundAmbient = rows.Color(&LightDataRow::groundAmbient);

    if (Black(light->horizonAmbient)) {
        light->horizonAmbient = light->ambient;
    }

    if (Black(light->groundAmbient)) {
        light->groundAmbient = light->ambient;
    }

    // The sky: a row leaves the colours of the dome at 0 where a skybox or the fog is to show. The dome of this client
    // is drawn all the same: it then takes the colour of the fog, so the horizon meets the fog without a seam, or the
    // ambient when the fog is black too.
    const CImVector fog = rows.Color(&LightDataRow::skyFog);
    const CImVector skyFallback = Black(fog) ? light->ambient : fog;
    static constexpr uint32_t LightDataRow::* SKY[] = { &LightDataRow::skyTop, &LightDataRow::skyMiddle, &LightDataRow::skyBand1, &LightDataRow::skyBand2, &LightDataRow::skySmog };

    for (uint32_t i = 0; i < std::size(SKY); i++) {
        light->skyColors[i] = rows.Color(SKY[i]);

        if (Black(light->skyColors[i])) {
            light->skyColors[i] = skyFallback;
        }
    }

    light->skyColors[5] = fog;

    // The shadows: the red of the colour is their opacity, and 0 is "none given", not "no shadow".
    const uint8_t shadow = rows.Color(&LightDataRow::shadowOpacity).r;
    const uint8_t opacity = shadow ? shadow : SHADOW_OPACITY;
    light->ShadowOpacity = Pack(opacity, opacity, opacity);

    // The sun and the clouds: a row leaves them at 0 when its sun is in the skybox. The sun then has the colour of the
    // light it casts, at full strength, and the lit side of a cloud the light itself. The shades of the clouds keep
    // their values: 0 is common in the 3.3.5 bands as well.
    const CImVector sun = rows.Color(&LightDataRow::sun);
    const CImVector cloudSun = rows.Color(&LightDataRow::cloudSun);
    light->sunCloudColors[0] = Black(sun) ? Peak(light->diffuse) : sun;
    light->sunCloudColors[1] = Black(cloudSun) ? light->diffuse : cloudSun;
    light->sunCloudColors[2] = rows.Color(&LightDataRow::cloudEmissive);
    light->sunCloudColors[3] = rows.Color(&LightDataRow::cloudLayer1Ambient);
    light->sunCloudColors[4] = rows.Color(&LightDataRow::cloudLayer2Ambient);

    // The water: a colour at 0 would draw black water. The far colour then follows the fog, the near one is darker.
    static constexpr uint32_t LightDataRow::* WATER[] = { &LightDataRow::oceanClose, &LightDataRow::oceanFar, &LightDataRow::riverClose, &LightDataRow::riverFar };

    for (uint32_t i = 0; i < std::size(WATER); i++) {
        light->waterColors[i] = rows.Color(WATER[i]);

        if (Black(light->waterColors[i])) {
            light->waterColors[i] = (i & 1) ? fog : Scaled(fog, 0.6f);
        }
    }

    // The fog, as one distance and where it starts: the end the row gives, else the end of its main fog, else a
    // distance made of its density. The rest of what a row says of its fog is not drawn yet.
    const float fogEnd = rows.Number(&LightDataRow::fogEnd);
    const float mainFogEnd = rows.Number(&LightDataRow::mainFogEndDist);
    const float fogDensity = rows.Number(&LightDataRow::fogDensity);
    const float fogScaler = rows.Number(&LightDataRow::fogScaler);
    light->FogEnd = fogEnd > 0.0f ? fogEnd : mainFogEnd > 0.0f ? mainFogEnd : std::clamp(fogDensity > 0.0f ? 1000.0f / fogDensity : 1500.0f, 40.0f, 1500.0f);
    light->fogStartMul = fogScaler > 0.0f && fogScaler < 0.999f ? fogScaler : 0.2f;
    light->fogRate = 1.0f;
    light->floatBand2 = 1.0f;
    light->cloudDensity = rows.Number(&LightDataRow::cloudDensity);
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
