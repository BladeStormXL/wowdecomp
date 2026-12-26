#include "game/entities/players/PlayerDeath.h"
#include <cstdint>
#include "engine/base/CDataStore.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/ItemStats.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/names/NameCache.h"
#include "game/data/records/SpellRec.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerFieldChanges.h"
#include "game/entities/players/PlayerQuests.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/UnitFieldChanges.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/world-overlay/PlayerName.h"

WOWGUID Players::s_resurrectOfferer;

uint32_t Players::s_resurrectOfferSickness;

uint32_t Players::s_resurrectOfferUseTimer;

void Players::HandleRepopRequest(Player player, bool automatic) {
    if (!Units::IsDeadOrGhost(player) || !Units::CheckSelfResurrect(player)) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REPOP_REQUEST));
    msg.Put(static_cast<uint8_t>(automatic != 0));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::AcceptResurrectRequest(int32_t accept) {
    if (!Players::s_resurrectOfferer) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_RESURRECT_RESPONSE));
    msg.Put(Players::s_resurrectOfferer.m_guid);
    msg.Put(static_cast<uint8_t>(accept));
    msg.Finalize();
    ClientServices::Send2(&msg);
    Players::s_resurrectOfferer = WOWGUID();
}

bool PlayerBase::IsDeadOrGhost(const CGObject_C& object) {
    Player player = Player::Of(object);

    return player.Fields().unitFieldHealth <= 0 || (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST);
}

int32_t Packet_SMSG_RESURRECT_FAILED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGGameUI::UpdateActivePlayer();
    return 1;
}

static int32_t SoulStoneCompare(Item item, void* param) {
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), none, nullptr, nullptr, false);

    if (!stats) {
        return 0;
    }

    for (uint32_t i = 0; i < NUM_ITEM_SPELLS; i++) {
        int32_t spellId = stats->m_spellId[i];

        if (!g_spellDB.RecordExists(spellId) || stats->m_spellTrigger[i] != ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_ON_USE) {
            continue;
        }

        SpellRec spell;
        g_spellDB.GetRecord(spellId, &spell);

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if (spell.m_effect[j] == SPELL_EFFECT_SELF_RESURRECT) {
                return 1;
            }
        }
    }

    return 0;
}

Item Players::GetSoulstone(Player player) {
    return player.State().m_items.m_bag.FindItem(&SoulStoneCompare, nullptr, BAG_SEARCH_NONE);
}

void Players::ReceiveResurrectRequest(Player player, const char* name) {
    if (name && *name && Units::IsDeadOrGhost(player)) {
        CGGameUI::OpenResurrectRequest(name);
    }
}

static void ResurrectNameQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    NameCache* name = g_nameDBCache.GetRecord(Players::s_resurrectOfferer.m_guid, Players::s_resurrectOfferer, nullptr, nullptr, false);

    if (!name) {
        Players::s_resurrectOfferer.m_guid = 0;
        Players::s_resurrectOfferSickness = 0;
        Players::s_resurrectOfferUseTimer = 0;
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && name->m_name[0] && Units::IsDeadOrGhost(player)) {
        CGGameUI::OpenResurrectRequest(name->m_name);
    }
}

int32_t Packet_SMSG_RESURRECT_REQUEST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID offerer;
    uint8_t sickness;
    uint8_t useTimer;
    msg->Get(offerer.m_guid);
    const char* name = msg->sizedString(msg->read<uint32_t>());
    msg->Get(sickness);
    msg->Get(useTimer);
    Players::s_resurrectOfferer = offerer;
    Players::s_resurrectOfferSickness = sickness;
    Players::s_resurrectOfferUseTimer = useTimer;
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 1;
    }

    if (*name) {
        if (Units::IsDeadOrGhost(player)) {
            CGGameUI::OpenResurrectRequest(name);
        }

        return 1;
    }

    NameCache* record = g_nameDBCache.GetRecord(offerer.m_guid, offerer, ResurrectNameQueryCallback, nullptr, false);

    if (record) {
        Players::ReceiveResurrectRequest(player, record->m_name);
    }

    return 1;
}

void Players::UpdateRepopTimer(Player player) {
    STORM_ASSERT_FATAL(player->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    uint8_t bytes = player.PlayerData().m_playerLocalFlags;

    if (bytes & CGPlayerLocalData::LOCAL_FLAG_REPOP_IMMEDIATE) {
        CGGameUI::SetRepopTimeLeft(0);
    } else if ((bytes & CGPlayerLocalData::LOCAL_FLAG_REPOP_DELAY) && !(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_OUT_OF_BOUNDS)) {
        CGGameUI::SetRepopTimeLeft(360000);
    } else {
        CGGameUI::ClearRepopTime();
    }
}

void Players::OnDeath(Player player) {
    if (player.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
        return;
    }

    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        WOWGUID guid = player->m_obj->m_guid;

        if (CGGameUI::IsInParty(guid)) {
            CGGameUI::DisplayError(ERR_PLAYER_DIED_S, Units::GetUnitName(player, nullptr, 1));
        }

        return;
    }

    Players::UpdateRepopTimer(player);
    CGGameUI::Target(WOWGUID());
    CGGameUI::ClearInteractTarget(CGGameUI::m_interactTarget, 0);
    CGGameUI::CloseLoot(true, false, false);
    Spell_C_CancelPlayerSpells();

    if (player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
        Players::HandleRepopRequest(player, false);
    }
}

void Players::UpdateGhostStatus(Player player) {
    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_DEATH);
    } else {
        CGGameUI::SetAreaSpiritHealer(WOWGUID());
        C3Vector position(0.0f, 0.0f, 0.0f);
        CGGameUI::SetDeathReleaseLocation(-1, position);
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_UNGHOST, nullptr);
    }

    CGGameUI::UpdateCorpseLocation();
    CGWorldFrame::UpdateScreenEffect();
    SendQuestGiverStatusMultipleQuery();
    ClntObjMgrEnumVisibleObjects(Players::TrackingMaskUpdateProc, nullptr);
    PlayerNameTriggerColorUpdateAll();
    Units::UpdateReaction(player, false);
}
