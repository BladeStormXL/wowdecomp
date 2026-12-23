#ifndef WOW_SOURCE_WOWSERVICES_WOWCONNECTION_H
#define WOW_SOURCE_WOWSERVICES_WOWCONNECTION_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/platform/OsTcp.h"
#include "engine/storm/Types.h"
#include "engine/storm/SLock.h"
#include "game/network/login/Types.h"
#include "engine/base/BitField.h"

class CDataStore;
class WowConnectionResponse;

typedef Blizzard::Lock::Atomic ATOMIC32;

class WowConnectionNet;

void ARC4PrepareKey(const uint8_t* key, uint32_t length, SARC4Key* state);

class WowConnection {
    public:
    struct SENDNODE : public TSLinkedNode<WowConnection::SENDNODE> {
        uint8_t* data;
        uint32_t size;
        uint32_t offset;
        uint32_t datasize;
        uint8_t header [8];
        uint32_t sendTime;
        uint32_t allocsize;

        SENDNODE(const void* data, int32_t size, uint8_t* buffer, bool raw);
        SENDNODE(const WowConnection::SENDNODE& source, uint8_t* buffer);
    };

    struct IDBITS : public TSBitField<TSFixedArray<uint32_t>> {

        void Or(const WowConnection::IDBITS& source);
        void SetCount(uint32_t count);
    };

    static WowConnection::IDBITS s_idBits;
    static SCritSect s_idLock;
    static uint64_t s_sendBytes;
    static WowConnectionNet* s_network;
    static int32_t s_lagTestDelayMin;
    static int32_t s_lagTestDelayMax;
    static bool (*s_verifyAddr)(const NETADDR* addr);

    private:
    friend class WowConnectionNet;

    ATOMIC32 m_refCount;
    int32_t m_sock;
    int32_t m_oldsock;
    uint8_t unused_000C;
    uint8_t unused_000D[3];
    WOW_CONN_STATE m_connState;
    WowConnectionResponse* m_response;
    int32_t unused_0018;
    uint8_t* m_readBuffer;
    int32_t m_readBytes;
    int32_t m_readBufferSize;
    SCritSect m_outLock;
    int32_t unused_0050;
    int32_t unused_0054;
    int32_t unused_0058;
    int32_t unused_005C;
    int32_t unused_0060;
    uint16_t unused_0064;
    uint8_t unused_0066[2];
    void (*m_threadInit)();
    uint32_t m_connectAddress;
    uint16_t m_connectPort;
    uint8_t unused_0072[2];
    int32_t m_connectRetryInterval;
    int32_t unused_0078;
    int32_t unused_007C;
    NETCONNADDR m_peer;
    int32_t unused_00A0;
    SCritSect m_responseLock;
    int32_t m_responseRef;
    uintptr_t m_responseRefThread;
    WowConnectionResponse* m_pendingResponse;
    TSLink<WowConnection> m_netLink;
    TSList<WowConnection::SENDNODE> m_sendList;
    int32_t m_sendDepth;
    int32_t m_sendDepthBytes;
    int32_t m_maxSendDepth;
    int32_t m_serviceFlags;
    TSList<WowConnection::SENDNODE> m_lagTestRecvList;
    SCritSect m_lock;
    friend class WowConnectionNet; // (inferred)
    int32_t m_serviceCount;

    public:
    int32_t unused_0134;
    void* m_event;
    WOWC_TYPE m_type;
    uint8_t m_notifyWriteReady;
    uint8_t unused_0141[3];
    int32_t unused_0144;
    SARC4Key m_sendKey;
    SARC4Key m_receiveKey;
    uint8_t m_sendKeyInit [20];
    uint8_t m_receiveKeyInit [20];
    bool m_encrypt;
    uint8_t m_sendEncryptedOpcodeSize; // (inferred)
    uint8_t m_receiveEncryptedOpcodeSize; // (inferred)
    uint8_t unused_0377[1];

    static void DestroyOsNet();
    static int32_t InitOsNet(bool (*netAddrFilter)(const NETADDR* addr), void (*threadInit)(), int32_t numThreads, bool useEngine);
    static void MarkSocketId(int32_t sock);

    WowConnection(WowConnectionResponse* response, void (*threadInit)());
    WowConnection(int32_t sock, const NETADDR* addr, WowConnectionResponse* response);
    ~WowConnection();
    void AcquireResponseRef();
    void AddRef();
    void CheckAccept();
    void CheckConnect();
    bool Connect(const char* address, int32_t retryms);
    bool Connect(const char* host, uint16_t port, int32_t retryms);
    bool Connect(uint32_t addr, uint16_t port, int32_t retryms);
    void Disconnect();
    void DoDisconnect();
    void DoExceptions();
    void DoMessageReads();
    void DoReads();
    void DoStreamReads();
    void DoWrites();
    void Encrypt(uint8_t* data, uint32_t length);
    void FreeSendList();
    uint32_t GetConnectAddress() const { return this->m_connectAddress; } // (inferred)
    bool IsEncrypted() const { return this->m_encrypt; } // (inferred)
    WowConnection::SENDNODE* NewSendNodeCopy(const WowConnection::SENDNODE* source, int32_t size);
    WowConnection::SENDNODE* NewSendNodePacket(const void* data, int32_t size, bool raw);
    char* PeerAddrToStr(char* buffer, uint32_t size);
    int32_t Release();
    void ReleaseResponseRef();
    WC_SEND_RESULT Send(uint8_t* data, int32_t size, bool raw);
    WC_SEND_RESULT SendPacket(CDataStore* msg, int32_t headroom);
    void SetEncryption(bool enabled);
    void SetEncryptedOpcodeSizes(uint8_t sendSize, uint8_t receiveSize) { // (inferred)
        this->m_sendEncryptedOpcodeSize = sendSize;
        this->m_receiveEncryptedOpcodeSize = receiveSize;
    }
    void SetEncryptionKey(const uint8_t* key, uint8_t keyLength, uint8_t direction, const uint8_t* seed, uint8_t seedLength);
    void SetResponse(WowConnectionResponse* response, bool deferred);
    void SetSendTime(WowConnection::SENDNODE* node);
    WOW_CONN_STATE GetState() const { return this->m_connState; }
    void SetType(WOWC_TYPE type);
    void StartConnect();

    private:
    void CloseSocket(int32_t sock);
    void FreeSendNode(WowConnection::SENDNODE* sn);
    void Init(WowConnectionResponse* response, void (*threadInit)());
    void SetState(WOW_CONN_STATE state);
};

class WowConnectionResponse {
    public:
    virtual ~WowConnectionResponse();
    virtual void WCMessageReady(WowConnection* conn, uint32_t timeStamp, CDataStore* msg) = 0;
    virtual void WCConnected(WowConnection* conn, WowConnection* inbound, uint32_t timeStamp, const NETCONNADDR* addr) = 0;
    virtual void WCCantConnect(WowConnection* conn, uint32_t timeStamp, const NETCONNADDR* addr) = 0;
    virtual void WCDisconnected(WowConnection* conn, uint32_t timeStamp, const NETCONNADDR* addr) = 0;
    virtual void WCGlobalLock();
    virtual void WCGlobalUnlock();
    virtual void WCDataReady(WowConnection* conn, uint32_t timeStamp, uint8_t* data, int32_t len);
    virtual void WCWriteReady(WowConnection* connection);
    virtual void NotifyAboutToDoReads();
    virtual void NotifySendDepthExceeded(WowConnection* connection);
};

class ServerConnection {
    public:
    uint8_t unused_0000[4];
    uint32_t unused_0004;
    uint8_t unused_0008[8];
    uint32_t unused_0010;
    uint32_t unused_0014;
    uint8_t unused_0018[180];
    uint32_t unused_00CC;
    uint32_t unused_00D0;
    uint32_t unused_00D4;
    uint8_t unused_00D8[16];
    uint32_t unused_00E8;
    uint32_t unused_00EC;
    uint32_t unused_00F0;
    uint32_t unused_00F4;
    uint8_t unused_00F8[596];
    uint32_t unused_034C;
    uint32_t unused_0350;
    uint32_t unused_0354;
    uint32_t unused_0358;
    uint32_t unused_035C;
    uint32_t unused_0360;
    uint32_t unused_0364;
    uint32_t unused_0368;
    uint32_t unused_036C;
    uint32_t unused_0370;
    uint8_t unused_0374;
    uint8_t unused_0375;
};

class WoWConnection {
    public:
    uint8_t unused_0000[232];
    uint32_t unused_00E8;
    uint8_t unused_00EC[24];
    uint32_t unused_0104;
};

#endif
