#include "game/data/tables/CreatureLooks.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitFieldChanges.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/data/db/tables.h"
#include "game/data/Types.h"
#include <malloc.h>
#include "engine/base/CDataStore.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/event/Event.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "engine/math/cmath.h"
#include "engine/math/crandom.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/app/Client.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CreatureDisplayInfoRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/DanceMovesRec.h"
#include "game/data/records/FactionTemplateRec.h"
#include "game/data/records/GemPropertiesRec.h"
#include "game/data/records/GlyphPropertiesRec.h"
#include "game/data/records/ItemBagFamilyRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/records/ItemSetRec.h"
#include "game/data/records/ItemSubClassRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/SoundEntriesRec.h"
#include "game/data/records/SpellCastTimesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/data/records/TeamContributionPointsRec.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/app/LoadingScreen.h"
#include "game/spells/Spell_C.h"
#include "game/spells/SpellEnums.h"
#include "game/network/Types.h"
#include "game/data/cache/CGPetition.h"
#include "game/data/cache/ItemStats.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/items/Items.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/sound/UnitSound_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/data/cache/QuestCache.h"
#include "game/entities/objects/Types.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/ui/pvp/CommentatorFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/ui/guild/GuildBankFrame.h"
#include "game/ui/guild/GuildInfo.h"
#include "game/ui/inventory/ItemTextFrame.h"
#include "game/ui/group/LFGInfo.h"
#include "game/ui/loot/LootFrame.h"
#include "game/ui/trade/MerchantFrame.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/guild/PetitionInfo.h"
#include "game/ui/quests/QuestFrame.h"
#include "game/ui/quests/QuestLog.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/unit-frames/RuneInfo.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/abilities/TalentInfo.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/framework/Types.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"
#include "game/ui/input/Cursor.h"
#include "game/ui/input/InputControl.h"
#include "game/world/time/FrameTime.h"
#include "game/world/World.h"
#include "game/network/connection/WDataStore.h"
#include "game/network/client-services/ClientServices.h"
#include <array>
#include <iterator>
#include <new>
#include <vector>
#include <ctime>
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/LockRec.h"
#include "game/data/records/SpellItemEnchantmentRec.h"
#include "game/entities/game-objects/GameObject.h"
#include "game/ui/guild/CGTabardCreationFrame.h"
#include "game/world/AreaList.h"
#include "game/ui/social/FriendList.h"
#include <malloc.h>
#include "engine/services/SysMessage.h"
#include "engine/math/C2Vector.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/ItemLimitCategoryRec.h"
#include "game/data/records/SpellEffectCameraShakesRec.h"
#include "game/data/names/NameCache.h"
#include "game/spells/SpellTable.h"
#include "game/entities/items/Item.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/corpses/Corpses.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"
#include "game/ui/calendar/Calendar.h"
#include "game/ui/chat/CGAutoCompleteName.h"
#include "game/ui/inventory/CGBankInfo.h"
#include "game/ui/inventory/ContainerFrame.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/character/PaperDollInfoFrame.h"
#include "game/ui/character/ReputationInfo.h"
#include "game/ui/unit-frames/RuneInfo.h"
#include "game/ui/abilities/TradeSkillFrame.h"
#include "game/ui/tooltips/Tooltip.h"
#include <cstdlib>
#include "engine/models/M2Model.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/app/Client.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/data/cache/GuildStats.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/ui/trade/TradeFrame.h"
#include <cmath>
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/data/names/ValidateName.h"
#include "game/ui/framework/ScriptEvents.h"
#include <cstdio>
#include <cstring>
#include "game/data/records/EmotesRec.h"
#include "game/data/records/EmotesTextRec.h"
#include "game/data/records/TaxiNodesRec.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/loot/LootRoll.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/ui/pvp/ArenaTeamInfo.h"
#include "game/ui/guild/GuildRegistrar.h"
#include "game/ui/guild/PetitionInfo.h"
#include "game/ui/guild/PetitionVendor.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/map/TaxiMapFrame.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/unit-frames/PortraitButton.h"
#include "game/app/DebugFeatures.h"

struct GUILDUPDATETIMESTAMP {
    uint32_t m_guildId;
    uint32_t m_timestamp;
};

struct InitialSpellStruct {
    uint32_t m_spellId;
    uint16_t m_slot;
    uint16_t unused_0006;
};

struct QuestItemLoot {
    uint32_t m_itemId;
    uint32_t m_count;
    uint32_t m_totalCount;
};

struct RestStateInfo {
    UIErrors m_error;
    uint32_t m_tutorial;
};

int32_t CGPlayer_C::s_turnInArenaCharter;

static const UIErrors s_taxiReplyErrors[13] = {
    ERR_MAX_VALUE,
    ERR_TAXIUNSPECIFIEDSERVERERROR,
    ERR_TAXINOSUCHPATH,
    ERR_TAXINOTENOUGHMONEY,
    ERR_TAXITOOFARAWAY,
    ERR_TAXINOVENDORNEARBY,
    ERR_TAXINOTVISITED,
    ERR_TAXIPLAYERBUSY,
    ERR_TAXIPLAYERALREADYMOUNTED,
    ERR_TAXIPLAYERSHAPESHIFTED,
    ERR_TAXIPLAYERMOVING,
    ERR_TAXISAMENODE,
    ERR_TAXINOTSTANDING,
};

uint32_t CGPlayer_C::s_displayId;

static int32_t s_areaTriggerEnd;

static int32_t s_areaTriggerStart;

static AreaTriggerRec* s_currentAreaTrigger;

static uint32_t s_areaTriggerTimer;

static int32_t s_areaTriggerMapID;

static int32_t s_defenseSpellId;

static uint32_t s_playerProficiencies[ITEM_CLASS::NUM_ITEM_CLASSES];

static uint32_t s_bindAreaId;

static uint32_t s_bindMapId;

static int32_t s_bindPointSet;

static int32_t s_playerRenderDisabled;

static uint32_t s_attackSwingErrorTime;

WOWGUID CGPlayer_C::s_lastVendorListReceived;

static WOWGUID s_lastBinderGuid;

static int32_t s_attackSwingError;

static uint32_t s_pendingMovie;

WOWGUID CGPlayer_C::s_resurrectOfferer;

static uint32_t s_visibleAuraEffectDisplay;

uint32_t CGPlayer_C::s_resurrectOfferSickness;

uint32_t CGPlayer_C::s_resurrectOfferUseTimer;

static uint32_t s_visibleAuraEffectFlags;

static uint8_t s_tabardSavePending;

static const UIErrors s_guildEmblemErrors[6] = { ERR_GUILDEMBLEM_SUCCESS, ERR_GUILDEMBLEM_INVALID_TABARD_COLORS, ERR_GUILDEMBLEM_NOGUILD, ERR_GUILDEMBLEM_NOTGUILDMASTER, ERR_GUILDEMBLEM_NOTENOUGHMONEY, ERR_MAX_VALUE };

static WOWGUID s_giftWrapItem;

static InspectData* s_inspectData;

static InspectItem s_emptyInspectItem;

uint32_t CGPlayer_C::s_lastUpdatePVPSequence;

WOWGUID CGPlayer_C::s_lastUpdatePVPGroup;

uint32_t CGPlayer_C::s_lastUpdatePVPTime;

uint32_t CGPlayer_C::s_lastUpdateSequence;

WOWGUID CGPlayer_C::s_lastUpdateGroup;

uint32_t CGPlayer_C::s_lastUpdateTime;

static WOWGUID s_lastTrainerRequest;

static MerchantItem s_vendorItems[MAX_MERCHANT_ITEMS];

static int32_t s_questsAccepted;

static WOWGUID s_questListNpc;

static uint32_t s_questListIds[QUESTGIVER_MAX_QUEST_COUNT];

static uint32_t s_questListStatus[QUESTGIVER_MAX_QUEST_COUNT]; // QUEST_LIST_TYPE

static uint32_t s_questListLevels[QUESTGIVER_MAX_QUEST_COUNT];

static uint32_t s_questListFlags[QUESTGIVER_MAX_QUEST_COUNT];

static uint32_t s_questListRepeatable[QUESTGIVER_MAX_QUEST_COUNT];

static uint32_t s_questFailedReason;

static WOWGUID s_spiritHealer;

static WOWGUID s_talentMaster;

static WOWGUID s_binder;

static C3Vector s_bindPosition;

static int32_t s_actionButtons[144];

static TSGrowableArray<InitialSpellStruct> s_initialSpells;

static TSFixedArray<uint32_t> s_weaponSkills;

static TSGrowableArray<GUILDUPDATETIMESTAMP> s_guildUpdateTimestamps;

static TSGrowableArray<ITEMSWAP> s_itemSwaps;

static const int32_t s_trivialLevelDifference[20] = {
    4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8
};

static uint32_t s_combatModeExitCount;

static int32_t s_dualWieldSpell;

static uint32_t s_missileTrajectorySequence;

static const RestStateInfo s_restStateInfo[3] = {
    { ERR_MAX_VALUE, TUTORIAL::NUM_TUTORIALS },
    { ERR_EXHAUSTION_RESTED, TUTORIAL::TUTORIAL_RESTED },
    { ERR_EXHAUSTION_NORMAL, TUTORIAL::NUM_TUTORIALS },
};

static int32_t s_zoneUpdateCounter;

static bool s_dailyQuestsUntouched;

// The items a quest message lists, each an item, a number of them and a display. All of them are read; those past the
// tables are dropped.
template <size_t Size>
static void ReadQuestItems(CDataStore* msg, uint32_t count, uint32_t (&items)[Size], uint32_t (&counts)[Size], uint32_t (&displays)[Size]) {
    for (uint32_t i = 0; i < count; i++) {
        uint32_t item = msg->read<uint32_t>();
        uint32_t number = msg->read<uint32_t>();
        uint32_t display = msg->read<uint32_t>();

        if (i < Size) {
            items[i] = item;
            counts[i] = number;
            displays[i] = display;
        }
    }
}

static int32_t OnUpdatePVPTitle(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGGameUI::UnitNameUpdate(guid);

    return 1;
}

static int32_t PetChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    if (guid == ClntObjMgrGetActivePlayer() || CGGameUI::IsPartyMember(guid)) {
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

        if (!player) {
            SErrDisplayAppFatalMessage("", "", 0);
        }

        for (int32_t i = 0; i < 2; i++) {
            WOWGUID oldGuid = static_cast<const WOWGUID*>(oldValue)[i];
            WOWGUID newGuid = i ? player->Fields().unitFieldSummon : player->Fields().unitFieldCharm;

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

static int32_t GuildRankUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    if (guid == ClntObjMgrGetActivePlayer()) {
        CGGuildInfo::QueryPermissions();
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_GUILD_UPDATE, nullptr);

    return 1;
}

static int32_t DuelTeamUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateReaction(unit, true);
    }

    return 1;
}

static int32_t GetWeaponSubClassCount(int32_t* count) {
    STORM_ASSERT_FATAL(count);

    int32_t maxSubClass = 0;
    BOOL found = 0;
    int32_t index = g_itemSubClassDB.GetNumRecords();

    while (index--) {
        const ItemSubClassRec* rec = g_itemSubClassDB.GetRecordByIndex(index);

        if (rec->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            found = 1;

            if (maxSubClass <= rec->m_subClassID) {
                maxSubClass = rec->m_subClassID;
            }
        }
    }

    *count = maxSubClass + 1;

    return found;
}

static int32_t OnUpdateInebriation(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        float drunkness = player->GetDrunknessTurnValue();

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

static int32_t OnUpdatePlayerHairColor(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        if (player->State().m_appearance->m_characterComponent) {
            player->State().m_appearance->m_characterComponent->SetHairColor(player->PlayerData().hairColorID, true, nullptr);
        }

        if (ClntObjMgrGetActivePlayer() == guid) {
            CGBarberShop::AppearanceApplied();
            return 1;
        }

        CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
    }

    return 1;
}

static int32_t OnUpdatePlayerSkinID(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        if (player->State().m_appearance->m_characterComponent) {
            player->State().m_appearance->m_characterComponent->SetSkinColor(player->PlayerData().skinID, true, false, nullptr);
        }

        if (ClntObjMgrGetActivePlayer() == guid) {
            CGBarberShop::AppearanceApplied();
            return 1;
        }

        CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
    }

    return 1;
}

static int32_t OnUpdatePlayerHairStyle(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        bool activePlayer = ClntObjMgrGetActivePlayer() == guid;
        CCharacterComponent* component = player->State().m_appearance->m_characterComponent;

        if (component) {
            component->SetHairStyle(player->PlayerData().hairStyleID, nullptr);

            if (!(player->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) && (!activePlayer || !CGBarberShop::IsEnabled())) {
                VisibleItem_C* head = &player->PlayerData().playerVisibleItems[INVSLOT_HEAD];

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

static int32_t OnUpdatePlayerFacialStyle(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        bool activePlayer = ClntObjMgrGetActivePlayer() == guid;
        CCharacterComponent* component = player->State().m_appearance->m_characterComponent;

        if (component) {
            component->SetBeardStyle(player->PlayerData().facialHairStyleID, true, nullptr);

            if (!(player->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) && (!activePlayer || !CGBarberShop::IsEnabled())) {
                VisibleItem_C* head = &player->PlayerData().playerVisibleItems[INVSLOT_HEAD];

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

static void InitWeaponSkills() {
    int32_t count;

    if (!GetWeaponSubClassCount(&count)) {
        return;
    }

    s_weaponSkills.SetCount(count);

    for (uint32_t i = 0; i < static_cast<uint32_t>(count); i++) {
        s_weaponSkills.m_data[i] = 0;
    }

    s_defenseSpellId = 0;

    SpellRec rec;
    int32_t index = g_spellDB.GetNumRecords();

    while (index--) {
        STORM_ASSERT_FATAL(g_spellDB.GetRecordByIndex(index, &rec));

        if (!(rec.m_attributes & SPELL_ATTR0::SPELL_ATTR0_PASSIVE)) {
            continue;
        }

        if (!s_defenseSpellId && rec.m_effect[0] == SPELL_EFFECT_DEFENSE) {
            s_defenseSpellId = rec.m_ID;
        }

        if (rec.m_equippedItemClass != ITEM_CLASS::ITEM_CLASS_WEAPON) {
            continue;
        }

        int32_t mask = rec.m_equippedItemSubclass;
        int32_t singleBit = 1;

        if (!mask || ((mask - 1) & mask)) {
            singleBit = 0;
        }

        int32_t subClass = 0x7FFFFFFF;

        for (int32_t bit = 0; static_cast<uint32_t>(bit) < 32; bit++) {
            if (((1 << bit) & mask) && bit < subClass) {
                subClass = bit;
            }
        }

        if (!mask) {
            subClass = -1;
        }

        if (singleBit && subClass < count) {
            s_weaponSkills.m_data[subClass] = rec.m_ID;
        }
    }
}

static int32_t GuildUpdateHandler(WOWGUID guid, void* param) {
    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (object && (object->m_obj->m_type & TYPE_PLAYER) && static_cast<CGPlayer_C*>(object)->PlayerData().playerGuildid == reinterpret_cast<uint32_t>(param)) {
        static_cast<CGPlayer_C*>(object)->OnGuildChanged(0);
    }

    return 1;
}

static void GuildTimestampChanged(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (success) {
        ClntObjMgrEnumVisibleObjects(GuildUpdateHandler, reinterpret_cast<void*>(id));
    }
}

static int32_t GuildIDUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->OnGuildChanged(1);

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

static int32_t OnUpdatePlayerFlags(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->TogglePlayerFlag(*static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

static int32_t OnUpdateGuildTimeStamp(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 1;
    }

    uint32_t timestamp = player->PlayerData().playerGuildTimestamp;
    uint32_t guildId = player->PlayerData().playerGuildid;
    int32_t index = -1;

    for (uint32_t i = 0; i < s_guildUpdateTimestamps.m_count; i++) {
        if (s_guildUpdateTimestamps.m_data[i].m_guildId == guildId) {
            if (s_guildUpdateTimestamps.m_data[i].m_timestamp == timestamp) {
                return 1;
            }

            index = i;
            break;
        }
    }

    if (index == -1) {
        index = s_guildUpdateTimestamps.m_count;
        s_guildUpdateTimestamps.SetCount(index + 1);
        s_guildUpdateTimestamps.m_data[index].m_guildId = guildId;
    }

    s_guildUpdateTimestamps.m_data[index].m_timestamp = timestamp;
    g_guildInfoCache.Invalidate(guildId);
    g_guildInfoCache.GetRecord(guildId, guid, GuildTimestampChanged, nullptr, false);

    return 1;
}

static int32_t OnUpdateInventoryComponent(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->UpdateInventoryComponent(static_cast<INVENTORY_SLOTS>((fieldOffset - offsetof(CGPlayerData, playerVisibleItems)) / sizeof(VisibleItem_C)), static_cast<const VisibleItem_C*>(oldValue));
    }

    return 1;
}

void CGPlayer_C::Initialize() {
    CGPlayer_C::s_lastVendorListReceived = WOWGUID();
    s_giftWrapItem = WOWGUID();
    s_bindPointSet = 0;
    s_visibleAuraEffectDisplay = 0;
    s_visibleAuraEffectFlags = 0;
    CGPlayer_C::s_lastUpdatePVPGroup = WOWGUID();
    CGPlayer_C::s_lastUpdatePVPSequence = 0;
    CGPlayer_C::s_lastUpdatePVPTime = 0;
    CGPlayer_C::s_lastUpdateGroup = WOWGUID();
    CGPlayer_C::s_lastUpdateSequence = 0;
    CGPlayer_C::s_lastUpdateTime = 0;
    InitWeaponSkills();
    s_attackSwingError = 0;
    s_attackSwingErrorTime = FrameTime::s_curTimeMs;

    for (uint32_t offset = offsetof(CGPlayerData, playerVisibleItems); offset <= offsetof(CGPlayerData, playerVisibleItems) + sizeof(CGPlayerData::playerVisibleItems) - sizeof(VisibleItem_C); offset += sizeof(VisibleItem_C)) {
        ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offset, sizeof(VisibleItem_C), OnUpdateInventoryComponent, nullptr, HANDLER_PRIORITY_HIGH, 0);
    }

    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldCharm), 2 * sizeof(WOWGUID), PetChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildid), sizeof(uint32_t), GuildIDUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildrank), sizeof(uint32_t), GuildRankUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerDuelTeam), sizeof(uint32_t), DuelTeamUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerFlags), sizeof(uint32_t), OnUpdatePlayerFlags, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildTimestamp), sizeof(uint32_t), OnUpdateGuildTimeStamp, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, pvpMedal), sizeof(uint8_t), OnUpdatePVPTitle, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, inebriation), sizeof(uint8_t), OnUpdateInebriation, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerChosenTitle), sizeof(uint32_t), OnUpdatePVPTitle, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, hairColorID), sizeof(uint8_t), OnUpdatePlayerHairColor, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, hairStyleID), sizeof(uint8_t), OnUpdatePlayerHairStyle, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, facialHairStyleID), sizeof(uint8_t), OnUpdatePlayerFacialStyle, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, skinID), sizeof(uint8_t), OnUpdatePlayerSkinID, nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void CGPlayer_C::Shutdown() {
    s_guildUpdateTimestamps.Clear();
    s_initialSpells.Clear();
    s_itemSwaps.Clear();
    s_weaponSkills.Clear();
    s_lastBinderGuid = WOWGUID();
    s_tabardSavePending = 0;

    if (s_inspectData) {
        delete s_inspectData;
        s_inspectData = nullptr;
    }

    for (uint32_t offset = offsetof(CGPlayerData, playerVisibleItems); offset <= offsetof(CGPlayerData, playerVisibleItems) + sizeof(CGPlayerData::playerVisibleItems) - sizeof(VisibleItem_C); offset += sizeof(VisibleItem_C)) {
        ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offset, OnUpdateInventoryComponent, nullptr);
    }

    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldCharm), PetChangeHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildid), GuildIDUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildrank), GuildRankUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerDuelTeam), DuelTeamUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerFlags), OnUpdatePlayerFlags, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildTimestamp), OnUpdateGuildTimeStamp, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, pvpMedal), OnUpdatePVPTitle, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, inebriation), OnUpdateInebriation, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerChosenTitle), OnUpdatePVPTitle, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, hairColorID), OnUpdatePlayerHairColor, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, hairStyleID), OnUpdatePlayerHairStyle, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, facialHairStyleID), OnUpdatePlayerFacialStyle, nullptr);
}

void PlayerClientInitialize() {
    CGPlayer_C::PlayerInitializeMessageHandlers();
#ifdef WOWDECOMP_DEBUG_FEATURES
    UnitDebugRegisterConsoleCommands();
#endif

    for (uint32_t i = 0; i < ITEM_CLASS::NUM_ITEM_CLASSES; i++) {
        s_playerProficiencies[i] = ITEM_PROFICIENCY_NO_MASK;
    }

    CGPlayer_C::s_resurrectOfferer = WOWGUID{ 0 };
    CGPlayer_C::s_resurrectOfferSickness = 0;
    CGPlayer_C::s_resurrectOfferUseTimer = 0;
    s_playerRenderDisabled = 1;
    PlayerInitializeSounds();
    AreaTriggersInitialize(ClntObjMgrGetMapID());
}

void PlayerInitializeSounds() {
}

void CGPlayer_C::UpdateQuestStatus(CGObject_C* object) {
    STORM_ASSERT_FATAL(object);

    WOWGUID guid = object->m_obj->m_guid;
    CGPlayer_C::QueryQuestGiverStatus(guid);
}

void CGPlayer_C::UpdateTaxiStatus(Unit unit) {
    STORM_ASSERT_FATAL(!Units::IsHatedTowards(unit, this) && (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER));

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_TAXI_NODE_STATUS_QUERY));
    msg.Put(unit->m_obj->m_guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::TurnOnGuildTabardPurchase() {
    if (this->State().m_appearance->m_characterComponent) {
        this->State().m_appearance->m_characterComponent->m_flags |= CCharacterComponent::FLAGS::TABARD_PREVIEW_AND_GEOSETS;
        this->State().m_appearance->m_characterComponent->RenderPrep(1);
    }

    WOWGUID guid = this->m_obj->m_guid;
    CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
}

void CGPlayer_C::HandleRepopRequest(bool automatic) {
    if (!Units::IsDeadOrGhost(this) || !Units::CheckSelfResurrect(this)) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REPOP_REQUEST));
    msg.Put(static_cast<uint8_t>(automatic != 0));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::ChangeStandState(UNITSTANDSTATE standState) {
    STORM_ASSERT_FATAL(standState < UNIT_NUMSTANDSTATES);

    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return;
    }

    if (Units::IsMounted(this)) {
        return;
    }

    CGUnitData* unit = &this->Fields();

    if ((unit->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || unit->unitFieldHealth <= 0 || (unit->unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) || Units::IsInVehicle(this) || (this->State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING) || this->State().m_spells.m_castSpellId || !Units::IsLocalClientControlled(this)) {
        return;
    }

    if (this->Fields().unitChannelSpell) {
        SpellRec spellRec;
        g_spellDB.GetRecord(this->Fields().unitChannelSpell, &spellRec);

        if (!(spellRec.m_attributes & SPELL_ATTR0::SPELL_ATTR0_ALLOW_WHILE_SITTING)) {
            return;
        }
    }

    uint32_t moveFlags = this->State().m_movement->m_flags;

    if ((moveFlags & MOVEMENTFLAG_TURN_MASK) && (standState == UNIT_SLEEPING || standState == UNIT_SITTING)) {
        return;
    }

    if ((standState != UNIT_STANDING) && (moveFlags & MOVEMENTFLAG_LOCOMOTION_MASK)) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_STAND_STATE_CHANGE));
    msg.Put(static_cast<uint32_t>(standState));
    msg.Finalize();
    ClientServices::Send2(&msg);
    Units::UpdateClientStandState(this, standState);
}

void CGPlayer_C::SetClientStandState(UNITSTANDSTATE standState) {
    STORM_ASSERT_FATAL(this->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    if (this->State().m_clientStandState == standState) {
        return;
    }

    this->State().m_clientStandState = standState;

    if ((standState == UNIT_STANDING)) {
        CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
    } else {
        if (Units::IsLooting(this)) {
            CGGameUI::CloseLoot(true, true, false);
        }

        if (Units::IsInMelee(this)) {
            this->SetCombatMode();
        }

        if (standState >= UNIT_FIRSTCHAIRSIT && standState <= UNIT_LASTCHAIRSIT) {
            return;
        }
    }

    if (CGBarberShop::IsEnabled()) {
        CGBarberShop::DisableBarberShop();
    }
}

void PlayerBase::PreAnimate(CGObject_C& object, CGWorldFrame* worldFrame) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(&object);

    STORM_ASSERT_FATAL(worldFrame);

    UnitBase::PreAnimate(object, worldFrame);

    uint32_t time = FrameTime::s_curTimeMs;

    if (Units::IsActivePlayer(player) && player->State().m_fight.m_combat.m_attacking.m_guid && static_cast<int32_t>(time - s_attackSwingErrorTime) >= 0) {
        if (s_attackSwingError == 1) {
            s_attackSwingErrorTime = time + 4000;
            CGGameUI::DisplayError(ERR_BADATTACKPOS);
        } else if (s_attackSwingError == 2) {
            s_attackSwingErrorTime = time + 4000;
            CGGameUI::DisplayError(ERR_BADATTACKFACING);
        }
    }
}

void PlayerBase::ShouldRender(CGObject_C& object, uint32_t flags, int32_t& culled, int32_t& hidden) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(&object);

    UnitBase::ShouldRender(object, flags, culled, hidden);

    if (player->IsCommentatorUberOrInArena() || ((player->State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING) && player->State().m_items.m_pendingItemCacheCount)) {
        hidden = 1;
    } else if (!s_playerRenderDisabled && Units::IsActivePlayer(player)) {
        hidden = 1;
    }
}

uint32_t GetDisplayIdFromRaceAndGender(uint32_t race, uint32_t sex) {
    STORM_ASSERT_FATAL(sex < UNITSEX_LAST);

    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(race);

    if (!raceRec) {
        return 0;
    }

    switch (sex) {
        case UNITSEX_MALE: {
            return raceRec->m_MaleDisplayId;
        }

        case UNITSEX_FEMALE: {
            return raceRec->m_FemaleDisplayId;
        }

        default: {
            return 0;
        }
    }
}

const CreatureModelRow* GetModelDataRec(uint32_t race, uint32_t sex) {
    STORM_ASSERT_FATAL(sex < UNITSEX_LAST);

    uint32_t displayID = GetDisplayIdFromRaceAndGender(race, sex);

    if (!displayID) {
        return nullptr;
    }

    const CreatureDisplayRow* displayRec = CreatureLooks::FindDisplay(displayID);

    if (!displayRec) {
        DebugLog("Error, unknown displayInfo %d specified for player race %d sex %d!", displayID, race, sex);
    }

    const CreatureModelRow* modelRec = CreatureLooks::ModelOf(*displayRec);

    if (!modelRec) {
        DebugLog("Error, unknown model record %d specified for player race %d sex %d!", displayRec->modelId, race, sex);
    }

    return modelRec;
}

bool CGPlayer_C::VehicleAllowsInteraction() const {
    if (!Units::HasVehicleTransport(this)) {
        return true;
    }

    Unit transport = Unit::Find(this->State().m_movement->GetTransportGUID());

    if (!transport) {
        return true;
    }

    if (!transport.State().m_vehicle) {
        return false;
    }

    VehicleSeatRec* seat = transport.State().m_vehicle->GetVehicleSeatRec(static_cast<uint8_t>(this->State().m_movement->m_transportSeat));
    return seat && (seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_ALLOWS_INTERACTION);
}

void CGPlayer_C::SetAutoLoot(int32_t autoLoot) {
    this->State().m_looting.m_autoLoot = autoLoot != 0;

    if (autoLoot && this->State().m_looting.m_lootTarget.m_guid) {
        CGLootInfo::DoAutoLoot(0);
    }
}

bool CGPlayer_C::CanInteract(Unit unit) const {
    bool isPlayer = (this->m_obj->m_type & TYPE_PLAYER) != 0;

    if (isPlayer && (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST) && (!unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_VISIBLE_TO_GHOSTS))) {
        return false;
    }

    CGUnitData* data = &unit.Fields();
    uint32_t npcFlags = data->unitNpcFlags;

    if ((npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) && isPlayer && !(unit->m_obj->m_type & TYPE_PLAYER) && unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_GOSSIP_ONLY_WITH_CREATOR) && data->unitFieldCreatedby != this->m_obj->m_guid) {
        return false;
    }

    return !(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) && npcFlags && ((Units::UnitReaction(unit, this) >= UNIT_REACTION_NEUTRAL && Units::UnitReaction(this, unit) >= UNIT_REACTION_NEUTRAL) || (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_ALLOW_ENEMY_INTERACTION));
}

uint64_t CGPlayer_C::GetFarSightGuid() const {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return this->PlayerData().m_playerFarsight.m_guid;
}

void CGPlayer_C::SetFarSightFocus(CGObject_C* object) {
    this->ToggleFarSight(object);
}

uint32_t CGPlayer_C::GetSkillValue(int32_t index) const {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    uint32_t rank = this->PlayerData().m_playerSkillInfo[index].m_rank;

    if (rank) {
        rank += this->PlayerData().m_playerSkillInfo[index].m_permBonus;
    }

    return rank;
}

uint32_t CGPlayer_C::GetCoinage() const {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return this->PlayerData().m_playerFieldCoinage;
}

const char* CGPlayer_C::GetHairCustomizationName() {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        ChrRacesRec* rec = g_chrRacesDB.GetRecord(player->Fields().raceID);

        if (rec) {
            return rec->m_hairCustomization;
        }
    }

    return "NORMAL";
}

const char* CGPlayer_C::GetFacialHairCustomizationName() {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        ChrRacesRec* rec = g_chrRacesDB.GetRecord(player->Fields().raceID);

        if (rec) {
            return rec->m_facialHairCustomization[player->PlayerData().sex];
        }
    }

    return "NORMAL";
}

uint32_t CGPlayer_C::GetSkillMaxRank(int32_t index) const {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    uint32_t rank = this->PlayerData().m_playerSkillInfo[index].m_maxRank;

    if (rank) {
        rank += this->PlayerData().m_playerSkillInfo[index].m_permBonus;
    }

    return rank;
}

uint32_t CGPlayer_C::GetCurrentXP() const {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return this->PlayerData().m_playerXp;
}

int32_t OnSummonCancel(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    FrameScript_SignalEvent(SCRIPT_EVENT_CANCEL_SUMMON, nullptr);

    return 1;
}

int32_t OnUpdatePlayerScriptEvent(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    FrameScript_SignalEvent(reinterpret_cast<uintptr_t>(param), "%s", "player");

    return 1;
}

uint32_t CGPlayer_C::GetProficiency(uint8_t itemClass) {
    if (itemClass >= sizeof(s_playerProficiencies) / sizeof(s_playerProficiencies[0])) {
        return ITEM_PROFICIENCY_NO_MASK;
    }

    return s_playerProficiencies[itemClass];
}

int32_t Packet_SMSG_SET_PROFICIENCY(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t itemClass;
    uint32_t mask;
    msg->Get(itemClass);
    msg->Get(mask);

    if (itemClass >= std::size(s_playerProficiencies)) {
        return 1;
    }

    s_playerProficiencies[itemClass] = mask;
    ConsolePrintf("Proficiency in item class %d set to %08x", itemClass, mask);

    return 1;
}

bool CGPlayer_C::CanDualWield() {
    return s_dualWieldSpell != 0;
}

BOOL CGPlayer_C::CanLoot(const CGObject_C* object) {
    STORM_ASSERT_FATAL(object);

    bool autoInteract = Units::CanAutoInteract(this);
    float rangeSq = 0.0f;
    bool checkRange = !autoInteract;

    if (checkRange) {
        float range;

        if (object->m_obj->m_type & TYPE_UNIT) {
            range = Units::GetMeleeRange(this, Unit::From(object));
        } else {
            range = 5.0f;
        }

        rangeSq = range * range;
    }

    if (Units::IsShapeShifted(this)) {
        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(this));

        if (form && (form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_NO_AUTO_UNSHIFT)) {
            return 0;
        }
    }

    C3Vector objectPosition = object->GetPosition();
    C3Vector position = this->GetPosition();

    if (checkRange) {
        float dx = position.x - objectPosition.x;
        float dy = position.y - objectPosition.y;
        float dz = position.z - objectPosition.z;

        if (!(dx * dx + dz * dz + dy * dy <= rangeSq)) {
            return 0;
        }
    }

    if (this->State().m_looting.m_lootTarget == object->m_obj->m_guid || this->State().m_looting.m_lootTarget) {
        return 0;
    }

    return !Units::IsDeadOrGhost(this) && !(this->State().m_movement->m_flags & MOVEMENTFLAG_FALLING) && !(this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) && Units::IsLocalClientControlled(this);
}

int32_t __stdcall CGPlayer_C::OnLootItemNotify(CDataStore* msg) {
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

int32_t Player_C_TogglePlayerRender() {
    s_playerRenderDisabled = s_playerRenderDisabled == 0;

    return s_playerRenderDisabled;
}

void CGPlayer_C::SaveBindPoint(CDataStore* msg) {
    msg->Get(s_bindPosition.x);
    msg->Get(s_bindPosition.y);
    msg->Get(s_bindPosition.z);
    msg->Get(s_bindMapId);
    msg->Get(s_bindAreaId);
    s_bindPointSet = 1;
}

uint32_t CGPlayer_C::GetBindAreaID() {
    return s_bindAreaId;
}

void __stdcall SignalPlayerAttackEvent(int32_t unused1) {
    FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_ATTACK, "%s", "player");
}

void SignalPlayerSkillStatEvents() {
    FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_ATTACK, "%s", "player");
    FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_DEFENSE, "%s", "player");
    FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_RANGED_ATTACK_POWER, "%s", "player");
}

BOOL CGPlayer_C::IsGiftWrapping() {
    return static_cast<bool>(s_giftWrapItem);
}

PlaySpellVisuaKitData::PlaySpellVisuaKitData(const SpellRec* spellRec, const SpellVisualKitRec* impactVisualKit, SPELL_VISUAL_KIT_TYPE kitType) {
    this->m_spellRec = spellRec;
    this->m_kitType = kitType;
    this->m_impactVisualKit = impactVisualKit;
    this->m_position = nullptr;
    this->m_transportGUID = WOWGUID();
    this->m_playAnim = TRUE;
    this->m_harmful = FALSE;
    this->m_skipBeamWait = FALSE;
    this->m_lightningAttachment = LIGHTNING_ATTACHMENT::NONE;
    this->m_someGUID = WOWGUID();
    this->m_effectFadeTime = 0;
}

uint32_t CGPlayer_C::GetPendingMovie() {
    return s_pendingMovie;
}

int32_t CGPlayer_C::GetCombatModeFlashDuration() {
    return 500;
}

int32_t CGPlayer_C::GetPlayedTime() const {
    if (this->State().m_played.m_playedTime < 0) {
        return 0;
    }

    return this->State().m_played.m_playedTime + static_cast<int32_t>(time(nullptr)) - this->State().m_played.m_playedTimeBase;
}

void CGPlayer_C::SetPlayedTime(int32_t playedTime) {
    this->State().m_played.m_playedTime = playedTime;
    this->State().m_played.m_playedTimeBase = static_cast<uint32_t>(time(nullptr));
}

int32_t SignalPetSpellPowerUpdate(WOWGUID guid) {
    if (ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_SPELL_POWER_UPDATE, nullptr);
    }

    return 1;
}

void __stdcall CGPlayer_C::AcceptResurrectRequest(int32_t accept) {
    if (!CGPlayer_C::s_resurrectOfferer) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_RESURRECT_RESPONSE));
    msg.Put(CGPlayer_C::s_resurrectOfferer.m_guid);
    msg.Put(static_cast<uint8_t>(accept));
    msg.Finalize();
    ClientServices::Send2(&msg);
    CGPlayer_C::s_resurrectOfferer = WOWGUID();
}

int32_t CGPlayer_C::CheckSpiritHealerDistance() {
    Unit unit = Unit::Find(s_spiritHealer);

    if (!unit) {
        return 0;
    }

    C3Vector position = this->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    return dy * dy + dx * dx + dz * dz <= range * range;
}

int32_t CGPlayer_C::CheckTalentMasterDistance() {
    Unit unit = Unit::Find(s_talentMaster);

    if (!unit) {
        return 0;
    }

    C3Vector position = this->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    return dy * dy + dx * dx + dz * dz <= range * range;
}

int32_t CGPlayer_C::CheckBinderDistance() {
    Unit unit = Unit::Find(s_binder);

    if (!unit) {
        return 0;
    }

    C3Vector position = this->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    return dy * dy + dx * dx + dz * dz <= range * range;
}

void __stdcall CGPlayer_C::TalkToBanker(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BANKER_ACTIVATE));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToPetitionVendor(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PETITION_SHOW_LIST));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToBattleMaster(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BATTLEMASTER_HELLO));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToAuctioneer(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_AUCTION_HELLO));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToStableMaster(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_LIST_STABLED_PETS));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToSpellClick(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SPELL_CLICK));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToRideVehicle(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PLAYER_VEHICLE_ENTER));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

uint8_t CGPlayer_C::FindSlotIndex(WOWGUID guid) const {
    uint32_t numSlots = this->State().m_items.m_bag.m_numSlots;

    if (!numSlots) {
        return INVENTORY_SLOT_INVALID;
    }

    for (uint8_t slot = 0; slot < numSlots; slot++) {
        WOWGUID slotGuid = WOWGUID{ this->State().m_items.m_bag.GetItemGuid(slot) };

        if (slotGuid == guid) {
            return slot;
        }
    }

    return INVENTORY_SLOT_INVALID;
}

void __stdcall CGPlayer_C::AutoStoreLootItem(uint8_t slot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_AUTOSTORE_LOOT_ITEM));
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::SellItem(WOWGUID vendor, WOWGUID item, uint32_t count) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SELL_ITEM));
    msg.Put(vendor.m_guid);
    msg.Put(item.m_guid);
    msg.Put(count);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::GroupInvite(const char* name, uint32_t flags) {
    CGTutorial::FlagTutorial(TUTORIAL::TUTORIAL_GROUPING);

    if (!SStrCmpUTF8I(name, Units::GetUnitName(this, nullptr, 1), STORM_MAX_STR)) {
        CGGameUI::DisplayError(ERR_INVITE_SELF);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_INVITE));
    msg.PutString(name);
    msg.Put(flags);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::Uninvite(WOWGUID guid, const char* name) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_UNINVITE_GUID));
    msg.Put(guid.m_guid);
    msg.PutString(name);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::AcceptGroup(uint32_t roles) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_ACCEPT));
    msg.Put(roles);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::DeclineGroup() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_DECLINE));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::LeaveGroup() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_DISBAND));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::SilencePlayer(WOWGUID guid, bool silence) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PARTY_SILENCE));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint8_t>(silence));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::UnSilencePlayer(WOWGUID guid, bool silence) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PARTY_UNSILENCE));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint8_t>(silence));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::SetLootMethod(LOOT_METHOD method, WOWGUID master, uint32_t threshold) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SET_LOOT_METHOD));
    msg.Put(static_cast<uint32_t>(method));
    msg.Put(master.m_guid);
    msg.Put(threshold);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::AcceptGuild() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GUILD_ACCEPT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::DeclineGuild() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GUILD_DECLINE_INVITATION));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::AcceptArenaTeam() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ARENA_TEAM_ACCEPT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::DeclineArenaTeam() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ARENA_TEAM_DECLINE));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

bool CGPlayer_C::HasEquipBypassSkill(int32_t skillId) const {
    for (uint32_t i = 0; i < this->State().m_knowledge.m_equipBypassSkills.m_count; i++) {
        if (this->State().m_knowledge.m_equipBypassSkills.m_data[i] == skillId) {
            return true;
        }
    }

    return false;
}

void CGPlayer_C::LootMoney() {
    if (!this->State().m_looting.m_lootTarget) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_LOOT_MONEY));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::QueryQuest(const WOWGUID& questGiver, int32_t questId) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_QUERY_QUEST));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Put(static_cast<uint8_t>(1));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::AcceptQuest(const WOWGUID& questGiver, int32_t questId, int32_t startCheat) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_ACCEPT_QUEST));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Put(static_cast<uint32_t>(startCheat));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::CompleteQuest(const WOWGUID& questGiver, int32_t questId) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_COMPLETE_QUEST));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::GiveQuestItems(const WOWGUID& questGiver, int32_t questId) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_REQUEST_REWARD));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::GetQuestReward(const WOWGUID& questGiver, int32_t questId, int32_t reward) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_CHOOSE_REWARD));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Put(static_cast<uint32_t>(reward));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::PushQuestToParty(int32_t questId) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PUSH_QUEST_TO_PARTY));
    msg.Put(static_cast<uint32_t>(questId));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::QuestLogRemoveQuest(uint8_t slot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_LOG_REMOVE_QUEST));
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::QueryQuestGiverStatus(const WOWGUID& questGiver) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_STATUS_QUERY));
    msg.Put(questGiver.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::QueryQuestGiverStatusMultiple() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_STATUS_MULTIPLE_QUERY));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

const CGUnitVirtualItem* PlayerBase::GetDefendingItem(const CGObject_C& object) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    const CGBag_C* bag = player->GetBag();
    WOWGUID guid = static_cast<uint32_t>(bag->m_numSlots) > 4 ? bag->m_slots[4] : WOWGUID();
    Item item = Item::Find(guid);

    if (item) {
        return &item.State().m_look;
    }

    return UnitBase::GetDefendingItem(object);
}

void __stdcall CGPlayer_C::ReadItem(uint8_t packSlot, uint8_t slot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_READ_ITEM));
    msg.Put(packSlot);
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

uint32_t CGPlayer_C::GetDefaultLanguage() const {
    ChrRacesRec* rec = g_chrRacesDB.GetRecord(this->Fields().raceID);

    return rec ? rec->m_BaseLanguage : 0;
}

void __stdcall CGPlayer_C::EnableTaxiNode(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ENABLE_TAXI_NODE));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::QueryTaxiNodes(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_TAXI_QUERY_AVAILABLE_NODES));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::StartTaxi(WOWGUID guid, uint32_t source, uint32_t destination) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ACTIVATE_TAXI));
    msg.Put(guid.m_guid);
    msg.Put(source);
    msg.Put(destination);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::StartTaxiExpress(WOWGUID guid, const uint32_t* nodes, int32_t count) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ACTIVATE_TAXI_EXPRESS));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint32_t>(count));

    for (int32_t i = 0; i < count; i++) {
        msg.Put(nodes[i]);
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
}

UNITSTANDSTATE PlayerBase::GetClientStandState(const CGObject_C& object) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    if (Units::IsActivePlayer(player)) {
        return player->State().m_clientStandState;
    }

    return static_cast<UNITSTANDSTATE>(player->Fields().standState);
}

int32_t CGPlayer_C::OnPetitionShowSignatures(CDataStore* msg) {
    WOWGUID petition;
    WOWGUID owner;
    uint32_t id;
    uint8_t count;
    msg->Get(petition.m_guid);
    msg->Get(owner.m_guid);
    msg->Get(id);
    msg->Get(count);
    WOWGUID* guids = static_cast<WOWGUID*>(alloca(sizeof(WOWGUID) * count));
    uint32_t* choices = static_cast<uint32_t*>(alloca(sizeof(uint32_t) * count));

    for (uint8_t i = 0; i < count; i++) {
        msg->Get(guids[i].m_guid);
        msg->Get(choices[i]);
    }

    if (!FriendList::s_friendList->IsIgnored(owner, true)) {
        CGPetitionInfo::SetPetition(petition, id, owner);
        CGPetitionInfo::SetSignatures(count, guids, choices);
    }

    return 1;
}

void __stdcall CGPlayer_C::RequestPetitionSignatures(WOWGUID petition) {
    if (!petition) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PETITION_SHOW_SIGNATURES));
    msg.Put(petition.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t CGPlayer_C::GetPVPFactionIndex() const {
    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(this->Fields().raceID);

    if (!raceRec) {
        return -1;
    }

    FactionTemplateRec* factionRec = g_factionTemplateDB.GetRecord(raceRec->m_factionID);

    if (!factionRec) {
        return -1;
    }

    if (factionRec->m_factionGroup & FACTION_GROUP_MASK_HORDE) {
        return 0;
    }

    return (factionRec->m_factionGroup & FACTION_GROUP_MASK_ALLIANCE) ? 1 : -1;
}

void __stdcall CGPlayer_C::RemoveTempEnchantment(int32_t slot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_CANCEL_TEMP_ENCHANTMENT));
    msg.Put(static_cast<uint32_t>(slot));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::SetPartyAssignment(uint8_t assignment, WOWGUID guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_PARTY_ASSIGNMENT));
    msg.Put(assignment);
    msg.Put(static_cast<uint8_t>(1));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::ClearPartyAssignment(uint8_t assignment, WOWGUID guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_PARTY_ASSIGNMENT));
    msg.Put(assignment);
    msg.Put(static_cast<uint8_t>(0));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

uint32_t CGPlayer_C::GetCreatureTracking() const {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return this->PlayerData().m_playerTrackCreatures;
}

bool PlayerBase::IsDeadOrGhost(const CGObject_C& object) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    return player->Fields().unitFieldHealth <= 0 || (player->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST);
}

int32_t CGPlayer_C::GetSkillIndex(int32_t skillId) const {
    int32_t index = 0;

    for (uint32_t i = 0; i < NUM_PLAYER_SKILLS; i++) {
        uint16_t id = Units::IsActivePlayer(this) ? this->PlayerData().m_playerSkillInfo[i].m_skillId : 0;

        if (id == skillId) {
            break;
        }

        index++;
    }

    if (index == 128) {
        return -1;
    }

    return index;
}

void PlayerBase::GetAFKText(const CGObject_C& object, char* buffer, uint32_t size) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    if ((Units::IsActivePlayer(player) && CGChat::m_afk) || (player->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_AFK)) {
        const char* text = FrameScript_GetText("CHAT_FLAG_AFK", -1, GENDER_NOT_APPLICABLE);

        if (text && *text) {
            SStrPack(buffer, text, size);
        }
    }
}

void PlayerBase::GetDNDText(const CGObject_C& object, char* buffer, uint32_t size) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    if (player->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DND) {
        const char* text = FrameScript_GetText("CHAT_FLAG_DND", -1, GENDER_NOT_APPLICABLE);

        if (text && *text) {
            SStrPack(buffer, text, size);
        }
    }
}

void PlayerBase::GetGMText(const CGObject_C& object, char* buffer, uint32_t size) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    uint32_t flags = player->PlayerData().playerFlags;

    if ((flags & PLAYER_FLAGS::PLAYER_FLAG_GM) && !(flags & PLAYER_FLAGS::PLAYER_FLAG_DEVELOPER)) {
        const char* text = FrameScript_GetText("CHAT_FLAG_GM", -1, GENDER_NOT_APPLICABLE);

        if (text && *text) {
            SStrPack(buffer, text, size);
        }
    }
}

void PlayerBase::GetDevText(const CGObject_C& object, char* buffer, uint32_t size) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    if (player->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DEVELOPER) {
        SStrPack(buffer, "<Dev>", size);
    }
}

bool CGPlayer_C::UnitIsTrivial(Unit unit) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || !unit || ((unit->m_obj->m_type >> 4) & 1)) {
        return false;
    }

    int32_t level = player->Fields().unitFieldLevel;
    int32_t difference = level - unit.Fields().unitFieldLevel;

    if (difference <= 0) {
        return false;
    }

    if (static_cast<uint32_t>(level / 5) >= sizeof(s_trivialLevelDifference) / sizeof(s_trivialLevelDifference[0])) {
        return difference > 8;
    }

    return difference > s_trivialLevelDifference[level / 5];
}

const VisibleItem_C* CGPlayer_C::GetVisibleItem(int32_t slot) const {
    if (slot < 0 || slot > EQUIPPED_LAST) {
        return nullptr;
    }

    return &this->PlayerData().playerVisibleItems[slot];
}

void CGPlayer_C::SetPvpCooldownTimestamp(uint32_t flags) {
    uint32_t playerFlags = this->PlayerData().playerFlags;

    if (playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_DESIRED) {
        this->State().m_pvpCooldownTimestamp = 0;
    } else if (!(playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_TIMER_ACTIVE) || !(flags & PLAYER_FLAGS::PLAYER_FLAG_PVP_TIMER_ACTIVE)) {
        this->State().m_pvpCooldownTimestamp = FrameTime::s_curTimeMs + 300000;
    }
}

int32_t CGPlayer_C::GetPVPToggleTimer() const {
    if (!(this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_TIMER_ACTIVE)) {
        return 300000;
    }

    uint32_t timestamp = this->State().m_pvpCooldownTimestamp;

    if (timestamp && static_cast<int32_t>(FrameTime::s_curTimeMs - timestamp) < 0) {
        return timestamp - FrameTime::s_curTimeMs;
    }

    return -1;
}

uint32_t CGPlayer_C::GetEquippedAmmoDisplayId() const {
    int32_t ammoId = Units::IsActivePlayer(this) ? this->PlayerData().m_playerAmmoId : 0;
    ItemRec* rec = g_itemDB.GetRecord(ammoId);

    return rec ? rec->m_displayInfoID : 0;
}

BOOL CGPlayer_C::IsCommentatorUberOrInArena() const {
    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);
    uint32_t flags = this->PlayerData().playerFlags;

    return (flags & PLAYER_FLAGS::PLAYER_FLAG_COMMENTATOR)
        && ((flags & PLAYER_FLAGS::PLAYER_FLAG_COMMENTATOR_UBER) || (map
        && map->m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD));
}

void CGPlayer_C::QueueItemEnchantTime(WOWGUID item, int32_t slot, int32_t duration) {
    PlayerPendingItemExpiration* expiration = this->State().m_items.m_pendingItemExpirations.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    expiration->m_itemGuid = item;
    expiration->m_slot = slot;
    expiration->m_duration = duration;
}

int32_t Player_C_SetPlayerRenderDisabled(int32_t disabled) {
    int32_t previous = s_playerRenderDisabled;
    s_playerRenderDisabled = disabled;

    return previous;
}

int32_t CGPlayer_C::SpellUsesWeaponSkill(const SpellRec* spell) {
    if (spell->m_targets & SPELL_TARGET_TYPE::TARGET_FLAG_ITEM) {
        return spell->m_ID;
    }

    if ((spell->m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_IGNORE_WEAPONSKILL) || spell->m_effect[0] == SPELL_EFFECT_WEAPON || spell->m_equippedItemClass != ITEM_CLASS::ITEM_CLASS_WEAPON || !spell->m_equippedItemSubclass) {
        return spell->m_ID;
    }

    for (uint32_t slot = 0; slot < NUM_VIRTUAL_MONSTER_SLOTS; slot++) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(this, static_cast<VIRTUAL_MONSTER_SLOT>(slot), false);

        if (item && item->m_classID == spell->m_equippedItemClass && ((1 << item->m_subclassID) & spell->m_equippedItemSubclass) && s_weaponSkills.m_data[item->m_subclassID]) {
            return s_weaponSkills.m_data[item->m_subclassID];
        }
    }

    return spell->m_ID;
}

void __stdcall CGPlayer_C::OnTaxiNodeStatus(CDataStore* msg) {
    WOWGUID guid = WOWGUID();
    msg->Get(guid.m_guid);

    uint8_t status = 0;
    msg->Get(status);

    Unit unit = Unit::Find(guid);

    if (unit && (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER)) {
        unit->m_interactIconType = status ? CGObject_C::INTERACT_ICON_NONE : CGObject_C::INTERACT_ICON_GREEN;
        unit->UpdateInteractIcon();
    }
}

int32_t OnHonorCurrencyChanged(WOWGUID guid, uint32_t offset, uint32_t count, const void* value) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && player->PlayerData().m_playerFieldHonorCurrency < *static_cast<const uint32_t*>(value)) {
        SI2::PlaySoundKit("LOOTWINDOWCOINSOUND", nullptr, nullptr, nullptr);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_HONOR_CURRENCY_UPDATE, nullptr);
    FrameScript_SignalEvent(SCRIPT_EVENT_CURRENCY_DISPLAY_UPDATE, nullptr);

    return 1;
}

int32_t OnArenaCurrencyChanged(WOWGUID guid, uint32_t offset, uint32_t count, const void* value) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && player->PlayerData().m_playerFieldArenaCurrency < *static_cast<const uint32_t*>(value)) {
        SI2::PlaySoundKit("LOOTWINDOWCOINSOUND", nullptr, nullptr, nullptr);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_HONOR_CURRENCY_UPDATE, nullptr);
    FrameScript_SignalEvent(SCRIPT_EVENT_CURRENCY_DISPLAY_UPDATE, nullptr);

    return 1;
}

int32_t OnUpdatePlayerGlyph(WOWGUID guid, uint32_t offset, uint32_t count, const void* value) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 1;
    }

    uint32_t slot = CGPlayer_C::GetGlyphFieldIndex(offset);

    if (value && g_glyphPropertiesDB.GetRecord(*static_cast<const int32_t*>(value))) {
        if (g_glyphPropertiesDB.GetRecord(player->GetGlyph(slot))) {
            FrameScript_SignalEvent(SCRIPT_EVENT_GLYPH_UPDATED, "%d", slot + 1);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_GLYPH_REMOVED, "%d", slot + 1);
        }
    } else if (g_glyphPropertiesDB.GetRecord(player->GetGlyph(slot))) {
        FrameScript_SignalEvent(SCRIPT_EVENT_GLYPH_ADDED, "%d", slot + 1);
    }

    return 1;
}

int32_t OnUpdatePlayerGlyphSlotsEnabled(WOWGUID guid, uint32_t offset, uint32_t count, const void* value) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        uint32_t enabled = *static_cast<const uint32_t*>(value);

        for (uint32_t i = 0; i < NUM_GLYPH_SLOTS; i++) {
            uint32_t bit = 1 << i;

            if (player->IsGlyphSlotEnabled(i)) {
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

ITEMSWAP::ITEMSWAP() {
    this->srcContainer = WOWGUID();
    this->dstContainer = WOWGUID();
    this->srcSlot = 0xFFFFFFFF;
    this->dstSlot = 0xFFFFFFFF;
    this->itemId = 0;
    this->item = WOWGUID();
}

uint32_t FindEmptySwapIndex() {
    uint32_t index = 0;

    for (; index < s_itemSwaps.m_count; index++) {
        if (!s_itemSwaps.m_data[index].srcContainer) {
            break;
        }
    }

    if (index == s_itemSwaps.m_count) {
        s_itemSwaps.SetCount(s_itemSwaps.m_count + 1);
    }

    return index;
}

int32_t CGPlayer_C::GetEquipBypassSkill(uint32_t index) const {
    if (index < this->State().m_knowledge.m_equipBypassSkills.m_count) {
        return this->State().m_knowledge.m_equipBypassSkills.m_data[index];
    }

    return 0;
}

BOOL CGPlayer_C::IsInMelee() const {
    return (this->State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT) || Units::IsInMelee(this);
}

BOOL CGPlayer_C::HasZoneExplored(int32_t zone) {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    if (static_cast<uint32_t>(zone / 8) >= sizeof(this->PlayerData().m_playerExploredZones1)) {
        return 1;
    }

    return this->PlayerData().m_playerExploredZones1[zone / 8] & (1 << (zone % 8));
}

void CGPlayer_C::AutoStoreBankItem(WOWGUID bagGuid, uint32_t slot) {
    CGObject_C* bagObject = ClntObjMgrObjectPtr(bagGuid, TYPE_OBJECT, __FILE__, __LINE__);

    if (!bagObject || !bagObject->GetBag()) {
        return;
    }

    CGBag_C* bag = bagObject->GetBag();

    if (slot >= static_cast<uint32_t>(bag->m_numSlots) || !bag->m_slots[slot]) {
        return;
    }

    uint8_t bagIndex = this->FindSlotIndex(bagGuid);

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_AUTOSTORE_BANK_ITEM));
    msg.Put(bagIndex);
    msg.Put(static_cast<uint8_t>(slot));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::AutoBankItem(WOWGUID bagGuid, uint32_t slot) {
    CGObject_C* bagObject = ClntObjMgrObjectPtr(bagGuid, TYPE_OBJECT, __FILE__, __LINE__);

    if (!bagObject || !bagObject->GetBag()) {
        return;
    }

    CGBag_C* bag = bagObject->GetBag();

    if (slot >= static_cast<uint32_t>(bag->m_numSlots) || !bag->m_slots[slot]) {
        return;
    }

    uint8_t bagIndex = this->FindSlotIndex(bagGuid);

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_AUTOBANK_ITEM));
    msg.Put(bagIndex);
    msg.Put(static_cast<uint8_t>(slot));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::PutLootInSlot(WOWGUID bagGuid, uint8_t slot, uint8_t lootSlot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_STORE_LOOT_IN_SLOT));
    msg.Put(this->FindSlotIndex(bagGuid));
    msg.Put(slot);
    msg.Put(lootSlot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::ReadItem(WOWGUID guid, uint8_t slot) {
    if (guid == this->m_obj->m_guid) {
        CGPlayer_C::ReadItem(static_cast<uint8_t>(255), slot);
        return;
    }

    for (uint32_t index = INVSLOT_BAG0; index <= INVSLOT_BAG3; index++) {
        WOWGUID bagGuid = WOWGUID{ this->State().m_items.m_bag.GetItemGuid(index) };

        if (bagGuid == guid) {
            CGPlayer_C::ReadItem(static_cast<uint8_t>(index), slot);
            return;
        }
    }
}

int32_t CGPlayer_C::OnPetitionShowList(CDataStore* msg) {
    static GuildPetitionInfo petitionList[10];
    WOWGUID vendor;
    uint8_t count = 0;
    msg->Get(vendor.m_guid);
    msg->Get(count);
    memset(petitionList, 0, sizeof(petitionList));

    // The list has ten places: what the packet holds past them stays unread.
    if (count > std::size(petitionList)) {
        count = static_cast<uint8_t>(std::size(petitionList));
    }

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(petitionList[i].m_index);
        msg->Get(petitionList[i].m_itemID);
        msg->Get(petitionList[i].m_displayID);
        msg->Get(petitionList[i].m_cost);
        msg->Get(petitionList[i].m_charterType);
        msg->Get(petitionList[i].m_requiredSignatures);
    }

    Unit unit = Unit::Find(vendor);

    if (!unit) {
        return 1;
    }

    if ((unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_PETITIONER) && (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TABARD_DESIGNER)) {
        CGGuildRegistrar::SetRegistrar(vendor, petitionList);
        return 1;
    }

    CGPetitionVendorInfo::ShowPetitionList(vendor, petitionList, count);
    return 1;
}

void __stdcall CGPlayer_C::BuyPetition(const WOWGUID& vendor, CGPetition* petition) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PETITION_BUY));
    msg.Put(vendor.m_guid);
    petition->Pack(&msg);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

const char* CGPlayer_C::GetPVPRankString(int32_t rank) const {
    char token[32];
    SStrPrintf(token, sizeof(token), "PVP_RANK_%d_%d", rank, this->GetPVPFactionIndex());

    return Units::GetFrameScriptText(this, token, -1);
}

bool CGPlayer_C::GetExpandedSkillRank(int32_t skillId, int32_t& rank, int32_t& bonus) const {
    int32_t index = this->GetSkillIndex(skillId);

    if (index < 0) {
        return false;
    }

    rank = this->GetSkillValue(index);
    bonus = Units::IsActivePlayer(this) ? this->PlayerData().m_playerSkillInfo[index].m_tempBonus : 0;

    return true;
}

int32_t CGPlayer_C::GetSkillRank(int32_t skillId) const {
    int32_t index = this->GetSkillIndex(skillId);

    if (index < 0) {
        return 0;
    }

    int16_t bonus = Units::IsActivePlayer(this) ? this->PlayerData().m_playerSkillInfo[index].m_tempBonus : 0;
    int32_t rank = bonus + this->GetSkillValue(index);

    return rank < 0 ? 0 : rank;
}

bool CGPlayer_C::CanTrackUnit(Unit unit) {
    if (Units::IsDeadOrGhost(this)) {
        return false;
    }

    uint8_t flags = unit.Fields().visFlags;

    if (flags & UNIT_VIS_FLAG_UNTRACKABLE) {
        return false;
    }

    if ((unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_TRACK_UNIT) || ((flags & UNIT_VIS_FLAG_CREEP) && (this->PlayerData().m_playerLocalFlags & CGPlayerLocalData::LOCAL_FLAG_TRACK_STEALTHED))) {
        return true;
    }

    int32_t creatureType = Units::GetCreatureType(unit);

    return creatureType && (this->GetCreatureTracking() & (1 << (creatureType - 1)));
}

void CGPlayer_C::GetPendingEnchantTime(Item item) {
    if (!item) {
        return;
    }

    PlayerPendingItemExpiration* expiration = this->State().m_items.m_pendingItemExpirations.Head();

    while (expiration) {
        PlayerPendingItemExpiration* next = expiration->Next();

        if (expiration->m_itemGuid == item.Guid()) {
            Items::UpdateEnchantmentTime(item, expiration->m_slot, expiration->m_duration);
            expiration->m_link.Unlink();
            delete expiration;
        }

        expiration = next;
    }
}

void SetAttackSwingError(int32_t error) {
    s_attackSwingError = error;
    s_attackSwingErrorTime = FrameTime::s_curTimeMs;
}

int32_t __stdcall CGPlayer_C::OnQuestGiverStatus(CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    uint8_t status;
    msg->Get(status);

    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (object && object->IsQuestGiver()) {
        object->SetQuestStatus(status);
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnQuestGiverStatusMultiple(CDataStore* msg) {
    uint32_t count = msg->heldCount<uint32_t>(1);

    for (uint32_t i = 0; i < count; i++) {
        WOWGUID guid;
        msg->Get(guid.m_guid);

        uint8_t status;
        msg->Get(status);

        CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

        if (object && object->IsQuestGiver()) {
            object->SetQuestStatus(status);
        }
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnRefundInfo(CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    Item item = Item::Find(guid);

    if (!item) {
        msg->m_read = msg->m_size;
        return 1;
    }

    if (!item.State().m_purchaseData) {
        Items::SetItemPurchaseData(item, std::make_unique<ItemPurchaseData>());
    }

    ItemPurchaseData* data = item.State().m_purchaseData.get();

    msg->Get(data->m_money);
    msg->Get(data->m_honorPoints);
    msg->Get(data->m_arenaPoints);

    for (uint32_t i = 0; i < ItemPurchaseData::NUM_REFUND_ITEMS; i++) {
        msg->Get(data->m_itemId[i]);
        msg->Get(data->m_itemCount[i]);

        WOWGUID requester = WOWGUID();
        g_itemDBCache.GetRecord(data->m_itemId[i], requester, nullptr, nullptr, true);
    }

    msg->Get(data->m_unknown);
    msg->Get(data->m_purchasePlayedTime);

    return 1;
}

void CGPlayer_C::UpdateAttackPosition(Unit target) {
    s_attackSwingError = 0;
    s_attackSwingErrorTime = FrameTime::s_curTimeMs;

    if (!target) {
        return;
    }

    float range = this->Fields().unitFieldCombatreach + target.Fields().unitFieldCombatreach + MELEE_COMBAT_REACH_OFFSET;

    if (range < MELEE_RANGE_MIN) {
        range = MELEE_RANGE_MIN;
    }

    range *= 4.0f;

    C3Vector targetPosition = target->GetPosition();
    C3Vector position = this->GetPosition();
    float dx = position.x - targetPosition.x;
    float dy = position.y - targetPosition.y;
    float dz = position.z - targetPosition.z;

    if (range * range <= dx * dx + dz * dz + dy * dy) {
        Units::StopAttack(this);
    }
}

void __stdcall CGPlayer_C::ClearAFK(BOOL force) {
    if (!CGChat::m_afk || (!force && !g_autoClearAFKCVar->m_intValue)) {
        return;
    }

    CGChat::m_afk = 0;
    CGChat::AddChatMessage(FrameScript_GetText("CLEARED_AFK", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_MESSAGECHAT));
    msg.Put(static_cast<uint32_t>(23));
    msg.Put(static_cast<uint32_t>(0));
    msg.PutString("");
    msg.Finalize();
    ClientServices::Send2(&msg);
}

// Starts as the table of every unit: a player says only what it does otherwise.
constinit const UnitBehaviour g_playerBehaviour = [] {
    UnitBehaviour behaviour;
    behaviour.m_preAnimate = &PlayerBase::PreAnimate;
    behaviour.m_shouldRender = &PlayerBase::ShouldRender;
    behaviour.m_getDefendingItem = &PlayerBase::GetDefendingItem;
    behaviour.m_getClientStandState = &PlayerBase::GetClientStandState;
    behaviour.m_isDeadOrGhost = &PlayerBase::IsDeadOrGhost;
    behaviour.m_getAFKText = &PlayerBase::GetAFKText;
    behaviour.m_getDNDText = &PlayerBase::GetDNDText;
    behaviour.m_getGMText = &PlayerBase::GetGMText;
    behaviour.m_getDevText = &PlayerBase::GetDevText;
    behaviour.m_reenable = &PlayerBase::Reenable;
    behaviour.m_postReenable = &PlayerBase::PostReenable;
    behaviour.m_getBag = &PlayerBase::GetBag;
    behaviour.m_disable = &PlayerBase::Disable;
    behaviour.m_getSpellCastingTime = &PlayerBase::GetSpellCastingTime;
    behaviour.m_getSpellRank = &PlayerBase::GetSpellRank;
    behaviour.m_getDefenseSkillRank = &PlayerBase::GetDefenseSkillRank;
    behaviour.m_getAttackSkillRank = &PlayerBase::GetAttackSkillRank;
    behaviour.m_getVirtualItem = &PlayerBase::GetVirtualItem;
    behaviour.m_getVirtualItemDisplayID = &PlayerBase::GetVirtualItemDisplayID;
    behaviour.m_onSpellEffectClear = &PlayerBase::OnSpellEffectClear;
    behaviour.m_getVirtualItemDisplayRec = &PlayerBase::GetVirtualItemDisplayRec;
    behaviour.m_getImpactType = &PlayerBase::GetImpactType;
    behaviour.m_playUnitSound = &PlayerBase::PlayUnitSound;
    behaviour.m_playFoleySound = &PlayerBase::PlayFoleySound;
    return behaviour;
}();

CGPlayer_C::CGPlayer_C(uint32_t time, const CClientObjCreate& create)
    : CGObject_C(time, create) {
    PlayerState* state = new PlayerState();
    Units::Born(this, create, state);
    this->m_behaviour = &g_playerBehaviour;
    bool activePlayer = Units::IsActivePlayer(this);
    state->m_items.m_bag.m_guid = this->m_obj->m_guid;
    state->m_items.m_bag.m_hasBank = 1;
    state->m_items.m_bag.m_numSlots = activePlayer ? PLAYER_INVENTORY_SLOTS : 0;
    state->m_items.m_bag.m_slots = this->PlayerData().m_playerFieldInvSlotHead;

    if (!this->Fields().unitFieldDisplayid) {
        Units::GetUnitName(this, nullptr, 1);
    }

    if (Units::IsActivePlayer(this)) {
        if (this->Fields().unitFieldHealth <= 0) {
            Units::RequestRepopOnLanding(this);
        }

        CGWorldFrame::UpdateScreenEffect();
    }

    state->m_combatMode.m_combatModeTime = FrameTime::s_curTimeMs - 500;

    if (create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF) {
        Spell_C_SeedMissileTrajectorySequence(this->m_obj->m_guid.GetLow());
    }

    if (Units::IsActivePlayer(this)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_REQUEST_PLAYED_TIME));
        msg.Put(static_cast<uint8_t>(0));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }
}

void CGPlayer_C::PostInit(uint32_t time, const CClientObjCreate& create, bool reenable) {
    // The own character starts as the server says too, and leads from then on.
    this->State().m_clientStandState = static_cast<UNITSTANDSTATE>(this->Fields().standState);
    Units::PostInit(this, time, create, reenable);
    Units::GetUnitName(this, nullptr, 1);
    this->OnGuildChanged(0);
    CGChat::UpdateGuildStatus();
    this->Animate(0.0f);
    Units::UpdateAmmoModel(this, this->GetEquippedItemDisplayId(), Units::AUTO_AMMO_INVENTORY_TYPE);
    CGPartyInfo::EnableMember(this, 1);
    CGRaidInfo::EnableMember(this, 1);

    if (CGBattlefieldInfo::m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD && this->PlayerData().arenaFaction != CGBattlefieldInfo::m_arenaFaction) {
        WOWGUID guid = this->m_obj->m_guid;
        CGBattlefieldInfo::AddArenaOpponent(guid);

        int32_t index;
        guid = this->m_obj->m_guid;

        if (CGBattlefieldInfo::GetArenaOpponentIndex(guid, &index)) {
            CGBattlefieldInfo::m_arenaOpponentSeen[index] = 1;
        }
    }

    if (Units::IsActivePlayer(this)) {
        this->PostInitActivePlayer();
    } else {
        this->UpdatePartyMemberState();
    }

    Units::UpdatePetReaction(this);
    Units::OnMoveUpdate(this, time, 1, 1);
}

void PlayerBase::Reenable(CGObject_C& object) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(&object);

    player->State().m_clientStandState = Units::GetClientStandState(player);
    UnitBase::Reenable(object);
    player->State().m_items.m_pendingItemCacheCount = 0;

    if (Units::IsActivePlayer(player)) {
        player->SetActiveMirrorHandlers();
        CGGameUI::EnterWorld();
    }
}

void PlayerBase::PostReenable(CGObject_C& object) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(&object);

    UnitBase::PostReenable(object);
    CGPartyInfo::EnableMember(player, 1);
    CGRaidInfo::EnableMember(player, 1);

    if (CGBattlefieldInfo::m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD && player->PlayerData().arenaFaction != CGBattlefieldInfo::m_arenaFaction) {
        WOWGUID guid = player->m_obj->m_guid;
        CGBattlefieldInfo::AddArenaOpponent(guid);

        int32_t index;
        WOWGUID guid2 = player->m_obj->m_guid;

        if (CGBattlefieldInfo::GetArenaOpponentIndex(guid2, &index)) {
            CGBattlefieldInfo::m_arenaOpponentSeen[index] = 1;
        }
    }

    player->UpdatePartyMemberState();
    Units::UpdatePetReaction(player);
}

static float ClampPitch(float pitch) {
    if (pitch > HALF_PI) {
        return HALF_PI;
    }

    if (pitch < -HALF_PI) {
        return -HALF_PI;
    }

    return pitch;
}

static float GetDrunkTurnOffset(uint32_t time, float drunkness) {
    if (drunkness == 0.0f) {
        return 0.0f;
    }

    float phase = time * DEG_TO_RAD * drunkness;
    return (cosf(0.154f * phase) + cosf(phase * 0.195f) + cosf(phase * 0.093f)) * 0.333333f * (drunkness * 0.01308997f);
}

int32_t CGPlayer_C::CanGrantLevel(WOWGUID guid) {
    if (!guid) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NO_TARGET;
    }

    CGPlayer_C* target = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!target) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_TOO_FAR;
    }

    if (!CGPlayer_C::IsRAFPlayer(guid)) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NOT_REFERRED_BY;
    }

    FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(this->Fields().unitFieldFactiontemplate);
    FactionTemplateRec* targetFaction = g_factionTemplateDB.GetRecord(target->Fields().unitFieldFactiontemplate);

    if (faction && targetFaction && faction->m_factionGroup != targetFaction->m_factionGroup) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_DIFFERENT_FACTION;
    }

    if (target->Fields().unitFieldLevel >= 60) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_GRANT_LEVEL_MAX;
    }

    if (this->Fields().unitFieldLevel <= target->Fields().unitFieldLevel) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_TARGET_TOO_HIGH;
    }

    if (!Units::CanAssist(this, target, false)) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NOT_NOW;
    }

    return this->PlayerData().m_grantableLevels == 0 ? CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_INSUFFICIENT_GRANTABLE_LEVELS : CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_SUCCESS;
}

void CGPlayer_C::UpdateActiveMoverDisplay(uint32_t time) {
    float offset = 0.0f;
    float drunkness = this->GetDrunknessTurnValue();

    if (drunkness > 0.0f) {
        offset = GetDrunkTurnOffset(time, drunkness);
    }

    if (Units::IsAutoTracking(this)) {
        Units::HandleTracking(this, drunkness, offset);
        return;
    }

    if (drunkness <= 0.0f || !(this->State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
        return;
    }

    if (!CGInputControl::GetActive()->CanTurn(this)) {
        return;
    }

    if (!(this->State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) || CGInputControl::GetActive()->CameraCanTurnPlayer()) {
        Units::OnSetRawFacingLocal(this, time, CMath::normalizeangle0to2pi_(this->GetRawFacing() + offset));
    }

    if ((this->State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) || (this->State().m_movement->m_moveFlags2 & MOVEFLAG2_ALWAYS_ALLOW_PITCHING)) {
        if (CGInputControl::GetActive()->CameraCanTurnPlayer() || !(this->State().m_movement->m_flags & MOVEMENTFLAG_PITCH_MASK)) {
            Units::OnSetPitchLocal(this, time, ClampPitch(Units::GetPitch(this) + offset * 4.0f));
        }
    }
}

static int32_t TrackingMaskUpdateProc(WOWGUID guid, void* param) {
    if (GameObject object = GameObject::Find(guid)) {
        GameObjects::CheckForPassiveHighlight(object);
    }

    return 1;
}

static int32_t AuraVisionUpdateHandler(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::AuraVisionUpdated(unit, *static_cast<uint8_t*>(param));
    }

    return 1;
}

void CGPlayer_C::PostInitActivePlayer() {
    this->State().m_movement->m_flags |= MOVEMENTFLAG_ONTRANSPORT;
    this->SetActiveMirrorHandlers();
    SI2::InitVocalErrorSounds(this->Fields().raceID, this->PlayerData().sex);
    CGSpellBook::ClearSpells();

    for (uint32_t i = 0; i < s_initialSpells.Count(); i++) {
        this->AddKnownSpell(s_initialSpells[i].m_spellId, static_cast<int16_t>(s_initialSpells[i].m_slot), 0, 1);
    }

    CGSpellBook::UpdateSpells(1, 0, 1);
    CGSpellBook::UpdateCompanions();
    CGClassTrainer::RefreshList();

    if (!ClntObjMgrGetPlayerType()) {
        for (uint32_t i = 0; i < sizeof(s_actionButtons) / sizeof(s_actionButtons[0]); i++) {
            if ((s_actionButtons[i] & 0xF0000000) || Units::IsSpellKnown(this, s_actionButtons[i])) {
                CGActionBar::SetAction(i, s_actionButtons[i], 0, 1);
            }
        }

        FrameScript_SignalEvent(SCRIPT_EVENT_ACTIONBAR_SLOT_CHANGED, "%d", 0);
    }

    if (Units::IsShapeShifted(this)) {
        CGSpellBook::UpdateUsable();
        CGSpellBook::UpdateSelection();
        CGActionBar::UpdateShapeShiftBar();
        CGActionBar::UpdateBonusBar();
        FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
    }

    uint8_t auraVision = AURA_VISION_FLAG_ALL;
    CGWorldFrame::UpdateScreenEffect();
    ClntObjMgrEnumVisibleObjects(AuraVisionUpdateHandler, &auraVision);
    CGWorldFrame::GetActiveCamera()->SetTelescope(0);

    if (!ClntObjMgrGetPlayerType()) {
        Units::SetLocalClientControl(this, true);

        WOWGUID farsight = Units::IsActivePlayer(this) ? this->PlayerData().m_playerFarsight : WOWGUID();
        WOWGUID charm = this->Fields().unitFieldCharm;
        Unit charmed = nullptr;
        WOWGUID controlled;

        if (charm) {
            charmed = Unit::Find(charm);
        }

        if (charmed && (charmed.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) && farsight == charm) {
            Units::SetLocalClientControl(charmed, true);
            controlled = charm;
        } else {
            controlled = this->m_obj->m_guid;
        }

        CGGameUI::InitClientControlState(controlled);

        if (controlled != this->m_obj->m_guid) {
            this->ToggleFarSight(charmed.Object());
        }

        CGGameUI::EnterWorld();
        CGGameUI::UpdateActivePlayer();
    }

    ClientServices::Connection()->CharacterSetInGame(1);

    if (s_pendingMovie) {
        CGGameUI::StartCinematic(s_pendingMovie);
        s_pendingMovie = 0;
    } else if (this->GetTransportGUID()) {
        LoadingScreenSetTransparent(true);
    } else {
        LoadingScreenDisable();
    }

    Spell_C_SetPlayerClass(this->Fields().classId);
    this->CountEquippedGems();

    if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_DESIRED) {
        this->State().m_pvpCooldownTimestamp = 0;
    } else if (!(this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_TIMER_ACTIVE)) {
        this->State().m_pvpCooldownTimestamp = FrameTime::s_curTimeMs + 300000;
    }

    ClntObjMgrEnumVisibleObjects(TrackingMaskUpdateProc, nullptr);
    CGCommentator::PostInit(this);

    if (SFile::IsStreamingMode() && this->GetTransportGUID()) {
        LoadingScreenDisable();
        World::Preload(this->GetPosition(), 1);
    }
}


void CGPlayer_C::CancelGiftWrap() {
    CGGameUI::UnlockItem(s_giftWrapItem);
    s_giftWrapItem = WOWGUID();
    CursorSetResetMode(POINT_CURSOR);
    CursorSetMode(POINT_CURSOR);
}

Unit CGPlayer_C::GetPossessedUnit() {
    if (!(this->State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT)) {
        return nullptr;
    }

    WOWGUID farsight;

    if (Units::IsActivePlayer(this)) {
        farsight = this->PlayerData().m_playerFarsight;
    }

    Unit unit = Unit::Find(farsight);

    if (!unit) {
        return nullptr;
    }

    WOWGUID guid = this->m_obj->m_guid;

    if (!Units::IsPossessedBy(unit, guid)) {
        return nullptr;
    }

    return unit;
}

void CGPlayer_C::SetCombatMode() {
    this->MeleeModeLeave();

    if (Spell_C_GetAutoRangedCombatSpell()) {
        Spell_C_SetAutoRangedCombatSpell(0);
        int32_t autoRangedSpell = GetModalNextSpell();

        if (Spell_C_GetAutoRepeatingSpell() == autoRangedSpell) {
            Spell_C_CancelAutoRepeat(true);
        }
    }

    Spell_C_ClearLastAutoRangedCombatError();
    this->ExitAutoCombatMode();

    if (static_cast<int32_t>(this->Fields().unitFieldLevel) < 2) {
        return;
    }

    if (CGTutorial::m_tutorialFlags.m_numBits && (reinterpret_cast<uint8_t*>(CGTutorial::m_tutorialFlags.m_array.m_data)[7] & 0x1)) {
        return;
    }

    uint32_t count = ++s_combatModeExitCount;

    if (IsTutorialFlagged(TUTORIAL::TUTORIAL_PLAYER_STATUS) && count > 4) {
        if (IsTutorialFlagged(TUTORIAL::TUTORIAL_SPELLS_AND_ABILITIES) && count > 10) {
            CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_ENEMY_STATUS);
        }

        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_SPELLS_AND_ABILITIES);
    }

    CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_PLAYER_STATUS);
}

int32_t Packet_SMSG_QUEST_CONFIRM_ACCEPT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (msgId == SMSG_QUEST_CONFIRM_ACCEPT) {
        uint32_t questId;
        char title[1024];
        WOWGUID guid;
        msg->Get(questId);
        msg->GetString(title, sizeof(title));
        msg->Get(guid.m_guid);
        CGQuestInfo::ConfirmAcceptQuest(questId, title, &guid);
    }

    return 1;
}

int32_t Packet_SMSG_QUEST_POI_QUERY_RESPONSE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (msgId != SMSG_QUEST_POI_QUERY_RESPONSE) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    CGQuestLog::HandlePOIQueryResponse(msg);
    return 1;
}

int32_t Packet_SMSG_GROUP_CANCEL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[48];
    msg->GetString(name, sizeof(name));
    CGGameUI::CancelPartyInvite();
    return 1;
}

int32_t Packet_SMSG_GROUP_DECLINE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[48];
    msg->GetString(name, sizeof(name));
    CGGameUI::DisplayError(ERR_DECLINE_GROUP_S, name);
    return 1;
}

int32_t Packet_SMSG_GROUP_UNINVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGPartyInfo::RemoveAll(1);
    CGGameUI::DisplayError(ERR_UNINVITE_YOU);
    CGLookingForGroup::ClearPartyInfo();
    FrameScript_SignalEvent(SCRIPT_EVENT_CANCEL_SUMMON, nullptr);
    return 1;
}

int32_t Packet_SMSG_GROUP_DESTROYED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (CGPartyInfo::GetNumPartyMembers()) {
        CGGameUI::DisplayError(ERR_GROUP_DISBANDED);
    }

    CGPartyInfo::RemoveAll(1);
    CGLookingForGroup::ClearPartyInfo();
    FrameScript_SignalEvent(SCRIPT_EVENT_CANCEL_SUMMON, nullptr);
    return 1;
}

int32_t Packet_SMSG_GROUPACTION_THROTTLED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGGameUI::DisplayError(ERR_GROUP_ACTION_THROTTLED);
    return 1;
}

int32_t Packet_SMSG_BATTLEGROUND_INFO_THROTTLED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGGameUI::DisplayError(ERR_BATTLEGROUND_INFO_THROTTLED);
    return 1;
}

int32_t Packet_SMSG_PLAY_TIME_WARNING(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    int32_t flags;
    int32_t seconds;
    msg->Get(reinterpret_cast<uint32_t&>(flags));
    msg->Get(reinterpret_cast<uint32_t&>(seconds));
    char remaining[30];
    SStrPrintf(remaining, sizeof(remaining), "%2d:%02d", seconds / 60 / 60, seconds / 60 % 60);

    if (flags & PLAYER_FLAG_PARTIAL_PLAY_TIME) {
        CGGameUI::DisplayError(ERR_APPROACHING_PARTIAL_PLAY_TIME, remaining);
    } else if (flags & PLAYER_FLAG_UNKNOWN_30) {
        CGGameUI::DisplayError(ERR_APPROACHING_PARTIAL_PLAY_TIME_2, remaining);
    } else if (flags & PLAYER_FLAG_NO_PLAY_TIME) {
        CGGameUI::DisplayError(ERR_APPROACHING_NO_PLAY_TIME, remaining);
    } else if (flags & PLAYER_FLAG_UNKNOWN_29) {
        CGGameUI::DisplayError(ERR_APPROACHING_NO_PLAY_TIME_2, remaining);
    } else if (flags < 0) {
        CGGameUI::DisplayError(ERR_UNHEALTHY_TIME);
    }

    return 1;
}

int32_t Packet_SMSG_CALENDAR_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t command;
    char eventName[128];
    char name[48];
    uint32_t result;
    msg->Get(command);
    msg->GetString(eventName, sizeof(eventName));
    msg->GetString(name, sizeof(name));
    msg->Get(result);

    if (result == CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_SUCCESS) {
        return 1;
    }

    switch (result) {
        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_GUILD_EVENTS_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_GUILD_EVENTS_EXCEEDED", 100);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENTS_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENTS_EXCEEDED", 30);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_SELF_INVITES_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_SELF_INVITES_EXCEEDED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_OTHER_INVITES_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_OTHER_INVITES_EXCEEDED", reinterpret_cast<uintptr_t>(name));
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_PERMISSIONS: {
            CGCalendar::CalendarError("CALENDAR_ERROR_PERMISSIONS", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENT_INVALID: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENT_INVALID", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NOT_INVITED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NOT_INVITED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INTERNAL: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INTERNAL", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_GUILD_PLAYER_NOT_IN_GUILD: {
            CGCalendar::CalendarError("ERR_GUILD_PLAYER_NOT_IN_GUILD", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_ALREADY_INVITED_TO_EVENT: {
            CGCalendar::CalendarError("CALENDAR_ERROR_ALREADY_INVITED_TO_EVENT_S", reinterpret_cast<uintptr_t>(name));
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_PLAYER_NOT_FOUND: {
            CGCalendar::CalendarError("PLAYER_NOT_FOUND", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NOT_ALLIED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NOT_ALLIED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_IGNORING_YOU: {
            CGCalendar::CalendarError("ERR_IGNORING_YOU_S", reinterpret_cast<uintptr_t>(name));
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVITES_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVITES_EXCEEDED", 100);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVALID_DATE: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVALID_DATE", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVALID_TIME: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVALID_TIME", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NEEDS_TITLE: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NEEDS_TITLE", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENT_PASSED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENT_PASSED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENT_LOCKED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENT_LOCKED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_DELETE_CREATOR_FAILED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_DELETE_CREATOR_FAILED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_SYSTEM_DISABLED: {
            CGCalendar::CalendarError("ERR_SYSTEM_DISABLED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_RESTRICTED_ACCOUNT: {
            CGCalendar::CalendarError("ERR_RESTRICTED_ACCOUNT", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_ARENA_EVENTS_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_ARENA_EVENTS_EXCEEDED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_RESTRICTED_LEVEL: {
            CGCalendar::CalendarError("CALENDAR_ERROR_RESTRICTED_LEVEL", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_USER_SQUELCHED: {
            CGCalendar::CalendarError("ERR_USER_SQUELCHED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NO_INVITE: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NO_INVITE", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENT_WRONG_SERVER: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENT_WRONG_SERVER", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVITE_WRONG_SERVER: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVITE_WRONG_SERVER", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NO_GUILD_INVITES: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NO_GUILD_INVITES", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVALID_SIGNUP: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVALID_SIGNUP", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NO_MODERATOR: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NO_MODERATOR", 0);
            break;
        }
    }

    return 1;
}

int32_t Packet_SMSG_TALENTS_INFO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t pet = 0;
    msg->Get(pet);

    if (pet) {
        CGTalentInfo::UpdatePetTalentData(msg);
    } else {
        CGTalentInfo::UpdateTalentData(msg);
    }

    return 1;
}

int32_t Packet_SMSG_PLAYER_SKINNED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t freeRepop;
    msg->Get(freeRepop);
    CGGameUI::OpenPlayerSkinned(freeRepop != 0);
    return 1;
}

int32_t Packet_SMSG_SPELLINSTAKILLLOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID casterGuid;
    WOWGUID targetGuid;
    msg->Get(casterGuid.m_guid);
    msg->Get(targetGuid.m_guid);
    uint32_t spellId = 0;
    msg->Get(spellId);
    UnitCombatLogInstakill(casterGuid, targetGuid, spellId);
    return 1;
}

int32_t Packet_Group_19(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellRemoveLog(msgId, msg, 0);
}

int32_t Packet_SMSG_SPELLORDAMAGE_IMMUNE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint64_t value = 0;
    msg->Get(value);
    WOWGUID casterGuid = WOWGUID{ value };
    value = 0;
    msg->Get(value);
    WOWGUID targetGuid = WOWGUID{ value };
    uint32_t spellId = 0;
    msg->Get(spellId);
    uint8_t debug = 0;
    msg->Get(debug);
    bool isDebug = debug != 0;
    UnitCombatLogSpellMissed(casterGuid, targetGuid, spellId, MISS_REASON::MISS_IMMUNE, !isDebug, isDebug, 0);
    return 1;
}

int32_t Packet_SMSG_RESURRECT_FAILED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGGameUI::UpdateActivePlayer();
    return 1;
}

int32_t Packet_SMSG_EMOTE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t emote;
    WOWGUID guid;
    msg->Get(emote);
    msg->Get(guid.m_guid);
    Unit unit = Unit::Find(guid);

    if (unit && unit.Fields().standState != UNIT_SLEEPING && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING)) {
        Units::PlayEmoteAnimation(unit, emote);
    }

    return 1;
}

int32_t Packet_SMSG_SPELLLOGMISS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellLogMiss(msg, 0);
}

int32_t Packet_SMSG_SPELLLOGEXECUTE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellLogExecute(msg, 0);
}

int32_t Packet_SMSG_SPELLDAMAGESHIELD(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint64_t value = 0;
    msg->Get(value);
    WOWGUID victimGuid = WOWGUID{ value };
    value = 0;
    msg->Get(value);
    WOWGUID casterGuid = WOWGUID{ value };
    uint32_t spellId = 0;
    msg->Get(spellId);
    uint32_t damage = 0;
    msg->Get(damage);
    uint32_t overkill = 0;
    msg->Get(overkill);
    uint32_t schoolMask = 0;
    msg->Get(schoolMask);
    UnitCombatLogDamageShield(victimGuid, casterGuid, spellId, damage, overkill, schoolMask);
    Unit caster = Unit::Find(casterGuid);

    if (caster) {
        Units::AddWorldDamageText(caster, victimGuid, damage, nullptr, false, false, true);
    }

    CGGameUI::ShowCombatFeedback(casterGuid, damage, schoolMask, 0);
    return 1;
}

int32_t Packet_SMSG_SPELLNONMELEEDAMAGELOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellNonMeleeDamageLog(msg, 0);
}

int32_t Packet_SMSG_SPELLHEALLOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellHealLog(msg, 0);
}

int32_t Packet_SMSG_SPELLENERGIZELOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellLogEnergizeLog(msg, 0);
}
static const int32_t NUM_DAMAGE_CALC_LABELS = 41;
struct DamageCalcLabel {
    int32_t m_id;
    int32_t m_unknown04;
    int32_t m_unknown08;
    const char* m_name;
};

static const DamageCalcLabel s_damageCalcLabels[NUM_DAMAGE_CALC_LABELS] = { { 0, 0, 0, "Base" }, { 1, 1, 3, "DPS Scaler" }, { 2, 1, 2, "Chain Reduction" }, { 3, 0, 2, "Combo Point Damage" }, { 4, 0, 3, "School Damage Done" }, { 5, 0, 3, "Creature Damage Done" }, { 6, 0, 3, "Creature Weapon Damage Done" }, { 7, 0, 2, "Weapon Effect" }, { 8, 1, 2, "Weapon Effect" }, { 9, 0, 3, "Spell Modifier" }, { 10, 1, 3, "Spell Modifier" }, { 11, 1, 3, "Offhand Penalty" }, { 12, 0, 3, "Attack Power Damage" }, { 13, 1, 3, "Creature Multiplier" }, { 14, 1, 3, "School Damage Done" }, { 15, 1, 3, "Weapon Multiplier" }, { 16, 1, 3, "School Damage Taken" }, { 17, 1, 3, "Source Damage Taken" }, { 18, 1, 3, "School Damage Taken" }, { 19, 1, 3, "Source Damage Taken" }, { 20, 1, 3, "Crit Damage Multiplier" }, { 21, 0, 4, "Crit Damage" }, { 22, 1, 2, "Resistance Coefficient" }, { 23, 1, 2, "Bonus Coefficient" }, { 24, 2, 3, "Critical Chance" }, { 25, 2, 3, "Critical Roll" }, { 26, 2, 3, "Seed For Rounding" }, { 27, 0, 4, "Fraction Adjust" }, { 28, 1, 3, "Resilience Modifier" }, { 29, 1, 3, "Armor Factor" }, { 30, 0, 4, "Armor Reduction" }, { 31, 0, 2, "Shield Block" }, { 32, 1, 2, "Melee Crit/Glance/Crush" }, { 33, 1, 3, "Pet Happiness Mult" }, { 34, 1, 3, "Creature Damage Done" }, { 35, 0, 2, "Number of Targets for Area Damage Cap" }, { 36, 0, 2, "Number of Targets" }, { 37, 1, 2, "Crowd Damage" }, { 38, 1, 3, "Mechanic Modifier" }, { 39, 0, 3, "Bonus From Attack Power Coefficient" }, { 40, 1, 3, "Aura State Modifier" } };

int32_t Packet_SMSG_DAMAGE_CALC_LOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID attacker;
    WOWGUID target;
    uint32_t sourceType;
    uint32_t spellId;
    int32_t count;
    msg->Get(attacker.m_guid);
    msg->Get(target.m_guid);
    msg->Get(sourceType);
    msg->Get(spellId);
    msg->Get(reinterpret_cast<uint32_t&>(count));
    if (count > 0) {
        count = static_cast<int32_t>(msg->clampCount(static_cast<uint32_t>(count), 1));
    }
    Unit attackerUnit = Unit::Find(attacker);
    Unit targetUnit = Unit::Find(target);
    SpellRec spell;
    const char* spellName;

    if (spellId && g_spellDB.GetRecord(spellId, &spell)) {
        spellName = spell.m_name_lang;
    } else {
        spellName = "None";
    }

    const char* targetName = targetUnit ? Units::GetUnitName(targetUnit, nullptr, 1) : "Unknown Unit";
    const char* attackerName = attackerUnit ? Units::GetUnitName(attackerUnit, nullptr, 1) : "Non-unit";
    ConsolePrintf("DMG: '%s' attacks '%s' sourceType=%d, spell='%s'", attackerName, targetName, sourceType, spellName);

    for (int32_t i = 0; i < count; i++) {
        char label[30];
        int32_t index;
        float oldValue;
        float newValue;
        msg->GetString(label, sizeof(label));
        msg->Get(reinterpret_cast<uint32_t&>(index));
        msg->Get(oldValue);
        msg->Get(newValue);

        if (!SStrCmpI(label, "val", STORM_MAX_STR)) {
            ConsolePrintf("DMG: NOT VALIDATED: Old=%f, New=%f", oldValue, newValue);
        } else if (index >= 0 && index < NUM_DAMAGE_CALC_LABELS) {
            ConsolePrintf("DMG: (%s) '%s'=%8.2f, total=%f", label, s_damageCalcLabels[index].m_name, oldValue, newValue);
        } else {
            ConsolePrintf("DMG: (%s) '%d'=%8.2f, total=%f", label, index, oldValue, newValue);
        }
    }

    ConsolePrintf("DMG: ==============================================");
    return 1;
}

int32_t Packet_SMSG_COMBAT_LOG_MULTIPLE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    int32_t count;
    msg->Get(reinterpret_cast<uint32_t&>(count));
    uint32_t baseTime = 0;
    msg->Get(baseTime);

    for (int32_t i = 0; i < count && !msg->failed(); i++) {
        uint32_t entryTime = 0;
        msg->Get(entryTime);
        int32_t timeOffset = baseTime - entryTime;
        uint32_t type;
        msg->Get(type);

        switch (type) {
            case SMSG_SPELL_MISS_LOG:
                CombatLog::HandleSpellLogMiss(msg, timeOffset);
                break;
            case SMSG_SPELL_BREAK_LOG:
            case SMSG_SPELL_DISPELL_LOG:
            case SMSG_SPELL_STEAL_LOG:
                CombatLog::HandleSpellRemoveLog(static_cast<NETMESSAGE>(type), msg, timeOffset);
                break;
            case SMSG_SPELL_HEAL_LOG:
                CombatLog::HandleSpellHealLog(msg, timeOffset);
                break;
            case SMSG_SPELL_ENERGIZE_LOG:
                CombatLog::HandleSpellLogEnergizeLog(msg, timeOffset);
                break;
            case SMSG_SPELL_EXECUTE_LOG:
                CombatLog::HandleSpellLogExecute(msg, timeOffset);
                break;
            case SMSG_SPELL_PERIODIC_AURA_LOG:
                CombatLog::HandlePeriodicAuraLog(msg, timeOffset);
                break;
            case SMSG_SPELL_NON_MELEE_DAMAGE_LOG:
                CombatLog::HandleSpellNonMeleeDamageLog(msg, timeOffset);
                break;
        }
    }

    return 1;
}

int32_t Packet_Group_12(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (!activePlayer.m_guid || !ClntObjMgrObjectPtr(activePlayer, TYPE_PLAYER, __FILE__, __LINE__)) {
        return 0;
    }

    switch (msgId) {
        case SMSG_QUEST_GIVER_STATUS:
            return CGPlayer_C::OnQuestGiverStatus(msg);
        case SMSG_QUEST_GIVER_QUEST_LIST_MESSAGE:
            return CGPlayer_C::OnQuestGiverQuestList(msg);
        case SMSG_QUEST_GIVER_QUEST_DETAILS:
            return CGPlayer_C::OnQuestGiverQuestDetails(msg);
        case SMSG_QUEST_GIVER_REQUEST_ITEMS:
            return CGPlayer_C::OnQuestGiverRequestItems(msg);
        case SMSG_QUEST_GIVER_OFFER_REWARD_MESSAGE:
            return CGPlayer_C::OnQuestGiverOfferReward(msg);
        case SMSG_QUEST_GIVER_INVALID_QUEST:
            return CGPlayer_C::OnQuestGiverQuestInvalid(msg);
        case SMSG_QUEST_GIVER_QUEST_COMPLETE:
            return CGPlayer_C::OnQuestGiverQuestComplete(msg);
        case SMSG_QUEST_GIVER_QUEST_FAILED:
            return CGPlayer_C::OnQuestGiverQuestFailed(msg);
        case SMSG_QUEST_LOG_FULL:
            CGGameUI::DisplayError(ERR_QUEST_LOG_FULL);
            return 1;
        case SMSG_QUEST_GIVER_STATUS_MULTIPLE:
            return CGPlayer_C::OnQuestGiverStatusMultiple(msg);
        default:
            return 0;
    }
}

int32_t Packet_Group_17(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t questId;
    msg->Get(questId);
    int32_t expired = CGQuestLog::IsQuestExpiredByID(questId);

    if (!expired) {
        CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

        if (!player) {
            return 1;
        }

        for (int32_t i = 0; i < MAX_QUESTLOG_QUESTS; i++) {
            PlayerQuestLogEntry* entry = i >= 0 && i <= MAX_QUESTLOG_QUESTS ? &player->PlayerData().playerQuestLog[i] : nullptr;

            if (entry && entry->m_questId == questId) {
                if (entry->m_state & QUEST_LOG_ENTRY_FAILED) {
                    expired = 1;
                }

                break;
            }
        }
    }

    WOWGUID none = WOWGUID();
    QuestCache* quest = g_questDBCache.GetRecord(questId, none, nullptr, nullptr, false);

    if (!quest) {
        ConsoleWriteA("Unknown questID (%d) in QuestUpdate", DEFAULT_COLOR, questId);
    }

    if (msgId == SMSG_QUEST_UPDATE_ADD_PVP_CREDIT) {
        uint32_t count;
        msg->Get(count);

        if (expired) {
            return 1;
        }

        if (!quest) {
            return 0;
        }

        CGGameUI::DisplayError(ERR_QUEST_ADD_PLAYER_KILL_SII, count, quest->m_requiredPlayersKilled);
        FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
        return 1;
    }

    switch (msgId) {
        case SMSG_QUEST_UPDATE_FAILED:
        case SMSG_QUEST_UPDATE_FAILED_TIMER: {
            if (msgId == SMSG_QUEST_UPDATE_FAILED_TIMER) {
                CGQuestLog::SetQuestExpiredByID(questId);
            }

            if (quest && !expired) {
                CGGameUI::DisplayError(ERR_QUEST_FAILED_S, quest->m_name);
            }

            return 1;
        }

        case SMSG_QUEST_UPDATE_COMPLETE: {
            if (!quest || expired) {
                return 1;
            }

            if (!quest->m_endText[0]) {
                CGGameUI::DisplayError(ERR_QUEST_UNKNOWN_COMPLETE);
                return 1;
            }

            CGGameUI::DisplayError(ERR_QUEST_OBJECTIVE_COMPLETE_S, quest->m_endText);
            FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
            return 1;
        }

        case SMSG_QUEST_UPDATE_ADD_KILL: {
            int32_t entry;
            uint32_t count;
            uint32_t required;
            WOWGUID guid;
            msg->Get(reinterpret_cast<uint32_t&>(entry));
            msg->Get(count);
            msg->Get(required);
            msg->Get(guid.m_guid);

            if (expired) {
                return 1;
            }

            if (quest) {
                for (uint32_t i = 0; i < QUEST_OBJECTIVES; i++) {
                    if (static_cast<int32_t>(quest->m_objectiveId[i]) == entry && quest->m_objectiveText[i][0]) {
                        CGGameUI::DisplayError(ERR_QUEST_ADD_FOUND_SII, quest->m_objectiveText[i], count, required);
                        FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
                        return 1;
                    }
                }
            }

            if (entry >= 0) {
                WOWGUID requester = WOWGUID();
                CreatureStats_C* creature = g_creatureDBCache.GetRecord(entry, requester, nullptr, nullptr, false);

                if (creature) {
                    const char* name = creature->GetName(FrameScript_GetPluralIndex(required));
                    CGGameUI::DisplayError(ERR_QUEST_ADD_KILL_SII, name, count, required);
                    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
                }
            } else {
                WOWGUID requester = WOWGUID();
                GameObjectStats_C* gameObject = g_gameObjectDBCache.GetRecord(entry & 0x7FFFFFFF, requester, nullptr, nullptr, false);

                if (gameObject) {
                    const char* name = gameObject->GetName(FrameScript_GetPluralIndex(required));
                    CGGameUI::DisplayError(ERR_QUEST_ADD_FOUND_SII, name, count, required);
                    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
                }
            }

            return 1;
        }

        default: {
            return 0;
        }
    }
}

int32_t Packet_SMSG_QUEST_FORCE_REMOVE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (msgId != SMSG_QUEST_FORCE_REMOVED) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    if (!ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        return 0;
    }

    uint32_t questId;
    msg->Get(questId);
    QuestCache* quest = g_questDBCache.GetRecord(questId, WOWGUID{ 0 }, nullptr, nullptr, false);

    if (quest) {
        CGGameUI::DisplayError(ERR_QUEST_FORCE_REMOVED_S, quest->m_name);
    }

    return 1;
}

int32_t Packet_Group_13(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (!activePlayer.m_guid || !ClntObjMgrObjectPtr(activePlayer, TYPE_PLAYER, __FILE__, __LINE__)) {
        return 0;
    }

    if (msgId == SMSG_TRAINER_LIST) {
        return CGPlayer_C::OnTrainerList(msg);
    }

    if (msgId != SMSG_TRAINER_BUY_FAILED) {
        return 0;
    }

    WOWGUID trainer;
    uint32_t service;
    uint32_t reason;
    msg->Get(trainer.m_guid);
    msg->Get(service);
    msg->Get(reason);

    if (reason == CGPlayer_C::TRAINER_BUY_FAILED_UNAVAILABLE) {
        ConsoleWriteA("Trainer service %d unavailable", DEFAULT_COLOR, service);
    } else if (reason == CGPlayer_C::TRAINER_BUY_FAILED_NOT_ENOUGH_MONEY) {
        ConsoleWriteA("Not enough money for trainer service %d", DEFAULT_COLOR, service);
    } else if (reason == CGPlayer_C::TRAINER_BUY_FAILED_NOT_ENOUGH_SKILL_POINTS) {
        ConsoleWriteA("Not enough skill points for trainer service %d", DEFAULT_COLOR, service);
    }

    return 1;
}

int32_t PH_LOOT_OPCODES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 0;
    }

    switch (msgId) {
        case SMSG_LOOT_RESPONSE:
            return player->OnLootResponse(time, msg);
        case SMSG_LOOT_RELEASE:
            return player->OnLootReleaseResponse(msg);
        case SMSG_LOOT_REMOVED:
            return player->OnLootRemoved(msg);
        case SMSG_LOOT_MONEY_NOTIFY:
            return CGPlayer_C::OnLootMoneyNotify(msg);
        case SMSG_LOOT_ITEM_NOTIFY:
            return CGPlayer_C::OnLootItemNotify(msg);
        case SMSG_LOOT_CLEAR_MONEY:
            CGPlayer_C::OnLootClearMoney();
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
            return player->OnLootSlotChanged(msg);
        default:
            return 0;
    }
}

int32_t Packet_SMSG_SUMMON_REQUEST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID summoner;
    uint32_t area;
    uint32_t timeout;
    msg->Get(summoner.m_guid);
    msg->Get(area);
    msg->Get(timeout);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 1;
    }

    if (!Units::IsDeadOrGhost(player)) {
        CGGameUI::SetSummonRequest(summoner, area, timeout);
        return 1;
    }

    WDataStore response;
    response.Put(static_cast<uint32_t>(CMSG_SUMMON_RESPONSE));
    response.Put(summoner.m_guid);
    response.Put(static_cast<uint8_t>(0));
    response.Finalize();
    ClientServices::Send2(&response);
    return 0;
}

int32_t Packet_SMSG_ACTION_BUTTONS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t state;
    msg->Get(state);
    uint32_t mode = state;
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (mode == ACTION_BUTTONS_STATE_PENDING) {
        if (player) {
            player->State().m_actionButtonsPending = 1;
        }

        return 1;
    }

    if (mode > ACTION_BUTTONS_STATE_LOAD_AND_APPLY) {
        return 1;
    }

    for (uint32_t i = 0; i < sizeof(s_actionButtons) / sizeof(s_actionButtons[0]); i++) {
        msg->Get(reinterpret_cast<uint32_t&>(s_actionButtons[i]));
    }

    if (mode == ACTION_BUTTONS_STATE_LOAD_AND_APPLY && player) {
        player->State().m_actionButtonsPending = 0;

        for (uint32_t i = 0; i < sizeof(s_actionButtons) / sizeof(s_actionButtons[0]); i++) {
            int32_t action = s_actionButtons[i];

            if (((action & CGActionBar::ACTION_MASK::ACTION_MASK_TAG) || Units::IsSpellKnown(player, action)) && ((action & CGActionBar::ACTION_MASK::ACTION_MASK_TAG) != CGActionBar::ACTION_TAG::ACTION_TAG_EQUIPMENT_SET || CGActionBar::IsEquipmentSetValid(action & CGActionBar::ACTION_MASK::ACTION_MASK_EQUIPMENT_SET_ID))) {
                CGActionBar::SetAction(i, action, 0, 1);
            } else {
                CGActionBar::RemoveAction(i);
            }
        }

        FrameScript_SignalEvent(SCRIPT_EVENT_ACTIONBAR_SLOT_CHANGED, "%d", 0);
    }

    return 1;
}

int32_t Packet_Group_14(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        CGPlayer_C::ReadItemResult(msgId, msg);
    }

    return 1;
}

int32_t Packet_SMSG_TIME_SYNC_REQ(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t counter = 0;
    msg->Get(counter);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->State().m_movement->OnTimeSyncRequest(OsGetAsyncTimeMs(), counter);
    }

    return 1;
}

int32_t Packet_Group_15(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (!activePlayer.m_guid) {
        return 0;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(activePlayer, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 0;
    }

    switch (msgId) {
        case SMSG_PETITION_SHOW_LIST:
            return CGPlayer_C::OnPetitionShowList(msg);
        case SMSG_PETITION_SHOW_SIGNATURES:
            return CGPlayer_C::OnPetitionShowSignatures(msg);
        case SMSG_PETITION_SIGN_RESULTS:
            return player->OnSignedResults(msg);
        case MSG_PETITION_DECLINE:
            return CGPlayer_C::OnPetitionDecline(msg);
        case SMSG_TURN_IN_PETITION_RESULT:
            return CGPlayer_C::OnTurnInPetitionResults(msg);
        case MSG_PETITION_RENAME:
            return CGPlayer_C::OnPetitionRename(msg);
        default:
            return 0;
    }
}

int32_t Packet_Group_10(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (!activePlayer.m_guid) {
        return 0;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(activePlayer, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 0;
    }

    switch (msgId) {
        case SMSG_VENDOR_INVENTORY:
            return player->OnListInventory(msg);
        case SMSG_SELL_ITEM:
            return CGPlayer_C::OnSellResponse(msg);
        case SMSG_BUY_SUCCEEDED:
            return CGPlayer_C::OnBuySucceeded(msg);
        case SMSG_BUY_FAILED:
            return CGPlayer_C::OnBuyFailed(msg);
        case SMSG_ITEM_REFUND_INFO_RESPONSE:
            return CGPlayer_C::OnRefundInfo(msg);
        case SMSG_ITEM_PURCHASE_REFUND_RESULT:
            return player->OnItemRefundResult(msg);
        default:
            return 0;
    }
}

// SMSG_INITIAL_SPELLS category cooldown: top bit marks a cooldown on hold.
static const uint32_t INITIAL_SPELL_COOLDOWN_ON_HOLD = 0x80000000;

int32_t Packet_SMSG_INITIAL_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t talentSpec;
    msg->Get(talentSpec);
    uint16_t count;
    msg->Get(count);
    s_initialSpells.SetCount(count);

    for (uint16_t i = 0; i < count; i++) {
        msg->Get(s_initialSpells[i].m_spellId);
        msg->Get(s_initialSpells[i].m_slot);
    }

    msg->Get(count);
    if (count > 0) {
        count = static_cast<int32_t>(msg->clampCount(static_cast<uint32_t>(count), 1));
    }

    for (int32_t i = 0; i < count; i++) {
        uint32_t spellId;
        uint16_t itemId;
        uint16_t category;
        uint32_t spellCooldown;
        uint32_t categoryCooldown;
        msg->Get(spellId);
        msg->Get(itemId);
        msg->Get(category);
        msg->Get(spellCooldown);
        msg->Get(categoryCooldown);
        bool onHold = (categoryCooldown & INITIAL_SPELL_COOLDOWN_ON_HOLD) != 0;
        categoryCooldown &= ~INITIAL_SPELL_COOLDOWN_ON_HOLD;
        Spell_C_SetCooldownLeft(spellId, itemId, category, spellCooldown, categoryCooldown, onHold, 0);
    }

    return 1;
}

int32_t Packet_SMSG_GROUP_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t canAccept = 0;
    msg->Get(canAccept);
    char name[48];
    msg->GetString(name, sizeof(name));
    uint32_t dungeonType = 0;
    msg->Get(dungeonType);
    uint8_t count = 0;
    TSGrowableArray<uint32_t> dungeons;
    msg->Get(count);
    count = msg->clampCount(count, 1);
    dungeons.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(dungeons[i]);
    }

    uint32_t unk = 0;
    msg->Get(unk);

    if (canAccept) {
        SignalEvent_EVENT_PARTY_INVITE_REQUEST(name);
        CGGameUI::DisplayError(ERR_INVITED_TO_GROUP_SS, name, name);
    } else {
        CGGameUI::DisplayError(ERR_INVITED_ALREADY_IN_GROUP_SS, name, name);
    }

    return 1;
}

int32_t Packet_SMSG_CANCEL_COMBAT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->SetCombatMode();
    }

    return 1;
}

int32_t Packet_Group_18(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT_FATAL(msg);

    WOWGUID itemGuid;
    msg->Get(itemGuid.m_guid);
    Item item = Item::Find(itemGuid);

    switch (msgId) {
        case SMSG_ITEM_TIME_UPDATE: {
            uint32_t seconds;
            msg->Get(seconds);

            if (item) {
                Items::UpdateExpirationTime(item, seconds);
            }

            return 1;
        }
        case SMSG_ITEM_ENCHANT_TIME_UPDATE: {
            uint32_t slot;
            uint32_t seconds;
            WOWGUID playerGuid;
            msg->Get(slot);
            msg->Get(seconds);
            msg->Get(playerGuid.m_guid);

            if (item) {
                Items::UpdateEnchantmentTime(item, slot, seconds);
                return 1;
            }

            CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(playerGuid, TYPE_PLAYER, __FILE__, __LINE__));

            if (player || (player = ClntObjMgrGetActivePlayerObj())) {
                player->QueueItemEnchantTime(itemGuid, slot, seconds);
            }

            return 1;
        }
        case SMSG_SOCKET_GEMS: {
            uint32_t gem1 = 0;
            msg->Get(gem1);
            uint32_t gem2 = 0;
            msg->Get(gem2);
            uint32_t gem3 = 0;
            msg->Get(gem3);
            uint32_t socketBonus = 0;
            msg->Get(socketBonus);

            if (item) {
                Items::UpdateSockets(item, gem1, gem2, gem3, socketBonus);
            }

            return 1;
        }
        default:
            return 0;
    }
}

int32_t Packet_SMSG_REMOVED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t spellId;
    msg->Get(spellId);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->DelKnownSpell(spellId, 0);
        return 1;
    }

    for (uint32_t i = 0; i < s_initialSpells.Count(); i++) {
        if (s_initialSpells[i].m_spellId == spellId) {
            s_initialSpells[i].m_spellId = 0;
            s_initialSpells[i].m_slot = 0;
        }
    }

    return 1;
}

int32_t Packet_SMSG_LEARNED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t spellId;
    uint16_t slot;
    msg->Get(spellId);
    msg->Get(slot);

    if (SFile::IsStreamingMode() && !LoadingScreenDrawing()) {
        PrefetchSpellVisuals(spellId);
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->AddKnownSpell(spellId, static_cast<int16_t>(slot), 1, 1);
    } else {
        InitialSpellStruct* spell = s_initialSpells.New();
        spell->m_spellId = spellId;
        spell->m_slot = slot;
    }

    return 1;
}

int32_t Packet_SMSG_SUPERCEDED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t oldSpellId;
    uint32_t newSpellId;
    msg->Get(oldSpellId);
    msg->Get(newSpellId);

    if (SFile::IsStreamingMode() && !LoadingScreenDrawing()) {
        PrefetchSpellVisuals(newSpellId);
    }

    CGActionBar::ReplaceSpell(oldSpellId, newSpellId);
    CGSpellBook::ReplaceSpell(oldSpellId, newSpellId);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->DelKnownSpell(oldSpellId, 1);
        player->AddKnownSpell(newSpellId, 0, 0, 0);
        CGClassTrainer::RefreshList();
        return 1;
    }

    uint32_t i;

    for (i = 0; i < s_initialSpells.Count(); i++) {
        if (s_initialSpells[i].m_spellId == oldSpellId) {
            s_initialSpells[i].m_spellId = newSpellId;
            break;
        }
    }

    if (i == s_initialSpells.Count()) {
        InitialSpellStruct* spell = s_initialSpells.New();
        spell->m_spellId = newSpellId;
        spell->m_slot = 0;
    }

    CGClassTrainer::RefreshList();
    return 1;
}

int32_t Packet_SMSG_DEBUG_SERVER_GEO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return 1;
}

void CGPlayer_C::PlayerInitializeMessageHandlers() {
    ClientServices::SetMessageHandler(SMSG_MOUNT_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_DISMOUNT_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_INVENTORY_CHANGE_FAILURE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_OPEN_CONTAINER, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_PUSH_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_VENDOR_INVENTORY, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_BUY_FAILED, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_BUY_SUCCEEDED, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_SELL_ITEM, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_REFUND_INFO_RESPONSE, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_PURCHASE_REFUND_RESULT, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_RESPONSE, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_RELEASE, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_REMOVED, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_SLOT_CHANGED, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_MONEY_NOTIFY, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_ITEM_NOTIFY, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_CLEAR_MONEY, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LEARNED_SPELL, Packet_SMSG_LEARNED_SPELL, nullptr);
    ClientServices::SetMessageHandler(SMSG_UNLEARNED_SPELLS, Packet_SMSG_REMOVED_SPELL, nullptr);
    ClientServices::SetMessageHandler(SMSG_SUPERCEDED_SPELLS, Packet_SMSG_SUPERCEDED_SPELL, nullptr);
    ClientServices::SetMessageHandler(SMSG_SEND_KNOWN_SPELLS, Packet_SMSG_INITIAL_SPELLS, nullptr);
    ClientServices::SetMessageHandler(SMSG_UPDATE_ACTION_BUTTONS, Packet_SMSG_ACTION_BUTTONS, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_INVITE, Packet_SMSG_GROUP_INVITE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_CANCEL, Packet_SMSG_GROUP_CANCEL, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_DECLINE, Packet_SMSG_GROUP_DECLINE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_UNINVITE, Packet_SMSG_GROUP_UNINVITE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_SET_LEADER, Packet_SMSG_GROUP_SET_LEADER, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_DESTROYED, Packet_SMSG_GROUP_DESTROYED, nullptr);
    ClientServices::SetMessageHandler(SMSG_PARTY_COMMAND_RESULT, Packet_SMSG_PARTY_COMMAND_RESULT, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_LIST, Packet_SMSG_GROUP_LIST, nullptr);
    ClientServices::SetMessageHandler(SMSG_REAL_GROUP_UPDATE, Packet_SMSG_REAL_GROUP_UPDATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_QUEST_LIST_MESSAGE, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_INVALID_QUEST, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_QUEST_DETAILS, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_REQUEST_ITEMS, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_OFFER_REWARD_MESSAGE, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_QUEST_COMPLETE, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_QUEST_FAILED, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_STATUS, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_STATUS_MULTIPLE, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_LOG_FULL, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_TRAINER_LIST, Packet_Group_13, nullptr);
    ClientServices::SetMessageHandler(SMSG_TRAINER_BUY_FAILED, Packet_Group_13, nullptr);
    ClientServices::SetMessageHandler(SMSG_SET_PROFICIENCY, Packet_SMSG_SET_PROFICIENCY, nullptr);
    ClientServices::SetMessageHandler(SMSG_RESURRECT_REQUEST, Packet_SMSG_RESURRECT_REQUEST, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAYER_SKINNED, Packet_SMSG_PLAYER_SKINNED, nullptr);
    ClientServices::SetMessageHandler(SMSG_INSPECT_RESULTS_UPDATE, Packet_SMSG_INSPECT, nullptr);
    ClientServices::SetMessageHandler(SMSG_INSPECT_TALENT, Packet_SMSG_INSPECT_TALENT, nullptr);
    ClientServices::SetMessageHandler(SMSG_READ_ITEM_RESULT_OK, Packet_Group_14, nullptr);
    ClientServices::SetMessageHandler(SMSG_READ_ITEM_RESULT_FAILED, Packet_Group_14, nullptr);
    ClientServices::SetMessageHandler(SMSG_CANCEL_COMBAT, Packet_SMSG_CANCEL_COMBAT, nullptr);
    ClientServices::SetMessageHandler(SMSG_TAXI_NODE_STATUS, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_SHOW_TAXI_NODES, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_ACTIVATE_TAXI_REPLY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_INVITE, Packet_SMSG_GUILD_INVITE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_DECLINE, Packet_SMSG_GUILD_DECLINE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_INFO, Packet_SMSG_GUILD_INFO, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_EVENT, Packet_SMSG_GUILD_EVENT, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_COMMAND_RESULT, Packet_SMSG_GUILD_COMMAND_RESULT, nullptr);
    ClientServices::SetMessageHandler(MSG_SAVE_GUILD_EMBLEM, Packet_MSG_SAVE_GUILD_EMBLEM, nullptr);
    ClientServices::SetMessageHandler(MSG_TABARDVENDOR_ACTIVATE, Packet_MSG_TABARDVENDOR_ACTIVATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETITION_SHOW_LIST, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETITION_SHOW_SIGNATURES, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETITION_SIGN_RESULTS, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(MSG_PETITION_DECLINE, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(SMSG_TURN_IN_PETITION_RESULT, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(MSG_PETITION_RENAME, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(SMSG_BIND_POINT_UPDATE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_BINDZONEREPLY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_EMOTE, Packet_SMSG_EMOTE, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAYER_BOUND, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAYERBINDERROR, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_NEW_TAXI_PATH, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_NAME_INVALID, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_EXPLORATION_EXPERIENCE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_PARTY_MEMBER_STATS, Packet_HandlePartyMemberStats, nullptr);
    ClientServices::SetMessageHandler(SMSG_PARTY_MEMBER_STATS_FULL, Packet_HandlePartyMemberStats, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_FAILED, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_FAILED_TIMER, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_COMPLETE, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_ADD_KILL, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_ADD_PVP_CREDIT, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_CONFIRM_ACCEPT, Packet_SMSG_QUEST_CONFIRM_ACCEPT, nullptr);
    ClientServices::SetMessageHandler(SMSG_SHOW_BANK, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_BUY_BANK_SLOT_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_LEVEL_UP_INFO, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(MSG_MINIMAP_PING, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_TRIGGER_CINEMATIC, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_TIME_UPDATE, Packet_Group_18, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_ENCHANT_TIME_UPDATE, Packet_Group_18, nullptr);
    ClientServices::SetMessageHandler(MSG_RANDOM_ROLL, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FISH_NOT_HOOKED, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FISH_ESCAPED, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCEACTIONSHOW, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_GOD_MODE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETGODMODE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_IGNORE_REQUIREMENTS_CHEAT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_IGNORE_DIMINISHING_RETURNS_CHEAT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CLEAR_FAR_SIGHT_IMMEDIATE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHAT_WRONG_FACTION, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHAT_PLAYER_NOTFOUND, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHAT_RESTRICTED, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHAT_NOT_IN_PARTY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_GM_TICKET_GET_SYSTEM_STATUS, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPIRIT_HEALER_CONFIRM, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(MSG_TALENT_WIPE_CONFIRM, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_BINDER_CONFIRM, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_EXECUTE_LOG, Packet_SMSG_SPELLLOGEXECUTE, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_MISS_LOG, Packet_SMSG_SPELLLOGMISS, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_DAMAGE_SHIELD, Packet_SMSG_SPELLDAMAGESHIELD, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_INSTAKILL_LOG, Packet_SMSG_SPELLINSTAKILLLOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_NON_MELEE_DAMAGE_LOG, Packet_SMSG_SPELLNONMELEEDAMAGELOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_HEAL_LOG, Packet_SMSG_SPELLHEALLOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_ENERGIZE_LOG, Packet_SMSG_SPELLENERGIZELOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_DISPELL_LOG, Packet_Group_19, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_STEAL_LOG, Packet_Group_19, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_BREAK_LOG, Packet_Group_19, nullptr);
    ClientServices::SetMessageHandler(SMSG_RESURRECT_FAILED, Packet_SMSG_RESURRECT_FAILED, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_OR_DAMAGE_IMMUNE, Packet_SMSG_SPELLORDAMAGE_IMMUNE, nullptr);
    ClientServices::SetMessageHandler(MSG_QUEST_PUSH_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_DAMAGE_CALC_LOG, Packet_SMSG_DAMAGE_CALC_LOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_RAID_GROUP_ONLY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_INSTANCE_LOCK_WARNING_QUERY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_START_ROLL, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_ALL_PASSED, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_ROLL_WON, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_ROLL, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_MASTER_LIST, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_TEST_DROP_RATE_RESULT, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_SUMMON_REQUEST, Packet_SMSG_SUMMON_REQUEST, nullptr);
    ClientServices::SetMessageHandler(SMSG_SUMMON_CANCEL, OnSummonCancel, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAY_TIME_WARNING, Packet_SMSG_PLAY_TIME_WARNING, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_INVITE, Packet_SMSG_ARENA_TEAM_INVITE, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_EVENT, Packet_SMSG_ARENA_TEAM_EVENT, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_COMMAND_RESULT, Packet_SMSG_ARENA_TEAM_COMMAND_RESULT, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_ERROR, Packet_SMSG_ARENA_ERROR, nullptr);
    ClientServices::SetMessageHandler(SMSG_DEATH_RELEASE_LOC, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCED_DEATH_UPDATE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_TIME_SYNC_REQUEST, Packet_SMSG_TIME_SYNC_REQ, nullptr);
    ClientServices::SetMessageHandler(SMSG_CROSSED_INEBRIATION_THRESHOLD, Packet_SMSG_CROSSED_INEBRIATION_THRESHOLD, nullptr);
    ClientServices::SetMessageHandler(SMSG_COMPLAINT_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FEATURE_SYSTEM_STATUS, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CALENDAR_COMMAND_RESULT, Packet_SMSG_CALENDAR_COMMAND_RESULT, nullptr);
    ClientServices::SetMessageHandler(SMSG_REPORT_PVP_AFK_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_ACTION_THROTTLED, Packet_SMSG_GROUPACTION_THROTTLED, nullptr);
    ClientServices::SetMessageHandler(SMSG_SEND_UNLEARN_SPELLS, Packet_SMSG_SEND_UNLEARN_SPELLS, nullptr);
    ClientServices::SetMessageHandler(SMSG_CONVERT_RUNE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_RESYNC_RUNES, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_ADD_RUNE_POWER, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_BATTLEGROUND_INFO_THROTTLED, Packet_SMSG_BATTLEGROUND_INFO_THROTTLED, nullptr);
    ClientServices::SetMessageHandler(SMSG_UPDATE_TALENT_DATA, Packet_SMSG_TALENTS_INFO, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_CHANGE_FAILED_QUEUED, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_POI_QUERY_RESPONSE, Packet_SMSG_QUEST_POI_QUERY_RESPONSE, nullptr);
    ClientServices::SetMessageHandler(SMSG_TOGGLE_XP_GAIN, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_DEBUG_SERVER_GEO, Packet_SMSG_DEBUG_SERVER_GEO, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_FORCE_REMOVED, Packet_SMSG_QUEST_FORCE_REMOVE, nullptr);
    ClientServices::SetMessageHandler(SMSG_CAMERA_SHAKE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_SOCKET_GEMS, Packet_Group_18, nullptr);
    ClientServices::SetMessageHandler(SMSG_COMBAT_LOG_MULTIPLE, Packet_SMSG_COMBAT_LOG_MULTIPLE, nullptr);
}

void CGPlayer_C::CombatModeEnter(const WOWGUID& target, int32_t queueRanged, BOOL silent) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_ATTACK)) {
        return;
    }

    Unit unit = Unit::Find(target);

    if (!unit) {
        return;
    }

    int32_t rangedSpell = GetModalNextSpell();

    if (Units::IsMounted(this) && !Units::MountedCombatAllowed(this)) {
        float minRange;
        float maxRange;

        if (rangedSpell) {
            Spell_C::GetSpellRange(this, rangedSpell, &minRange, &maxRange, unit.Object());
        } else {
            maxRange = Units::GetMeleeRange(this, unit);
        }

        C3Vector position = unit->GetPosition();

        if (maxRange * maxRange < Units::GetDistanceToPos(this, position)) {
            if (!silent) {
                CGGameUI::DisplayError(ERR_OUT_OF_RANGE);
            }

            return;
        }

        Units::Dismount(this);
    }

    if ((!(this->State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT) && !Units::IsInMelee(this)) || target != this->State().m_combatMode.m_combatTarget) {
        this->State().m_combatMode.m_combatModeTime = FrameTime::s_curTimeMs;
    }

    this->State().m_combatMode.m_combatTarget = target;

    if (!rangedSpell) {
        this->MeleeModeEnter(target);
        return;
    }

    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer() || (this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PACIFIED) || !CGGameUI::m_hasControl) {
        return;
    }

    if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DISABLE_ATTACKS) {
        CGGameUI::DisplayError(ERR_CLIENT_LOCKED_OUT);
        return;
    }

    if (!Units::CanAttackNow(this, unit)) {
        if (this->IsInMelee()) {
            this->SetCombatMode();
        }

        return;
    }

    EventRegister(EVENT_ID_IDLE, CGPlayer_C::AutoCombatModeEventHandler);
    this->State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT;
    CGGameUI::UpdateCombatMode();

    if (!Units::IsInMeleeRange(this, unit)) {
        if (queueRanged) {
            this->State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_EXIT_WHEN_NOT_REPEATING;
        }

        this->State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_RANGED;
    }
}

int32_t CGPlayer_C::GetLanguageSkill(uint32_t language, uint32_t& skill) {
    skill = 0;

    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    // The language comes from a chat packet: one the client does not know is one the character does not speak.
    if (language >= CGSpellBook::m_languageSpells.Count()) {
        return 0;
    }

    int32_t languageSpell = CGSpellBook::m_languageSpells.m_data[language];

    if (!languageSpell) {
        if (!(this->Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_COMPREHEND_LANGUAGES)) {
            return 0;
        }

        SpellRec spell;

        for (uint32_t i = 0; i < Units::GetAuraCount(this); i++) {
            if (!g_spellDB.GetRecord(this->State().m_auras->m_data[i].m_spellId, &spell)) {
                continue;
            }

            for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
                if (spell.m_effectAura[j] == SPELL_AURA_COMPREHEND_LANGUAGE && spell.m_effectMiscValue[j] == static_cast<int32_t>(language)) {
                    skill = 300;
                    return 1;
                }
            }
        }

        return 0;
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(this->Fields().raceID, this->Fields().classId, languageSpell);

    if (!ability) {
        return 0;
    }

    for (int32_t i = 0; i < NUM_PLAYER_SKILLS; i++) {
        uint16_t skillId = Units::IsActivePlayer(this) ? this->PlayerData().m_playerSkillInfo[i].m_skillId : 0;

        if (skillId == ability->m_skillLine) {
            if (!g_skillLineDB.GetRecord(ability->m_skillLine)) {
                return 0;
            }

            int32_t modifier = this->GetSkillModifier(i);
            skill = this->GetSkillValue(i) + modifier;
            return 1;
        }
    }

    return 0;
}

int16_t CGPlayer_C::GetSkillModifier(int32_t index) {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return this->PlayerData().m_playerSkillInfo[index].m_tempBonus;
}

void CGPlayer_C::AddKnownSpell(int32_t spellID, int32_t slot, BOOL learned, int32_t addToBook) {
    if (spellID > g_spellDB.GetMaxID()) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", spellID);
        return;
    }

    if (addToBook) {
        if (learned) {
            CGActionBar::ReplaceSpell(0, spellID);
        }

        CGSpellBook::AddKnownSpell(spellID, learned, 0);
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellID, &spell)) {
        return;
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(this->Fields().raceID, this->Fields().classId, spellID);
    SkillLineRec* skillLine = ability ? g_skillLineDB.GetRecord(ability->m_skillLine) : nullptr;

    if (skillLine && skillLine->m_ID == SKILL_LINE_COMPANIONS) {
        this->State().m_knowledge.m_companionSpells.Add(1, &spellID);
    }

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL) {
        if (skillLine) {
            HASHKEY_NONE key;
            TRADESKILLLINE* line = this->State().m_knowledge.m_tradeSkillLines.Ptr(skillLine->m_ID, key);

            if (!line) {
                line = this->State().m_knowledge.m_tradeSkillLines.New(skillLine->m_ID, key, 0, 0);
            }

            *line->spells.New() = spellID;
        }

        CGTradeSkillInfo::RefreshList(1);
    } else if (spell.m_effect[0] == SPELL_EFFECT_FEED_PET) {
        SpellSetFeedPetSpell(spell.m_ID);
    } else if (spell.m_effect[0] == SPELL_EFFECT_TITAN_GRIP) {
        if (!this->HasEquipBypassSkill(spellID)) {
            this->State().m_knowledge.m_equipBypassSkills.Add(1, &spellID);
        }
    } else {
        bool proficiency = false;

        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell.m_effect[i] == SPELL_EFFECT_PROFICIENCY) {
                proficiency = true;
                break;
            }
        }

        if (proficiency) {
            for (int32_t i = 0; i < g_itemSubClassDB.GetNumRecords(); i++) {
                ItemSubClassRec* rec = g_itemSubClassDB.GetRecordByIndex(i);

                if (rec->m_classID <= 0 || rec->m_classID != spell.m_equippedItemClass || 1 << rec->m_subClassID != spell.m_equippedItemSubclass) {
                    continue;
                }

                int32_t skill = rec->m_generatedID;

                if (skill) {
                    HASHKEY_NONE key;
                    PROFICIENCYSPELL* proficiencySpell = this->State().m_knowledge.m_proficiencySpells.Ptr(skill, key);

                    if (!proficiencySpell) {
                        proficiencySpell = this->State().m_knowledge.m_proficiencySpells.New(skill, key, 0, 0);
                    }

                    proficiencySpell->m_spellId = spellID;
                }

                break;
            }
        }
    }

    if (learned) {
        CGClassTrainer::RefreshList();
    }

    if (spell.m_effect[0] == SPELL_EFFECT_DUAL_WIELD) {
        s_dualWieldSpell = spellID;
    }
}

int32_t GetModalNextSpell() {
    return s_cvAutoRangedCombat->m_intValue ? CGSpellBook::m_autoRangedSpell : 0;
}

BOOL CGPlayer_C::IsXRayVisionActive() {
    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 0;
    }

    return Units::HasAuraEffect(player, SPELL_AURA_X_RAY);
}


int32_t CGPlayer_C::GetNewContinentID() {
    return ClntObjMgrGetMapID();
}

void Spell_C_SeedMissileTrajectorySequence(uint32_t guidLow) {
    s_missileTrajectorySequence = guidLow;
}

static uint32_t SetTrajectoryCheckBit(uint32_t value, uint32_t shift) {
    uint32_t masked = value & ~(1u << shift);
    uint32_t fold = masked ^ (masked >> 16);
    fold ^= fold >> 8;
    fold = (fold ^ (fold >> 4)) & 0xF;
    return masked | (((0x28D7 >> fold) & 1) << shift);
}

uint32_t Spell_C_EncodeSequenceIntoMissileTrajectory(uint32_t* pitch, uint32_t* speed, uint32_t* source, uint32_t* dest) {
    uint32_t sequence = s_missileTrajectorySequence++;
    uint32_t key[2];
    key[0] = (((source[0] ^ (source[2] & 0xF000)) & 0x2F000) ^ (source[1] & 0x300EE630) ^ (pitch[0] & 0x6000CF0) ^ (dest[1] & 0x60E0400) ^ (speed[0] & 0x240E00) ^ (dest[0] & 0xA9070F01) ^ sequence) | 0x1010101;
    key[1] = 0;
    uint32_t hash = SStrHash(reinterpret_cast<const char*>(key), 1, 0);

    pitch[0] = (pitch[0] & ~0x3u) | ((hash >> 10) & 1) | ((hash >> 27) & 2);
    speed[0] = (speed[0] & ~0x9u) | ((hash >> 1) & 1) | ((hash >> 19) & 8);
    source[0] = (source[0] & ~0x6u) | (((hash & 0x8000) | ((hash >> 9) & 0x10000)) >> 14);
    source[1] ^= ((hash >> 1) ^ source[1]) & 2;
    source[1] ^= ((hash >> 11) ^ source[1]) & 8;
    source[2] ^= ((hash >> 6) ^ source[2]) & 8;
    source[2] ^= ((hash >> 28) ^ source[2]) & 4;
    dest[0] = (dest[0] & ~0x6u) | ((hash >> 6) & 2) | ((hash >> 3) & 4);
    dest[1] ^= ((hash >> 29) ^ dest[1]) & 1;
    dest[1] ^= ((hash >> 3) ^ dest[1]) & 8;
    dest[2] ^= ((hash >> 20) ^ dest[2]) & 1;
    dest[2] ^= ((hash >> 10) ^ dest[2]) & 4;

    pitch[0] = SetTrajectoryCheckBit(pitch[0], 3);
    speed[0] = SetTrajectoryCheckBit(speed[0], 1);
    source[0] = SetTrajectoryCheckBit(source[0], 3);
    source[1] = SetTrajectoryCheckBit(source[1], 2);
    source[2] = SetTrajectoryCheckBit(source[2], 0);
    dest[0] = SetTrajectoryCheckBit(dest[0], 0);
    dest[1] = SetTrajectoryCheckBit(dest[1], 2);
    dest[2] = SetTrajectoryCheckBit(dest[2], 1);
    return dest[2];
}

uint32_t CGPlayer_C::GetNextLevelXP() const {
    if (Units::IsActivePlayer(this)) {
        return this->PlayerData().m_playerNextLevelXp;
    }

    return 0;
}

int32_t Packet_SMSG_PARTY_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t operation;
    char name[48];
    uint32_t result;
    int32_t value;
    msg->Get(operation);
    msg->GetString(name, sizeof(name));
    msg->Get(result);
    msg->Get(reinterpret_cast<uint32_t&>(value));
    char duration[256];

    if (result == PARTY_COMMAND_RESULT::PARTY_RESULT_SUCCESS) {
        if (!operation) {
            if (name[0]) {
                CGGameUI::DisplayError(ERR_INVITE_PLAYER_S, name);
            }
        } else if (operation == 2) {
            CGPartyInfo::RemoveAll(1);
            CGGameUI::DisplayError(ERR_LEFT_GROUP_YOU);
            CGLookingForGroup::ClearPartyInfo();
            FrameScript_SignalEvent(SCRIPT_EVENT_CANCEL_SUMMON, nullptr);
        }

        return 1;
    }

    switch (result) {
        case PARTY_COMMAND_RESULT::PARTY_RESULT_BAD_PLAYER_NAME: {
            CGGameUI::DisplayError(ERR_BAD_PLAYER_NAME_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_TARGET_NOT_IN_GROUP: {
            CGGameUI::DisplayError(ERR_TARGET_NOT_IN_GROUP_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_TARGET_NOT_IN_INSTANCE: {
            CGGameUI::DisplayError(ERR_TARGET_NOT_IN_INSTANCE_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_GROUP_FULL: {
            CGGameUI::DisplayError(ERR_GROUP_FULL);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_ALREADY_IN_GROUP: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_GROUP_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_NOT_IN_GROUP: {
            CGGameUI::DisplayError(ERR_NOT_IN_GROUP);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_NOT_LEADER: {
            CGGameUI::DisplayError(ERR_NOT_LEADER);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_PLAYER_WRONG_FACTION: {
            CGGameUI::DisplayError(ERR_PLAYER_WRONG_FACTION);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_IGNORING_YOU: {
            CGGameUI::DisplayError(ERR_IGNORING_YOU_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_PENDING: {
            CGGameUI::DisplayError(ERR_LFG_PENDING);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_INVITE_RESTRICTED: {
            CGGameUI::DisplayError(ERR_INVITE_RESTRICTED);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_SWAP_FAILED_OR_INVITE_IN_COMBAT: {
            if (operation == 4) {
                CGGameUI::DisplayError(ERR_GROUP_SWAP_FAILED);
                FrameScript_SignalEvent(SCRIPT_EVENT_RAID_ROSTER_UPDATE, nullptr);
            } else {
                CGGameUI::DisplayError(ERR_INVITE_IN_COMBAT);
            }

            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_INVITE_UNKNOWN_REALM: {
            CGGameUI::DisplayError(ERR_INVITE_UNKNOWN_REALM);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_INVITE_NO_PARTY_SERVER: {
            CGGameUI::DisplayError(ERR_INVITE_NO_PARTY_SERVER);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_INVITE_PARTY_BUSY: {
            CGGameUI::DisplayError(ERR_INVITE_PARTY_BUSY);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_TARGET_AMBIGUOUS: {
            CGGameUI::DisplayError(ERR_PARTY_TARGET_AMBIGUOUS);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_INVITE_RAID_LOCKED: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_INVITE_RAID_LOCKED, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_LIMIT: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_LIMIT);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_COOLDOWN: {
            if (value < 0) {
                value = 1;
            }

            CGTooltip::GetDurationString(duration, sizeof(duration), 1000 * value, "INT_SPELL_DURATION", nullptr, 1, 0);
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_COOLDOWN_S, duration);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_IN_PROGRESS: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_IN_PROGRESS);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_TOO_FEW_PLAYERS: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_TOO_FEW_PLAYERS);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_NOT_ELIGIBLE: {
            if (value < 0) {
                value = 1;
            }

            CGTooltip::GetDurationString(duration, sizeof(duration), 1000 * value, "INT_SPELL_DURATION", nullptr, 1, 0);
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_NOT_ELIGIBLE_S, duration);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_RAID_DISALLOWED_BY_LEVEL: {
            CGGameUI::DisplayError(ERR_RAID_DISALLOWED_BY_LEVEL);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_IN_COMBAT: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_IN_COMBAT);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_VOTE_KICK_REASON_NEEDED: {
            FrameScript_SignalEvent(SCRIPT_EVENT_VOTE_KICK_REASON_NEEDED, "%s", name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_DUNGEON_COMPLETE: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_DUNGEON_COMPLETE);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_LOOT_ROLLS: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_LOOT_ROLLS);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_TELEPORT_IN_COMBAT: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_TELEPORT_IN_COMBAT);
            break;
        }
    }

    return 1;
}

int32_t Packet_SMSG_REAL_GROUP_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t flags;
    uint32_t count;
    WOWGUID leader;
    msg->Get(flags);
    msg->Get(count);
    msg->Get(leader.m_guid);

    if (flags & GROUP_TYPE_FLAG_RAID) {
        if (count) {
            CGRaidInfo::UpdateRealStats(count + 1, leader);
        } else {
            CGRaidInfo::UpdateRealStats(0, leader);
        }
    } else {
        if (CGRaidInfo::m_realNumMembers) {
            CGRaidInfo::UpdateRealStats(0, leader);
        }

        CGPartyInfo::UpdateRealStats(count, leader);
    }

    Script_SendUniqueSignal(SCRIPT_EVENT_PARTY_MEMBERS_CHANGED);
    return 1;
}

int32_t Packet_SMSG_GUILD_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char guild[96];
    char inviter[48];
    msg->GetString(inviter, sizeof(inviter));
    msg->GetString(guild, sizeof(guild));
    CGGameUI::OpenGuildInvite(inviter, guild);
    CGGameUI::DisplayError(ERR_INVITED_TO_GUILD_SSS, inviter, inviter, guild);
    return 1;
}

int32_t Packet_SMSG_GUILD_INFO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WowTime created;
    char name[96];
    uint32_t numMembers;
    uint32_t numAccounts;
    msg->GetString(name, sizeof(name));
    *msg >> created;
    msg->Get(numMembers);
    msg->Get(numAccounts);
    char buffer[3000];
    SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("GUILD_NAME_TEMPLATE", -1, GENDER_NOT_APPLICABLE), name);
    CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("GUILD_INFO_TEMPLATE", -1, GENDER_NOT_APPLICABLE), created.m_month + 1, created.m_monthDay + 1, created.m_year + 2000, numMembers, numAccounts);
    CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    return 1;
}

int32_t Packet_MSG_TABARDVENDOR_ACTIVATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID vendor;
    msg->Get(vendor.m_guid);
    CGTabardCreationFrame::Open(vendor);
    return 1;
}

int32_t Packet_SMSG_GUILD_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    GUILD_COMMAND_TYPE command;
    char name[96];
    GUILD_COMMAND_RESULT result;
    msg->Get(reinterpret_cast<uint32_t&>(command));
    msg->GetString(name, sizeof(name));
    msg->Get(reinterpret_cast<uint32_t&>(result));

    if (result == GUILD_COMMAND_RESULT::GUILD_RESULT_SUCCESS) {
        switch (command) {
            case GUILD_COMMAND_CREATE: {
                CGGameUI::DisplayError(ERR_GUILD_CREATE_S, name);
                break;
            }

            case GUILD_COMMAND_INVITE: {
                CGGameUI::DisplayError(ERR_GUILD_INVITE_S, name);
                break;
            }

            case GUILD_COMMAND_QUIT: {
                CGAutoCompleteName::RemoveFlagsFromAllNodes(AUTOCOMPLETE_FLAG_IN_GUILD);
                CGGameUI::DisplayError(ERR_GUILD_QUIT_S, name);
                WOWGUID none = WOWGUID();
                CGGuildBankInfo::SetGuildBanker(none);
                break;
            }

            case GUILD_COMMAND_FOUNDER: {
                CGGameUI::DisplayError(ERR_GUILD_FOUNDER_S, name);
                break;
            }

            case GUILD_COMMAND_UNKNOWN_19:
            case GUILD_COMMAND_UNKNOWN_20: {
                UpdateGuildRoster(1);
                break;
            }
        }

        return 1;
    }

    switch (result) {
        case GUILD_COMMAND_RESULT::GUILD_RESULT_INTERNAL: {
            CGGameUI::DisplayError(ERR_GUILD_INTERNAL);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_ALREADY_IN_GUILD: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_GUILD);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_PLAYER_ALREADY_IN_GUILD: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_GUILD_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_ALREADY_INVITED: {
            CGGameUI::DisplayError(ERR_INVITED_TO_GUILD);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_PLAYER_ALREADY_INVITED: {
            CGGameUI::DisplayError(ERR_ALREADY_INVITED_TO_GUILD_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NAME_INVALID: {
            CGGameUI::DisplayNameError(NAME_FAILURE);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NAME_EXISTS: {
            CGGameUI::DisplayError(ERR_GUILD_NAME_EXISTS_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_LEADER_CANNOT_LEAVE_OR_NO_PERMISSION: {
            if (command == GUILD_COMMAND_QUIT) {
                CGGameUI::DisplayError(ERR_GUILD_LEADER_LEAVE);
            } else {
                CGGameUI::DisplayError(ERR_GUILD_PERMISSIONS);
            }

            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NOT_IN_GUILD: {
            CGGameUI::DisplayError(ERR_GUILD_PLAYER_NOT_IN_GUILD);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_PLAYER_NOT_IN_GUILD: {
            CGGameUI::DisplayError(ERR_GUILD_PLAYER_NOT_IN_GUILD_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_PLAYER_NOT_FOUND: {
            CGGameUI::DisplayError(ERR_GUILD_PLAYER_NOT_FOUND_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NOT_ALLIED: {
            CGGameUI::DisplayError(ERR_GUILD_NOT_ALLIED);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_RANK_TOO_HIGH: {
            CGGameUI::DisplayError(ERR_GUILD_RANK_TOO_HIGH_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_RANK_TOO_LOW: {
            CGGameUI::DisplayError(ERR_GUILD_RANK_TOO_LOW_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_RANKS_LOCKED: {
            CGGameUI::DisplayError(ERR_GUILD_RANKS_LOCKED);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_RANK_IN_USE: {
            CGGameUI::DisplayError(ERR_GUILD_RANK_IN_USE);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_IGNORING_YOU: {
            CGGameUI::DisplayError(ERR_IGNORING_YOU_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_REFRESH_ROSTER: {
            if (command == GUILD_COMMAND_UNKNOWN_5) {
                UpdateGuildRoster(1);
            }

            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_WITHDRAW_LIMIT: {
            CGGameUI::DisplayError(ERR_GUILD_WITHDRAW_LIMIT);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NOT_ENOUGH_MONEY: {
            CGGameUI::DisplayError(ERR_GUILD_NOT_ENOUGH_MONEY);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_BANK_FULL: {
            CGGameUI::DisplayError(ERR_GUILD_BANK_FULL);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_ITEM_NOT_FOUND: {
            CGGameUI::DisplayError(ERR_ITEM_NOT_FOUND);
            break;
        }
    }

    return 1;
}

int32_t Packet_SMSG_ARENA_TEAM_EVENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    ARENA_TEAM_EVENT event = ARENA_TEAM_EVENT_UNKNOWN_0;
    msg->Get(reinterpret_cast<uint8_t&>(event));
    uint8_t count;
    msg->Get(count);
    // The texts the packet does not give are empty, and those past the third are read and dropped.
    char strings[3][256] = {};

    for (uint8_t i = 0; i < count; i++) {
        char extra[256];
        msg->GetString(i < 3 ? strings[i] : extra, sizeof(strings[0]));
    }

    UIErrors error;
    WOWGUID guid;

    switch (event) {
        case ARENA_TEAM_EVENT_JOINED: {
            if (SStrCmpUTF8I(ClientServices::GetCharacterName(), strings[0], STORM_MAX_STR)) {
                error = ERR_ARENA_TEAM_JOIN_SS;
            } else {
                error = ERR_ARENA_TEAM_YOU_JOIN_S;
                SStrCopy(strings[0], strings[1], sizeof(strings[0]));
                count = 1;
            }

            msg->Get(guid.m_guid);
            break;
        }

        case ARENA_TEAM_EVENT_LEFT: {
            error = ERR_ARENA_TEAM_LEAVE_SS;
            msg->Get(guid.m_guid);
            break;
        }

        case ARENA_TEAM_EVENT_REMOVED: {
            error = ERR_ARENA_TEAM_REMOVE_SSS;
            break;
        }

        case ARENA_TEAM_EVENT_LEADER_IS: {
            error = ERR_ARENA_TEAM_LEADER_IS_SS;
            break;
        }

        case ARENA_TEAM_EVENT_LEADER_CHANGED: {
            error = ERR_ARENA_TEAM_LEADER_CHANGED_SSS;
            break;
        }

        case ARENA_TEAM_EVENT_DISBANDED: {
            error = ERR_ARENA_TEAM_DISBANDED_S;
            break;
        }

        default: {
            error = ERR_GUILD_INTERNAL;
            break;
        }
    }

    // All three texts, whatever the count: the message of the event decides how many it prints.
    CGGameUI::DisplayError(error, strings[0], strings[1], strings[2]);

    for (uint32_t i = 0; i < 3; i++) {
        CGArenaTeamInfo::UpdateRoster(i, 1);
    }

    return 1;
}

int32_t Packet_SMSG_GUILD_DECLINE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[48];
    msg->GetString(name, sizeof(name));
    CGGameUI::DisplayError(ERR_GUILD_DECLINE_S, name);
    return 1;
}

void CGPlayer_C::OnLootGameObject(const WOWGUID& guid) {
    this->State().m_looting.m_lootTarget = guid;

    if (Units::ShouldKneelForLoot(this)) {
        Units::PlayBaseAnimation(this, ANIM_LOOT, ANIM_PLAY_FLAGS::PLAY_NONE);
    }
}

int32_t Packet_SMSG_ARENA_TEAM_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char inviter[48];
    char team[96];
    msg->GetString(inviter, sizeof(inviter));
    msg->GetString(team, sizeof(team));
    FrameScript_SignalEvent(SCRIPT_EVENT_ARENA_TEAM_INVITE_REQUEST, "%s%s", inviter, team);
    CGGameUI::DisplayError(ERR_INVITED_TO_GUILD_SSS, inviter, inviter, team);
    return 1;
}

int32_t Packet_SMSG_ARENA_ERROR(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t error;
    msg->Get(error);

    if (error == 0) {
        uint8_t type;
        msg->Get(type);
        CGGameUI::DisplayError(ERR_ARENA_NO_TEAM_II, type, type);
    } else if (error == 1) {
        CGGameUI::DisplayError(ERR_ARENA_EXPIRED_CAIS);
    } else if (error == 2) {
        CGGameUI::DisplayError(ERR_LFG_CANT_USE_BATTLEGROUND);
    }

    return 1;
}

int32_t Packet_SMSG_GROUP_SET_LEADER(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[48];
    msg->GetString(name, sizeof(name));

    if (SStrCmpUTF8I(ClientServices::GetCharacterName(), name, STORM_MAX_STR)) {
        if (CGPartyInfo::m_lfgRestricted) {
            CGGameUI::DisplayError(ERR_NEW_GUIDE_S, name);
        } else {
            CGGameUI::DisplayError(ERR_NEW_LEADER_S, name);
        }
    } else {
        if (CGPartyInfo::m_lfgRestricted) {
            CGGameUI::DisplayError(ERR_NEW_GUIDE_YOU);
        } else {
            CGGameUI::DisplayError(ERR_NEW_LEADER_YOU);
        }
    }

    return 1;
}

int32_t CGPlayer_C::OnPetitionDecline(CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);
    WOWGUID none = WOWGUID();
    NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, none, nullptr, nullptr, false);

    if (name) {
        CGGameUI::DisplayError(ERR_PETITION_DECLINED_S, name->m_name);
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnTurnInPetitionResults(CDataStore* msg) {
    uint32_t result;
    msg->Get(result);

    switch (static_cast<PETITION_TURNIN_RESULT>(result)) {
        case PETITION_TURNIN_SUCCESS: {
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILD_REGISTRAR_CLOSED, nullptr);
            break;
        }

        case PETITION_TURNIN_IN_GUILD: {
            CGGameUI::DisplayError(ERR_PETITION_IN_GUILD);
            break;
        }

        case PETITION_TURNIN_NOT_ENOUGH_SIGNATURES: {
            CGGameUI::DisplayError(ERR_PETITION_NOT_ENOUGH_SIGNATURES);
            break;
        }

        case PETITION_TURNIN_GUILD_PERMISSIONS: {
            CGGameUI::DisplayError(ERR_GUILD_PERMISSIONS);
            break;
        }

        default: {
            ConsoleWrite("Petition error", DEFAULT_COLOR);
            break;
        }
    }

    return 1;
}

int32_t Packet_SMSG_ARENA_TEAM_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    ARENA_TEAM_COMMAND_TYPE command;
    char team[96];
    char player[48];
    ARENA_TEAM_COMMAND_RESULT error;
    msg->Get(reinterpret_cast<uint32_t&>(command));
    msg->GetString(team, sizeof(team));
    msg->GetString(player, sizeof(player));
    msg->Get(reinterpret_cast<uint32_t&>(error));

    if (error == ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_SUCCESS) {
        switch (command) {
            case ARENA_TEAM_COMMAND_CREATE: {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_CREATE_S, team);
                break;
            }

            case ARENA_TEAM_COMMAND_INVITE: {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_INVITE_SS, player, team);
                break;
            }

            case ARENA_TEAM_COMMAND_QUIT: {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_QUIT_S, team);
                break;
            }

            case ARENA_TEAM_COMMAND_FOUNDER: {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_FOUNDER_S, team);
                break;
            }
        }

        return 1;
    }

    switch (error) {
        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_INTERNAL: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_INTERNAL);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_ALREADY_IN_TEAM: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_ARENA_TEAM);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_PLAYER_ALREADY_IN_TEAM: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_ARENA_TEAM_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_ALREADY_INVITED: {
            CGGameUI::DisplayError(ERR_INVITED_TO_ARENA_TEAM);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_PLAYER_ALREADY_INVITED: {
            CGGameUI::DisplayError(ERR_ALREADY_INVITED_TO_ARENA_TEAM_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_NAME_INVALID: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_NAME_INVALID);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_NAME_EXISTS: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_NAME_EXISTS_S, team);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_LEADER_CANNOT_LEAVE_OR_NO_PERMISSION: {
            if (command == ARENA_TEAM_COMMAND_QUIT) {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_LEADER_LEAVE_S, team);
            } else {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_PERMISSIONS);
            }

            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_NOT_IN_TEAM: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_PLAYER_NOT_IN_TEAM);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_PLAYER_NOT_IN_TEAM: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_PLAYER_NOT_IN_TEAM_SS, player, team);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_PLAYER_NOT_FOUND: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_PLAYER_NOT_FOUND_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_NOT_ALLIED: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_NOT_ALLIED);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_IGNORING_YOU: {
            CGGameUI::DisplayError(ERR_IGNORING_YOU_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TARGET_TOO_LOW: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_TARGET_TOO_LOW_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TARGET_TOO_HIGH: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_TARGET_TOO_HIGH_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TOO_MANY_MEMBERS: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_TOO_MANY_MEMBERS_S, team);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TEAM_NOT_FOUND: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_NOT_FOUND);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TEAMS_LOCKED: {
            CGGameUI::DisplayError(ERR_ARENA_TEAMS_LOCKED);
            break;
        }
    }

    return 1;
}

bool CGPlayer_C::CanTrackObject(GameObject object) {
    if (Units::IsDeadOrGhost(this) || (object.Fields().m_typeID != TYPE_FISHINGHOLE && !GameObjects::CanUse(object))) {
        return false;
    }

    uint32_t trackResources = Units::IsActivePlayer(this) ? this->PlayerData().m_playerTrackResources : 0;
    LockRec* lock = GameObjects::GetLockRec(object);

    if (!lock) {
        return false;
    }

    for (uint32_t i = 0; i < NUM_LOCK_KEYS; i++) {
        if (lock->m_type[i] == LOCK_KEY_SKILL && ((1 << (static_cast<uint8_t>(lock->m_Index[i]) - 1)) & trackResources)) {
            return true;
        }
    }

    return false;
}

int32_t Packet_SMSG_SEND_UNLEARN_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT_FATAL(msg);

    if (msgId != SMSG_SEND_UNLEARN_SPELLS) {
        return 1;
    }

    // A spell takes 4 bytes of the packet: a list that claims more of them than the packet holds is dropped.
    uint32_t count = msg->count<uint32_t>(4);
    CGSpellBook::m_unlearnedSpells.SetCount(count);

    for (int32_t i = 0; i < static_cast<int32_t>(count); i++) {
        uint32_t spellId;
        msg->Get(spellId);
        CGSpellBook::m_unlearnedSpells.m_data[i] = spellId;
    }

    return 1;
}

void __stdcall CGPlayer_C::ReportPVPAFK(WOWGUID guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REPORT_PVP_PLAYER_AFK));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
    WOWGUID none = WOWGUID();
    NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, none, nullptr, nullptr, false);

    if (name) {
        char buffer[3000];
        SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("REPORT_PVP_AFK_SENT", -1, GENDER_NOT_APPLICABLE), name->m_name);
        CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }
}

bool __stdcall CGPlayer_C::IsRAFPlayer(WOWGUID guid) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        return (player->Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_REFER_A_FRIEND) != 0;
    }

    CGPartyMemberState* stats = CGPartyInfo::GetRemoteStats(guid);

    if (!stats) {
        stats = CGRaidInfo::GetRemoteStats(guid);
    }

    if (stats && (stats->m_flags & CGPartyMemberState::MEMBER_FLAG_REFER_A_FRIEND)) {
        return true;
    }

    if (FriendList::s_friendList) {
        FriendInfo* info = FriendList::s_friendList->GetFriend(guid);

        if (info) {
            return (info->m_flags >> 3) & 1;
        }
    }

    return false;
}

CGBag_C* PlayerBase::GetBag(const CGObject_C& object) {
    return &const_cast<CGPlayer_C&>(static_cast<const CGPlayer_C&>(object)).State().m_items.m_bag;
}

int32_t Player_C_ZoneUpdateHandler(const void* data, void* param) {
    if (++s_zoneUpdateCounter >= 10) {
        s_zoneUpdateCounter -= 10;
        Unit unit = Unit::Find(Units::s_activeMover);

        if (unit || (unit = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__))) != nullptr) {
            AreaListRegisterLocation(ClntObjMgrGetMapID(), unit->m_worldObject);
        }
    }

    return 1;
}

bool CGPlayer_C::CanSaveTabardNow() {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return false;
    }

    WOWGUID none = WOWGUID();

    if (g_guildInfoCache.GetRecord(player->PlayerData().playerGuildid, none, nullptr, nullptr, false) && !s_tabardSavePending) {
        return true;
    }

    return false;
}

Item CGPlayer_C::EquippedItemMeetSpellRequirements(const SpellRec* spell, uint32_t slotMask) {
    if ((this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) || (this->Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND)) {
        if (Units::IsDisarmed(this, 0)) {
            slotMask &= ~0x8000;
        }

        if (Units::IsDisarmed(this, 1)) {
            slotMask &= ~0x10000;
        }
    }

    if (this->Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED) {
        slotMask &= ~0x20000;
    }

    for (int32_t slot = 0; slot < NUM_INVENTORY_SLOTS; slot++) {
        if (!((1 << slot) & slotMask)) {
            continue;
        }

        Item item = this->State().m_items.m_bag.GetItemPointer(slot);

        if (item && Items::IsUsable(item) && spell->m_equippedItemClass == static_cast<int32_t>(Items::GetClassID(item)) && ((1 << Items::GetSubtypeID(item)) & spell->m_equippedItemSubclass)) {
            return item;
        }
    }

    return nullptr;
}

int32_t CGPlayer_C::GetModDamageDonePos(int32_t school) const {
    if (Units::IsActivePlayer(this)) {
        return this->PlayerData().m_playerFieldModDamageDonePos[school];
    }

    return 0;
}

int32_t CGPlayer_C::GetModDamageDoneNeg(int32_t school) const {
    if (Units::IsActivePlayer(this)) {
        return this->PlayerData().m_playerFieldModDamageDoneNeg[school];
    }

    return 0;
}

float CGPlayer_C::GetModDamageDonePct(int32_t school) const {
    if (Units::IsActivePlayer(this)) {
        return this->PlayerData().m_playerFieldModDamageDonePct[school];
    }

    return 0.0f;
}

bool CGPlayer_C::MeetsItemSetSkill(const ItemSetRec* set) const {
    if (set->m_requiredSkill) {
        int32_t index = this->GetSkillIndex(set->m_requiredSkill);

        if (index < 0 || static_cast<int32_t>(this->GetSkillValue(index)) < set->m_requiredSkillRank) {
            return false;
        }
    }

    return true;
}

InspectItem* CGPlayer_C::GetInspectedItem(int32_t slot) {
    if (s_inspectData && s_inspectData->m_guid == this->m_obj->m_guid) {
        if (slot < 0) {
            return nullptr;
        }

        if (static_cast<uint32_t>(slot) < 19) {
            return &s_inspectData->m_items[slot];
        }
    }

    if (slot < 0 || static_cast<uint32_t>(slot) >= 19) {
        return nullptr;
    }

    VisibleItem_C* visible = &this->PlayerData().playerVisibleItems[slot];

    if (!visible) {
        return nullptr;
    }

    memset(&s_emptyInspectItem, 0, sizeof(s_emptyInspectItem));
    s_emptyInspectItem.m_itemId = abs(visible->m_itemId);
    s_emptyInspectItem.m_enchants[0] = visible->m_enchantment[0];
    s_emptyInspectItem.m_enchants[1] = visible->m_enchantment[1];

    if (visible->m_itemId <= 0) {
        s_emptyInspectItem.m_flags |= InspectItem::FLAGS::USABLE;
    }

    return &s_emptyInspectItem;
}

static void CountGemsItemCacheCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->CountEquippedGems();
    }
}

void CGPlayer_C::CountEquippedGems() {
    for (uint32_t i = 0; i < sizeof(this->State().m_items.m_gemCounts) / sizeof(this->State().m_items.m_gemCounts[0]); i++) {
        this->State().m_items.m_gemCounts[i] = 0;
    }

    for (uint32_t slot = 0; slot <= EQUIPPED_LAST; slot++) {
        Item item;
        InspectItem* inspect = nullptr;

        if (ClntObjMgrGetActivePlayer() == this->m_obj->m_guid) {
            item = this->State().m_items.m_bag.GetItemPointer(slot);

            if (!item || !Items::IsUsable(item)) {
                continue;
            }
        } else {
            inspect = this->GetInspectedItem(slot);

            if (!inspect || !(inspect->m_flags & InspectItem::FLAGS::USABLE)) {
                continue;
            }
        }

        for (uint32_t socket = CGItemData::ENCHANTMENT_SLOT::SOCKET_1; socket <= CGItemData::ENCHANTMENT_SLOT::SOCKET_3; socket++) {
            int32_t enchantId;

            if (ClntObjMgrGetActivePlayer() == this->m_obj->m_guid) {
                enchantId = Items::IsPetition(item) ? 0 : item.Fields().m_itemFieldEnchantment[socket].id;
            } else if (socket < CGItemData::NUM_ENCHANTMENTS) {
                enchantId = inspect->m_enchants[socket];
            } else {
                enchantId = 0;
            }

            SpellItemEnchantmentRec* enchant = g_spellItemEnchantmentDB.GetRecord(enchantId);

            if (!enchant || !enchant->m_srcItemID) {
                continue;
            }

            ItemStats_C* gem = g_itemDBCache.GetRecord(enchant->m_srcItemID, WOWGUID{ 0 }, &CountGemsItemCacheCallback, nullptr, false);

            if (!gem) {
                continue;
            }

            GemPropertiesRec* properties = g_gemPropertiesDB.GetRecord(gem->m_gemProperties);

            if (!properties || !properties->m_type) {
                continue;
            }

            if (properties->m_type & SOCKET_COLOR_META) {
                this->State().m_items.m_gemCounts[0]++;
            }

            if (properties->m_type & SOCKET_COLOR_RED) {
                this->State().m_items.m_gemCounts[1]++;
            }

            if (properties->m_type & SOCKET_COLOR_YELLOW) {
                this->State().m_items.m_gemCounts[2]++;
            }

            if (properties->m_type & SOCKET_COLOR_BLUE) {
                this->State().m_items.m_gemCounts[3]++;
            }
        }
    }
}

void __stdcall CGPlayer_C::TalkToGossip(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GOSSIP_HELLO));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToQuestUnit(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_HELLO));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToTrainer(const WOWGUID& guid) {
    s_lastTrainerRequest = guid;
    WOWGUID none = { 0 };
    CGClassTrainer::SetTrainer(none, TRAINER_TYPE_GENERAL);

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_TRAINER_LIST));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::TalkToBinder(const WOWGUID& guid) {
    Unit unit = Unit::Find(guid ? guid : s_binder);

    if (!unit) {
        return;
    }

    C3Vector position = this->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    if (dy * dy + dx * dx + dz * dz > range * range) {
        return;
    }

    if (guid) {
        s_binder = guid;
        AreaTableRec* area = CGGameUI::GetCurrentSubzoneRec();
        const char* name = area ? area->m_AreaName_lang : FrameScript_GetText("HOME_INN", -1, GENDER_NOT_APPLICABLE);
        FrameScript_SignalEvent(SCRIPT_EVENT_CONFIRM_BINDER, "%s", name);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BINDER_ACTIVATE));
    msg.Put(s_binder.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::TalkToGuildBanker(const WOWGUID& guid) {
    if (CGGuildBankInfo::m_banker && CGGuildBankInfo::m_banker == guid) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GUILD_BANK_ACTIVATE));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint8_t>(CGGuildBankInfo::m_guildBankTabInfo[0].m_needsFullUpdate != 0));
    msg.Finalize();
    ClientServices::Send2(&msg);
    CGGuildBankInfo::m_pendingBanker = guid;
}

void CGPlayer_C::TalkToTabardVendor(const WOWGUID& guid) {
    if (CGTabardCreationFrame::m_vendor == guid) {
        return;
    }

    if (!Units::CanEquipItemsInThisForm(this)) {
        CGGameUI::DisplayError(ERR_EMBLEMERROR_NOTABARDGEOSET);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_TABARDVENDOR_ACTIVATE));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void __stdcall CGPlayer_C::ShopFromMerchant(const WOWGUID& guid) {
    WOWGUID item = CGGameUI::GetCursorItem();

    if (item) {
        CGPlayer_C::SellItem(guid, item, 0);
        WOWGUID none = { 0 };
        CGGameUI::SetCursorItem(none, none, 0, 0, 0, 1);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_LIST_INVENTORY));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::TalkToSpiritHealer(const WOWGUID& guid) {
    if (!(this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
        return;
    }

    Unit unit = Unit::Find(guid ? guid : s_spiritHealer);

    if (!unit) {
        return;
    }

    C3Vector position = this->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    if (dy * dy + dx * dx + dz * dz > range * range) {
        return;
    }

    if (guid) {
        s_spiritHealer = guid;
        FrameScript_SignalEvent(SCRIPT_EVENT_CONFIRM_XP_LOSS, "%d", static_cast<int32_t>(static_cast<int32_t>(this->GetNextLevelXP()) * 0.05f));
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SPIRIT_HEALER_ACTIVATE));
    msg.Put(s_spiritHealer.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::TalkToSpiritGuide(const WOWGUID& guid) {
    if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST) {
        WOWGUID none = { 0 };
        CGGameUI::SetAreaSpiritHealer(none);
        CGGameUI::SetAreaSpiritHealer(guid);
    }
}

void CGPlayer_C::HideHelm() {
    if (Units::CanEquipItemsInThisForm(this) && this->State().m_appearance->m_characterComponent) {
        this->State().m_appearance->m_characterComponent->RemoveItemBySlot(INVSLOT_HEAD);
    }

    if (!(this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) && Units::IsActivePlayer(this)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SHOWING_HELM));
        msg.Put(static_cast<uint8_t>(0));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    Units::ApplyComponentItemsFromEffects(this);
}

void CGPlayer_C::HideCloak() {
    if (Units::CanEquipItemsInThisForm(this) && this->State().m_appearance->m_characterComponent) {
        this->State().m_appearance->m_characterComponent->RemoveItemBySlot(INVSLOT_BACK);
    }

    if (!(this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) && Units::IsActivePlayer(this)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SHOWING_CLOAK));
        msg.Put(static_cast<uint8_t>(0));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }
}

int32_t CGPlayer_C::OnPetitionRename(CDataStore* msg) {
    WOWGUID guid;
    char name[96];
    msg->Get(guid.m_guid);
    msg->GetString(name, sizeof(name));

    if (!name[0]) {
        return 1;
    }

    Item item = Item::Find(guid);

    if (!item || !Items::IsPetition(item) || !item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id) {
        return 1;
    }

    WOWGUID none = WOWGUID();
    int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
    CGPetition* petition = g_petitionCache.GetRecord(id, none, nullptr, nullptr, false);

    if (petition) {
        SStrCopy(petition->m_title, name, sizeof(petition->m_title));
        FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_SHOW, nullptr);
    }

    return 1;
}

void GuildCharterTurnInCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        player->TurnInGuildCharter();
    }
}

void CGPlayer_C::TurnInGuildCharter() {
    for (uint32_t i = BACKPACK_FIRST; i <= BACKPACK_LAST; i++) {
        WOWGUID guid = WOWGUID{ this->State().m_items.m_bag.GetItemGuid(i) };

        if (!guid) {
            continue;
        }

        Item item = Item::Find(guid);

        if (!item || !Items::IsPetition(item)) {
            continue;
        }

        int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
        CGPetition* petition = g_petitionCache.GetRecord(id, guid, GuildCharterTurnInCallback, nullptr, false);

        if (!petition) {
            return;
        }

        if (!petition->m_staticType) {
            CDataStore msg;
            msg.Put(static_cast<uint32_t>(CMSG_TURN_IN_PETITION));
            msg.Put(item.Guid().m_guid);
            msg.Finalize();
            ClientServices::Send2(&msg);
            return;
        }
    }

    for (uint32_t i = INVSLOT_BAG0; i <= INVSLOT_BAG3; i++) {
        WOWGUID bagGuid = WOWGUID{ this->State().m_items.m_bag.GetItemGuid(i) };
        Item container = Item::Find(bagGuid);

        if (!container) {
            continue;
        }

        for (uint32_t j = 0; j < static_cast<uint32_t>(container.Bag()->m_numSlots); j++) {
            CGBag_C* bag = container.Bag();
            WOWGUID guid = WOWGUID{ bag->GetItemGuid(j) };

            if (!guid) {
                continue;
            }

            Item item = Item::Find(guid);

            if (!item || !Items::IsPetition(item)) {
                continue;
            }

            int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
            CGPetition* petition = g_petitionCache.GetRecord(id, guid, GuildCharterTurnInCallback, nullptr, false);

            if (!petition) {
                return;
            }

            if (!petition->m_staticType) {
                CDataStore msg;
                msg.Put(static_cast<uint32_t>(CMSG_TURN_IN_PETITION));
                msg.Put(item.Guid().m_guid);
                msg.Finalize();
                ClientServices::Send2(&msg);
                return;
            }
        }
    }

    CGGameUI::DisplayError(ERR_NO_GUILD_CHARTER);
}

void ArenaCharterTurnInCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (player && player->TurnInArenaCharter(CGPlayer_C::s_turnInArenaCharter)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_UPDATE, nullptr);
    }
}

int32_t CGPlayer_C::TurnInArenaCharter(int32_t turnIn) {
    BOOL found = 0;
    Item charter;
    uint32_t teamSize = CGPetitionVendorInfo::m_arenaTeamSize;
    uint32_t background = CGPetitionVendorInfo::m_arenaBackgroundColor;
    uint32_t emblemStyle = CGPetitionVendorInfo::m_arenaEmblemStyle;
    uint32_t emblemColor = CGPetitionVendorInfo::m_arenaEmblemColor;
    uint32_t borderStyle = CGPetitionVendorInfo::m_arenaBorderStyle;
    uint32_t borderColor = CGPetitionVendorInfo::m_arenaBorderColor;
    CGPlayer_C::s_turnInArenaCharter = turnIn;

    for (uint32_t i = BACKPACK_FIRST; i <= BACKPACK_LAST && !found; i++) {
        WOWGUID guid = WOWGUID{ this->State().m_items.m_bag.GetItemGuid(i) };

        if (!guid) {
            continue;
        }

        Item item = Item::Find(guid);
        charter = item;

        if (!item || !Items::IsPetition(item)) {
            continue;
        }

        int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
        CGPetition* petition = g_petitionCache.GetRecord(id, guid, ArenaCharterTurnInCallback, nullptr, false);

        if (petition && petition->m_staticType == CGPetition::STATIC_TYPE_ARENA && (!turnIn || petition->m_minSignatures == teamSize - 1)) {
            found = 1;
        }
    }

    for (uint32_t i = INVSLOT_BAG0; i <= INVSLOT_BAG3 && !found; i++) {
        WOWGUID bagGuid = WOWGUID{ this->State().m_items.m_bag.GetItemGuid(i) };
        Item container = Item::Find(bagGuid);

        if (!container) {
            continue;
        }

        for (uint32_t j = 0; j < static_cast<uint32_t>(container.Bag()->m_numSlots); j++) {
            CGBag_C* bag = container.Bag();
            WOWGUID guid = WOWGUID{ bag->GetItemGuid(j) };

            if (!guid) {
                continue;
            }

            Item item = Item::Find(guid);

            if (!item) {
                continue;
            }

            charter = item;

            if (!Items::IsPetition(item)) {
                continue;
            }

            int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
            CGPetition* petition = g_petitionCache.GetRecord(id, guid, ArenaCharterTurnInCallback, nullptr, false);

            if (petition && petition->m_staticType == CGPetition::STATIC_TYPE_ARENA && (!turnIn || petition->m_minSignatures == teamSize - 1)) {
                found = 1;
                break;
            }
        }
    }

    if (!turnIn) {
        return found;
    }

    if (!found) {
        CGGameUI::DisplayError(ERR_NO_ARENA_CHARTER);
        return 0;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_TURN_IN_PETITION));
    msg.Put(charter.Guid().m_guid);
    msg.Put(background);
    msg.Put(emblemStyle);
    msg.Put(emblemColor);
    msg.Put(borderStyle);
    msg.Put(borderColor);
    msg.Finalize();
    ClientServices::Send2(&msg);
    return 1;
}

void CGPlayer_C::HandleOnRightClick(Unit unit, bool autoInteract) {
    if (Units::IsShapeShifted(this)) {
        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(this));

        if (!form || !(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_INTERACT)) {
            if (!Units::CanAutoUnshift(this)) {
                CGGameUI::DisplayError(ERR_CANT_INTERACT_SHAPESHIFTED);
                return;
            }

            Units::CancelShapeshift(this);
        }
    }

    C3Vector unitPosition = unit->GetPosition();
    C3Vector position = this->GetPosition();
    float dx = position.x - unitPosition.x;
    float dy = position.y - unitPosition.y;
    float dz = position.z - unitPosition.z;
    float distanceSq = dz * dz + dy * dy + dx * dx;

    if (autoInteract) {
        float reach = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

        if (reach * reach < distanceSq) {
            WOWGUID guid = unit->m_obj->m_guid;

            if (Units::SetTrackingTarget(this, guid, TRACKTYPE_INTERACT)) {
                return;
            }
        }
    }

    float reach = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    if (reach * reach < distanceSq) {
        if (!autoInteract) {
            CGGameUI::DisplayError(ERR_TOO_FAR_TO_INTERACT);
        }

        return;
    }

    if (unit->m_obj->m_guid == CGGameUI::m_interactTarget) {
        return;
    }

    if (unit->m_questStatus == QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_1) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_UNAVAILABLE_QUEST_GIVERS);
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (unit->m_interactIconType == CGObject_C::INTERACT_ICON_GREEN) {
        CGPlayer_C::EnableTaxiNode(guid);

        if (!Units::UnitCanGossip(unit)) {
            return;
        }
    }

    if (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) {
        CGPlayer_C::TalkToGossip(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
        return;
    }

    if (Units::UnitCanGossip(unit)) {
        CGPlayer_C::TalkToQuestUnit(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
        return;
    }

    uint32_t npcFlags = unit.Fields().unitNpcFlags;

    if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) {
        CGPlayer_C::QueryTaxiNodes(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_VENDOR) {
        CGPlayer_C::ShopFromMerchant(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TRAINER) {
        CGPlayer_C::TalkToTrainer(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_SPIRIT_HEALER) {
        this->TalkToSpiritHealer(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_SPIRIT_GUIDE) {
        this->TalkToSpiritGuide(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_INNKEEPER) {
        this->TalkToBinder(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_BANKER) {
        CGPlayer_C::TalkToBanker(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (Units::IsGuildMaster(unit)) {
        CGPlayer_C::TalkToPetitionVendor(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_PETITIONER) {
        CGPlayer_C::TalkToPetitionVendor(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TABARD_DESIGNER) {
        this->TalkToTabardVendor(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_BATTLEMASTER) {
        CGPlayer_C::TalkToBattleMaster(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_AUCTIONEER) {
        CGPlayer_C::TalkToAuctioneer(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_STABLE_MASTER) {
        CGPlayer_C::TalkToStableMaster(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GUILD_BANKER) {
        CGPlayer_C::TalkToGuildBanker(guid);
        Units::RequestTalkEmote(this, TALKANIM_TALK);
    } else if (Units::IsInPartyOrRaid(unit)) {
        CGPlayer_C::TalkToSpellClick(guid);
    } else if (Units::CanBeSpellClickedByLocalPlayer(unit, this)) {
        CGPlayer_C::TalkToRideVehicle(guid);
    } else if (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_MAILBOX) {
        CGPlayer_C::TalkToMailbox(unit->m_obj->m_guid);
    }
}

void CGPlayer_C::RequestAllItemPurchaseData() {
    for (int32_t i = EQUIPPED_FIRST; i <= EQUIPPED_LAST; i++) {
        if (static_cast<uint32_t>(i) >= static_cast<uint32_t>(this->State().m_items.m_bag.m_numSlots) || !this->State().m_items.m_bag.m_slots[i]) {
            continue;
        }

        Item item = Item::Find(this->State().m_items.m_bag.m_slots[i]);

        if (item && !item.State().m_purchaseData && !item.State().m_purchaseDataPending && Items::GetStats(item) && (Items::GetStats(item)->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_ITEM_PURCHASE_RECORD)) {
            Items::RequestItemPurchaseData(item);
        }
    }

    for (int32_t i = BACKPACK_FIRST; i <= BACKPACK_LAST; i++) {
        if (static_cast<uint32_t>(i) >= static_cast<uint32_t>(this->State().m_items.m_bag.m_numSlots) || !this->State().m_items.m_bag.m_slots[i]) {
            continue;
        }

        Item item = Item::Find(this->State().m_items.m_bag.m_slots[i]);

        if (item && !item.State().m_purchaseData && !item.State().m_purchaseDataPending && Items::GetStats(item) && (Items::GetStats(item)->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_ITEM_PURCHASE_RECORD)) {
            Items::RequestItemPurchaseData(item);
        }
    }

    for (int32_t i = INVSLOT_BAG0; i <= INVSLOT_BAG3; i++) {
        WOWGUID guid = WOWGUID{ this->State().m_items.m_bag.GetItemGuid(i) };
        Item container = Item::Find(guid);

        if (!container) {
            continue;
        }

        for (uint32_t j = 0; j < static_cast<uint32_t>(container.Bag()->m_numSlots); j++) {
            CGBag_C* bag = container.Bag();

            if (j >= static_cast<uint32_t>(bag->m_numSlots) || !bag->m_slots[j]) {
                continue;
            }

            Item item = Item::Find(bag->m_slots[j]);

            if (item && !item.State().m_purchaseData && !item.State().m_purchaseDataPending && Items::GetStats(item) && (Items::GetStats(item)->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_ITEM_PURCHASE_RECORD)) {
                Items::RequestItemPurchaseData(item);
            }
        }
    }
}

int32_t CGPlayer_C::OnListInventory(CDataStore* msg) {
    for (int32_t i = 0; i < MAX_MERCHANT_ITEMS; i++) {
        s_vendorItems[i].m_slot = 0;
    }

    WOWGUID vendor;
    msg->Get(vendor.m_guid);

    uint8_t count;
    msg->Get(count);

    // The list has MAX_MERCHANT_ITEMS places: the items past them stay unread.
    if (count > MAX_MERCHANT_ITEMS) {
        count = MAX_MERCHANT_ITEMS;
    }

    CGPlayer_C::s_lastVendorListReceived = vendor;
    uint8_t error = VENDOR_LIST_RESULT::VENDOR_LIST_RESULT_NOT_READ;

    if (count) {
        for (uint8_t i = 0; i < count; i++) {
            MerchantItem& item = s_vendorItems[i];
            msg->Get(reinterpret_cast<uint32_t&>(item.m_slot));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_itemID));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_displayID));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_maxCount));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_price));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_durability));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_buyCount));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_extendedCostID));
        }
    } else {
        msg->Get(error);

        switch (error) {
            case VENDOR_LIST_RESULT::VENDOR_LIST_EMPTY:
                ConsoleWrite("Vendor has no inventory", DEFAULT_COLOR);
                break;

            case VENDOR_LIST_RESULT::VENDOR_LIST_VENDOR_DISLIKES_PLAYER:
                ConsoleWrite("I don't think he likes you very much", DEFAULT_COLOR);
                break;

            case VENDOR_LIST_RESULT::VENDOR_LIST_TOO_FAR:
                ConsoleWrite("You are too far away", DEFAULT_COLOR);
                break;

            case VENDOR_LIST_RESULT::VENDOR_LIST_VENDOR_DEAD:
                ConsoleWrite("Vendor is dead", DEFAULT_COLOR);
                break;

            case VENDOR_LIST_RESULT::VENDOR_LIST_PLAYER_DEAD:
                ConsoleWrite("You can't shop while dead.", DEFAULT_COLOR);
                break;

            default:
                break;
        }
    }

    if (count || !error) {
        this->RequestAllItemPurchaseData();
        CGMerchantInfo::SetMerchant(vendor, s_vendorItems, count);
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnQuestGiverQuestDetails(CDataStore* msg) {
    WOWGUID npc;
    msg->Get(npc.m_guid);

    WOWGUID inform;
    msg->Get(inform.m_guid);

    uint32_t questId;
    msg->Get(questId);

    char title[512];
    msg->GetString(title, sizeof(title));

    char details[3000];
    msg->GetString(details, sizeof(details));

    char objectives[3000];
    msg->GetString(objectives, sizeof(objectives));

    uint8_t autoLaunched;
    msg->Get(autoLaunched);

    uint32_t flags;
    msg->Get(flags);

    uint32_t suggestedGroupNum;
    msg->Get(suggestedGroupNum);

    uint8_t startCheat;
    msg->Get(startCheat);

    uint32_t numChoices;
    msg->Get(numChoices);

    uint32_t choiceItems[QUEST_REWARD_CHOICE_ITEMS] = { 0 };
    uint32_t choiceDisplays[QUEST_REWARD_CHOICE_ITEMS] = { 0 };
    uint32_t choiceCounts[QUEST_REWARD_CHOICE_ITEMS] = { 0 };

    // Choices past the last place are read and dropped.
    numChoices = msg->clampCount(numChoices, 12);

    ReadQuestItems(msg, numChoices, choiceItems, choiceCounts, choiceDisplays);

    if (numChoices > QUEST_REWARD_CHOICE_ITEMS) {
        numChoices = QUEST_REWARD_CHOICE_ITEMS;
    }

    uint32_t numRewards;
    msg->Get(numRewards);

    uint32_t rewardItems[QUEST_REWARD_ITEMS] = { 0 };
    uint32_t rewardDisplays[QUEST_REWARD_ITEMS] = { 0 };
    uint32_t rewardCounts[QUEST_REWARD_ITEMS] = { 0 };

    numRewards = msg->clampCount(numRewards, 12);

    ReadQuestItems(msg, numRewards, rewardItems, rewardCounts, rewardDisplays);

    if (numRewards > QUEST_REWARD_ITEMS) {
        numRewards = QUEST_REWARD_ITEMS;
    }

    uint32_t money;
    msg->Get(money);

    uint32_t xp;
    msg->Get(xp);

    uint32_t honor;
    msg->Get(honor);

    float honorMultiplier;
    msg->Get(honorMultiplier);

    uint32_t spell;
    msg->Get(spell);

    uint32_t spellCast;
    msg->Get(spellCast);

    uint32_t rewardTitle;
    msg->Get(rewardTitle);

    uint32_t talents;
    msg->Get(talents);

    uint32_t arenaPoints;
    msg->Get(arenaPoints);

    uint32_t factionMask;
    msg->Get(factionMask);

    uint32_t factionIDs[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionIDs[i]);
    }

    uint32_t factionValues[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionValues[i]);
    }

    uint32_t factionOverrides[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionOverrides[i]);
    }

    // A unit queues four emotes: the ones past them are read and dropped.
    uint32_t emoteCount = msg->heldCount<uint32_t>(8);
    std::array<QUESTGIVEREMOTENODE, 4> emoteNodes = {};
    QUESTGIVEREMOTEQUEUE emotes;
    emotes.m_nodes = emoteNodes.data();
    emotes.m_count = emoteCount < emoteNodes.size() ? emoteCount : static_cast<uint32_t>(emoteNodes.size());

    for (uint32_t i = 0; i < emoteCount; i++) {
        QUESTGIVEREMOTENODE node = {};
        node.emoteID = msg->read<decltype(node.emoteID)>();
        msg->Get(node.delay);

        if (i < emoteNodes.size()) {
            emoteNodes[i] = node;
        }
    }

    Unit unit = Unit::Find(npc);

    if (unit) {
        if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
            Units::PlayEmotes(unit, emotes);
        }

        if ((unit->m_obj->m_type & TYPE_PLAYER) && CGQuestInfo::m_npc) {
            CDataStore response;
            response.Put(static_cast<uint32_t>(MSG_QUEST_PUSH_RESULT));
            response.Put(inform ? inform.m_guid : npc.m_guid);
            response.Put(questId);
            response.Put(static_cast<uint8_t>(CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_BUSY));
            response.Finalize();
            ClientServices::Send2(&response);
            return 1;
        }
    }

    CGQuestInfo::SetState(npc, inform, QUEST_OFFER, details, questId, startCheat);
    CGQuestInfo::SetLogDescription(objectives);
    CGQuestInfo::AddReward(title, choiceItems, choiceDisplays, choiceCounts, numChoices, rewardItems, rewardDisplays, rewardCounts, numRewards, money, xp, honor, honorMultiplier, spell, spellCast, autoLaunched, suggestedGroupNum, rewardTitle, talents, arenaPoints, factionMask, factionIDs, factionValues, factionOverrides, flags);
    return 1;
}

void CGPlayer_C::BuyItem(WOWGUID vendor, const MerchantItem* item, uint32_t count, uint8_t unknown5) {
    if (!item) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BUY_ITEM));
    msg.Put(vendor.m_guid);
    msg.Put(static_cast<uint32_t>(item->m_itemID));
    msg.Put(static_cast<uint32_t>(item->m_slot));
    msg.Put(count);
    msg.Put(unknown5);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

BOOL CGPlayer_C::CanUseItem(const ItemStats_C* stats, int32_t& error) {
    error = ERR_MAX_VALUE;

    if (!stats) {
        error = ERR_ITEM_NOT_FOUND;
        return 0;
    }

    CGUnitData* unit = &this->Fields();

    if (static_cast<int32_t>(stats->m_requiredLevel) > static_cast<int32_t>(unit->unitFieldLevel) || !((1 << (unit->classId - 1)) & stats->m_allowableClass) || !((1 << (unit->raceID - 1)) & stats->m_allowableRace)) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    uint8_t itemClass = static_cast<uint8_t>(stats->m_class);

    if (itemClass < ITEM_CLASS::NUM_ITEM_CLASSES && s_playerProficiencies[itemClass] && !(s_playerProficiencies[itemClass] & (1 << stats->m_subClass))) {
        error = ERR_PROFICIENCY_NEEDED;
        return 0;
    }

    if (stats->m_requiredSkill && !(stats->m_flags[0] & (ITEM_STATIC_FLAGS::ITEM_FLAG_IS_PROSPECTABLE | ITEM_STATIC_FLAGS::ITEM_FLAG_IS_MILLABLE))) {
        int32_t index = this->GetSkillIndex(stats->m_requiredSkill);

        if (index < 0 || static_cast<int32_t>(this->GetSkillValue(index)) < static_cast<int32_t>(stats->m_requiredSkillRank)) {
            error = ERR_CANT_USE_ITEM;
            return 0;
        }
    }

    if (stats->m_requiredSpell && !Units::IsSpellKnown(this, stats->m_requiredSpell) && !Units::IsSpellSuperceded(this, stats->m_requiredSpell)) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    if (stats->m_requiredHonorRank && static_cast<int32_t>(this->PlayerData().m_maxPvpRank) < static_cast<int32_t>(stats->m_requiredHonorRank)) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    if (stats->m_requiredCityRank && !this->HasPvpMedal(stats->m_requiredCityRank)) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    if (stats->m_requiredReputationFaction && GetRepListRepValue(stats->m_requiredReputationFaction) < CGReputationInfo::m_reactionThresholds[stats->m_requiredReputationRank]) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnQuestGiverOfferReward(CDataStore* msg) {
    WOWGUID npc;
    msg->Get(npc.m_guid);

    uint32_t questId;
    msg->Get(questId);

    char title[512];
    msg->GetString(title, sizeof(title));

    char text[3000];
    msg->GetString(text, sizeof(text));

    uint8_t autoLaunched;
    msg->Get(autoLaunched);

    uint32_t flags;
    msg->Get(flags);

    uint32_t suggestedGroupNum;
    msg->Get(suggestedGroupNum);

    // A unit queues four emotes: the ones past them are read and dropped.
    uint32_t emoteCount = msg->heldCount<uint32_t>(8);
    std::array<QUESTGIVEREMOTENODE, 4> emoteNodes = {};
    QUESTGIVEREMOTEQUEUE emotes;
    emotes.m_nodes = emoteNodes.data();
    emotes.m_count = emoteCount < emoteNodes.size() ? emoteCount : static_cast<uint32_t>(emoteNodes.size());

    for (uint32_t i = 0; i < emoteCount; i++) {
        QUESTGIVEREMOTENODE node = {};
        msg->Get(node.delay);
        node.emoteID = msg->read<decltype(node.emoteID)>();

        if (i < emoteNodes.size()) {
            emoteNodes[i] = node;
        }
    }

    Unit unit = Unit::Find(npc);

    if (unit) {
        Units::PlayEmotes(unit, emotes);
    }

    uint32_t numChoices;
    msg->Get(numChoices);

    uint32_t choiceItems[QUEST_REWARD_CHOICE_ITEMS] = { 0 };
    uint32_t choiceDisplays[QUEST_REWARD_CHOICE_ITEMS] = { 0 };
    uint32_t choiceCounts[QUEST_REWARD_CHOICE_ITEMS] = { 0 };

    // Choices past the last place are read and dropped.
    numChoices = msg->clampCount(numChoices, 12);

    ReadQuestItems(msg, numChoices, choiceItems, choiceCounts, choiceDisplays);

    if (numChoices > QUEST_REWARD_CHOICE_ITEMS) {
        numChoices = QUEST_REWARD_CHOICE_ITEMS;
    }

    uint32_t numRewards;
    msg->Get(numRewards);

    uint32_t rewardItems[QUEST_REWARD_ITEMS] = { 0 };
    uint32_t rewardDisplays[QUEST_REWARD_ITEMS] = { 0 };
    uint32_t rewardCounts[QUEST_REWARD_ITEMS] = { 0 };

    numRewards = msg->clampCount(numRewards, 12);

    ReadQuestItems(msg, numRewards, rewardItems, rewardCounts, rewardDisplays);

    if (numRewards > QUEST_REWARD_ITEMS) {
        numRewards = QUEST_REWARD_ITEMS;
    }

    uint32_t money;
    msg->Get(money);

    uint32_t xp;
    msg->Get(xp);

    uint32_t honor;
    msg->Get(honor);

    float honorMultiplier;
    msg->Get(honorMultiplier);

    uint32_t unknown;
    msg->Get(unknown);

    uint32_t spell;
    msg->Get(spell);

    uint32_t spellCast;
    msg->Get(spellCast);

    uint32_t rewardTitle;
    msg->Get(rewardTitle);

    uint32_t talents;
    msg->Get(talents);

    uint32_t arenaPoints;
    msg->Get(arenaPoints);

    uint32_t factionMask;
    msg->Get(factionMask);

    uint32_t factionIDs[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionIDs[i]);
    }

    uint32_t factionValues[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionValues[i]);
    }

    uint32_t factionOverrides[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionOverrides[i]);
    }

    WOWGUID none = { 0 };
    CGQuestInfo::SetState(npc, none, QUEST_REWARD, text, questId, 0);
    CGQuestInfo::AddReward(title, choiceItems, choiceDisplays, choiceCounts, numChoices, rewardItems, rewardDisplays, rewardCounts, numRewards, money, xp, honor, honorMultiplier, spell, spellCast, autoLaunched, suggestedGroupNum, rewardTitle, talents, arenaPoints, factionMask, factionIDs, factionValues, factionOverrides, flags);
    return 1;
}

float CGPlayer_C::GetQuestXPMultiplier() {
    float multiplier = 1.0f;

    if (!Units::HasAuraEffect(this, SPELL_AURA_MOD_XP_QUEST_PCT)) {
        return multiplier;
    }

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(this); i++) {
        if (!g_spellDB.GetRecord(Units::GetAura(this, i)->m_spellId, &spell)) {
            continue;
        }

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if (spell.m_effectAura[j] == SPELL_AURA_MOD_XP_QUEST_PCT) {
                multiplier = (spell.m_effectBasePoints[j] + 1) * 0.01f + multiplier;
            }
        }
    }

    return multiplier;
}

static void QuestAcceptCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = { 0 };
    QuestCache* quest = g_questDBCache.GetRecord(id, none, nullptr, nullptr, false);

    if (!quest) {
        return;
    }

    CGGameUI::DisplayError(ERR_QUEST_ACCEPTED_S, quest->m_name);

    if (quest->m_infoId == 1) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_ELITE_QUESTS);
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_GROUPS);
    }

    if (!IsTutorialFlagged(TUTORIAL::TUTORIAL_QUEST_LOG) && ++s_questsAccepted >= 4) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_QUEST_LOG);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_ACCEPTED, "%d", CGQuestLog::GetQuestIndex(quest->m_id));
}

int32_t OnUpdateQuest(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 1;
    }

    if (Units::IsActivePlayer(player)) {
        CGPlayer_C::QueryQuestGiverStatusMultiple();
    }

    CGQuestLog::Update(1);
    uint32_t slot = (offset - 0x28) / sizeof(PlayerQuestLogEntry);
    PlayerQuestLogEntry* entry = slot > MAX_QUESTLOG_QUESTS ? nullptr : &player->PlayerData().playerQuestLog[slot];
    const PlayerQuestLogEntry* old = static_cast<const PlayerQuestLogEntry*>(value);
    uint32_t questId = entry->m_questId;
    WOWGUID none = { 0 };

    if (questId && (questId != old->m_questId || (!(entry->m_state & QUEST_LOG_ENTRY_FAILED) && (old->m_state & QUEST_LOG_ENTRY_FAILED)))) {
        QuestCache* quest = g_questDBCache.GetRecord(questId, none, QuestAcceptCallback, nullptr, false);

        if (quest) {
            CGGameUI::DisplayError(ERR_QUEST_ACCEPTED_S, quest->m_name);

            if (quest->m_infoId == 1) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_ELITE_QUESTS);
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_GROUPS);
            }

            if (!IsTutorialFlagged(TUTORIAL::TUTORIAL_QUEST_LOG) && ++s_questsAccepted >= 4) {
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
            CGPlayer_C::CompleteQuest(self, quest->m_id);
        }
    }

    if (old && old->m_questId && entry->m_questId != old->m_questId) {
        RemoveQuestPointDisplay(old->m_questId);
    }

    return 1;
}

void CGPlayer_C::SetActiveMirrorHandlers() {
    STORM_ASSERT_FATAL(this->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_UNIT, 0x10, 8, CritterUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);

    for (uint32_t i = 0x2C0; i < 0x378; i += 8) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x3F8; i <= 0x4D0; i += 8) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x4D8; i <= 0x508; i += 8) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x570; i <= 0x668; i += 8) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x670; i <= 0x768; i += 8) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 8, InventoryUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x28; i < 0x21C; i += 20) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 20, OnUpdateQuest, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    for (uint32_t i = 0x11B0; i < 0x1214; i += 4) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 4, ReportDailyQuestsRemaining, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xFF8, 4, OnUpdateMoney, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_UNIT, 0x18, 8, CharmChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_UNIT, 0x1D3, 1, OnUpdateShapeshiftForm, nullptr, HANDLER_PRIORITY_NORMAL, 1);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x770, 8, FarsightChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 1);

    for (uint32_t i = 0x778; i < 0x790; i += 8) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 8, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_KNOWN_TITLES_UPDATE)), HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x790, 8, SignalKnownCurrencyTypesUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 1);

    for (uint32_t i = 0x7A6; i < 0xDA6; i += 12) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i - 2, 2, SkillRankChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 2, SkillMaxRankChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i + 4, 2, SkillMaxRankChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i + 2, 2, SignalPlayerSkillStatEventsAndRefresh, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1B, 1, OnUpdateRestState, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xFF4, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_UPDATE_EXHAUSTION)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x798, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_XP_UPDATE)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x79C, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_XP_UPDATE)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xFFC, 0x1C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1018, 0x1C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1034, 0x1C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1050, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10D4, 2, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10E0, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10D8, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1C, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_RANK_CHANGED)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10E7, 1, OnUpdatePlayerAuraVision, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10E4, 2, OnUpdatePlayerOverrideSpellsID, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10E8, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_UPDATE_FACTION)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1150, 0x54, OnArenaTeamsChanged, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x11A4, 4, reinterpret_cast<MIRRORHANDLERFUNC>(OnHonorCurrencyChanged), nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x11A8, 4, reinterpret_cast<MIRRORHANDLERFUNC>(OnArenaCurrencyChanged), nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10EC, 0x64, SignalCombatRatingUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xDEC, 4, SignalCombatRatingUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xDB0, 0x34, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_UNIT, 0x88, 0x38, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);

    for (uint32_t i = 0x1214; i < 0x1224; i += 4) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 4, OnUpdatePlayerRuneRegen, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xDAC, 4, OnUpdatePlayerTrackingMask, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1060, 4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)), HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x105C, 4, SignalCombatRatingUpdate, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1224, 0xC, OnUpdatePlayerNoReagentCost, nullptr, HANDLER_PRIORITY_NORMAL, 0);

    for (uint32_t i = 0x1248; i < 0x1260; i += 4) {
        ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, 4, reinterpret_cast<MIRRORHANDLERFUNC>(OnUpdatePlayerGlyph), nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1260, 4, reinterpret_cast<MIRRORHANDLERFUNC>(OnUpdatePlayerGlyphSlotsEnabled), nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1264, 4, reinterpret_cast<MIRRORHANDLERFUNC>(SignalPetSpellPowerUpdate), nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void CGPlayer_C::UnsetActiveMirrorHandlers() {
    STORM_ASSERT_FATAL(this->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_UNIT, 0x10, CritterUpdate, nullptr);

    for (uint32_t i = 0x2C0; i < 0x378; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x3F8; i <= 0x4D0; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x4D8; i <= 0x508; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x570; i <= 0x668; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x670; i <= 0x768; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, InventoryUpdate, nullptr);
    }

    for (uint32_t i = 0x28; i < 0x21C; i += 20) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, OnUpdateQuest, nullptr);
    }

    for (uint32_t i = 0x11B0; i < 0x1214; i += 4) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, ReportDailyQuestsRemaining, nullptr);
    }

    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xFF8, OnUpdateMoney, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_UNIT, 0x18, CharmChangeHandler, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x770, FarsightChangeHandler, nullptr);

    for (uint32_t i = 0x778; i < 0x790; i += 8) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_KNOWN_TITLES_UPDATE)));
    }

    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x790, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_KNOWN_CURRENCY_TYPES_UPDATE)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_UNIT, 0x1D3, OnUpdateShapeshiftForm, nullptr);

    for (uint32_t i = 0x7A6; i < 0xDA6; i += 12) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i - 2, SkillRankChangeHandler, nullptr);
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, SkillMaxRankChangeHandler, nullptr);
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i + 4, SkillMaxRankChangeHandler, nullptr);
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i + 2, SignalPlayerSkillStatEventsAndRefresh, nullptr);
    }

    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1B, OnUpdateRestState, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xFF4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_UPDATE_EXHAUSTION)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x798, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_XP_UPDATE)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x79C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_XP_UPDATE)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xFFC, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1018, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1034, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1050, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10D4, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10E0, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10D8, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_KILLS_CHANGED)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1C, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_PVP_RANK_CHANGED)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10E7, OnUpdatePlayerAuraVision, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10E4, OnUpdatePlayerOverrideSpellsID, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10E8, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_UPDATE_FACTION)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1150, OnArenaTeamsChanged, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x11A4, reinterpret_cast<MIRRORHANDLERFUNC>(OnHonorCurrencyChanged), nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x11A8, reinterpret_cast<MIRRORHANDLERFUNC>(OnArenaCurrencyChanged), nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x10EC, SignalCombatRatingUpdate, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xDEC, SignalCombatRatingUpdate, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xDB0, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x88, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));

    for (uint32_t i = 0x1214; i < 0x1224; i += 4) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, OnUpdatePlayerRuneRegen, nullptr);
    }

    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0xDAC, OnUpdatePlayerTrackingMask, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1060, OnUpdatePlayerScriptEvent, reinterpret_cast<void*>(static_cast<uintptr_t>(SCRIPT_EVENT_PLAYER_DAMAGE_DONE_MODS)));
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x105C, SignalCombatRatingUpdate, nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1224, OnUpdatePlayerNoReagentCost, nullptr);

    for (uint32_t i = 0x1248; i < 0x1260; i += 4) {
        ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, i, reinterpret_cast<MIRRORHANDLERFUNC>(OnUpdatePlayerGlyph), nullptr);
    }

    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1260, reinterpret_cast<MIRRORHANDLERFUNC>(OnUpdatePlayerGlyphSlotsEnabled), nullptr);
    ClntObjMgrUnsetObjMirrorHandler(this->m_obj->m_guid, ID_PLAYER, 0x1264, reinterpret_cast<MIRRORHANDLERFUNC>(SignalPetSpellPowerUpdate), nullptr);
}

struct QuestCompleteRewards {
    int32_t m_xp;
    int32_t m_money;
    int32_t m_honor;
    int32_t m_talents;
    int32_t m_arenaPoints;
};

static void CrossedInebriationThresholdItemCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    int32_t threshold = static_cast<int32_t>(reinterpret_cast<intptr_t>(param));
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    char token[32];
    char buffer[3000];
    WOWGUID none = WOWGUID();
    ItemStats_C* stats;

    if (id && (stats = g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false)) != nullptr) {
        if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
            SStrPrintf(token, sizeof(token), "DRUNK_MESSAGE_ITEM_OTHER%d", threshold + 1);
            const char* link = CGTooltip::GetItemHyperlinkString(id, stats->m_quality, 0, 0, 0);
            SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat(token, -1, GENDER_NOT_APPLICABLE), Units::GetUnitName(player, nullptr, 1), link);
            CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
            return;
        }

        SStrPrintf(token, sizeof(token), "DRUNK_MESSAGE_ITEM_SELF%d", threshold + 1);
        const char* link = CGTooltip::GetItemHyperlinkString(id, stats->m_quality, 0, 0, 0);
        SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat(token, -1, GENDER_NOT_APPLICABLE), link);
    } else {
        if (Units::IsActivePlayer(player)) {
            SStrPrintf(token, sizeof(token), "DRUNK_MESSAGE_SELF%d", threshold + 1);
        } else {
            SStrPrintf(token, sizeof(token), "DRUNK_MESSAGE_OTHER%d", threshold + 1);
        }

        SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat(token, -1, GENDER_NOT_APPLICABLE), Units::GetUnitName(player, nullptr, 1));
    }

    CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
}

int32_t Packet_SMSG_CROSSED_INEBRIATION_THRESHOLD(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    uint32_t threshold;
    uint32_t itemId;
    msg->Get(guid.m_guid);
    msg->Get(threshold);
    msg->Get(itemId);

    if (!itemId) {
        CrossedInebriationThresholdItemCallback(0, guid, reinterpret_cast<void*>(static_cast<intptr_t>(threshold)), true);
        return 1;
    }

    if (g_itemDBCache.GetRecord(itemId, guid, &CrossedInebriationThresholdItemCallback, reinterpret_cast<void*>(static_cast<intptr_t>(threshold)), false)) {
        CrossedInebriationThresholdItemCallback(itemId, guid, reinterpret_cast<void*>(static_cast<intptr_t>(threshold)), true);
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnQuestGiverQuestList(CDataStore* msg) {
    WOWGUID npc;
    msg->Get(npc.m_guid);

    char greeting[2048];
    msg->GetString(greeting, sizeof(greeting));

    QUESTGIVEREMOTENODE emote;
    msg->Get(emote.delay);
    emote.emoteID = msg->read<decltype(emote.emoteID)>();

    uint8_t count;
    msg->Get(count);

    s_questListNpc = npc;
    memset(s_questListIds, 0, sizeof(s_questListIds));
    memset(s_questListStatus, 0, sizeof(s_questListStatus));
    memset(s_questListLevels, 0, sizeof(s_questListLevels));
    memset(s_questListFlags, 0, sizeof(s_questListFlags));
    memset(s_questListRepeatable, 0, sizeof(s_questListRepeatable));
    CGQuestInfo::SetState(npc, WOWGUID(), QUEST_GREETING, greeting, 0, 0);

    char titles[QUESTGIVER_MAX_QUEST_COUNT][512];

    // The list has 32 places: what the packet holds past them stays unread.
    if (count > QUESTGIVER_MAX_QUEST_COUNT) {
        count = QUESTGIVER_MAX_QUEST_COUNT;
    }

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(s_questListIds[i]);
        msg->Get(s_questListStatus[i]);
        msg->Get(s_questListLevels[i]);
        msg->Get(s_questListFlags[i]);

        uint8_t repeatable = 0;
        msg->Get(repeatable);
        s_questListRepeatable[i] = repeatable;

        msg->GetString(titles[i], sizeof(titles[i]));

        uint32_t status = s_questListStatus[i];

        if (IsActiveQuestListType(status)) {
            CGQuestInfo::AddQuestInProgress(s_questListIds[i], titles[i], s_questListLevels[i], s_questListFlags[i], s_questListRepeatable[i]);
        } else {
            CGQuestInfo::AddQuest(s_questListIds[i], titles[i], s_questListLevels[i], s_questListFlags[i], status == QUEST_LIST_TYPE_TURN_IN, s_questListRepeatable[i]);
        }
    }

    Unit unit = Unit::Find(npc);

    if (unit) {
        Units::SetEmoteQueue(unit, &emote, 1);
    }

    CGQuestInfo::EndQuestList();
    return 1;
}

int32_t __stdcall CGPlayer_C::OnQuestGiverRequestItems(CDataStore* msg) {
    WOWGUID npc;
    msg->Get(npc.m_guid);

    uint32_t questId;
    msg->Get(questId);

    char title[512];
    msg->GetString(title, sizeof(title));

    char text[3000];
    msg->GetString(text, sizeof(text));

    QUESTGIVEREMOTENODE node;
    msg->Get(node.delay);
    node.emoteID = msg->read<decltype(node.emoteID)>();

    uint32_t autoLaunched;
    msg->Get(autoLaunched);

    uint32_t flags;
    msg->Get(flags);

    uint32_t suggestedGroupNum;
    msg->Get(suggestedGroupNum);

    uint32_t requiredMoney;
    msg->Get(requiredMoney);

    uint32_t numItems;
    msg->Get(numItems);

    uint32_t itemIds[MAX_REQUIRED_ITEMS] = { 0 };
    uint32_t itemCounts[MAX_REQUIRED_ITEMS] = { 0 };
    uint32_t itemDisplays[MAX_REQUIRED_ITEMS] = { 0 };
    // Items past the last place are read and dropped.
    numItems = msg->clampCount(numItems, 12);

    ReadQuestItems(msg, numItems, itemIds, itemCounts, itemDisplays);

    if (numItems > MAX_REQUIRED_ITEMS) {
        numItems = MAX_REQUIRED_ITEMS;
    }

    uint32_t completable0;
    msg->Get(completable0);

    uint32_t completable1;
    msg->Get(completable1);

    uint32_t completable2;
    msg->Get(completable2);

    uint32_t completable3;
    msg->Get(completable3);

    CGQuestInfo::SetState(npc, WOWGUID(), QUEST_ACCEPTED, text, questId, 0);
    BOOL canComplete = completable0 && completable1 && completable2 && completable3;
    CGQuestInfo::AddItemRequest(title, itemIds, itemCounts, itemDisplays, numItems, requiredMoney, canComplete, autoLaunched, suggestedGroupNum, flags);

    Unit unit = Unit::Find(npc);

    if (unit) {
        Units::SetEmoteQueue(unit, &node, 1);
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnQuestGiverQuestInvalid(CDataStore* msg) {
    uint32_t reason;
    msg->Get(reason);

    switch (reason) {
        case CGPlayer_C::QUEST_INVALID_REASON::LOW_LEVEL:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_LOW_LEVEL);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::WRONG_RACE:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_WRONG_RACE);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::ALREADY_DONE:
            CGGameUI::DisplayError(ERR_QUEST_ALREADY_DONE);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::ONLY_ONE_TIMED:
            CGGameUI::DisplayError(ERR_QUEST_ONLY_ONE_TIMED);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::UNKNOWN_13:
        case CGPlayer_C::QUEST_INVALID_REASON::UNKNOWN_18:
            CGGameUI::DisplayError(ERR_QUEST_ALREADY_ON);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::EXPANSION:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_EXPANSION);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::MISSING_ITEMS:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_MISSING_ITEMS);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::NOT_ENOUGH_MONEY:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_NOT_ENOUGH_MONEY);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::TOO_MANY_DAILY_QUESTS:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_TOO_MANY_DAILY_QUESTS_I, 25);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::CAIS:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_CAIS);
            break;

        case CGPlayer_C::QUEST_INVALID_REASON::ALREADY_DONE_DAILY:
            CGGameUI::DisplayError(ERR_QUEST_ALREADY_DONE_DAILY);
            break;

        default:
            CGGameUI::DisplayError(ERR_QUEST_NEED_PREREQS);
            break;
    }

    CGQuestInfo::QuestGiverFinished(0, 0, 0);
    return 1;
}

static void QuestRewardItemCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = { 0 };
    ItemStats_C* stats = g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false);

    if (!stats) {
        return;
    }

    const char* link = CGTooltip::GetItemHyperlinkString(id, stats->m_quality, 0, 0, 0);
    int32_t count = static_cast<int32_t>(reinterpret_cast<intptr_t>(param));

    if (count <= 1) {
        CGGameUI::DisplayError(ERR_QUEST_REWARD_ITEM_S, link);
    } else {
        CGGameUI::DisplayError(ERR_QUEST_REWARD_ITEM_MULT_IS, count, link);
    }
}

static void QuestFailedCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = { 0 };
    QuestCache* quest = g_questDBCache.GetRecord(id, none, nullptr, nullptr, false);

    if (!quest) {
        return;
    }

    switch (s_questFailedReason) {
        case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_4:
        case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_16:
        case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_50:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_BAG_FULL_S, quest->m_name);
            CGGameUI::DisplayError(ERR_INV_FULL);
            break;

        case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UI_MAX_COUNT:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_MAX_COUNT_S, quest->m_name);
            break;

        case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UI_TOO_MANY_DAILY_QUESTS:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_TOO_MANY_DAILY_QUESTS_I, 25);
            break;

        default:
            if (!CGQuestLog::IsQuestExpiredByID(id)) {
                CGGameUI::DisplayError(ERR_QUEST_FAILED_S, quest->m_name);
            }

            break;
    }
}

int32_t __stdcall CGPlayer_C::OnQuestGiverQuestFailed(CDataStore* msg) {
    uint32_t questId;
    msg->Get(questId);
    msg->Get(s_questFailedReason);

    QuestCache* quest = g_questDBCache.GetRecord(questId, CGQuestInfo::m_npc, QuestFailedCallback, nullptr, false);

    if (quest) {
        switch (s_questFailedReason) {
            case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_4:
            case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_16:
            case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_50:
                CGGameUI::DisplayError(ERR_QUEST_FAILED_BAG_FULL_S, quest->m_name);
                CGGameUI::DisplayError(ERR_INV_FULL);
                break;

            case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UI_MAX_COUNT:
                CGGameUI::DisplayError(ERR_QUEST_FAILED_MAX_COUNT_S, quest->m_name);
                break;

            case CGPlayer_C::QUEST_FAILED_REASON::QF_REASON_UI_TOO_MANY_DAILY_QUESTS:
                CGGameUI::DisplayError(ERR_QUEST_FAILED_TOO_MANY_DAILY_QUESTS_I, 25);
                break;

            default:
                if (!CGQuestLog::IsQuestExpiredByID(questId)) {
                    CGGameUI::DisplayError(ERR_QUEST_FAILED_S, quest->m_name);
                }

                break;
        }
    }

    CGQuestInfo::QuestGiverFinished(0, questId, 0);
    return 1;
}

static void QuestCompleteCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    QuestCompleteRewards* rewards = static_cast<QuestCompleteRewards*>(param);

    if (!success) {
        delete rewards;
        return;
    }

    WOWGUID none = { 0 };
    QuestCache* quest = g_questDBCache.GetRecord(id, none, nullptr, nullptr, false);

    STORM_ASSERT_FATAL(quest);

    CGGameUI::DisplayError(ERR_QUEST_COMPLETE_S, quest->m_name);
    SI2::PlaySoundKit("igQuestListComplete", nullptr, nullptr, nullptr);

    if (rewards->m_xp) {
        CGGameUI::DisplayError(ERR_QUEST_REWARD_EXP_I, rewards->m_xp);
    }

    if (rewards->m_money > 0) {
        char money[1024];
        GetCurrencyText(rewards->m_money, money, sizeof(money), ", ");
        CGGameUI::DisplayError(ERR_QUEST_REWARD_MONEY_S, money);
    }

    char text[3000];

    if (rewards->m_honor > 0) {
        rewards->m_honor = static_cast<int32_t>(static_cast<uint32_t>(rewards->m_honor) / 10 + 0.5);
        const char* format = FrameScript_GetFormat("COMBATLOG_HONORAWARD", -1, GENDER_NOT_APPLICABLE);

        if (format && *format) {
            SStrPrintf(text, sizeof(text), format, rewards->m_honor);
            CGChat::AddChatMessage(text, CHAT_MSG_COMBAT_HONOR_GAIN, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }

        SendToCombatText(COMBAT_TEXT_TYPE::COMBAT_TEXT_HONOR_GAINED, rewards->m_honor);
    }

    if (rewards->m_talents > 0) {
        const char* format = FrameScript_GetFormat("LEVEL_UP_CHAR_POINTS", -1, GENDER_NOT_APPLICABLE);

        if (format && *format) {
            SStrPrintf(text, sizeof(text), format, rewards->m_talents);
            CGChat::AddChatMessage(text, CHAT_MSG_MONEY, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }
    }

    if (rewards->m_arenaPoints > 0) {
        const char* format = FrameScript_GetFormat("COMBATLOG_ARENAPOINTSAWARD", -1, GENDER_NOT_APPLICABLE);

        if (format && *format) {
            SStrPrintf(text, sizeof(text), format, rewards->m_arenaPoints);
            CGChat::AddChatMessage(text, CHAT_MSG_ARENA_POINTS, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }

        SendToCombatText(COMBAT_TEXT_TYPE::COMBAT_TEXT_ARENA_POINTS_GAINED, rewards->m_arenaPoints);
    }

    WOWGUID player = ClntObjMgrGetActivePlayer();

    for (uint32_t i = 0; i < QUEST_REWARD_ITEMS; i++) {
        int32_t itemId = static_cast<int32_t>(quest->m_rewardItem[i]);
        void* count = reinterpret_cast<void*>(static_cast<uintptr_t>(quest->m_rewardItemCount[i]));

        if (itemId > 0 && g_itemDBCache.GetRecord(itemId, player, QuestRewardItemCallback, count, false)) {
            QuestRewardItemCallback(itemId, player, count, true);
        }
    }

    int32_t chosen = CGQuestInfo::m_lastChosenItem;

    if (chosen) {
        if (g_itemDBCache.GetRecord(chosen, player, QuestRewardItemCallback, nullptr, false)) {
            WOWGUID none2 = { 0 };
            ItemStats_C* stats = g_itemDBCache.GetRecord(chosen, none2, nullptr, nullptr, false);

            if (stats) {
                CGGameUI::DisplayError(ERR_QUEST_REWARD_ITEM_S, CGTooltip::GetItemHyperlinkString(chosen, stats->m_quality, 0, 0, 0));
            }
        }

        CGQuestInfo::m_lastChosenItem = 0;
    }

    CGQuestInfo::QuestGiverFinished(quest->m_nextQuestId != 0, id, 0);
    delete rewards;
}

int32_t __stdcall CGPlayer_C::OnQuestGiverQuestComplete(CDataStore* msg) {
    QuestCompleteRewards* rewards = new (__FILE__, __LINE__) QuestCompleteRewards;

    uint32_t questId;
    msg->Get(questId);
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_xp));
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_money));
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_honor));
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_talents));
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_arenaPoints));

    WOWGUID none = { 0 };

    if (g_questDBCache.GetRecord(questId, none, QuestCompleteCallback, rewards, false)) {
        QuestCompleteCallback(questId, none, rewards, true);
    }

    return 1;
}

int32_t CGPlayer_C::GetCharacterPoints(int32_t index) const {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return this->PlayerData().m_playerCharacterPoints[index];
}

void CGPlayer_C::CastRandomCritter() {
    uint32_t count = this->State().m_knowledge.m_companionSpells.m_count;

    if (count) {
        Spell_C::CastSpell(this->State().m_knowledge.m_companionSpells.m_data[rand() % count], nullptr, WOWGUID{ 0 }, false);
    }
}

int32_t ClientPlaySpellVisualHandler(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit && Units::IsHostileCritter(unit)) {
        const SpellRec* spell = static_cast<const SpellRec*>(param);

        if (!spell) {
            SErrDisplayAppFatalMessage("", "", 0);
        }

        const SpellVisualRec* visual = GetSpellVisual(spell);

        if (visual) {
            SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_targetImpactKit);

            if (kit) {
                PlaySpellVisuaKitData data(spell, kit, SPELL_VISUAL_KIT_TARGET_IMPACT);
                unit->PlaySpellVisualKit(data);
            }
        }
    }

    return 1;
}

void EnumVisibleForAuraEffect(const SpellRec* spell, int32_t display, int32_t flags) {
    s_visibleAuraEffectDisplay = display;
    s_visibleAuraEffectFlags = display ? flags : 0;
    ClntObjMgrEnumVisibleObjects(ClientPlaySpellVisualHandler, const_cast<SpellRec*>(spell));
}

void CGPlayer_C::UpdateXRayVision(const SpellRec* spell) {
    ClntObjMgrEnumVisibleObjects(CGPlayer_C::XRayVisionEffectProc, const_cast<SpellRec*>(spell));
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
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        uint8_t changed = *static_cast<const uint8_t*>(value) ^ player->PlayerData().m_auraVision;

        if (changed & AURA_VISION_FLAG_INVISIBILITY_DETECT) {
            CGWorldFrame::UpdateScreenEffect();
        }

        ClntObjMgrEnumVisibleObjects(AuraVisionUpdateHandler, &changed);
    }

    return 1;
}

void CGPlayer_C::DelKnownSpell(int32_t spellId, BOOL silent) {
    if (spellId > g_spellDB.GetMaxID()) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", spellId);
        return;
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    bool notify = silent == 0;

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL) {
        SkillLineAbilityRec* ability = SpellTableLookupAbility(this->Fields().raceID, this->Fields().classId, spellId);
        SkillLineRec* skillLine = ability ? g_skillLineDB.GetRecord(ability->m_skillLine) : nullptr;

        if (skillLine) {
            HASHKEY_NONE key;
            TRADESKILLLINE* line = this->State().m_knowledge.m_tradeSkillLines.Ptr(skillLine->m_ID, key);

            if (line) {
                for (uint32_t i = line->spells.m_count; i; ) {
                    i--;

                    if (line->spells.m_data[i] == spellId) {
                        uint32_t last = line->spells.m_count - 1;

                        if (i < last) {
                            memcpy(&line->spells.m_data[i], &line->spells.m_data[i + 1], sizeof(int32_t) * (last - i));
                        }

                        line->spells.SetCount(last);
                        CGTradeSkillInfo::RefreshList(1);
                        break;
                    }
                }
            }
        }
    } else {
        if (spell.m_effect[0] == SPELL_EFFECT_TITAN_GRIP) {
            this->RemoveEquipBypassSkill(spellId);
        }

        if (notify && !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_DISPLAY_SPELLBOOK_AURA_ICON_COMBAT_LOG)) {
            if (*spell.m_nameSubtext_lang) {
                char text[512];
                SStrPrintf(text, sizeof(text), "%s (%s)", spell.m_name_lang, spell.m_nameSubtext_lang);
                CGGameUI::DisplayError(ERR_SPELL_UNLEARNED_S, text);
            } else {
                CGGameUI::DisplayError(ERR_SPELL_UNLEARNED_S, spell.m_name_lang);
            }
        }
    }

    CGSpellBook::DelKnownSpell(spellId, 0);
    CGActionBar::RemoveMacro(spellId);

    if (!silent) {
        CGClassTrainer::RefreshList();
    }

    if (spellId == s_dualWieldSpell) {
        s_dualWieldSpell = 0;
    }

    if (spellId == CGGameUI::GetCursorSpell()) {
        CGGameUI::DropCursorSpell();
    }
}

void CGPlayer_C::RemoveEquipBypassSkill(int32_t spellId) {
    bool found = false;

    for (uint32_t i = 0; i < this->State().m_knowledge.m_equipBypassSkills.m_count; i++) {
        if (this->State().m_knowledge.m_equipBypassSkills.m_data[i] == spellId) {
            found = true;
        } else if (!found) {
            continue;
        }

        uint32_t count = this->State().m_knowledge.m_equipBypassSkills.m_count;

        if (i) {
            if (i < count - 1) {
                this->State().m_knowledge.m_equipBypassSkills.m_data[i - 1] = this->State().m_knowledge.m_equipBypassSkills.m_data[i];
            }

            if (i == this->State().m_knowledge.m_equipBypassSkills.m_count - 1) {
                this->State().m_knowledge.m_equipBypassSkills.SetCount(i);
            }
        } else if (count == 1) {
            this->State().m_knowledge.m_equipBypassSkills.m_count = 0;
        }
    }
}

static void ReadInspectItems(CDataStore* msg) {
    if (!s_inspectData) {
        return;
    }

    memset(s_inspectData->m_items, 0, sizeof(s_inspectData->m_items));
    uint32_t mask = 0;
    msg->Get(mask);

    for (uint32_t i = EQUIPPED_FIRST; i <= EQUIPPED_LAST; i++, mask >>= 1) {
        if (!(mask & 1)) {
            continue;
        }

        InspectItem* item = &s_inspectData->m_items[i];
        int32_t itemId = 0;
        msg->Get(reinterpret_cast<uint32_t&>(itemId));

        if (itemId < 0) {
            item->m_flags |= InspectItem::FLAGS::USABLE;
            itemId = -itemId;
        }

        item->m_itemId = itemId;
        uint16_t enchantMask = 0;
        msg->Get(enchantMask);
        // The mask has 16 bits and an item fewer places: the enchants past them are read and dropped.
        for (uint32_t bits = enchantMask, place = 0; bits; bits >>= 1, place++) {
            if (bits & 1) {
                uint16_t enchantId = 0;
                msg->Get(enchantId);

                if (place < std::size(item->m_enchants)) {
                    item->m_enchants[place] = enchantId;
                }
            }
        }

        uint16_t randomPropertiesId = 0;
        msg->Get(randomPropertiesId);
        item->m_randomPropertiesId = randomPropertiesId;
        SmartGUID creator;
        *msg >> creator;
        item->m_creator = creator;
        uint32_t seed = 0;
        msg->Get(seed);
        item->m_propertySeed = seed;
    }
}

int32_t Packet_SMSG_INSPECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;

    if (guid == CGCharacterInfo::m_inspectTarget) {
        ReadInspectItems(msg);
    } else {
        msg->m_read = msg->m_size;
    }

    return 1;
}

int32_t Packet_SMSG_INSPECT_TALENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;

    if (guid == CGCharacterInfo::m_inspectTarget) {
        CGTalentInfo_Inspect::UpdateTalentData(msg);
        FrameScript_SignalEvent(SCRIPT_EVENT_INSPECT_TALENT_READY, nullptr);

        if (!s_inspectData) {
            s_inspectData = static_cast<InspectData*>(SMemAlloc(sizeof(InspectData), __FILE__, __LINE__, 0));
        }

        s_inspectData->m_guid = guid;
        ReadInspectItems(msg);
    }

    return 1;
}

void CGPlayer_C::ExitAutoCombatMode() {
    Spell_C_SetAutoRangedCombatSpell(0);
    EventUnregister(EVENT_ID_IDLE, CGPlayer_C::AutoCombatModeEventHandler);
    this->State().m_combatMode.m_combatModeFlags &= ~COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_MASK;
    CGGameUI::UpdateCombatMode();
}

void CGPlayer_C::MeleeModeLeave() {
    if (Units::IsActivePlayer(this) && (Units::IsInMelee(this) || this->State().m_fight.m_combat.m_attackSent)) {
        Units::StopAttack(this);
        Spell_C_CancelMeleeSpells();
    }
}

static BOOL IsCastAnimation(uint32_t anim) {
    switch (anim) {
        case ANIM_ATTACK_BOW:
        case ANIM_ATTACK_RIFLE:
        case ANIM_LOAD_BOW:
        case ANIM_LOAD_RIFLE:
        case ANIM_ATTACK_THROWN:
        case ANIM_READY_THROWN:
        case ANIM_HOLD_BOW:
        case ANIM_HOLD_RIFLE:
        case ANIM_HOLD_THROWN:
        case ANIM_LOAD_THROWN:
            return 1;

        default:
            return 0;
    }
}

void CGPlayer_C::ToggleSheathe() {
    int32_t casting = 0;

    if (this->Fields().unitChannelSpell || (this->State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING)) {
        casting = 1;
    }

    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !Units::IsLocalClientControlled(this)) {
        return;
    }

    if (Units::IsMounted(this)) {
        return;
    }

    if ((this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) || this->Fields().unitFieldHealth <= 0) {
        return;
    }

    if (this->State().m_fight.m_combat.m_attacking || casting || this->State().m_spells.m_castSpellId) {
        return;
    }

    if (IsCastAnimation(Units::GetCurrentTorsoAnimId(this)) || (Units::GetClientStandState(this) != UNIT_STANDING)) {
        return;
    }

    CM2Model* model = this->m_worldModel;

    if (model) {
        if (!model->IsLoaded(0, 0)) {
            return;
        }

        BOOL hasSheathe = model->HasSequence(ANIM_HIP_SHEATH);
        BOOL hasUnsheathe = model->HasSequence(ANIM_SHEATH);

        if (!hasSheathe || !hasUnsheathe || !model->HasBone(KEY_BONE_SHOULDER_R) || !model->HasBone(KEY_BONE_SHOULDER_L)) {
            return;
        }

        if (model->GetBoneSequenceId(KEY_BONE_SHOULDER_R) == ANIM_HIP_SHEATH || model->GetBoneSequenceId(KEY_BONE_SHOULDER_L) == ANIM_HIP_SHEATH || model->GetBoneSequenceId(KEY_BONE_SHOULDER_R) == ANIM_SHEATH || model->GetBoneSequenceId(KEY_BONE_SHOULDER_L) == ANIM_SHEATH) {
            return;
        }
    }

    const CGUnitVirtualItem* mainHand = Units::GetVirtualItem(this, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
    const CGUnitVirtualItem* offHand = Units::GetVirtualItem(this, VIRTUAL_MONSTER_SLOT_OFFHAND, false);
    const CGUnitVirtualItem* ranged = Units::GetVirtualItem(this, VIRTUAL_MONSTER_SLOT_RANGED, false);
    ChrClassesRec* playerClass = g_chrClassesDB.GetRecord(this->Fields().classId);

    if (!playerClass || (playerClass->m_flags & ChrClassesRec::CLASS_FLAGS::HAS_RELIC_SLOT)) {
        ranged = nullptr;
    }

    switch (this->State().m_appearance->m_sheatheState) {
        case WEAPONMODE_SHEATHEDMODE:
            if (mainHand || offHand) {
                Units::SetSheatheState(this, WEAPONMODE_NORMALMODE, FALSE, FALSE);
            } else if (ranged) {
                Units::SetSheatheState(this, WEAPONMODE_RANGEDMODE, FALSE, FALSE);
            }

            if (Units::IsInMelee(this)) {
                this->SetCombatMode();
            }

            break;

        case WEAPONMODE_NORMALMODE:
            if (ranged) {
                Units::SetSheatheState(this, WEAPONMODE_RANGEDMODE, FALSE, FALSE);
            } else {
                Units::SetSheatheState(this, WEAPONMODE_SHEATHEDMODE, FALSE, FALSE);
            }

            break;

        case WEAPONMODE_RANGEDMODE:
            Units::SetSheatheState(this, WEAPONMODE_SHEATHEDMODE, FALSE, FALSE);
            break;
    }
}

void CGPlayer_C::MeleeModeEnter(const WOWGUID& target) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_ATTACK)) {
        return;
    }

    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer() || (this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PACIFIED)) {
        return;
    }

    if (!CGGameUI::m_hasControl || (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DISABLE_ATTACKS)) {
        return;
    }

    Unit unit = Unit::Find(target);

    if (!unit) {
        return;
    }

    if (!Units::CanAttackNow(this, unit)) {
        if (Units::IsInMelee(this)) {
            this->SetCombatMode();
        }

        return;
    }

    int16_t overrideId = static_cast<int16_t>(this->PlayerData().m_overrideSpellsID);
    OverrideSpellDataRec* overrideRec;

    if (overrideId && (overrideRec = g_overrideSpellDataDB.GetRecord(overrideId)) && !(overrideRec->m_flags & OVERRIDE_SPELL_DATA_FLAG_ALLOW_ATTACKS)) {
        return;
    }

    if (Units::IsVehiclePassengerSeated(this)) {
        WOWGUID transport;
        transport.m_guid = this->GetTransportGUID();
        Unit vehicle = Unit::Find(transport);
        VehicleSeatRec* seat;

        if (!vehicle || !(seat = Units::GetVehicleSeatRec(vehicle, this->State().m_movement->m_transportSeat)) || !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_ATTACK)) {
            return;
        }
    }

    Spell_C_CancelRangedSpells();

    if ((this->Fields().standState != UNIT_STANDING)) {
        this->ChangeStandState(UNIT_STANDING);
    }

    CGGameUI::Target(unit->m_obj->m_guid);
    WOWGUID self = this->m_obj->m_guid;

    if (Spell_C_IsCastingInterruptedByCombat(self) && !this->State().m_fight.m_combat.m_attacking) {
        return;
    }

    if (this->State().m_fight.m_stopAttackSent || (!this->State().m_fight.m_combat.m_attacking && !this->State().m_fight.m_combat.m_attackSent)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_ATTACK_SWING));
        msg.Put(unit->m_obj->m_guid.m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
        this->State().m_fight.m_combat.SetAttackSent(unit->m_obj->m_guid);
    }

    Units::SetSheatheState(this, WEAPONMODE_NORMALMODE, TRUE, FALSE);
    Spell_C_SetAutoRangedCombatSpell(0);
    Units::SpellInterrupted(this, this->State().m_spells.m_castCount, this->State().m_spells.m_castSpellId);
    Spell_C_CancelAutoRepeat(true);
    Spell_C_ClearLastAutoRangedCombatError();
    // WoWFix335 melee-swing-right-click: original ends with UpdateBaseAnimation(0x40, -1)
}

int32_t CGPlayer_C::AutoCombatModeEventHandler(const void* data, void* param) {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 1;
    }

    Unit target = Unit::Find(CGGameUI::m_lockedTarget);

    if (!target) {
        return 1;
    }

    if (!s_cvAutoRangedCombat->m_intValue || !CGSpellBook::m_autoRangedSpell) {
        Spell_C_SetAutoRangedCombatSpell(0);
        return 1;
    }

    if (Units::IsInMeleeRange(player, target)) {
        if (!Units::IsInMelee(player)) {
            WOWGUID guid = target->m_obj->m_guid;
            player->MeleeModeEnter(guid);
        }

        player->State().m_combatMode.m_combatModeFlags &= ~COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_RANGED;
        return 1;
    }

    if (Spell_C_GetAutoRepeatingSpell()) {
        return 1;
    }

    if (!Units::CanAttackNow(player, target)) {
        player->SetCombatMode();
        return 1;
    }

    if (player->State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_EXIT_WHEN_NOT_REPEATING) {
        player->ExitAutoCombatMode();
        return 1;
    }

    C3Vector toTarget = target->GetPosition() - player->GetPosition();
    float minRange;
    float maxRange;
    Spell_C::GetSpellRange(player, CGSpellBook::m_autoRangedSpell, &minRange, &maxRange, target.Object());
    float distanceSq = toTarget.y * toTarget.y + toTarget.z * toTarget.z + toTarget.x * toTarget.x;

    if (minRange * minRange < distanceSq || !Units::IsInMelee(player)) {
        if (Units::IsInMelee(player)) {
            player->MeleeModeLeave();
        }

        if (!Spell_C_GetAutoRangedCombatSpell()) {
            Spell_C_SetAutoRangedCombatSpell(CGSpellBook::m_autoRangedSpell);
            player->State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_RANGED;
        }

        C3Vector direction = player->State().m_movement->GetDirection();

        if (direction.y * toTarget.y + direction.z * toTarget.z + direction.x * toTarget.x > 0.0f && !(player->State().m_movement->m_flags & (MOVEMENTFLAG_MOVE_MASK | MOVEMENTFLAG_TURN_MASK)) && maxRange * maxRange > distanceSq && Spell_C::CastSpell(CGSpellBook::m_autoRangedSpell, nullptr, target->m_obj->m_guid, false)) {
            Spell_C_ClearLastAutoRangedCombatError();
        }
    }

    return 1;
}

void CGPlayer_C::OnLevelChange() {
    if (Units::IsActivePlayer(this)) {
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

static PlayerLootItem s_lootItems[NUM_LOOT_SLOTS];

int32_t CGPlayer_C::GetLootItem(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_itemId;
}

int32_t CGPlayer_C::GetLootItemDisplayId(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_displayId;
}

int32_t CGPlayer_C::GetLootItemCount(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_count;
}

int32_t CGPlayer_C::GetLootItemRandomSuffix(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_randomSuffix;
}

int32_t CGPlayer_C::GetLootItemRandomPropertyId(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_randomPropertyId;
}

int32_t CGPlayer_C::GetLootItemSlotType(uint32_t slot) {
    STORM_ASSERT_FATAL(slot < NUM_LOOT_SLOTS);

    return s_lootItems[slot].m_slotType;
}

void CGPlayer_C::ClearLootItemSlotType(WOWGUID lootObject, uint32_t slot) {
    // The slot comes from a packet: one the loot window does not have is left alone.
    if (slot >= NUM_LOOT_SLOTS) {
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (player && player->State().m_looting.m_lootTarget == lootObject) {
        s_lootItems[slot].m_slotType = LOOT_SLOT_TYPE_ALLOW_LOOT;
    }
}

int32_t __stdcall CGPlayer_C::OnLootMoneyNotify(CDataStore* msg) {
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

void CGPlayer_C::ClearLootingObject() {
    this->State().m_looting.m_lootTarget = WOWGUID();
    Units::UpdateBaseAnimation(this, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
}

int32_t CGPlayer_C::OnLootResponse(uint32_t eventTime, CDataStore* msg) {
    WOWGUID guid;
    uint8_t lootAcquire;
    msg->Get(guid.m_guid);
    msg->Get(lootAcquire);

    if (!this->State().m_looting.m_lootTarget || this->State().m_looting.m_lootTarget != guid) {
        if (this->State().m_looting.m_lootTarget || (lootAcquire != LOOT_ACQUIRE_UNKNOWN_2 && lootAcquire != LOOT_ACQUIRE_FISHING && lootAcquire != LOOT_ACQUIRE_UNKNOWN_4 && lootAcquire != LOOT_ACQUIRE_UNKNOWN_6 && lootAcquire != LOOT_ACQUIRE_UNKNOWN_7 && lootAcquire != LOOT_ACQUIRE_UNKNOWN_8)) {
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

            this->ClearLootingObject();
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

        this->State().m_looting.m_lootTarget = guid;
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

        if (this->State().m_movement->m_flags & (MOVEMENTFLAG_MOTION_MASK | MOVEMENTFLAG_ASCEND_DESCEND_MASK)) {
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

    this->ClearLootingObject();
    CGGameUI::UnlockItem(guid);
    Units::UpdateBaseAnimation(this, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    return 1;
}

int32_t CGPlayer_C::OnLootRemoved(CDataStore* msg) {
    uint8_t slot;
    msg->Get(slot);

    if (slot >= NUM_LOOT_SLOTS) {
        return 1;
    }

    if (ClntObjMgrObjectPtr(this->State().m_looting.m_lootTarget, TYPE_OBJECT, __FILE__, __LINE__)) {
        memset(&s_lootItems[slot], 0, sizeof(s_lootItems[slot]));
        CGGameUI::ClearLootSlot(slot);
    }

    return 1;
}

int32_t CGPlayer_C::OnLootSlotChanged(CDataStore* msg) {
    WOWGUID guid;
    uint8_t slot;
    msg->Get(guid.m_guid);
    msg->Get(slot);

    if (slot >= NUM_LOOT_SLOTS || !ClntObjMgrObjectPtr(this->State().m_looting.m_lootTarget, TYPE_OBJECT, __FILE__, __LINE__) || this->State().m_looting.m_lootTarget != guid) {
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

int32_t CGPlayer_C::OnLootReleaseResponse(CDataStore* msg) {
    WOWGUID guid;
    uint8_t released;
    msg->Get(guid.m_guid);
    msg->Get(released);

    if (released && guid == this->State().m_looting.m_lootTarget) {
        this->ClearLootingObject();
        CGGameUI::CloseLoot(false, false, false);
    }

    return 1;
}

void CGPlayer_C::LootCorpse(Corpse corpse, bool autoInteract) {
    if (!this->CanLoot(corpse.Object()) || !corpse.Fields().IsLootable() || (this->State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK)) {
        return;
    }

    if (autoInteract) {
        C3Vector corpsePosition = corpse.Object()->GetPosition();
        C3Vector position = this->GetPosition();
        float dz = position.z - corpsePosition.z;
        float dy = position.y - corpsePosition.y;
        float dx = position.x - corpsePosition.x;

        if (dx * dx + (dy * dy + dz * dz) > 25.0f) {
            WOWGUID guid = corpse.Guid();

            if (Units::SetTrackingTarget(this, guid, TRACKTYPE_LOOT)) {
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
    this->State().m_looting.m_lootTarget = corpse.Guid();
    Units::PlayBaseAnimation(this, ANIM_LOOT, ANIM_PLAY_FLAGS::PLAY_NONE);
}

void CGPlayer_C::LootUnit(Unit unit, bool autoInteract) {
    if (!this->CanLoot(unit.Object()) || !Units::CanBeLooted(unit, FrameTime::s_curTimeMs)) {
        return;
    }

    if (autoInteract) {
        float range = Units::GetMeleeRange(this, unit);
        C3Vector unitPosition = unit->GetPosition();
        C3Vector position = this->GetPosition();
        float dz = position.z - unitPosition.z;
        float dy = position.y - unitPosition.y;
        float dx = position.x - unitPosition.x;

        if (range * range < dx * dx + (dy * dy + dz * dz)) {
            WOWGUID guid = unit->m_obj->m_guid;

            if (Units::SetTrackingTarget(this, guid, TRACKTYPE_LOOT)) {
                return;
            }
        }
    }

    if (this->State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK) {
        return;
    }

    if (Units::IsMounted(this) && !Units::MountedCombatAllowed(this)) {
        if (!Units::CanAutoDismount(this)) {
            CGGameUI::DisplayError(ERR_NOT_WHILE_MOUNTED);
            return;
        }

        Units::Dismount(this);
    }

    if (Units::HasVehicleTransport(this)) {
        Units::CheckVehicleExitOnCast(this);
    }

    CGGameUI::CloseLoot(true, false, false);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_LOOT_UNIT));
    msg.Put(unit->m_obj->m_guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
    this->State().m_looting.m_lootTarget = unit->m_obj->m_guid;
    Units::PlayBaseAnimation(this, ANIM_LOOT, ANIM_PLAY_FLAGS::PLAY_NONE);
}

static int32_t InteractUpdateProc(WOWGUID guid, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(param);
    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return 1;
    }

    uint32_t type = object->m_obj->m_type;

    if (type != (TYPE_UNIT | TYPE_OBJECT) && type != (TYPE_GAMEOBJECT | TYPE_OBJECT)) {
        return 1;
    }

    if (type & TYPE_GAMEOBJECT) {
        if (Units::CanInteract(player, GameObject::From(object))) {
            return 1;
        }
    } else {
        if (player->CanInteract(Unit::From(object))) {
            if (Unit::From(object).Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) {
                player->UpdateTaxiStatus(Unit::From(object));
            }

            return 1;
        }
    }

    object->m_questStatus = QUEST_GIVER_STATUS::QUEST_GIVER_NONE;
    object->m_interactIconType = CGObject_C::INTERACT_ICON_NONE;
    object->RemoveInteractIcon();
    return 1;
}

void SendQuestGiverStatusMultipleQuery() {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        ClntObjMgrEnumVisibleObjects(InteractUpdateProc, player);
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_STATUS_MULTIPLE_QUERY));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

uint16_t CGPlayer_C::GetSkillLineID(int32_t index) const {
    if (Units::IsActivePlayer(this)) {
        return this->PlayerData().m_playerSkillInfo[index].m_skillId;
    }

    return 0;
}

int32_t SkillRankChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    uint32_t newRank = *static_cast<const uint16_t*>(value);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));
    uint32_t index = (offset - offsetof(CGPlayerLocalData, m_playerSkillInfo[0].m_rank)) / sizeof(PlayerSkillInfo);

    STORM_ASSERT_FATAL(index < NUM_PLAYER_SKILLS);

    if (player && player->GetSkillValue(index) != newRank) {
        SignalPlayerSkillStatEvents();
        uint32_t oldRank = player->GetSkillValue(index);
        ConsolePrintf("Skill %d increased from %d to %d", player->GetSkillLineID(index), newRank, oldRank);
        PlayerSignalSkillStatChanges();
        SkillLineRec* skillLine = g_skillLineDB.GetRecord(player->GetSkillLineID(index));
        const SkillRaceClassInfoRec* info = SpellTableLookupInfo(player->Fields().raceID, player->Fields().classId, player->GetSkillLineID(index));

        if (skillLine) {
            if (info && !(info->m_flags & (SKILL_RACE_CLASS_FLAG_HIDDEN | SKILL_RACE_CLASS_FLAG_SINGLE_RANK))) {
                if (!newRank) {
                    CGGameUI::DisplayError(ERR_SKILL_GAINED_S, skillLine->m_displayName_lang);
                } else if (static_cast<int32_t>(player->GetSkillValue(index)) > 0) {
                    CGGameUI::DisplayError(ERR_SKILL_UP_SI, skillLine->m_displayName_lang, player->GetSkillValue(index));
                }
            }

            if (skillLine->m_categoryID == SKILL_LINE_CATEGORY_SECONDARY_SKILLS || skillLine->m_categoryID == SKILL_LINE_CATEGORY_PROFESSIONS) {
                CGPlayer_C::QueryQuestGiverStatusMultiple();
            }
        }
    }

    CGClassTrainer::RefreshList();
    CGTradeSkillInfo::RefreshList(0);
    CGMerchantInfo::RefreshList();
    return 1;
}

bool CGPlayer_C::GetPackAndSlot(Item item, uint8_t* bag, uint8_t* slot) {
    WOWGUID container = item.Fields().m_itemFieldContained;

    if (container == this->m_obj->m_guid) {
        *bag = INVENTORY_BAG_PLAYER;
        *slot = this->FindSlotIndex(item.Guid());
        return *slot != INVENTORY_SLOT_INVALID;
    }

    *bag = this->FindSlotIndex(container);

    if (*bag == INVENTORY_SLOT_INVALID) {
        return false;
    }

    Item object = Item::FindBag(container);

    if (!object) {
        return false;
    }

    int32_t index = object.Bag()->FindItemSlot(item.Guid());

    if (index < 0) {
        return false;
    }

    *slot = static_cast<uint8_t>(index);
    return true;
}

void CGPlayer_C::OpenLootItem(Item item) {
    uint8_t bag;
    uint8_t slot;

    if (!this->GetPackAndSlot(item, &bag, &slot)) {
        return;
    }

    CGGameUI::CloseLoot(true, false, false);
    this->State().m_looting.m_autoLoot = CGGameUI::IsAutoLooting() != 0;

    if (this->State().m_looting.m_autoLoot && this->State().m_looting.m_lootTarget) {
        CGLootInfo::DoAutoLoot(0);
    }

    this->State().m_looting.m_lootTarget = item.Guid();
    CGGameUI::LockItem(item.Guid());
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_OPEN_ITEM));
    msg.Put(bag);
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

static const UIErrors s_mountResultErrors[] = { ERR_MOUNT_INVALIDMOUNTEE, ERR_MOUNT_TOOFARAWAY, ERR_MOUNT_ALREADYMOUNTED, ERR_MOUNT_NOTMOUNTABLE, ERR_MOUNT_NOTYOURPET, ERR_MOUNT_OTHER, ERR_MOUNT_LOOTING, ERR_MOUNT_RACECANTMOUNT, ERR_MOUNT_SHAPESHIFTED, ERR_MOUNT_FORCEDDISMOUNT, ERR_MAX_VALUE };

static const UIErrors s_dismountResultErrors[] = { ERR_DISMOUNT_NOPET, ERR_DISMOUNT_NOTMOUNTED, ERR_DISMOUNT_NOTYOURPET, ERR_MAX_VALUE };

// SMSG_REPORT_PVP_AFK_RESULT results the client acts on; names inferred from the
// PVP_REPORT_AFK_SYSTEM_ENABLED/DISABLED text each one prints.
enum PVP_REPORT_AFK_RESULT : uint8_t {
    PVP_REPORT_AFK_SYSTEM_ENABLED = 5,
    PVP_REPORT_AFK_SYSTEM_DISABLED = 6,
};

static const UIErrors s_buyBankSlotErrors[] = { ERR_BANKSLOT_FAILED_TOO_MANY, ERR_BANKSLOT_INSUFFICIENT_FUNDS, ERR_BANKSLOT_NOTBANKER };

static void __stdcall DisplayMountResult(uint32_t result) {
    if (result < 11) {
        CGGameUI::DisplayError(s_mountResultErrors[result]);
    }
}

static void __stdcall DisplayDismountResult(uint32_t result) {
    if (result < 4) {
        CGGameUI::DisplayError(s_dismountResultErrors[result]);
    }
}

static void RandomRollNameQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    uint32_t* roll = static_cast<uint32_t*>(param);

    if (!roll) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    if (success) {
        WOWGUID requester = WOWGUID();
        NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, requester, nullptr, nullptr, false);

        if (name) {
            char text[3000];
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("RANDOM_ROLL_RESULT", -1, GENDER_NOT_APPLICABLE), name->m_name, roll[2], roll[0], roll[1]);
            CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }
    }

    operator delete(roll);
}

int32_t Packet_Group_9(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT_FATAL(msg);

    switch (msgId) {
        case SMSG_FORCEACTIONSHOW: {
            uint32_t unknown1;
            uint32_t unknown2;
            msg->Get(unknown1);
            msg->Get(unknown2);
            return 1;
        }

        case SMSG_PETGODMODE: {
            uint8_t enabled = 0;
            msg->Get(enabled);
            ConsoleWrite(enabled ? "Pet Godmode enabled" : "Pet Godmode disabled", DEFAULT_COLOR);
            return 1;
        }

        case SMSG_GOD_MODE: {
            uint8_t enabled = 0;
            msg->Get(enabled);
            ConsoleWrite(enabled ? "Godmode enabled" : "Godmode disabled", DEFAULT_COLOR);
            return 1;
        }

        case SMSG_TRIGGER_CINEMATIC: {
            uint32_t cinematic;
            msg->Get(cinematic);

            if (ClientServices::Connection()->m_inGame) {
                CGGameUI::StartCinematic(cinematic);
            } else {
                s_pendingMovie = cinematic;
            }

            return 1;
        }

        case SMSG_INVENTORY_CHANGE_FAILURE: {
            uint8_t result = BAG_OK;
            msg->Get(result);

            if (!result) {
                return 1;
            }

            UIErrors error = static_cast<UIErrors>(GetDisplayErrorByInventoryError(result));
            WOWGUID item;
            WOWGUID item2;
            uint8_t bag;
            msg->Get(item.m_guid);
            msg->Get(item2.m_guid);
            msg->Get(bag);
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            switch (result) {
                case BAG_CANT_EQUIP_LEVEL_I:
                case BAG_PURCHASE_LEVEL_TOO_LOW: {
                    uint32_t requiredLevel = 0;
                    msg->Get(requiredLevel);
                    CGGameUI::DisplayError(error, requiredLevel);
                    break;
                }

                case BAG_WRONG_BAG_TYPE_2: {
                    CGPlayer_C* activePlayer = ClntObjMgrGetActivePlayerObj();

                    if (!activePlayer || !activePlayer->ReportBagItemSubtypeMismatch(bag)) {
                        CGGameUI::DisplayError(error);
                    }

                    break;
                }

                case BAG_AUTOEQUIP_BIND_CONFIRM: {
                    uint64_t srcContainer = 0;
                    uint32_t srcSlot = 0;
                    uint64_t dstContainer = 0;
                    msg->Get(srcContainer);
                    msg->Get(srcSlot);
                    msg->Get(dstContainer);

                    if (player) {
                        CGPlayer_C::ServerBindConfirm(item, srcContainer, srcSlot, dstContainer, bag);
                    }

                    break;
                }

                case BAG_ITEM_MAX_LIMIT_CATEGORY_COUNT_EXCEEDED_IS:
                case BAG_ITEM_MAX_LIMIT_CATEGORY_SOCKETED_EXCEEDED_IS:
                case BAG_ITEM_MAX_LIMIT_CATEGORY_EQUIPPED_EXCEEDED_IS: {
                    uint32_t category = 0;
                    msg->Get(category);
                    ItemLimitCategoryRec* rec = g_itemLimitCategoryDB.GetRecord(category);

                    // A category the client does not know has no text to show.
                    if (rec) {
                        CGGameUI::DisplayError(error, rec->m_quantity, rec->m_name);
                    }

                    break;
                }

                default:
                    CGGameUI::DisplayError(error);
                    break;
            }

            if (item) {
                if (player) {
                    if (item == player->State().m_looting.m_lootTarget) {
                        CGGameUI::CloseLoot(true, false, false);
                        Units::UpdateBaseAnimation(player, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                    }

                    Spell_C_CancelSpellByCaster(item);
                }

                CGGameUI::UnlockItem(item);
            }

            if (item2) {
                CGGameUI::UnlockItem(item2);
            }

            if (CGLootInfo::m_lootObj && player && player->State().m_looting.m_autoLoot) {
                FrameScript_SignalEvent(SCRIPT_EVENT_LOOT_OPENED, "%d", 1);
            }

            return 1;
        }

        case SMSG_OPEN_CONTAINER: {
            WOWGUID guid;
            msg->Get(guid.m_guid);
            CGContainerInfo::OpenContainer(guid);
            return 1;
        }

        case SMSG_INSTANCE_LOCK_WARNING_QUERY: {
            uint32_t lockTime = 0;
            msg->Get(lockTime);
            uint32_t completedMask = 0;
            msg->Get(completedMask);
            uint8_t extending = 0;
            msg->Get(extending);
            CGGameUI::SetInstanceLockTime(lockTime, completedMask, extending);
            return 1;
        }

        case SMSG_BIND_POINT_UPDATE:
            CGPlayer_C::SaveBindPoint(msg);
            return 1;

        case SMSG_BINDZONEREPLY: {
            uint32_t unknown1;
            uint32_t unknown2;
            msg->Get(unknown1);
            msg->Get(unknown2);
            return 1;
        }

        case SMSG_PLAYER_BOUND: {
            WOWGUID binder;
            uint32_t areaId;
            msg->Get(binder.m_guid);
            msg->Get(areaId);
            s_lastBinderGuid = binder;
            SI2::PlaySoundKit(SOUND_ENTRY_ID_DEATHBIND, nullptr, nullptr, nullptr, 0, nullptr, 1, 0);
            AreaTableRec* area = g_areaTableDB.GetRecord(areaId);

            if (area) {
                CGGameUI::DisplayError(ERR_DEATHBIND_SUCCESS_S, area->m_AreaName_lang);
            }

            return 1;
        }

        case SMSG_ITEM_PUSH_RESULT: {
            WOWGUID guid;
            uint32_t received;
            uint32_t created;
            uint32_t showInChat;
            uint8_t bag;
            uint32_t slot;
            uint32_t itemId;
            uint32_t suffixFactor;
            uint32_t randomPropertyId;
            uint32_t count;
            uint32_t totalCount;
            msg->Get(guid.m_guid);
            msg->Get(received);
            msg->Get(created);
            msg->Get(showInChat);
            msg->Get(bag);
            msg->Get(slot);
            msg->Get(itemId);
            msg->Get(suffixFactor);
            msg->Get(randomPropertyId);
            msg->Get(count);
            msg->Get(totalCount);
            OnItemPushResult(guid, bag, slot, itemId, suffixFactor, randomPropertyId, received, created, showInChat, count);
            CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

            if (player) {
                player->CheckForQuestItemLoot(itemId, count, totalCount);
            }

            return 1;
        }

        case SMSG_MOUNT_RESULT:
            if (ClntObjMgrGetActivePlayerObj()) {
                uint32_t result = 0;
                msg->Get(result);
                DisplayMountResult(result);
            }

            return 1;

        case SMSG_DISMOUNT_RESULT:
            if (ClntObjMgrGetActivePlayerObj()) {
                uint32_t result = 0;
                msg->Get(result);
                DisplayDismountResult(result);
            }

            return 1;

        case SMSG_PET_NAME_INVALID: {
            uint32_t error;
            msg->Get(error);
            CGGameUI::DisplayNameError(static_cast<VALIDATE_NAME_RESULT>(error));
            char name[80];
            msg->GetString(name, sizeof(name));
            uint8_t declined;
            msg->Get(declined);

            if (declined) {
                char declensions[NUM_DECLENSIONS][96];

                for (uint32_t i = 0; i < NUM_DECLENSIONS; i++) {
                    msg->GetString(declensions[i], sizeof(declensions[i]));
                }

                FrameScript_SignalEvent(SCRIPT_EVENT_PET_FORCE_NAME_DECLENSION, "%s%s%s%s%s%s", name, declensions[0], declensions[1], declensions[2], declensions[3], declensions[4]);
            }

            return 1;
        }

        case SMSG_SHOW_TAXI_NODES:
            if (ClntObjMgrGetActivePlayerObj()) {
                CGPlayer_C::ShowTaxiNodes(msg);
            }

            return 1;

        case SMSG_TAXI_NODE_STATUS:
            if (ClntObjMgrGetActivePlayerObj()) {
                CGPlayer_C::OnTaxiNodeStatus(msg);
            }

            return 1;

        case SMSG_ACTIVATE_TAXI_REPLY:
            if (ClntObjMgrGetActivePlayerObj()) {
                uint32_t reply = 0;
                msg->Get(reply);
                CGPlayer_C::HandleActivateTaxiReply(reply);
            }

            return 1;

        case SMSG_NEW_TAXI_PATH:
            CGGameUI::DisplayError(ERR_NEWTAXIPATH);
            CGGossipInfo::SetGossip(WOWGUID());
            return 1;

        case SMSG_PLAYERBINDERROR:
            CGGameUI::DisplayError(ERR_DEATHBINDALREADYBOUND);
            return 1;

        case SMSG_SHOW_BANK: {
            WOWGUID banker;
            msg->Get(banker.m_guid);
            CGBankInfo::SetBanker(banker);
            return 1;
        }

        case SMSG_BUY_BANK_SLOT_RESULT: {
            uint32_t result;
            msg->Get(result);

            if (result < 3) {
                CGGameUI::DisplayError(s_buyBankSlotErrors[result]);
            }

            return 1;
        }

        case SMSG_FISH_NOT_HOOKED:
            CGGameUI::DisplayError(ERR_FISH_NOT_HOOKED);
            return 1;

        case SMSG_FISH_ESCAPED:
            CGGameUI::DisplayError(ERR_FISH_ESCAPED);
            return 1;

        case SMSG_LEVEL_UP_INFO: {
            uint32_t level;
            uint32_t health;
            uint32_t power[NUM_POWER_TYPES];
            uint32_t stats[5];
            msg->Get(level);
            msg->Get(health);

            for (uint32_t i = 0; i < NUM_POWER_TYPES; i++) {
                msg->Get(power[i]);
            }

            for (uint32_t i = 0; i < 5; i++) {
                msg->Get(stats[i]);
            }

            if (!ClntObjMgrGetActivePlayerObj()) {
                return 1;
            }

            int32_t talentPoints = level >= 10;

            if (level >= 2) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_LEVEL_UP);
            }

            if (level >= 4) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_SKILLS);
            }

            if (level >= 6) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_CHATTING);
            }

            if (level >= 7) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_FRIENDS);
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_PROFESSIONS);
            }

            if (level >= 8) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_JUMPING);
            }

            if (level >= 10) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_TALENTS);
            }

            if (level >= 12) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_GROUPS);
            }

            if (level >= 15) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_DUNGEON_FINDER);
            }

            FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_LEVEL_UP, "%d%d%d%d%d%d%d%d%d", level, health, power[0], talentPoints, stats[0], stats[1], stats[2], stats[3], stats[4]);
            return 1;
        }

        case MSG_MINIMAP_PING: {
            WOWGUID guid;
            C2Vector position(0.0f, 0.0f);
            msg->Get(guid.m_guid);
            msg->Get(position.x);
            msg->Get(position.y);
            CGMinimapFrame::SetPingPosition(guid, position);
            return 1;
        }

        case SMSG_EXPLORATION_EXPERIENCE: {
            uint32_t areaId;
            int32_t experience;
            msg->Get(areaId);
            msg->Get(reinterpret_cast<uint32_t&>(experience));
            AreaTableRec* area = g_areaTableDB.GetRecord(areaId);

            if (!area) {
                return 1;
            }

            CGGameUI::DisplayError(ERR_ZONE_EXPLORED, area->m_AreaName_lang);
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (experience > 0) {
                if (!player) {
                    return 1;
                }

                if (!(player->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_NO_XP_GAIN)) {
                    CGGameUI::DisplayError(ERR_ZONE_EXPLORED_XP, area->m_AreaName_lang, experience);
                }
            }

            if (!player) {
                return 1;
            }

            ChrRacesRec* race = g_chrRacesDB.GetRecord(player->Fields().raceID);

            if (race && race->m_explorationSoundID) {
                SI2::PlaySoundKit(race->m_explorationSoundID, nullptr, nullptr, nullptr, 0, nullptr, 1, 0);
            }

            return 1;
        }

        case MSG_RANDOM_ROLL: {
            uint32_t* roll = static_cast<uint32_t*>(SMemAlloc(3 * sizeof(uint32_t), __FILE__, __LINE__, 0));
            msg->Get(roll[0]);
            msg->Get(roll[1]);
            msg->Get(roll[2]);
            WOWGUID guid;
            msg->Get(guid.m_guid);

            if (!FriendList::s_friendList || !FriendList::s_friendList->IsIgnored(guid, true)) {
                NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, guid, RandomRollNameQueryCallback, roll, false);

                if (!name) {
                    return 1;
                }

                char text[3000];
                SStrPrintf(text, sizeof(text), FrameScript_GetFormat("RANDOM_ROLL_RESULT", -1, GENDER_NOT_APPLICABLE), name->m_name, roll[2], roll[0], roll[1]);
                CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
            }

            operator delete(roll);
            return 1;
        }

        case SMSG_CLEAR_FAR_SIGHT_IMMEDIATE: {
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (player) {
                player->ClearFarSight();
            }

            return 1;
        }

        case SMSG_CHAT_WRONG_FACTION:
            CGGameUI::DisplayError(ERR_CHAT_WRONG_FACTION);
            return 1;

        case SMSG_GM_TICKET_GET_SYSTEM_STATUS: {
            uint32_t status;
            msg->Get(status);
            FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_GM_STATUS, "%d", status);
            return 1;
        }

        case SMSG_SPIRIT_HEALER_CONFIRM: {
            WOWGUID guid;
            msg->Get(guid.m_guid);
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (player) {
                player->TalkToSpiritHealer(guid);
            }

            return 1;
        }

        case MSG_QUEST_PUSH_RESULT: {
            WOWGUID guid;
            uint8_t result;
            msg->Get(guid.m_guid);
            msg->Get(result);
            WOWGUID requester = WOWGUID();
            NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, requester, nullptr, nullptr, false);

            if (!name) {
                return 1;
            }

            switch (result) {
                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_SUCCESS:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_SUCCESS_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_INVALID:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_INVALID_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_ACCEPTED:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_ACCEPTED_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_DECLINED:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_DECLINED_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_BUSY:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_BUSY_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_LOG_FULL:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_LOG_FULL_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_ON_QUEST:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_ONQUEST_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_ALREADY_DONE:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_ALREADY_DONE_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_NOT_DAILY:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_NOT_DAILY_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_TIMER_EXPIRED:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_TIMER_EXPIRED_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_NOT_IN_PARTY:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_NOT_IN_PARTY_S, name->m_name);
                    break;

                case CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_DIFFERENT_SERVER_DAILY:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_DIFFERENT_SERVER_DAILY_S, name->m_name);
                    break;
            }

            return 1;
        }

        case SMSG_RAID_GROUP_ONLY: {
            uint32_t bootTime;
            uint32_t reason = 0;
            msg->Get(bootTime);
            msg->Get(reason);

            if (!bootTime) {
                switch (reason) {
                    case CGPlayer_C::RAID_GROUP_ONLY_REASON::RG_REASON_UI_LOW_LEVEL:
                        CGGameUI::DisplayError(ERR_RAID_GROUP_LOWLEVEL);
                        break;

                    case CGPlayer_C::RAID_GROUP_ONLY_REASON::RG_REASON_UI_RAID_GROUP_ONLY:
                        CGGameUI::DisplayError(ERR_RAID_GROUP_ONLY);
                        break;

                    case CGPlayer_C::RAID_GROUP_ONLY_REASON::RG_REASON_UI_GROUP_FULL:
                        CGGameUI::DisplayError(ERR_RAID_GROUP_FULL);
                        break;

                    case CGPlayer_C::RAID_GROUP_ONLY_REASON::RG_REASON_UI_REQUIREMENTS_UNMATCH:
                        CGGameUI::DisplayError(ERR_RAID_GROUP_REQUIREMENTS_UNMATCH);
                        break;
                }
            }

            CGGameUI::SetInstanceBootTime(bootTime);
            return 1;
        }

        case SMSG_CHAT_NOT_IN_PARTY: {
            uint32_t type;
            msg->Get(type);

            if (type == CHAT_MSG_PARTY || type == CHAT_MSG_PARTY_LEADER) {
                CGGameUI::DisplayError(ERR_NOT_IN_GROUP);
            } else if (type == CHAT_MSG_RAID || type == CHAT_MSG_RAID_LEADER || type == CHAT_MSG_RAID_WARNING) {
                CGGameUI::DisplayError(ERR_NOT_IN_RAID);
            }

            return 1;
        }

        case SMSG_CHAT_PLAYER_NOTFOUND: {
            char name[305];
            msg->GetString(name, sizeof(name));
            CGGameUI::DisplayError(ERR_CHAT_PLAYER_NOT_FOUND_S, name);
            CGAutoCompleteName::RemoveFlagsByName(name, AUTOCOMPLETE_FLAG_ONLINE, true, false);
            return 1;
        }

        case MSG_TALENT_WIPE_CONFIRM: {
            WOWGUID guid;
            uint32_t cost;
            msg->Get(guid.m_guid);
            msg->Get(cost);

            if (guid) {
                CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

                if (player) {
                    player->TalkToTalentMaster(guid, cost);
                }
            } else {
                CGGameUI::DisplayError(ERR_TALENT_WIPE_ERROR);
            }

            return 1;
        }

        case SMSG_BINDER_CONFIRM: {
            WOWGUID guid;
            msg->Get(guid.m_guid);
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (player) {
                player->TalkToBinder(guid);
            }

            return 1;
        }

        case SMSG_CHAT_RESTRICTED: {
            CHAT_RESTRICTION_TYPE type;
            msg->Get(reinterpret_cast<uint8_t&>(type));

            switch (type) {
                case CHAT_RESTRICTION_RESTRICTED:
                    CGGameUI::DisplayError(ERR_CHAT_RESTRICTED);
                    break;

                case CHAT_RESTRICTION_THROTTLED:
                    CGGameUI::DisplayError(ERR_CHAT_THROTTLED);
                    break;

                case CHAT_RESTRICTION_SQUELCHED:
                    CGGameUI::DisplayError(ERR_USER_SQUELCHED);
                    break;

                case CHAT_RESTRICTION_YELL_RESTRICTED:
                    CGGameUI::DisplayError(ERR_YELL_RESTRICTED);
                    break;
            }

            return 1;
        }

        case SMSG_CHAT_PLAYER_AMBIGUOUS: {
            char name[305];
            msg->GetString(name, sizeof(name));
            CGGameUI::DisplayError(ERR_CHAT_PLAYER_AMBIGUOUS_S, name);
            return 1;
        }

        case SMSG_DEATH_RELEASE_LOC: {
            int32_t mapId;
            C3Vector position(0.0f, 0.0f, 0.0f);
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
            msg->Get(reinterpret_cast<uint32_t&>(mapId));
            msg->Get(position.x);
            msg->Get(position.y);
            msg->Get(position.z);

            if (!player || (player->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
                position = C3Vector(0.0f, 0.0f, 0.0f);
                CGGameUI::SetDeathReleaseLocation(-1, position);
            } else {
                CGGameUI::SetDeathReleaseLocation(mapId, position);
            }

            return 1;
        }

        case SMSG_FORCED_DEATH_UPDATE: {
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            // Without a character there is nothing to update: the packet is dropped.
            if (!player) {
                return 1;
            }

            player->UpdateRepopTimer();
            CGGameUI::UpdateActivePlayer();
            return 1;
        }

        case SMSG_COMPLAINT_RESULT: {
            uint8_t result;
            uint8_t reason;
            msg->Get(result);
            msg->Get(reason);

            if (result == 1) {
                CGChat::m_complaintsSystemStatus = 0;
            }

            if (reason == 12) {
                CGCalendar::CalendarError("COMPLAINT_ADDED", 0);
                return 1;
            }

            CGChat::AddChatMessage(FrameScript_GetText("COMPLAINT_ADDED", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
            return 1;
        }

        case SMSG_FEATURE_SYSTEM_STATUS: {
            uint8_t status;
            msg->Get(status);
            CGChat::m_complaintsSystemStatus = status;
            msg->Get(status);
            return 1;
        }

        case SMSG_REPORT_PVP_AFK_RESULT: {
            uint8_t result;
            uint8_t unknown1;
            uint8_t unknown2;
            WOWGUID guid;
            msg->Get(result);
            msg->Get(unknown1);
            msg->Get(unknown2);
            msg->Get(guid.m_guid);
            const char* text;

            if (result == PVP_REPORT_AFK_SYSTEM_ENABLED) {
                if (g_enablePVPNotifyAFKCVar->m_intValue) {
                    return 1;
                }

                g_enablePVPNotifyAFKCVar->Set(1, true, false, false, true);
                text = FrameScript_GetText("PVP_REPORT_AFK_SYSTEM_ENABLED", -1, GENDER_NOT_APPLICABLE);
            } else {
                if (result != PVP_REPORT_AFK_SYSTEM_DISABLED || !g_enablePVPNotifyAFKCVar->m_intValue) {
                    return 1;
                }

                g_enablePVPNotifyAFKCVar->Set(0, true, false, false, true);
                text = FrameScript_GetText("PVP_REPORT_AFK_SYSTEM_DISABLED", -1, GENDER_NOT_APPLICABLE);
            }

            CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
            return 1;
        }

        case SMSG_CONVERT_RUNE: {
            uint8_t rune;
            uint8_t type;
            msg->Get(rune);
            msg->Get(type);
            CGRuneInfo::ConvertRune(rune, type);
            return 1;
        }

        case SMSG_RESYNC_RUNES:
            CGRuneInfo::ResyncRunes(msg);
            return 1;

        case SMSG_ADD_RUNE_POWER:
            CGRuneInfo::AddRunePower(msg);
            return 1;

        case SMSG_ARENA_TEAM_CHANGE_FAILED_QUEUED: {
            uint32_t failed = 0;
            msg->Get(failed);

            if (failed) {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_CHANGE_FAILED_QUEUED);
            }

            return 1;
        }

        case SMSG_TOGGLE_XP_GAIN: {
            uint8_t enabled = 0;
            msg->Get(enabled);
            ConsoleWrite(enabled ? "XP Gain Enabled" : "XP Gain Disabled", DEFAULT_COLOR);
            return 1;
        }

        case SMSG_CAMERA_SHAKE: {
            uint32_t shakeId;
            uint32_t soundId;
            msg->Get(shakeId);
            msg->Get(soundId);
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            // Without a character or a camera there is nothing to shake: the packet is dropped.
            if (!player || !CGWorldFrame::GetActiveCamera()) {
                return 1;
            }

            C3Vector position = player->GetPosition();
            SpellEffectCameraShakesRec* rec = g_spellEffectCameraShakesDB.GetRecord(shakeId);

            if (rec) {
                for (uint32_t i = 0; i < 3; i++) {
                    CGWorldFrame::GetActiveCamera()->AddShakeById(rec->m_CameraShake[i], &position);
                }
            }

            if (soundId) {
                SI2::PlaySoundKit(soundId, &position, nullptr, nullptr, 0, nullptr, 1, 0);
            }

            return 1;
        }

        default:
            return 0;
    }
}

void CGPlayer_C::BuyItemInSlot(WOWGUID merchant, const MerchantItem* item, uint32_t count, WOWGUID bag, uint8_t slot) {
    if (!item) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BUY_ITEM_IN_SLOT));
    msg.Put(merchant.m_guid);
    msg.Put(static_cast<uint32_t>(item->m_itemID));
    msg.Put(static_cast<uint32_t>(item->m_slot));
    msg.Put(bag.m_guid);
    msg.Put(slot);
    msg.Put(count);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

uint8_t CGPlayer_C::FindItemSlot(WOWGUID container, Item item) {
    CGObject_C* object = ClntObjMgrObjectPtr(container, TYPE_OBJECT, __FILE__, __LINE__);

    STORM_ASSERT_FATAL(object);
    STORM_ASSERT_FATAL(object->GetBag());

    if (!object->GetBag()->m_numSlots) {
        return INVENTORY_SLOT_INVALID;
    }

    for (uint8_t slot = 0; slot < static_cast<uint32_t>(object->GetBag()->m_numSlots); slot++) {
        if (object->GetBag()->GetItemGuid(slot) == item.Guid().m_guid) {
            return slot;
        }
    }

    return INVENTORY_SLOT_INVALID;
}

static void AutoEquipItemCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false);
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
    uint32_t count = s_itemSwaps.m_count;

    for (uint32_t i = 0; i < count; i++) {
        ITEMSWAP& swap = s_itemSwaps.m_data[i];

        if (swap.itemId != id) {
            continue;
        }

        if (stats && player) {
            player->AutoEquipItemToSlot(Item::Find(swap.item), swap.srcSlot, 0);
        }

        ITEMSWAP& entry = s_itemSwaps.m_data[i];
        entry.srcContainer = WOWGUID();
        entry.dstContainer = WOWGUID();
        entry.srcSlot = 0xFFFFFFFF;
        entry.dstSlot = 0xFFFFFFFF;
        entry.itemId = 0;
        entry.item = WOWGUID();
    }
}

void CGPlayer_C::SwapGuildBankItem(int32_t itemId, uint32_t virtualSlot, uint8_t bag, uint8_t slot, uint32_t count) {
    WOWGUID banker = CGGuildBankInfo::m_banker;
    uint8_t tab = virtualSlot / 98;
    uint8_t tabSlot = virtualSlot % 98;
    CDataStore msg;

    if (tab < 6 && CGGuildInfo::RankInfoOf(this->PlayerData().playerGuildrank).m_bankTabStacksPerDay[tab]) {
        msg.Put(static_cast<uint32_t>(CMSG_GUILD_BANK_SWAP_ITEMS));
        msg.Put(banker.m_guid);
        msg.Put(static_cast<uint8_t>(0));
        msg.Put(tab);
        msg.Put(tabSlot);
        msg.Put(static_cast<uint32_t>(itemId));
        msg.Put(static_cast<uint8_t>(0));
        msg.Put(bag);
        msg.Put(slot);
        msg.Put(static_cast<uint8_t>(1));
        msg.Put(count);
        msg.Finalize();
        ClientServices::Send2(&msg);
    } else {
        CGGameUI::DisplayError(ERR_GUILD_PERMISSIONS);
    }
}

void CGPlayer_C::SplitItem(WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstContainer, uint32_t dstSlot, uint32_t count) {
    STORM_ASSERT_FATAL(srcSlot <= 255);
    STORM_ASSERT_FATAL(dstSlot <= 255);

    STORM_ASSERT_FATAL(static_cast<int32_t>(count) > 0);

    CDataStore msg;

    if (!srcContainer) {
        return;
    }

    uint8_t srcBag = this->FindSlotIndex(srcContainer);
    uint8_t dstBag = this->FindSlotIndex(dstContainer);
    msg.Put(static_cast<uint32_t>(CMSG_SPLIT_ITEM));
    msg.Put(srcBag);
    msg.Put(static_cast<uint8_t>(srcSlot));
    msg.Put(dstBag);
    msg.Put(static_cast<uint8_t>(dstSlot));
    msg.Put(count);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

static void SwapItemsStatsCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
    uint32_t count = s_itemSwaps.m_count;

    for (uint32_t i = 0; i < count; i++) {
        ITEMSWAP& swap = s_itemSwaps.m_data[i];

        if (swap.itemId != id) {
            continue;
        }

        if (stats && player) {
            player->SwapItems(WOWGUID(), swap.srcContainer, swap.srcSlot, swap.dstContainer, swap.dstSlot, 0);
        }

        ITEMSWAP& entry = s_itemSwaps.m_data[i];
        entry.srcContainer = WOWGUID();
        entry.dstContainer = WOWGUID();
        entry.srcSlot = 0xFFFFFFFF;
        entry.dstSlot = 0xFFFFFFFF;
        entry.itemId = 0;
        entry.item = WOWGUID();
    }
}

void CGPlayer_C::GiftWrap(Item item) {
    Item wrap = Item::Find(s_giftWrapItem);

    if (!wrap || !item || item.State().m_locked) {
        return;
    }

    WOWGUID wrapContainer = wrap.Fields().m_itemFieldContained;
    uint8_t wrapBag = this->FindSlotIndex(wrapContainer);
    uint8_t wrapSlot = this->FindItemSlot(wrapContainer, wrap);
    WOWGUID itemContainer = item.Fields().m_itemFieldContained;
    uint8_t itemBag = this->FindSlotIndex(itemContainer);
    uint8_t itemSlot = this->FindItemSlot(itemContainer, item);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_WRAP_ITEM));
    msg.Put(wrapBag);
    msg.Put(wrapSlot);
    msg.Put(itemBag);
    msg.Put(itemSlot);
    msg.Finalize();
    ClientServices::Send2(&msg);
    CGPlayer_C::CancelGiftWrap();
}

void CGPlayer_C::SwapItems(WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstContainer, uint32_t dstSlot, BOOL ignoreBind) {
    STORM_ASSERT_FATAL(srcSlot <= 255);
    STORM_ASSERT_FATAL(dstSlot <= 255);

    if (!srcContainer) {
        return;
    }

    WOWGUID self = this->m_obj->m_guid;

    if ((srcContainer == self || dstContainer == self) && !CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_EQUIP_ITEM)) {
        return;
    }

    CDataStore msg;
    bool srcEquipped = srcContainer == self && (srcSlot < BACKPACK_FIRST || (srcSlot >= BANKBAG_FIRST && srcSlot <= BANKBAG_LAST));
    bool dstEquipped = dstContainer == self && (dstSlot < BACKPACK_FIRST || (dstSlot >= BANKBAG_FIRST && dstSlot <= BANKBAG_LAST));

    if (srcEquipped != dstEquipped) {
        WOWGUID container = srcEquipped ? dstContainer : srcContainer;
        uint32_t slot = srcEquipped ? dstSlot : srcSlot;
        CGObject_C* object = ClntObjMgrObjectPtr(container, TYPE_OBJECT, __FILE__, __LINE__);

        if (!object || !object->GetBag()) {
            return;
        }

        WOWGUID itemGuid;
        itemGuid.m_guid = object->GetBag()->GetItemGuid(slot);
        Item bagItem = Item::Find(itemGuid);

        if (bagItem && !Items::IsBound(bagItem) && !ignoreBind) {
            ItemStats_C* stats = g_itemDBCache.GetRecord(bagItem.Entry(), bagItem.Guid(), SwapItemsStatsCallback, nullptr, false);

            if (!stats) {
                uint32_t index = FindEmptySwapIndex();
                s_itemSwaps.m_data[index].srcContainer = srcContainer;
                s_itemSwaps.m_data[index].srcSlot = srcSlot;
                s_itemSwaps.m_data[index].dstContainer = dstContainer;
                s_itemSwaps.m_data[index].dstSlot = dstSlot;
                s_itemSwaps.m_data[index].itemId = bagItem.Entry();
                return;
            }

            if (stats->m_bonding == ITEM_BINDING::ITEM_BINDING_ON_EQUIP && this->CanUseItem(stats, ignoreBind)) {
                uint32_t index = FindEmptySwapIndex();
                s_itemSwaps.m_data[index].srcContainer = srcContainer;
                s_itemSwaps.m_data[index].srcSlot = srcSlot;
                s_itemSwaps.m_data[index].dstContainer = dstContainer;
                s_itemSwaps.m_data[index].dstSlot = dstSlot;
                s_itemSwaps.m_data[index].itemId = bagItem.Entry();
                FrameScript_SignalEvent(SCRIPT_EVENT_EQUIP_BIND_CONFIRM, "%d", index);
                return;
            }
        }
    }

    if (srcContainer == dstContainer && srcContainer == this->m_obj->m_guid) {
        msg.Put(static_cast<uint32_t>(CMSG_SWAP_INV_ITEM));
        msg.Put(static_cast<uint8_t>(dstSlot));
        msg.Put(static_cast<uint8_t>(srcSlot));
    } else {
        uint8_t srcBag = this->FindSlotIndex(srcContainer);
        uint8_t dstBag = this->FindSlotIndex(dstContainer);

        if (dstBag == INVENTORY_SLOT_INVALID && dstContainer != this->m_obj->m_guid) {
            return;
        }

        msg.Put(static_cast<uint32_t>(CMSG_SWAP_ITEM));
        msg.Put(dstBag);
        msg.Put(static_cast<uint8_t>(dstSlot));
        msg.Put(srcBag);
        msg.Put(static_cast<uint8_t>(srcSlot));
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
    CGGameUI::ClearCursor(0, 1);
}

int32_t CGPlayer_C::ValidateSlot(uint32_t slot, WOWGUID item) {
    Item itemObject = Item::Find(item);

    if (!itemObject) {
        return 0;
    }

    if (itemObject.IsBag() && (slot < INVSLOT_BAG0 || slot > INVSLOT_BAG3) && (slot < BANKBAG_FIRST || slot > BANKBAG_LAST) && itemObject.Bag()->GetNumItems()) {
        return 0;
    }

    ChrClassesRec* classRec = g_chrClassesDB.GetRecord(this->Fields().classId);

    if (classRec && (classRec->m_flags & ChrClassesRec::CLASS_FLAGS::HAS_RELIC_SLOT)) {
        return Items::CanGoInSlot(itemObject, slot, 1);
    }

    return Items::CanGoInSlot(itemObject, slot, 0);
}

void CGPlayer_C::AutoStoreItemInBag(WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstBag, int32_t unused5) {
    STORM_ASSERT_FATAL(srcSlot <= 255);

    CDataStore msg;

    if (srcContainer) {
        uint8_t srcBag = this->FindSlotIndex(srcContainer);
        uint8_t dstBagIndex = this->FindSlotIndex(dstBag);

        if (dstBagIndex == INVENTORY_SLOT_INVALID && dstBag != this->m_obj->m_guid) {
            return;
        }

        msg.Put(static_cast<uint32_t>(CMSG_AUTO_STORE_BAG_ITEM));
        msg.Put(srcBag);
        msg.Put(static_cast<uint8_t>(srcSlot));
        msg.Put(dstBagIndex);
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
}

static void AutoEquipStatsCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = WOWGUID();

    if (!g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false)) {
        return;
    }

    Item item = Item::Find(CGGameUI::GetCursorItem());

    if (item && static_cast<int32_t>(item.Entry()) == id) {
        CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

        if (player) {
            player->AutoEquipCursorItem(0);
        }
    }
}

void CGPlayer_C::AutoEquipCursorItem(BOOL ignoreBind) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_EQUIP_ITEM)) {
        return;
    }

    if (CGGameUI::m_cursorItemType == UICURSOR_AMMO) {
        int32_t ammo = CGGameUI::GetCursorVirtualItem();

        if (ammo) {
            CDataStore msg;
            msg.Put(static_cast<uint32_t>(CMSG_SET_AMMO));
            msg.Put(static_cast<uint32_t>(ammo));
            msg.Finalize();
            ClientServices::Send2(&msg);
            CGGameUI::ClearCursor(1, 1);
        }

        return;
    }

    WOWGUID item;
    WOWGUID container;
    uint32_t slot;
    CGGameUI::GetCursorItem(item, container, slot);

    if (!item) {
        return;
    }

    if (container == this->m_obj->m_guid && slot < NUM_INVENTORY_SLOTS) {
        CGGameUI::ClearCursor(1, 1);
        return;
    }

    int32_t clearMode = 0;
    CDataStore msg;

    if (container) {
        Item itemObject = Item::Find(item);

        if (!itemObject) {
            return;
        }

        uint8_t bag = this->FindSlotIndex(container);

        if (!Items::IsBound(itemObject) && !ignoreBind) {
            ItemStats_C* stats = g_itemDBCache.GetRecord(itemObject.Entry(), item, AutoEquipStatsCallback, nullptr, false);

            if (!stats) {
                return;
            }

            if (stats->m_bonding == ITEM_BINDING::ITEM_BINDING_ON_EQUIP && this->CanUseItem(stats, ignoreBind)) {
                uint32_t index = FindEmptySwapIndex();
                s_itemSwaps.m_data[index].srcContainer = container;
                s_itemSwaps.m_data[index].srcSlot = slot;
                s_itemSwaps.m_data[index].dstContainer = WOWGUID();
                s_itemSwaps.m_data[index].dstSlot = 0;
                s_itemSwaps.m_data[index].itemId = itemObject.Entry();
                FrameScript_SignalEvent(SCRIPT_EVENT_AUTOEQUIP_BIND_CONFIRM, "%d", index);
                return;
            }
        }

        if (Items::GetClassID(itemObject) == ITEM_CLASS::ITEM_CLASS_PROJECTILE) {
            clearMode = 1;
            msg.Put(static_cast<uint32_t>(CMSG_SET_AMMO));
            msg.Put(static_cast<uint32_t>(itemObject.Entry()));
        } else {
            CGGameUI::LockItem(itemObject.Guid());
            msg.Put(static_cast<uint32_t>(CMSG_AUTO_EQUIP_ITEM));
            msg.Put(bag);
            msg.Put(static_cast<uint8_t>(slot));
        }
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
    CGGameUI::ClearCursor(clearMode, 1);
}

void CGPlayer_C::UpdateObjComponentVisualsSlot(const VisibleItem_C* item, int32_t slot) {
    VIRTUAL_MONSTER_SLOT hand;

    if (slot == INVSLOT_MAINHAND) {
        hand = VIRTUAL_MONSTER_SLOT_MAINHAND;
    } else if (slot == INVSLOT_OFFHAND) {
        hand = VIRTUAL_MONSTER_SLOT_OFFHAND;
    } else {
        return;
    }

    const CGUnitVirtualItem* virtualItem = Units::GetVirtualItem(this, hand, false);

    if (!virtualItem) {
        return;
    }

    SHEATHE_TYPE sheatheType = static_cast<SHEATHE_TYPE>(virtualItem->m_sheatheType);

    if (this->State().m_appearance->m_sheatheState) {
        if (slot == INVSLOT_MAINHAND) {
            this->UpdateObjComponentVisuals(item, CCharacterComponent::GetSheatheLink(sheatheType, true));
            this->UpdateObjComponentVisuals(item, MODEL_ATTACHMENT_ID::ATTACH_HANDR);
        } else if (const_cast<VisibleItem_C*>(item)->GetInventoryType() == INVTYPE_SHIELD) {
            this->UpdateObjComponentVisuals(item, MODEL_ATTACHMENT_ID::ATTACH_SHIELD);
        } else {
            this->UpdateObjComponentVisuals(item, CCharacterComponent::GetSheatheLink(sheatheType, false));
            this->UpdateObjComponentVisuals(item, MODEL_ATTACHMENT_ID::ATTACH_HANDL);
        }
    } else {
        MODEL_ATTACHMENT_ID link = CCharacterComponent::GetSheatheLink(sheatheType, slot == INVSLOT_MAINHAND);
        this->UpdateObjComponentVisuals(item, slot == INVSLOT_MAINHAND ? MODEL_ATTACHMENT_ID::ATTACH_HANDR : MODEL_ATTACHMENT_ID::ATTACH_HANDL);
        this->UpdateObjComponentVisuals(item, link);
    }
}

uint32_t CGPlayer_C::GetEquippedItemDisplayId() {
    int32_t ammo = Units::IsActivePlayer(this) ? this->PlayerData().m_playerAmmoId : 0;
    ItemRec* rec = g_itemDB.GetRecord(ammo);
    return rec ? rec->m_displayInfoID : 0;
}

void CGPlayer_C::AutoEquipItem(WOWGUID container, uint32_t slot, BOOL ignoreBind) {
    CGObject_C* object = ClntObjMgrObjectPtr(container, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object || !object->GetBag()) {
        return;
    }

    CGBag_C* bag = object->GetBag();

    if (slot >= static_cast<uint32_t>(bag->m_numSlots)) {
        return;
    }

    WOWGUID item = bag->m_slots[slot];

    if (!item) {
        return;
    }

    if (CGTradeInfo::IsItemBeingTraded(item)) {
        CGGameUI::DisplayError(ERR_EQUIP_TRADE_ITEM);
        return;
    }

    CGGameUI::SetCursorItem(item, container, slot, 1, 0, 0);
    this->AutoEquipCursorItem(ignoreBind);
}

void CGPlayer_C::EquipVisibleItem(const VisibleItem_C* item, int32_t slot) {
    if (!item || !abs(item->m_itemId) || static_cast<int32_t>(const_cast<VisibleItem_C*>(item)->GetDisplayID()) <= 0) {
        return;
    }

    switch (slot) {
        case INVSLOT_MAINHAND:
            Units::AddHandItem(this, 0);
            Units::SetWeaponTrail(this, this->m_worldModel, 0);
            return;

        case INVSLOT_OFFHAND:
            Units::AddHandItem(this, 1);
            Units::SetWeaponTrail(this, this->m_worldModel, 1);
            return;

        case INVSLOT_RANGED:
            Units::AddHandItem(this, 2);
            Units::SetWeaponTrail(this, this->m_worldModel, 2);
            return;

        default:
            break;
    }

    if (!this->State().m_appearance->m_characterComponent || !Units::CanEquipItemsInThisForm(this) || (CGPlayer_C::IsXRayVisionActive() && Units::UsesNpcBakedTexture(this))) {
        return;
    }

    if (slot == INVSLOT_TABARD) {
        this->LoadGuildTextures(const_cast<VisibleItem_C*>(item)->GetDisplayID());
        return;
    }

    if ((slot == INVSLOT_HEAD && (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM)) || (slot == INVSLOT_BACK && (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK))) {
        return;
    }

    this->State().m_appearance->m_characterComponent->AddItemBySlot(static_cast<INVENTORY_SLOTS>(slot), const_cast<VisibleItem_C*>(item)->GetDisplayID(), 0);
}

int32_t CGPlayer_C::RefreshVisibleItems() {
    if (!Units::CanEquipItemsInThisForm(this)) {
        return 0;
    }

    if (!this->GetBag()) {
        return 1;
    }

    for (uint32_t slot = 0; slot <= EQUIPPED_LAST; slot++) {
        VisibleItem_C* item = &this->PlayerData().playerVisibleItems[slot];

        if (abs(item->m_itemId) && item->m_itemId <= 0) {
            switch (slot) {
                case INVSLOT_MAINHAND:
                    if (this->State().m_appearance->m_sheatheState <= WEAPONMODE_NORMALMODE) {
                        CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_MAINHAND, SHEATHE_NONE, false);
                    }

                    break;

                case INVSLOT_OFFHAND:
                    if (this->State().m_appearance->m_sheatheState <= WEAPONMODE_NORMALMODE) {
                        CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_OFFHAND, SHEATHE_NONE, false);
                        CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_OFFHAND, SHEATHE_NONE, true);
                    }

                    break;

                case INVSLOT_RANGED:
                    if (this->State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE || !this->State().m_appearance->m_sheatheState) {
                        CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_RANGED, SHEATHE_NONE, false);
                    }

                    if (this->State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
                        CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_OFFHAND, SHEATHE_NONE, false);
                        CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_MAINHAND, SHEATHE_NONE, false);
                    }

                    break;

                default:
                    if (this->State().m_appearance->m_characterComponent) {
                        this->State().m_appearance->m_characterComponent->RemoveItemBySlot(static_cast<INVENTORY_SLOTS>(slot));
                    }

                    break;
            }
        }

        this->EquipVisibleItem(item, slot);

        if (!item->m_itemId && slot == INVSLOT_MAINHAND) {
            CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_MAINHAND, SHEATHE_NONE, false);
            CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_MAINHAND, SHEATHE_MAINHAND, false);
            CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_MAINHAND, SHEATHE_BACK, false);
            CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_MAINHAND, SHEATHE_HIP, false);
        }
    }

    return 1;
}

void CGPlayer_C::GetRangedAttackSkillRank(int32_t& rank, int32_t& bonus) {
    bonus = 0;
    rank = 0;
    int32_t spellId = 0;
    const CGUnitVirtualItem* item = Units::GetVirtualItem(this, VIRTUAL_MONSTER_SLOT_RANGED, false);

    if (!item || item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
        uint32_t subclass = item ? item->m_subclassID : ClientDBGetUnarmedWeapon();

        if (subclass < s_weaponSkills.m_count) {
            spellId = s_weaponSkills.m_data[subclass];
        }
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(this->Fields().raceID, this->Fields().classId, spellId);

    if (ability && ability->m_spell == spellId) {
        this->GetExpandedSkillRank(ability->m_skillLine, rank, bonus);
    }

    bonus += static_cast<int32_t>(this->GetCombatRatingPct(COMBAT_RATING::CR_WEAPON_SKILL) - 0.5f);
    bonus += static_cast<int32_t>(this->GetCombatRatingPct(COMBAT_RATING::CR_WEAPON_SKILL_RANGED) - 0.5f);
}

void CGPlayer_C::ShowHelm() {
    VisibleItem_C* head = &this->PlayerData().playerVisibleItems[INVSLOT_HEAD];

    if (head && head->GetDisplayID() && Units::CanEquipItemsInThisForm(this) && this->State().m_appearance->m_characterComponent) {
        this->State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_HEAD, head->GetDisplayID(), 0);
    }

    if ((this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) && Units::IsActivePlayer(this)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SHOWING_HELM));
        msg.Put(static_cast<uint8_t>(1));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    Units::ApplyComponentItemsFromEffects(this);
}

void CGPlayer_C::ShowCloak() {
    VisibleItem_C* back = &this->PlayerData().playerVisibleItems[INVSLOT_BACK];

    if (back && back->GetDisplayID() && Units::CanEquipItemsInThisForm(this) && this->State().m_appearance->m_characterComponent) {
        this->State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_BACK, back->GetDisplayID(), 0);
    }

    if ((this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) && Units::IsActivePlayer(this)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SHOWING_CLOAK));
        msg.Put(static_cast<uint8_t>(1));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }
}

void CGPlayer_C::UpdateHandItemVisual(MODEL_ATTACHMENT_ID link, int32_t hand) {
    uint32_t slot;

    if (hand == 0) {
        slot = 15;
    } else if (hand == 1) {
        slot = 16;
    } else {
        return;
    }

    VisibleItem_C* item = &this->PlayerData().playerVisibleItems[slot];

    if (item && abs(item->m_itemId)) {
        this->UpdateObjComponentVisuals(item, link);
    }
}

void CGPlayer_C::UpdateInventoryComponent(INVENTORY_SLOTS slot, const VisibleItem_C* oldItem) {
    VisibleItem_C* item = nullptr;

    if (!oldItem || slot > EQUIPPED_LAST || !(item = &this->PlayerData().playerVisibleItems[slot])) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    VisibleItem_C* old = const_cast<VisibleItem_C*>(oldItem);

    if (abs(old->m_itemId) == abs(item->m_itemId) && (old->m_itemId > 0) == (item->m_itemId > 0)) {
        this->UpdateObjComponentVisualsSlot(item, slot);
        return;
    }

    CGTradeSkillInfo::RefreshList(0);
    CGCharacterInfo::UpdateInventoryAlerts();

    if (Units::IsActivePlayer(this)) {
        CGActionBar::UpdateUsable();
        CGActionBar::UpdateItem(abs(old->m_itemId));
        CGActionBar::UpdateItem(abs(item->m_itemId));

        switch (slot) {
            case INVSLOT_MAINHAND:
                SignalPlayerAttackEvent(0);
                CGSpellBook::UpdateSpells(0, 0, 0);
                break;

            case INVSLOT_OFFHAND:
                SignalPlayerAttackEvent(1);
                break;

            case INVSLOT_RANGED:
                FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_RANGED_ATTACK_POWER, "%s", "player");
                CGSpellBook::UpdateSpells(0, 0, 0);
                break;

            default:
                break;
        }
    }

    const CGUnitVirtualItem* rangedItem = Units::GetVirtualItem(this, VIRTUAL_MONSTER_SLOT_RANGED, false);
    bool thrown = rangedItem && (rangedItem->m_inventoryType == INVTYPE_RANGEDRIGHT || rangedItem->m_inventoryType == INVTYPE_THROWN);
    CM2Model* detached = nullptr;

    switch (slot) {
        case INVSLOT_MAINHAND:
            Units::ClearWeaponTrail(this, 0);

            if (!thrown || this->State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE) {
                CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_MAINHAND, old->GetSheatheType(), false);
                break;
            }

            for (CM2Model* attached = this->m_worldModel->m_attachList; attached; attached = attached->m_attachNext) {
                if (attached->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDR) {
                    attached->m_refCount++;
                    detached = attached;
                    attached->DetachFromParent();
                    break;
                }
            }

            CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_MAINHAND, old->GetSheatheType(), false);

            if (detached) {
                detached->AttachToParent(this->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_HANDR, nullptr, 0);
                detached->Release();
            }

            break;

        case INVSLOT_OFFHAND:
            Units::ClearWeaponTrail(this, 1);

            if (thrown || this->State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE) {
                CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_OFFHAND, old->GetSheatheType(), old->GetInventoryType() == INVTYPE_SHIELD);
                break;
            }

            for (CM2Model* attached = this->m_worldModel->m_attachList; attached; attached = attached->m_attachNext) {
                if (attached->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDL) {
                    attached->m_refCount++;
                    detached = attached;
                    attached->DetachFromParent();
                    break;
                }
            }

            CCharacterComponent::RemoveHandItem(this->m_worldModel, INVSLOT_OFFHAND, old->GetSheatheType(), old->GetInventoryType() == INVTYPE_SHIELD);

            if (detached) {
                detached->AttachToParent(this->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_HANDL, nullptr, 0);
                detached->Release();
            }

            break;

        case INVSLOT_RANGED:
            if (this->State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
                uint32_t inventoryType = old->GetInventoryType();
                this->m_worldModel->DetachAllChildrenById(inventoryType == INVTYPE_RANGEDRIGHT || inventoryType == INVTYPE_THROWN ? MODEL_ATTACHMENT_ID::ATTACH_HANDR : MODEL_ATTACHMENT_ID::ATTACH_HANDL);
            }

            if (this->State().m_appearance->m_characterComponent) {
                this->State().m_appearance->m_characterComponent->RemoveItem(ITEMSLOT_11);
            }

            if (!this->State().m_appearance->m_rangedWeaponModel) {
                goto applyEffects;
            }

            if (this->State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE) {
                if (this->State().m_appearance->m_rangedWeaponModel->m_attachParent) {
                    this->State().m_appearance->m_rangedWeaponModel->DetachFromParent();
                }

                this->State().m_appearance->m_rangedWeaponModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
                this->State().m_appearance->m_rangedWeaponModel->m_drawCallback = nullptr;
                this->State().m_appearance->m_rangedWeaponModel->m_drawArg = nullptr;
                this->State().m_appearance->m_rangedWeaponModel->Release();
                this->State().m_appearance->m_rangedWeaponModel = nullptr;
                goto applyEffects;
            }

            break;

        default:
            if (Units::CanEquipItemsInThisForm(this) && this->State().m_appearance->m_characterComponent) {
                this->State().m_appearance->m_characterComponent->RemoveItemBySlot(slot);
            }

            break;
    }

    this->EquipVisibleItem(item, slot);

applyEffects:
    Units::ApplyComponentItemsFromEffects(this);

    if (this->State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE && slot == INVSLOT_RANGED) {
        Units::SetSheatheState(this, WEAPONMODE_RANGEDMODE, FALSE, FALSE);
        Units::UpdateBaseAnimation(this, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    CGGameUI::UnitModelUpdate(this->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
}

int32_t CGPlayer_C::GetAttackPowerContributionFromStat(int32_t stat, int32_t value) {
    ChrClassesRec* classRec = g_chrClassesDB.GetRecord(this->Fields().classId);

    if (!classRec) {
        return 0;
    }

    bool strengthClass = classRec->m_DamageBonusStat == 1;
    int32_t bonus = value - 10 < 0 ? 0 : value - 10;
    int32_t attackPower = 0;

    if (stat == 0) {
        attackPower = bonus;

        if (!strengthClass) {
            return 2 * bonus;
        }
    } else if (stat == 1) {
        if (strengthClass) {
            attackPower = bonus;
        }

        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(this));

        if (form && (form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_AGILITY_TO_ATTACK_POWER)) {
            attackPower += value;
        }
    }

    return attackPower;
}

float CGPlayer_C::GetCombatRatingPct(int32_t rating) {
    float base = GetGameTableValue(GAME_TABLE_COMBAT_RATINGS, this->Fields().unitFieldLevel - 1, rating);
    float scalar = GetGameTableValue(GAME_TABLE_OCT_CLASS_COMBAT_RATING_SCALAR, rating + 1, this->Fields().classId - 1);

    if (base == 0.0f || scalar == 0.0f) {
        return 0.0f;
    }

    return scalar * (this->PlayerData().m_playerFieldCombatRating1[rating] / base);
}

int32_t InventoryUpdate(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 1;
    }

    uint32_t slot = (offset - offsetof(CGPlayerLocalData, m_playerFieldInvSlotHead)) / sizeof(WOWGUID);
    WOWGUID item;
    item.m_guid = player->State().m_items.m_bag.GetItemGuid(slot);

    if (*static_cast<const WOWGUID*>(value) != item) {
        CGGameUI::UnlockItem(item);
    }

    if (slot == INVSLOT_MAINHAND || slot == INVSLOT_OFFHAND) {
        CGActionBar::UpdateAttackAction();
    } else if (slot == INVSLOT_RANGED) {
        CGActionBar::UpdateRangedAttackAction();
    }

    if (slot <= EQUIPPED_LAST) {
        player->CountEquippedGems();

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

void PlayerNameGuildCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateUnitNameText(unit);
    }
}

const char* CGPlayer_C::GetPlayerGuildNameText() {
    if (!this->PlayerData().playerGuildid) {
        return nullptr;
    }

    WOWGUID guid = this->m_obj->m_guid;
    GuildStats_C* stats = g_guildInfoCache.GetRecord(this->PlayerData().playerGuildid, guid, PlayerNameGuildCallback, this, false);

    if (!stats) {
        return nullptr;
    }

    return stats->m_name;
}

uint16_t CGPlayer_C::GetSkillStep(int32_t index) const {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return this->PlayerData().m_playerSkillInfo[index].m_step;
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

Item CGPlayer_C::GetSoulstone() {
    return this->State().m_items.m_bag.FindItem(&SoulStoneCompare, nullptr, BAG_SEARCH_NONE);
}

int32_t CGPlayer_C::GetSkillLineForSlot(int32_t hand) {
    int32_t spell = 0;

    if (hand < 3) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(this, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);

        if (!item || item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            uint32_t subclass = item ? item->m_subclassID : ClientDBGetUnarmedWeapon();

            if (subclass < s_weaponSkills.Count()) {
                spell = s_weaponSkills.m_data[subclass];
            }
        }
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(this->Fields().raceID, this->Fields().classId, spell);

    if (ability && ability->m_spell == spell) {
        return ability->m_skillLine;
    }

    return 0;
}

static bool AreaTriggerContains(const AreaTriggerRec* rec, const C3Vector& position) {
    if (rec->m_ContinentID != s_areaTriggerMapID) {
        return false;
    }

    if (rec->m_radius == 0.0f) {
        CAaBox box;
        box.t.x = rec->m_boxLength * 0.5f;
        box.b.x = -box.t.x;
        box.t.y = rec->m_boxWidth * 0.5f;
        box.b.y = -box.t.y;
        box.t.z = rec->m_boxHeight * 0.5f;
        box.b.z = -box.t.z;

        C44Matrix matrix;
        matrix.Translate(*reinterpret_cast<const C3Vector*>(rec->m_pos));
        matrix.RotateAroundZ(rec->m_boxYaw);
        C3Vector local = position * matrix.AffineInverse();

        return box.ContainsPointExclusive(local);
    }

    float dx = rec->m_pos[0] - position.x;
    float dy = rec->m_pos[1] - position.y;
    float dz = rec->m_pos[2] - position.z;

    return dy * dy + dz * dz + dx * dx <= rec->m_radius * rec->m_radius;
}

void AreaTriggersInitialize(uint32_t mapId) {
    int32_t start = -1;
    int32_t i = 0;
    s_currentAreaTrigger = nullptr;
    s_areaTriggerMapID = mapId;
    s_areaTriggerStart = -1;

    for (; i < g_areaTriggerDB.GetNumRecords(); i++) {
        AreaTriggerRec* rec = g_areaTriggerDB.GetRecordByIndex(i);

        if (!rec) {
            s_areaTriggerStart = start;
            SErrDisplayAppFatalMessage("", "", 0);
        }

        if (rec->m_ContinentID == static_cast<int32_t>(mapId)) {
            if (start == -1) {
                start = i;
            }
        } else if (rec->m_ContinentID > static_cast<int32_t>(mapId)) {
            break;
        }
    }

    s_areaTriggerStart = start;
    s_areaTriggerEnd = i;
    s_areaTriggerTimer = ClientSetTimer(100, AreaTriggerCheck, nullptr);
}

int32_t AreaTriggerCheck(const void* data, void* param) {
    s_areaTriggerTimer = ClientSetTimer(100, AreaTriggerCheck, nullptr);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || player->Fields().unitFieldHealth <= 0) {
        return 1;
    }

    if (ClntObjMgrGetMapID() != s_areaTriggerMapID) {
        if (s_areaTriggerTimer) {
            ClientKillTimer(s_areaTriggerTimer, AreaTriggerCheck, "AreaTriggerCheck");
            s_areaTriggerTimer = 0;
        }

        AreaTriggersInitialize(ClntObjMgrGetMapID());
    }

    if (s_areaTriggerStart == -1) {
        return 1;
    }

    C3Vector position = player->GetPosition();

    if (s_currentAreaTrigger) {
        if (AreaTriggerContains(s_currentAreaTrigger, position)) {
            return 1;
        }

        s_currentAreaTrigger = nullptr;
    }

    Unit mover = Unit::Find(Units::s_activeMover);

    if (!mover) {
        return 1;
    }

    for (int32_t i = s_areaTriggerStart; i < s_areaTriggerEnd; i++) {
        AreaTriggerRec* rec = g_areaTriggerDB.GetRecordByIndex(i);

        if (!rec) {
            SErrDisplayAppFatalMessage("", "", 0);
        }

        if (AreaTriggerContains(rec, position)) {
            Units::SendMovementUpdate(mover, MSG_MOVE_HEARTBEAT);

            CDataStore msg;
            msg.Put(static_cast<uint32_t>(CMSG_AREA_TRIGGER));
            msg.Put(static_cast<uint32_t>(rec->m_ID));
            msg.Finalize();
            ClientServices::Send2(&msg);
            s_currentAreaTrigger = rec;

            return 1;
        }
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::CanSummonFriend(WOWGUID guid) {
    if (!guid) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NO_TARGET;
    }

    if (!CGPlayer_C::IsRAFPlayer(guid)) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NOT_REFERRED_BY;
    }

    if (!CGPartyInfo::IsMember(guid) && !IsGuidInMyRaid(guid)) {
        return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_TARGET_NOT_IN_GROUP;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        if (static_cast<int32_t>(player->Fields().unitFieldLevel) > 60) {
            return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_SUMMON_LEVEL_MAX;
        }
    } else {
        CGPartyMemberState* stats = CGPartyInfo::GetRemoteStats(guid);

        if (!stats) {
            stats = CGRaidInfo::GetRemoteStats(guid);

            if (!stats) {
                return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_TARGET_NOT_IN_GROUP;
            }
        }

        if (!(stats->m_flags & CGPartyMemberState::MEMBER_FLAG_CONNECTED)) {
            return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_SUMMON_OFFLINE;
        }

        if (stats->m_level > 60) {
            return CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_SUMMON_LEVEL_MAX;
        }
    }

    return Spell_C_GetSpellCooldown(CGSpellBook::m_summonFriendSpell, 0, nullptr, nullptr, nullptr) ? CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_SUMMON_COOLDOWN : CGPlayer_C::REFER_A_FRIEND_RESULT::RAF_RESULT_SUCCESS;
}

int32_t CGPlayer_C::UpdateMountedCollisionBox(float mountHeight, BOOL force) {
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(this->Fields().unitFieldNativedisplayid);
    const CreatureModelRow* modelData = displayInfo ? CreatureLooks::ModelOf(*displayInfo) : nullptr;

    if (!modelData) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    float modelScale;
    float scale = Units::GetScaledModelScale(this, displayInfo, modelData, &modelScale);
    float height = this->State().m_mountScale * mountHeight + modelData->collisionHeight * 0.5f;

    if (height <= modelData->collisionHeight) {
        height = modelData->collisionHeight;
    } else if (!force && Units::IsActivePlayer(this)) {
        C3Vector position = this->GetPosition();
        CAaBox box(position);
        box.b.z = this->State().m_movement->m_collisionHeight + box.b.z;
        box.t.z = height * scale + box.t.z;
        box.b.x = box.b.x - this->State().m_movement->m_collisionRadius;
        box.t.x = box.t.x + this->State().m_movement->m_collisionRadius;
        box.b.y = box.b.y - this->State().m_movement->m_collisionRadius;
        box.t.y = box.t.y + this->State().m_movement->m_collisionRadius;

        if (this->State().m_movement->CollisionBoxDoesntFit(box)) {
            return 0;
        }
    }

    this->State().m_movement->SetCollisionBox(this->State().m_movement->m_collisionRadius + this->State().m_movement->m_collisionRadius, height, scale, modelScale, force);

    return 1;
}

int32_t CGPlayer_C::UpdateUnitCollisionBox(int32_t skipFitCheck, BOOL force) {
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(this->Fields().unitFieldNativedisplayid);
    const CreatureModelRow* modelData = displayInfo ? CreatureLooks::ModelOf(*displayInfo) : nullptr;

    if (!modelData) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    float modelScale;
    float scale = Units::GetScaledModelScale(this, displayInfo, modelData, &modelScale);

    if (fabsf(modelData->collisionWidth) < 0.00000095367432f || fabsf(modelData->collisionHeight) < 0.00000095367432f) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_MODELS, "NOCOLLISIONBOX|%s", modelData->modelName);
        return 1;
    }

    if (CMath::fequal(scale, 0.0f)) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "ZEROSCALEUNIT|%d|%s", this->m_obj->m_entryID, Units::GetUnitName(this, nullptr, 1));
        return 1;
    }

    if (modelData->collisionWidth + 0.00000011920929f < 0.4167f) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "CreatureModelData record %d (%s) collision width is too small.", displayInfo->modelId, modelData->modelName);
    }

    if (!skipFitCheck && Units::IsActivePlayer(this) && this->State().m_movement->CollisionBoxDoesntFit(modelData->collisionWidth, modelData->collisionHeight, scale)) {
        return 0;
    }

    this->State().m_movement->SetCollisionBox(modelData->collisionWidth, modelData->collisionHeight, scale, modelScale, force);
    return 1;
}

bool CGPlayer_C::OnGuildChanged(int32_t guildIdChanged) {
    Units::UpdateUnitNameText(this);
    FrameScript_SignalEvent(SCRIPT_EVENT_TABARD_CANSAVE_CHANGED, nullptr);
    WOWGUID guid = this->m_obj->m_guid;
    Script_SendUnitSignal(guid, SCRIPT_EVENT_PLAYER_GUILD_UPDATE);

    if (guildIdChanged && ClntObjMgrGetActivePlayer() == this->m_obj->m_guid) {
        CGCalendar::GuildChanged();
    }

    VisibleItem_C* tabard = &this->PlayerData().playerVisibleItems[INVSLOT_TABARD];

    if (!tabard || tabard->GetInventoryType() != INVTYPE_TABARD) {
        return false;
    }

    int32_t displayId = tabard->GetDisplayID();

    if (!displayId) {
        return false;
    }

    if (Units::CanEquipItemsInThisForm(this)) {
        this->LoadGuildTextures(displayId);
    }

    return true;
}

TSGrowableArray<int32_t>* CGPlayer_C::GetTradeSkillSpells(int32_t skillLine) {
    TRADESKILLLINE* line = this->State().m_knowledge.m_tradeSkillLines.Ptr(skillLine, HASHKEY_NONE());

    return line ? &line->spells : nullptr;
}

uint32_t GetVisibleAuraEffectDisplay() {
    return s_visibleAuraEffectDisplay;
}

uint32_t GetVisibleAuraEffectFlags() {
    return s_visibleAuraEffectFlags;
}

void PlayerShutdownSounds() {
}

void CGPlayer_C::AutoEquipItemToSlot(Item item, uint32_t slot, BOOL ignoreBind) {
    if (!item) {
        return;
    }

    WOWGUID guid = item.Guid();

    if (CGTradeInfo::IsItemBeingTraded(guid)) {
        CGGameUI::DisplayError(ERR_EQUIP_TRADE_ITEM);
        return;
    }

    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_EQUIP_ITEM)) {
        return;
    }

    CDataStore msg;

    if (!Items::IsBound(item) && !ignoreBind) {
        ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, &AutoEquipItemCallback, nullptr, false);

        if (!stats) {
            uint32_t index = FindEmptySwapIndex();
            s_itemSwaps.m_data[index].item = guid;
            s_itemSwaps.m_data[index].srcSlot = slot;
            s_itemSwaps.m_data[index].srcContainer = item.Fields().m_itemFieldContained;
            s_itemSwaps.m_data[index].itemId = item.Entry();
            return;
        }

        int32_t error;

        if (stats->m_bonding == ITEM_BINDING::ITEM_BINDING_ON_EQUIP && this->CanUseItem(stats, error)) {
            uint32_t index = FindEmptySwapIndex();
            s_itemSwaps.m_data[index].item = guid;
            s_itemSwaps.m_data[index].srcSlot = slot;
            s_itemSwaps.m_data[index].srcContainer = item.Fields().m_itemFieldContained;
            s_itemSwaps.m_data[index].itemId = item.Entry();
            FrameScript_SignalEvent(SCRIPT_EVENT_EQUIP_BIND_CONFIRM, "%d", index);
            return;
        }
    }

    CGGameUI::LockItem(guid);
    msg.Put(static_cast<uint32_t>(CMSG_AUTO_EQUIP_ITEM_SLOT));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint8_t>(slot));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::ClearPendingEquip(uint32_t index, int32_t equip) {
    if (index >= s_itemSwaps.m_count) {
        return;
    }

    ITEMSWAP* swap = &s_itemSwaps.m_data[index];

    if (equip) {
        if (swap->item) {
            this->AutoEquipItemToSlot(Item::Find(swap->item), swap->srcSlot, 1);
        } else if (swap->dstContainer) {
            this->SwapItems(WOWGUID(), swap->srcContainer, swap->srcSlot, swap->dstContainer, swap->dstSlot, 1);
        } else {
            this->AutoEquipItem(swap->srcContainer, swap->srcSlot, 1);
        }
    } else {
        CGObject_C* source = ClntObjMgrObjectPtr(swap->srcContainer, TYPE_OBJECT, __FILE__, __LINE__);

        if (source && source->GetBag()) {
            WOWGUID item;
            item.m_guid = source->GetBag()->GetItemGuid(swap->srcSlot);
            CGGameUI::UnlockItem(item);
        }

        CGObject_C* destination = ClntObjMgrObjectPtr(swap->dstContainer, TYPE_OBJECT, __FILE__, __LINE__);

        if (destination && destination->GetBag()) {
            WOWGUID item;
            item.m_guid = destination->GetBag()->GetItemGuid(swap->dstSlot);
            CGGameUI::UnlockItem(item);
        }
    }

    swap = &s_itemSwaps.m_data[index];
    swap->srcContainer = WOWGUID();
    swap->dstContainer = WOWGUID();
    swap->itemId = 0;
    swap->item = WOWGUID();
    swap->srcSlot = 0xFFFFFFFF;
    swap->dstSlot = 0xFFFFFFFF;
}

void PlayerClientShutdown() {
    CGPlayer_C::PlayerShutdownMessageHandlers();
    PlayerShutdownSounds();

    if (s_areaTriggerTimer) {
        ClientKillTimer(s_areaTriggerTimer, AreaTriggerCheck, "AreaTriggerCheck");
        s_areaTriggerTimer = 0;
    }
}

void CGPlayer_C::PlayerShutdownMessageHandlers() {
    ClientServices::ClearMessageHandler(SMSG_MOUNT_RESULT);
    ClientServices::ClearMessageHandler(SMSG_DISMOUNT_RESULT);
    ClientServices::ClearMessageHandler(SMSG_INVENTORY_CHANGE_FAILURE);
    ClientServices::ClearMessageHandler(SMSG_OPEN_CONTAINER);
    ClientServices::ClearMessageHandler(SMSG_ITEM_PUSH_RESULT);
    ClientServices::ClearMessageHandler(SMSG_VENDOR_INVENTORY);
    ClientServices::ClearMessageHandler(SMSG_BUY_FAILED);
    ClientServices::ClearMessageHandler(SMSG_BUY_SUCCEEDED);
    ClientServices::ClearMessageHandler(SMSG_SELL_ITEM);
    ClientServices::ClearMessageHandler(SMSG_ITEM_REFUND_INFO_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_ITEM_PURCHASE_REFUND_RESULT);
    ClientServices::ClearMessageHandler(SMSG_LOOT_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_LOOT_RELEASE);
    ClientServices::ClearMessageHandler(SMSG_LOOT_REMOVED);
    ClientServices::ClearMessageHandler(SMSG_LOOT_SLOT_CHANGED);
    ClientServices::ClearMessageHandler(SMSG_LOOT_MONEY_NOTIFY);
    ClientServices::ClearMessageHandler(SMSG_LOOT_ITEM_NOTIFY);
    ClientServices::ClearMessageHandler(SMSG_LOOT_CLEAR_MONEY);
    ClientServices::ClearMessageHandler(SMSG_LEARNED_SPELL);
    ClientServices::ClearMessageHandler(SMSG_UNLEARNED_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_SUPERCEDED_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_SEND_KNOWN_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_UPDATE_ACTION_BUTTONS);
    ClientServices::ClearMessageHandler(SMSG_GROUP_INVITE);
    ClientServices::ClearMessageHandler(SMSG_GROUP_CANCEL);
    ClientServices::ClearMessageHandler(SMSG_GROUP_DECLINE);
    ClientServices::ClearMessageHandler(SMSG_GROUP_UNINVITE);
    ClientServices::ClearMessageHandler(SMSG_GROUP_SET_LEADER);
    ClientServices::ClearMessageHandler(SMSG_GROUP_DESTROYED);
    ClientServices::ClearMessageHandler(SMSG_PARTY_COMMAND_RESULT);
    ClientServices::ClearMessageHandler(SMSG_GROUP_LIST);
    ClientServices::ClearMessageHandler(SMSG_REAL_GROUP_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_QUEST_LIST_MESSAGE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_INVALID_QUEST);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_QUEST_DETAILS);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_REQUEST_ITEMS);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_OFFER_REWARD_MESSAGE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_QUEST_COMPLETE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_QUEST_FAILED);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_STATUS);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_STATUS_MULTIPLE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_LOG_FULL);
    ClientServices::ClearMessageHandler(SMSG_TRAINER_LIST);
    ClientServices::ClearMessageHandler(SMSG_TRAINER_BUY_FAILED);
    ClientServices::ClearMessageHandler(SMSG_SET_PROFICIENCY);
    ClientServices::ClearMessageHandler(SMSG_RESURRECT_REQUEST);
    ClientServices::ClearMessageHandler(SMSG_PLAYER_SKINNED);
    ClientServices::ClearMessageHandler(SMSG_INSPECT_RESULTS_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_INSPECT_TALENT);
    ClientServices::ClearMessageHandler(SMSG_READ_ITEM_RESULT_OK);
    ClientServices::ClearMessageHandler(SMSG_READ_ITEM_RESULT_FAILED);
    ClientServices::ClearMessageHandler(SMSG_CANCEL_COMBAT);
    ClientServices::ClearMessageHandler(SMSG_TAXI_NODE_STATUS);
    ClientServices::ClearMessageHandler(SMSG_SHOW_TAXI_NODES);
    ClientServices::ClearMessageHandler(SMSG_ACTIVATE_TAXI_REPLY);
    ClientServices::ClearMessageHandler(SMSG_GUILD_INVITE);
    ClientServices::ClearMessageHandler(SMSG_GUILD_DECLINE);
    ClientServices::ClearMessageHandler(SMSG_GUILD_INFO);
    ClientServices::ClearMessageHandler(SMSG_GUILD_EVENT);
    ClientServices::ClearMessageHandler(SMSG_GUILD_COMMAND_RESULT);
    ClientServices::ClearMessageHandler(MSG_SAVE_GUILD_EMBLEM);
    ClientServices::ClearMessageHandler(MSG_TABARDVENDOR_ACTIVATE);
    ClientServices::ClearMessageHandler(SMSG_PETITION_SHOW_LIST);
    ClientServices::ClearMessageHandler(SMSG_PETITION_SHOW_SIGNATURES);
    ClientServices::ClearMessageHandler(SMSG_PETITION_SIGN_RESULTS);
    ClientServices::ClearMessageHandler(MSG_PETITION_DECLINE);
    ClientServices::ClearMessageHandler(SMSG_TURN_IN_PETITION_RESULT);
    ClientServices::ClearMessageHandler(MSG_PETITION_RENAME);
    ClientServices::ClearMessageHandler(SMSG_BIND_POINT_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_BINDZONEREPLY);
    ClientServices::ClearMessageHandler(SMSG_EMOTE);
    ClientServices::ClearMessageHandler(SMSG_PLAYER_BOUND);
    ClientServices::ClearMessageHandler(SMSG_PLAYERBINDERROR);
    ClientServices::ClearMessageHandler(SMSG_NEW_TAXI_PATH);
    ClientServices::ClearMessageHandler(SMSG_PET_NAME_INVALID);
    ClientServices::ClearMessageHandler(SMSG_EXPLORATION_EXPERIENCE);
    ClientServices::ClearMessageHandler(SMSG_PARTY_MEMBER_STATS);
    ClientServices::ClearMessageHandler(SMSG_PARTY_MEMBER_STATS_FULL);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_FAILED);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_FAILED_TIMER);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_COMPLETE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_ADD_KILL);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_ADD_PVP_CREDIT);
    ClientServices::ClearMessageHandler(SMSG_QUEST_CONFIRM_ACCEPT);
    ClientServices::ClearMessageHandler(SMSG_SHOW_BANK);
    ClientServices::ClearMessageHandler(SMSG_BUY_BANK_SLOT_RESULT);
    ClientServices::ClearMessageHandler(SMSG_LEVEL_UP_INFO);
    ClientServices::ClearMessageHandler(MSG_MINIMAP_PING);
    ClientServices::ClearMessageHandler(SMSG_TRIGGER_CINEMATIC);
    ClientServices::ClearMessageHandler(SMSG_ITEM_TIME_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_ITEM_ENCHANT_TIME_UPDATE);
    ClientServices::ClearMessageHandler(MSG_RANDOM_ROLL);
    ClientServices::ClearMessageHandler(SMSG_FISH_NOT_HOOKED);
    ClientServices::ClearMessageHandler(SMSG_FISH_ESCAPED);
    ClientServices::ClearMessageHandler(SMSG_FORCEACTIONSHOW);
    ClientServices::ClearMessageHandler(SMSG_GOD_MODE);
    ClientServices::ClearMessageHandler(SMSG_PETGODMODE);
    ClientServices::ClearMessageHandler(SMSG_IGNORE_REQUIREMENTS_CHEAT);
    ClientServices::ClearMessageHandler(SMSG_IGNORE_DIMINISHING_RETURNS_CHEAT);
    ClientServices::ClearMessageHandler(SMSG_CLEAR_FAR_SIGHT_IMMEDIATE);
    ClientServices::ClearMessageHandler(SMSG_CHAT_WRONG_FACTION);
    ClientServices::ClearMessageHandler(SMSG_CHAT_PLAYER_NOTFOUND);
    ClientServices::ClearMessageHandler(SMSG_CHAT_RESTRICTED);
    ClientServices::ClearMessageHandler(SMSG_CHAT_NOT_IN_PARTY);
    ClientServices::ClearMessageHandler(SMSG_GM_TICKET_GET_SYSTEM_STATUS);
    ClientServices::ClearMessageHandler(SMSG_SPIRIT_HEALER_CONFIRM);
    ClientServices::ClearMessageHandler(MSG_TALENT_WIPE_CONFIRM);
    ClientServices::ClearMessageHandler(SMSG_BINDER_CONFIRM);
    ClientServices::ClearMessageHandler(SMSG_SPELL_EXECUTE_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_MISS_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_DAMAGE_SHIELD);
    ClientServices::ClearMessageHandler(SMSG_SPELL_INSTAKILL_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_NON_MELEE_DAMAGE_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_HEAL_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_ENERGIZE_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_DISPELL_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_STEAL_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_BREAK_LOG);
    ClientServices::ClearMessageHandler(SMSG_RESURRECT_FAILED);
    ClientServices::ClearMessageHandler(SMSG_SPELL_OR_DAMAGE_IMMUNE);
    ClientServices::ClearMessageHandler(MSG_QUEST_PUSH_RESULT);
    ClientServices::ClearMessageHandler(SMSG_DAMAGE_CALC_LOG);
    ClientServices::ClearMessageHandler(SMSG_RAID_GROUP_ONLY);
    ClientServices::ClearMessageHandler(SMSG_INSTANCE_LOCK_WARNING_QUERY);
    ClientServices::ClearMessageHandler(SMSG_LOOT_START_ROLL);
    ClientServices::ClearMessageHandler(SMSG_LOOT_ALL_PASSED);
    ClientServices::ClearMessageHandler(SMSG_LOOT_ROLL_WON);
    ClientServices::ClearMessageHandler(SMSG_LOOT_ROLL);
    ClientServices::ClearMessageHandler(SMSG_LOOT_MASTER_LIST);
    ClientServices::ClearMessageHandler(SMSG_TEST_DROP_RATE_RESULT);
    ClientServices::ClearMessageHandler(SMSG_SUMMON_REQUEST);
    ClientServices::ClearMessageHandler(SMSG_SUMMON_CANCEL);
    ClientServices::ClearMessageHandler(SMSG_PLAY_TIME_WARNING);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_INVITE);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_EVENT);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_COMMAND_RESULT);
    ClientServices::ClearMessageHandler(SMSG_ARENA_ERROR);
    ClientServices::ClearMessageHandler(SMSG_DEATH_RELEASE_LOC);
    ClientServices::ClearMessageHandler(SMSG_FORCED_DEATH_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_TIME_SYNC_REQUEST);
    ClientServices::ClearMessageHandler(SMSG_CROSSED_INEBRIATION_THRESHOLD);
    ClientServices::ClearMessageHandler(SMSG_COMPLAINT_RESULT);
    ClientServices::ClearMessageHandler(SMSG_FEATURE_SYSTEM_STATUS);
    ClientServices::ClearMessageHandler(SMSG_CALENDAR_COMMAND_RESULT);
    ClientServices::ClearMessageHandler(SMSG_REPORT_PVP_AFK_RESULT);
    ClientServices::ClearMessageHandler(SMSG_GROUP_ACTION_THROTTLED);
    ClientServices::ClearMessageHandler(SMSG_SEND_UNLEARN_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_CONVERT_RUNE);
    ClientServices::ClearMessageHandler(SMSG_RESYNC_RUNES);
    ClientServices::ClearMessageHandler(SMSG_ADD_RUNE_POWER);
    ClientServices::ClearMessageHandler(SMSG_BATTLEGROUND_INFO_THROTTLED);
    ClientServices::ClearMessageHandler(SMSG_UPDATE_TALENT_DATA);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_CHANGE_FAILED_QUEUED);
    ClientServices::ClearMessageHandler(SMSG_QUEST_POI_QUERY_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_TOGGLE_XP_GAIN);
    ClientServices::ClearMessageHandler(SMSG_DEBUG_SERVER_GEO);
    ClientServices::ClearMessageHandler(SMSG_QUEST_FORCE_REMOVED);
    ClientServices::ClearMessageHandler(SMSG_CAMERA_SHAKE);
    ClientServices::ClearMessageHandler(SMSG_SOCKET_GEMS);
    ClientServices::ClearMessageHandler(SMSG_COMBAT_LOG_MULTIPLE);
}

void CGPlayer_C::SaveTabard(int32_t emblemStyle, int32_t emblemColor, int32_t borderStyle, int32_t borderColor, int32_t background, WOWGUID npc) {
    if (emblemStyle < 0 || emblemColor < 0 || borderStyle < 0 || borderColor < 0 || background < 0 || emblemStyle >= 170 || emblemColor >= 17 || borderStyle >= 6 || borderColor >= 17 || background >= 51) {
        CGGameUI::DisplayError(ERR_GUILDEMBLEM_INVALID_TABARD_COLORS);
        return;
    }

    WOWGUID none = WOWGUID();
    GuildStats_C* stats = g_guildInfoCache.GetRecord(this->PlayerData().playerGuildid, none, nullptr, nullptr, false);

    if (!stats) {
        CGGameUI::DisplayError(ERR_GUILDEMBLEM_NOGUILD);
        return;
    }

    if (emblemStyle == stats->m_emblemStyle && emblemColor == stats->m_emblemColor && borderStyle == stats->m_borderStyle && borderColor == stats->m_borderColor && background == stats->m_background) {
        CGGameUI::DisplayError(ERR_GUILDEMBLEM_SAME);
        return;
    }

    if (this->PlayerData().playerGuildrank) {
        CGGameUI::DisplayError(ERR_GUILDEMBLEM_NOTGUILDMASTER);
        return;
    }

    if (this->GetCoinage() < GuildGetTabardCost()) {
        CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_SAVE_GUILD_EMBLEM));
    msg.Put(npc.m_guid);
    msg.Put(static_cast<uint32_t>(emblemStyle));
    msg.Put(static_cast<uint32_t>(emblemColor));
    msg.Put(static_cast<uint32_t>(borderStyle));
    msg.Put(static_cast<uint32_t>(borderColor));
    msg.Put(static_cast<uint32_t>(background));
    msg.Finalize();
    ClientServices::Send2(&msg);
    s_tabardSavePending = 1;
    FrameScript_SignalEvent(SCRIPT_EVENT_TABARD_SAVE_PENDING, nullptr);
}

bool CGPlayer_C::LoadGuildTextures(int32_t displayId) {
    ItemDisplayInfoRec rec;

    if (!this->State().m_appearance->m_characterComponent || !g_itemDisplayInfoDB.GetRecord(displayId, &rec) || (this->State().m_appearance->m_characterComponent->m_flags & CCharacterComponent::FLAGS::TABARD_PREVIEW)) {
        return false;
    }

    this->State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_TABARD, displayId, 0);

    if (rec.m_flags & ItemDisplayInfoRec::DISPLAY_FLAGS::GUILD_TABARD) {
        int32_t emblemStyle;
        int32_t emblemColor;
        int32_t borderStyle;
        int32_t borderColor;
        int32_t background;

        if (!GuildGetGuildTabard(this->m_obj->m_guid, this->PlayerData().playerGuildid, CGPlayer_C::TabardDrawCallback, this, emblemStyle, emblemColor, borderStyle, borderColor, background)) {
            return false;
        }

        this->State().m_appearance->m_characterComponent->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
    }

    return true;
}

int32_t Packet_SMSG_GROUP_LIST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t groupType;
    msg->Get(groupType);
    bool isRaid = (groupType & GROUP_TYPE_FLAG_RAID) != 0;
    uint8_t isBattleground = groupType & GROUP_TYPE_FLAG_BATTLEGROUND;
    uint8_t subgroup;
    msg->Get(subgroup);
    uint8_t assignments;
    msg->Get(assignments);
    uint8_t roles;
    msg->Get(roles);
    uint8_t lfgFlags = 0;
    uint32_t lfgSlot = 0;

    if (groupType & GROUP_TYPE_FLAG_LFG) {
        msg->Get(lfgFlags);
        msg->Get(lfgSlot);
    }

    WOWGUID group;
    msg->Get(group.m_guid);
    uint32_t sequence;
    msg->Get(sequence);

    if (group && sequence) {
        if (groupType & GROUP_TYPE_FLAG_BATTLEGROUND) {
            if (CGPlayer_C::s_lastUpdatePVPGroup == group && CGPlayer_C::s_lastUpdatePVPTime && CGPlayer_C::s_lastUpdatePVPSequence >= sequence && static_cast<int32_t>(static_cast<uint32_t>(::time(nullptr)) - CGPlayer_C::s_lastUpdatePVPTime - 60) < 0) {
                msg->m_read = msg->m_size;
                return 1;
            }

            CGPlayer_C::s_lastUpdatePVPGroup = group;
            CGPlayer_C::s_lastUpdatePVPSequence = sequence;
            CGPlayer_C::s_lastUpdatePVPTime = static_cast<uint32_t>(::time(nullptr));
        } else {
            if (CGPlayer_C::s_lastUpdateGroup == group && CGPlayer_C::s_lastUpdateTime && CGPlayer_C::s_lastUpdateSequence >= sequence && static_cast<int32_t>(static_cast<uint32_t>(::time(nullptr)) - CGPlayer_C::s_lastUpdateTime - 60) < 0) {
                msg->m_read = msg->m_size;
                return 1;
            }

            CGPlayer_C::s_lastUpdateGroup = group;
            CGPlayer_C::s_lastUpdateSequence = sequence;
            CGPlayer_C::s_lastUpdateTime = static_cast<uint32_t>(::time(nullptr));
        }
    }

    // A member takes at least 13 bytes of the packet.
    uint32_t memberCount = msg->clampCount(msg->read<uint32_t>(), 13);
    // The raid arrays keep one place for the player: members past them are read and left out of the raid.
    const uint32_t maxOthers = CGRaidInfo::MAX_RAID_MEMBERS - 1;
    WOWGUID oldMembers[CGPartyInfo::MAX_PARTY_MEMBERS] = {};
    WOWGUID partyGuids[CGPartyInfo::MAX_PARTY_MEMBERS] = {};
    BOOL wasInGroup = 0;
    WOWGUID raidGuids[CGRaidInfo::MAX_RAID_MEMBERS] = {};
    uint32_t dungeonDifficulty = CGGameUI::GetCurrentDungeonDifficulty();
    uint32_t raidDifficulty = CGGameUI::GetCurrentRaidDifficulty();
    uint8_t oldRoles = CGPartyInfo::m_playerRole;
    uint32_t oldCount = 0;
    WOWGUID oldLeader = CGPartyInfo::m_leader;
    CGPartyMemberState oldStates[CGPartyInfo::MAX_PARTY_MEMBERS];
    PartyReadyCheckInfo oldReadyChecks[CGPartyInfo::MAX_PARTY_MEMBERS];

    for (uint32_t i = 0; i < CGPartyInfo::MAX_PARTY_MEMBERS; i++) {
        oldMembers[i] = CGGameUI::GetPartyMember(i);

        if (!oldMembers[i]) {
            continue;
        }

        const CGPartyMemberState* state = CGPartyInfo::GetMemberState(i);
        memcpy(&oldStates[i], state, sizeof(CGPartyMemberState));
        CGPartyInfo::GetReadyCheckInfo(&oldReadyChecks[i], i);
        oldCount++;
        wasInGroup = 1;
    }

    CGPartyInfo::RemoveAll(0);

    if (CGRaidInfo::m_numMembers) {
        wasInGroup = 1;
    }

    uint32_t partyCount = 0;
    int32_t joined = 0;
    uint32_t subgroups[CGRaidInfo::MAX_RAID_MEMBERS] = {};
    uint8_t raidFlags[CGRaidInfo::MAX_RAID_MEMBERS] = {};
    uint32_t raidRoles[CGRaidInfo::MAX_RAID_MEMBERS] = {};
    uint8_t online[41] = {};
    char name[48];
    name[0] = '\0';

    for (uint32_t j = 0; j < memberCount; j++) {
        msg->GetString(name, sizeof(name));
        WOWGUID guid;
        msg->Get(guid.m_guid);
        uint8_t memberOnline;
        msg->Get(memberOnline);

        if (j < maxOthers) {
            online[j] = memberOnline;
        }

        uint8_t memberSubgroup;
        msg->Get(memberSubgroup);
        uint8_t memberFlags;
        msg->Get(memberFlags);
        uint8_t memberRoles;
        msg->Get(memberRoles);

        if (guid == ClntObjMgrGetActivePlayer()) {
            continue;
        }

        if (j < maxOthers) {
            subgroups[j] = memberSubgroup;
            raidGuids[j] = guid;
            raidFlags[j] = memberFlags;
            raidRoles[j] = memberRoles;
        }

        if (memberSubgroup != subgroup || partyCount >= CGPartyInfo::MAX_PARTY_MEMBERS) {
            continue;
        }

        partyGuids[partyCount] = guid;
        uint32_t i = CGPartyInfo::MAX_PARTY_MEMBERS;

        if (wasInGroup) {
            for (i = 0; i < CGPartyInfo::MAX_PARTY_MEMBERS; i++) {
                if (oldMembers[i] == guid) {
                    break;
                }
            }

            if (!isRaid && i == CGPartyInfo::MAX_PARTY_MEMBERS) {
                CGGameUI::DisplayError(ERR_JOINED_GROUP_S, name);
                joined = 1;
            }
        } else {
            joined = 1;
        }

        STORM_ASSERT_FATAL(guid != ClntObjMgrGetActivePlayer());

        const CGPartyMemberState* state = nullptr;
        const PartyReadyCheckInfo* readyCheck = nullptr;

        if (i < CGPartyInfo::MAX_PARTY_MEMBERS) {
            state = &oldStates[i];
            readyCheck = &oldReadyChecks[i];
        }

        CGPartyInfo::AddMember(guid, memberOnline != 0, state, memberFlags, memberRoles, readyCheck);
        partyCount++;
    }

    WOWGUID leader;
    msg->Get(leader.m_guid);

    if (!isBattleground) {
        if (isRaid) {
            bool converted = CGPartyInfo::m_realNumMembers && !CGRaidInfo::m_realNumMembers;
            CGRaidInfo::UpdateRealStats(memberCount ? memberCount + 1 : 0, leader);

            if (converted && CGRaidInfo::m_realNumMembers) {
                Script_SendUniqueSignal(SCRIPT_EVENT_PARTY_CONVERTED_TO_RAID);
            }
        } else {
            CGRaidInfo::UpdateRealStats(0, leader);
        }

        CGPartyInfo::UpdateRealStats(partyCount, leader);
    }

    CGPartyInfo::SetLeader(leader);
    CGPartyInfo::SetLfgSlot(lfgSlot);
    CGPartyInfo::SetLfgRestricted((groupType & GROUP_TYPE_FLAG_LFG_RESTRICTED) != 0);
    CGGameUI::UpdateThreatWarningFromCVar();
    Script_SendUniqueSignal(SCRIPT_EVENT_PARTY_MEMBERS_CHANGED);

    if (joined) {
        SI2::PlaySoundKit("igPlayerInviteAccept", nullptr, nullptr, nullptr);

        if (!wasInGroup && leader == ClntObjMgrGetActivePlayer() && name[0]) {
            CGGameUI::DisplayError(ERR_JOINED_GROUP_S, name);
        }
    }

    if (!isRaid) {
        for (uint32_t j = 0; j < CGPartyInfo::MAX_PARTY_MEMBERS; j++) {
            WOWGUID old = oldMembers[j];

            if (!old) {
                continue;
            }

            uint32_t k = 0;
            uint32_t searched = memberCount < std::size(partyGuids) ? memberCount : static_cast<uint32_t>(std::size(partyGuids));

            while (k < searched && partyGuids[k] != old) {
                k++;
            }

            if (k != searched) {
                continue;
            }

            WOWGUID none = WOWGUID();
            NameCache* oldName = g_nameDBCache.GetRecord(old.m_guid, none, nullptr, nullptr, false);

            if (oldName) {
                CGGameUI::DisplayError(ERR_LEFT_GROUP_S, oldName->m_name);
            }

            Unit unit = Unit::Find(old);

            if (unit) {
                const WOWGUID& petGuid = unit.Fields().unitFieldCharm.m_guid ? unit.Fields().unitFieldCharm : unit.Fields().unitFieldSummon;

                if (petGuid && !ClntObjMgrObjectPtr(petGuid, TYPE_UNIT, __FILE__, __LINE__)) {
                    CGGameUI::ClearTarget(petGuid, 1);
                }
            } else {
                CGGameUI::ClearTarget(old, 1);
            }
        }
    }

    if (memberCount) {
        uint8_t lootMethod;
        msg->Get(lootMethod);
        WOWGUID lootMaster;
        msg->Get(lootMaster.m_guid);
        uint8_t lootThreshold;
        msg->Get(lootThreshold);
        uint8_t partyDungeonDifficulty;
        msg->Get(partyDungeonDifficulty);
        uint8_t partyRaidDifficulty;
        msg->Get(partyRaidDifficulty);
        uint8_t dynamicDifficulty;
        msg->Get(dynamicDifficulty);
        CGPartyInfo::m_playerAssignments = assignments;
        CGPartyInfo::m_playerRole = roles;
        CGPartyInfo::m_playerLFGFlags = lfgFlags;
        CGPartyInfo::SetLootMethod(static_cast<LOOT_METHOD>(lootMethod), lootMaster, lootThreshold, wasInGroup == 0);
        CGPartyInfo::m_dungeonDifficulty = partyDungeonDifficulty;
        CGPartyInfo::m_raidDifficulty = partyRaidDifficulty;
        CGPartyInfo::m_dynamicDifficulty = dynamicDifficulty;
    } else {
        CGPartyInfo::ResetLootMethod();
    }

    bool wasRaid = CGRaidInfo::m_numMembers != 0;

    if (isRaid) {
        if (memberCount > maxOthers) {
            memberCount = maxOthers;
        }

        raidGuids[memberCount] = ClntObjMgrGetActivePlayer();
        subgroups[memberCount] = subgroup;
        raidFlags[memberCount] = assignments;
        raidRoles[memberCount] = roles;
        online[memberCount] = 1;
        memberCount++;
        CGRaidInfo::UpdateRoster(raidGuids, subgroups, raidFlags, raidRoles, online, memberCount, isBattleground);
    } else {
        if (CGRaidInfo::m_numMembers || !CGPartyInfo::GetNumPartyMembers()) {
            CGRaidInfo::ClearRoster();
        }

        if (!wasInGroup && memberCount) {
            CDataStore target;
            target.Put(static_cast<uint32_t>(MSG_RAID_TARGET_UPDATE));
            target.Put(static_cast<uint8_t>(255));
            target.Finalize();
            ClientServices::Send2(&target);
        }
    }

    if (wasRaid != (CGRaidInfo::m_numMembers != 0) && ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        CDataStore query;
        query.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_STATUS_MULTIPLE_QUERY));
        query.Finalize();
        ClientServices::Send2(&query);
    }

    if ((!wasInGroup && joined) || (!wasRaid && isRaid)) {
        CGLookingForGroup::JoiningParty();
    }

    CGGameUI::CheckInstanceDifficultyMessages(dungeonDifficulty, raidDifficulty);

    if (oldRoles != CGPartyInfo::m_playerRole) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_ROLES_ASSIGNED, nullptr);
    }

    CGActionBar::UpdateUsable();
    int32_t lost = static_cast<int32_t>(oldCount - partyCount);
    CGRaidInfo::RosterUpdateRefreshReadyCheck(lost > 0 ? lost : 0, oldLeader);
    return 1;
}

int32_t Packet_MSG_SAVE_GUILD_EMBLEM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t result;
    msg->Get(result);

    if (result > 5) {
        return 1;
    }

    if (s_guildEmblemErrors[result] != ERR_MAX_VALUE) {
        CGGameUI::DisplayError(s_guildEmblemErrors[result]);
    }

    s_tabardSavePending = 0;

    if (result) {
        FrameScript_SignalEvent(SCRIPT_EVENT_TABARD_SAVE_PENDING, nullptr);
        return 1;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        g_guildInfoCache.Invalidate(player->PlayerData().playerGuildid);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_GUILDTABARD_UPDATE, nullptr);
    return 1;
}

int32_t Packet_SMSG_GUILD_EVENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t event = 0;
    uint8_t numStrings;
    // The texts the packet does not give are empty, and those past the third are read and dropped.
    char strings[3][1024] = {};
    msg->Get(event);
    msg->Get(numStrings);

    for (uint8_t i = 0; i < numStrings; i++) {
        char extra[1024];
        char* string = i < 3 ? strings[i] : extra;
        msg->GetString(string, sizeof(strings[0]));
        TruncateNewLines(string);
    }

    UIErrors error;
    WOWGUID guid;

    switch (static_cast<GUILD_EVENT>(event)) {
        case GUILD_EVENT_PROMOTION:
            error = ERR_GUILD_PROMOTE_SSS;
            break;

        case GUILD_EVENT_DEMOTION:
            error = ERR_GUILD_DEMOTE_SSS;
            break;

        case GUILD_EVENT_MOTD:
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILD_MOTD, "%s", strings[0]);
            CGGuildInfo::SetMOTD(strings[0]);
            UpdateGuildRoster(1);
            return 1;

        case GUILD_EVENT_JOINED:
            error = ERR_GUILD_JOIN_S;
            msg->Get(guid.m_guid);
            CGAutoCompleteName::AddFlags(guid, AUTOCOMPLETE_FLAG_IN_GUILD | AUTOCOMPLETE_FLAG_ONLINE, 0, strings[0]);
            break;

        case GUILD_EVENT_LEFT:
            error = ERR_GUILD_LEAVE_S;
            msg->Get(guid.m_guid);
            CGAutoCompleteName::RemoveFlags(guid, AUTOCOMPLETE_FLAG_IN_GUILD);
            break;

        case GUILD_EVENT_REMOVED:
            error = ERR_GUILD_REMOVE_SS;
            CGAutoCompleteName::RemoveFlagsByName(strings[0], AUTOCOMPLETE_FLAG_IN_GUILD, true, false);

            if (!SStrCmpUTF8I(ClientServices::GetCharacterName(), strings[0], STORM_MAX_STR)) {
                CGAutoCompleteName::RemoveFlagsFromAllNodes(AUTOCOMPLETE_FLAG_IN_GUILD);
            }

            break;

        case GUILD_EVENT_LEADER_IS:
            error = ERR_GUILD_LEADER_IS_S;
            break;

        case GUILD_EVENT_LEADER_CHANGED:
            error = ERR_GUILD_LEADER_CHANGED_SS;
            break;

        case GUILD_EVENT_DISBANDED:
            error = ERR_GUILD_DISBANDED;
            CGAutoCompleteName::RemoveFlagsFromAllNodes(AUTOCOMPLETE_FLAG_IN_GUILD);
            CGGuildBankInfo::SetGuildBanker(WOWGUID());
            memset(CGGuildBankInfo::m_guildBankTabInfo, 0, sizeof(CGGuildBankInfo::m_guildBankTabInfo));
            break;

        case GUILD_EVENT_RANK_UPDATED: {
            CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

            if (!player) {
                return 1;
            }

            WOWGUID none = WOWGUID();
            GuildStats_C* stats = g_guildInfoCache.GetRecord(player->PlayerData().playerGuildid, none, nullptr, nullptr, false);

            if (!stats) {
                return 1;
            }

            uint32_t rank = SStrToInt(strings[0]);
            char name[64];
            SStrCopy(name, strings[1], sizeof(name));

            if (rank < std::size(stats->m_rankNames)) {
                ScrubString(name, stats->m_rankNames[rank], 16, sizeof(stats->m_rankNames[rank]), SCRUB_FLAG_TRUNCATE_NEWLINES);
            }

            stats->m_numRanks = SStrToInt(strings[2]);
            UpdateGuildRoster(1);

            if (player->PlayerData().playerGuildrank != rank) {
                return 1;
            }

            CGGuildInfo::QueryPermissions();

            if (CGGuildBankInfo::m_banker == WOWGUID()) {
                return 1;
            }

            SendGuildBankQueryTabOpcode(CGGuildBankInfo::m_currentTab);
            return 1;
        }

        case GUILD_EVENT_RANK_COUNT_UPDATED: {
            CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

            if (!player) {
                return 1;
            }

            WOWGUID none = WOWGUID();
            GuildStats_C* stats = g_guildInfoCache.GetRecord(player->PlayerData().playerGuildid, none, nullptr, nullptr, false);

            if (!stats) {
                return 1;
            }

            stats->m_numRanks = SStrToInt(strings[0]);
            UpdateGuildRoster(1);
            return 1;
        }

        case GUILD_EVENT_SIGNED_ON:
            msg->Get(guid.m_guid);
            CGAutoCompleteName::AddFlags(guid, AUTOCOMPLETE_FLAG_ONLINE, 0, strings[0]);

            if (!g_guildMemberNotifyCVar->m_intValue || !SStrCmp(ClientServices::GetCharacterName(), strings[0], STORM_MAX_STR) || FriendList::s_friendList->IsFriend(guid)) {
                return 1;
            }

            CGGameUI::DisplayError(ERR_FRIEND_ONLINE_SS, strings[0], strings[0]);
            return 1;

        case GUILD_EVENT_SIGNED_OFF:
            msg->Get(guid.m_guid);
            CGAutoCompleteName::RemoveFlags(guid, AUTOCOMPLETE_FLAG_ONLINE);

            if (!g_guildMemberNotifyCVar->m_intValue || !SStrCmp(ClientServices::GetCharacterName(), strings[0], STORM_MAX_STR) || FriendList::s_friendList->IsFriend(guid)) {
                return 1;
            }

            CGGameUI::DisplayError(ERR_FRIEND_OFFLINE_S, strings[0]);
            return 1;

        case GUILD_EVENT_BANK_BAG_SLOTS_CHANGED:
            SendGuildBankQueryTabOpcode(CGGuildBankInfo::m_currentTab);
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILDBANKBAGSLOTS_CHANGED, nullptr);
            return 1;

        case GUILD_EVENT_BANK_TAB_ADDED:
            if (CGGuildBankInfo::m_numTabs < MAX_GUILDBANK_TABS) {
                CGGuildBankInfo::m_numTabs++;
            }

            FrameScript_SignalEvent(SCRIPT_EVENT_GUILDBANK_UPDATE_TABS, nullptr);
            return 1;

        case GUILD_EVENT_BANK_TAB_UPDATED:
            CGGuildBankInfo::UpdateTabInfo(static_cast<uint8_t>(SStrToInt(strings[0])), strings[1], strings[2]);
            return 1;

        case GUILD_EVENT_BANK_MONEY_SET: {
            uint64_t money = 0;
            sscanf(strings[0], "%016I64X", &money);
            CGGuildBankInfo::m_money = money;
            CDataStore query;
            query.Put(static_cast<uint32_t>(MSG_GUILD_BANK_MONEY_WITHDRAWN));
            query.Finalize();
            ClientServices::Send2(&query);
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILDBANK_UPDATE_MONEY, nullptr);
            return 1;
        }

        case GUILD_EVENT_BANK_REFRESH: {
            SendGuildBankQueryTabOpcode(CGGuildBankInfo::m_currentTab);
            CDataStore query;
            query.Put(static_cast<uint32_t>(MSG_GUILD_BANK_MONEY_WITHDRAWN));
            query.Finalize();
            ClientServices::Send2(&query);
            return 1;
        }

        case GUILD_EVENT_BANK_TEXT_CHANGED: {
            int32_t tab = atol(strings[0]);
            CGGuildBankInfo::SetTextUpdate(tab, 1);
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILDBANK_TEXT_CHANGED, "%d", tab + 1);
            return 1;
        }

        default:
            error = ERR_GUILD_INTERNAL;
            break;
    }

    // All three texts, whatever the count: the message of the event decides how many it prints.
    CGGameUI::DisplayError(error, strings[0], strings[1], strings[2]);
    UpdateGuildRoster(1);
    return 1;
}

bool CGPlayer_C::IsInFlyableZone(int32_t checkContinent) {
    return IsInFlyableArea() && (!(this->m_obj->m_type & TYPE_PLAYER) || !checkContinent || CGGameUI::m_iCurrentMapID != MAP_NORTHREND || HasSpell(SPELL_ID_COLD_WEATHER_FLYING));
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
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        CGActionBar::UpdateCritter(static_cast<const WOWGUID*>(value)->GetEntry());
        CGActionBar::UpdateCritter(player->Fields().unitFieldCritter.GetEntry());
        CGSpellBook::SendCompanionUpdate(COMPANION_TYPE_CRITTER);
    }

    return 1;
}

int32_t CharmChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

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
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 1;
    }

    if (Units::IsActivePlayer(player)) {
        CGPlayer_C::QueryQuestGiverStatusMultiple();
    }

    int32_t completed = 0;

    for (uint32_t i = 0; i < MAX_DAILY_QUESTS; i++) {
        if (player->PlayerData().m_playerFieldDailyQuests1[i]) {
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
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        CGPlayer_C::QueryQuestGiverStatusMultiple();
    }

    uint32_t tradeMoney = CGTradeInfo::GetPlayerTradeMoney();

    if (!tradeMoney || !player) {
        return 1;
    }

    uint32_t coinage = Units::IsActivePlayer(player) ? player->PlayerData().m_playerFieldCoinage : 0;

    if (tradeMoney > coinage) {
        CGTradeInfo::RemoveMoney(tradeMoney - player->GetCoinage());
    }

    return 1;
}

int32_t OnUpdateRestState(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_EXHAUSTION, nullptr);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        uint32_t state = player->PlayerData().restState;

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
    ClntObjMgrEnumVisibleObjects(TrackingMaskUpdateProc, nullptr);
    return 1;
}

int32_t __stdcall CGPlayer_C::OnBuyFailed(CDataStore* msg) {
    WOWGUID vendor;
    uint32_t itemId;
    uint8_t result;
    msg->Get(vendor.m_guid);
    msg->Get(itemId);
    msg->Get(result);

    if (result == VENDOR_BUY_RESULT::VENDOR_BUY_SOLD_OUT_REFRESH_STOCK && vendor == CGPlayer_C::s_lastVendorListReceived) {
        for (uint32_t i = 0; i < MAX_MERCHANT_ITEMS; i++) {
            if (s_vendorItems[i].m_slot == itemId) {
                s_vendorItems[i].m_maxCount = 0;
                CGMerchantInfo::UpdateItemQuantity(vendor, itemId, 0);
            }
        }
    }

    switch (result) {
        case VENDOR_BUY_RESULT::VENDOR_BUY_SOLD_OUT_REFRESH_STOCK:
        case VENDOR_BUY_RESULT::VENDOR_BUY_SOLD_OUT:
            CGGameUI::DisplayError(ERR_VENDOR_SOLD_OUT);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_NOT_ENOUGH_MONEY:
            CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_HOSTILE:
            CGGameUI::DisplayError(ERR_VENDOR_HATES_YOU);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_TOO_FAR:
            CGGameUI::DisplayError(ERR_VENDOR_TOO_FAR);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_NO_UI_ERROR:
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_MAX_COUNT:
            CGGameUI::DisplayError(ERR_ITEM_MAX_COUNT);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_REQUIRES_RANK:
            CGGameUI::DisplayError(ERR_CANT_EQUIP_RANK);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_REQUIRES_REPUTATION:
            CGGameUI::DisplayError(ERR_CANT_EQUIP_REPUTATION);
            break;

        default:
            CGGameUI::DisplayError(ERR_ITEM_NOT_FOUND);
            break;
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnBuySucceeded(CDataStore* msg) {
    WOWGUID vendor;
    uint32_t slot;
    uint32_t quantity;
    uint32_t count;
    msg->Get(vendor.m_guid);
    msg->Get(slot);
    msg->Get(quantity);
    msg->Get(count);

    if (vendor == CGPlayer_C::s_lastVendorListReceived) {
        CGMerchantInfo::UpdateItemQuantity(vendor, slot, quantity);
    }

    return 1;
}

void CGPlayer_C::ReceiveResurrectRequest(const char* name) {
    if (name && *name && Units::IsDeadOrGhost(this)) {
        CGGameUI::OpenResurrectRequest(name);
    }
}

int32_t __stdcall CGPlayer_C::OnSellResponse(CDataStore* msg) {
    WOWGUID vendor;
    WOWGUID item;
    uint8_t result;
    msg->Get(vendor.m_guid);
    msg->Get(item.m_guid);
    msg->Get(result);

    if (result == VENDOR_SELL_RESULT::VENDOR_SELL_SUCCESS) {
        return 1;
    }

    UIErrors error;

    switch (result) {
        case VENDOR_SELL_RESULT::VENDOR_SELL_ITEM_NOT_FOUND:
            error = ERR_ITEM_NOT_FOUND;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_NOT_INTERESTED:
            error = ERR_VENDOR_NOT_INTERESTED;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_HOSTILE:
            error = ERR_VENDOR_HATES_YOU;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_NOT_OWNER:
            error = ERR_NOT_OWNER;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_NONEMPTY_BAG:
            error = ERR_DESTROY_NONEMPTY_BAG;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_DOESNT_BUY:
            error = ERR_VENDOR_DOESNT_BUY;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_MUST_REPAIR:
            error = ERR_MUST_REPAIR_DURABILITY;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_INTERNAL_BAG_ERROR:
            error = ERR_INTERNAL_BAG_ERROR;
            break;

        default:
            error = ERR_MAX_VALUE;
            break;
    }

    if (error != ERR_MAX_VALUE) {
        Unit unit = Unit::Find(vendor);

        if (unit) {
            CGGameUI::AddErrorMessage(Units::GetFrameScriptText(unit, CGGameUI::GetErrorToken(error), -1), 1);
        }
    }

    if (item) {
        CGGameUI::UnlockItem(item);
    }

    return 1;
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

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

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
        CGPlayer_C::CompleteQuest(guid, quest->m_id);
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

void CGPlayer_C::CheckForQuestItemLoot(uint32_t itemId, uint32_t count, uint32_t totalCount) {
    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return;
    }

    for (uint32_t i = 0; i < MAX_QUESTLOG_QUESTS; i++) {
        PlayerQuestLogEntry* entry = &this->PlayerData().playerQuestLog[i];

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

static void ResurrectNameQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    NameCache* name = g_nameDBCache.GetRecord(CGPlayer_C::s_resurrectOfferer.m_guid, CGPlayer_C::s_resurrectOfferer, nullptr, nullptr, false);

    if (!name) {
        CGPlayer_C::s_resurrectOfferer.m_guid = 0;
        CGPlayer_C::s_resurrectOfferSickness = 0;
        CGPlayer_C::s_resurrectOfferUseTimer = 0;
        return;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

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
    CGPlayer_C::s_resurrectOfferer = offerer;
    CGPlayer_C::s_resurrectOfferSickness = sickness;
    CGPlayer_C::s_resurrectOfferUseTimer = useTimer;
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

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
        player->ReceiveResurrectRequest(record->m_name);
    }

    return 1;
}

void CGPlayer_C::UpdateRepopTimer() {
    STORM_ASSERT_FATAL(this->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    uint8_t bytes = this->PlayerData().m_playerLocalFlags;

    if (bytes & CGPlayerLocalData::LOCAL_FLAG_REPOP_IMMEDIATE) {
        CGGameUI::SetRepopTimeLeft(0);
    } else if ((bytes & CGPlayerLocalData::LOCAL_FLAG_REPOP_DELAY) && !(this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_OUT_OF_BOUNDS)) {
        CGGameUI::SetRepopTimeLeft(360000);
    } else {
        CGGameUI::ClearRepopTime();
    }
}

void CGPlayer_C::OnDeath() {
    if (this->Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
        return;
    }

    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        WOWGUID guid = this->m_obj->m_guid;

        if (CGGameUI::IsInParty(guid)) {
            CGGameUI::DisplayError(ERR_PLAYER_DIED_S, Units::GetUnitName(this, nullptr, 1));
        }

        return;
    }

    this->UpdateRepopTimer();
    CGGameUI::Target(WOWGUID());
    CGGameUI::ClearInteractTarget(CGGameUI::m_interactTarget, 0);
    CGGameUI::CloseLoot(true, false, false);
    Spell_C_CancelPlayerSpells();

    if (this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
        this->HandleRepopRequest(false);
    }
}

void __stdcall CGPlayer_C::HandleActivateTaxiReply(uint32_t code) {
    if (code >= 13) {
        return;
    }

    if (code) {
        CGGameUI::DisplayError(s_taxiReplyErrors[code]);
    } else {
        CGTaxiMap::CloseMap();
    }
}

void __stdcall CGPlayer_C::ShowTaxiNodes(CDataStore* msg) {
    WOWGUID unit;
    uint32_t currentNode = 0;
    uint32_t show = 0;
    msg->Get(show);

    if (show) {
        msg->Get(unit.m_guid);
        msg->Get(currentNode);
    }

    uint64_t* nodeMask = new (__FILE__, __LINE__) uint64_t[CGTaxiMap::m_nodeMaskSize];
    uint32_t knownNodes = 0;

    for (uint32_t i = 0; i < CGTaxiMap::m_nodeMaskSize; i++) {
        uint64_t mask = 0;
        msg->Get(mask);
        nodeMask[i] = mask;

        for (uint32_t bit = 0; bit < 64; bit++) {
            if (mask & (1ull << bit)) {
                knownNodes++;
            }
        }
    }

    if (show) {
        // The map is drawn around the node the character is at: it must be one the client knows.
        if (knownNodes >= 2 && g_taxiNodesDB.GetRecord(currentNode)) {
            CGTaxiMap::SetupMap(unit, currentNode, nodeMask);
        } else {
            CGGameUI::DisplayError(ERR_TAXINOPATHS);
            CGGossipInfo::SetGossip(WOWGUID());
        }
    } else {
        int32_t nodeID = 1;

        for (uint32_t i = 0; i < CGTaxiMap::m_nodeMaskSize; i++) {
            for (uint32_t bit = 0; bit < 64; bit++) {
                TaxiNodesRec* node;

                if ((nodeMask[i] & (1ull << bit)) && (node = g_taxiNodesDB.GetRecord(nodeID))) {
                    ConsolePrintf("[%02d]: %s", nodeID, node->m_Name_lang);
                }

                nodeID++;
            }
        }
    }

    delete[] nodeMask;
}

uint32_t CGPlayer_C::BuildPartyMemberStatsChanges(const CGPartyMemberState* oldState, const CGPartyMemberState* newState) {
    uint32_t changes = newState->m_flags != oldState->m_flags ? CGPartyMemberState::GROUP_UPDATE_FLAG_STATUS : 0;

    if (newState->m_health != oldState->m_health) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_HP;
    }

    if (newState->m_maxHealth != oldState->m_maxHealth) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_HP;
    }

    if (newState->m_powerType != oldState->m_powerType) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_POWER_TYPE;
    }

    if (newState->m_power != oldState->m_power) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_POWER;
    }

    if (newState->m_maxPower != oldState->m_maxPower) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_POWER;
    }

    if (newState->m_level != oldState->m_level) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_LEVEL;
    }

    if (newState->m_zoneID != oldState->m_zoneID) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_ZONE;
    }

    if (newState->m_posX != oldState->m_posX || newState->m_posY != oldState->m_posY) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_POSITION;
    }

    for (uint32_t i = 0; i < MAX_PARTY_MEMBER_AURAS; i++) {
        if (newState->m_auras[i] != oldState->m_auras[i] || newState->m_auraFlags[i] != oldState->m_auraFlags[i]) {
            changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_AURAS;
            break;
        }
    }

    if (newState->m_pet.m_guid != oldState->m_pet.m_guid) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_GUID;
    }

    if (SStrCmp(newState->m_pet.m_name, oldState->m_pet.m_name, STORM_MAX_STR)) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_NAME;
    }

    if (newState->m_pet.m_displayId != oldState->m_pet.m_displayId) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MODEL_ID;
    }

    if (newState->m_pet.m_health != oldState->m_pet.m_health) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_HP;
    }

    if (newState->m_pet.m_maxHealth != oldState->m_pet.m_maxHealth) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_HP;
    }

    if (newState->m_pet.m_powerType != oldState->m_pet.m_powerType) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_POWER_TYPE;
    }

    if (newState->m_pet.m_power != oldState->m_pet.m_power) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_POWER;
    }

    if (newState->m_pet.m_maxPower != oldState->m_pet.m_maxPower) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_POWER;
    }

    for (uint32_t i = 0; i < MAX_PARTY_MEMBER_AURAS; i++) {
        if (newState->m_pet.m_auras[i] != oldState->m_pet.m_auras[i] || newState->m_pet.m_auraFlags[i] != oldState->m_pet.m_auraFlags[i]) {
            changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_AURAS;
            break;
        }
    }

    if (newState->m_vehicleSeatId != oldState->m_vehicleSeatId) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_VEHICLE_SEAT;
    }

    return changes;
}

void CGPlayer_C::DispatchPartyMemberStatsChanges(const WOWGUID& guid, uint32_t changes, const CGPartyMemberState* oldState, const CGPartyMemberState* newState) {
    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_STATUS) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_HEALTH);
        Script_SendUnitSignal(guid, newState->m_powerType + SCRIPT_EVENT_UNIT_MANA);
        changes &= ~(CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_HP | CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_POWER);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_LEVEL) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_LEVEL);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_HP) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_HEALTH);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_HP) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_MAXHEALTH);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_POWER_TYPE) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_DISPLAYPOWER);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_POWER) {
        Script_SendUnitSignal(guid, newState->m_powerType + SCRIPT_EVENT_UNIT_MANA);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_POWER) {
        Script_SendUnitSignal(guid, newState->m_powerType + SCRIPT_EVENT_UNIT_MAXMANA);
    }

    if ((newState->m_flags ^ oldState->m_flags) & CGPartyMemberState::MEMBER_FLAG_PVP_MASK) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_FACTION);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_AURAS) {
        Script_SendUniqueSignal(guid, SCRIPT_EVENT_UNIT_AURA);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_GUID) {
        Unit oldPet = Unit::Find(oldState->m_pet.m_guid);

        if (oldPet) {
            Units::UpdateScriptRegistration(oldPet);
        }

        Unit newPet = Unit::Find(newState->m_pet.m_guid);

        if (newPet) {
            Units::UpdateScriptRegistration(newPet);
        }

        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_PET);
    }

    if (newState->m_pet.m_guid) {
        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_NAME) {
            CGGameUI::UnitNameUpdate(newState->m_pet.m_guid);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MODEL_ID) {
            CGGameUI::UnitModelUpdate(newState->m_pet.m_guid, UI_MODEL_UPDATE_ALL);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_HP) {
            Script_SendUnitSignal(newState->m_pet.m_guid, SCRIPT_EVENT_UNIT_HEALTH);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_HP) {
            Script_SendUnitSignal(newState->m_pet.m_guid, SCRIPT_EVENT_UNIT_MAXHEALTH);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_POWER_TYPE) {
            Script_SendUnitSignal(newState->m_pet.m_guid, SCRIPT_EVENT_UNIT_DISPLAYPOWER);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_POWER) {
            Script_SendUnitSignal(newState->m_pet.m_guid, newState->m_pet.m_powerType + SCRIPT_EVENT_UNIT_MANA);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_POWER) {
            Script_SendUnitSignal(newState->m_pet.m_guid, newState->m_pet.m_powerType + SCRIPT_EVENT_UNIT_MAXMANA);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_AURAS) {
            Script_SendUniqueSignal(newState->m_pet.m_guid, SCRIPT_EVENT_UNIT_AURA);
        }
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_VEHICLE_SEAT) {
        VehicleSeatRec* seat = g_vehicleSeatDB.GetRecord(newState->m_vehicleSeatId);

        if (seat) {
            CVehiclePassenger_C::SendTransitionUIEvents(guid, nullptr, seat, 0, 3);
        } else {
            CVehiclePassenger_C::SendTransitionUIEvents(guid, nullptr, nullptr, 3, 0);
        }
    }
}

int32_t Packet_HandlePartyMemberStats(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t arena = 0;

    if (msgId == SMSG_PARTY_MEMBER_STATS_FULL) {
        msg->Get(arena);
    }

    SmartGUID guid;
    *msg >> guid;

    if (arena) {
        CGBattlefieldInfo::AddArenaOpponent(guid);
    }

    CGPartyMemberState* state = CGPartyMemberStateRepository::GetState(guid);
    CGPartyMemberState oldState;

    if (state) {
        memcpy(&oldState, state, sizeof(CGPartyMemberState));
    } else {
        memset(&oldState, 0, sizeof(CGPartyMemberState));
    }

    CGPartyMemberState newState;

    if (msgId == SMSG_PARTY_MEMBER_STATS_FULL) {
        memset(&newState, 0, sizeof(CGPartyMemberState));
    } else {
        memcpy(&newState, &oldState, sizeof(CGPartyMemberState));
    }

    uint32_t mask;
    msg->Get(mask);

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_STATUS) {
        msg->Get(newState.m_flags);
        WOWGUID member = guid;

        if (newState.m_flags & CGPartyMemberState::MEMBER_FLAG_CONNECTED) {
            CGAutoCompleteName::AddFlags(member, AUTOCOMPLETE_FLAG_ONLINE, 0, nullptr);
        } else {
            CGAutoCompleteName::RemoveFlags(member, AUTOCOMPLETE_FLAG_ONLINE);
        }
    }

    if (!(mask & CGPartyMemberState::GROUP_UPDATE_FLAG_UNKNOWN_31)) {
        newState.m_flags &= ~CGPartyMemberState::MEMBER_FLAG_UNKNOWN_5;
    } else {
        newState.m_flags |= CGPartyMemberState::MEMBER_FLAG_UNKNOWN_5;
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_HP) {
        msg->Get(newState.m_health);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_HP) {
        msg->Get(newState.m_maxHealth);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_POWER_TYPE) {
        msg->Get(newState.m_powerType);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_POWER) {
        msg->Get(newState.m_power);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_POWER) {
        msg->Get(newState.m_maxPower);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_LEVEL) {
        msg->Get(newState.m_level);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_ZONE) {
        msg->Get(newState.m_zoneID);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_POSITION) {
        msg->Get(reinterpret_cast<uint16_t&>(newState.m_posX));
        msg->Get(reinterpret_cast<uint16_t&>(newState.m_posY));
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_AURAS) {
        uint64_t auraMask;
        msg->Get(auraMask);

        for (uint32_t i = 0; i < MAX_PARTY_MEMBER_AURAS; i++) {
            if (auraMask & (static_cast<uint64_t>(1) << i)) {
                msg->Get(reinterpret_cast<uint32_t&>(newState.m_auras[i]));
                msg->Get(newState.m_auraFlags[i]);
            }
        }
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_GUID) {
        msg->Get(newState.m_pet.m_guid.m_guid);

        if (arena && newState.m_pet.m_guid) {
            WOWGUID owner = guid;
            CGBattlefieldInfo::AddArenaOpponentPet(newState.m_pet.m_guid, owner);
        }
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_NAME) {
        msg->GetString(newState.m_pet.m_name, sizeof(newState.m_pet.m_name));
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MODEL_ID) {
        msg->Get(newState.m_pet.m_displayId);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_HP) {
        msg->Get(newState.m_pet.m_health);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_HP) {
        msg->Get(newState.m_pet.m_maxHealth);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_POWER_TYPE) {
        msg->Get(newState.m_pet.m_powerType);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_POWER) {
        msg->Get(newState.m_pet.m_power);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_POWER) {
        msg->Get(newState.m_pet.m_maxPower);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_AURAS) {
        uint64_t auraMask;
        msg->Get(auraMask);

        for (uint32_t i = 0; i < MAX_PARTY_MEMBER_AURAS; i++) {
            if (auraMask & (static_cast<uint64_t>(1) << i)) {
                msg->Get(reinterpret_cast<uint32_t&>(newState.m_pet.m_auras[i]));
                msg->Get(newState.m_pet.m_auraFlags[i]);
            }
        }
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_VEHICLE_SEAT) {
        msg->Get(newState.m_vehicleSeatId);
    }

    uint32_t changes = CGPlayer_C::BuildPartyMemberStatsChanges(&oldState, &newState);
    int32_t index;

    if (CGBattlefieldInfo::GetArenaOpponentIndex(guid, &index) && CGBattlefieldInfo::m_arenaOpponentSeen[index]) {
        changes = CGPartyMemberState::GROUP_UPDATE_FLAG_ALL;

        if (CGBattlefieldInfo::GetArenaOpponentIndex(guid, &index)) {
            CGBattlefieldInfo::m_arenaOpponentSeen[index] = 0;
        }
    }

    if (state) {
        if (state->m_flags & CGPartyMemberState::MEMBER_FLAG_REFER_A_FRIEND) {
            newState.m_flags |= CGPartyMemberState::MEMBER_FLAG_REFER_A_FRIEND;
        }

        memcpy(state, &newState, sizeof(CGPartyMemberState));

        CGPartyMemberState* remote = CGRaidInfo::GetRemoteStats(guid);

        if (remote) {
            memcpy(remote, &newState, sizeof(CGPartyMemberState));
        }
    }

    CGPlayer_C::DispatchPartyMemberStatsChanges(guid, changes, &oldState, &newState);
    return 1;
}

void CGPlayer_C::UpdateGhostStatus() {
    if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST) {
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
    ClntObjMgrEnumVisibleObjects(TrackingMaskUpdateProc, nullptr);
    PlayerNameTriggerColorUpdateAll();
    Units::UpdateReaction(this, false);
}

void CGPlayer_C::TogglePlayerFlag(uint32_t oldFlags) {
    uint32_t changed = oldFlags ^ this->PlayerData().playerFlags;

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_NAME_TAGS_MASK) {
        PlayerNameTriggerNameRegenerate(this->m_nameDesc);

        if (Units::IsActivePlayer(this)) {
            CGChat::m_afk = this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_AFK;
        }
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_PVP_STATUS_MASK) {
        this->SetPvpCooldownTimestamp(oldFlags);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_HIDE_EQUIPMENT_MASK) {
        UpdateModelForUI(this->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
    }

    Script_SendUnitSignal(this->m_obj->m_guid, SCRIPT_EVENT_PLAYER_FLAGS_CHANGED);

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) {
        if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) {
            this->HideHelm();
        } else {
            this->ShowHelm();
        }
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) {
        if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) {
            this->HideCloak();
        } else {
            this->ShowCloak();
        }
    }

    if (this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return;
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_GHOST) {
        this->UpdateGhostStatus();
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_RESTING) {
        if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_RESTING) {
            CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_RESTING);
            CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_HEARTHSTONES);
        }

        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_UPDATE_RESTING, nullptr);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_PVP_DESIRED) {
        const char* text;

        if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_DESIRED) {
            CGGameUI::DisplayError(ERR_PVP_TOGGLE_ON);
            text = FrameScript_GetText("PVP_TOGGLE_ON_VERBOSE", -1, GENDER_NOT_APPLICABLE);
        } else {
            CGGameUI::DisplayError(ERR_PVP_TOGGLE_OFF);
            text = FrameScript_GetText("PVP_TOGGLE_OFF_VERBOSE", -1, GENDER_NOT_APPLICABLE);
        }

        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_PLAY_TIME_MASK) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYTIME_CHANGED, nullptr);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_TAXI_BENCHMARK) {
        if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_TAXI_BENCHMARK) {
            FrameScript_SignalEvent(SCRIPT_EVENT_ENABLE_TAXI_BENCHMARK, nullptr);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_DISABLE_TAXI_BENCHMARK, nullptr);
        }
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_SPELL_RESTRICTIONS_MASK) {
        CGSpellBook::UpdateUsable();
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_NO_XP_GAIN) {
        if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_NO_XP_GAIN) {
            FrameScript_SignalEvent(SCRIPT_EVENT_DISABLE_XP_GAIN, nullptr);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_ENABLE_XP_GAIN, nullptr);
        }
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_LOW_LEVEL_RAID_ENABLED) {
        if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_LOW_LEVEL_RAID_ENABLED) {
            FrameScript_SignalEvent(SCRIPT_EVENT_ENABLE_LOW_LEVEL_RAID, nullptr);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_DISABLE_LOW_LEVEL_RAID, nullptr);
        }
    }
}

static uint32_t s_textEmoteStandStates = 0x10B;

void CGPlayer_C::SendTextEmote(const EmotesTextRec* emote, WOWGUID target) {
    if (!emote || (this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED)) {
        return;
    }

    EmotesRec* rec = g_emotesDB.GetRecord(emote->m_emoteID);

    if (!rec) {
        return;
    }

    int32_t standUp;

    if (!Units::CanPlayEmote(this, rec->m_EmoteFlags, 1, &standUp)) {
        return;
    }

    if (standUp && Units::IsClientControlled(this)) {
        CGGameUI::DisplayError(ERR_NOEMOTEWHILERUNNING);
        return;
    }

    if (Units::GetClientStandState(this) == UNIT_SLEEPING && rec->m_EmoteSpecProc != EMOTESPECPROC_STANDSTATEHANDLER) {
        return;
    }

    if (target == this->m_obj->m_guid) {
        target = WOWGUID();
    }

    Units::SetSheatheState(this, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);

    if (rec->m_EmoteSpecProc == EMOTESPECPROC_STANDSTATEHANDLER && ((1 << rec->m_EmoteSpecProcParam) & s_textEmoteStandStates)) {
        this->ChangeStandState(static_cast<UNITSTANDSTATE>(rec->m_EmoteSpecProcParam));
    } else if (rec->m_animID && Units::CanPlayEmoteAnim(this)) {
        Units::PlayBaseAnimation(this, rec->m_animID, ANIM_PLAY_FLAGS::PLAY_NONE);
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SEND_TEXT_EMOTE));
    msg.Put(static_cast<uint32_t>(emote->m_ID));
    uint32_t sound;

    if (this->Fields().unitFieldNativedisplayid == this->Fields().unitFieldDisplayid) {
        sound = SI2::GetTextEmoteSoundIndex(emote->m_ID, this->Fields().raceID, this->Fields().sex);
    } else {
        uint32_t sex = Units::GetDisplaySex(this);
        uint32_t race = Units::GetDisplayRace(this);
        sound = SI2::GetTextEmoteSoundIndex(emote->m_ID, race, sex);
    }

    msg.Put(sound);
    msg.Put(target.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::StopDance() {
    PlayerDance* dance = this->State().m_dancing.m_dance;

    if (dance) {
        delete[] dance->m_moves;
        dance->m_moves = nullptr;
        delete dance;
    }

    this->State().m_dancing.m_dance = nullptr;
}

void CGPlayer_C::Dance() {
    PlayerDance* dance = this->State().m_dancing.m_dance;

    if (!dance) {
        return;
    }

    int32_t index = this->State().m_dancing.m_danceMoveIndex;

    if (index >= 0 && index < dance->m_count) {
        DanceMovesRec* move = g_danceMovesDB.GetRecord(dance->m_moves[index]);

        if (move) {
            this->PlayDanceMove(move);
        } else {
            char text[512];
            SStrPrintf(text, sizeof(text), "ERROR! danceMovesDB does not have record id %d", dance->m_moves[index]);
            ConsoleWrite(text, ERROR_COLOR);
        }

        return;
    }

    delete[] dance->m_moves;
    dance->m_moves = nullptr;
    delete dance;
    this->State().m_dancing.m_dance = nullptr;

    WDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_STOP_DANCE));
    msg.Put(static_cast<uint8_t>(0));
    msg.Finalize();
    ClientServices::Send2(&msg);
    Units::UpdateBaseAnimation(this, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
}

void CGPlayer_C::StartDance(PlayerDance* dance) {
    STORM_ASSERT_FATAL(!this->State().m_dancing.m_dance);

    this->State().m_dancing.m_dance = dance;
    this->State().m_dancing.m_danceMoveIndex = dance->m_start;
    this->Dance();
}

void CGPlayer_C::DanceMoveComplete() {
    if (Units::IsActivePlayer(this)) {
        WDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SYNC_DANCE));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    this->State().m_dancing.m_danceMoveIndex++;
    this->Dance();
}

static int32_t DanceTimerCallback(const void* data, uint64_t guid, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        player->DanceMoveComplete();
    }

    return 1;
}

void CGPlayer_C::PlayDanceMove(const DanceMovesRec* move) {
    switch (move->m_type) {
        case DANCE_MOVE_ANIMATION:
            Units::PlayBaseAnimation(this, move->m_param, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case DANCE_MOVE_SPELL_VISUAL_KIT: {
            SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(move->m_param);

            if (kit) {
                PlaySpellVisuaKitData data(nullptr, kit, SPELL_VISUAL_KIT_CAST);
                this->PlaySpellVisualKit(data);
            }

            break;
        }

        case DANCE_MOVE_SOUND_KIT: {
            C3Vector position = this->GetPosition();
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (player && (CGPartyInfo::IsMember(this->m_obj->m_guid) || player->Fields().unitFieldTarget == this->m_obj->m_guid || ClntObjMgrGetActivePlayer() == this->m_obj->m_guid)) {
                SI2::PlaySoundKit(move->m_param, &position, nullptr, nullptr, 0, nullptr, 1, 0);
            }

            this->DanceMoveComplete();
            break;
        }

        case DANCE_MOVE_HOLD:
        case DANCE_MOVE_REPEAT: {
            ClientSetTimer(1000 * move->m_param, DanceTimerCallback, this->m_obj->m_guid.m_guid, nullptr);

            if (move->m_type == DANCE_MOVE_REPEAT) {
                // A repeat plays the move before it again: there must be one, and it must be a move that plays.
                PlayerDance* dance = this->State().m_dancing.m_dance;
                int32_t index = this->State().m_dancing.m_danceMoveIndex;
                DanceMovesRec* previous = dance && index > 0 && index < dance->m_count ? g_danceMovesDB.GetRecord(dance->m_moves[index - 1]) : nullptr;

                if (previous && previous->m_type != DANCE_MOVE_REPEAT && previous->m_type != DANCE_MOVE_HOLD) {
                    this->PlayDanceMove(previous);
                }
            }

            break;
        }

        default:
            break;
    }
}

void CGPlayer_C::DanceMoveAnimComplete() {
    PlayerDance* dance = this->State().m_dancing.m_dance;

    if (!dance) {
        return;
    }

    int32_t index = this->State().m_dancing.m_danceMoveIndex;
    DanceMovesRec* move = index >= 0 && index < dance->m_count ? g_danceMovesDB.GetRecord(dance->m_moves[index]) : nullptr;
    DanceMovesRec* previous = move && move->m_type == DANCE_MOVE_REPEAT && index > 0 ? g_danceMovesDB.GetRecord(dance->m_moves[index - 1]) : nullptr;

    if (previous && previous->m_type != DANCE_MOVE_REPEAT && previous->m_type != DANCE_MOVE_HOLD) {
        this->PlayDanceMove(previous);
    } else {
        this->DanceMoveComplete();
    }
}

void CGPlayer_C::DestructActivePlayer() {
    STORM_ASSERT_FATAL(this->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    if (ClntObjMgrGetPlayerType() != PLAYER_BOT) {
        if (this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) {
            CGGameUI::SetRegenEnabled(1);
        }

        CGGameUI::LeaveWorld();
    }

    this->ExitAutoCombatMode();
    s_visibleAuraEffectDisplay = 0;
    s_visibleAuraEffectFlags = 0;
}

void PlayerBase::Disable(CGObject_C& object) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(&object);

    int32_t guildId = player->PlayerData().playerGuildid;

    if (guildId) {
        WOWGUID none = WOWGUID();

        if (!g_guildInfoCache.GetRecord(guildId, none, nullptr, nullptr, false)) {
            g_guildInfoCache.CancelCallback(player->PlayerData().playerGuildid, PlayerNameGuildCallback, player);
            g_guildInfoCache.CancelCallback(player->PlayerData().playerGuildid, CGPlayer_C::TabardDrawCallback, player);
        }
    }

    if (Units::IsActivePlayer(player)) {
        player->UnsetActiveMirrorHandlers();
        CGGameUI::CancelMirrorTimers();
        CGGameUI::LeaveWorld();
    }

    CGPartyInfo::EnableMember(player, 0);
    CGRaidInfo::EnableMember(player, 0);

    if (player->m_obj->m_guid == CGPetitionInfo::m_petitionItem) {
        CGPetitionInfo::SetPetition(WOWGUID(), 0, WOWGUID());
    }

    UnitBase::Disable(object);
    PlayerDance* dance = player->State().m_dancing.m_dance;

    if (dance) {
        delete[] dance->m_moves;
        dance->m_moves = nullptr;
        delete dance;
    }

    player->State().m_dancing.m_dance = nullptr;

    if (s_inspectData && s_inspectData->m_guid == player->m_obj->m_guid) {
        s_inspectData->m_guid = WOWGUID();
    }
}

CGPlayer_C::~CGPlayer_C() {
    this->State().m_knowledge.m_tradeSkillLines.InternalClear(0);
    this->State().m_knowledge.m_proficiencySpells.InternalClear(0);
    this->State().m_items.m_pendingItemExpirations.Clear();

    if (!(this->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLED)) {
        CGPartyInfo::EnableMember(this, 0);
        CGRaidInfo::EnableMember(this, 0);
    }

    int32_t guildId = this->PlayerData().playerGuildid;

    if (guildId) {
        WOWGUID none = WOWGUID();

        if (!g_guildInfoCache.GetRecord(guildId, none, nullptr, nullptr, false)) {
            g_guildInfoCache.CancelCallback(this->PlayerData().playerGuildid, PlayerNameGuildCallback, this);
            g_guildInfoCache.CancelCallback(this->PlayerData().playerGuildid, CGPlayer_C::TabardDrawCallback, this);
        }
    }

    if (Units::IsActivePlayer(this)) {
        this->DestructActivePlayer();
    }

    PlayerDance* dance = this->State().m_dancing.m_dance;

    if (dance) {
        delete[] dance->m_moves;
        dance->m_moves = nullptr;
        delete dance;
    }

    this->State().m_dancing.m_dance = nullptr;

    // From here on it is a unit like the others.
    this->m_behaviour = &g_unitBehaviour;
    Units::Dying(this);
}

int32_t PlayerBase::GetSpellCastingTime(const CGObject_C& object, const SpellRec* spell) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    if (!spell) {
        return 0;
    }

    SpellCastTimesRec* castTime = g_spellCastTimesDB.GetRecord(spell->m_castingTimeIndex);

    if (!castTime) {
        return 0;
    }

    int32_t time = castTime->m_base + castTime->m_perLevel * static_cast<int32_t>(static_cast<uint32_t>(Units::GetSpellRank(player, spell)) / 5 - spell->m_baseLevel);

    if (time < castTime->m_minimum) {
        time = castTime->m_minimum;
    }

    if (Units::IsActivePlayer(player)) {
        Spell_C_ModifySpellValue(spell, time, SPELLMOD_CASTING_TIME);
    }

    if (!(spell->m_attributes & (SPELL_ATTR0::SPELL_ATTR0_IS_ABILITY | SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL)) && !(spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_IGNORE_CASTER_MODIFIERS) && time > 0) {
        const CGUnitData* fields = &player->Fields();

        if (fnotequal(fields->unitModCastSpeed, 1.0f)) {
            time = static_cast<int32_t>(time * fields->unitModCastSpeed);
        }
    }

    if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        time += SPELL_RANGED_CAST_TIME_EXTRA_MS;
    }

    return time <= 0 ? 0 : time;
}

int32_t PlayerBase::GetSpellRank(const CGObject_C& object, const SpellRec* spell) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    SpellRec weaponSpell;
    const SpellRec* rankSpell = spell;
    int32_t spellId = const_cast<CGPlayer_C*>(player)->SpellUsesWeaponSkill(spell);

    if (spellId != spell->m_ID) {
        if (!g_spellDB.GetRecord(spellId, &weaponSpell)) {
            return 0;
        }

        rankSpell = &weaponSpell;
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(player->Fields().raceID, player->Fields().classId, spellId);

    if (!ability) {
        return 0;
    }

    int32_t rank = player->GetSkillRank(ability->m_skillLine);
    int32_t maxLevel = rankSpell->m_maxLevel;

    if (maxLevel > 0 && rank >= 5 * maxLevel) {
        rank = 5 * maxLevel;
    }

    if (rank < 0) {
        rank = 0;
    }

    return rank;
}

void PlayerBase::GetDefenseSkillRank(const CGObject_C& object, int32_t& rank, int32_t& bonus) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    int32_t defenseSpell = s_defenseSpellId;
    bonus = 0;
    rank = 0;
    SkillLineAbilityRec* ability = SpellTableLookupAbility(player->Fields().raceID, player->Fields().classId, defenseSpell);

    if (ability && ability->m_spell == s_defenseSpellId) {
        player->GetExpandedSkillRank(ability->m_skillLine, rank, bonus);
    }

    bonus += static_cast<int32_t>(const_cast<CGPlayer_C*>(player)->GetCombatRatingPct(COMBAT_RATING::CR_DEFENSE_SKILL) - 0.5f);
}

void PlayerBase::GetAttackSkillRank(const CGObject_C& object, int32_t hand, int32_t& rank, int32_t& bonus) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    bonus = 0;
    rank = 0;
    int32_t skillSpell = 0;

    if (hand < 3) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(player, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);
        uint32_t subclass;

        if (!item) {
            subclass = ClientDBGetUnarmedWeapon();
        } else if (item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            subclass = item->m_subclassID;
        } else {
            subclass = 0xFFFFFFFF;
        }

        if (subclass < s_weaponSkills.Count()) {
            skillSpell = s_weaponSkills.m_data[subclass];
        }
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(player->Fields().raceID, player->Fields().classId, skillSpell);

    if (ability && ability->m_spell == skillSpell) {
        player->GetExpandedSkillRank(ability->m_skillLine, rank, bonus);
    }

    CGPlayer_C* self = const_cast<CGPlayer_C*>(player);
    bonus += static_cast<int32_t>(self->GetCombatRatingPct(COMBAT_RATING::CR_WEAPON_SKILL) - 0.5f);

    if (hand == 0) {
        bonus += static_cast<int32_t>(self->GetCombatRatingPct(COMBAT_RATING::CR_WEAPON_SKILL_MAINHAND) - 0.5f);
    } else if (hand == 1) {
        bonus += static_cast<int32_t>(self->GetCombatRatingPct(COMBAT_RATING::CR_WEAPON_SKILL_OFFHAND) - 0.5f);
    }
}

const CGUnitVirtualItem* PlayerBase::GetVirtualItem(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    VisibleItem_C* item = nullptr;

    if (slot == VIRTUAL_MONSTER_SLOT_MAINHAND) {
        if (!ignoreDisarm && Units::IsDisarmed(player, 0)) {
            return nullptr;
        }

        item = &player->PlayerData().playerVisibleItems[INVSLOT_MAINHAND];
    } else if (slot == VIRTUAL_MONSTER_SLOT_OFFHAND) {
        if (!ignoreDisarm && Units::IsDisarmed(player, 1)) {
            return nullptr;
        }

        item = &player->PlayerData().playerVisibleItems[INVSLOT_OFFHAND];
    } else if (slot == VIRTUAL_MONSTER_SLOT_RANGED) {
        if (!ignoreDisarm && (player->Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED)) {
            return nullptr;
        }

        item = &player->PlayerData().playerVisibleItems[INVSLOT_RANGED];
    }

    if ((ignoreDisarm || (item && item->m_itemId > 0)) && item && abs(item->m_itemId)) {
        CGUnitVirtualItem* virtualItem = &const_cast<CGPlayer_C*>(player)->State().m_items.m_virtualItems[slot];
        virtualItem->m_classID = item->GetClassID();
        virtualItem->m_subclassID = item->GetSubtypeID();
        virtualItem->m_material = item->GetMaterial();
        virtualItem->m_inventoryType = item->GetInventoryType();
        virtualItem->m_sheatheType = item->GetSheatheType();
        virtualItem->m_soundOverrideSubclassID = item->GetSoundOverrideSubclassID();
        return virtualItem;
    }

    return nullptr;
}

uint32_t PlayerBase::GetVirtualItemDisplayID(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    VisibleItem_C* item;

    if (slot == VIRTUAL_MONSTER_SLOT_MAINHAND) {
        if (Units::IsDisarmed(player, 0)) {
            return 0;
        }

        item = &player->PlayerData().playerVisibleItems[INVSLOT_MAINHAND];
    } else if (slot == VIRTUAL_MONSTER_SLOT_OFFHAND) {
        if (Units::IsDisarmed(player, 1)) {
            return 0;
        }

        item = &player->PlayerData().playerVisibleItems[INVSLOT_OFFHAND];
    } else if (slot == VIRTUAL_MONSTER_SLOT_RANGED) {
        item = &player->PlayerData().playerVisibleItems[INVSLOT_RANGED];
    } else {
        return 0;
    }

    return item ? item->GetDisplayID() : 0;
}

void PlayerBase::OnSpellEffectClear(CGObject_C& object, CEffect* effect) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(&object);

    bool updateAnimation = effect->m_kitRec && effect->m_kitRec->m_animID > 0 && (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION);
    ObjectBase::OnSpellEffectClear(object, effect);

    if (updateAnimation) {
        Units::UpdateBaseAnimation(player, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }
}

static uint32_t s_talentWipeCost;

int32_t CGPlayer_C::OnSignedResults(CDataStore* msg) {
    WOWGUID petition;
    msg->Get(petition.m_guid);
    WOWGUID signer;
    msg->Get(signer.m_guid);
    uint32_t result;
    msg->Get(result);

    if (signer != this->m_obj->m_guid) {
        CGPetitionInfo::AddSignature(petition, signer);
        return 1;
    }

    switch (static_cast<PETITION_SIGN_RESULT>(result)) {
        case PETITION_SIGN_SUCCESS:
            CGGameUI::DisplayError(ERR_PETITION_SIGNED);
            FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_CLOSED, nullptr);
            break;
        case PETITION_SIGN_ALREADY_SIGNED:
            CGGameUI::DisplayError(ERR_PETITION_ALREADY_SIGNED);
            break;
        case PETITION_SIGN_IN_GUILD:
            CGGameUI::DisplayError(ERR_PETITION_IN_GUILD);
            break;
        case PETITION_SIGN_CREATOR:
            CGGameUI::DisplayError(ERR_PETITION_CREATOR);
            break;
        case PETITION_SIGN_NOT_SAME_SERVER:
            CGGameUI::DisplayError(ERR_PETITION_NOT_SAME_SERVER);
            break;
        case PETITION_SIGN_FULL:
            CGGameUI::DisplayError(ERR_PETITION_FULL);
            break;
        case PETITION_SIGN_ALREADY_SIGNED_OTHER:
            CGGameUI::DisplayError(ERR_PETITION_ALREADY_SIGNED_OTHER);
            break;
        case PETITION_SIGN_RESTRICTED_ACCOUNT:
            CGGameUI::DisplayError(ERR_PETITION_RESTRICTED_ACCOUNT);
            break;
        default:
            ConsoleWrite("Petition error", DEFAULT_COLOR);
            break;
    }

    return 1;
}

int32_t __stdcall CGPlayer_C::OnTrainerList(CDataStore* msg) {
    WOWGUID trainer;
    msg->Get(trainer.m_guid);
    uint32_t type;
    msg->Get(type);
    uint32_t count;
    msg->Get(count);

    // A service takes 38 bytes of the packet: a list that claims more of them than the packet holds is dropped.
    if (count > msg->clampCount(count, 38)) {
        msg->fail();
        return 1;
    }

    std::vector<int32_t> spellIds(count);
    std::vector<uint8_t> states(count);
    std::vector<int32_t> moneyCosts(count);
    std::vector<int32_t> talentCosts(count);
    std::vector<int32_t> professionCosts(count);
    std::vector<uint8_t> levelReqs(count);
    std::vector<int32_t> skillReqs(count);
    std::vector<int32_t> skillRankReqs(count);
    std::vector<int32_t> stepSpells(count);
    std::vector<int32_t> abilityReqs0(count);
    std::vector<int32_t> abilityReqs1(count);
    std::vector<int32_t> abilityReqs2(count);

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(reinterpret_cast<uint32_t&>(spellIds[i]));
        msg->Get(states[i]);
        msg->Get(reinterpret_cast<uint32_t&>(moneyCosts[i]));
        msg->Get(reinterpret_cast<uint32_t&>(talentCosts[i]));
        msg->Get(reinterpret_cast<uint32_t&>(professionCosts[i]));
        msg->Get(levelReqs[i]);
        msg->Get(reinterpret_cast<uint32_t&>(skillReqs[i]));
        msg->Get(reinterpret_cast<uint32_t&>(skillRankReqs[i]));
        stepSpells[i] = 0;
        msg->Get(reinterpret_cast<uint32_t&>(abilityReqs0[i]));
        msg->Get(reinterpret_cast<uint32_t&>(abilityReqs1[i]));
        msg->Get(reinterpret_cast<uint32_t&>(abilityReqs2[i]));

        // The state of a service is counted in a table with one place for each state.
        if (states[i] >= NUM_TRAINER_SERVICE_TYPES) {
            msg->fail();
            return 1;
        }
    }

    char greeting[2048];
    msg->GetString(greeting, sizeof(greeting));
    const int32_t* pointCosts[2] = { talentCosts.data(), professionCosts.data() };
    const int32_t* abilityReqs[3] = { abilityReqs0.data(), abilityReqs1.data(), abilityReqs2.data() };

    if (trainer == s_lastTrainerRequest || trainer == CGGossipInfo::s_gossip) {
        CGClassTrainer::SetTrainer(trainer, static_cast<TRAINER_TYPE>(type));
        CGClassTrainer::AddServices(count, spellIds.data(), moneyCosts.data(), pointCosts, levelReqs.data(), skillReqs.data(), skillRankReqs.data(), stepSpells.data(), abilityReqs, states.data(), greeting);
    }

    return 1;
}

void CGPlayer_C::TabardDrawCallback(int32_t guildID, const WOWGUID& guid, void* param, bool success) {
    if (!guildID || !success) {
        return;
    }

    WOWGUID none = WOWGUID();

    if (!g_guildInfoCache.GetRecord(guildID, none, nullptr, nullptr, false)) {
        return;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    int32_t emblemStyle;
    int32_t emblemColor;
    int32_t borderStyle;
    int32_t borderColor;
    int32_t background;

    if (GuildGetGuildTabard(guid, guildID, nullptr, nullptr, emblemStyle, emblemColor, borderStyle, borderColor, background) && player->State().m_appearance->m_characterComponent) {
        player->State().m_appearance->m_characterComponent->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
    }
}

void __stdcall CGPlayer_C::ReadItemResult(NETMESSAGE msgId, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    if (msgId == SMSG_READ_ITEM_RESULT_OK) {
        Item item = Item::Find(guid);

        if (!item) {
            return;
        }

        Items::SetTranslated(item);
        CGItemText::DisplayText(guid, 1);
        return;
    }

    uint8_t result;
    msg->Get(result);

    if (!result) {
        CGItemText::DisplayText(guid, 1);
    } else if (result == 1) {
        CGItemText::DisplayText(guid, 0);
        uint32_t delay;
        msg->Get(delay);
        FrameScript_SignalEvent(SCRIPT_EVENT_ITEM_TEXT_TRANSLATION, "%f", delay * 0.001);
    } else if (guid == CGItemText::m_itemGUID) {
        FrameScript_SignalEvent(SCRIPT_EVENT_ITEM_TEXT_CLOSED, nullptr);
    }
}

bool CGPlayer_C::ReportBagItemSubtypeMismatch(uint8_t bag) {
    if (bag == INVENTORY_BAG_PLAYER) {
        return false;
    }

    WOWGUID guid = bag < this->State().m_items.m_bag.m_numSlots ? this->State().m_items.m_bag.m_slots[bag] : WOWGUID();
    Item item = Item::Find(guid);

    if (!item || !Items::GetBagFamily(item)) {
        return false;
    }

    int32_t index = CMath::fint_n(CMath::log2_(static_cast<float>(Items::GetBagFamily(item)))) + 1;

    if (!index) {
        return false;
    }

    ItemBagFamilyRec* family = g_itemBagFamilyDB.GetRecord(index);

    if (!family) {
        return false;
    }

    CGGameUI::DisplayError(ERR_WRONG_BAG_TYPE_SUBCLASS, family->m_name);
    return true;
}

void CGPlayer_C::StartGiftWrap(Item item) {
    s_giftWrapItem = item.Guid();
    CGGameUI::LockItem(s_giftWrapItem);
    CursorSetResetMode(CAST_CURSOR);
    CursorSetMode(CAST_CURSOR);
}

void CGPlayer_C::UpdateObjComponentVisuals(const VisibleItem_C* item, MODEL_ATTACHMENT_ID link) {
    int32_t visual = const_cast<VisibleItem_C*>(item)->GetItemEnchantmentVisualID();

    if (visual == -1) {
        return;
    }

    for (CM2Model* model = this->m_worldModel->m_attachList; model; model = model->m_attachNext) {
        if (model->m_attachmentId == static_cast<uint32_t>(link)) {
            CCharacterComponent::ComponentUtilAddItemVisual(model, visual);
            CGGameUI::UnitModelUpdate(this->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
            return;
        }
    }
}

void CGPlayer_C::HandleSkinning(CGObject_C* object, bool autoInteract, bool updateAutoLoot) {
    float minRange;
    float maxRange;
    Spell_C::GetSpellRange(this, CGSpellBook::GetSkinningSpell(object), &minRange, &maxRange, object);
    C3Vector target = object->GetPosition();
    C3Vector position = this->GetPosition();
    float dx = position.x - target.x;
    float dy = position.y - target.y;
    float dz = position.z - target.z;

    if (maxRange * maxRange <= dx * dx + dz * dz + dy * dy && autoInteract) {
        Units::SetTrackingTarget(this, object->m_obj->m_guid, TRACKTYPE_SKIN);
    } else {
        Spell_C::CastSpell(CGSpellBook::GetSkinningSpell(object), nullptr, object->m_obj->m_guid, false);
    }

    if (updateAutoLoot) {
        this->State().m_looting.m_autoLoot = CGGameUI::IsAutoLooting() != 0;

        if (this->State().m_looting.m_autoLoot && this->State().m_looting.m_lootTarget) {
            CGLootInfo::DoAutoLoot(0);
        }
    }
}

int32_t CGPlayer_C::XRayVisionEffectProc(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit || !Units::UsesNpcBakedTexture(unit)) {
        return 1;
    }

    CCharacterComponent* component = unit.State().m_appearance->m_characterComponent;

    if (component) {
        component->RemoveItemBySlot(INVSLOT_HEAD);
        component->RemoveItemBySlot(INVSLOT_SHOULDER);
    }

    Units::FreeComponent(unit);
    const SpellRec* spell = static_cast<const SpellRec*>(param);

    if (!spell) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (visual) {
        SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_targetImpactKit);

        if (kit) {
            PlaySpellVisuaKitData data(spell, kit, SPELL_VISUAL_KIT_TARGET_IMPACT);
            unit->PlaySpellVisualKit(data);
        }
    }

    return 1;
}

int32_t CGPlayer_C::OnItemRefundResult(CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);
    uint32_t result;
    msg->Get(result);

    if (guid) {
        ClntObjMgrObjectPtr(guid, TYPE_ITEM, __FILE__, __LINE__);
    }

    if (result) {
        char text[256];

        if (result == ITEM_REFUND_RESULT_INV_FULL) {
            CGGameUI::DisplayError(ERR_INV_FULL);
        } else if (result == ITEM_REFUND_RESULT_CURRENCY_FULL) {
            CGGameUI::DisplayError(ERR_CURRENCY_FULL);
        } else {
            CGChat::AddChatMessage(FrameScript_GetText("UNABLE_TO_REFUND_ITEM", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }

        SStrPrintf(text, sizeof(text), "Item purchase refund error code %d", result);
        ConsoleWrite(text, ERROR_COLOR);
        return 1;
    }

    int32_t money;
    msg->Get(reinterpret_cast<uint32_t&>(money));
    int32_t honor;
    msg->Get(reinterpret_cast<uint32_t&>(honor));
    int32_t arena;
    msg->Get(reinterpret_cast<uint32_t&>(arena));
    int32_t items[MAX_ITEM_EXTENDED_COST_ITEMS];
    int32_t counts[MAX_ITEM_EXTENDED_COST_ITEMS];

    for (uint32_t i = 0; i < MAX_ITEM_EXTENDED_COST_ITEMS; i++) {
        msg->Get(reinterpret_cast<uint32_t&>(items[i]));
        msg->Get(reinterpret_cast<uint32_t&>(counts[i]));
    }

    char text[3000];
    SStrPrintf(text, sizeof(text), FrameScript_GetFormat("ITEM_REFUND_MSG", -1, GENDER_NOT_APPLICABLE));
    CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);

    if (money > 0) {
        GetCurrencyText(money, text, sizeof(text), ", ");
        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    if (honor > 0) {
        uint32_t current = this->PlayerData().m_playerFieldHonorCurrency;

        if (current + honor <= MAX_HONOR_CURRENCY) {
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), honor, FrameScript_GetText("HONOR_POINTS", -1, GENDER_NOT_APPLICABLE));
        } else {
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), MAX_HONOR_CURRENCY - current, FrameScript_GetText("HONOR_POINTS", -1, GENDER_NOT_APPLICABLE));
        }

        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    if (arena > 0) {
        uint32_t current = this->PlayerData().m_playerFieldArenaCurrency;

        if (current + arena <= MAX_ARENA_CURRENCY) {
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), arena, FrameScript_GetText("ARENA_POINTS", -1, GENDER_NOT_APPLICABLE));
        } else {
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), MAX_ARENA_CURRENCY - current, FrameScript_GetText("ARENA_POINTS", -1, GENDER_NOT_APPLICABLE));
        }

        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    for (uint32_t i = 0; i < MAX_ITEM_EXTENDED_COST_ITEMS; i++) {
        if (counts[i] <= 0) {
            continue;
        }

        WOWGUID none = WOWGUID();
        ItemStats_C* stats = g_itemDBCache.GetRecord(items[i], none, nullptr, nullptr, false);

        if (!stats) {
            continue;
        }

        const char* name = stats->m_name[FrameScript_GetPluralIndex(counts[i])];

        if (!name || !*name) {
            name = stats->m_name[0];
        }

        SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), counts[i], name);
        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    return 1;
}

int32_t OnUpdatePlayerRuneRegen(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 1;
    }

    float rate = *static_cast<const float*>(value);
    uint32_t type = (offset - 0x1214) >> 2;
    uint32_t predicted = CGRuneInfo::GetPredictedRunes();
    float current = player->GetRuneRegen(type);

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

void CGPlayer_C::TalkToTalentMaster(const WOWGUID& guid, uint32_t cost) {
    WOWGUID target = guid ? guid : s_talentMaster;
    Unit unit = Unit::Find(target);

    if (!unit) {
        return;
    }

    C3Vector position = this->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dy = unitPosition.y - position.y;
    float dx = unitPosition.x - position.x;
    float reach = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    if (reach * reach < dx * dx + dy * dy + (unitPosition.z - position.z) * (unitPosition.z - position.z)) {
        return;
    }

    if (guid) {
        s_talentMaster = guid;
        s_talentWipeCost = cost;
        FrameScript_SignalEvent(SCRIPT_EVENT_CONFIRM_TALENT_WIPE, "%d", cost);
    } else if (s_talentWipeCost <= this->GetCoinage()) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(MSG_TALENT_WIPE_CONFIRM));
        msg.Put(s_talentMaster.m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
    } else {
        CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
    }
}

void CGPlayer_C::TurnOffGuildTabardPurchase() {
    if (this->State().m_appearance->m_characterComponent) {
        this->State().m_appearance->m_characterComponent->TurnOffGuildTabardPurchase();
    }

    CGBag_C* bag = this->GetBag();

    if (!bag) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    WOWGUID tabard = bag->m_numSlots > INVSLOT_TABARD ? bag->m_slots[INVSLOT_TABARD] : WOWGUID();
    Item item = Item::Find(tabard);

    if (item && Items::GetInventoryType(item) == INVTYPE_TABARD) {
        int32_t displayId = Items::GetDisplayID(item);

        if (displayId) {
            this->LoadGuildTextures(displayId);
        }
    }

    CGGameUI::UnitModelUpdate(this->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
}

void CGPlayer_C::SetAFK(const char* message) {
    const char* text = message;

    if (!text || !*text) {
        text = FrameScript_GetText("DEFAULT_AFK_MESSAGE", -1, GENDER_NOT_APPLICABLE);
    }

    if (!CGChat::m_afk) {
        if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DND) {
            CGChat::AddChatMessage(FrameScript_GetText("CLEARED_DND", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }

        char buffer[3000];
        SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("MARKED_AFK_MESSAGE", -1, GENDER_NOT_APPLICABLE), text);
        CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        CGChat::m_afk = 1;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_MESSAGECHAT));
    msg.Put(static_cast<uint32_t>(23));
    msg.Put(static_cast<uint32_t>(0));
    msg.PutString(text);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::OpenWrappedItem(Item item) {
    uint8_t bag;
    uint8_t slot;

    if (!this->GetPackAndSlot(item, &bag, &slot)) {
        return;
    }

    SI2::PlaySoundKit("UnwrapGift", nullptr, nullptr, nullptr);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_OPEN_ITEM));
    msg.Put(bag);
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPlayer_C::EquipItem(Item item) {
    if (!item || !this->State().m_appearance->m_characterComponent || Items::GetDisplayID(item) <= 0) {
        return;
    }

    VisibleItem_C visible;
    visible.m_itemId = item.Entry();
    visible.m_enchantment[0] = 0;
    visible.m_enchantment[1] = 0;

    for (int32_t i = EQUIPPED_FIRST; i <= EQUIPPED_LAST; i++) {
        if (!((1 << i) & 0x7C3FD)) {
            continue;
        }

        WOWGUID slotGuid = i < this->State().m_items.m_bag.m_numSlots ? this->State().m_items.m_bag.m_slots[i] : WOWGUID();

        if (slotGuid == item.Guid()) {
            this->EquipVisibleItem(&visible, i);
        }
    }
}

void CGPlayer_C::FillPartyMemberState(CGPartyMemberState* state) {
    state->m_flags = CGPartyMemberState::MEMBER_FLAG_CONNECTED;

    if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST) {
        state->m_flags = CGPartyMemberState::MEMBER_FLAG_CONNECTED_GHOST;
    }

    if (this->Fields().pvpFlags & UNIT_PVP_FLAG_PVP) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_PVP;
    }

    if (this->Fields().pvpFlags & UNIT_PVP_FLAG_FFA) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_PVP_FFA;
    }

    if (this->Fields().unitFieldHealth <= 0) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_DEAD;
    }

    if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_AFK) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_AFK;
    }

    if (this->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DND) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_DND;
    }

    if (this->Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_REFER_A_FRIEND) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_REFER_A_FRIEND;
    }

    if (Units::HasVehicleTransport(this)) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_IN_VEHICLE;
    }

    state->m_health = this->Fields().unitFieldHealth;
    state->m_maxHealth = this->Fields().unitFieldMaxhealth;
    uint8_t powerType = this->Fields().displayPower;
    state->m_powerType = powerType;
    state->m_power = this->Fields().unitFieldPower[powerType];
    state->m_maxPower = this->Fields().unitFieldMaxpower[powerType];
    state->m_level = this->Fields().unitFieldLevel;

    if (this->GetTransportGUID()) {
        state->m_zoneID = 0;
    } else {
        state->m_zoneID = CGGameUI::m_areaID;
        C3Vector position = this->GetPosition();
        state->m_posX = static_cast<int16_t>(position.x);
        state->m_posY = static_cast<int16_t>(position.y);
    }

    uint32_t count = 0;

    for (uint32_t i = 0; i < Units::GetAuraCount(this); i++) {
        AuraData* aura = Units::GetAura(this, i);

        if (!aura->m_spellId || !(aura->m_flags & AURA_FLAG_EFFECT_MASK)) {
            continue;
        }

        state->m_auras[count] = aura->m_spellId;
        state->m_auraFlags[count] = aura->m_flags;
        count++;

        if (count == MAX_PARTY_MEMBER_AURAS) {
            break;
        }
    }

    if (count < MAX_PARTY_MEMBER_AURAS) {
        memset(&state->m_auras[count], 0, sizeof(int32_t) * (MAX_PARTY_MEMBER_AURAS - count));
    }

    CGUnitData* unit = &this->Fields();
    state->m_pet.m_guid = unit->unitFieldCharm ? unit->unitFieldCharm : unit->unitFieldSummon;

    if (!(state->m_flags & CGPartyMemberState::MEMBER_FLAG_IN_VEHICLE)) {
        state->m_vehicleSeatId = 0;
        return;
    }

    Unit transport = Unit::Find(WOWGUID{ this->GetTransportGUID() });
    VehicleRec* vehicle = transport && transport.State().m_vehicle ? transport.State().m_vehicle->m_vehicleRec : nullptr;
    uint8_t seat = this->State().m_movement->m_transportSeat;

    if (vehicle && seat < MAX_VEHICLE_SEATS) {
        state->m_vehicleSeatId = vehicle->m_seatID[seat];
    } else {
        state->m_vehicleSeatId = 0;
    }
}

void CGPlayer_C::UpdatePartyMemberState() {
    CGPartyMemberState* remote = CGPartyInfo::GetRemoteStats(this->m_obj->m_guid);
    CGPartyMemberState* raid = CGRaidInfo::GetRemoteStats(this->m_obj->m_guid);

    if (!remote) {
        if (!raid) {
            return;
        }

        remote = raid;
    }

    CGPartyMemberState oldState = *remote;
    CGPartyMemberState newState = oldState;
    this->FillPartyMemberState(&newState);
    uint32_t changes = CGPlayer_C::BuildPartyMemberStatsChanges(&oldState, &newState);
    CGPlayer_C::DispatchPartyMemberStatsChanges(this->m_obj->m_guid, changes, &oldState, &newState);
}

void __stdcall CGPlayer_C::ServerBindConfirm(WOWGUID item, uint64_t srcContainer, uint32_t srcSlot, uint64_t dstContainer, uint8_t dstSlot) {
    Item object = Item::Find(item);

    if (!object) {
        return;
    }

    CGGameUI::SetCursorItem(item, WOWGUID{ srcContainer }, srcSlot, 1, 0, 1);
    uint32_t index = FindEmptySwapIndex();
    ITEMSWAP* swap = &s_itemSwaps.m_data[index];
    swap->srcContainer.m_guid = srcContainer;
    swap->srcSlot = srcSlot;
    swap->dstContainer.m_guid = dstContainer;
    swap->dstSlot = dstSlot;
    swap->itemId = object.Entry();
    FrameScript_SignalEvent(SCRIPT_EVENT_AUTOEQUIP_BIND_CONFIRM, "%d", index);
}

bool CGPlayer_C::ToggleFarSight(CGObject_C* object) {
    WOWGUID farsight = Units::IsActivePlayer(this) ? this->PlayerData().m_playerFarsight : WOWGUID();
    CGObject_C* target = ClntObjMgrObjectPtr(farsight, TYPE_OBJECT, __FILE__, __LINE__);
    bool hasFarsight = Units::IsActivePlayer(this) && this->PlayerData().m_playerFarsight;

    if (hasFarsight && !target) {
        if (Spell_C_IsTargeting()) {
            Spell_C_StopTargeting();
        }

        CGGameUI::ResetCamera(WOWGUID());
        Units::SetActiveMover(Units::IsLocalClientControlled(this) ? this->m_obj->m_guid.m_guid : 0);
        CGInputControl::GetActive()->UpdatePlayer(FrameTime::s_curTimeMs, 1);
        return false;
    }

    if (target && (object || !(this->State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT))) {
        if (!(this->State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT)) {
            WDataStore msg;
            msg.Put(static_cast<uint32_t>(CMSG_FAR_SIGHT));
            msg.Put(static_cast<uint8_t>(1));
            msg.Finalize();
            ClientServices::Send2(&msg);
            this->State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT;
        }

        this->SetCombatMode();

        if ((target->m_obj->m_type & TYPE_UNIT) && Units::IsLocalClientControlled(Unit::From(target))) {
            Units::SetActiveMover(target->m_obj->m_guid.m_guid);
            CGWorldFrame::GetActive()->SetCameraTarget(target, 0);
        } else {
            Units::SetActiveMover(Units::IsLocalClientControlled(this) ? this->m_obj->m_guid.m_guid : 0);
            CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
            CGWorldFrame::GetActive()->SetCameraTarget(target, 0);
        }

        CGInputControl::GetActive()->UpdatePlayer(FrameTime::s_curTimeMs, 1);
        return true;
    }

    if (this->State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT) {
        this->State().m_combatMode.m_combatModeFlags &= ~COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT;
        WDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_FAR_SIGHT));
        msg.Put(static_cast<uint8_t>(0));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    if (Spell_C_IsTargeting()) {
        Spell_C_StopTargeting();
    }

    CGGameUI::ResetCamera(WOWGUID());
    Units::SetActiveMover(Units::IsLocalClientControlled(this) ? this->m_obj->m_guid.m_guid : 0);
    CGInputControl::GetActive()->UpdatePlayer(FrameTime::s_curTimeMs, 1);
    return true;
}

void CGPlayer_C::ClearFarSight() {
    if (!(this->State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT)) {
        return;
    }

    this->ToggleFarSight(nullptr);
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        camera->PickVehicleCamera();
        Units::VehiclePassengerUpdateWorldCameraStateInstantly(this);
    }
}

int32_t FarsightChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param) {
    STORM_ASSERT_FATAL(guid == ClntObjMgrGetActivePlayer());

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 1;
    }

    CGObject_C* target = ClntObjMgrObjectPtr(WOWGUID{ player->GetFarSightGuid() }, TYPE_OBJECT, __FILE__, __LINE__);

    if (target) {
        player->ToggleFarSight(target);
        CGPetInfo::FindPossessedSpell();
    } else {
        player->ClearFarSight();
        CGPetInfo::SetPossessedSpell(0);
    }

    CGPetInfo::UpdatePetTempBar();
    FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_FARSIGHT_FOCUS_CHANGED, nullptr);

    if (player->Fields().unitFieldHealth <= 0) {
        CGGameUI::UpdateActivePlayer();
    }

    return 1;
}

float CGPlayer_C::CalcRewardHonor(float honor) {
    if (!(this->m_obj->m_type & TYPE_PLAYER)) {
        return 0.0f;
    }

    int32_t index = this->Fields().unitFieldLevel - 1;

    if (index >= g_teamContributionPointsDB.GetNumRecords()) {
        return 0.0f;
    }

    return g_teamContributionPointsDB.GetRecordByIndex(index)->m_data * honor;
}

int32_t PlayerBase::GetVirtualItemDisplayRec(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec) {
    const CGPlayer_C* player = static_cast<const CGPlayer_C*>(&object);

    return g_itemDisplayInfoDB.GetRecord(Units::GetVirtualItemDisplayID(player, slot), &rec);
}
