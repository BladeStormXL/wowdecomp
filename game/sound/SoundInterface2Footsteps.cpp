#include <cstddef>
#include <cstdint>
#include "game/sound/SoundInterface2Footsteps.h"
#include "engine/console/ConsoleVar.h"
#include "game/data/dbc/DBClient.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/Units.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/SoundInterface2.h"

static const float MaximumFoostepDistance = 20.0f;

static HASHKEY_NONE s_footstepKey;

static TSHashTable<FOOTSTEPSNDCACHE, HASHKEY_NONE> s_footstepSounds;

bool Units::IsActivePlayer(Unit unit) {
    return unit->m_obj->m_guid == ClntObjMgrGetActivePlayer();
}

void SI2::FreeFootstepSounds() {
    s_footstepSounds.Clear();
}

static uint32_t GetFootstepSound(int32_t terrainType, int32_t footstepId, int32_t splash) {
    TerrainTypeRec* terrain = g_terrainTypeDB.GetRecord(terrainType);

    if (!terrain) {
        return 0;
    }

    uint32_t terrainSoundID = terrain->m_SoundID;
    FOOTSTEPSNDCACHE* cache = s_footstepSounds.Ptr(footstepId, s_footstepKey);

    if (!cache) {
        return 0;
    }

    TSGrowableArray<uint32_t>& theArray = splash ? cache->m_splashSounds : cache->m_sounds;
    STORM_ASSERT(terrainSoundID < theArray.Count());
    return theArray[terrainSoundID];
}

void SI2::PlayFootstepSound(int32_t footstepId, const C3Vector* position, int32_t terrainType, int32_t splash, int32_t loud, Unit unit) {
    if (!unit) {
        return;
    }

    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");

    if (!s_listenerAtCharacter) {
        return;
    }

    uint32_t soundKitId = GetFootstepSound(terrainType, footstepId, splash);

    if (!soundKitId) {
        soundKitId = GetFootstepSound(0, footstepId, splash);

        if (!soundKitId) {
            return;
        }
    }

    SE2SoundKitProperties properties;

    if ((unit->m_obj->m_type & TYPE_PLAYER) && Units::IsActivePlayer(unit) && s_listenerAtCharacter->m_intValue) {
        properties.ResetToDefaults();
        properties.m_maxDistance = loud ? 50.0f : MaximumFoostepDistance;
        properties.m_volumeScale = 0.65f;
        properties.m_group = SI2_SOUND_GROUP_PLAYER_FOOTSTEP;
        properties.m_priority = SI2_PRIORITY_FOOTSTEP;
        SI2::PlaySoundKit(soundKitId, nullptr, nullptr, &properties, 0, nullptr, 1, 0);
    } else if ((unit->m_obj->m_type & TYPE_PLAYER) && Units::IsActivePlayer(unit)) {
        properties.ResetToDefaults();
        properties.m_group = SI2_SOUND_GROUP_PLAYER_FOOTSTEP;
        properties.m_priority = SI2_PRIORITY_FOOTSTEP;
        SI2::PlaySoundKit(soundKitId, position, nullptr, &properties, 0, nullptr, 1, 0);
    } else {
        properties.ResetToDefaults();
        properties.m_group = SI2_SOUND_GROUP_FOOTSTEP;
        properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
        SI2::PlaySoundKit(soundKitId, position, nullptr, &properties, 0, nullptr, 1, 0);
    }
}

FOOTSTEPSNDCACHE::FOOTSTEPSNDCACHE() {
    this->m_sounds.Clear();
    this->m_splashSounds.Clear();
}

void SI2::InitFootstepSounds() {
    s_footstepSounds.Clear();

    uint32_t numTerrains = g_terrainTypeSoundsDB.GetMaxID() + 1;
    STORM_ASSERT(numTerrains < sizeof(int) * 8);

    for (int32_t i = g_footstepTerrainLookupDB.GetNumRecords(); i;) {
        i--;

        FootstepTerrainLookupRec* rec = g_footstepTerrainLookupDB.GetRecordByIndex(i);

        if (!rec || rec->m_TerrainSoundID < 0) {
            continue;
        }

        STORM_ASSERT(static_cast<uint32_t>(rec->m_TerrainSoundID) < numTerrains);

        FOOTSTEPSNDCACHE* cache = s_footstepSounds.Ptr(rec->m_CreatureFootstepID, s_footstepKey);

        if (!cache) {
            cache = s_footstepSounds.New(rec->m_CreatureFootstepID, s_footstepKey, 0, 0);
            cache->m_sounds.SetCount(numTerrains);
            cache->m_splashSounds.SetCount(numTerrains);

            for (uint32_t j = 0; j < numTerrains; j++) {
                cache->m_sounds[j] = 0;
                cache->m_splashSounds[j] = 0;
            }
        }

        cache->m_sounds[rec->m_TerrainSoundID] = rec->m_SoundID;
        cache->m_splashSounds[rec->m_TerrainSoundID] = rec->m_SoundIDSplash;
    }
}
