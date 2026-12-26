#include "tools/render-bench/Light.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "engine/math/cmath.h"
#include "engine/storm/storm.h"
#include "game/data/dbc/DBClient.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/LightFromData.h"
#include "game/world/lighting/LightState.h"

// See Light.h: the light of named places, beside a second way to work it out.

namespace {

constexpr float DAY = 2880.0f;

/**
 * The second way: the rows of the newer tables alone, read with a rule that is not the one of the day and night code.
 * Of the spheres of the map the one that covers the place most is the light; where it covers it in part, it is mixed
 * over the light of the whole map when the map has one, and stands alone when it has none. A place no sphere reaches
 * has the light of the whole map, or nothing. Colours are mixed as numbers from 0 to 1 and never rounded on the way.
 */
struct RuleLight {
    bool valid = false;
    uint32_t lightId = 0;
    uint32_t paramsId = 0;
    float direct[3] = {}, ambient[3] = {}, horizon[3] = {}, ground[3] = {}, fog[3] = {};
    float fogEnd = 0.0f, mainFogEnd = 0.0f, fogDensity = 0.0f;

    /** What the fog leaves of a colour at a distance: by the density, or by a line to the end when there is none. */
    float Left(float distance) const {
        if (this->fogDensity > 0.0f) {
            return std::exp(-this->fogDensity / 1000.0f * distance);
        }

        const float end = this->fogEnd > 0.0f ? this->fogEnd : this->mainFogEnd > 0.0f ? this->mainFogEnd : 1500.0f;
        return std::clamp((end - distance) / (end * 0.8f), 0.0f, 1.0f);
    }
};

/** What the fog of the day and night code leaves of a colour at a distance, as the programs of the world draw it. */
float LeftBy(const DayNight::CurrentLight& light, float distance) {
    const float end = std::min(light.FogEnd, DayNight::GetInfo()->farClip);
    return std::pow(std::clamp((end - distance) / (end - end * light.fogStartMul), 0.0f, 1.0f), light.fogRate);
}

void SetColor(float* out, uint32_t value) {
    out[0] = static_cast<float>((value >> 16) & 0xFF) / 255.0f;
    out[1] = static_cast<float>((value >> 8) & 0xFF) / 255.0f;
    out[2] = static_cast<float>(value & 0xFF) / 255.0f;
}

RuleLight OfRow(const LightDataRow& row) {
    RuleLight light;
    SetColor(light.direct, row.direct);
    SetColor(light.ambient, row.ambient);
    SetColor(light.horizon, row.horizonAmbient);
    SetColor(light.ground, row.groundAmbient);
    SetColor(light.fog, row.skyFog);
    light.fogEnd = row.fogEnd;
    light.mainFogEnd = row.mainFogEndDist;
    light.fogDensity = row.fogDensity;
    return light;
}

void MixInto(RuleLight& light, const RuleLight& target, float t) {
    const auto mix = [t](float& from, float to) { from = from + (to - from) * t; };

    for (int32_t i = 0; i < 3; i++) {
        mix(light.direct[i], target.direct[i]);
        mix(light.ambient[i], target.ambient[i]);
        mix(light.horizon[i], target.horizon[i]);
        mix(light.ground[i], target.ground[i]);
        mix(light.fog[i], target.fog[i]);
    }

    mix(light.fogEnd, target.fogEnd);
    mix(light.mainFogEnd, target.mainFogEnd);
    mix(light.fogDensity, target.fogDensity);
}

bool RuleOfParams(uint32_t paramsId, float time, RuleLight& out) {
    std::vector<const LightDataRow*> stamps;

    for (const LightDataRow& row : g_lightDataTable.Rows()) {
        if (row.paramsId == paramsId) {
            stamps.push_back(&row);
        }
    }

    if (stamps.empty()) {
        return false;
    }

    const auto timeOf = [](const LightDataRow* row) { return static_cast<float>(row->time & 0xFFFF); };
    std::stable_sort(stamps.begin(), stamps.end(), [&](const LightDataRow* a, const LightDataRow* b) { return timeOf(a) < timeOf(b); });
    const LightDataRow* before = stamps.back();
    const LightDataRow* after = stamps.front();

    for (const LightDataRow* stamp : stamps) {
        if (timeOf(stamp) <= time) {
            before = stamp;
        }

        if (timeOf(stamp) > time) {
            after = stamp;
            break;
        }
    }

    out = OfRow(*before);

    if (before != after) {
        const float from = timeOf(before);
        const float to = timeOf(after);
        const float span = to > from ? to - from : to + DAY - from;
        const float elapsed = time >= from ? time - from : time + DAY - from;
        MixInto(out, OfRow(*after), span > 0.0f ? elapsed / span : 0.0f);
    }

    out.paramsId = paramsId;
    return true;
}

/** The rows of the newer Light table on a map, those that lost their id to a row of the 3.3.5 file too. */
std::vector<const LightRow*> NewerLights(int32_t map) {
    std::vector<const LightRow*> lights;

    for (const LightRow& row : g_lightTable.Rows()) {
        if (row.map == map && g_lightTable.KindOf(row) == Formats::SourceKind::Modern) {
            lights.push_back(&row);
        }
    }

    for (const LightRow& row : g_lightTable.Shadowed()) {
        if (row.map == map && g_lightTable.KindOf(row) == Formats::SourceKind::Modern) {
            lights.push_back(&row);
        }
    }

    return lights;
}

RuleLight RuleAt(int32_t map, const C3Vector& place, float time) {
    RuleLight out;
    const LightRow* best = nullptr;
    const LightRow* global = nullptr;
    float bestWeight = 0.0f;

    for (const LightRow* light : NewerLights(map)) {
        if (light->position[0] == 0.0f && light->position[1] == 0.0f && light->position[2] == 0.0f) {
            global = light;
            continue;
        }

        const float dx = place.x - light->position[0], dy = place.y - light->position[1], dz = place.z - light->position[2];
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        float weight = 0.0f;

        if (distance <= light->falloffStart) {
            weight = 1.0f;
        } else if (distance < light->falloffEnd && light->falloffEnd > light->falloffStart) {
            weight = 1.0f - (distance - light->falloffStart) / (light->falloffEnd - light->falloffStart);
        }

        if (weight > bestWeight) {
            bestWeight = weight;
            best = light;
        }
    }

    if (bestWeight >= 1.0f || (bestWeight > 0.0f && !global)) {
        if (!RuleOfParams(best->params[0], time, out)) {
            return out;
        }

        out.lightId = best->id;
    } else if (bestWeight > 0.0f) {
        if (!RuleOfParams(global->params[0], time, out)) {
            return out;
        }

        out.lightId = global->id;
        RuleLight sphere;

        if (RuleOfParams(best->params[0], time, sphere)) {
            MixInto(out, sphere, bestWeight);

            if (bestWeight >= 0.5f) {
                out.lightId = best->id;
                out.paramsId = best->params[0];
            }
        }
    } else if (global) {
        if (!RuleOfParams(global->params[0], time, out)) {
            return out;
        }

        out.lightId = global->id;
    } else {
        return out;
    }

    out.valid = true;
    return out;
}

struct Place {
    std::string name;
    C3Vector at;
};

/** Ten places of a map: the middle and the ring of its first spheres, then points away from them. */
std::vector<Place> PlacesOf(int32_t map) {
    std::vector<Place> places;

    for (const LightRow& light : g_lightTable.Rows()) {
        if (light.map != map || (light.position[0] == 0.0f && light.position[1] == 0.0f && light.position[2] == 0.0f) || places.size() >= 10) {
            continue;
        }

        const C3Vector middle(light.position[0], light.position[1], light.position[2]);
        places.push_back({ "the middle of light " + std::to_string(light.id), middle });
        places.push_back({ "the ring of light " + std::to_string(light.id), C3Vector(middle.x + (light.falloffStart + light.falloffEnd) * 0.5f, middle.y, middle.z) });
    }

    for (uint32_t i = 0; places.size() < 10; i++) {
        places.push_back({ "a point away from the lights, number " + std::to_string(i + 1), C3Vector(9000.0f + i * 700.0f, -9000.0f - i * 700.0f, 300.0f) });
    }

    return places;
}

uint32_t Hex(const float* color) {
    const auto byte = [](float value) { return static_cast<uint32_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
    return byte(color[0]) << 16 | byte(color[1]) << 8 | byte(color[2]);
}

uint32_t Hex(CImVector color) {
    return static_cast<uint32_t>(color.r) << 16 | static_cast<uint32_t>(color.g) << 8 | color.b;
}

int32_t Apart(uint32_t a, uint32_t b) {
    int32_t most = 0;

    for (int32_t shift = 0; shift < 24; shift += 8) {
        most = std::max(most, std::abs(static_cast<int32_t>((a >> shift) & 0xFF) - static_cast<int32_t>((b >> shift) & 0xFF)));
    }

    return most;
}

/** The lights of the newer table that cover the place, each with what its rows give. */
void WriteCovers(FILE* file, const C3Vector& at, int32_t time) {
    DayNight::LightCover covers[DayNight::LightState::COVERS];
    const uint32_t count = DayNight::LightCoversAt(at, time, false, covers, DayNight::LightState::COVERS);

    for (uint32_t i = 0; i < count; i++) {
        const DayNight::LightCover& cover = covers[i];
        const LightDataRow& data = cover.data;
        fprintf(file, "    covers: light %u weight %.4f set %u skybox %u", cover.light->id, cover.weight, cover.params ? cover.params->id : 0, cover.skybox ? cover.skybox->id : 0);

        if (!cover.hasData) {
            fputs(", no LightData row\n", file);
            continue;
        }

        fprintf(file, ", LightData %u: direct %06x ambient %06x horizon %06x ground %06x sky fog %06x end fog %06x fog height %06x end fog height %06x sun %06x sun fog %06x; fog end %g density %g height %g "
            "height scaler %g height density %g; height coefficients %g %g %g %g; end fog distance %g; sun fog angle %g strength %g; main fog %g to %g; start offset %g; z scalar %g; cloud density %g; "
            "grading %u darker %u; shadow %06x; sun attenuation %g to %g; override sun %g %g %g; sun polar %g azimuth %g; ssao %u; flags %x\n",
            data.id, data.direct, data.ambient, data.horizonAmbient, data.groundAmbient, data.skyFog, data.endFog, data.fogHeightColor, data.endFogHeightColor, data.sun, data.sunFog, data.fogEnd,
            data.fogDensity, data.fogHeight, data.fogHeightScaler, data.fogHeightDensity, data.fogHeightCoefficients[0], data.fogHeightCoefficients[1], data.fogHeightCoefficients[2],
            data.fogHeightCoefficients[3], data.endFogDistance, data.sunFogAngle, data.sunFogStrength, data.mainFogStartDist, data.mainFogEndDist, data.fogStartOffset, data.fogZScalar, data.cloudDensity,
            data.colorGradingFile, data.darkerColorGradingFile, data.shadowOpacity, cover.params->sunAttenuationStart, cover.params->sunAttenuationEnd, cover.params->overrideSunPosition[0],
            cover.params->overrideSunPosition[1], cover.params->overrideSunPosition[2], cover.params->sunPolar, cover.params->sunAzimuth, cover.params->ssaoSettingsId, cover.params->flags);
    }

    if (!count) {
        fputs("    covers: no light of the newer table\n", file);
    }
}

int32_t MapOf(const std::string& name) {
    if (!name.empty() && name.find_first_not_of("0123456789") == std::string::npos) {
        return atoi(name.c_str());
    }

    for (int32_t i = 0; i < g_mapDB.GetNumRecords(); i++) {
        const MapRec* map = g_mapDB.GetRecordByIndex(i);

        if (!SStrCmpI(map->m_Directory, name.c_str(), STORM_MAX_STR)) {
            return map->m_ID;
        }
    }

    return -1;
}

} // namespace

bool LightPlacesWrite(const char* path, const char* maps) {
    static const uint32_t HOURS[] = { 0, 6, 12, 18 };

    FILE* file = fopen(path, "wb");

    if (!file) {
        return false;
    }

    DayNight::DNInfo& info = *DayNight::GetInfo();
    info.stormBlend = 0.0f;
    info.farClip = 777.0f;
    uint32_t asked = 0, same = 0, close = 0, ruleNone = 0, dense = 0, fogClose = 0;
    std::string list = maps;

    for (size_t start = 0; start <= list.size();) {
        const size_t end = std::min(list.find(',', start), list.size());
        std::string name = list.substr(start, end - start);
        start = end + 1;
        // A map may name one more place: map@x;y;z.
        C3Vector point;
        const size_t mark = name.find('@');
        const bool hasAsked = mark != std::string::npos && sscanf(name.c_str() + mark + 1, "%f;%f;%f", &point.x, &point.y, &point.z) == 3;
        name = name.substr(0, mark);
        const int32_t map = MapOf(name);

        if (map < 0) {
            fprintf(file, "map %s: not in the table of maps\n", name.c_str());
            continue;
        }

        DayNight::LightLoad(DayNight::g_areaLights, map);
        const LightRow* whole = DayNight::g_areaLights.m_data[0].m_rec;
        fprintf(file, "map %d (%s): %u spheres, %u of them rows of the newer table; the light of the whole map is light %u%s\n", map, name.c_str(), DayNight::g_areaLights.m_count - 1,
            static_cast<uint32_t>(NewerLights(map).size()), whole ? whole->id : 0, whole && whole->map != map ? ", the light of a map without one" : "");

        if (!whole) {
            continue;
        }

        std::vector<Place> places = PlacesOf(map);

        if (hasAsked) {
            places.insert(places.begin(), { "the place asked for", point });
        }

        for (const Place& place : places) {
            for (const uint32_t hour : HOURS) {
                info.dayProgression = static_cast<float>(hour) / 24.0f;
                info.lightRefPos = place.at;
                const int32_t time = CMath::fint_(info.dayProgression * DAY - 0.5f);
                const LightParamsRow* params = DayNight::GetLightParams(whole, 0);
                fprintf(file, "  %s (%.1f %.1f %.1f) at %02u:00\n", place.name.c_str(), place.at.x, place.at.y, place.at.z, hour);

                if (!params) {
                    fputs("    client: the light of the whole map names no set\n", file);
                    continue;
                }

                // The fog in its two shapes: a line, as on the maps under 530, and a curve to the far clip.
                DayNight::CurrentLight lights[2];

                for (const int32_t mode : { 0, 1 }) {
                    DayNight::SetFogMode(mode);
                    DayNight::CalcColors(time, &lights[mode], params);
                    lights[mode].lightId = whole->id;
                    DayNight::DoAreaLights(&lights[mode], 0);
                }

                const DayNight::CurrentLight& light = lights[1];
                const RuleLight rule = RuleAt(map, place.at, std::fmod(std::max(static_cast<float>(time), 0.0f), DAY));
                fprintf(file, "    client: light %5u set %5u direct %06x ambient %06x horizon %06x ground %06x fog %06x, skybox %u\n", light.lightId, light.paramsId, Hex(light.diffuse),
                    Hex(light.ambient), Hex(light.horizonAmbient), Hex(light.groundAmbient), Hex(light.skyColors[5]), light.skyboxes[0].m_row ? light.skyboxes[0].m_id : 0);
                fprintf(file, "    fog given: end %.1f start %.3f for a part of %.3f, density %.2f\n", light.givenFog.end, light.givenFog.startFraction, light.givenFog.endPart, light.givenFog.density);

                for (const int32_t mode : { 0, 1 }) {
                    const DayNight::CurrentLight& fog = lights[mode];
                    fprintf(file, "    fog mode %d: end %.1f start %.3f rate %.3f; left of a colour at 50, 100, 200 and 300 yards: %.2f %.2f %.2f %.2f\n", mode, fog.FogEnd, fog.fogStartMul, fog.fogRate,
                        LeftBy(fog, 50.0f), LeftBy(fog, 100.0f), LeftBy(fog, 200.0f), LeftBy(fog, 300.0f));
                }

                asked++;
                WriteCovers(file, place.at, time);

                if (!rule.valid) {
                    fputs("    rule:   no light\n", file);
                    ruleNone++;
                    continue;
                }

                const int32_t apart = std::max({ Apart(Hex(light.diffuse), Hex(rule.direct)), Apart(Hex(light.ambient), Hex(rule.ambient)), Apart(Hex(light.skyColors[5]), Hex(rule.fog)) });
                fprintf(file, "    rule:   light %5u set %5u direct %06x ambient %06x horizon %06x ground %06x fog %06x; left by the fog: %.2f %.2f %.2f %.2f; the colours are %d of 255 apart at most\n", rule.lightId,
                    rule.paramsId, Hex(rule.direct), Hex(rule.ambient), Hex(rule.horizon), Hex(rule.ground), Hex(rule.fog), rule.Left(50.0f), rule.Left(100.0f), rule.Left(200.0f), rule.Left(300.0f), apart);

                if (rule.fogDensity > 0.0f && light.givenFog.density > 0.0f) {
                    dense++;
                    fogClose += std::fabs(LeftBy(light, 50.0f) - rule.Left(50.0f)) <= 0.05f && std::fabs(LeftBy(light, 100.0f) - rule.Left(100.0f)) <= 0.05f;
                }

                same += apart == 0 && rule.lightId == light.lightId;
                close += apart <= 2;
            }
        }
    }

    // The skyboxes of the newer file: the model each one names, as the sky would ask for it.
    uint32_t skyboxes = 0, withModel = 0;
    const auto skybox = [&](const LightSkyboxRow& row) {
        if (g_lightSkyboxTable.KindOf(row) != Formats::SourceKind::Modern) {
            return;
        }

        char model[MAX_PATH];
        DayNight::SkyboxModel(row, model, sizeof(model));
        fprintf(file, "skybox %u of the newer file%s, flags %x, \"%s\", file %u: %s\n", row.id, g_lightSkyboxTable.Find(row.id) == &row ? "" : " (the 3.3.5 file has the id too)", row.flags, row.name,
            row.model, model[0] ? model : "no model in the archives");
        skyboxes++;
        withModel += model[0] != '\0';
    };

    for (const LightSkyboxRow& row : g_lightSkyboxTable.Rows()) {
        skybox(row);
    }

    for (const LightSkyboxRow& row : g_lightSkyboxTable.Shadowed()) {
        skybox(row);
    }

    printf("skyboxes of the newer file: %u, %u with a model the archives have\n", skyboxes, withModel);
    DayNight::SetFogMode(0);
    DayNight::g_areaLights.SetCount(0);
    printf("fog of places: %u with a density by both rules; the curve of mode 1 leaves the same of a colour at 50 and at 100 yards, to a twentieth, for %u of them\n", dense, fogClose);
    printf("light of places: %u asked; the second rule gives a light for %u of them: %u with the same light and the same colours, %u within 2 of 255\n", asked, asked - ruleNone, same, close);
    fprintf(file, "%u asked; the second rule gives a light for %u of them: %u with the same light and the same colours, %u within 2 of 255\n", asked, asked - ruleNone, same, close);
    return fclose(file) == 0;
}
