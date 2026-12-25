#include "tools/scripted-world/ScriptedWorld.h"

#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/event/Event.h"
#include "engine/platform/OsTcp.h"
#include "engine/storm/storm.h"
#include "game/network/client-services/ClientServices.h"
#include "game/network/connection/WowConnection.h"
#include "game/network/login/GruntLogin.h"
#include "game/network/login/LoginResponse.h"

// The connection of the client without a socket.
//
// WowConnection::Connect, SendPacket and Disconnect come here (the linker's --wrap, CMakeLists.txt). Everything above
// them is the client's: NetClient gets WCConnected, WCMessageReady and WCDisconnected as from the network thread, puts
// them in its event queue, and handles them when the client polls. They are given on the main thread, at the start of
// a frame, never from inside a call of the client: a message added while the client walks its queue would be lost.

static WowConnection* s_connection;
static bool s_connected;
static std::map<uint32_t, bool> s_withoutBytes;
static bool s_connectPending;
static bool s_disconnectPending;
static std::map<uint32_t, uint32_t> s_sentCount;
// Every message the client sent, by opcode, without the opcode: a scene compares them byte for byte.
static std::map<uint32_t, std::vector<std::vector<uint8_t>>> s_sent;

struct Pending {
    uint16_t opcode;
    std::vector<uint8_t> bytes;
};

static std::vector<Pending> s_toClient;

static WowConnectionResponse* Response() {
    // Not ClientServices::s_currentConnection: that one still names a connection the client has deleted.
    return g_clientConnection;
}

extern "C" {
bool __real__ZN13WowConnection7ConnectEPKcti(WowConnection* self, const char* host, uint16_t port, int32_t retryMs);
void __real__ZN13WowConnection10DisconnectEv(WowConnection* self);
void __real__ZN8CGlueMgr10InitializeEv();
int32_t __real__Z10CommonMainv();
WC_SEND_RESULT __real__ZN13WowConnection10SendPacketEP10CDataStorei(WowConnection* self, CDataStore* msg, int32_t headroom);
int32_t __real__Z16SErrDisplayErrorjPKciS0_ijj(uint32_t errorcode, const char* filename, int32_t linenumber, const char* description, int32_t recoverable, uint32_t exitcode, uint32_t unknown);
uint32_t __real__Z16OsGetAsyncTimeMsv();

bool __wrap__ZN13WowConnection7ConnectEPKcti(WowConnection* self, const char* host, uint16_t port, int32_t retryMs) {
    Log("link: the client connects to %s:%u", host, port);
    s_connection = self;
    s_connected = false;
    s_connectPending = true;
    s_disconnectPending = false;
    return true;
}

WC_SEND_RESULT __wrap__ZN13WowConnection10SendPacketEP10CDataStorei(WowConnection* self, CDataStore* msg, int32_t headroom) {
    int32_t size = msg->m_size;
    void* data;
    msg->GetDataInSitu(data, size);

    if (self != s_connection || !s_connected || size < 4) {
        return WC_SEND_ERROR;
    }

    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    uint32_t opcode;
    memcpy(&opcode, bytes, sizeof(opcode));
    s_sentCount[opcode]++;
    s_sent[opcode].emplace_back(bytes + 4, bytes + size);

    if (s_withoutBytes.count(opcode)) {
        Trace("client: %s (0x%03X) %d bytes, what it says left out", OpcodeName(opcode), opcode, size - 4);
        ServerReceive(opcode, bytes + 4, size - 4);
        return WC_SEND_SENT;
    }

    char hex[2 * 48 + 1];
    uint32_t shown = static_cast<uint32_t>(size - 4) < 48u ? size - 4 : 48u;
    uint32_t sum = 0;

    for (int32_t i = 4; i < size; i++) {
        sum = sum * 31 + bytes[i];
    }

    for (uint32_t i = 0; i < shown; i++) {
        sprintf(hex + 2 * i, "%02X", bytes[4 + i]);
    }

    hex[2 * shown] = '\0';
    Trace("client: %s (0x%03X) %d bytes, sum %08X: %s", OpcodeName(opcode), opcode, size - 4, sum, hex);
    ServerReceive(opcode, bytes + 4, size - 4);
    return WC_SEND_SENT;
}

void __wrap__ZN13WowConnection10DisconnectEv(WowConnection* self) {
    if (self != s_connection || (!s_connected && !s_connectPending)) {
        __real__ZN13WowConnection10DisconnectEv(self);
        return;
    }

    Log("link: the client disconnects");
    s_disconnectPending = s_connected;
    s_connected = false;
    s_connectPending = false;
    s_toClient.clear();
}

// The start of the glue is the last thing the client sets up before its first frame.
void __wrap__ZN8CGlueMgr10InitializeEv() {
    __real__ZN8CGlueMgr10InitializeEv();
    DriverStart();
}

int32_t __wrap__Z10CommonMainv() {
    // The value returned here is lost on the way out: the client ends with the code it keeps for StormExit.
    StormExit(DriverExitCode(__real__Z10CommonMainv()));
}

// An assertion is counted and the client goes on, as the release client does without knowing, and so is an error the
// client says it can go on from; any other error ends the
// run here, where the client would wait for a click on a message box.
int32_t __wrap__Z16SErrDisplayErrorjPKciS0_ijj(uint32_t errorcode, const char* filename, int32_t linenumber, const char* description, int32_t recoverable, uint32_t exitcode, uint32_t unknown) {
    if (errorcode == STORM_ERROR_ASSERTION) {
        NoteAssertion(filename, linenumber, description);
        return 1;
    }

    // What the client reports and goes on from (memory it did not free, in the builds that look for it).
    if (recoverable) {
        char text[1024];
        snprintf(text, sizeof(text), "error 0x%08X: %s", errorcode, description ? description : "");
        NoteAssertion(filename, linenumber, text);
        return 1;
    }

    Log("FATAL error 0x%08X: %s (%d) %s", errorcode, filename ? filename : "", linenumber, description ? description : "");

    // The system refused memory: the limit of the run was reached.
    if (errorcode == ERROR_NOT_ENOUGH_MEMORY || errorcode == ERROR_OUTOFMEMORY) {
        MemoryStop();
    }

    DriverVerdict("FAIL (the client stopped on an error)");
    TerminateProcess(GetCurrentProcess(), 4);
    return 0;
}
}

void LinkDeliver(uint16_t opcode, const uint8_t* data, uint32_t size) {
    if (!s_connected) {
        Log("link: %s not sent, no connection", OpcodeName(opcode));
        return;
    }

    Pending pending;
    pending.opcode = opcode;
    pending.bytes.assign(data, data + size);
    s_toClient.push_back(std::move(pending));
}

bool LinkConnected() {
    return s_connected;
}

void LinkTraceWithoutBytes(uint32_t opcode) {
    s_withoutBytes[opcode] = true;
}

void LinkDrop() {
    if (s_connected) {
        Log("link: the server closes the connection");
        s_connected = false;
        s_disconnectPending = true;
    }
}

uint32_t LinkSentCount(uint32_t opcode) {
    auto found = s_sentCount.find(opcode);
    return found == s_sentCount.end() ? 0 : found->second;
}

void LinkFrame() {
    WowConnectionResponse* response = Response();
    NETCONNADDR address = {};

    if (s_connectPending && response) {
        s_connectPending = false;
        s_connected = true;
        response->WCConnected(s_connection, nullptr, ClockNow(), &address);
        ServerConnected();
    }

    WatchHandlers();
    ServerFrame();

    // What the server wrote before it closed the connection still arrives.
    std::vector<Pending> toClient;
    toClient.swap(s_toClient);

    for (const Pending& pending : toClient) {
        if (!response) {
            break;
        }

        CDataStore msg;
        msg.Put(pending.opcode);

        if (!pending.bytes.empty()) {
            msg.PutData(pending.bytes.data(), static_cast<uint32_t>(pending.bytes.size()));
        }

        msg.Finalize();
        Log("server: %s (0x%03X) %u bytes", OpcodeName(pending.opcode), pending.opcode, static_cast<uint32_t>(pending.bytes.size()));
        response->WCMessageReady(s_connection, ClockNow(), &msg);
    }

    if (s_disconnectPending && response) {
        s_disconnectPending = false;
        response->WCDisconnected(s_connection, ClockNow(), &address);
    }
}

// ---- The login without a login server

// GruntLogin with its link to the login server taken out: the logon succeeds at the next frame, and the list of realms
// holds one realm. The glue and ClientServices use it as they use the real one.
class ScriptedLogin : public GruntLogin {
    public:
    bool m_statusPending = false;
    LOGIN_STATE m_pendingState = LOGIN_STATE_INITIALIZED;
    bool m_realmsPending = false;

    void Init(LoginResponse* loginResponse) override {
        this->m_loginResponse = loginResponse;
    }

    void Logon(const char* loginServer, const char* portal) override {
        Log("login: logon of %s", this->m_username);
        this->m_reconnect = false;
        this->m_loggedOn = true;
        this->m_logonStatus = LOGON_STATUS_SUCCESS;
        memset(this->m_sessionKey, 0x5A, sizeof(this->m_sessionKey));
        this->m_statusPending = true;
        this->m_pendingState = LOGIN_STATE_AUTHENTICATED;
    }

    void GetRealmList() override {
        this->m_realmsPending = true;
    }

    void Reconnect() override {
        this->m_loggedOn = true;
        this->m_realmsPending = true;
    }

    void Logoff() override {
        if (this->m_loggedOn) {
            this->m_loggedOn = false;
            this->m_statusPending = true;
            this->m_pendingState = LOGIN_STATE_DISCONNECTED;
        }
    }

    void Update() override {
        if (this->m_statusPending) {
            this->m_statusPending = false;
            this->m_loginResponse->UpdateLoginStatus(this->m_pendingState, LOGIN_OK, nullptr, 0);
        }

        if (this->m_realmsPending) {
            this->m_realmsPending = false;

            // The list as LoginResponse::HandleRealmData reads it from a Grunt login server.
            CDataStore msg;
            msg.Put(static_cast<uint16_t>(1));
            msg.Put(static_cast<uint8_t>(0));  // type
            msg.Put(static_cast<uint8_t>(0));  // other flags
            msg.Put(static_cast<uint8_t>(0));  // flags
            msg.PutString("Scripted");
            msg.PutString("scripted:1");
            msg.Put(0.5f);                     // population
            msg.Put(static_cast<uint8_t>(1));  // characters
            msg.Put(static_cast<uint8_t>(1));  // category
            msg.Put(static_cast<uint8_t>(1));  // realm id
            msg.Put(static_cast<uint16_t>(0)); // trailer
            msg.Finalize();
            this->m_loginResponse->HandleRealmData(0, &msg);
        }
    }

    int32_t GetServerId() override { return 1; }
    bool IsTrialAccount() override { return false; }
    bool IsProPassAccount() override { return false; }
    bool IsGMAccount() override { return false; }
};

static Login* s_login;

void LinkInstallLogin() {
    if (ClientServices::s_loginObj && ClientServices::s_loginObj == s_login && !ClientServices::s_newLogin) {
        return;
    }

    if (ClientServices::s_loginObj) {
        delete ClientServices::s_loginObj;
    }

    s_login = new ScriptedLogin();
    s_login->Init(ClientServices::CreateLoginResponse());
    ClientServices::s_loginObj = s_login;
    ClientServices::s_newLogin = false;
}

// Every wrapped name of this file and of Clock.cpp, by the name the linker gives to the real one: when a function
// changes its name or its parameters, its --wrap matches nothing, and the link fails here in place of bringing the
// real one back without a word.
void* const g_linkReal[] = {
    reinterpret_cast<void*>(__real__ZN13WowConnection7ConnectEPKcti),
    reinterpret_cast<void*>(__real__ZN13WowConnection10SendPacketEP10CDataStorei),
    reinterpret_cast<void*>(__real__ZN13WowConnection10DisconnectEv),
    reinterpret_cast<void*>(__real__ZN8CGlueMgr10InitializeEv),
    reinterpret_cast<void*>(__real__Z10CommonMainv),
    reinterpret_cast<void*>(__real__Z16SErrDisplayErrorjPKciS0_ijj),
    reinterpret_cast<void*>(__real__Z16OsGetAsyncTimeMsv),
};

const std::vector<std::vector<uint8_t>>& LinkSent(uint32_t opcode) {
    return s_sent[opcode];
}
