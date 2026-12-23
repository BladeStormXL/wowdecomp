#ifndef WOW_SOURCE_NET_NETCLIENT_NETCLIENT_H
#define WOW_SOURCE_NET_NETCLIENT_NETCLIENT_H

#include <cstddef>
#include <cstdint>
#include "engine/base/CDataStore.h"
#include "engine/event/Types.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/storm/SLock.h"
#include "game/network/connection/Types.h"
#include "game/network/Types.h"
#include "game/entities/objects/Object_C.h"
#include "game/network/connection/WowConnection.h"

class CGObject_C;
class CHashKeyGUID;
class ClientConnection;
class ClntObjMgr;

class ClntObjMgr {
    public:
    TSHashTable<CGObject_C, CHashKeyGUID> m_objects;
    TSHashTable<CGObject_C, CHashKeyGUID> m_lazyCleanupObjects;
    TSList<CGObject_C> m_lazyCleanupFifo [7];
    TSList<CGObject_C> m_visibleObjects;
    TSList<CGObject_C> m_reenabledObjects;
    uint8_t unused_00BC[4];
    WOWGUID m_activePlayer;
    PLAYER_TYPE m_type;
    uint32_t m_mapID;
    ClientConnection* m_net;
    uint8_t unused_00D4[4];
};

class AuthenticationChallenge {
    public:
    uint32_t m_serverSeed;
    uint32_t unused_0004;
    uint64_t m_proof;
};

struct LoginData {
    char m_account [1280];
    int32_t m_loginServerID;
    uint8_t m_sessionKey [40];
    int32_t m_loginServerType;
};

typedef int32_t (* MESSAGE_HANDLER_interface )(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

typedef MESSAGE_HANDLER_interface MESSAGE_HANDLER;

class NetClient;

struct NETEVENTQUEUENODE : public TSLinkedNode<NETEVENTQUEUENODE> {
    EVENTID m_eventId;
    uint32_t m_timeReceived;
    void* m_data;
    uint32_t m_dataSize;
};

class NETEVENTQUEUE {
    private:
    NetClient* m_client;
    SCritSect m_critSect;
    TSList<NETEVENTQUEUENODE> m_eventQueue;

    public:
    NETEVENTQUEUE(NetClient* client);
    ~NETEVENTQUEUE();
    void AddEvent(EVENTID eventId, void* conn, NetClient* client, const void* data, uint32_t bytes);
    void Clear();
    void Poll();
};

class NetClient : public WowConnectionResponse {
    friend class ClientServices; // (inferred) uses Connect
    friend class NETEVENTQUEUE;

    int32_t AddRef() { // (inferred)
        int32_t newval = this->m_refCount.Increment();
        STORM_ASSERT(newval > 0);
        return newval;
    }

    int32_t DelRef() { // (inferred)
        int32_t newval = this->m_refCount.Decrement();
        STORM_ASSERT(newval >= 0);
        return newval;
    }

    static uint32_t s_clientCount;

    struct HELDMESSAGE : public TSLinkedNode<NetClient::HELDMESSAGE> {
        CDataStore m_msg;

        ~HELDMESSAGE();
    };

    protected:
    LoginData m_loginData;

    private:
    NETSTATE m_netState;
    bool m_suspended;
    uint8_t unused_0539[3];
    MESSAGE_HANDLER m_handlers [NUM_MSG_TYPES];
    void* m_handlerParams [NUM_MSG_TYPES];
    NETEVENTQUEUE* m_netEventQueue;
    WowConnection* m_serverConnection;
    WowConnection* m_newConnection;
    uint32_t m_redirectKey;
    ATOMIC32 m_refCount;
    bool m_deleteMe;
    uint8_t unused_2E49[3];
    uint32_t m_pingSent;
    uint32_t m_pingSequence;
    uint32_t m_latency [16];
    uint32_t m_latencyStart;
    uint32_t m_latencyEnd;
    uint32_t m_bytesSent;
    uint32_t m_bytesReceived;
    uint32_t m_connectedTimestamp;
    SCritSect m_pingLock;
    ClntObjMgr* m_objMgr;
    TSList<NetClient::HELDMESSAGE> m_heldMessages;

    public:
    ~NetClient() override;
    private:
    void WCMessageReady(WowConnection* conn, uint32_t timeStamp, CDataStore* msg) override;
    void WCConnected(WowConnection* conn, WowConnection* inbound, uint32_t timeStamp, const NETCONNADDR* addr) override;
    void WCCantConnect(WowConnection* conn, uint32_t timeStamp, const NETCONNADDR* addr) override;
    void WCDisconnected(WowConnection* conn, uint32_t timeStamp, const NETCONNADDR* addr) override;
    public:
    virtual int32_t Initialize();
    virtual void Destroy();
    virtual int32_t DelayedDelete();
    virtual int32_t HandleData(uint32_t timeReceived, void* data, int32_t size);
    virtual void HandleAuthChallenge(AuthenticationChallenge* challenge) = 0;
    virtual int32_t HandleConnect();
    virtual int32_t HandleDisconnect();
    virtual int32_t HandleCantConnect();
    virtual void ValidateMessageId(uint32_t msgId);

    NetClient();
    int32_t ConnectInternal(const char* host, uint16_t port);
    void EnableEncryption(WowConnection* connection, const uint8_t* seed, uint8_t seedLength);
    void GetNetStats(float& bandwidthIn, float& bandwidthOut, uint32_t& latency);
    uint8_t* GetSessionKey();
    NETSTATE GetNetState() const { return this->m_netState; } // (inferred)
    void HandleAuthChallenge(WowConnection* connection, CDataStore* msg);
    void HandleIdle();
    void HandlePong(WowConnection* connection, CDataStore* msg);
    void HandleRedirectClient(WowConnection* connection, CDataStore* msg);
    void HandleResumeComms(WowConnection* connection, CDataStore* msg);
    void HandleSuspendComms(WowConnection* connection, CDataStore* msg);
    int32_t ProcessMessage(uint32_t timeReceived, CDataStore* msg, int32_t unused4);

    /**
     * Gets the whole messages whose number the table of handlers does not hold, the two bytes of the number read. It
     * answers nonzero when it took the message. One for all the connections, null by default.
     */
    typedef int32_t (*UNKNOWN_MESSAGE_HANDLER)(uint32_t msgId, uint32_t timeReceived, CDataStore* msg);
    static UNKNOWN_MESSAGE_HANDLER s_unknownMessageHandler;

    void PollEventQueue();
    void Disconnect();
    void ResetHandler(NETMESSAGE msgId);
    void Send(CDataStore* msg);
    void SetMessageHandler(NETMESSAGE msgId, MESSAGE_HANDLER handler, void* param);
    void SetLoginData(LoginData* loginData);
    void SetObjectManager(ClntObjMgr* mgr) { this->m_objMgr = mgr; } // (inferred)

    private:
    static void PopObjMgr();
    static void PushObjMgr(ClntObjMgr* mgr);
    void Ping();
    int32_t Connect(const char* address);
};

class CNetClient {
    public:
    uint32_t unused_0000;
    uint8_t unused_0004[1328];
    uint32_t unused_0534;
    uint8_t unused_0538[4];
    uint32_t unused_053C;
    uint8_t unused_0540[5240];
    uint32_t unused_19B8;
    uint8_t unused_19BC[5244];
    uint32_t unused_2E38;
    uint8_t unused_2E3C[256];
    uint32_t unused_2F3C;
    uint8_t unused_2F40[4];
    uint32_t unused_2F44;
    uint32_t unused_2F48;
    uint32_t unused_2F4C;
    uint32_t unused_2F50;
    uint32_t unused_2F54;
    uint8_t unused_2F58[1];
    uint8_t unused_2F59;
    uint8_t unused_2F5A[2];
    uint32_t unused_2F5C;
};

struct NETCLIENTNODE : public TSLinkedNode<NETCLIENTNODE> {
    NetClient* client;
};

#endif
