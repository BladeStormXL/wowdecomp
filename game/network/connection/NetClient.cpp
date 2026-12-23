#include "engine/base/Profile.h"
#include "game/network/connection/NetClient.h"
#include <cstdlib>
#include <cstring>
#include <new>
#include "engine/base/Prop.h"
#include "engine/blizzard-core/util/SHA1.h"
#include "engine/console/IConsole.h"
#include "engine/event/Types.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/network/login/HMAC.h"

static TSList<NETCLIENTNODE> s_clientList;

static HPROPCONTEXT s_propContext;

static uint32_t s_stats[6];

NetClient::UNKNOWN_MESSAGE_HANDLER NetClient::s_unknownMessageHandler;

static uint32_t s_initializeTime;

static uint32_t s_idleStats[4];

uint32_t NetClient::s_clientCount;

static bool __stdcall ComputeProofOfWork(const SHA1_CONTEXT* context, uint32_t difficulty, uint64_t* proof) {
    uint64_t nonce = 0;

    while (true) {
        SHA1_CONTEXT attempt;
        memcpy(&attempt, context, sizeof(attempt));
        SHA1_Update(&attempt, reinterpret_cast<const uint8_t*>(&nonce), sizeof(nonce));

        uint8_t digest[20];
        SHA1_Final(digest, &attempt);

        uint8_t bits = 0;
        int32_t i = 0;

        while (!digest[i]) {
            i++;
            bits += 8;

            if (i >= 20) {
                break;
            }
        }

        if (i < 20) {
            for (uint8_t value = digest[i]; !(value & 1); value >>= 1) {
                bits++;
            }
        }

        if (bits >= difficulty) {
            break;
        }

        if (++nonce == 0) {
            return false;
        }
    }

    *proof = nonce;

    return true;
}

void NetClient::WCMessageReady(WowConnection* conn, uint32_t timeStamp, CDataStore* msg) {
    uint32_t size = msg->m_size;
    void* data;
    msg->GetDataInSitu(data, size);
    InterlockedExchangeAdd(reinterpret_cast<volatile LONG*>(&this->m_bytesReceived), msg->m_size);
    msg->m_read = 0;

    uint16_t msgId;
    msg->Get(msgId);

    switch (msgId) {
        case SMSG_CONNECT_TO:
            this->HandleRedirectClient(conn, msg);
            return;

        case SMSG_PONG:
            this->HandlePong(conn, msg);
            return;

        case SMSG_AUTH_CHALLENGE:
            this->HandleAuthChallenge(conn, msg);
            return;

        case SMSG_SUSPEND_COMMS:
            this->HandleSuspendComms(conn, msg);
            return;

        case SMSG_RESUME_COMMS:
            this->HandleResumeComms(conn, msg);
            return;

        default:
            break;
    }

    if (conn == this->m_serverConnection && !this->m_suspended) {
        msg->m_read = msg->m_size;
        this->m_netEventQueue->AddEvent(EVENT_ID_NET_DATA, conn, this, data, size);
    } else {
        conn->Disconnect();
    }
}

NETEVENTQUEUE::NETEVENTQUEUE(NetClient* client) {
    this->m_client = client;
}

void NETEVENTQUEUE::Poll() {
    this->m_critSect.Enter();

    bool destroyed = false;
    this->m_client->AddRef();

    for (NETEVENTQUEUENODE* node = this->m_eventQueue.Head(); node; node = this->m_eventQueue.Next(node)) {
        NetClient* client = this->m_client;

        if (!client->m_deleteMe) {
            switch (node->m_eventId) {
                case EVENT_ID_NET_DATA:
                    client->HandleData(node->m_timeReceived, node->m_data, node->m_dataSize);
                    break;

                case EVENT_ID_NET_CONNECT:
                    client->HandleConnect();
                    break;

                case EVENT_ID_NET_DISCONNECT:
                    client->HandleDisconnect();
                    break;

                case EVENT_ID_NET_CANTCONNECT:
                    client->HandleCantConnect();
                    break;

                case EVENT_ID_NET_DESTROY:
                    client->m_deleteMe = true;
                    destroyed = true;
                    break;

                case EVENT_ID_NET_AUTH_CHALLENGE:
                    client->HandleAuthChallenge(static_cast<AuthenticationChallenge*>(node->m_data));
                    break;

                default:
                    break;
            }
        }

        client = this->m_client;

        if (client->DelRef() == 0 && client->m_deleteMe) {
            delete client;
        }
    }

    if (!destroyed) {
        this->m_client->HandleIdle();
    }

    // The client owns this queue: the queue is emptied and its lock left before the client may go, and nothing
    // of the queue is used after.
    NetClient* client = this->m_client;
    this->m_eventQueue.Clear();
    bool last = client->DelRef() == 0 && client->m_deleteMe;
    this->m_critSect.Leave();

    if (last) {
        delete client;
    }
}

static void InitializePropContext() {
    if (PropGetSelectedContext() != s_propContext) {
        PropSelectContext(s_propContext);
    }
}

int32_t NetClient::Initialize() {
    STORM_ASSERT(m_netState == NS_UNINITIALIZED);

    if (!NetClient::s_clientCount) {
        s_propContext = PropGetSelectedContext();

        int32_t result = WowConnection::InitOsNet(nullptr, InitializePropContext, 1, false);

        if (!result) {
            return result;
        }
    }

    NetClient::s_clientCount++;

    this->m_netEventQueue = new (SMemAlloc(sizeof(NETEVENTQUEUE), __FILE__, __LINE__, 0)) NETEVENTQUEUE(this);
    STORM_ASSERT(m_netEventQueue);
    memset(this->m_handlers, 0, sizeof(this->m_handlers));
    memset(this->m_handlerParams, 0, sizeof(this->m_handlerParams));
    this->m_serverConnection = new (SMemAlloc(sizeof(WowConnection), __FILE__, __LINE__, 0)) WowConnection(this, nullptr);
    STORM_ASSERT(m_serverConnection);
    this->m_netState = NS_INITIALIZED;
    s_initializeTime = OsGetAsyncTimeMs();

    return 1;
}

int32_t NetClient::ConnectInternal(const char* host, uint16_t port) {
    if (this->m_netState != NS_INITIALIZED) {
        SErrDisplayAppFatal("Expected (m_netState == NS_INITIALIZED), got %d", this->m_netState);
    }

    this->m_netState = NS_CONNECTING;
    this->m_serverConnection->Connect(host, port, -1);

    if (this->m_newConnection) {
        this->m_newConnection->SetResponse(nullptr, false);
        this->m_newConnection->Disconnect();
        this->m_newConnection->Release();
        this->m_newConnection = nullptr;
    }

    return 1;
}

void NetClient::SetLoginData(LoginData* loginData) {
    memcpy(&this->m_loginData, loginData, sizeof(this->m_loginData));
}

uint8_t* NetClient::GetSessionKey() {
    return this->m_loginData.m_sessionKey;
}

void NetClient::SetMessageHandler(NETMESSAGE msgId, MESSAGE_HANDLER handler, void* param) {
    STORM_ASSERT(static_cast<uint32_t>(msgId) < NUM_MSG_TYPES);
    STORM_ASSERT(handler);
    STORM_ASSERT(m_handlers[msgId] == nullptr);
    this->m_handlers[msgId] = handler;
    this->m_handlerParams[msgId] = param;
}

void NetClient::ResetHandler(NETMESSAGE msgId) {
    STORM_ASSERT(static_cast<uint32_t>(msgId) < NUM_MSG_TYPES);
    this->m_handlers[msgId] = nullptr;
    this->m_handlerParams[msgId] = nullptr;
}

int32_t NetClient::ProcessMessage(uint32_t timeReceived, CDataStore* msg, int32_t unused4) {
    s_stats[4]++;

    uint16_t msgId;
    msg->Get(msgId);
    this->ValidateMessageId(msgId);
    PROFILE_ZONE_N("Net message");
    PROFILE_ZONE_VALUE(msgId);

    if (msgId < NUM_MSG_TYPES && this->m_handlers[msgId]) {
        return this->m_handlers[msgId](this->m_handlerParams[msgId], static_cast<NETMESSAGE>(msgId), timeReceived, msg);
    }

    // A message cut before the end of its number left msgId unset: it is not valid, and is never handed over.
    if (NetClient::s_unknownMessageHandler && msg->IsValid() && msgId >= NUM_MSG_TYPES && NetClient::s_unknownMessageHandler(msgId, timeReceived, msg)) {
        return 1;
    }

    msg->Reset();

    return 0;
}

void NetClient::ValidateMessageId(uint32_t msgId) {
}

void NetClient::WCConnected(WowConnection* conn, WowConnection* inbound, uint32_t timeStamp, const NETCONNADDR* addr) {
    if (conn != this->m_serverConnection) {
        return;
    }

    this->m_pingLock.Enter();
    this->m_connectedTimestamp = timeStamp;
    this->m_bytesReceived = 0;
    this->m_bytesSent = 0;
    this->m_latencyStart = 0;
    this->m_latencyEnd = 0;
    this->m_pingSent = OsGetAsyncTimeMs();
    this->m_pingLock.Leave();

    this->m_netEventQueue->AddEvent(EVENT_ID_NET_CONNECT, conn, this, nullptr, 0);
}

void NetClient::GetNetStats(float& bandwidthIn, float& bandwidthOut, uint32_t& latency) {
    this->m_pingLock.Enter();

    double elapsed = (OsGetAsyncTimeMs() - this->m_connectedTimestamp) * 0.001;
    bandwidthIn = this->m_bytesReceived * 0.0009765625 / elapsed;
    bandwidthOut = 0.0009765625 * this->m_bytesSent / elapsed;

    uint32_t count = 0;
    uint32_t total = 0;
    uint32_t index = this->m_latencyStart;
    uint32_t end = this->m_latencyEnd;

    while (index != end) {
        if (index >= 16) {
            index = 0;

            if (!end) {
                break;
            }
        }

        total += this->m_latency[index++];
        count++;
    }

    latency = count ? total / count : 0;

    this->m_pingLock.Leave();
}

void NetClient::PollEventQueue() {
    this->m_netEventQueue->Poll();
}

int32_t NetClient::Connect(const char* hostName) {
    STORM_ASSERT(hostName);

    if (this->m_netState != NS_INITIALIZED) {
        SErrDisplayAppFatal("Expected (m_netState == NS_INITIALIZED), got %d", this->m_netState);
    }

    uint16_t port = 9090;
    char host[1024];
    SStrCopy(host, hostName, sizeof(host));

    char* separator = SStrChr(host, ':');

    if (separator) {
        *separator = '\0';
        port = atol(separator + 1);
    }

    this->m_serverConnection->SetEncryption(false);
    this->m_netState = NS_INITIALIZED;

    return this->ConnectInternal(host, port);
}

int32_t NetClient::HandleData(uint32_t timeReceived, void* data, int32_t size) {
    if (this->m_objMgr) {
        NetClient::PushObjMgr(this->m_objMgr);
    }

    s_stats[3] += size + 2;

    if (this->m_netState == NS_CONNECTED) {
        CDataStore theMessage(static_cast<uint8_t*>(data), size);
        this->ProcessMessage(timeReceived, &theMessage, 0);
    }

    NetClient::PopObjMgr();

    return 1;
}

int32_t NetClient::HandleConnect() {
    if (this->m_objMgr) {
        NetClient::PushObjMgr(this->m_objMgr);
    }

    this->m_netState = NS_CONNECTED;
    NetClient::PopObjMgr();

    return 1;
}

int32_t NetClient::HandleDisconnect() {
    if (this->m_objMgr) {
        NetClient::PushObjMgr(this->m_objMgr);
    }

    STORM_ASSERT(m_netState == NS_CONNECTED || m_netState == NS_DISCONNECTING);
    this->m_netState = NS_INITIALIZED;
    ConsolePrintf("NetClient::HandleDisconnect()");
    CGlueMgr::NetDisconnectHandler(this);
    NetClient::PopObjMgr();

    return 1;
}

int32_t NetClient::HandleCantConnect() {
    if (this->m_objMgr) {
        NetClient::PushObjMgr(this->m_objMgr);
    }

    STORM_ASSERT(m_netState == NS_CONNECTING);
    this->m_netState = NS_INITIALIZED;
    NetClient::PopObjMgr();

    return 1;
}

void NetClient::HandlePong(WowConnection* connection, CDataStore* msg) {
    if (connection != this->m_serverConnection || this->m_suspended) {
        connection->Disconnect();
        return;
    }

    this->m_pingLock.Enter();

    uint32_t sequence;
    msg->Get(sequence);

    if (sequence != this->m_pingSequence) {
        ConsolePrintf("Received pong with old sequence");
        this->m_pingLock.Leave();
        return;
    }

    this->m_latency[this->m_latencyEnd++] = OsGetAsyncTimeMs() - this->m_pingSent;

    if (this->m_latencyEnd >= 16) {
        this->m_latencyEnd = 0;
    }

    if (this->m_latencyEnd == this->m_latencyStart) {
        if (++this->m_latencyStart >= 16) {
            this->m_latencyStart = 0;
        }
    }

    this->m_pingLock.Leave();
}

void NetClient::EnableEncryption(WowConnection* connection, const uint8_t* seed, uint8_t seedLength) {
    connection->SetEncryptionKey(this->m_loginData.m_sessionKey, sizeof(this->m_loginData.m_sessionKey), 1, seed, seedLength);
    connection->SetEncryptedOpcodeSizes(4, 2);
    connection->SetEncryption(true);
}

void NetClient::WCDisconnected(WowConnection* conn, uint32_t timeStamp, const NETCONNADDR* addr) {
    this->m_pingLock.Enter();
    OsGetAsyncTimeMs();

    float bytesIn;
    float bytesOut;
    uint32_t latency;
    this->GetNetStats(bytesIn, bytesOut, latency);

    this->m_pingLock.Leave();

    if (this->m_netEventQueue) {
        this->m_netEventQueue->AddEvent(EVENT_ID_NET_DISCONNECT, conn, this, nullptr, 0);
    }
}

void NetClient::HandleAuthChallenge(WowConnection* connection, CDataStore* msg) {
    AuthenticationChallenge* challenge = static_cast<AuthenticationChallenge*>(SMemAlloc(sizeof(AuthenticationChallenge), __FILE__, __LINE__, 0));

    uint32_t difficulty;
    msg->Get(difficulty);
    msg->Get(challenge->m_serverSeed);

    // The work asked doubles with each bit: past this many the answer would not come in the life of the connection.
    static constexpr uint32_t MAX_PROOF_OF_WORK_BITS = 24;

    if (difficulty > MAX_PROOF_OF_WORK_BITS || msg->failed()) {
        SMemFree(challenge, __FILE__, __LINE__, 0);
        connection->Disconnect();
        return;
    }

    uint32_t seeds[8];

    for (int32_t i = 0; i < 8; i++) {
        msg->Get(seeds[i]);
    }

    SHA1_CONTEXT context;
    SHA1_Init(&context);
    SHA1_Update(&context, reinterpret_cast<const uint8_t*>(this->m_loginData.m_account), SStrLen(this->m_loginData.m_account));

    for (int32_t i = 0; i < 8; i++) {
        SHA1_Update(&context, reinterpret_cast<const uint8_t*>(&seeds[i]), sizeof(seeds[i]));
    }

    if (!ComputeProofOfWork(&context, difficulty, &challenge->m_proof)) {
        connection->Disconnect();
    } else if (connection == this->m_serverConnection) {
        this->m_netEventQueue->AddEvent(EVENT_ID_NET_AUTH_CHALLENGE, connection, this, challenge, sizeof(AuthenticationChallenge));
    } else if (connection == this->m_newConnection) {
        CDataStore reply;
        reply.Put(static_cast<uint32_t>(CMSG_AUTH_CONTINUED_SESSION));
        reply.PutString(this->m_loginData.m_account);
        reply.Put(challenge->m_proof);

        SHA1_Init(&context);
        SHA1_Update(&context, reinterpret_cast<const uint8_t*>(this->m_loginData.m_account), SStrLen(this->m_loginData.m_account));
        SHA1_Update(&context, this->m_loginData.m_sessionKey, sizeof(this->m_loginData.m_sessionKey));
        SHA1_Update(&context, reinterpret_cast<const uint8_t*>(&challenge->m_serverSeed), sizeof(challenge->m_serverSeed));

        uint8_t digest[20];
        SHA1_Final(digest, &context);
        reply.PutData(digest, sizeof(digest));
        reply.Finalize();

        this->m_newConnection->SendPacket(&reply, 0);

        WowConnection* redirect = this->m_newConnection;
        redirect->SetEncryptionKey(this->m_loginData.m_sessionKey, sizeof(this->m_loginData.m_sessionKey), 1, reinterpret_cast<const uint8_t*>(seeds), sizeof(seeds));
        redirect->SetEncryptedOpcodeSizes(4, 2);
        redirect->SetEncryption(true);
    } else {
        connection->Disconnect();
    }

    if (challenge) {
        SMemFree(challenge, "delete", SLOG_FUNCTION, 0);
    }
}

NetClient::NetClient() {
    this->m_netState = NS_UNINITIALIZED;
    this->m_netEventQueue = nullptr;
    this->m_serverConnection = nullptr;
    this->m_newConnection = nullptr;
    this->m_suspended = false;
    this->m_refCount.m_value = 0;
    this->m_deleteMe = false;
    this->m_pingSent = 0;
    this->m_pingSequence = 0;
    this->m_bytesSent = 0;
    this->m_bytesReceived = 0;
    this->m_connectedTimestamp = 0;
    this->m_objMgr = nullptr;

    NETCLIENTNODE* node = s_clientList.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    node->client = this;
}

void NetClient::Send(CDataStore* msg) {
    if (this->m_netState != NS_CONNECTED) {
        return;
    }

    uint32_t size = msg->m_size - msg->m_read;

    if (!size) {
        return;
    }

    if (this->m_suspended) {
        NetClient::HELDMESSAGE* held = this->m_heldMessages.NewNode(TSLIST_LINK_BEFORE, 0, 0);
        uint32_t bytes = msg->m_size - msg->m_read;
        void* data;
        msg->GetDataInSitu(data, bytes);
        held->m_msg.PutData(data, bytes);
        held->m_msg.Finalize();
        return;
    }

    this->m_serverConnection->SendPacket(msg, 0);
    WowConnection* connection = this->m_serverConnection;
    s_stats[0] += size;
    s_stats[1]++;
    this->m_bytesSent += size;

    if (!connection->IsEncrypted()) {
        this->EnableEncryption(connection, nullptr, 0);
    }
}

void NetClient::WCCantConnect(WowConnection* conn, uint32_t timeStamp, const NETCONNADDR* addr) {
    if (conn == this->m_newConnection) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_CONNECT_TO_FAILED));
        msg.Put(this->m_redirectKey);
        msg.Finalize();
        this->Send(&msg);
        this->m_newConnection->Release();
        this->m_newConnection = nullptr;
    } else if (conn == this->m_serverConnection) {
        this->m_netEventQueue->AddEvent(EVENT_ID_NET_CANTCONNECT, conn, this, nullptr, 0);
    }
}

void NetClient::Ping() {
    if (!this->m_serverConnection->IsEncrypted()) {
        return;
    }

    CDataStore msg;

    this->m_pingLock.Enter();
    this->m_pingSent = OsGetAsyncTimeMs();
    msg.Put(static_cast<uint32_t>(CMSG_PING));
    msg.Put(++this->m_pingSequence);

    if (this->m_netState == NS_CONNECTED) {
        if (this->m_latencyEnd) {
            msg.Put(this->m_latency[this->m_latencyEnd - 1]);
        } else {
            msg.Put(static_cast<uint32_t>(0));
        }
    }

    this->m_pingLock.Leave();
    msg.Finalize();
    this->Send(&msg);
}

void NetClient::HandleIdle() {
    s_idleStats[0] = s_stats[0];
    s_idleStats[1] = s_stats[3];
    s_idleStats[2] = s_stats[1];
    s_idleStats[3] = s_stats[4];

    if (static_cast<int32_t>(OsGetAsyncTimeMs() - this->m_pingSent - 30000) >= 0) {
        this->Ping();
    }
}

void NetClient::Disconnect() {
    if (this->m_newConnection) {
        this->m_newConnection->SetResponse(nullptr, false);
        this->m_newConnection->Disconnect();
        this->m_newConnection->Release();
        this->m_newConnection = nullptr;
    }

    if (this->m_netState == NS_CONNECTED) {
        this->m_netState = NS_DISCONNECTING;
        this->m_serverConnection->Disconnect();
        return;
    }

    this->m_serverConnection->SetResponse(nullptr, false);
    this->m_serverConnection->Disconnect();
    this->m_netEventQueue->Clear();
    this->m_serverConnection->Release();
    this->m_serverConnection = new (SMemAlloc(sizeof(WowConnection), __FILE__, __LINE__, 0)) WowConnection(this, nullptr);
    this->m_netState = NS_INITIALIZED;
}

void NetClient::Destroy() {
    if (this->m_netState == NS_UNINITIALIZED) {
        return;
    }

    this->Disconnect();
    this->m_serverConnection->SetResponse(nullptr, false);
    this->m_serverConnection->Release();
    this->m_serverConnection = nullptr;
    memset(this->m_handlers, 0, sizeof(this->m_handlers));
    memset(this->m_handlerParams, 0, sizeof(this->m_handlerParams));

    delete this->m_netEventQueue;
    this->m_netEventQueue = nullptr;

    if (--NetClient::s_clientCount == 0) {
        OsSleep(1);
        WowConnection::DestroyOsNet();
    }

    this->m_netState = NS_UNINITIALIZED;

    if (!NetClient::s_clientCount) {
        ConsolePrintf("Client net stats: %Lu bytes sent, %Lu bytes received, %Lu msec elapsed", s_stats[0], s_stats[3], OsGetAsyncTimeMs() - s_initializeTime);
    }
}

NetClient::~NetClient() {
    this->Destroy();

    for (NETCLIENTNODE* node = s_clientList.Head(); node; node = s_clientList.Next(node)) {
        if (node->client == this) {
            s_clientList.DeleteNode(node);
            break;
        }
    }
}

void NETEVENTQUEUE::Clear() {
    this->m_critSect.Enter();
    this->m_eventQueue.Clear();
    this->m_critSect.Leave();
}

void NETEVENTQUEUE::AddEvent(EVENTID eventId, void* conn, NetClient* client, const void* data, uint32_t bytes) {
    this->m_critSect.Enter();

    NETEVENTQUEUENODE* node = this->m_eventQueue.NewNode(TSLIST_LINK_BEFORE, 0, SMEM_FLAG_ZEROMEMORY);
    node->m_eventId = eventId;

    if (bytes) {
        node->m_data = SMemAlloc(bytes, __FILE__, __LINE__, 0);
        memcpy(node->m_data, data, bytes);
        node->m_dataSize = bytes;
    } else {
        node->m_data = nullptr;
        node->m_dataSize = 0;
    }

    node->m_timeReceived = OsGetAsyncTimeMs();
    client->AddRef();

    this->m_critSect.Leave();
}

NETEVENTQUEUE::~NETEVENTQUEUE() {
    this->Clear();
}

void NetClient::HandleSuspendComms(WowConnection* connection, CDataStore* msg) {
    if (connection != this->m_serverConnection || this->m_suspended || !this->m_newConnection) {
        connection->Disconnect();
        return;
    }

    uint32_t serial = 0;
    msg->Get(serial);

    if (!msg->IsRead() || msg->m_read > msg->m_size) {
        connection->Disconnect();
        return;
    }

    CDataStore ack;
    ack.Put(static_cast<uint32_t>(CMSG_SUSPEND_COMMS_ACK));
    ack.Put(serial);
    ack.Finalize();
    this->Send(&ack);
    this->m_suspended = true;
}

void NetClient::HandleResumeComms(WowConnection* connection, CDataStore* msg) {
    if (connection == this->m_newConnection) {
        WowConnection* old = this->m_serverConnection;
        this->m_serverConnection = this->m_newConnection;
        this->m_newConnection = nullptr;
        old->SetResponse(nullptr, false);
        old->Disconnect();
        old->Release();
    } else if (this->m_newConnection) {
        this->m_newConnection->SetResponse(nullptr, false);
        this->m_newConnection->Disconnect();
        this->m_newConnection->Release();
        this->m_newConnection = nullptr;
    } else if (!this->m_suspended) {
        // Nothing was suspended and no other connection waits: there is nothing to resume.
        return;
    }

    this->m_suspended = false;

    for (NetClient::HELDMESSAGE* held = this->m_heldMessages.Head(); held; held = this->m_heldMessages.DeleteNode(held)) {
        this->Send(&held->m_msg);
    }
}

int32_t NetClient::DelayedDelete() {
    if (!this->m_netState) {
        return 0;
    }

    this->Disconnect();
    this->m_netEventQueue->AddEvent(EVENT_ID_NET_DESTROY, nullptr, this, nullptr, 0);
    return 1;
}

NetClient::HELDMESSAGE::~HELDMESSAGE() = default;

void NetClient::HandleRedirectClient(WowConnection* connection, CDataStore* msg) {
    uint32_t address = 0;
    uint16_t port = 0;
    this->m_redirectKey = 0;
    msg->Get(address);
    msg->Get(port);
    msg->Get(this->m_redirectKey);

    if (this->m_newConnection || this->m_suspended) {
        CDataStore response;
        response.Put(static_cast<uint32_t>(CMSG_CONNECT_TO_FAILED));
        response.Put(this->m_redirectKey);
        response.Finalize();
        this->Send(&response);
        return;
    }

    this->m_newConnection = new (SMemAlloc(sizeof(WowConnection), __FILE__, __LINE__, 0)) WowConnection(this, nullptr);
    STORM_ASSERT(m_newConnection);

    HMAC<SHA1> hmac;
    SHA1::Digest digest;
    hmac.Init(this->m_loginData.m_sessionKey, sizeof(this->m_loginData.m_sessionKey));
    hmac.Process(&address, sizeof(address));
    hmac.Process(&port, sizeof(port));
    hmac.Finish(digest);

    uint8_t proof[20];
    msg->GetData(proof, sizeof(proof));

    if (memcmp(&digest, proof, sizeof(proof)) || !msg->IsRead() || msg->m_read > msg->m_size) {
        connection->Disconnect();
    } else {
        this->m_newConnection->Connect(address, port, -1);
    }
}
