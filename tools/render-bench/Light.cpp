#include "tools/render-bench/Light.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include "engine/math/cmath.h"
#include "game/data/db/DBClient.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"

// See Light.h.

namespace {

class Random {
    public:
    explicit Random(uint64_t seed) : m_state(seed) {}

    uint32_t Bits() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<uint32_t>(m_state >> 32);
    }

    /** From 0 to 1, 1 left out. */
    float Unit() {
        return static_cast<float>(this->Bits() >> 8) * (1.0f / 0x1000000);
    }

    /** From -1 to 1. */
    float Signed() {
        return this->Unit() * 2.0f - 1.0f;
    }

    uint32_t Below(uint32_t limit) {
        return limit ? this->Bits() % limit : 0;
    }

    private:
    uint64_t m_state;
};

uint32_t Bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

uint32_t Bits(const CImVector& color) {
    uint32_t bits;
    memcpy(&bits, &color, sizeof(bits));
    return bits;
}

/** A light of the table: what a question needs of it. */
struct Source {
    int32_t id;
    C3Vector position;
    float falloffEnd;
    bool everywhere;
};

/** The lights of each map, in the order of the table. */
std::map<int32_t, std::vector<Source>> LightsByMap() {
    std::map<int32_t, std::vector<Source>> maps;

    for (int32_t i = 0; i < g_lightDB.GetNumRecords(); i++) {
        const LightRec* light = g_lightDB.GetRecordByIndex(i);
        const C3Vector position(light->m_gameCoords[0], light->m_gameCoords[1], light->m_gameCoords[2]);
        maps[light->m_continentID].push_back({ light->m_id, position, light->m_gameFalloff.h, position.x == 0.0f && position.y == 0.0f && position.z == 0.0f });
    }

    return maps;
}

std::vector<int32_t> ParamsIds() {
    std::vector<int32_t> ids;

    for (int32_t i = 0; i < g_lightParamsDB.GetNumRecords(); i++) {
        ids.push_back(g_lightParamsDB.GetRecordByIndex(i)->m_id);
    }

    return ids;
}

void WriteBands(FILE* file, const DayNight::CurrentLight& light) {
    fprintf(file, " %08x %08x %08x", Bits(light.ambient), Bits(light.diffuse), Bits(light.ShadowOpacity));

    for (const CImVector& color : light.skyColors) {
        fprintf(file, " %08x", Bits(color));
    }

    for (const CImVector& color : light.sunCloudColors) {
        fprintf(file, " %08x", Bits(color));
    }

    for (const CImVector& color : light.waterColors) {
        fprintf(file, " %08x", Bits(color));
    }

    const float numbers[] = { light.FogEnd, light.fogStartMul, light.fogRate, light.highlightSky, light.glow, light.floatBand2, light.cloudDensity, light.floatBand4, light.floatBand5,
        light.waterShallowAlpha, light.waterDeepAlpha, light.oceanShallowAlpha, light.oceanDeepAlpha };

    for (const float number : numbers) {
        fprintf(file, " %08x", Bits(number));
    }

    for (const DayNight::CurrentLight::SkyboxBlend& skybox : light.skyboxes) {
        fprintf(file, " %u:%08x", skybox.m_id, Bits(skybox.m_weight));
    }

    fprintf(file, " %u:%08x", light.cloudTypeId, Bits(light.cloudWeight));
}

/** The bands of one set of parameters, with no place. */
void AskParams(FILE* file, int32_t paramsId, int32_t time) {
    const auto* params = g_lightParamsDB.GetRecord(paramsId);

    if (!params) {
        fputs(" none", file);
        return;
    }

    DayNight::CurrentLight light;
    DayNight::CalcColors(time, &light, params);
    WriteBands(file, light);
}

/** The light of the place the day and night information names, as DayNight::SetColors works it out over the ground. */
void AskPlace(FILE* file, int32_t underwater) {
    DayNight::DNInfo& info = *DayNight::GetInfo();
    const auto* global = DayNight::g_areaLights.m_data[0].m_rec;
    const float progression = info.dayProgression * 2880.0f;
    const int32_t time = CMath::fint_(progression - 0.5f);
    const auto* params = global ? DayNight::GetLightParams(global, underwater != 0) : nullptr;
    const auto* stormParams = global ? DayNight::GetLightParams(global, (underwater != 0) + 2) : nullptr;

    if (!params || (info.stormBlend > 0.0f && !stormParams)) {
        info.ClearZoneLights();
        fputs(" none", file);
        return;
    }

    DayNight::CurrentLight light;
    DayNight::CalcColors(time, &light, params);

    if (info.stormBlend > 0.0f) {
        DayNight::CurrentLight storm;
        DayNight::CalcColors(time, &storm, stormParams);
        DayNight::BlendColors(&light, &storm, info.stormBlend);
    }

    DayNight::DoAreaLights(&light, underwater);
    WriteBands(file, light);

    info.bands = light;
    DayNight::SetLightColors();
    fprintf(file, " | %08x %08x %08x %08x %08x %08x %08x %08x %08x", Bits(info.light0.diffuse), Bits(info.light0.ambient), Bits(info.light0.mid0), Bits(info.light0.mid1),
        Bits(info.light1.diffuse), Bits(info.light1.ambient), Bits(info.light1.mid0), Bits(info.light1.mid1), Bits(info.shadowColor));
    fprintf(file, " %08x %08x %08x", Bits(info.light1.desaturatedAmbient.x), Bits(info.light1.desaturatedAmbient.y), Bits(info.light1.desaturatedAmbient.z));
}

} // namespace

bool LightAnswersWrite(const char* path, uint32_t count) {
    static const float FAR_CLIPS[] = { 177.0f, 350.0f, 777.0f, 1277.0f };

    FILE* file = fopen(path, "wb");

    if (!file) {
        return false;
    }

    const std::map<int32_t, std::vector<Source>> maps = LightsByMap();
    const std::vector<int32_t> paramsIds = ParamsIds();
    size_t lights = 0;

    for (const auto& [map, sources] : maps) {
        lights += sources.size() + 1;
    }

    DayNight::DNInfo& info = *DayNight::GetInfo();
    Random random(0xD1B54A32D192ED03ull);
    uint32_t question = 0;
    uint64_t owed = 0;

    for (const auto& [map, sources] : maps) {
        // Each map gets its share of the questions, by the number of its lights.
        owed += static_cast<uint64_t>(count) * (sources.size() + 1);
        const uint32_t share = static_cast<uint32_t>(owed / lights);
        owed %= lights;
        DayNight::LightLoad(DayNight::g_areaLights, map);

        for (uint32_t i = 0; i < share; i++, question++) {
            const Source& source = sources[random.Below(static_cast<uint32_t>(sources.size()))];
            C3Vector place;

            if (source.everywhere || random.Below(10) < 3) {
                place = C3Vector(random.Signed() * 17000.0f, random.Signed() * 17000.0f, random.Unit() * 2500.0f - 500.0f);
            } else {
                const float reach = source.falloffEnd * random.Unit() * 1.3f;
                place = C3Vector(source.position.x + random.Signed() * reach, source.position.y + random.Signed() * reach, source.position.z + random.Signed() * reach);
            }

            const float progression = random.Unit();
            const float storm = random.Below(3) ? 0.0f : random.Unit();
            const int32_t underwater = random.Below(4) == 0;
            const int32_t fogMode = static_cast<int32_t>(random.Below(2));
            const float farClip = FAR_CLIPS[random.Below(4)];

            info.dayProgression = progression;
            info.stormBlend = storm;
            info.lightRefPos = place;
            info.farClip = farClip;
            DayNight::SetFogMode(fogMode);
            fprintf(file, "%u %d %08x %08x %08x %08x %08x %d %d %08x", question, map, Bits(place.x), Bits(place.y), Bits(place.z), Bits(progression), Bits(storm), underwater, fogMode, Bits(farClip));

            if (question % 16 == 15 && !paramsIds.empty()) {
                const int32_t paramsId = paramsIds[random.Below(static_cast<uint32_t>(paramsIds.size()))];
                fprintf(file, " p%d", paramsId);
                AskParams(file, paramsId, CMath::fint_(progression * 2880.0f - 0.5f));
            } else {
                if (question % 8 == 3) {
                    // Zone lights, as a map's own light list tells them: one or two lights of the map, with how far in the place is.
                    for (uint32_t zone = 0, zones = 1 + random.Below(2); zone < zones; zone++) {
                        const Source& other = sources[random.Below(static_cast<uint32_t>(sources.size()))];
                        const float depth = random.Unit() * 120.0f;
                        info.AddZoneLight(other.id, depth);
                        fprintf(file, " z%d:%08x", other.id, Bits(depth));
                    }
                }

                AskPlace(file, underwater);
            }

            fputc('\n', file);
        }
    }

    DayNight::g_areaLights.SetCount(0);
    DayNight::SetFogMode(0);
    printf("light: %u questions on %u maps\n", question, static_cast<uint32_t>(maps.size()));
    return fclose(file) == 0;
}
