// The light on the ground of the newer maps: for our programs that draw it, and for those that draw this light into pictures of the
// screen for the programs of others. After GroundRecords.h and g_push.

/// For Shadow.hlsli: the ground is never between inside and outside.
bool IsBuilding() {
    return false;
}

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Light.hlsli"
#include "engine/graphics/device/world-programs/Shadow.hlsli"

/// What linear light is to a color.
static const float GROUND_GAMMA = 2.2;
/// The numbers of the lamps of a chunk take a byte each: this one is no lamp.
static const uint GROUND_NO_LAMP = 0xFF;
static const uint GROUND_NO_LAMPS = 0xFFFFFFFF;

/// The local lights a chunk receives: of those of the view the nearest to its middle, as the ground of the older maps. With all of them
/// a place with many lamps would be brighter.
/// @param most    of them, GXVK_GROUND_MOST_LAMPS at most
/// @param middle  of the box around the chunk: one place for all of its vertices, or those of one triangle would have different lights
/// @return        their numbers among those of the view, for LampsReceived; GROUND_NO_LAMPS in x for none
uint2 NearestLamps(LightGpu light, uint most, float3 middle) {
    uint nearest[GXVK_GROUND_MOST_LAMPS] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    float distances[GXVK_GROUND_MOST_LAMPS] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    const uint there = min(light.localCount, GROUND_NO_LAMP);
    const uint count = min(there, min(most, GXVK_GROUND_MOST_LAMPS));
    uint i;

    for (i = 0; i < there; i++) {
        const float3 away = GetLocalLight(light.firstLocal + i).position - middle;
        uint number = i;
        float distance = dot(away, away);

        for (uint j = 0; j < count; j++) {
            if (j >= i || distance < distances[j]) {
                const uint otherNumber = nearest[j];
                const float otherDistance = distances[j];
                nearest[j] = number;
                distances[j] = distance;
                number = otherNumber;
                distance = otherDistance;

                if (j >= i) {
                    break;
                }
            }
        }
    }

    uint2 lamps = uint2(GROUND_NO_LAMPS, GROUND_NO_LAMPS);

    for (i = 0; i < count; i++) {
        const uint shift = i % 4 * 8;
        lamps[i / 4] = (lamps[i / 4] & ~(0xFFu << shift)) | nearest[i] << shift;
    }

    return lamps;
}

/// The local lights on one point, in linear light. What one of them gives on what the client lights without that is brought to it as a
/// whole: alone, a lamp shows on the ground as on the models and the buildings around.
/// @param lamps   of NearestLamps
/// @param normal  of length 1
float3 LampsReceived(LightGpu light, uint2 lamps, float3 position, float3 normal) {
    float3 sum = float3(0.0, 0.0, 0.0);

    for (uint i = 0; i < GXVK_GROUND_MOST_LAMPS; i++) {
        const uint number = lamps[i / 4] >> i % 4 * 8 & 0xFF;

        if (number == GROUND_NO_LAMP) {
            break;
        }

        sum += pow(max(LocalLightReceived(GetLocalLight(light.firstLocal + number), position, normal), 0.0), GROUND_GAMMA);
    }

    return sum;
}

/// Where the ground is in the shadow maps.
/// @param normal  of length 1
ShadowPlace FindGroundShadow(uint number, float3 position, float3 normal, float distance) {
    ShadowPlace place = FindShadow(number, position, normal, distance);
    // The ground of the older maps has its shadows on slopes along the light too, and at every height.
    place.band0Height.w = 0.0;
    place.band1Facing.w = 1.2;
    return place;
}
