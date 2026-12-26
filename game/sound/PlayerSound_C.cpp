#include "game/sound/PlayerSound_C.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/Units.h"
#include "game/data/Types.h"
#include "engine/console/ConsoleVar.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/MaterialRec.h"
#include "game/entities/items/Items.h"
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/UnitSound_C.h"
#include "engine/math/crandom.h"
#include "game/sound/SoundInterface2.h"

void PlayerInitializeSounds() {
}

void PlayerShutdownSounds() {
}

uint32_t PlayerBase::GetImpactType(const CGObject_C& object) {
    Player player = Player::Of(object);

    const CGBag_C* bag = player->GetBag();
    WOWGUID guid = static_cast<uint32_t>(bag->m_numSlots) > 4 ? bag->m_slots[4] : WOWGUID();
    Item item = Item::Find(guid);
    const CGUnitVirtualItem* chest = item ? &item.State().m_look : nullptr;

    if (!chest || chest->m_classID != ITEM_CLASS::ITEM_CLASS_ARMOR) {
        return 0;
    }

    MaterialRec* rec = g_materialDB.GetRecord(chest->m_material);

    if (!rec) {
        return 0;
    }

    if (rec->m_flags & MATERIAL_FLAG_PLATE) {
        return 2;
    }

    return (rec->m_flags & MATERIAL_FLAG_CHAIN) ? 1 : 0;
}

static const uint32_t s_playerSoundChance[NUM_UNITSOUNDTYPES] = { 35, 100, 30, 100, 100, 40, 100, 100, 100, 100, 100, 100, 100, 0 };

void PlayerBase::PlayUnitSound(CGObject_C& object, UNITSOUNDTYPE soundType, BOOL force) {
    Player player = Player::Of(object);

    if (!force && CRandom::dice_(101, g_rndSeed) > s_playerSoundChance[soundType]) {
        return;
    }

    if (!CheckUnitSoundTimer(soundType)) {
        return;
    }

    int32_t soundKitId = GetSoundID(Units::GetSoundData(player), soundType);

    if (!soundKitId) {
        return;
    }

    SI2_SOUND_GROUP group;

    if ((soundType == UNITSOUNDTYPE_INJURY || soundType == UNITSOUNDTYPE_INJURYCRITICAL || soundType == UNITSOUNDTYPE_INJURYCRUSHINGBLOW) && Units::IsActivePlayer(player)) {
        group = SI2_SOUND_GROUP_PLAYER_INJURY;
    } else {
        group = Units::GetUnitSoundKitIndex(player, soundType);
    }

    C3Vector position = player->GetPosition();
    position.z += 2.0f;
    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");
    int32_t listenerAtCharacter = s_listenerAtCharacter->m_intValue;
    SE2SoundKitProperties properties;
    const C3Vector* soundPosition;

    if (Units::IsActivePlayer(player)) {
        properties.ResetToDefaults();
        properties.m_group = group;

        if (listenerAtCharacter) {
            properties.m_volumeScale = 0.65f;
        }

        properties.m_priority = SI2_PRIORITY_OBJECT;

        if (soundType == UNITSOUNDTYPE_WINGFLAP) {
            properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
        } else if (soundType != UNITSOUNDTYPE_STAND && soundType != UNITSOUNDTYPE::UNITSOUNDTYPE_UNUSED_6 && soundType != UNITSOUNDTYPE_WINGGLIDE && soundType != UNITSOUNDTYPE_JUMPSTART && soundType != UNITSOUNDTYPE_JUMPEND && soundType != UNITSOUNDTYPE_INJURY_FALL && player.Fields().classId == CLASS_DEATH_KNIGHT) {
            properties.m_useDspChain = 1;
            SI2::DK_GetPlayerFilterName(player, properties.m_dspChainName, sizeof(properties.m_dspChainName));
        }

        soundPosition = listenerAtCharacter ? nullptr : &position;
    } else {
        properties.ResetToDefaults();
        properties.m_group = group;

        if (soundType != UNITSOUNDTYPE_STAND && soundType != UNITSOUNDTYPE::UNITSOUNDTYPE_UNUSED_6 && soundType != UNITSOUNDTYPE_WINGFLAP && soundType != UNITSOUNDTYPE_WINGGLIDE && soundType != UNITSOUNDTYPE_JUMPSTART && soundType != UNITSOUNDTYPE_JUMPEND && soundType != UNITSOUNDTYPE_INJURY_FALL && player.Fields().classId == CLASS_DEATH_KNIGHT) {
            properties.m_useDspChain = 1;
            SI2::DK_GetPlayerFilterName(player, properties.m_dspChainName, sizeof(properties.m_dspChainName));
        }

        soundPosition = &position;
    }

    SI2::PlaySoundKit(soundKitId, soundPosition, nullptr, &properties, 0, nullptr, 1, 0);
}

void PlayerBase::PlayFoleySound(CGObject_C& object) {
    Player player = Player::Of(object);

    static CVar* s_enableForSelf = CVar::Lookup("Sound_EnableArmorFoleySoundForSelf");
    static CVar* s_enableForOthers = CVar::Lookup("Sound_EnableArmorFoleySoundForOthers");

    if ((Units::IsActivePlayer(player) && s_enableForSelf && s_enableForSelf->m_intValue) || (player->m_obj->m_guid != ClntObjMgrGetActivePlayer() && s_enableForOthers && s_enableForOthers->m_intValue)) {
        VisibleItem_C* chest = const_cast<VisibleItem_C*>(Players::GetVisibleItem(player, 4));

        if (chest) {
            int32_t local = Units::IsActivePlayer(player);
            C3Vector position = player->GetPosition();
            SI2::PlayFoleySound(chest->GetMaterial(), &position, local);
        }
    }
}
