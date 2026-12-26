#include "game/entities/players/PlayerFieldChanges.h"
#include <cstdint>
#include <cstdlib>
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/QuestCache.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/SoundEntriesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerGuild.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerQuests.h"
#include "game/entities/players/PlayerSkills.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitFieldChanges.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/SpellTable.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/abilities/TalentInfo.h"
#include "game/ui/abilities/TradeSkillFrame.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/guild/GuildBankFrame.h"
#include "game/ui/guild/GuildInfo.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/pvp/ArenaTeamInfo.h"
#include "game/ui/quests/QuestLog.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/trade/MerchantFrame.h"
#include "game/ui/trade/TradeFrame.h"
#include "game/ui/unit-frames/RuneInfo.h"
#include "game/world/camera/Camera.h"
#include "game/world/time/FrameTime.h"

struct RestStateInfo {
    UIErrors m_error;
    uint32_t m_tutorial;
};

TSGrowableArray<GUILDUPDATETIMESTAMP> Players::s_guildUpdateTimestamps;

static const RestStateInfo s_restStateInfo[3] = {
    { ERR_MAX_VALUE, TUTORIAL::NUM_TUTORIALS },
    { ERR_EXHAUSTION_RESTED, TUTORIAL::TUTORIAL_RESTED },
    { ERR_EXHAUSTION_NORMAL, TUTORIAL::NUM_TUTORIALS },
};

static bool s_dailyQuestsUntouched;

int32_t Players::OnUpdatePVPTitle(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGGameUI::UnitNameUpdate(guid);

    return 1;
}

int32_t Players::PetChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    if (guid == ClntObjMgrGetActivePlayer() || CGGameUI::IsPartyMember(guid)) {
        Player player = Player::Find(guid);

        if (!player) {
            SErrDisplayAppFatalMessage("", "", 0);
        }

        for (int32_t i = 0; i < 2; i++) {
            WOWGUID oldGuid = static_cast<const WOWGUID*>(oldValue)[i];
            WOWGUID newGuid = i ? player.Fields().unitFieldSummon : player.Fields().unitFieldCharm;

            if (oldGuid) {
                Unit unit = Unit::Find(oldGuid);

                if (unit) {
                    Units::UpdateScriptRegistration(unit);
                } else if (oldGuid != newGuid) {
                    CGGameUI::ClearTarget(oldGuid, 1);

                    if (CGGameUI::m_focusTarget == oldGuid) {
                        WOWGUID focus = WOWGUID();
                        CGGameUI::SetFocusTarget(focus);
                    }
                }
            }

            if (newGuid) {
                Unit unit = Unit::Find(newGuid);

                if (unit) {
                    Units::UpdateScriptRegistration(unit);
                }
            }
        }

        if (guid == ClntObjMgrGetActivePlayer()) {
            CGPetInfo::FindPossessedSpell();
        }
    }

    return 1;
}

int32_t Players::GuildRankUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    if (guid == ClntObjMgrGetActivePlayer()) {
        CGGuildInfo::QueryPermissions();
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_GUILD_UPDATE, nullptr);

    return 1;
}

int32_t Players::DuelTeamUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateReaction(unit, true);
    }

    return 1;
}

int32_t Players::OnUpdateInebriation(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        float drunkness = Players::GetDrunknessTurnValue(player);

        if (Units::IsActivePlayer(player)) {
            Unit target = Unit::Find(CGGameUI::m_lockedTarget);

            if (target && Units::CanAttack(player, target)) {
                FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_LEVEL, "%s", "target");
            }

            Units::NamePlateUpdateLevels(true);
            CGWorldFrame::GetActiveCamera()->UpdateInebriation(drunkness, 0);
        }
    }

    return 1;
}

int32_t Players::OnUpdatePlayerHairColor(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        if (player.State().m_appearance->m_characterComponent) {
            player.State().m_appearance->m_characterComponent->SetHairColor(player.PlayerData().hairColorID, true, nullptr);
        }

        if (ClntObjMgrGetActivePlayer() == guid) {
            CGBarberShop::AppearanceApplied();
            return 1;
        }

        CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
    }

    return 1;
}

int32_t Players::OnUpdatePlayerSkinID(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        if (player.State().m_appearance->m_characterComponent) {
            player.State().m_appearance->m_characterComponent->SetSkinColor(player.PlayerData().skinID, true, false, nullptr);
        }

        if (ClntObjMgrGetActivePlayer() == guid) {
            CGBarberShop::AppearanceApplied();
            return 1;
        }

        CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
    }

    return 1;
}

int32_t Players::OnUpdatePlayerHairStyle(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        bool activePlayer = ClntObjMgrGetActivePlayer() == guid;
        CCharacterComponent* component = player.State().m_appearance->m_characterComponent;

        if (component) {
            component->SetHairStyle(player.PlayerData().hairStyleID, nullptr);

            if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) && (!activePlayer || !CGBarberShop::IsEnabled())) {
                VisibleItem_C* head = &player.PlayerData().playerVisibleItems[INVSLOT_HEAD];

                if (head && head->GetDisplayID() && Units::CanEquipItemsInThisForm(player)) {
                    component->AddItemBySlot(INVSLOT_HEAD, head->GetDisplayID(), 0);
                }
            }
        }

        if (activePlayer) {
            CGBarberShop::AppearanceApplied();
            return 1;
        }

        CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
    }

    return 1;
}

int32_t Players::OnUpdatePlayerFacialStyle(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        bool activePlayer = ClntObjMgrGetActivePlayer() == guid;
        CCharacterComponent* component = player.State().m_appearance->m_characterComponent;

        if (component) {
            component->SetBeardStyle(player.PlayerData().facialHairStyleID, true, nullptr);

            if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) && (!activePlayer || !CGBarberShop::IsEnabled())) {
                VisibleItem_C* head = &player.PlayerData().playerVisibleItems[INVSLOT_HEAD];

                if (head && head->GetDisplayID() && Units::CanEquipItemsInThisForm(player)) {
                    component->AddItemBySlot(INVSLOT_HEAD, head->GetDisplayID(), 0);
                }
            }
        }

        if (activePlayer) {
            CGBarberShop::AppearanceApplied();
            return 1;
        }

        CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
    }

    return 1;
}

static int32_t GuildUpdateHandler(WOWGUID guid, void* param) {
    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (object && (object->m_obj->m_type & TYPE_PLAYER) && Player::From(object).PlayerData().playerGuildid == reinterpret_cast<uint32_t>(param)) {
        Players::OnGuildChanged(Player::From(object), 0);
    }

    return 1;
}

static void GuildTimestampChanged(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (success) {
        ClntObjMgrEnumVisibleObjects(GuildUpdateHandler, reinterpret_cast<void*>(id));
    }
}

int32_t Players::GuildIDUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        Players::OnGuildChanged(player, 1);

        if (guid == ClntObjMgrGetActivePlayer()) {
            CGChat::UpdateGuildStatus();
            CGGuildInfo::QueryPermissions();

            if (CGMerchantInfo::m_merchant) {
                FrameScript_SignalEvent(SCRIPT_EVENT_MERCHANT_UPDATE, nullptr);
            }

            CGGuildBankInfo::ClearAllTabs();
        }
    }

    return 1;
}

int32_t Players::OnUpdatePlayerFlags(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        Players::TogglePlayerFlag(player, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

int32_t Players::OnUpdateGuildTimeStamp(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (!player) {
        return 1;
    }

    uint32_t timestamp = player.PlayerData().playerGuildTimestamp;
    uint32_t guildId = player.PlayerData().playerGuildid;
    int32_t index = -1;

    for (uint32_t i = 0; i < Players::s_guildUpdateTimestamps.m_count; i++) {
        if (Players::s_guildUpdateTimestamps.m_data[i].m_guildId == guildId) {
            if (Players::s_guildUpdateTimestamps.m_data[i].m_timestamp == timestamp) {
                return 1;
            }

            index = i;
            break;
        }
    }

    if (index == -1) {
        index = Players::s_guildUpdateTimestamps.m_count;
        Players::s_guildUpdateTimestamps.SetCount(index + 1);
        Players::s_guildUpdateTimestamps.m_data[index].m_guildId = guildId;
    }

    Players::s_guildUpdateTimestamps.m_data[index].m_timestamp = timestamp;
    g_guildInfoCache.Invalidate(guildId);
    g_guildInfoCache.GetRecord(guildId, guid, GuildTimestampChanged, nullptr, false);

    return 1;
}

int32_t Players::OnUpdateInventoryComponent(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        Players::UpdateInventoryComponent(player, static_cast<INVENTORY_SLOTS>((fieldOffset - offsetof(CGPlayerData, playerVisibleItems)) / sizeof(VisibleItem_C)), static_cast<const VisibleItem_C*>(oldValue));
    }

    return 1;
}

int32_t OnUpdatePlayerScriptEvent(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    FrameScript_SignalEvent(reinterpret_cast<uintptr_t>(param), "%s", "player");

    return 1;
}

void SignalPlayerSkillStatEvents() {
    FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_ATTACK, "%s", "player");
    FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_DEFENSE, "%s", "player");
    FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_RANGED_ATTACK_POWER, "%s", "player");
}

int32_t SignalPetSpellPowerUpdate(WOWGUID guid) {
    if (ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_SPELL_POWER_UPDATE, nullptr);
    }

    return 1;
}

int32_t OnHonorCurrencyChanged(WOWGUID guid, uint32_t offset, uint32_t count, const void* value) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && player.PlayerData().m_playerFieldHonorCurrency < *static_cast<const uint32_t*>(value)) {
        SI2::PlaySoundKit("LOOTWINDOWCOINSOUND", nullptr, nullptr, nullptr);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_HONOR_CURRENCY_UPDATE, nullptr);
    FrameScript_SignalEvent(SCRIPT_EVENT_CURRENCY_DISPLAY_UPDATE, nullptr);

    return 1;
}

int32_t OnArenaCurrencyChanged(WOWGUID guid, uint32_t offset, uint32_t count, const void* value) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && player.PlayerData().m_playerFieldArenaCurrency < *static_cast<const uint32_t*>(value)) {
        SI2::PlaySoundKit("LOOTWINDOWCOINSOUND", nullptr, nullptr, nullptr);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_HONOR_CURRENCY_UPDATE, nullptr);
    FrameScript_SignalEvent(SCRIPT_EVENT_CURRENCY_DISPLAY_UPDATE, nullptr);

    return 1;
}

int32_t OnUpdatePlayerGlyph(WOWGUID guid, uint32_t offset, uint32_t count, const void* value) {
    Player player = Player::Find(guid);

    if (!player) {
        return 1;
    }

    uint32_t slot = Players::GetGlyphFieldIndex(offset);

    if (value && g_glyphPropertiesDB.GetRecord(*static_cast<const int32_t*>(value))) {
        if (g_glyphPropertiesDB.GetRecord(Players::GetGlyph(player, slot))) {
            FrameScript_SignalEvent(SCRIPT_EVENT_GLYPH_UPDATED, "%d", slot + 1);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_GLYPH_REMOVED, "%d", slot + 1);
        }
    } else if (g_glyphPropertiesDB.GetRecord(Players::GetGlyph(player, slot))) {
        FrameScript_SignalEvent(SCRIPT_EVENT_GLYPH_ADDED, "%d", slot + 1);
    }

    return 1;
}

int32_t OnUpdatePlayerGlyphSlotsEnabled(WOWGUID guid, uint32_t offset, uint32_t count, const void* value) {
    Player player = Player::Find(guid);

    if (player) {
        uint32_t enabled = *static_cast<const uint32_t*>(value);

        for (uint32_t i = 0; i < NUM_GLYPH_SLOTS; i++) {
            uint32_t bit = 1 << i;

            if (Players::IsGlyphSlotEnabled(player, i)) {
                if (!(bit & enabled)) {
                    FrameScript_SignalEvent(SCRIPT_EVENT_GLYPH_ENABLED, "%d", i + 1);
                }
            } else if (bit & enabled) {
                FrameScript_SignalEvent(SCRIPT_EVENT_GLYPH_DISABLED, "%d", i + 1);
            }
        }
    }

    return 1;
}

int32_t Players::TrackingMaskUpdateProc(WOWGUID guid, void* param) {
    if (GameObject object = GameObject::Find(guid)) {
        GameObjects::CheckForPassiveHighlight(object);
    }

    return 1;
}

int32_t Players::AuraVisionUpdateHandler(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::AuraVisionUpdated(unit, *static_cast<uint8_t*>(param));
    }

    return 1;
}

int32_t OnUpdateQuest(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    Player player = Player::Find(guid);

    if (!player) {
        return 1;
    }

    if (Units::IsActivePlayer(player)) {
        Players::QueryQuestGiverStatusMultiple();
    }

    CGQuestLog::Update(1);
    uint32_t slot = (offset - 0x28) / sizeof(PlayerQuestLogEntry);
    PlayerQuestLogEntry* entry = slot > MAX_QUESTLOG_QUESTS ? nullptr : &player.PlayerData().playerQuestLog[slot];
    const PlayerQuestLogEntry* old = static_cast<const PlayerQuestLogEntry*>(value);
    uint32_t questId = entry->m_questId;
    WOWGUID none = { 0 };

    if (questId && (questId != old->m_questId || (!(entry->m_state & QUEST_LOG_ENTRY_FAILED) && (old->m_state & QUEST_LOG_ENTRY_FAILED)))) {
        QuestCache* quest = g_questDBCache.GetRecord(questId, none, Players::QuestAcceptCallback, nullptr, false);

        if (quest) {
            CGGameUI::DisplayError(ERR_QUEST_ACCEPTED_S, quest->m_name);

            if (quest->m_infoId == 1) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_ELITE_QUESTS);
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_GROUPS);
            }

            if (!IsTutorialFlagged(TUTORIAL::TUTORIAL_QUEST_LOG) && ++Players::s_questsAccepted >= 4) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_QUEST_LOG);
            }

            FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_ACCEPTED, "%d", CGQuestLog::GetQuestIndex(quest->m_id));
        }
    }

    QuestCache* quest = g_questDBCache.GetRecord(entry->m_questId, none, nullptr, nullptr, false);

    if (quest) {
        int32_t index = CGQuestLog::GetQuestIndex(quest->m_id) - 1;

        if (index >= 0 && (quest->m_flags & QUEST_TEMPLATE_FLAGS::QUEST_FLAG_AUTO_COMPLETE) && CGQuestLog::IsQuestCompleteEx(index, 1)) {
            WOWGUID self = player->m_obj->m_guid;
            Players::CompleteQuest(self, quest->m_id);
        }
    }

    if (old && old->m_questId && entry->m_questId != old->m_questId) {
        RemoveQuestPointDisplay(old->m_questId);
    }

    return 1;
}

void Players::SetActiveMirrorHandlers(Player player) {
    STORM_ASSERT_FATAL(player->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_UNIT, 0x10, 8, CritterUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);

    for (uint32_t i = 0x2C0; i < 0x378; i += 8) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x3F8; i <= 0x4D0; i += 8) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x4D8; i <= 0x508; i += 8) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x570; i <= 0x668; i += 8) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x670; i <= 0x768; i += 8) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x28; i < 0x21C; i += 20) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 20, OnUpdateQuest, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x11B0; i < 0x1214; i += 4) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 4, ReportDailyQuestsRemaining, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xFF8, 4, OnUpdateMoney, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_UNIT, 0x18, 8, CharmChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_UNIT, 0x1D3, 1, OnUpdateShapeshiftForm, nullptr, HANDLER_PRIORITY_NORMAL, 1);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x770, 8, FarsightChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 1);

    for (uint32_t i = 0x778; i < 0x790; i += 8) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 8, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_KNOWN_TITLES_UPDATE)), HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x790, 8, SignalKnownCurrencyTypesUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 1);

    for (uint32_t i = 0x7A6; i < 0xDA6; i += 12) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i - 2, 2, SkillRankChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 2, SkillMaxRankChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i + 4, 2, SkillMaxRankChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i + 2, 2, SignalPlayerSkillStatEventsAndRefresh, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1B, 1, OnUpdateRestState, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xFF4, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_UPDATE_EXHAUSTION)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x798, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_XP_UPDATE)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x79C, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_XP_UPDATE)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xFFC, 0x1C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1018, 0x1C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1034, 0x1C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1050, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10D4, 2, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10E0, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10D8, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1C, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_RANK_CHANGED)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10E7, 1, OnUpdatePlayerAuraVision, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10E4, 2, OnUpdatePlayerOverrideSpellsID, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10E8, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_UPDATE_FACTION)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1150, 0x54, OnArenaTeamsChanged, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x11A4, 4, reinterpret_cast<MIRRORHANDLERFUNC>(OnHonorCurrencyChanged), nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x11A8, 4, reinterpret_cast<MIRRORHANDLERFUNC>(OnArenaCurrencyChanged), nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10EC, 0x64, SignalCombatRatingUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xDEC, 4, SignalCombatRatingUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xDB0, 0x34, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_UNIT, 0x88, 0x38, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);

    for (uint32_t i = 0x1214; i < 0x1224; i += 4) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 4, OnUpdatePlayerRuneRegen, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xDAC, 4, OnUpdatePlayerTrackingMask, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1060, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x105C, 4, SignalCombatRatingUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1224, 0xC, OnUpdatePlayerNoReagentCost, nullptr, HANDLER_PRIORITY_NORMAL, 0);

    for (uint32_t i = 0x1248; i < 0x1260; i += 4) {
        ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, 4, reinterpret_cast<MIRRORHANDLERFUNC>(OnUpdatePlayerGlyph), nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1260, 4, reinterpret_cast<MIRRORHANDLERFUNC>(OnUpdatePlayerGlyphSlotsEnabled), nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1264, 4, reinterpret_cast<MIRRORHANDLERFUNC>(SignalPetSpellPowerUpdate), nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void Players::UnsetActiveMirrorHandlers(Player player) {
    STORM_ASSERT_FATAL(player->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_UNIT, 0x10, CritterUpdate, nullptr);

    for (uint32_t i = 0x2C0; i < 0x378; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x3F8; i <= 0x4D0; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x4D8; i <= 0x508; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x570; i <= 0x668; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x670; i <= 0x768; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x28; i < 0x21C; i += 20) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, OnUpdateQuest, nullptr);
    }

    for (uint32_t i = 0x11B0; i < 0x1214; i += 4) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, ReportDailyQuestsRemaining, nullptr);
    }

    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xFF8, OnUpdateMoney, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_UNIT, 0x18, CharmChangeHandler, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x770, FarsightChangeHandler, nullptr);

    for (uint32_t i = 0x778; i < 0x790; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_KNOWN_TITLES_UPDATE)));
    }

    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x790, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_KNOWN_CURRENCY_TYPES_UPDATE)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_UNIT, 0x1D3, OnUpdateShapeshiftForm, nullptr);

    for (uint32_t i = 0x7A6; i < 0xDA6; i += 12) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i - 2, SkillRankChangeHandler, nullptr);
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, SkillMaxRankChangeHandler, nullptr);
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i + 4, SkillMaxRankChangeHandler, nullptr);
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i + 2, SignalPlayerSkillStatEventsAndRefresh, nullptr);
    }

    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1B, OnUpdateRestState, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xFF4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_UPDATE_EXHAUSTION)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x798, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_XP_UPDATE)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x79C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_XP_UPDATE)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xFFC, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1018, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1034, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1050, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10D4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10E0, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10D8, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_RANK_CHANGED)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10E7, OnUpdatePlayerAuraVision, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10E4, OnUpdatePlayerOverrideSpellsID, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10E8, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_UPDATE_FACTION)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1150, OnArenaTeamsChanged, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x11A4, reinterpret_cast<MIRRORHANDLERFUNC>(OnHonorCurrencyChanged), nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x11A8, reinterpret_cast<MIRRORHANDLERFUNC>(OnArenaCurrencyChanged), nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x10EC, SignalCombatRatingUpdate, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xDEC, SignalCombatRatingUpdate, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xDB0, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x88, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));

    for (uint32_t i = 0x1214; i < 0x1224; i += 4) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, OnUpdatePlayerRuneRegen, nullptr);
    }

    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0xDAC, OnUpdatePlayerTrackingMask, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1060, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x105C, SignalCombatRatingUpdate, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1224, OnUpdatePlayerNoReagentCost, nullptr);

    for (uint32_t i = 0x1248; i < 0x1260; i += 4) {
        ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, i, reinterpret_cast<MIRRORHANDLERFUNC>(OnUpdatePlayerGlyph), nullptr);
    }

    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1260, reinterpret_cast<MIRRORHANDLERFUNC>(OnUpdatePlayerGlyphSlotsEnabled), nullptr);
    ClntObjMgrUnsetObjMirrorHandler(player->m_obj->m_guid, ID_PLAYER, 0x1264, reinterpret_cast<MIRRORHANDLERFUNC>(SignalPetSpellPowerUpdate), nullptr);
}

int32_t OnUpdatePlayerOverrideSpellsID(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    if (ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__)) {
        CGSpellBook::UpdateUsable();
        CGSpellBook::UpdateSelection();
        CGActionBar::UpdateOverrideSpellBar();
        CGActionBar::UpdateBonusBar();
    }

    return 1;
}

int32_t OnUpdatePlayerAuraVision(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        uint8_t changed = *static_cast<const uint8_t*>(value) ^ player.PlayerData().m_auraVision;

        if (changed & AURA_VISION_FLAG_INVISIBILITY_DETECT) {
            CGWorldFrame::UpdateScreenEffect();
        }

        ClntObjMgrEnumVisibleObjects(Players::AuraVisionUpdateHandler, &changed);
    }

    return 1;
}

void Players::OnLevelChange(Player player) {
    if (Units::IsActivePlayer(player)) {
        CGSpellBook::UpdateSpells(0, 0, 0);
        CGClassTrainer::RefreshList();
        Units::NamePlateUpdateLevels(true);
        FrameScript_SignalEvent(SCRIPT_EVENT_PVPQUEUE_ANYWHERE_UPDATE_AVAILABLE, nullptr);
    }
}

int32_t SkillMaxRankChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    CGClassTrainer::RefreshList();
    CGTradeSkillInfo::RefreshList(0);
    PlayerSignalSkillStatChanges();
    return 1;
}

int32_t SkillRankChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    uint32_t newRank = *static_cast<const uint16_t*>(value);
    Player player = Player::Find(guid);
    uint32_t index = (offset - offsetof(CGPlayerLocalData, m_playerSkillInfo[0].m_rank)) / sizeof(PlayerSkillInfo);

    STORM_ASSERT_FATAL(index < NUM_PLAYER_SKILLS);

    if (player && Players::GetSkillValue(player, index) != newRank) {
        SignalPlayerSkillStatEvents();
        uint32_t oldRank = Players::GetSkillValue(player, index);
        ConsolePrintf("Skill %d increased from %d to %d", Players::GetSkillLineID(player, index), newRank, oldRank);
        PlayerSignalSkillStatChanges();
        SkillLineRec* skillLine = g_skillLineDB.GetRecord(Players::GetSkillLineID(player, index));
        const SkillRaceClassInfoRec* info = SpellTableLookupInfo(player.Fields().raceID, player.Fields().classId, Players::GetSkillLineID(player, index));

        if (skillLine) {
            if (info && !(info->m_flags & (SKILL_RACE_CLASS_FLAG_HIDDEN | SKILL_RACE_CLASS_FLAG_SINGLE_RANK))) {
                if (!newRank) {
                    CGGameUI::DisplayError(ERR_SKILL_GAINED_S, skillLine->m_displayName_lang);
                } else if (static_cast<int32_t>(Players::GetSkillValue(player, index)) > 0) {
                    CGGameUI::DisplayError(ERR_SKILL_UP_SI, skillLine->m_displayName_lang, Players::GetSkillValue(player, index));
                }
            }

            if (skillLine->m_categoryID == SKILL_LINE_CATEGORY_SECONDARY_SKILLS || skillLine->m_categoryID == SKILL_LINE_CATEGORY_PROFESSIONS) {
                Players::QueryQuestGiverStatusMultiple();
            }
        }
    }

    CGClassTrainer::RefreshList();
    CGTradeSkillInfo::RefreshList(0);
    CGMerchantInfo::RefreshList();
    return 1;
}

int32_t InventoryUpdate(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    Player player = Player::Find(guid);

    if (!player) {
        return 1;
    }

    uint32_t slot = (offset - offsetof(CGPlayerLocalData, m_playerFieldInvSlotHead)) / sizeof(WOWGUID);
    WOWGUID item;
    item.m_guid = player.State().m_items.m_bag.GetItemGuid(slot);

    if (*static_cast<const WOWGUID*>(value) != item) {
        CGGameUI::UnlockItem(item);
    }

    if (slot == INVSLOT_MAINHAND || slot == INVSLOT_OFFHAND) {
        CGActionBar::UpdateAttackAction();
    } else if (slot == INVSLOT_RANGED) {
        CGActionBar::UpdateRangedAttackAction();
    }

    if (slot <= EQUIPPED_LAST) {
        Players::CountEquippedGems(player);

        if (item) {
            FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_EQUIPMENT_CHANGED, "%d%d", slot + 1, 1);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_EQUIPMENT_CHANGED, "%d", slot + 1);
        }

        return 1;
    }

    if ((slot >= BANKGENERIC_FIRST && slot <= BANKGENERIC_LAST) || (slot >= BANKBAG_FIRST && slot <= BANKBAG_LAST)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYERBANKSLOTS_CHANGED, "%d", slot - BANKGENERIC_FIRST + 1);
    }

    return 1;
}

int32_t OnUpdateShapeshiftForm(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    Unit unit = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (unit) {
        if (unit.State().m_appearance->m_shapeshiftSuppressed) {
            unit.State().m_appearance->m_shapeshiftSuppressed = 0;

            if (unit.State().m_appearance->m_displayId == static_cast<int32_t>(unit.Fields().unitFieldNativedisplayid)) {
                unit.State().m_appearance->m_displayId = 0;
                unit->UpdateDisplayInfo(0);
            }
        }

        if (Units::IsShapeShifted(unit)) {
            SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(unit));

            if (form && !(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_INTERACT)) {
                CGGameUI::ClearInteractTarget(CGGameUI::m_interactTarget, 0);
            }

            if (!CGMinimapFrame::s_trackingSpell && !CGMinimapFrame::s_trackingInfo) {
                int32_t shapeshift = Units::GetShapeshiftForm(unit);
                SpellRec spell;

                for (uint32_t i = 0; i < s_trackingSpells.m_count; i++) {
                    g_spellDB.GetRecord(s_trackingSpells.m_data[i], &spell);

                    if (SpellRec::UsableInShapeshift(&spell, shapeshift - 1)) {
                        Spell_C::CastSpell(s_trackingSpells.m_data[i], nullptr, WOWGUID(), false);
                        break;
                    }
                }
            }
        } else if (value) {
            uint8_t oldForm = *static_cast<const uint8_t*>(value);

            if (oldForm == 1 || oldForm == 2 || oldForm == 3 || oldForm == 4 || oldForm == 5 || oldForm == 8 || oldForm == 29 || oldForm == 31) {
                C3Vector position = unit->GetPosition();

                if (Units::s_activeMover == unit->m_obj->m_guid || Units::IsActivePlayer(unit)) {
                    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");
                    int32_t listenerAtCharacter = s_listenerAtCharacter->m_intValue;
                    SE2SoundKitProperties properties;
                    properties.ResetToDefaults();
                    properties.m_volumeScale = listenerAtCharacter ? 0.65f : 1.0f;
                    properties.m_priority = SI2_PRIORITY_OBJECT;
                    SI2::PlaySoundKit(SOUND_ENTRY_ID_DRUID_MORPH_IMPACT_BASE, listenerAtCharacter ? nullptr : &position, nullptr, &properties, 0, nullptr, 1, 0);
                } else {
                    SI2::PlaySoundKit(SOUND_ENTRY_ID_DRUID_MORPH_IMPACT_BASE, &position, nullptr, nullptr, 0, nullptr, 1, 0);
                }
            }
        }
    }

    CGSpellBook::UpdateUsable();
    CGSpellBook::UpdateSelection();
    CGActionBar::UpdateShapeShiftBar();
    CGActionBar::UpdateBonusBar();
    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
    return 1;
}

int32_t OnArenaTeamsChanged(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    CGArenaTeamInfo::UpdateTeams(1);
    return 1;
}

int32_t SignalCombatRatingUpdate(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    FrameScript_SignalEvent(SCRIPT_EVENT_COMBAT_RATING_UPDATE, nullptr);
    PlayerSignalSkillStatChanges();
    return 1;
}

int32_t OnUpdatePlayerNoReagentCost(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    CGSpellBook::UpdateUsable();
    return 1;
}

int32_t CritterUpdate(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        CGActionBar::UpdateCritter(static_cast<const WOWGUID*>(value)->GetEntry());
        CGActionBar::UpdateCritter(player.Fields().unitFieldCritter.GetEntry());
        CGSpellBook::SendCompanionUpdate(COMPANION_TYPE_CRITTER);
    }

    return 1;
}

int32_t CharmChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    Player player = Player::Find(guid);

    if (player) {
        Units::UpdateReaction(player, false);

        if (guid == ClntObjMgrGetActivePlayer()) {
            FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
        }
    }

    return 1;
}

int32_t SignalPlayerSkillStatEventsAndRefresh(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    if (ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_ATTACK, "%s", "player");
        FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_DEFENSE, "%s", "player");
        FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_RANGED_ATTACK_POWER, "%s", "player");
    }

    PlayerSignalSkillStatChanges();
    return 1;
}

int32_t ReportDailyQuestsRemaining(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    Player player = Player::Find(guid);

    if (!player) {
        return 1;
    }

    if (Units::IsActivePlayer(player)) {
        Players::QueryQuestGiverStatusMultiple();
    }

    int32_t completed = 0;

    for (uint32_t i = 0; i < MAX_DAILY_QUESTS; i++) {
        if (player.PlayerData().m_playerFieldDailyQuests1[i]) {
            completed++;
        }
    }

    if (!completed && s_dailyQuestsUntouched) {
        return 1;
    }

    char text[3000];

    if (completed == 25) {
        SStrPrintf(text, sizeof(text), FrameScript_GetFormat("NO_DAILY_QUESTS_REMAINING", -1, GENDER_NOT_APPLICABLE));
        s_dailyQuestsUntouched = false;
    } else {
        SStrPrintf(text, sizeof(text), FrameScript_GetFormat("DAILY_QUESTS_REMAINING", -1, GENDER_NOT_APPLICABLE), 25 - completed);
        s_dailyQuestsUntouched = completed == 0;
    }

    if (text[0]) {
        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    return 1;
}

int32_t OnUpdateMoney(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    SI2::PlaySoundKit("LOOTWINDOWCOINSOUND", nullptr, nullptr, nullptr);
    CGClassTrainer::RefreshList();
    FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_MONEY, nullptr);
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::QueryQuestGiverStatusMultiple();
    }

    uint32_t tradeMoney = CGTradeInfo::GetPlayerTradeMoney();

    if (!tradeMoney || !player) {
        return 1;
    }

    uint32_t coinage = Units::IsActivePlayer(player) ? player.PlayerData().m_playerFieldCoinage : 0;

    if (tradeMoney > coinage) {
        CGTradeInfo::RemoveMoney(tradeMoney - Players::GetCoinage(player));
    }

    return 1;
}

int32_t OnUpdateRestState(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_EXHAUSTION, nullptr);
    Player player = Player::Find(guid);

    if (player) {
        uint32_t state = player.PlayerData().restState;

        if (state < sizeof(s_restStateInfo) / sizeof(s_restStateInfo[0])) {
            if (s_restStateInfo[state].m_error != ERR_MAX_VALUE) {
                CGGameUI::DisplayError(s_restStateInfo[state].m_error);
            }

            if (s_restStateInfo[state].m_tutorial != TUTORIAL::NUM_TUTORIALS) {
                CGTutorial::TriggerTutorial(s_restStateInfo[state].m_tutorial);
            }
        }
    }

    return 1;
}

int32_t OnUpdatePlayerTrackingMask(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    ClntObjMgrEnumVisibleObjects(Players::TrackingMaskUpdateProc, nullptr);
    return 1;
}

int32_t OnUpdatePlayerRuneRegen(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    Player player = Player::Find(guid);

    if (!player) {
        return 1;
    }

    float rate = *static_cast<const float*>(value);
    uint32_t type = (offset - 0x1214) >> 2;
    uint32_t predicted = CGRuneInfo::GetPredictedRunes();
    float current = Players::GetRuneRegen(player, type);

    if (rate < 0.01f || current < 0.01f) {
        return 1;
    }

    for (int32_t i = 0; i < CGRuneInfo::MAX_RUNE_SLOTS; i++) {
        if (static_cast<uint32_t>(CGRuneInfo::GetRuneTypeByIndex(i, false)) != type || ((1 << i) & predicted) || !CGRuneInfo::GetRuneLastUsedTime(i)) {
            continue;
        }

        uint32_t now = FrameTime::s_curTimeMs;
        double progress = (now - CGRuneInfo::GetRuneLastUsedTime(i)) * rate * 0.001;
        float clamped = static_cast<float>(progress);

        if (progress > 1.0) {
            progress = 1.0;
            clamped = 1.0f;
        } else if (progress < 0.0) {
            progress = 0.0;
            clamped = 0.0f;
        }

        CGRuneInfo::SetRuneLastUsedTime(i, FrameTime::s_curTimeMs - static_cast<uint32_t>(progress * 1000.0 / current));
        CGRuneInfo::ComputeRuneRechargeTime(i, clamped);
        CGActionBar::SignalUpdateCooldown();
    }

    return 1;
}

int32_t FarsightChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    STORM_ASSERT_FATAL(guid == ClntObjMgrGetActivePlayer());

    Player player = Player::Find(guid);

    if (!player) {
        return 1;
    }

    CGObject_C* target = ClntObjMgrObjectPtr(WOWGUID{ Players::GetFarSightGuid(player) }, TYPE_OBJECT, __FILE__, __LINE__);

    if (target) {
        Players::ToggleFarSight(player, target);
        CGPetInfo::FindPossessedSpell();
    } else {
        Players::ClearFarSight(player);
        CGPetInfo::SetPossessedSpell(0);
    }

    CGPetInfo::UpdatePetTempBar();
    FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_FARSIGHT_FOCUS_CHANGED, nullptr);

    if (player.Fields().unitFieldHealth <= 0) {
        CGGameUI::UpdateActivePlayer();
    }

    return 1;
}
