#include <cstdint>
#include "engine/math/Color.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/LightIntBandRec.h"
#include "game/world/lighting/LightFromData.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/World.h"

static void GetBandTimeRange(const int32_t* times, int32_t count, int32_t time, int32_t& index, float& t, int32_t& next) {
    next = 0;
    t = 0.0f;
    index = 0;

    if (count <= 0) {
        return;
    }

    do {
        int32_t start = times[index];
        next = (index + 1) % count;
        int32_t end = times[next];

        if (end > start) {
            if (time >= start && time <= end) {
                t = static_cast<float>(time - start) / (end - start);
                return;
            }
        } else if (time <= end || time >= start) {
            end += 2880;

            if (time < start) {
                time += 2880;
            }

            t = static_cast<float>(time - start) / (end - start);
            return;
        }

        index++;
    } while (index < count);
}

CImVector InterpolateIntBand(const LightIntBandRec& rec, int32_t time) {
    CImVector color;

    if (!rec.m_num) {
        *reinterpret_cast<uint32_t*>(&color) = COLOR_BLACK_ARGB;
        return color;
    }

    int32_t index;
    float t;
    int32_t next;
    GetBandTimeRange(rec.m_time, rec.m_num, time, index, t, next);

    const CImVector& from = *reinterpret_cast<const CImVector*>(&rec.m_data[index]);
    const CImVector& to = *reinterpret_cast<const CImVector*>(&rec.m_data[next]);

    int32_t r = CMath::fint_((to.r - from.r) * t + from.r);
    int32_t g = CMath::fint_((to.g - from.g) * t + from.g);
    int32_t b = CMath::fint_((to.b - from.b) * t + from.b);

    *reinterpret_cast<uint32_t*>(&color) = ((((r & 0xFF) | 0xFFFFFF00) << 8 | (g & 0xFF)) << 8) | (b & 0xFF);
    return color;
}

static void TransformMapCoord(LightRow* rec, bool transform) {
    if ((rec->position[0] != 0.0f || rec->position[1] != 0.0f || rec->position[2] != 0.0f) && transform) {
        rec->position[0] *= 1.0f / 36.0f;
        rec->position[1] *= 1.0f / 36.0f;
        rec->position[2] *= 1.0f / 36.0f;
        rec->falloffStart *= 1.0f / 36.0f;
        rec->falloffEnd *= 1.0f / 36.0f;

        float offsetX = 0.0f;
        float offsetY = 0.0f;

        if (!World::MapIsDungeon()) {
            offsetX = 51200.0f / 3.0f;
            offsetY = 51200.0f / 3.0f;
        }

        float x = -(rec->position[0] - offsetY);
        float z = rec->position[1];
        rec->position[0] = -(rec->position[2] - offsetX);
        rec->position[1] = x;
        rec->position[2] = z;
    }
}

static void TransformLights(bool transform) {
    // The rows of the 3.3.5 file only: those of the newer file are in yards and in the axes of the game already.
    for (LightRow& row : g_lightTable.Finish()) {
        if (g_lightTable.KindOf(row) == Formats::SourceKind::Stock) {
            TransformMapCoord(&row, transform);
        }
    }
}

void InitLights(bool transform) {
    TransformLights(transform);
    DayNight::IndexLightData();
}

float DayNight::InterpFloatBand(const LightFloatBandRec* rec, int32_t now, int32_t bandIndex) {
    if (!rec->m_num) {
        return 0.0f;
    }

    float t;
    int32_t lo;
    int32_t hi;
    GetBandTimeRange(rec->m_time, rec->m_num, now, lo, t, hi);

    if (bandIndex) {
        return (rec->m_data[hi] - rec->m_data[lo]) * t + rec->m_data[lo];
    }

    float loValue = rec->m_data[lo] * 0.027777778f;
    return loValue + (0.027777778f * rec->m_data[hi] - loValue) * t;
}
