#ifndef WOW_SOURCE_UI_AUCTIONHOUSE_H
#define WOW_SOURCE_UI_AUCTIONHOUSE_H

#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "game/entities/objects/WGUID.h"
#include "game/network/Types.h"

class CDataStore;
class CGItem_C;
struct lua_State;
enum ITEM_CLASS : int32_t;

struct AuctionSortCriteria {
    enum COLUMN : int32_t {
        LEVEL = 0,
        QUALITY = 1,
        BUYOUT_THEN_BID = 2,
        DURATION = 3,
        BID_STATUS = 4,
        NAME = 5,
        MIN_BID_BUYOUT = 6,
        SELLER = 7,
        BID = 8,
        QUANTITY = 9,
        BUYOUT = 10,
    };

    COLUMN m_column;
    int32_t m_reverse;
    BOOL m_valid;
};

struct AuctionSellItem {
    WOWGUID m_guid;
    uint32_t m_count;
    uint32_t unused_000C;
};

struct OutbidItemInfo {
    int32_t m_auctionHouseID;
    int32_t m_auctionID;
};

struct AuctionItemClass {
    ITEM_CLASS m_classID;
    BOOL m_hasSubClasses;
};

struct AuctionInvType {
    int32_t m_invType;
    char m_token[32];
    BOOL m_showForMiscArmor;  // listed under armor subclass 0 (Miscellaneous) (name inferred)
    BOOL m_hideForTypedArmor; // not listed under other armor subclasses, except cloaks under Cloth (name inferred)
};

struct AuctionItemInfo {
    static const int32_t NUM_ENCHANTMENTS = 7;

    enum SALE_STATE : int32_t {
        UNSOLD = 0,
        SOLD = 1,
    };

    int32_t m_auctionHouseID;
    uint32_t m_auctionID;
    uint32_t m_itemID;
    uint32_t m_enchantID[NUM_ENCHANTMENTS];
    uint32_t m_enchantDuration[NUM_ENCHANTMENTS];
    uint32_t m_enchantCharges[NUM_ENCHANTMENTS];
    uint32_t m_randomPropertyID;
    uint32_t m_suffixFactor;
    uint32_t m_count;
    uint32_t m_spellCharges;
    uint32_t m_flags;
    uint32_t unused_0074;
    WOWGUID m_owner;
    uint32_t m_minBid;
    uint32_t m_minIncrement;
    uint32_t m_buyout;
    uint32_t m_expireTime;
    WOWGUID m_bidder;
    uint32_t m_bid;
    SALE_STATE m_sold;
};

struct AuctionNotifyInfo {
    int32_t m_randomPropertyID;
    int32_t m_error;
};

class CGAuctionHouse {
    public:
    enum COMMAND_RESULT : uint32_t {
        SUCCESS = 0,
        INVENTORY_ERROR = 1,
        NOT_ENOUGH_MONEY = 3,
        ITEM_NOT_FOUND = 4,
        HIGHER_BID = 5,
        BID_INCREMENT = 7,
        BID_OWN_AUCTION = 10,
        RESTRICTED_ACCOUNT = 13,
    };

    enum TIME_LEFT_CATEGORY : uint32_t {
        TIME_LEFT_SHORT = 1,
        TIME_LEFT_MEDIUM = 2,
        TIME_LEFT_LONG = 3,
        TIME_LEFT_VERY_LONG = 4,
    };

    enum COMMAND_ACTION : uint32_t {
        START_AUCTION = 0,
        CANCEL_AUCTION = 1,
        PLACE_BID = 2,
    };

    enum RUN_TIME : uint32_t {
        RUN_TIME_SHORT = 720,
        RUN_TIME_DEFAULT = 1440,
        RUN_TIME_LONG = 2880,
        NUM_RUN_TIMES = 3,
    };

    static const int32_t MIN_DEPOSIT = 100;
    static const int32_t INITIAL_OUTBID_CAPACITY = 8;
    static const int32_t HIGH_BID_THRESHOLD = 2000000000;
    static const int32_t EXPIRY_GRACE_MS = 10000;
    static const int32_t ITEMS_PER_PAGE = 50;
    static const int32_t BID_EXTENSION_MS = 90000;
    static const int32_t DEFAULT_QUERY_DELAY_MS = 5000;
    static const int32_t GET_ALL_QUERY_COOLDOWN_MS = 900000;
    static const int32_t NUM_SELL_ITEM_INFO_RESULTS = 9;
    static const int32_t NUM_ITEM_INFO_RESULTS = 13;
    static const int32_t NUM_TIME_LEFT_THRESHOLDS = 3;
    static const int32_t NUM_CLASS_FILTERS = 12;
    static const int32_t NUM_INVENTORY_FILTERS = 14;
    static const int32_t MAX_SELL_ITEMS = 200;
    static const int32_t MAX_SORT_CRITERIA = 12;

    enum BIDDER_SORT_RANK : int32_t {
        NO_BIDDER = 0,
        OTHER_BIDDER = 1,
        ACTIVE_PLAYER_MATCH = 2,
    };

    enum LIST_TYPE : int32_t {
        BROWSE_LIST = 0,
        BIDDER_LIST = 1,
        OWNER_LIST = 2,
        NUM_LIST_TYPES = 3,
    };

    static void CloseAuctionHouse();
    static bool IsItemForSell(WOWGUID item);
    static AuctionSortCriteria m_bidSortCriteria[MAX_SORT_CRITERIA];
    static AuctionSortCriteria m_ownedSortCriteria[MAX_SORT_CRITERIA];
    static AuctionSortCriteria m_listSortCriteria[MAX_SORT_CRITERIA];
    static int32_t m_numOutbidItems;
    static uint32_t m_lastGetAllTime;
    static TSGrowableArray<OutbidItemInfo*> m_outbidItems;
    static void SetBrowseSortCriteria(int32_t column, bool reverse);
    static void SetOwnedSortCriteria(int32_t column, bool reverse);
    static void SetBidSortCriteria(int32_t column, bool reverse);
    static WOWGUID m_auctioneer;
    static uint8_t m_sellItemSlot;
    static WOWGUID m_sellItem;
    static uint32_t m_multisellRemaining;
    static WOWGUID m_multisellAuctioneer;
    static uint32_t m_multisellBid;
    static uint32_t m_multisellBuyout;
    static RUN_TIME m_multisellDuration;
    static uint32_t m_multisellStackSize;
    static uint32_t m_multisellTotal;
    static uint32_t m_numSellItems;
    static AuctionSellItem m_sellItems[MAX_SELL_ITEMS];
    static int32_t m_havePendingSell;
    static WOWGUID m_sellItemContainer;
    static uint32_t m_lastQueryTime[LIST_TYPE::NUM_LIST_TYPES];
    static int32_t m_queryPending[LIST_TYPE::NUM_LIST_TYPES];
    static uint32_t m_numTotalOwned;
    static BOOL m_canGetOwnerList;
    static BOOL m_canGetBidderList;
    static int32_t m_pendingBrowseItems;
    static int32_t m_pendingOwnedItems;
    static int32_t m_pendingSoldItems;
    static int32_t m_pendingBidItems;
    static int32_t m_lastBidderPage;
    static uint32_t m_lastBidAmount;
    static int32_t m_desiredDelayTime;
    static int32_t m_selectedBrowseItem;
    static int32_t m_selectedOwnedItem;
    static int32_t m_selectedBidItem;
    static uint32_t m_numTotalItems;
    static uint32_t m_numTotalBid;
    static TSGrowableArray<AuctionItemInfo> m_browseList;
    static TSGrowableArray<AuctionItemInfo> m_ownerList;
    static TSGrowableArray<AuctionItemInfo> m_bidderList;
    static void EnterWorld();
    static void InitializeGame();
    static void ShutdownGame();
    static uint8_t m_auctionsTabShowing;
    static bool IsSellItemValid(CGItem_C* item, BOOL showError);
    static void GetSellItem(WOWGUID* item, WOWGUID* container, uint8_t* slot);
    static void SetSellItem(WOWGUID item, WOWGUID container, uint8_t slot);
    static int32_t m_auctionHouseID;
    static bool CanSendQuery(int32_t type);
    static AuctionSortCriteria* GetBrowseSortCriteria(uint32_t index);
    static AuctionSortCriteria* GetBidSortCriteria(uint32_t index);
    static void ClearSellItem();
    static void ClearBrowseSortCriteria();
    static void ClearOwnedSortCriteria();
    static void ClearBidSortCriteria();
    static const char* SortTypeToName(int32_t column);
    static bool TableNameToType(const char* name, LIST_TYPE* type);
    static void LockAllSellItems();
    static void UnlockAllSellItems();
    static void OnMultisellFailure(bool silent);
    static void SetSelectedBrowseItem(uint32_t index);
    static void SetSelectedOwnedItem(uint32_t index);
    static void SetSelectedBidItem(uint32_t index);
    static int32_t GetSelectedBrowseIndex();
    static int32_t GetSelectedOwnedIndex();
    static int32_t GetSelectedBidIndex();
    static void ApplyBrowseSort();
    static void ApplyBidderSort();
    static void ClearOutbidID(int32_t auctionID);
    static void SellNextItem();
    static void GetOwnerList();
    static void SortBrowseList(int32_t column);
    static void SortOwnedList(int32_t column);
    static void SortBidderList(int32_t column);
    static void SetAuctioneer(WOWGUID auctioneer, int32_t auctionHouseID);
    static void AddOutbidID(int32_t auctionHouseID, int32_t auctionID);
    static void AuctionItemExpired(int32_t auctionID);

    private:
    static int32_t OnBidderNotification(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static int32_t OnOwnerNotification(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static int32_t OnAuctionRemovedNotification(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
};

void AuctionHouseRegisterScriptFunctions();
void AuctionHouseUnregisterScriptFunctions();

int32_t Packet_MSG_AUCTION_HELLO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_AUCTION_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_AUCTION_LIST_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_AUCTION_OWNER_LIST_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_AUCTION_BIDDER_LIST_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_AUCTION_LIST_PENDING_SALES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

AuctionItemInfo* GetListAuction(uint32_t index);
AuctionItemInfo* GetOwnerAuction(uint32_t index);
AuctionItemInfo* GetBidderAuction(uint32_t index);
bool AuctionSortToColumnIndex(const char* name, AuctionSortCriteria::COLUMN* column);
int32_t AuctionListComparer(const void* a, const void* b);
int32_t CompareFunction(const void* a, const void* b);
int32_t AuctionBidderListComparer(const void* a, const void* b);
void RequestListPendingSales();
void BidderListItems(int32_t page);
void AuctionListItemQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
void AuctionOwnedItemQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
void AuctionOwnedSoldItemQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
void AuctionBidItemQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
void Signal_EVENT_AUCTION_ITEM_LIST_UPDATE(int32_t id, const WOWGUID& guid, void* param, bool success);
void Signal_EVENT_AUCTION_OWNED_LIST_UPDATE(int32_t id, const WOWGUID& guid, void* param, bool success);
void Signal_EVENT_AUCTION_BIDDER_LIST_UPDATE(int32_t id, const WOWGUID& guid, void* param, bool success);
void AuctionSellItemQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
int32_t FindItemForAuction(WOWGUID item, uint32_t count);
int32_t FindSellableItems(int32_t itemId);
uint32_t CalculateAuctionDeposit(uint32_t depositRate, uint32_t sellPrice, uint32_t runTime);

#endif
