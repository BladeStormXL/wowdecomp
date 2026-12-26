#include <cstddef>
#include <cstdint>
#include "engine/console/ConsoleVar.h"
#include "engine/sound/SoundEngine.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ItemGroupSoundsRec.h"
#include "game/entities/items/Items.h"
#include "game/sound/SoundInterface2.h"
#include "engine/math/crandom.h"
#include "engine/math/C3Vector.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/manager/ObjectMgrClient.h"

static float s_taxiFidgetElapsed;

static float s_taxiFidgetDelay;


SI2_RESULT SndInterfacePlayItemSound(ITEMSOUNDTYPE soundType, Item itemPtr) {
    STORM_ASSERT(soundType < NUM_ITEMSOUNDS);
    STORM_ASSERT(itemPtr);

    if (itemPtr.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED) {
        if (soundType == ITEMSOUND_DROP) {
            return SI2::PlaySoundKit("(DONOTRENAME)WrappedItemDrop", nullptr, nullptr, nullptr);
        }

        return SI2::PlaySoundKit("(DONOTRENAME)WrappedItemPickup", nullptr, nullptr, nullptr);
    }

    const ItemGroupSoundsRec* sounds = itemPtr.State().m_groupSounds;

    if (sounds) {
        return SI2::PlaySoundKit(sounds->m_sound[soundType], nullptr, nullptr, nullptr, 0, nullptr, 1, 0);
    }

    return SI2_OK;
}

void SI2::PlayItemSound(ITEMSOUNDTYPE soundType, int32_t displayId) {
    STORM_ASSERT(soundType < NUM_ITEMSOUNDS);

    ItemDisplayInfoRec display;

    if (!g_itemDisplayInfoDB.GetRecord(displayId, &display)) {
        return;
    }

    ItemGroupSoundsRec* sounds = g_itemGroupSoundsDB.GetRecord(display.m_groupSoundIndex);

    if (sounds) {
        SI2::PlaySoundKit(sounds->m_sound[soundType], nullptr, nullptr, nullptr, 0, nullptr, 1, 0);
    }
}

void SI2::UpdateTaxiSounds(float elapsed) {
    static SI2SoundHandle s_taxiSound;

    if (elapsed <= 0.0f) {
        return;
    }

    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || !(player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI)) {
        return;
    }

    if (s_taxiFidgetDelay <= 0.0f) {
        float delayMin = CreatureSoundDataGetFidgetDelayMin(Units::GetSoundData(player));
        float range = CreatureSoundDataGetFidgetDelayMax(Units::GetSoundData(player));
        range = range - CreatureSoundDataGetFidgetDelayMin(Units::GetSoundData(player));

        if (!CreatureSoundDataGetFidgetSound(Units::GetSoundData(player), 4)) {
            s_taxiFidgetDelay = 5.0f;
            s_taxiFidgetElapsed = 0.0f;
            return;
        }

        if (range <= 0.0f) {
            s_taxiFidgetDelay = 2.0f;
            return;
        }

        uint32_t roll = CRandom::dice_(static_cast<uint32_t>(static_cast<int64_t>(range * 100.0f)), g_rndSeed);
        s_taxiFidgetDelay = static_cast<float>(roll) * 0.01f + delayMin;
    }

    if (!SI2::IsPlaying(&s_taxiSound)) {
        s_taxiFidgetElapsed = s_taxiFidgetElapsed + elapsed;
    }

    if (s_taxiFidgetDelay <= s_taxiFidgetElapsed) {
        int32_t soundKitId = CreatureSoundDataGetFidgetSound(Units::GetSoundData(player), 4);
        C3Vector position = player->GetPosition();
        SI2::PlaySoundKit(soundKitId, &position, &s_taxiSound, nullptr, 0, nullptr, 1, 0);
        SI2::AttachToObject(&s_taxiSound, player->m_obj->m_guid);
        s_taxiFidgetDelay = 0.0f;
        s_taxiFidgetElapsed = 0.0f;
    }
}
