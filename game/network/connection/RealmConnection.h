#ifndef WOW_SOURCE_WOWSERVICES_REALMCONNECTION_H
#define WOW_SOURCE_WOWSERVICES_REALMCONNECTION_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/network/connection/NetClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/network/login/Types.h"

struct CHARACTER_INFO;
class RealmConnection;
class RealmResponse;
struct REALM_INFO;

struct CHARACTER_INFO {
    enum RecordLimits : int32_t {
        NAME_BYTE_CAPACITY = 48,
        INVENTORY_DISPLAY_SLOT_COUNT = 23,
    };

    enum CustomizationFlags : uint32_t {
        CUSTOMIZE_FLAG_APPEARANCE = 0x1,
        CUSTOMIZE_FLAG_FACTION_CHANGE = 0x10000,
        CUSTOMIZE_FLAG_RACE_CHANGE = 0x100000,
        CUSTOMIZE_RACE_OR_FACTION_MASK = 0x110000,
        CUSTOMIZE_RETAIN_MASK = 0xFFEEFFFE,
    };

    WOWGUID guid;
    char name [CHARACTER_INFO::NAME_BYTE_CAPACITY];
    uint32_t mapID;
    uint32_t zoneID;
    uint32_t guildID;
    C3Vector position;
    uint32_t inventoryItemDisplayID [CHARACTER_INFO::INVENTORY_DISPLAY_SLOT_COUNT];
    uint32_t inventoryItemType [CHARACTER_INFO::INVENTORY_DISPLAY_SLOT_COUNT];
    uint32_t inventoryItemVisualID [CHARACTER_INFO::INVENTORY_DISPLAY_SLOT_COUNT];
    uint32_t petDisplayInfoID;
    uint32_t petExperienceLevel;
    uint32_t petCreatureFamilyID;
    uint32_t flags;
    uint32_t customizeFlags;
    uint8_t raceID;
    uint8_t classID;
    uint8_t sexID;
    uint8_t skinColorID;
    uint8_t faceID;
    uint8_t hairStyleID;
    uint8_t hairColorID;
    uint8_t facialHairStyleID;
    uint8_t experienceLevel;
    uint8_t firstLogin;
    uint8_t unused_0182[6];
};

class RealmConnection : public NetClient {
    public:
    enum CharacterListLimits : int32_t {
        CHARACTER_ENUM_COUNT_LIMIT = 10,
    };

    // Raw billing byte: plan selector bits plus two Lua Boolean outputs.
    // Current consumers establish values, not the broader plan/flag names.
    enum : uint8_t {
        BILLING_FLAGS_NONE = 0,
        BILLING_FLAG_UNKNOWN_1 = 0x2,
        BILLING_FLAG_UNKNOWN_2 = 0x4,
        BILLING_FLAG_UNKNOWN_3 = 0x8,
        BILLING_FLAG_UNKNOWN_4 = 0x10,
        BILLING_FLAG_UNKNOWN_5 = 0x20,
        BILLING_PLAN_MASK = 0x16,
    };

    // GetBillingPlan Lua result IDs; zero is the unmatched-plan fallback.
    enum : int32_t {
        BILLING_TYPE_UNKNOWN_0 = 0,
        BILLING_TYPE_UNKNOWN_1 = 1,
        BILLING_TYPE_UNKNOWN_2 = 2,
        BILLING_TYPE_UNKNOWN_3 = 3,
        BILLING_TYPE_UNKNOWN_4 = 4,
    };

    struct REALMCONNECTIONNODE : public TSLinkedNode<RealmConnection::REALMCONNECTIONNODE> {
        RealmConnection* m_connection;

        REALMCONNECTIONNODE();
    };

    static TSList<RealmConnection::REALMCONNECTIONNODE> s_allRealmConnections;
    static SCritSect s_allRealmConnectionsCrit;

    static int32_t MessageHandler(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static void PollNet(const void* data, void* param);

    RealmResponse* m_realmResponse;
    uint32_t m_restrictHuman;
    uint32_t m_restrictDwarf;
    uint32_t m_restrictGnome;
    uint32_t m_restrictNightElf;
    uint32_t m_restrictDraenei;
    uint32_t m_restrictOrc;
    uint32_t m_restrictTroll;
    uint32_t m_restrictTauren;
    uint32_t m_restrictUndead;
    uint32_t m_restrictBloodElf;
    TSFixedArray<CHARACTER_INFO> m_characterList;
    uint8_t m_authenticated;
    uint8_t unused_2F19[3];
    uint32_t m_queuePosition;
    uint32_t m_freeCharacterMigration;
    uint32_t m_billingTimeRemaining;
    uint32_t m_billingTimeRested;
    uint8_t m_billingFlags;
    uint8_t m_accountExpansion;
    uint8_t unused_2F2E[2];
    uint32_t m_regionId;
    uint32_t m_battlegroupId;
    uint32_t m_realmId;

    ~RealmConnection() override;
    void HandleAuthChallenge(AuthenticationChallenge* challenge) override;
    int32_t HandleConnect() override;
    int32_t HandleDisconnect() override;
    int32_t HandleCantConnect() override;
    virtual void HandleCharacterCreate(uint8_t result) = 0;
    virtual void HandleCharacterDelete(uint8_t result) = 0;
    virtual void HandleCharacterLoginFailed(uint8_t result) = 0;
    virtual void HandleLogoutComplete() = 0;
    virtual void HandleLogoutResponse(int32_t result, BOOL instant) = 0;
    virtual void HandleLogoutAbortAck() = 0;

    RealmConnection(RealmResponse* realmResponse);
    int32_t HandleAddonInfo(uint32_t msgId, uint32_t time, CDataStore* msg);
    int32_t HandleAuthResponse(uint32_t msgId, uint32_t time, CDataStore* msg);
    int32_t HandleCharEnum(uint32_t msgId, uint32_t time, CDataStore* msg);
    int32_t HandleCharacterCreate(uint32_t msgId, uint32_t time, CDataStore* msg);
    int32_t HandleCharacterDelete(uint32_t msgId, uint32_t time, CDataStore* msg);
    int32_t HandleCharacterLoginFailed(uint32_t msgId, uint32_t time, CDataStore* msg);
    int32_t HandleClientCacheVersion(uint32_t msgId, uint32_t time, CDataStore* msg);
    int32_t HandleLogoutResponse(uint32_t msgId, uint32_t time, CDataStore* msg);
    void RequestCharacterEnum();
    void RequestCharacterLogin(WOWGUID guid, int32_t unknown2);
    void SetSelectedRealm(uint32_t regionId, uint32_t battlegroupId, uint32_t realmId);
};

class RealmResponse {
    public:
    virtual void LoginServerResult(LOGIN_STATE state, LOGIN_RESULT result, const char* message1, const char* message2, const char* message3) = 0;
    virtual void RealmListReceived(TSFixedArray<REALM_INFO>& realms) = 0;
    virtual void JoinRealmResult(uint32_t realmID, int32_t result, int32_t unknown3, int32_t unknown4, int32_t unknown5);
    virtual void HandleAuthResponse(RealmConnection* connection, uint8_t result) = 0;
    virtual void AddOnListReceived(RealmConnection* connection) = 0;
    virtual void CharacterListReceived(RealmConnection* connection, const TSFixedArray<CHARACTER_INFO>& characters, int32_t success) = 0;
    virtual void GameServerResult(RealmConnection* connection, const char* message1, const char* message2, const char* message3) = 0;
    virtual void MessageReceived(RealmConnection* connection, uint32_t message) = 0;
    virtual void OnChatReceived(RealmConnection* connection, WOWGUID guid, const char* text, uint8_t type) = 0;
    virtual void OnChatPlayerNotFound(RealmConnection* connection, const char* name);
    virtual void OnAccountOnline(RealmConnection* connection, int32_t unknown2, WOWGUID guid) = 0;
    virtual void OnCharacterRestored(RealmConnection* connection, bool success, uint32_t unknown3, uint32_t unknown4, uint32_t unknown5, uint64_t unknown6, uint64_t unknown7, uint32_t unknown8, const char* unknown9, uint32_t unknown10, CDataStore* msg, uint64_t unknown12, uint64_t unknown13);
    virtual void OnChangeArenaTeamRating(RealmConnection* connection, bool success, int32_t unknown3, int32_t unknown4);
    virtual void OnAFKMonitorInfoResponse(RealmConnection* connection, WOWGUID guid, int32_t unknown3, int32_t unknown4, int32_t unknown5, int32_t unknown6) = 0;
    virtual void OnServerInfo(RealmConnection* connection, int32_t unknown2, int32_t unknown3, char* unknown4);
    virtual void HandleConnect(RealmConnection* connection) = 0;
    virtual void HandleDisconnect(RealmConnection* connection) = 0;
    virtual void HandleCantConnect(RealmConnection* connection) = 0;
    virtual void HandleCharacterLoginFailed(RealmConnection* connection, uint8_t result);
    virtual void HandleReceivingObjects(RealmConnection* connection);
};

#endif
