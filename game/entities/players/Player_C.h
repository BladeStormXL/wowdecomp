#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/services/SysMessage.h"
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "game/entities/appearance/Types.h"
#include "game/network/Types.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "engine/models/M2Model.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/objects/WGUID.h"
#include "game/ui/abilities/TradeSkillFrame.h"

class CGPartyMemberState;
struct CClientObjCreate;
class CDataStore;
class CGPetition;
class Corpse;
class GameObject;
struct CreatureModelRow;
class SpellRec;
class SpellVisualKitRec;

struct InspectItem {
    // Reconstructed name; the packet marks it with a negative item ID.
    enum FLAGS : uint16_t {
        NONE = 0x0,
        // The inspected player can use the item (counts for equipped gems).
        USABLE = 0x1,
    };

    WOWGUID m_creator;
    int32_t m_itemId;
    int32_t m_enchants [12];
    int16_t m_randomPropertiesId;
    uint16_t m_flags; // FLAGS
    uint32_t m_propertySeed;
    uint32_t unknown_0044;
};

struct InspectData {
    WOWGUID m_guid;
    InspectItem m_items [19];
};

class ItemSetRec;

struct ITEMSWAP {
    WOWGUID srcContainer;
    WOWGUID dstContainer;
    uint32_t srcSlot;
    uint32_t dstSlot;
    int32_t itemId;
    WOWGUID item; // the item a slot is asked for, which may be gone when the answer comes

    ITEMSWAP();
};

struct MerchantItem;
class ItemStats_C;
class EmotesTextRec;
// Per-slot loot permission from SMSG_LOOT_RESPONSE; names describe the client's handling.
enum LOOT_SLOT_TYPE : int32_t {
    LOOT_SLOT_TYPE_ALLOW_LOOT = 0,
    LOOT_SLOT_TYPE_ROLL_PENDING = 1, // ERR_LOOT_ROLL_PENDING.
    LOOT_SLOT_TYPE_MASTER = 2, // Opens the master loot list.
    LOOT_SLOT_TYPE_LOCKED = 3, // ERR_LOOT_CANT_LOOT_THAT; GetLootSlotInfo reports it as locked.
    LOOT_SLOT_TYPE_UNKNOWN_4 = 4, // Auto-looted without the bind-on-pickup confirmation.
};

struct PlayerLootItem {
    int32_t m_itemId;
    int32_t m_displayId;
    int32_t m_count;
    int32_t m_randomSuffix;
    int32_t m_randomPropertyId;
    int32_t m_slotType; // LOOT_SLOT_TYPE
};

class DanceMovesRec;
class CEffect;

// SMSG_ITEM_REFUND_RESULT codes with a dedicated client error (inferred names); other nonzero
// codes print UNABLE_TO_REFUND_ITEM.
enum ITEM_REFUND_RESULT : uint32_t {
    ITEM_REFUND_RESULT_OK = 0,
    ITEM_REFUND_RESULT_INV_FULL = 10,
    ITEM_REFUND_RESULT_CURRENCY_FULL = 11,
};

/** What is done with players and asked of them. A `player` is one that is there. */
namespace Players {
    // ---- The life of a player, as the object manager calls it.

    void Born(CGObject_C* object, const CClientObjCreate& create);
    /** Before the destructor of the object: what the client keeps of the player goes, then what it keeps of the unit. */
    void Dying(Player player);

    PlayerQuestLogEntry* GetQuestLogEntry(Player player, uint32_t slot);
    uint32_t GetBuybackPrice(Player player, uint32_t slot);
    float GetRuneRegen(Player player, int32_t i);
    uint32_t GetNoReagentCostMask(Player player, int32_t i);
    uint32_t GetGlyphSlot(Player player, uint32_t index);
    uint32_t GetGlyph(Player player, uint32_t index);
    bool IsGlyphSlotEnabled(Player player, uint32_t index);
    uint32_t GetGlyphFieldIndex(uint32_t offset);
    bool HasPvpMedal(Player player, uint32_t medal);
    bool HasAuraVision(Player player, uint8_t vision);
    float GetDrunknessTurnValue(Player player);
    bool IsDrunk(Player player);

    // Build 12340 UI outcomes; 13 and 18 share ALREADY_ON without proved distinct meanings.
    enum QUEST_INVALID_REASON : int32_t {
        LOW_LEVEL = 1,
        WRONG_RACE = 6,
        ALREADY_DONE = 7,
        ONLY_ONE_TIMED = 12,
        UNKNOWN_13 = 13,
        EXPANSION = 16,
        UNKNOWN_18 = 18,
        MISSING_ITEMS = 21,
        NOT_ENOUGH_MONEY = 23,
        TOO_MANY_DAILY_QUESTS = 26,
        CAIS = 27,
        ALREADY_DONE_DAILY = 29,
    };

    void DanceMoveAnimComplete(Player player);
    BOOL IsXRayVisionActive();
    void AddKnownSpell(Player player, int32_t spellID, int32_t slot, BOOL learned, int32_t addToBook);
    void AutoEquipItem(Player player, WOWGUID container, uint32_t slot, BOOL ignoreBind);
    void TurnOffGuildTabardPurchase(Player player);
    int32_t GetNewContinentID();
    void CountEquippedGems(Player player);
    void Initialize();
    void Shutdown();
    extern uint32_t s_displayId;
    extern WOWGUID s_lastUpdateGroup;
    extern WOWGUID s_lastUpdatePVPGroup;
    extern uint32_t s_lastUpdatePVPSequence;
    extern uint32_t s_lastUpdatePVPTime;
    extern uint32_t s_lastUpdateSequence;
    extern uint32_t s_lastUpdateTime;
    extern WOWGUID s_lastVendorListReceived;
    extern WOWGUID s_resurrectOfferer;
    extern uint32_t s_resurrectOfferSickness;
    extern uint32_t s_resurrectOfferUseTimer;

    void AcceptArenaTeam();
    void AcceptGroup(uint32_t roles);
    void AcceptGuild();
    void AcceptQuest(const WOWGUID& questGiver, int32_t questId, int32_t startCheat);
    void AcceptResurrectRequest(int32_t accept);
    void AutoStoreLootItem(uint8_t slot);
    void BuyPetition(const WOWGUID& vendor, CGPetition* petition);
    extern int32_t s_turnInArenaCharter;
    void TurnInGuildCharter(Player player);
    int32_t TurnInArenaCharter(Player player, int32_t turnIn);
    void ClearAFK(BOOL force);
    void ClearPartyAssignment(uint8_t assignment, WOWGUID guid);
    void CompleteQuest(const WOWGUID& questGiver, int32_t questId);
    void DeclineArenaTeam();
    void DeclineGroup();
    void DeclineGuild();
    void EnableTaxiNode(const WOWGUID& guid);
    uint32_t GetBindAreaID();
    int32_t GetCombatModeFlashDuration();
    const char* GetFacialHairCustomizationName();
    const char* GetHairCustomizationName();
    uint32_t GetPendingMovie();
    uint32_t GetProficiency(uint8_t itemClass);
    bool CanDualWield();
    BOOL CanLoot(Player player, const CGObject_C* object);
    void GetQuestReward(const WOWGUID& questGiver, int32_t questId, int32_t reward);
    void GiveQuestItems(const WOWGUID& questGiver, int32_t questId);
    BOOL IsGiftWrapping();
    void BuyItemInSlot(WOWGUID merchant, const MerchantItem* item, uint32_t count, WOWGUID bag, uint8_t slot);
    void CancelGiftWrap();
    int32_t AutoCombatModeEventHandler(const void* data, void* param);
    void LeaveGroup();
    void OnTaxiNodeStatus(CDataStore* msg);
    int32_t OnLootItemNotify(CDataStore* msg);
    int32_t OnQuestGiverStatus(CDataStore* msg);
    int32_t OnQuestGiverStatusMultiple(CDataStore* msg);
    int32_t OnRefundInfo(CDataStore* msg);
    int32_t OnQuestGiverQuestList(CDataStore* msg);
    int32_t OnQuestGiverQuestDetails(CDataStore* msg);
    int32_t OnQuestGiverRequestItems(CDataStore* msg);
    int32_t OnQuestGiverOfferReward(CDataStore* msg);
    int32_t OnQuestGiverQuestInvalid(CDataStore* msg);
    int32_t OnQuestGiverQuestComplete(CDataStore* msg);
    int32_t OnQuestGiverQuestFailed(CDataStore* msg);
    int32_t OnTrainerList(CDataStore* msg);
    int32_t OnSellResponse(CDataStore* msg);
    int32_t OnBuySucceeded(CDataStore* msg);
    int32_t OnBuyFailed(CDataStore* msg);
    int32_t OnPetitionShowList(CDataStore* msg);
    int32_t OnPetitionShowSignatures(CDataStore* msg);
    int32_t OnPetitionDecline(CDataStore* msg);
    int32_t OnTurnInPetitionResults(CDataStore* msg);
    int32_t OnPetitionRename(CDataStore* msg);
    int32_t OnLootMoneyNotify(CDataStore* msg);
    void OnLootClearMoney();
    void ReadItemResult(NETMESSAGE msgId, CDataStore* msg);
    // SMSG_RAID_GROUP_ONLY displays a reason only when its boot time is zero.
    enum RAID_GROUP_ONLY_REASON : int32_t {
        RG_REASON_UI_LOW_LEVEL = 1,
        RG_REASON_UI_RAID_GROUP_ONLY = 2,
        RG_REASON_UI_GROUP_FULL = 3,
        RG_REASON_UI_REQUIREMENTS_UNMATCH = 4,
    };

    // SMSG_TRAINER_BUY_FAILED reason, named after the console message for each (inferred).
    enum TRAINER_BUY_FAILED_REASON : uint32_t {
        TRAINER_BUY_FAILED_UNAVAILABLE = 0,
        TRAINER_BUY_FAILED_NOT_ENOUGH_MONEY = 1,
        TRAINER_BUY_FAILED_NOT_ENOUGH_SKILL_POINTS = 2,
    };

    // Quest-failure display selector; original enum ownership is unproved.
    // Sharing BAG_RESULT remains possible despite context-specific messages.
    // Values4/16/50 share a bag-full display without proved distinct causes.
    enum QUEST_FAILED_REASON : int32_t {
        QF_REASON_UNKNOWN_4 = 4,
        QF_REASON_UNKNOWN_16 = 16,
        QF_REASON_UI_MAX_COUNT = 17,
        QF_REASON_UNKNOWN_50 = 50,
        QF_REASON_UI_TOO_MANY_DAILY_QUESTS = 74,
    };

    // Shared quest-push result byte; labels describe verified client UI outcomes.
    enum QUEST_PUSH_RESULT : int32_t {
        QP_RESULT_UI_SUCCESS = 0,
        QP_RESULT_UI_INVALID = 1,
        QP_RESULT_UI_ACCEPTED = 2,
        QP_RESULT_UI_DECLINED = 3,
        QP_RESULT_UI_BUSY = 4,
        QP_RESULT_UI_LOG_FULL = 5,
        QP_RESULT_UI_ON_QUEST = 6,
        QP_RESULT_UI_ALREADY_DONE = 7,
        QP_RESULT_UI_NOT_DAILY = 8,
        QP_RESULT_UI_TIMER_EXPIRED = 9,
        QP_RESULT_UI_NOT_IN_PARTY = 10,
        QP_RESULT_UI_DIFFERENT_SERVER_DAILY = 11,
    };

    void PushQuestToParty(int32_t questId);
    void QueryQuest(const WOWGUID& questGiver, int32_t questId);
    void QueryQuestGiverStatus(const WOWGUID& questGiver);
    void QueryQuestGiverStatusMultiple();
    bool IsRAFPlayer(WOWGUID guid);
    // Shared client/server result word; UI_* names describe display outcomes,
    // without claiming original server enumerator spellings.
    enum REFER_A_FRIEND_RESULT : int32_t {
        RAF_RESULT_SUCCESS = 0,
        RAF_RESULT_UI_NOT_REFERRED_BY = 1,
        RAF_RESULT_UI_TARGET_TOO_HIGH = 2,
        RAF_RESULT_UI_INSUFFICIENT_GRANTABLE_LEVELS = 3,
        RAF_RESULT_UI_TOO_FAR = 4,
        RAF_RESULT_UI_DIFFERENT_FACTION = 5,
        RAF_RESULT_UI_NOT_NOW = 6,
        RAF_RESULT_UI_GRANT_LEVEL_MAX = 7,
        RAF_RESULT_UI_NO_TARGET = 8,
        RAF_RESULT_UI_TARGET_NOT_IN_GROUP = 9,
        RAF_RESULT_UI_SUMMON_LEVEL_MAX = 10,
        RAF_RESULT_UI_SUMMON_COOLDOWN = 11,
        RAF_RESULT_UI_INSUFFICIENT_EXPANSION_LEVEL = 12,
        RAF_RESULT_UI_SUMMON_OFFLINE = 13,
    };

    int32_t CanSummonFriend(WOWGUID guid);
    int32_t CanGrantLevel(Player player, WOWGUID guid);
    void TurnOnGuildTabardPurchase(Player player);
    void GetRangedAttackSkillRank(Player player, int32_t& rank, int32_t& bonus);
    void ReportPVPAFK(WOWGUID guid);
    void QueryTaxiNodes(const WOWGUID& guid);
    void QuestLogRemoveQuest(uint8_t slot);
    void ReadItem(uint8_t packSlot, uint8_t slot);
    void RemoveTempEnchantment(int32_t slot);
    void RequestPetitionSignatures(WOWGUID petition);
    void SaveBindPoint(CDataStore* msg);
    void ShowTaxiNodes(CDataStore* msg);
    void HandleActivateTaxiReply(uint32_t code);
    void ServerBindConfirm(WOWGUID item, uint64_t srcContainer, uint32_t srcSlot, uint64_t dstContainer, uint8_t dstSlot);
    void SellItem(WOWGUID vendor, WOWGUID item, uint32_t count);
    void SetLootMethod(LOOT_METHOD method, WOWGUID master, uint32_t threshold);
    void SetPartyAssignment(uint8_t assignment, WOWGUID guid);
    void SilencePlayer(WOWGUID guid, bool silence);
    void StartTaxi(Player player, WOWGUID guid, uint32_t source, uint32_t destination);
    void StartTaxiExpress(Player player, WOWGUID guid, const uint32_t* nodes, int32_t count);
    void TalkToMailbox(WOWGUID guid);
    void PlayerInitializeMessageHandlers();
    void PlayerShutdownMessageHandlers();
    void TalkToAuctioneer(const WOWGUID& guid);
    void TalkToBanker(const WOWGUID& guid);
    void TalkToBattleMaster(const WOWGUID& guid);
    void TalkToPetitionVendor(const WOWGUID& guid);
    void TalkToRideVehicle(const WOWGUID& guid);
    void TalkToSpellClick(const WOWGUID& guid);
    void TalkToStableMaster(const WOWGUID& guid);
    void TalkToGossip(const WOWGUID& guid);
    void TalkToQuestUnit(const WOWGUID& guid);
    void TalkToTrainer(const WOWGUID& guid);
    void TrainerBuySpell(uint32_t index);
    void TalkToGuildBanker(const WOWGUID& guid);
    void ShopFromMerchant(const WOWGUID& guid);
    void Uninvite(WOWGUID guid, const char* name);
    bool UnitIsTrivial(Unit unit);
    void UnSilencePlayer(WOWGUID guid, bool silence);

    void StopDance(Player player);
    void Dance(Player player);
    void StartDance(Player player, PlayerDance* dance);
    void DanceMoveComplete(Player player);
    void PlayDanceMove(Player player, const DanceMovesRec* move);
    void DestructActivePlayer(Player player);

    void AutoBankItem(Player player, WOWGUID bagGuid, uint32_t slot);
    void AutoStoreBankItem(Player player, WOWGUID bagGuid, uint32_t slot);
    bool CanTrackObject(Player player, GameObject object);
    bool CanTrackUnit(Player player, Unit unit);
    int32_t CheckBinderDistance(Player player);
    int32_t CheckSpiritHealerDistance(Player player);
    int32_t CheckTalentMasterDistance(Player player);
    void AutoEquipCursorItem(Player player, BOOL ignoreBind);
    void AutoEquipItemToSlot(Player player, Item item, uint32_t slot, BOOL ignoreBind);
    void ClearPendingEquip(Player player, uint32_t index, int32_t equip);
    void GroupInvite(Player player, const char* name, uint32_t flags);
    Item GetSoulstone(Player player);
    void ShowHelm(Player player);
    void HideHelm(Player player);
    void ShowCloak(Player player);
    void HideCloak(Player player);
    void ToggleSheathe(Player player);
    void AutoStoreItemInBag(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstBag, int32_t unused5);
    uint8_t FindItemSlot(WOWGUID container, Item item);
    void SaveTabard(Player player, int32_t emblemStyle, int32_t emblemColor, int32_t borderStyle, int32_t borderColor, int32_t background, WOWGUID npc);
    bool CanSaveTabardNow();
    uint8_t FindSlotIndex(Player player, WOWGUID guid);
    void GiftWrap(Player player, Item item);
    void SplitItem(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstContainer, uint32_t dstSlot, uint32_t count);
    void SwapGuildBankItem(Player player, int32_t itemId, uint32_t virtualSlot, uint8_t bag, uint8_t slot, uint32_t count);
    void SwapItems(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstContainer, uint32_t dstSlot, BOOL ignoreBind);
    int32_t ValidateSlot(Player player, uint32_t slot, WOWGUID item);
    bool GetPackAndSlot(Player player, Item item, uint8_t* bag, uint8_t* slot);
    void OpenLootItem(Player player, Item item);
    void OpenWrappedItem(Player player, Item item);
    void StartGiftWrap(Item item);
    uint32_t GetCoinage(Player player);
    uint32_t GetCreatureTracking(Player player);
    uint32_t GetCurrentXP(Player player);
    uint32_t GetNextLevelXP(Player player);
    uint32_t GetDefaultLanguage(Player player);
    int32_t GetLanguageSkill(Player player, uint32_t language, uint32_t& skill);
    int16_t GetSkillModifier(Player player, int32_t index);
    uint16_t GetSkillStep(Player player, int32_t index);
    int32_t GetCharacterPoints(Player player, int32_t index);
    int32_t GetSkillLineForSlot(Player player, int32_t hand);
    int32_t GetEquipBypassSkill(Player player, uint32_t index);
    uint32_t GetEquippedAmmoDisplayId(Player player);
    bool GetExpandedSkillRank(Player player, int32_t skillId, int32_t& rank, int32_t& bonus);
    uint64_t GetFarSightGuid(Player player);
    void GetPendingEnchantTime(Player player, Item item);
    int32_t GetPlayedTime(Player player);
    int32_t GetPVPFactionIndex(Player player);
    const char* GetPVPRankString(Player player, int32_t rank);
    int32_t GetPVPToggleTimer(Player player);
    int32_t GetSkillIndex(Player player, int32_t skillId);
    TSGrowableArray<int32_t>* GetTradeSkillSpells(Player player, int32_t skillLine);
    uint32_t GetSkillMaxRank(Player player, int32_t index);
    int32_t GetSkillRank(Player player, int32_t skillId);
    uint32_t GetSkillValue(Player player, int32_t index);
    uint16_t GetSkillLineID(Player player, int32_t index);
    const VisibleItem_C* GetVisibleItem(Player player, int32_t slot);
    void EquipVisibleItem(Player player, const VisibleItem_C* item, int32_t slot);
    int32_t GetModDamageDonePos(Player player, int32_t school);
    bool MeetsItemSetSkill(Player player, const ItemSetRec* set);
    InspectItem* GetInspectedItem(Player player, int32_t slot);
    int32_t GetModDamageDoneNeg(Player player, int32_t school);
    float GetModDamageDonePct(Player player, int32_t school);
    Item EquippedItemMeetSpellRequirements(Player player, const SpellRec* spell, uint32_t slotMask);
    BOOL HasZoneExplored(Player player, int32_t zone);
    int32_t UpdateUnitCollisionBox(Player player, int32_t skipFitCheck, BOOL force);
    int32_t UpdateMountedCollisionBox(Player player, float mountHeight, BOOL force);
    BOOL IsCommentatorUberOrInArena(Player player);
    BOOL IsInMelee(Player player);
    void OnLootGameObject(Player player, const WOWGUID& guid);
    bool HasEquipBypassSkill(Player player, int32_t skillId);
    void LootMoney(Player player);
    void PutLootInSlot(Player player, WOWGUID bagGuid, uint8_t slot, uint8_t lootSlot);
    void QueueItemEnchantTime(Player player, WOWGUID item, int32_t slot, int32_t duration);
    void ReadItem(Player player, WOWGUID guid, uint8_t slot);
    void SetFarSightFocus(Player player, CGObject_C* object);
    void SetPlayedTime(Player player, int32_t playedTime);
    void ChangeStandState(Player player, UNITSTANDSTATE standState);
    void SendTextEmote(Player player, const EmotesTextRec* emote, WOWGUID target);
    void SetAFK(Player player, const char* message);
    void UpdateActiveMoverDisplay(Player player, uint32_t time);
    void SetPvpCooldownTimestamp(Player player, uint32_t flags);
    void TalkToBinder(Player player, const WOWGUID& guid);
    bool ReportBagItemSubtypeMismatch(Player player, uint8_t bag);
    void CheckForQuestItemLoot(Player player, uint32_t itemId, uint32_t count, uint32_t totalCount);
    void TalkToTalentMaster(Player player, const WOWGUID& guid, uint32_t cost);
    void UpdateRepopTimer(Player player);
    void ReceiveResurrectRequest(Player player, const char* name);
    void ClearFarSight(Player player);
    void TalkToTabardVendor(Player player, const WOWGUID& guid);
    void TalkToSpiritHealer(Player player, const WOWGUID& guid);
    void TalkToSpiritGuide(Player player, const WOWGUID& guid);
    void CastRandomCritter(Player player);
    void RemoveEquipBypassSkill(Player player, int32_t spellId);
    void UpdateXRayVision(const SpellRec* spell);
    int32_t XRayVisionEffectProc(WOWGUID guid, void* param);
    bool ToggleFarSight(Player player, CGObject_C* object);
    void UpdateAttackPosition(Player player, Unit target);
    void UpdateQuestStatus(Player player, CGObject_C* object);
    void UpdateTaxiStatus(Player player, Unit unit);
    void HandleRepopRequest(Player player, bool automatic);
    void SetClientStandState(Player player, UNITSTANDSTATE standState);
    void SetCombatMode(Player player);
    Unit GetPossessedUnit(Player player);
    int32_t OnLootResponse(Player player, uint32_t eventTime, CDataStore* msg);
    void ClearLootingObject(Player player);
    void LootCorpse(Player player, Corpse corpse, bool autoInteract);
    int32_t GetLootItem(uint32_t slot);
    void ClearLootItemSlotType(WOWGUID lootObject, uint32_t slot);
    int32_t GetLootItemDisplayId(uint32_t slot);
    int32_t GetLootItemCount(uint32_t slot);
    int32_t GetLootItemRandomSuffix(uint32_t slot);
    int32_t GetLootItemRandomPropertyId(uint32_t slot);
    int32_t GetLootItemSlotType(uint32_t slot);
    int32_t OnLootReleaseResponse(Player player, CDataStore* msg);
    int32_t OnLootRemoved(Player player, CDataStore* msg);
    int32_t OnLootSlotChanged(Player player, CDataStore* msg);
    int32_t OnSignedResults(Player player, CDataStore* msg);
    int32_t OnListInventory(Player player, CDataStore* msg);
    void RequestAllItemPurchaseData(Player player);
    float CalcRewardHonor(Player player, float honor);
    float GetQuestXPMultiplier(Player player);
    BOOL CanUseItem(Player player, const ItemStats_C* stats, int32_t& error);
    void BuyItem(WOWGUID vendor, const MerchantItem* item, uint32_t count, uint8_t unknown5);
    int32_t OnItemRefundResult(Player player, CDataStore* msg);
    void DelKnownSpell(Player player, int32_t spellId, BOOL silent);
    bool VehicleAllowsInteraction(Player player);
    void SetAutoLoot(Player player, int32_t autoLoot);
    bool CanInteract(Player player, Unit unit);
    void LootUnit(Player player, Unit unit, bool autoInteract);
    void HandleSkinning(Player player, CGObject_C* object, bool autoInteract, bool updateAutoLoot);
    void HandleOnRightClick(Player player, Unit unit, bool autoInteract);
    void CombatModeEnter(Player player, const WOWGUID& target, int32_t queueRanged, BOOL silent);
    void MeleeModeEnter(Player player, const WOWGUID& target);
    void ExitAutoCombatMode(Player player);
    void OnLevelChange(Player player);
    int32_t SpellUsesWeaponSkill(Player player, const SpellRec* spell);
    void PostInit(Player player, uint32_t time, const CClientObjCreate& create, bool reenable);
    int32_t RefreshVisibleItems(Player player);
    void OnDeath(Player player);
    void EquipItem(Player player, Item item);
    bool OnGuildChanged(Player player, int32_t guildIdChanged);
    void FillPartyMemberState(Player player, CGPartyMemberState* state);
    uint32_t BuildPartyMemberStatsChanges(const CGPartyMemberState* oldState, const CGPartyMemberState* newState);
    void DispatchPartyMemberStatsChanges(const WOWGUID& guid, uint32_t changes, const CGPartyMemberState* oldState, const CGPartyMemberState* newState);
    inline uint32_t GetDuelTeam(Player player) {
        return player.PlayerData().playerDuelTeam;
    }

    const char* GetPlayerGuildNameText(Player player);
    void TogglePlayerFlag(Player player, uint32_t oldFlags);
    void UpdateGhostStatus(Player player);
    void UpdateInventoryComponent(Player player, INVENTORY_SLOTS slot, const VisibleItem_C* oldItem);
    uint32_t GetEquippedItemDisplayId(Player player);
    int32_t GetAttackPowerContributionFromStat(Player player, int32_t stat, int32_t value);
    float GetCombatRatingPct(Player player, int32_t rating);
    bool LoadGuildTextures(Player player, int32_t displayId);
    void TabardDrawCallback(int32_t guildID, const WOWGUID& guid, void* param, bool success);
    void UpdateHandItemVisual(Player player, MODEL_ATTACHMENT_ID link, int32_t hand);
    void UpdateObjComponentVisuals(Player player, const VisibleItem_C* item, MODEL_ATTACHMENT_ID link);
    void UpdateObjComponentVisualsSlot(Player player, const VisibleItem_C* item, int32_t slot);
    void PostInitActivePlayer(Player player);
    void UpdatePartyMemberState(Player player);
    void SetActiveMirrorHandlers(Player player);
    void MeleeModeLeave(Player player);

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature (UnitDebug.cpp), stripped from the 3.3.5 release build.
    void TogglePlayerBounds();
#endif

    void UnsetActiveMirrorHandlers(Player player);
}

inline float Players::GetRuneRegen(Player player, int32_t i) {
#if defined(WOWDECOMP_ASSERTIONS)
    constexpr int32_t NUM_RUNE_TYPES = CGPlayerLocalData::NUM_RUNE_TYPES;
    STORM_ASSERT(i >= 0 && i < NUM_RUNE_TYPES);
#endif
    return player.PlayerData().m_playerRuneRegen1[i];
}

inline uint32_t Players::GetNoReagentCostMask(Player player, int32_t i) {
    STORM_ASSERT(i >= 0 && i < NUM_SPELL_CLASSES_MASK);
    return player.PlayerData().m_playerNoReagentCost1[i];
}

inline uint32_t Players::GetGlyphSlot(Player player, uint32_t index) {
    STORM_ASSERT(index < 6);
    return player.PlayerData().m_playerFieldGlyphSlots1[index];
}

inline uint32_t Players::GetGlyph(Player player, uint32_t index) {
    STORM_ASSERT(index < 6);
    return player.PlayerData().m_playerFieldGlyphs1[index];
}

inline bool Players::IsGlyphSlotEnabled(Player player, uint32_t index) {
    STORM_ASSERT(index < 6);
    return (player.PlayerData().m_playerGlyphsEnabled & (1 << index)) != 0;
}

inline uint32_t Players::GetGlyphFieldIndex(uint32_t offset) {
    return (offset - offsetof(CGPlayerLocalData, m_playerFieldGlyphs1)) / sizeof(uint32_t);
}

class PlaySpellVisuaKitData {
    public:
    enum LIGHTNING_ATTACHMENT : int32_t {
        NONE = -1,
    };

    const SpellRec* m_spellRec;
    const SpellVisualKitRec* m_impactVisualKit;
    SPELL_VISUAL_KIT_TYPE m_kitType;
    C3Vector* m_position;
    WOWGUID m_transportGUID;
    BOOL m_playAnim;
    BOOL m_harmful;
    BOOL m_skipBeamWait;
    uint32_t m_lightningAttachment;
    WOWGUID m_someGUID;
    uint32_t m_effectFadeTime;

    PlaySpellVisuaKitData(const SpellRec* spellRec, const SpellVisualKitRec* impactVisualKit, SPELL_VISUAL_KIT_TYPE kitType);
};

uint32_t FindEmptySwapIndex();
int32_t ClientPlaySpellVisualHandler(WOWGUID guid, void* param);
void EnumVisibleForAuraEffect(const SpellRec* spell, int32_t display, int32_t flags);
uint32_t GetDisplayIdFromRaceAndGender(uint32_t race, uint32_t sex);
const CreatureModelRow* GetModelDataRec(uint32_t race, uint32_t sex);
int32_t OnArenaCurrencyChanged(WOWGUID guid, uint32_t offset, uint32_t count, const void* value);
int32_t OnHonorCurrencyChanged(WOWGUID guid, uint32_t offset, uint32_t count, const void* value);
int32_t OnSummonCancel(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t OnUpdatePlayerScriptEvent(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t CritterUpdate(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t InventoryUpdate(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdateQuest(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t ReportDailyQuestsRemaining(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdateMoney(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t CharmChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdateShapeshiftForm(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t FarsightChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t SignalKnownCurrencyTypesUpdate(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t SkillRankChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t SkillMaxRankChangeHandler(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t SignalPlayerSkillStatEventsAndRefresh(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdateRestState(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdatePlayerAuraVision(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdatePlayerOverrideSpellsID(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnArenaTeamsChanged(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t SignalCombatRatingUpdate(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdatePlayerRuneRegen(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdatePlayerTrackingMask(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdatePlayerNoReagentCost(WOWGUID guid, uint32_t offset, uint32_t count, const void* value, void* param);
int32_t OnUpdatePlayerGlyph(WOWGUID guid, uint32_t offset, uint32_t count, const void* value);
int32_t OnUpdatePlayerGlyphSlotsEnabled(WOWGUID guid, uint32_t offset, uint32_t count, const void* value);
int32_t Packet_SMSG_SET_PROFICIENCY(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_Group_9(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
void OnItemPushResult(WOWGUID guid, uint8_t bag, uint32_t slot, uint32_t itemId, uint32_t suffixFactor, uint32_t randomPropertyId, uint32_t received, uint32_t created, uint32_t showInChat, uint32_t count);
int32_t Packet_Group_10(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t PH_LOOT_OPCODES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_LEARNED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_REMOVED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SUPERCEDED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_INITIAL_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
// SMSG_ACTION_BUTTONS state byte; names inferred from what the handler does with each value.
enum ACTION_BUTTONS_STATE : uint8_t {
    ACTION_BUTTONS_STATE_LOAD = 0, // Reads the buttons only.
    ACTION_BUTTONS_STATE_LOAD_AND_APPLY = 1, // Reads the buttons and puts the valid ones on the action bar.
    ACTION_BUTTONS_STATE_PENDING = 2, // No buttons follow; marks the player's buttons as pending.
};

int32_t Packet_SMSG_ACTION_BUTTONS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_CANCEL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_DECLINE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_UNINVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_SET_LEADER(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_DESTROYED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_PARTY_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_LIST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_REAL_GROUP_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_Group_12(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_Group_13(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_RESURRECT_REQUEST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_PLAYER_SKINNED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_INSPECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_INSPECT_TALENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_Group_14(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_CANCEL_COMBAT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
void PlayerNameGuildCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
int32_t Packet_SMSG_GUILD_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GUILD_DECLINE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GUILD_INFO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GUILD_EVENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GUILD_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_MSG_SAVE_GUILD_EMBLEM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_MSG_TABARDVENDOR_ACTIVATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
void GuildCharterTurnInCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
void ArenaCharterTurnInCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
int32_t Packet_Group_15(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_EMOTE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_HandlePartyMemberStats(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_Group_17(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_QUEST_CONFIRM_ACCEPT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_Group_18(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SPELLLOGEXECUTE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SPELLLOGMISS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SPELLDAMAGESHIELD(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SPELLINSTAKILLLOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SPELLNONMELEEDAMAGELOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SPELLHEALLOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SPELLENERGIZELOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_Group_19(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_RESURRECT_FAILED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SPELLORDAMAGE_IMMUNE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_DAMAGE_CALC_LOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SUMMON_REQUEST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_PLAY_TIME_WARNING(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_ARENA_TEAM_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_ARENA_TEAM_EVENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_ARENA_TEAM_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_ARENA_ERROR(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_TIME_SYNC_REQ(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_CROSSED_INEBRIATION_THRESHOLD(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_CALENDAR_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUPACTION_THROTTLED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SEND_UNLEARN_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_BATTLEGROUND_INFO_THROTTLED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_TALENTS_INFO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_QUEST_POI_QUERY_RESPONSE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_DEBUG_SERVER_GEO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_QUEST_FORCE_REMOVE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_COMBAT_LOG_MULTIPLE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Player_C_SetPlayerRenderDisabled(int32_t disabled);
int32_t Player_C_TogglePlayerRender();
void SetAttackSwingError(int32_t error);
void __stdcall SignalPlayerAttackEvent(int32_t unused1);
void SignalPlayerSkillStatEvents();
void PlayerSignalSkillStatChanges();
void SendQuestGiverStatusMultipleQuery();
int32_t SignalPetSpellPowerUpdate(WOWGUID guid);

void Spell_C_SeedMissileTrajectorySequence(uint32_t guidLow);

class LootRoll {
    public:
    static int32_t AllPassed(CDataStore* msg);
    static int32_t Won(CDataStore* msg);
    static int32_t Start(CDataStore* msg);
    static int32_t Roll(CDataStore* msg);
    static int32_t MasterLoot(CDataStore* msg);
};

void PlayerClientInitialize();
void PlayerInitializeSounds();
void AreaTriggersInitialize(uint32_t mapId);
int32_t AreaTriggerCheck(const void* data, void* param);
void PlayerClientShutdown();
void PlayerShutdownSounds();
int32_t Player_C_ZoneUpdateHandler(const void* data, void* param);
int32_t GetModalNextSpell();

// SPELL_AURA_CHANGE_MODEL_FOR_ALL_HUMANOIDS misc value B bits (GetVisibleAuraEffectFlags).
// With HOSTILE_PLAYERS_ONLY, IsHostileCritter keeps only players hated by the active player.
// Name inferred.
enum AURA_CHANGE_MODEL_FLAGS : uint32_t {
    AURA_CHANGE_MODEL_HOSTILE_PLAYERS_ONLY = 0x1,
};

uint32_t GetVisibleAuraEffectDisplay();
uint32_t GetVisibleAuraEffectFlags();
