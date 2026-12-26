#include "game/entities/players/PlayerLoot.h"
#include <cstdint>
#include <cstring>
#include <new>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/IConsole.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/ItemStats.h"
#include "game/data/cache/QuestCache.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/entities/corpses/Corpses.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerQuests.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/loot/LootFrame.h"
#include "game/ui/loot/LootRoll.h"
#include "game/ui/quests/QuestLog.h"
#include "game/world/time/FrameTime.h"

struct QuestItemLoot {
    uint32_t m_itemId;
    uint32_t m_count;
    uint32_t m_totalCount;
};

void Players::SetAutoLoot(Player player, int32_t autoLoot) {
    player.State().m_looting.m_autoLoot = autoLoot != 0;

    if (autoLoot && player.State().m_looting.m_lootTarget.m_guid) {
        CGLootInfo::DoAutoLoot(0);
    }
}

BOOL Players::CanLoot(Player player, const CGObject_C* object) {
    STORM_ASSERT_FATAL(object);

    bool autoInteract = Units::CanAutoInteract(player);
    float rangeSq = 0.0f;
    bool checkRange = !autoInteract;

    if (checkRange) {
        float range;

        if (object->m_obj->m_type & TYPE_UNIT) {
            range = Units::GetMeleeRange(player, Unit::From(object));
        } else {
            range = 5.0f;
        }

        rangeSq = range * range;
    }

    if (Units::IsShapeShifted(player)) {
        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(player));

        if (form && (form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_NO_AUTO_UNSHIFT)) {
            return 0;
        }
    }

    C3Vector objectPosition = object->GetPosition();
    C3Vector position = player->GetPosition();

    if (checkRange) {
        float dx = position.x - objectPosition.x;
        float dy = position.y - objectPosition.y;
        float dz = position.z - objectPosition.z;

        if (!(dx * dx + dz * dz + dy * dy <= rangeSq)) {
            return 0;
        }
    }

    if (player.State().m_looting.m_lootTarget == object->m_obj->m_guid || player.State().m_looting.m_lootTarget) {
        return 0;
    }

    return !Units::IsDeadOrGhost(player) && !(player.State().m_movement->m_flags & MOVEMENTFLAG_FALLING) && !(player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) && Units::IsLocalClientControlled(player);
}

int32_t Players::OnLootItemNotify(CDataStore* msg) {
    WOWGUID guid;
    uint8_t slot;
    uint8_t unk;
    uint32_t itemId;
    char name[64];
    msg->Get(guid.m_guid);
    msg->Get(slot);
    msg->Get(unk);
    msg->Get(itemId);
    msg->GetString(name, sizeof(name));

    return 1;
}

void Players::AutoStoreLootItem(uint8_t slot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_AUTOSTORE_LOOT_ITEM));
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::SetLootMethod(LOOT_METHOD method, WOWGUID master, uint32_t threshold) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SET_LOOT_METHOD));
    msg.Put(static_cast<uint32_t>(method));
    msg.Put(master.m_guid);
    msg.Put(threshold);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::LootMoney(Player player) {
    if (!player.State().m_looting.m_lootTarget) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_LOOT_MONEY));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::PutLootInSlot(Player player, WOWGUID bagGuid, uint8_t slot, uint8_t lootSlot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_STORE_LOOT_IN_SLOT));
    msg.Put(Players::FindSlotIndex(player, bagGuid));
    msg.Put(slot);
    msg.Put(lootSlot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Packet_SMSG_PLAYER_SKINNED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t freeRepop;
    msg->Get(freeRepop);
    CGGameUI::OpenPlayerSkinned(freeRepop != 0);
    return 1;
}

int32_t PH_LOOT_OPCODES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 0;
    }

    switch (msgId) {
        case SMSG_LOOT_RESPONSE:
            return Players::OnLootResponse(player, time, msg);
        case SMSG_LOOT_RELEASE:
            return Players::OnLootReleaseResponse(player, msg);
        case SMSG_LOOT_REMOVED:
            return Players::OnLootRemoved(player, msg);
        case SMSG_LOOT_MONEY_NOTIFY:
            return Players::OnLootMoneyNotify(msg);
        case SMSG_LOOT_ITEM_NOTIFY:
            return Players::OnLootItemNotify(msg);
        case SMSG_LOOT_CLEAR_MONEY:
            Players::OnLootClearMoney();
            return 1;
        case SMSG_TEST_DROP_RATE_RESULT: {
            char text[1024];
            msg->GetString(text, sizeof(text));
            ConsoleWrite(text, DEFAULT_COLOR);
            return 1;
        }
        case SMSG_LOOT_ALL_PASSED:
            return LootRollAllPassed(msg);
        case SMSG_LOOT_ROLL_WON:
            return LootRollWon(msg);
        case SMSG_LOOT_START_ROLL:
            return LootRollStart(msg);
        case SMSG_LOOT_ROLL:
            return LootRollRolled(msg);
        case SMSG_LOOT_MASTER_LIST:
            return LootRollMasterList(msg);
        case SMSG_LOOT_SLOT_CHANGED:
            return Players::OnLootSlotChanged(player, msg);
        default:
            return 0;
    }
}

void Players::OnLootGameObject(Player player, const WOWGUID& guid) {
    player.State().m_looting.m_lootTarget = guid;

    if (Units::ShouldKneelForLoot(player)) {
        Units::PlayBaseAnimation(player, ANIM_LOOT, ANIM_PLAY_FLAGS::PLAY_NONE);
    }
}

static PlayerLootItem s_lootItems[NUM_LOOT_SLOTS];

int32_t Players::GetLootItem(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_itemId;
}

int32_t Players::GetLootItemDisplayId(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_displayId;
}

int32_t Players::GetLootItemCount(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_count;
}

int32_t Players::GetLootItemRandomSuffix(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_randomSuffix;
}

int32_t Players::GetLootItemRandomPropertyId(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_randomPropertyId;
}

int32_t Players::GetLootItemSlotType(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_slotType;
}

void Players::ClearLootItemSlotType(WOWGUID lootObject, uint32_t slot) {
    // The slot comes from a packet: one the loot window does not have is left alone.
    if (slot >= NUM_LOOT_SLOTS) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && player.State().m_looting.m_lootTarget == lootObject) {
        s_lootItems[slot].m_slotType = LOOT_SLOT_TYPE_ALLOW_LOOT;
    }
}

int32_t Players::OnLootMoneyNotify(CDataStore* msg) {
    uint32_t amount;
    uint8_t alone;
    msg->Get(amount);
    msg->Get(alone);

    if (amount) {
        char money[1024];
        GetCurrencyText(amount, money, sizeof(money), ", ");
        char text[3000];
        SStrPrintf(text, sizeof(text), FrameScript_GetFormat(alone ? "YOU_LOOT_MONEY" : "LOOT_MONEY_SPLIT", -1, GENDER_NOT_APPLICABLE), money);
        CGChat::AddChatMessage(text, CHAT_MSG_MONEY, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    return 1;
}

void Players::ClearLootingObject(Player player) {
    player.State().m_looting.m_lootTarget = WOWGUID();
    Units::UpdateBaseAnimation(player, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
}

int32_t Players::OnLootResponse(Player player, uint32_t eventTime, CDataStore* msg) {
    WOWGUID guid;
    uint8_t lootAcquire;
    msg->Get(guid.m_guid);
    msg->Get(lootAcquire);

    if (!player.State().m_looting.m_lootTarget || player.State().m_looting.m_lootTarget != guid) {
        if (player.State().m_looting.m_lootTarget || (lootAcquire != LOOT_ACQUIRE_UNKNOWN_2 && lootAcquire != LOOT_ACQUIRE_FISHING && lootAcquire != LOOT_ACQUIRE_UNKNOWN_4 && lootAcquire != LOOT_ACQUIRE_UNKNOWN_6 && lootAcquire != LOOT_ACQUIRE_UNKNOWN_7 && lootAcquire != LOOT_ACQUIRE_UNKNOWN_8)) {
            if (lootAcquire) {
                CDataStore release;
                release.Put(static_cast<uint32_t>(CMSG_LOOT_RELEASE));
                release.Put(guid.m_guid);
                release.Finalize();
                ClientServices::Send2(&release);
            } else if (msg->m_size != msg->m_read) {
                uint8_t error;
                msg->Get(error);

                if (error == LOOT_RESPONSE_ERROR::LOOT_ERROR_ALREADY_PICKPOCKETED) {
                    CGGameUI::DisplayError(ERR_ALREADY_PICKPOCKETED);
                }
            }

            Players::ClearLootingObject(player);
            CGGameUI::UnlockItem(guid);
            return 1;
        }
    }

    if (lootAcquire) {
        uint32_t coins;
        uint8_t count;
        msg->Get(coins);
        msg->Get(count);

        if (count > 18) {
            count = 18;
        }

        CGObject_C* lootobject = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

        if (!lootobject) {
            CGGameUI::DisplayError(ERR_LOOT_DIDNT_KILL);
            CDataStore release;
            release.Put(static_cast<uint32_t>(CMSG_LOOT_RELEASE));
            release.Put(guid.m_guid);
            release.Finalize();
            ClientServices::Send2(&release);
            return 1;
        }

        if (lootobject->m_obj->m_type & TYPE_ITEM) {
            CGGameUI::LockItem(guid);
        }

        player.State().m_looting.m_lootTarget = guid;
        memset(s_lootItems, 0, sizeof(s_lootItems));

        for (uint32_t i = 0; i < count; i++) {
            uint8_t slot;
            msg->Get(slot);
            // An item in a slot the loot window does not have is read and dropped.
            PlayerLootItem dropped;
            PlayerLootItem& item = slot < NUM_LOOT_SLOTS ? s_lootItems[slot] : dropped;
            msg->Get(reinterpret_cast<uint32_t&>(item.m_itemId));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_count));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_displayId));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_randomSuffix));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_randomPropertyId));
            uint8_t slotType;
            msg->Get(slotType);
            item.m_slotType = slotType;
        }

        CGGameUI::OpenLoot(lootobject, coins, static_cast<LOOT_ACQUIRE>(lootAcquire));

        if (player.State().m_movement->m_flags & (MOVEMENTFLAG_MOTION_MASK | MOVEMENTFLAG_ASCEND_DESCEND_MASK)) {
            CGGameUI::CloseLoot(true, true, false);
        }

        return 1;
    }

    uint8_t error;
    msg->Get(error);

    switch (error) {
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_TOO_FAR:
        CGGameUI::DisplayError(ERR_LOOT_TOO_FAR);
        break;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_BAD_FACING:
        CGGameUI::DisplayError(ERR_LOOT_BAD_FACING);
        break;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_LOCKED:
        CGGameUI::DisplayError(ERR_LOOT_LOCKED);
        break;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_NOT_STANDING:
        CGGameUI::DisplayError(ERR_LOOT_NOTSTANDING);
        break;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_STUNNED:
        CGGameUI::DisplayError(ERR_LOOT_STUNNED);
        break;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_PLAYER_NOT_FOUND:
        CGGameUI::DisplayError(ERR_LOOT_PLAYER_NOT_FOUND);
        return 1;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_PLAY_TIME_EXCEEDED:
        CGGameUI::DisplayError(ERR_PLAY_TIME_EXCEEDED);
        break;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_MASTER_INVENTORY_FULL:
        CGGameUI::DisplayError(ERR_LOOT_MASTER_INV_FULL);
        return 1;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_MASTER_UNIQUE_ITEM:
        CGGameUI::DisplayError(ERR_LOOT_MASTER_UNIQUE_ITEM);
        return 1;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_MASTER_OTHER:
        CGGameUI::DisplayError(ERR_LOOT_MASTER_OTHER);
        return 1;
    case LOOT_RESPONSE_ERROR::LOOT_ERROR_NOT_WHILE_SHAPESHIFTED:
        CGGameUI::DisplayError(ERR_NOT_WHILE_SHAPESHIFTED);
        return 1;
    default:
        CGGameUI::DisplayError(ERR_LOOT_DIDNT_KILL);
        break;
    }

    Players::ClearLootingObject(player);
    CGGameUI::UnlockItem(guid);
    Units::UpdateBaseAnimation(player, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    return 1;
}

int32_t Players::OnLootRemoved(Player player, CDataStore* msg) {
    uint8_t slot;
    msg->Get(slot);

    if (slot >= NUM_LOOT_SLOTS) {
        return 1;
    }

    if (ClntObjMgrObjectPtr(player.State().m_looting.m_lootTarget, TYPE_OBJECT, __FILE__, __LINE__)) {
        memset(&s_lootItems[slot], 0, sizeof(s_lootItems[slot]));
        CGGameUI::ClearLootSlot(slot);
    }

    return 1;
}

int32_t Players::OnLootSlotChanged(Player player, CDataStore* msg) {
    WOWGUID guid;
    uint8_t slot;
    msg->Get(guid.m_guid);
    msg->Get(slot);

    if (slot >= NUM_LOOT_SLOTS || !ClntObjMgrObjectPtr(player.State().m_looting.m_lootTarget, TYPE_OBJECT, __FILE__, __LINE__) || player.State().m_looting.m_lootTarget != guid) {
        msg->m_read = msg->m_size;
        return 1;
    }

    PlayerLootItem& item = s_lootItems[slot];
    msg->Get(reinterpret_cast<uint32_t&>(item.m_itemId));
    msg->Get(reinterpret_cast<uint32_t&>(item.m_displayId));
    msg->Get(reinterpret_cast<uint32_t&>(item.m_randomSuffix));
    msg->Get(reinterpret_cast<uint32_t&>(item.m_randomPropertyId));
    msg->Get(reinterpret_cast<uint32_t&>(item.m_count));
    CGGameUI::LootSlotChanged(slot);
    return 1;
}

int32_t Players::OnLootReleaseResponse(Player player, CDataStore* msg) {
    WOWGUID guid;
    uint8_t released;
    msg->Get(guid.m_guid);
    msg->Get(released);

    if (released && guid == player.State().m_looting.m_lootTarget) {
        Players::ClearLootingObject(player);
        CGGameUI::CloseLoot(false, false, false);
    }

    return 1;
}

void Players::LootCorpse(Player player, Corpse corpse, bool autoInteract) {
    if (!Players::CanLoot(player, corpse.Object()) || !corpse.Fields().IsLootable() || (player.State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK)) {
        return;
    }

    if (autoInteract) {
        C3Vector corpsePosition = corpse.Object()->GetPosition();
        C3Vector position = player->GetPosition();
        float dz = position.z - corpsePosition.z;
        float dy = position.y - corpsePosition.y;
        float dx = position.x - corpsePosition.x;

        if (dx * dx + (dy * dy + dz * dz) > 25.0f) {
            WOWGUID guid = corpse.Guid();

            if (Units::SetTrackingTarget(player, guid, TRACKTYPE_LOOT)) {
                return;
            }
        }
    }

    CGGameUI::CloseLoot(true, false, false);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_LOOT_UNIT));
    msg.Put(corpse.Guid().m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
    player.State().m_looting.m_lootTarget = corpse.Guid();
    Units::PlayBaseAnimation(player, ANIM_LOOT, ANIM_PLAY_FLAGS::PLAY_NONE);
}

void Players::LootUnit(Player player, Unit unit, bool autoInteract) {
    if (!Players::CanLoot(player, unit.Object()) || !Units::CanBeLooted(unit, FrameTime::s_curTimeMs)) {
        return;
    }

    if (autoInteract) {
        float range = Units::GetMeleeRange(player, unit);
        C3Vector unitPosition = unit->GetPosition();
        C3Vector position = player->GetPosition();
        float dz = position.z - unitPosition.z;
        float dy = position.y - unitPosition.y;
        float dx = position.x - unitPosition.x;

        if (range * range < dx * dx + (dy * dy + dz * dz)) {
            WOWGUID guid = unit->m_obj->m_guid;

            if (Units::SetTrackingTarget(player, guid, TRACKTYPE_LOOT)) {
                return;
            }
        }
    }

    if (player.State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK) {
        return;
    }

    if (Units::IsMounted(player) && !Units::MountedCombatAllowed(player)) {
        if (!Units::CanAutoDismount(player)) {
            CGGameUI::DisplayError(ERR_NOT_WHILE_MOUNTED);
            return;
        }

        Units::Dismount(player);
    }

    if (Units::HasVehicleTransport(player)) {
        Units::CheckVehicleExitOnCast(player);
    }

    CGGameUI::CloseLoot(true, false, false);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_LOOT_UNIT));
    msg.Put(unit->m_obj->m_guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
    player.State().m_looting.m_lootTarget = unit->m_obj->m_guid;
    Units::PlayBaseAnimation(player, ANIM_LOOT, ANIM_PLAY_FLAGS::PLAY_NONE);
}

static int32_t OnQuestItemLoot(QuestCache* quest, int32_t itemId, int32_t count, int32_t totalCount) {
    if (!quest) {
        return 0;
    }

    uint32_t index = 0;

    while (quest->m_collectItemId[index] != static_cast<uint32_t>(itemId)) {
        if (++index >= 6) {
            return 0;
        }
    }

    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, WOWGUID(), nullptr, nullptr, false);

    if (!stats) {
        return 1;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player || totalCount - count >= static_cast<int32_t>(quest->m_collectItemCount[index])) {
        return 1;
    }

    int32_t required = quest->m_collectItemCount[index];
    const char* name = stats->m_name[FrameScript_GetPluralIndex(required)];

    if (!name || !*name) {
        name = stats->m_name[0];
    }

    CGGameUI::DisplayError(ERR_QUEST_ADD_ITEM_SII, name, totalCount > required ? required : totalCount, required);
    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(quest->m_id));

    if ((quest->m_flags & QUEST_TEMPLATE_FLAGS::QUEST_FLAG_AUTO_COMPLETE) && CGQuestLog::IsQuestCompleteEx(CGQuestLog::GetQuestIndex(quest->m_id) - 1, 1)) {
        WOWGUID guid = player->m_obj->m_guid;
        Players::CompleteQuest(guid, quest->m_id);
    }

    return 1;
}

static void QuestLootQuestQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    QuestItemLoot* loot = static_cast<QuestItemLoot*>(param);

    if (success) {
        QuestCache* quest = g_questDBCache.GetRecord(id, WOWGUID(), nullptr, nullptr, false);
        OnQuestItemLoot(quest, loot->m_itemId, loot->m_count, loot->m_totalCount);
    }

    delete loot;
}

void Players::CheckForQuestItemLoot(Player player, uint32_t itemId, uint32_t count, uint32_t totalCount) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return;
    }

    for (uint32_t i = 0; i < MAX_QUESTLOG_QUESTS; i++) {
        PlayerQuestLogEntry* entry = &player.PlayerData().playerQuestLog[i];

        if (static_cast<int32_t>(entry->m_questId) <= 0 || CGQuestLog::IsQuestExpiredByID(entry->m_questId)) {
            continue;
        }

        QuestCache* quest = g_questDBCache.GetRecord(entry->m_questId, WOWGUID(), nullptr, nullptr, false);

        if (quest) {
            if (OnQuestItemLoot(quest, itemId, count, totalCount)) {
                return;
            }
        } else {
            QuestItemLoot* loot = new (__FILE__, __LINE__) QuestItemLoot;
            loot->m_itemId = itemId;
            loot->m_count = count;
            loot->m_totalCount = totalCount;

            if (g_questDBCache.GetRecord(entry->m_questId, WOWGUID(), QuestLootQuestQueryCallback, loot, false)) {
                SErrDisplayAppFatalMessage("", "", 0);
            }
        }
    }
}

void Players::HandleSkinning(Player player, CGObject_C* object, bool autoInteract, bool updateAutoLoot) {
    float minRange;
    float maxRange;
    Spell_C::GetSpellRange(player, CGSpellBook::GetSkinningSpell(object), &minRange, &maxRange, object);
    C3Vector target = object->GetPosition();
    C3Vector position = player->GetPosition();
    float dx = position.x - target.x;
    float dy = position.y - target.y;
    float dz = position.z - target.z;

    if (maxRange * maxRange <= dx * dx + dz * dz + dy * dy && autoInteract) {
        Units::SetTrackingTarget(player, object->m_obj->m_guid, TRACKTYPE_SKIN);
    } else {
        Spell_C::CastSpell(CGSpellBook::GetSkinningSpell(object), nullptr, object->m_obj->m_guid, false);
    }

    if (updateAutoLoot) {
        player.State().m_looting.m_autoLoot = CGGameUI::IsAutoLooting() != 0;

        if (player.State().m_looting.m_autoLoot && player.State().m_looting.m_lootTarget) {
            CGLootInfo::DoAutoLoot(0);
        }
    }
}
