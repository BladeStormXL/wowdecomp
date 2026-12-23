#ifndef WOW_SOURCE_WOWSERVICES_GRUNT_H
#define WOW_SOURCE_WOWSERVICES_GRUNT_H

#include <cstddef>
#include <cstdint>
#include "engine/base/CDataStore.h"
#include "engine/platform/OsTcp.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/storm/SLock.h"
#include "engine/storm/SThread.h"
#include "game/network/login/SRP6_Client.h"
#include "game/network/login/Types.h"
#include "game/network/connection/WowConnection.h"

bool CanReadNumBytes(CDataStore& msg, uint32_t bytes);

namespace Grunt {
// Grunt command byte. Server commands are named after the s_authCmds handler strings
// (ClientLink::CMD_*); SURVEY_RESULT and XFER_ACCEPT/RESUME/CANCEL are inferred from their senders.
enum GRUNT_COMMAND : uint8_t {
    CMD_AUTH_LOGON_CHALLENGE = 0x00,
    CMD_AUTH_LOGON_PROOF = 0x01,
    CMD_AUTH_RECONNECT_CHALLENGE = 0x02,
    CMD_AUTH_RECONNECT_PROOF = 0x03,
    CMD_SURVEY_RESULT = 0x04,
    CMD_REALM_LIST = 0x10,
    CMD_XFER_INITIATE = 0x30,
    CMD_XFER_DATA = 0x31,
    CMD_XFER_ACCEPT = 0x32,
    CMD_XFER_RESUME = 0x33,
    CMD_XFER_CANCEL = 0x34, // Also sent by FileComplete.
};

// Grunt logon challenge security flags, named after the ClientResponse setter each one enables.
enum GRUNT_SECURITY_FLAGS : uint8_t {
    GRUNT_SECURITY_PIN = 0x1,
    GRUNT_SECURITY_MATRIX = 0x2,
    GRUNT_SECURITY_TOKEN = 0x4,
};

// Shared server/hello-info protocol discriminator;unknown words remain raw.
enum SERVER_LINK_TYPE : uint32_t {
    SERVER_LINK_GRUNT = 0,
    SERVER_LINK_BATTLENET = 1,
};

struct CdKey {
    struct Info {
        uint16_t m_keyLength;
        uint8_t unused_0002[2];
        uint32_t m_productId;
        uint8_t m_publicValue [4];
        uint8_t m_hash [20];
    };

    uint32_t m_count;
    TSGrowableArray<Grunt::CdKey::Info> m_keys;
};

template <class T>
struct Command {
    uint8_t m_cmd;
    uint8_t unused_0001[3];
    const char* m_name;
    int32_t (T::*m_handler)(CDataStore& msg);

    static bool Process(CDataStore& msg, Grunt::Command<T>* commands, uint32_t commandCount, T& object, uint32_t& pos);
};

class ClientResponse {
    public:
    virtual bool Connected(const NETADDR& address) = 0;
    virtual bool Disconnected() = 0;
    virtual bool CantConnect() = 0;
    virtual bool OnlineIdle() = 0;
    virtual void GetLogonMethod() = 0;
    virtual void GetVersionProof(const uint8_t* versionChallenge) = 0;
    virtual void SetPinInfo(bool enabled, uint32_t seed, const uint8_t* salt) = 0;
    virtual void GetPinInfo(bool* enabled, uint8_t** salt, uint8_t** hash) = 0;
    virtual void SetMatrixInfo(bool enabled, uint8_t width, uint8_t height, uint8_t minDigits, uint8_t maxDigits, bool flipCoords, uint8_t challengeCount, uint64_t seed, const uint8_t* sessionKey, uint32_t sessionKeyLength) = 0;
    virtual void GetMatrixProof(bool* enabled, const uint8_t** proof) const = 0;
    virtual void SetTokenInfo(bool enabled, uint8_t required) = 0;
    virtual void GetTokenInfo(bool* enabled, char* token) = 0;
    virtual bool GetCdKeys(Grunt::CdKey& cdKey) = 0;
    virtual void GetFileStatus(const char* fileName, uint64_t size, const uint8_t* md5) = 0;
    virtual void LogonResult(Grunt::Result result, const uint8_t* sessionKey, uint32_t sessionKeyLength, uint16_t flags) = 0;
    virtual void ReconnectResult(Grunt::Result result, const uint8_t* sessionKey, uint32_t sessionKeyLength, uint16_t flags) = 0;
    virtual void FileData(const uint8_t* data, uint32_t size) = 0;
    virtual void RealmListResult(CDataStore* msg) = 0;
    virtual LOGIN_STATE NextSecurityState(LOGIN_STATE state) = 0;
    virtual int32_t GetServerId() = 0;
    virtual const uint8_t* GetVersionChallenge() = 0;
};

class Pending {
    public:
    struct Data {
        TSLink<Grunt::Pending::Data> m_link;
        uint32_t unused_0008;
        uint32_t m_id;
        uint32_t m_time;
    };

    uint32_t m_timeout;
    uint32_t unused_0008;
    SCritSect m_lock;
    TSExplicitList<Grunt::Pending::Data, offsetof(Grunt::Pending::Data, m_link)> m_list;

    virtual void Expired(Grunt::Pending::Data& data) = 0;

    Pending(uint32_t timeout);
    ~Pending();
    void CheckExpired(bool all);
    Grunt::Pending::Data* Remove(uint32_t id);
};

class Timer {
    public:
    class Event {
        public:
        uint32_t m_nextTime;
        uint32_t m_interval;
        TSLink<Grunt::Timer::Event> m_link;

        virtual void Call() = 0;
    };

    static uint32_t STORMAPI ThreadProc(void* param);

    SEvent m_event;
    SThread m_thread;
    SCritSect m_lock;
    TSExplicitList<Grunt::Timer::Event, offsetof(Grunt::Timer::Event, m_link)> m_list;

    Timer();
    ~Timer();
    void Insert(Grunt::Timer::Event& event);
    int32_t Pump();
    void Shutdown();
};

class ClientLink : public WowConnectionResponse, public Grunt::Pending, public Grunt::Timer::Event {
    public:
    // Reconstructed authentication lifecycle; SetState retains its raw signed32 API.
    enum CLIENT_STATE : int32_t {
        STATE_DISCONNECTED = 0,
        STATE_CONNECTING = 1,
        STATE_CONNECTED = 2,
        STATE_AUTH_CHALLENGE_PENDING = 3,
        STATE_LOGON_VERSION_PROOF_PENDING = 4,
        STATE_RECONNECT_VERSION_PROOF_PENDING = 5,
        STATE_ONLINE = 6,
    };

    struct Logon {
        const char* m_accountName;
        const char* m_password;
        uint32_t m_programId;
        uint32_t m_processor;
        uint32_t m_os;
        uint8_t m_versionMajor;
        uint8_t m_versionMinor;
        uint8_t m_versionPatch;
        uint8_t unused_0017[1];
        uint16_t m_build;
        uint8_t unused_001A[2];
        uint32_t m_locale;
        int32_t m_timeZone;
    };

    Grunt::Timer m_timer;
    int32_t m_serverId;
    uint32_t m_accountFlags;
    uint32_t m_surveyId;
    uint32_t m_localAddress;
    int32_t m_state;
    SRP6_Client m_srpClient;
    SCritSect m_lock;
    CDataStore m_datastore;
    WowConnection* m_connection;
    Grunt::ClientResponse* m_clientResponse;
    char m_accountName [1280];
    uint8_t m_serverChallenge [32];
    uint8_t m_reconnectKey [40];

    ~ClientLink() override;
    void WCMessageReady(WowConnection* conn, uint32_t timeStamp, CDataStore* msg) override;
    void WCConnected(WowConnection* conn, WowConnection* inbound, uint32_t timeStamp, const NETCONNADDR* addr) override;
    void WCCantConnect(WowConnection* conn, uint32_t timeStamp, const NETCONNADDR* addr) override;
    void WCDisconnected(WowConnection* conn, uint32_t timeStamp, const NETCONNADDR* addr) override;
    void WCDataReady(WowConnection* conn, uint32_t timeStamp, uint8_t* data, int32_t len) override;
    void Expired(Grunt::Pending::Data& data) override;
    void Call() override;

    ClientLink(Grunt::ClientResponse& clientResponse);
    int32_t CmdAuthLogonChallenge(CDataStore& msg);
    int32_t CmdAuthLogonProof(CDataStore& msg);
    int32_t CmdAuthReconnectChallenge(CDataStore& msg);
    int32_t CmdAuthReconnectProof(CDataStore& msg);
    int32_t CmdRealmList(CDataStore& msg);
    int32_t CmdXferData(CDataStore& msg);
    int32_t CmdXferInitiate(CDataStore& msg);
    void Connect(const char* address);
    void Disconnect();
    void FileComplete();
    void FileStatus(bool accept, uint64_t offset);
    void GetRealmList();
    void LogonNewSession(const Grunt::ClientLink::Logon& logon);
    void LogonStoredSession(const Grunt::ClientLink::Logon& logon);
    void SendSurveyData(uint16_t size, uint8_t* data);
    void SendSurveyFailed();
    void PackLogon(CDataStore& msg, const Grunt::ClientLink::Logon& logon);
    void ProveVersion(const uint8_t* versionChecksum);
    void Send(CDataStore& msg);
    void SetState(int32_t state);
    void Shutdown();
};

struct ServerHelloInfo {
    uint32_t m_realmType;
    uint32_t unk_0004;
    uint32_t unused_0008;
    uint32_t m_address;
    uint16_t m_port;
    uint8_t m_versionMajor;
    uint8_t m_versionMinor;
    uint8_t m_versionPatch;
    uint8_t unused_0015;
    uint16_t m_build;
    uint32_t unk_0018;
    uint32_t unk_001C;
    uint32_t unk_0020;
    uint32_t m_realmId;
    uint32_t unk_0028;
    char m_realmName [32];
    uint8_t unk_004C;
    uint8_t unused_004D[3];
    uint32_t m_linkType;
};

struct ServerLicense {
    uint32_t m_id;
    uint8_t m_hasExpiration;
    uint8_t unused_0005[3];
    uint32_t m_expiration;
};

struct ServerSessionInfo {
    uint32_t unk_0000;
    uint32_t m_accountId;
    uint32_t unk_0008;
    uint8_t unused_000C[4];
    uint64_t unk_0010;
    uint16_t unk_0018;
    uint8_t unused_001A[2];
    uint32_t unk_001C;
    uint8_t m_timeOptions;
    uint8_t unused_0021[3];
    uint32_t m_accountFlags;
    uint8_t unk_0028 [40];
    uint32_t unk_0050;
    uint32_t unk_0054;
    uint32_t m_os;
    uint8_t m_versionMajor;
    uint8_t m_versionMinor;
    uint8_t m_versionPatch;
    uint8_t unused_005F;
    uint16_t m_build;
    uint16_t m_timePlayedMinutes;
    uint16_t unk_0064;
    uint8_t m_expansionLevel;
    uint8_t unused_0067;
    int32_t unk_0068;
    uint32_t unk_006C;
    uint32_t m_referrerAccountId;
    int32_t m_referralTime;
    uint16_t unk_0078;
    uint8_t unused_007A[2];
    uint32_t unk_007C;
    uint16_t m_bnetLicenseCount;
    uint8_t unused_0082[2];
    Grunt::ServerLicense m_bnetLicenses [256];
    uint16_t m_wowLicenseCount;
    uint8_t unused_0C86[2];
    Grunt::ServerLicense m_wowLicenses [256];
};

class ServerResponse {
    public:
    virtual void unk_0000() = 0;
    virtual void unk_0004() = 0;
    virtual void unk_0008() = 0;
    virtual void Kick(uint32_t accountId, uint64_t guid, uint8_t reason) = 0;
    virtual bool GetHelloInfo(Grunt::ServerHelloInfo* info) = 0;
    virtual void unk_0014() = 0;
    virtual void ProveSessionResult(uint32_t context, uint8_t result, const Grunt::ServerSessionInfo* info, uint32_t linkType, bool notMac) = 0;
    virtual void HelloComplete() = 0;
    virtual void GetStrings(uint32_t id, uint32_t locale, CDataStore* msg) = 0;
    virtual void SunkenUpdate(uint32_t accountId, uint32_t sunkenId, bool online) = 0;
    virtual void SunkenOnline(uint32_t sunkenId, bool online) = 0;
};

class ServerLink : public WowConnectionResponse, public Grunt::Pending, public Grunt::Timer::Event {
    public:
    // The binary only stores SERVER_STATE_CONNECTED (after CmdGruntHello) and tests for it before
    // sending; other values are unknown. Name inferred.
    enum SERVER_STATE : int32_t {
        SERVER_STATE_NONE = 0,
        SERVER_STATE_CONNECTED = 3,
    };

    struct Feature {
        uint32_t m_id;
        uint32_t m_version;
    };

    struct Request : public Grunt::Pending::Data {
        uint32_t m_context;
    };

    static void PutFeatures(CDataStore& msg);

    Grunt::Timer m_timer;
    uint32_t unused_0094;
    uint32_t unk_0098;
    uint32_t m_publicAddress;
    uint32_t m_serverAddress;
    uint8_t unused_00A4[8];
    uint32_t m_lastPongTime;
    int32_t m_state; // SERVER_STATE
    const char* m_serverName;
    uint8_t unused_00B8[8];
    SCritSect m_lock;
    uint8_t unused_00E8[24];
    WowConnection* m_connection;
    uint8_t unused_0104[96];
    uint32_t m_linkType;
    Grunt::ServerResponse* m_response;

    int32_t CmdGruntAuthChallenge(CDataStore& msg);
    int32_t CmdGruntAuthVerify(CDataStore& msg);
    int32_t CmdGruntConnPing(CDataStore& msg);
    int32_t CmdGruntConnPong(CDataStore& msg);
    int32_t CmdGruntHello(CDataStore& msg);
    int32_t CmdGruntKick(CDataStore& msg);
    int32_t CmdGruntPcWarning(CDataStore& msg);
    int32_t CmdGruntProveSession(CDataStore& msg);
    int32_t CmdGruntStrings(CDataStore& msg);
    int32_t CmdGruntSunkenOnline(CDataStore& msg);
    int32_t CmdGruntSunkenUpdate(CDataStore& msg);
    const char* GetLinkTypeName() const;
    void Send(CDataStore& msg);
    void SendConnected(CDataStore& msg);
    void SendFeatures();
    void SendStrings(uint32_t id, uint32_t locale);
};
}

template <class T>
bool Grunt::Command<T>::Process(CDataStore& msg, Grunt::Command<T>* commands, uint32_t commandCount, T& object, uint32_t& pos) {
    while (CanReadNumBytes(msg, 1)) {
        uint8_t cmd;
        msg.Get(cmd);

        uint32_t i;

        for (i = 0; i < commandCount; i++) {
            if (commands[i].m_cmd == cmd) {
                break;
            }
        }

        if (i >= commandCount) {
            DebugLog("Bad command received [0x%02X] (unrecognized command)", cmd);
        } else {
            int32_t result = (object.*commands[i].m_handler)(msg);

            if (result == 0) {
                return true;
            }

            if (result == 2) {
                pos = msg.m_read;
                continue;
            }

            if (result != 1) {
                continue;
            }

            DebugLog("Bad command received [0x%02X] (Corrupt)", cmd);
        }

        uint32_t bytes = msg.m_size - msg.m_read;

        if (bytes >= 128) {
            bytes = 128;
        }

        void* data;
        msg.GetDataInSitu(data, bytes);

        if (data && bytes) {
            DebugLog("%u bytes", bytes);
        }

        return false;
    }

    return true;
}

#endif
