#pragma once

#include <cstdint>
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"

class CDataStore;
struct MerchantItem;

/** The own character speaks to somebody: merchants, trainers, bankers, inn keepers, those who write a petition. */
namespace Players {
    uint32_t GetBuybackPrice(Player player, uint32_t slot);
    extern WOWGUID s_lastVendorListReceived;
    void BuyItemInSlot(WOWGUID merchant, const MerchantItem* item, uint32_t count, WOWGUID bag, uint8_t slot);
    int32_t OnTrainerList(CDataStore* msg);
    int32_t OnSellResponse(CDataStore* msg);
    int32_t OnBuySucceeded(CDataStore* msg);
    int32_t OnBuyFailed(CDataStore* msg);

    // SMSG_TRAINER_BUY_FAILED reason, named after the message each one prints in the console.
    enum TRAINER_BUY_FAILED_REASON : uint32_t {
        TRAINER_BUY_FAILED_UNAVAILABLE = 0,
        TRAINER_BUY_FAILED_NOT_ENOUGH_MONEY = 1,
        TRAINER_BUY_FAILED_NOT_ENOUGH_SKILL_POINTS = 2,
    };

    void SellItem(WOWGUID vendor, WOWGUID item, uint32_t count);
    void TalkToMailbox(WOWGUID guid);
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
    int32_t CheckBinderDistance(Player player);
    int32_t CheckSpiritHealerDistance(Player player);
    int32_t CheckTalentMasterDistance(Player player);
    void TalkToBinder(Player player, const WOWGUID& guid);
    void TalkToTalentMaster(Player player, const WOWGUID& guid, uint32_t cost);
    void TalkToTabardVendor(Player player, const WOWGUID& guid);
    void TalkToSpiritHealer(Player player, const WOWGUID& guid);
    void TalkToSpiritGuide(Player player, const WOWGUID& guid);
    int32_t OnListInventory(Player player, CDataStore* msg);
    void BuyItem(WOWGUID vendor, const MerchantItem* item, uint32_t count, uint8_t unknown5);
    void HandleOnRightClick(Player player, Unit unit, bool autoInteract);
    extern WOWGUID s_lastBinderGuid;
}
