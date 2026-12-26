// Drives the tables of game/extensions/ext_tables.h without the game: the script engine, the Lua and its taint, the
// network client and the file layer are the client's own, and tables_probe.dll is the extension host. Prints one line
// a case and ends with RESULT.
//
// ExtTablesTest [folder of tables_probe.dll]
#include <windows.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "engine/base/CDataStore.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/mpq/MPQEncrypt.h"
#include "engine/graphics/device/vulkan/GameFile.h"
#include "engine/platform/Time.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/regions/CSimpleFont.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/LoadListener.h"
#include "game/ecs/Ecs.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/extensions/Common.h"
#include "game/network/Types.h"
// The test sets up a connection and a network client by hand, which only their own code does otherwise.
#define private public
#define protected public
#include "game/network/connection/NetClient.h"
#include "game/network/connection/WowConnection.h"
#undef private
#undef protected
#include "game/network/client-services/ClientServices.h"
#include "tools/ext-tables-test/Checks.h"
#include "tools/ext-tables-test/Scripts.h"
#include <winsock2.h>
#include <filesystem>
#include <functional>
#include "third-party/lua-5.1/src/lmemPool.h"
#include "third-party/lua-5.1/src/ldo.h"
#include "third-party/lua-5.1/src/lgc.h"
#include "third-party/lua-5.1/src/lstate.h"

static std::wstring s_folder;
static std::vector<std::string> s_log;

static void ClientLog(const char* name, int32_t level, const char* text) {
    (void)level;
    s_log.push_back(std::string(name ? name : "client") + " " + text);
}

int Logged(const char* text) {
    int count = 0;

    for (const std::string& line : s_log) {
        count += line.find(text) != std::string::npos;
    }

    return count;
}

void ClearLog() {
    s_log.clear();
}

void PrintLog(const char* text) {
    for (const std::string& line : s_log) {
        if (line.find(text) != std::string::npos) {
            printf("    %s\n", line.c_str());
        }
    }
}

static void Frame() {
    for (uint32_t phase = 0; phase < Ecs::NUM_PHASES; phase++) {
        Ecs::RunPhase(static_cast<Ecs::Phase>(phase));
    }
}

static bool Load() {
    ExtensionTables::Publish();
    return Ecs::ExtensionHostLoadFile((s_folder + L"\\tables_probe.dll").c_str());
}

/// The list the probe gives at its start and in its last call, which it never takes back.
static bool LooksAreForgotten() {
    const uint64_t subject = 0x700000001;
    return !CharacterChoices::RevisionOf(subject) && CharacterChoices::Of(subject).empty();
}

// ---- Scripts

void Run(const char* source, const char* taint) {
    FrameScript_Execute(source, "test", taint);
}

void Run(const std::string& source, const char* taint) {
    Run(source.c_str(), taint);
}

double Number(const char* name) {
    lua_State* L = FrameScript_GetContext();
    ExtensionTables::Taint found = ExtensionTables::TaintSetAside();
    lua_getglobal(L, name);
    double value = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : -12345;
    lua_settop(L, -2);
    ExtensionTables::TaintSet(found);
    return value;
}

std::string String(const char* name) {
    lua_State* L = FrameScript_GetContext();
    ExtensionTables::Taint found = ExtensionTables::TaintSetAside();
    lua_getglobal(L, name);
    size_t length = 0;
    const char* text = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &length) : nullptr;
    std::string value = text ? std::string(text, length) : std::string(lua_typename(L, lua_type(L, -1)));
    lua_settop(L, -2);
    ExtensionTables::TaintSet(found);
    return value;
}

bool SameTaint(const ExtensionTables::Taint& a, const ExtensionTables::Taint& b) {
    return a.tainted == b.tainted && a.expected == b.expected && a.closure == b.closure;
}

static int ClientEcho(lua_State* L) {
    lua_pushstring(L, "client");
    return 1;
}

static int ClientLoad(lua_State*) {
    ExtensionTables::InterfaceLoad(EXT_INTERFACE_ADDON, false, "Interface\\AddOns\\Addon\\Addon.toc", "Addon");
    return 0;
}

static int TestTemp(void*, void*) {
    return 0;
}

static bool CollectorRuns(lua_State* L) {
    return G(L)->GCthreshold != MAX_LUMEM;
}

static int ClientAdd(lua_State* L) {
    lua_pushnumber(L, lua_tonumber(L, 1) + lua_tonumber(L, 2));
    return 1;
}

// A frame of the interface, as little as the script engine needs to hand it an event.
struct TestFrame : FrameScript_Object {
    int32_t m_meta = 0;

    const char* GetName() override {
        return "ProbeFrame";
    }

    int32_t GetScriptMetaTable() override {
        return this->m_meta;
    }

    bool IsA(int32_t) override {
        return false;
    }
};

static void PushUntilFinalizer(void* user) {
    lua_State* L = static_cast<lua_State*>(user);

    for (int i = 0; i < 200000; i++) {
        lua_pushfstring(L, "filler %d", i);
        lua_settop(L, -2);
        // Read with the taint set aside: the global carries the taint of the finalizer that wrote it.
        if (Number("GC_RAN") != -12345) {
            break;
        }
    }

    lua_pushstring(L, "pushed after the finalizer");
}

static const char* s_tocBytes = "## Probe table of contents\r\nProbe.lua\r\n";

void WriteFile(const std::string& path, const char* text) {
    FILE* file = fopen(path.c_str(), "wb");

    if (file) {
        fwrite(text, 1, strlen(text), file);
        fclose(file);
    }
}

// The network client of the client, never connected: only its dispatch of a message is used.
struct TestNetClient : NetClient {
    void HandleAuthChallenge(AuthenticationChallenge*) override {
    }
};

// What the client leaves of a message it drops: emptied, nothing read.
static const uint32_t DROPPED = 0xFFFFFFFF;

static int32_t Message(NetClient* client, uint8_t* bytes, uint32_t size, uint32_t* read) {
    CDataStore msg(bytes, size);
    int32_t result = client->ProcessMessage(77, &msg, 0);
    *read = msg.m_read;
    return result;
}

// Two sockets of this computer joined to each other; the second does not wait.
static bool SocketPair(SOCKET& writer, SOCKET& reader) {
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int length = sizeof(address);

    if (bind(listener, reinterpret_cast<sockaddr*>(&address), length) || listen(listener, 1) || getsockname(listener, reinterpret_cast<sockaddr*>(&address), &length)) {
        return false;
    }

    writer = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (connect(writer, reinterpret_cast<sockaddr*>(&address), length)) {
        return false;
    }

    reader = accept(listener, nullptr, nullptr);
    closesocket(listener);
    u_long on = 1;
    return reader != INVALID_SOCKET && !ioctlsocket(reader, FIONBIO, &on);
}

static void Reads(WowConnection* connection) {
    connection->m_lock.Enter();
    connection->DoMessageReads();
    connection->m_lock.Leave();
}

// A message of `size` bytes, number included, sent as a server sends it and cut into several receives; then what the
// connection made of it goes to the network client as the poll of its queue does. Answers the line the probe logs.
static std::string LongMessage(NetClient* client, WowConnection* connection, SOCKET writer, uint32_t size, int* events) {
    std::vector<uint8_t> bytes;

    if (size > 0x7FFF) {
        bytes.push_back(static_cast<uint8_t>(0x80 | (size >> 16)));
    }

    bytes.push_back(static_cast<uint8_t>(size >> 8));
    bytes.push_back(static_cast<uint8_t>(size));
    bytes.push_back(static_cast<uint8_t>(NUM_MSG_TYPES & 0xFF));
    bytes.push_back(static_cast<uint8_t>(NUM_MSG_TYPES >> 8));
    uint32_t sum = 0;

    for (uint32_t i = 0; i < size - 2; i++) {
        uint8_t byte = static_cast<uint8_t>(i * 7 + 3);
        bytes.push_back(byte);
        sum = sum * 31 + byte;
    }

    size_t sent = 0;

    for (size_t piece : { size_t(1), size_t(1), size_t(1), size_t(2), size_t(700) }) {
        send(writer, reinterpret_cast<const char*>(bytes.data() + sent), static_cast<int>(piece), 0);
        sent += piece;
        Sleep(2);
        Reads(connection);
    }

    while (sent < bytes.size()) {
        size_t piece = bytes.size() - sent < 5000 ? bytes.size() - sent : 5000;
        send(writer, reinterpret_cast<const char*>(bytes.data() + sent), static_cast<int>(piece), 0);
        sent += piece;
        Sleep(1);
        Reads(connection);
    }

    for (int tries = 0; tries < 500 && !client->m_netEventQueue->m_eventQueue.Head(); tries++) {
        Sleep(2);
        Reads(connection);
    }

    *events = 0;

    for (NETEVENTQUEUENODE* node = client->m_netEventQueue->m_eventQueue.Head(); node; node = client->m_netEventQueue->m_eventQueue.Next(node)) {
        if (node->m_eventId == EVENT_ID_NET_DATA) {
            (*events)++;
            client->HandleData(77, node->m_data, node->m_dataSize);
        }
    }

    client->m_netEventQueue->Clear();
    char line[120];
    snprintf(line, sizeof(line), "recv-big opcode=%u size=%u sum=%08x", static_cast<unsigned>(NUM_MSG_TYPES), static_cast<unsigned>(size - 2), static_cast<unsigned>(sum));
    return line;
}

// ---- Kept functions and widgets

// What a call into the tables must leave as it found it.
struct Watch {
    ExtensionTables::Taint taint;
    int top;
    ptrdiff_t errfunc;
    int32_t handlerRef;
    int32_t handlerFunc;
    bool collector;
};

static Watch WatchNow() {
    lua_State* L = FrameScript_GetContext();
    return { ExtensionTables::TaintNow(), lua_gettop(L), L->errfunc, s_errorHandlerRef, s_errorHandlerFunc, CollectorRuns(L) };
}

static bool Same(const Watch& a, const Watch& b) {
    return SameTaint(a.taint, b.taint) && a.top == b.top && a.errfunc == b.errfunc && a.handlerRef == b.handlerRef && a.handlerFunc == b.handlerFunc && a.collector == b.collector;
}

// call_function, with the taint, the stack and the error handler looked at before and after.
static int WatchedCall(uint64_t kept, int (*push)(void* state, void* user), void* user) {
    Watch before = WatchNow();
    int result = ExtensionTables::g_lua.call_function(kept, push, user);
    CHECK(Same(before, WatchNow()));
    return result;
}

uint64_t KeepGlobal(const char* name) {
    lua_State* L = FrameScript_GetContext();
    ExtensionTables::Taint found = ExtensionTables::TaintSetAside();
    lua_getglobal(L, name);
    uint64_t kept = ExtensionTables::g_lua.keep_function(L, -1);
    lua_settop(L, -2);
    ExtensionTables::TaintSet(found);
    return kept;
}

static int PushTwo(void* state, void*) {
    ExtensionTables::g_lua.push_number(state, 7);
    ExtensionTables::g_lua.push_number(state, 12);
    return 2;
}

int ClientTaint(lua_State* L) {
    const char* taint = lua_tainted;
    lua_pushstring(L, taint ? taint : "none");
    return 1;
}

static std::vector<std::string> s_ranTaints;

// A function of the client that notes the taint it runs with, and reads nothing of Lua.
static int ClientNoteTaint(lua_State*) {
    s_ranTaints.push_back(lua_tainted ? lua_tainted : "none");
    return 0;
}

// A function of the client that refuses the code of an addon, as the protected ones do.
static int ClientProtected(lua_State* L) {
    lua_pushstring(L, lua_tainted ? "blocked" : "done");
    return 1;
}

struct KeptCase {
    uint64_t kept;
    int result;
};

static void CallInside(void* user) {
    KeptCase* test = static_cast<KeptCase*>(user);
    test->result = WatchedCall(test->kept, nullptr, nullptr);
}

static int CallProtected(void*, void* user) {
    CallInside(user);
    return 0;
}

// A script object of the client, as little as the tables need: its type is the base type of the frames.
struct TestObject : CScriptObject {
    static int32_t s_meta;
    CScriptObject* m_owner = nullptr;

    int32_t GetScriptMetaTable() override {
        return TestObject::s_meta;
    }

    CScriptObject* GetScriptObjectParent() override {
        return this->m_owner;
    }

    // What a frame does when it goes: its script table forgets it.
    ~TestObject() override {
        while (this->lua_registered > 0) {
            this->UnregisterScriptObject(nullptr);
        }
    }
};

int32_t TestObject::s_meta;

// A region with the layout of the client and no frame around it.
struct TestRegion : CScriptRegion {
    static int32_t s_meta;
    void (*m_onSize)(TestRegion* region) = nullptr;
    int m_sized = 0;

    int32_t GetScriptMetaTable() override {
        return TestRegion::s_meta;
    }

    CLayoutFrame* GetLayoutParent() override {
        return nullptr;
    }

    ~TestRegion() override {
        while (this->lua_registered > 0) {
            this->UnregisterScriptObject(nullptr);
        }
    }

    protected:
    void OnFrameSizeChanged(const CRect&) override {
        this->m_sized++;

        if (this->m_onSize) {
            this->m_onSize(this);
        }
    }
};

int32_t TestRegion::s_meta;

static void RegionMethods(lua_State* L) {
    CScriptObject::RegisterScriptMethods(L);
    CScriptRegion::RegisterScriptMethods(L);
}

// The metatables of the test objects, made again in each context.
static void TestMetaTables() {
    lua_State* L = FrameScript_GetContext();
    CScriptObject::GetObjectType();
    CScriptRegion::GetObjectType();
    TestObject::s_meta = FrameScript_Object::CreateScriptMetaTable(L, CScriptObject::RegisterScriptMethods);
    TestRegion::s_meta = FrameScript_Object::CreateScriptMetaTable(L, RegionMethods);
}

// An object that outlived its context, which the client never does: it forgets its script table before it goes.
template <class T>
static void DeleteOutOfContext(T* object) {
    object->lua_registered = 0;
    object->lua_objectRef = LUA_NOREF;
    object->m_name.m_str = nullptr;
    delete object;
}

uint64_t WidgetOfGlobal(const char* name) {
    lua_State* L = FrameScript_GetContext();
    ExtensionTables::Taint found = ExtensionTables::TaintSetAside();
    lua_getglobal(L, name);
    uint64_t widget = ExtensionTables::g_widgets.from_script(L, -1);
    lua_settop(L, -2);
    ExtensionTables::TaintSet(found);
    return widget;
}

// Every read of a number that stands for nothing answers nothing.
static bool DeadWidget(uint64_t widget) {
    const ext_widgets_api& widgets = ExtensionTables::g_widgets;
    float rect[4] = { 7, 7, 7, 7 };
    return !widgets.alive(widget) && !widgets.type(widget) && !widgets.is_type(widget, "Object") && !widgets.name(widget) && !widgets.parent(widget) && !widgets.shown(widget) && !widgets.visible(widget)
        && !widgets.rect(widget, &rect[0], &rect[1], &rect[2], &rect[3]) && rect[0] == 7 && rect[3] == 7 && widgets.scale(widget) == 0 && widgets.alpha(widget) == 0;
}

// ---- The collector inside the functions that allocate

static int s_gcRan;

// What the finalizers of the test call, to be counted without a read of Lua.
int ClientGcCount(lua_State*) {
    s_gcRan++;
    return 0;
}

// What a function of the tables must leave as it found it, the threshold of the collector to the byte.
struct Quiet {
    CallInfo* ci;
    unsigned short calls;
    int top;
    lu_mem threshold;
    ExtensionTables::Taint taint;
};

static Quiet QuietNow(lua_State* L) {
    return { L->ci, L->nCcalls, lua_gettop(L), G(L)->GCthreshold, ExtensionTables::TaintNow() };
}

// Garbage of an addon with a finalizer, and the collector brought to the very step that runs it, due at the next
// allocation that looks at the collector.
static bool Arm(lua_State* L, const char* finalizer) {
    std::string source = std::string("local p = newproxy(true); getmetatable(p).__gc = function() ") + finalizer + " end";
    Run(source.c_str(), "AddonG");
    global_State* g = G(L);
    int granularity = g->gcstepmul;
    // One small step at a time: the sweep that ends a cycle returns before the first finalizer.
    g->gcstepmul = 1;

    for (int i = 0; i < 4000000 && !(g->gcstate == GCSfinalize && g->tmudata); i++) {
        luaC_step(L);
    }

    g->gcstepmul = granularity;
    g->GCthreshold = g->totalbytes;
    return g->gcstate == GCSfinalize && g->tmudata != nullptr;
}

// An allocation of the client under a protected call: the finalizer that was due runs here.
static void Fire() {
    Run("local t = {}");
}

static void RunThunk(lua_State*, void* user) {
    (*static_cast<std::function<void()>*>(user))();
}

static lua_Alloc s_alloc;

static void* RefuseBlock(void* user, void* block, size_t before, size_t size) {
    return size > before ? nullptr : s_alloc(user, block, before, size);
}

void MemoryOut() {
    global_State* g = G(FrameScript_GetContext());
    s_alloc = g->frealloc;
    g->frealloc = RefuseBlock;
}

void MemoryBack() {
    global_State* g = G(FrameScript_GetContext());

    if (g->frealloc == RefuseBlock) {
        g->frealloc = s_alloc;
    }
}

struct FirstProtect {
    void* state;
    int inside;  // finalizers run when `fn` starts, -1: it was not reached
    int results;
};

static int FirstProtectBody(void*, void* user) {
    static_cast<FirstProtect*>(user)->inside = s_gcRan;
    return 0;
}

static void FirstProtectCall(lua_State*, void* user) {
    FirstProtect* first = static_cast<FirstProtect*>(user);
    first->results = ExtensionTables::g_lua.protect(first->state, 0, FirstProtectBody, first);
}

void Armed(const char* name, const char* finalizer, const std::function<void()>& call) {
    lua_State* L = FrameScript_GetContext();
    s_gcRan = 0;
    bool armed = Arm(L, finalizer);
    Quiet before = QuietNow(L);
    std::function<void()> body = call;
    int status = luaD_rawrunprotected(L, RunThunk, &body);
    Quiet after = QuietNow(L);
    int inside = s_gcRan;
    printf("    %-46s raised %d, finalizers inside %d, frames %s, stack %s, taint %s, threshold %s\n", name, status, inside, before.ci == after.ci && before.calls == after.calls ? "same" : "MOVED", before.top == after.top ? "same" : "MOVED",
        SameTaint(before.taint, after.taint) ? "same" : "MOVED", before.threshold == after.threshold ? "same" : "MOVED");
    CHECK(armed && status == 0 && inside == 0);
    CHECK(before.ci == after.ci && before.calls == after.calls && before.top == after.top && SameTaint(before.taint, after.taint) && before.threshold == after.threshold);

    if (before.ci != after.ci || before.calls != after.calls) {
        // What an error that crossed left behind is put back, for the cases that follow.
        L->ci = before.ci;
        L->base = L->ci->base;
        L->nCcalls = before.calls;
        lua_settop(L, before.top);
        ExtensionTables::TaintSet(before.taint);
    }

    Fire();
    Fire();
    CHECK(s_gcRan == 1);
}

struct GcWorkSeen {
    bool ran;
    uint64_t kept;
    int registered;
    int pushed;
    bool threshold;
    bool frames;
};

static GcWorkSeen s_gcWork;
static uint64_t s_gcParent;

// Called by a finalizer: the functions of the tables from inside a step of the collector.
static int ClientGcWork(lua_State* L) {
    global_State* g = G(L);
    lu_mem threshold = g->GCthreshold;
    CallInfo* ci = L->ci;
    int top = lua_gettop(L);
    s_gcWork.ran = true;
    s_gcWork.kept = ExtensionTables::g_lua.keep_function(L, 1);
    s_gcWork.registered = ExtensionTables::g_interface.register_function("GcMade", TestTemp, nullptr);
    s_gcWork.pushed = ExtensionTables::g_widgets.push(L, s_gcParent);
    lua_settop(L, top);
    s_gcWork.threshold = g->GCthreshold == threshold;
    s_gcWork.frames = L->ci == ci;
    return 0;
}

struct GcPush {
    uint64_t widget;
    int result;
    bool quiet;
};

static void GcPushOwn(void* user) {
    GcPush* push = static_cast<GcPush*>(user);
    lua_State* L = FrameScript_GetContext();
    push->result = ExtensionTables::g_widgets.push(L, push->widget);
    lua_settop(L, -1 - push->result);
}

static int GcPushProtected(void* state, void* user) {
    GcPush* push = static_cast<GcPush*>(user);
    lua_State* L = static_cast<lua_State*>(state);
    lu_mem threshold = G(L)->GCthreshold;
    CallInfo* ci = L->ci;
    push->result = ExtensionTables::g_widgets.push(state, push->widget);
    push->quiet = s_gcRan == 0 && G(L)->GCthreshold == threshold && L->ci == ci;
    return push->result;
}

// ---- Values forwarded to a kept function

// The taint of each argument, as its value carries it.
static int ClientArgTaints(lua_State* L) {
    std::string text;

    for (int i = 0; i < lua_gettop(L); i++) {
        const char* taint = (L->base + i)->taint;
        text += (i ? "," : "") + std::string(taint ? taint : "none");
    }

    lua_pushstring(L, text.c_str());
    return 1;
}

static std::string s_argTaints;

// A function of the client that is kept as it is: it notes the taint of each argument before any is read.
static int ClientSeeTaints(lua_State* L) {
    ClientArgTaints(L);
    s_argTaints = lua_tostring(L, -1);
    return 0;
}

// Each argument: a number, nil, a string, or the name of its type.
static int ClientArgText(lua_State* L) {
    std::string text;

    for (int i = 1; i <= lua_gettop(L); i++) {
        char number[40];
        const char* part = lua_typename(L, lua_type(L, i));

        if (lua_type(L, i) == LUA_TNUMBER) {
            snprintf(number, sizeof(number), "%g", lua_tonumber(L, i));
            part = number;
        } else if (lua_type(L, i) == LUA_TSTRING) {
            part = lua_tostring(L, i);
        }

        text += (i > 1 ? "," : "") + std::string(part);
    }

    lua_pushstring(L, text.c_str());
    return 1;
}

// forward_function with the stack, the taint and the error handler looked at before and after.
static int WatchedForward(uint64_t kept, int (*push)(void* state, void* user), lua_State* from, int first) {
    Watch before = WatchNow();
    int top = lua_gettop(from);
    int result = ExtensionTables::g_lua.forward_function(kept, push, nullptr, from, first);
    CHECK(Same(before, WatchNow()) && lua_gettop(from) == top);
    return result;
}

// ---- A global read raw, and what the conversion of a number keeps

struct ReadGlobal {
    const char* name;
    int type;
    int pushed;
    std::string value; // the taint of the value
    std::string code;  // the taint of the code after
};

// Reads a global as code that a script runs, clean before, or as the code in place.
static ReadGlobal ReadTheGlobal(lua_State* L, const char* name, bool script = true) {
    if (script) {
        lua_tainted = nullptr;
        lua_taintexpected = 1;
    }

    int top = lua_gettop(L);
    int type = ExtensionTables::g_lua.get_global(L, name);
    const char* value = (L->top - 1)->taint;
    ReadGlobal read = { name, type, lua_gettop(L) - top, value ? value : "none", lua_tainted ? lua_tainted : "none" };
    CHECK(lua_type(L, -1) == type);
    lua_settop(L, top);

    if (script) {
        lua_tainted = nullptr;
        lua_taintexpected = 0;
    }

    return read;
}

static const char* s_largeName;

static int ClientLargeName(lua_State* L) {
    lua_pushnumber(L, ExtensionTables::g_lua.get_global(L, s_largeName));
    return 1;
}

static int s_convertIndex;

static void ConvertNumber(void* state) {
    ExtensionTables::g_lua.to_lstring(state, s_convertIndex, nullptr);
}

// ---- Entries of a global table

static const int s_entryAnswers[] = { 0, 1, 2, 3, 4, 5, 6 };

static int EntryAnswer(void* state, void* user) {
    ExtensionTables::g_lua.push_number(state, *static_cast<const int*>(user));
    return 1;
}

// DRegister(name, n): registers a function that answers n.
static int ClientRegister(lua_State* L) {
    int answer = static_cast<int>(lua_tonumber(L, 2));
    lua_pushnumber(L, ExtensionTables::g_interface.register_function(lua_tostring(L, 1), EntryAnswer, const_cast<int*>(&s_entryAnswers[answer])));
    return 1;
}

// ---- Objects

static uint32_t s_objectType;
static uint32_t s_plainType;
// How many times each object was told over, and the context in place when it was.
struct Told {
    int count;
    lua_State* context;
};

static std::unordered_map<uint64_t, Told> s_overs;
static bool s_countOnly;
static size_t s_overCount;

static void ObjectOver(uint64_t object) {
    s_overCount++;

    if (!s_countOnly) {
        Told& told = s_overs[object];
        told.count++;
        told.context = FrameScript_GetContext();
    }
}

static int Overs(uint64_t object) {
    auto found = s_overs.find(object);
    return found == s_overs.end() ? 0 : found->second.count;
}

// Whether every one was told once.
static bool OverOnce(const std::vector<uint64_t>& objects) {
    for (uint64_t object : objects) {
        if (Overs(object) != 1) {
            return false;
        }
    }

    return true;
}

// object:Number(): its number, or 0.
static int MethodNumber(void* state, void*) {
    ExtensionTables::g_lua.push_number(state, static_cast<double>(ExtensionTables::g_objects.from_script(state, 1, s_objectType)));
    return 1;
}

static int MethodTaint(void* state, void*) {
    ExtensionTables::g_lua.push_boolean(state, ExtensionTables::g_lua.is_secure(state));
    return 1;
}

static bool DeadObject(uint64_t object) {
    const ext_objects_api& objects = ExtensionTables::g_objects;
    lua_State* L = FrameScript_GetContext();
    int top = lua_gettop(L);
    objects.release(object);
    return !objects.alive(object) && !objects.hold(object) && !objects.push(L, object) && lua_gettop(L) == top;
}

// OMake([held]): a new object of the test, which only its script holds unless asked.
static int ClientMake(lua_State* L) {
    const ext_objects_api& objects = ExtensionTables::g_objects;
    bool held = lua_toboolean(L, 1) != 0;
    uint64_t object = objects.create(s_objectType);
    int pushed = objects.push(L, object);

    if (!held) {
        objects.release(object);
    }

    return pushed;
}

static size_t s_peakBytes;
static uint32_t s_peakSlot;

// The same as a function of a DLL; the most memory Lua had is noted.
static int MakeLost(void* state, void*) {
    const ext_objects_api& objects = ExtensionTables::g_objects;
    lua_State* L = static_cast<lua_State*>(state);
    uint64_t object = objects.create(s_objectType);
    int pushed = objects.push(L, object);
    objects.release(object);
    s_peakBytes = G(L)->totalbytes > s_peakBytes ? G(L)->totalbytes : s_peakBytes;
    uint32_t slot = ExtensionTables::NumberSlot(object);
    s_peakSlot = slot > s_peakSlot ? slot : s_peakSlot;

    if (!object) {
        ExtensionTables::g_lua.push_lstring(L, "no object", 9);
        return -1;
    }

    return pushed;
}

static uint64_t s_overAgain; // an object a finalizer of a script finds in its own end
static int s_overAgainAlive;

static int ClientSeeOver(lua_State* L) {
    s_overAgainAlive = !DeadObject(s_overAgain) || ExtensionTables::g_objects.from_script(L, 1, s_objectType) != 0;
    return 0;
}

static std::vector<uint64_t> s_madeLate;

static int ClientMakeLate(lua_State*) {
    s_madeLate.push_back(ExtensionTables::g_objects.create(s_objectType));
    return 0;
}

static void CollectAll(lua_State* L, void*) {
    luaC_fullgc(L);
}

// A collection, and a second one for what the first only finalized.
static void Collect() {
    lua_State* L = FrameScript_GetContext();
    CHECK(luaD_rawrunprotected(L, CollectAll, nullptr) == 0);
    CHECK(luaD_rawrunprotected(L, CollectAll, nullptr) == 0);
}

static void ObjectFunctions() {
    FrameScript_RegisterFunction("ClientTaint", ClientTaint);
    FrameScript_RegisterFunction("GcCount", ClientGcCount);
    FrameScript_RegisterFunction("OMake", ClientMake);
    FrameScript_RegisterFunction("OSeeOver", ClientSeeOver);
    FrameScript_RegisterFunction("OMakeLate", ClientMakeLate);
    Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
}

static void ObjectCases() {
    const ext_objects_api& objects = ExtensionTables::g_objects;
    const ext_lua_api& lua = ExtensionTables::g_lua;
    const ext_method methods[] = { { "Number", MethodNumber, nullptr }, { "Secure", MethodTaint, nullptr }, { "__newindex", MethodNumber, nullptr } };
    s_objectType = objects.add_type("TestObject", methods, 3, ObjectOver);
    s_plainType = objects.add_type("TestPlain", nullptr, 0, nullptr);
    CHECK(s_objectType && s_plainType && s_objectType != s_plainType && !objects.add_type("TestObject", nullptr, 0, nullptr));
    CHECK(objects.struct_size == 64 && objects.version == 1);

    // The first object of the type is made by the code of an addon, in a new context: the metatable and the methods
    // it leaves behind taint nobody.
    FrameScript_Flush();
    ObjectFunctions();
    lua_State* L = FrameScript_GetContext();
    Run("O_FIRST = OMake(); O_FIRST_SECURE = O_FIRST:Secure()", "AddonA");
    Run("local object = OMake(); local method = object.Number; local a = ClientTaint(); local number = object:Number(); T_O = a .. ' ' .. ClientTaint() .. ' ' .. tostring(object:Secure()) .. ' ' .. tostring(number > 0) .. ' ' .. tostring(issecure())");
    printf("    methods used after an addon made the first object: %s\n", String("T_O").c_str());
    CHECK(String("T_O") == "none none true true 1" && String("O_FIRST") == "userdata");
    Run("O_FIRST = nil");

    // What a script sees.
    Run("local o = OMake(); O = o\n"
        "local set = pcall(function() o.field = 1 end); local meta = pcall(setmetatable, o, {}); local proxy = pcall(newproxy, o); local each = pcall(pairs, o); local call = pcall(o)\n"
        "T_O = type(o) .. ' ' .. tostring(getmetatable(o)) .. ' ' .. tostring(set) .. tostring(meta) .. tostring(proxy) .. tostring(each) .. tostring(call) .. ' ' .. tostring(o.Nothing) .. ' ' .. type(o.Number) .. ' ' .. tostring(o:__newindex() == o:Number()) .. ' ' .. tostring(pcall(string.dump, o.Number))");
    printf("    an object in a script: %s\n", String("T_O").c_str());
    CHECK(String("T_O").rfind("userdata false falsefalsefalsefalsefalse nil function true false", 0) == 0);

    // The value of a number, on the context and on a coroutine; what is not it.
    lua_getglobal(L, "O");
    uint64_t object = objects.from_script(L, -1, s_objectType);
    CHECK(object && objects.from_script(L, 1, s_objectType) == object && objects.from_script(L, 1, s_plainType) == 0 && objects.from_script(L, 1, 0) == 0 && objects.from_script(L, 1, 99) == 0);
    lua_State* co = lua_newthread(L);
    CHECK(objects.push(co, object) == 1 && objects.push(L, object) == 1 && lua_touserdata(co, 1) == lua_touserdata(L, 1) && lua_touserdata(L, 3) == lua_touserdata(L, 1) && objects.from_script(co, 1, s_objectType) == object);
    // A userdata of the same size that holds the same number, one of another size, other values, no such index.
    void* forged = lua_newuserdata(L, 64);
    memcpy(forged, lua_touserdata(L, 1), 64);
    lua_newuserdata(L, 8);
    lua_newtable(L);
    lua_pushnumber(L, static_cast<double>(object));

    for (int index : { 2, 4, 5, 6, 7, 8, 0, -8, LUA_REGISTRYINDEX, LUA_GLOBALSINDEX, LUA_GLOBALSINDEX - 1 }) {
        CHECK(objects.from_script(L, index, s_objectType) == 0);
    }

    void* pool = luaM_initPool();
    lua_State* foreign = lua_newstate(luaM_reallocPool, pool, 0);
    memcpy(lua_newuserdata(foreign, 64), lua_touserdata(L, 1), 64);
    CHECK(objects.from_script(foreign, 1, s_objectType) == 0 && objects.push(foreign, object) == 0 && lua_gettop(foreign) == 1 && objects.push(nullptr, object) == 0 && objects.from_script(nullptr, 1, s_objectType) == 0);
    lua_close(foreign);
    luaM_freePool(pool);
    lua_settop(L, 0);
    CHECK(DeadObject(0) && DeadObject(object ^ (uint64_t(1) << 24)) && DeadObject(object + 5000) && DeadObject(object | (uint64_t(1) << 63)) && DeadObject(0x0123456789ABCDEF) && objects.alive(object) == 1);

    // No function here moves the taint; the value pushed has the one of the code, and the next one pushed clean is so.
    lua_tainted = "AddonB";
    lua_taintexpected = 1;
    uint64_t tainted = objects.create(s_objectType);
    CHECK(tainted && objects.push(L, tainted) == 1 && L->base->taint && !strcmp(L->base->taint, "AddonB") && objects.from_script(L, 1, s_objectType) == tainted && objects.hold(tainted) == 1 && !strcmp(lua_tainted, "AddonB"));
    lua_tainted = nullptr;
    CHECK(objects.from_script(L, 1, s_objectType) == tainted && objects.push(L, tainted) == 1 && !(L->base + 1)->taint && !lua_tainted);
    lua_settop(L, 0);
    lua_taintexpected = 0;
    // Held twice: once by its making, once more.
    objects.release(tainted);
    Collect();
    CHECK(objects.alive(tainted) == 1 && Overs(tainted) == 0);
    objects.release(tainted);
    CHECK(objects.alive(tainted) == 1);
    objects.release(tainted);
    Collect();
    CHECK(DeadObject(tainted) && Overs(tainted) == 1);

    // Held by a script alone, by the DLL alone, by nobody; let go and held again.
    Collect();
    CHECK(objects.alive(object) == 1 && Overs(object) == 0);
    CHECK(objects.hold(object) == 1);
    Run("O = nil");
    Collect();
    CHECK(objects.alive(object) == 1 && Overs(object) == 0);
    objects.release(object);
    CHECK(objects.hold(object) == 1);
    Collect();
    CHECK(objects.push(L, object) == 1 && objects.from_script(L, 1, s_objectType) == object);
    objects.release(object);
    Collect();
    CHECK(objects.alive(object) == 1);
    lua_settop(L, 0);
    // Above the top: the collector empties that part of the stack.
    Collect();
    CHECK(DeadObject(object) && Overs(object) == 1);

    // Nothing is made for a type that is not there.
    CHECK(objects.create(0) == 0 && objects.create(9999) == 0);

    // A finalizer that raises is due inside create and push: it runs after them, and all is as found.
    const char* raises = "GcCount() error('finalizer raised')";
    uint64_t made = 0;
    Armed("create", raises, [&]() {
        made = objects.create(s_plainType);
        CHECK(made != 0);
    });
    Armed("push, hold, alive, from_script, release", raises, [&]() {
        CHECK(objects.push(L, made) == 1 && objects.hold(made) == 1 && objects.alive(made) == 1 && objects.from_script(L, -1, s_plainType) == made);
        objects.release(made);
        lua_settop(L, -2);
    });
    co = lua_newthread(L);
    Armed("push on a coroutine whose stack grows", raises, [&]() {
        for (int i = 0; i < 200; i++) {
            CHECK(objects.push(co, made) == 1);
        }

        CHECK(lua_gettop(co) == 200 && objects.from_script(co, 200, s_plainType) == made);
    });
    lua_settop(L, 0);
    // From the finalizer of a script itself, in the middle of a step of the collector.
    s_gcRan = 0;
    s_madeLate.clear();
    CHECK(Arm(L, "GcCount() OMakeLate()"));
    Fire();
    CHECK(s_gcRan == 1 && s_madeLate.size() == 1 && objects.alive(s_madeLate[0]) == 1 && CollectorRuns(L));
    objects.release(s_madeLate[0]);
    objects.release(made);
    Run("ERR, ERRS = nil, nil");

    // Picked and not told yet: over already. The finalizer of a script that still reaches the object finds it so,
    // whichever of the two is finalized first.
    for (bool before : { false, true }) {
        std::string proxy = "local p = newproxy(true); getmetatable(p).__gc = function(self) OSeeOver(getmetatable(self).object) end; ";
        std::string source = before ? "local o = OMake(true); O_NUMBER = o:Number(); " + proxy + "getmetatable(p).object = o" : proxy + "local o = OMake(true); O_NUMBER = o:Number(); getmetatable(p).object = o";
        Collect();
        Run(source);
        s_overAgain = static_cast<uint64_t>(Number("O_NUMBER"));
        s_overAgainAlive = -1;
        CHECK(objects.alive(s_overAgain) == 1);
        objects.release(s_overAgain);
        global_State* g = G(L);
        int granularity = g->gcstepmul;
        g->gcstepmul = 1;

        for (int i = 0; i < 4000000 && !(g->gcstate >= GCSsweepstring && g->tmudata); i++) {
            luaC_step(L);
        }

        g->gcstepmul = granularity;
        CHECK(g->tmudata && Overs(s_overAgain) == 0 && DeadObject(s_overAgain) && s_overAgainAlive == -1);
        Collect();
        CHECK(Overs(s_overAgain) == 1 && s_overAgainAlive == 0);
    }

    // A finalizer that cannot be called, the script it interrupts having no C call left: the object is told over all
    // the same, when the list of the objects would grow.
    const char* deep = "local function nest() if not pcall(nest) then collectgarbage() end end nest()";
    std::vector<uint64_t> lost;

    for (int i = 0; i < 2; i++) {
        lost.push_back(objects.create(s_objectType));
        objects.release(lost.back());
        Run(deep);
    }

    CHECK(DeadObject(lost[0]) && DeadObject(lost[1]) && Overs(lost[0]) == 0 && Overs(lost[1]) == 0);
    std::vector<uint64_t> many;

    for (int i = 0; i < 3000; i++) {
        many.push_back(objects.create(s_objectType));
    }

    CHECK(OverOnce(lost));

    for (uint64_t one : many) {
        CHECK(objects.alive(one) == 1 && Overs(one) == 0);
        objects.release(one);
    }

    Collect();
    CHECK(OverOnce(many));

    // The context closes: every object is told over once, held or not, in the context that closes; one whose finalizer
    // could not be called and one made by a finalizer of that close are too.
    many.clear();

    for (int i = 0; i < 10; i++) {
        many.push_back(objects.create(s_objectType));
    }

    lost.assign(1, objects.create(s_objectType));
    objects.release(lost[0]);
    Run(deep);
    CHECK(Overs(lost[0]) == 0);
    Run("O_KEPT = OMake(); O_NUMBER = O_KEPT:Number(); local p = newproxy(true); getmetatable(p).__gc = function() OMakeLate(); OSeeOver(O_KEPT) end; O_PROXY = p");
    many.push_back(static_cast<uint64_t>(Number("O_NUMBER")));
    s_overAgain = many[0];
    s_overAgainAlive = -1;
    s_madeLate.clear();
    lua_State* old = L;
    FrameScript_Flush();
    CHECK(OverOnce(many) && OverOnce(lost) && s_madeLate.size() == 1 && OverOnce(s_madeLate) && s_overAgainAlive == 0);

    for (uint64_t one : many) {
        CHECK(DeadObject(one) && s_overs[one].context == old);
    }

    // The type holds: its metatable is made again.
    ObjectFunctions();
    L = FrameScript_GetContext();
    Run("local o = OMake(); T_O = tostring(o:Number() > 0) .. tostring(getmetatable(o)) .. type(o.Secure)");
    CHECK(String("T_O") == "truefalsefunction");
    Collect();
    int twice = 0;

    for (const auto& over : s_overs) {
        twice += over.second.count != 1;
    }

    printf("    %zu objects told over, %d of them more than once\n", s_overs.size(), twice);
    CHECK(twice == 0);
    s_countOnly = true;

    // As many as the client can hold at once: then 0, no error, no error handler, and room again after.
    std::vector<uint64_t> all;
    Run("O_HEARD = 0");
    s_overCount = 0;

    while (uint64_t one = objects.create(s_objectType)) {
        all.push_back(one);
    }

    lu_mem full = G(L)->totalbytes;
    CHECK(objects.create(s_objectType) == 0 && Number("ERRS") == -12345 && CollectorRuns(L) && lua_gettop(L) == 0);

    for (uint64_t one : all) {
        objects.release(one);
    }

    Collect();
    printf("    %zu objects held at once, %.1f MB of Lua; %zu told over once let go, %.1f MB left\n", all.size(), full / 1048576.0, s_overCount, G(L)->totalbytes / 1048576.0);
    CHECK(all.size() == 524288 && s_overCount == all.size());
    uint64_t again = objects.create(s_objectType);
    CHECK(again != 0);
    objects.release(again);
    // The tables of that many are left behind with the context.
    FrameScript_Flush();
    ObjectFunctions();
    L = FrameScript_GetContext();

    // A million in one loop of a script that does nothing else, without a full collection.
    CHECK(ExtensionTables::g_interface.register_function("OMakeLost", MakeLost, nullptr) == 1);
    Collect();
    size_t start = G(L)->totalbytes;
    s_peakBytes = 0;
    s_peakSlot = 0;
    s_overCount = 0;
    auto from = std::chrono::steady_clock::now();
    Run("for i = 1, 1000000 do OMakeLost() end; T_O = 'done'");
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    printf("    a million in a loop: %.2f s, Lua %.2f MB before, %.2f MB at most, %u slots, %zu told over by the end\n", seconds, start / 1048576.0, s_peakBytes / 1048576.0, s_peakSlot + 1, s_overCount);
    CHECK(String("T_O") == "done" && Number("ERRS") == -12345 && s_peakBytes < start + (size_t(4) << 20) && s_peakSlot < 16384);
    Collect();
    CHECK(s_overCount == 1000000);

    // The same beside what an interface with addons holds. A cycle of the collector is longer and more waits for it, but
    // no more in the second million than in the first; with objects of a few bytes the list goes past 260000.
    Run("O_HEAP = {}; for i = 1, 200000 do O_HEAP[i] = { i } end");
    Collect();
    start = G(L)->totalbytes;

    for (int i = 0; i < 2; i++) {
        s_peakBytes = 0;
        s_peakSlot = 0;
        from = std::chrono::steady_clock::now();
        Run("T_O = ''; for i = 1, 1000000 do OMakeLost() end; T_O = 'done again'");
        seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
        printf("    a million beside a full Lua: %.2f s, Lua %.2f MB before, %.2f MB at most, %u slots\n", seconds, start / 1048576.0, s_peakBytes / 1048576.0, s_peakSlot + 1);
        CHECK(String("T_O") == "done again" && Number("ERRS") == -12345 && s_peakBytes < start + (size_t(36) << 20) && s_peakSlot < 196608);
    }

    Run("O_HEAP = nil");
    Collect();
    CHECK(s_overCount == 3000000);
    CHECK(ExtensionTables::g_interface.register_function("OMakeLost", nullptr, nullptr) == 1);
    s_countOnly = false;
    lua_settop(L, 0);
    CHECK(CollectorRuns(L) && !lua_tainted && Logged("FAIL") == 0);
}

static TestObject* s_victim;

static NetClient* s_netClient;

static int ClientFrame(lua_State*) {
    ExtensionTables::BeginFrame();
    return 0;
}

static int ClientRawFrame(lua_State*) {
    Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
    return 0;
}

static int ClientMessage(lua_State*) {
    uint8_t unknown[] = { static_cast<uint8_t>(NUM_MSG_TYPES & 0xFF), static_cast<uint8_t>(NUM_MSG_TYPES >> 8), 41, 42, 43 };
    uint32_t read = 0;
    Message(s_netClient, unknown, sizeof(unknown), &read);
    return 0;
}

/**
 * An archive with three files: one that is right, one whose packed bytes are none, and one the archive ends before.
 */
static void WriteDamagedArchive(const char* path) {
    constexpr uint32_t HEADER = 32;
    constexpr uint32_t SIZE = 5000;
    constexpr uint32_t PACKED = 100;
    constexpr uint32_t EXISTS = 0x80000000;
    constexpr uint32_t COMPRESSED = 0x200;
    constexpr uint32_t SLOTS = 16;
    const char* const names[3] = { "Damaged\\Whole.bls", "Damaged\\Compressed.bls", "Damaged\\Beyond.bls" };
    const char whole[] = "whole";

    // Two sectors, whose offsets come first.
    std::vector<uint8_t> packed(PACKED, 0xEE);
    const uint32_t sectors[3] = { sizeof(sectors), 60, PACKED };
    memcpy(packed.data(), sectors, sizeof(sectors));
    packed[sizeof(sectors)] = packed[60] = 0x02;

    const uint32_t wholeAt = HEADER;
    const uint32_t packedAt = wholeAt + 5;
    const uint32_t hashesAt = packedAt + PACKED;
    uint32_t blocks[3][4] = { { wholeAt, 5, 5, EXISTS }, { packedAt, PACKED, SIZE, EXISTS | COMPRESSED }, { 0x100000, SIZE, SIZE, EXISTS } };
    uint32_t hashes[SLOTS][4];
    memset(hashes, 0xFF, sizeof(hashes));

    for (uint32_t file = 0; file < 3; file++) {
        uint32_t slot = System_MPQEncrypt::Hash(names[file], 0) % SLOTS;

        while (hashes[slot][3] != UINT32_MAX) {
            slot = (slot + 1) % SLOTS;
        }

        hashes[slot][0] = System_MPQEncrypt::Hash(names[file], 1);
        hashes[slot][1] = System_MPQEncrypt::Hash(names[file], 2);
        hashes[slot][2] = 0;
        hashes[slot][3] = file;
    }

    const uint32_t blocksAt = hashesAt + sizeof(hashes);
    const uint32_t end = blocksAt + sizeof(blocks);
    // The version and the size of a sector, 4096 bytes, share a word.
    const uint32_t header[HEADER / 4] = { 0x1A51504D, HEADER, end, 3u << 16, hashesAt, blocksAt, SLOTS, 3 };
    System_MPQEncrypt::Encrypt(&hashes[0][0], sizeof(hashes), System_MPQEncrypt::Hash("(hash table)", 3));
    System_MPQEncrypt::Encrypt(&blocks[0][0], sizeof(blocks), System_MPQEncrypt::Hash("(block table)", 3));

    if (FILE* const file = fopen(path, "wb")) {
        fwrite(header, sizeof(header), 1, file);
        fwrite(whole, 5, 1, file);
        fwrite(packed.data(), packed.size(), 1, file);
        fwrite(hashes, sizeof(hashes), 1, file);
        fwrite(blocks, sizeof(blocks), 1, file);
        fclose(file);
    }
}

// An error the client would show in a window, a failed assertion among them: said here, and the test is over.
static int32_t STORMAPI ErrorEnds(uint32_t, const char* error, const char* file, int32_t line, const char* description) {
    printf("  FAIL %s, %s line %d: %s\nRESULT FAIL: stopped by an error of the client\n", error, file ? file : "no file", line, description);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 3);
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    SErrRegisterHandler(ErrorEnds);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    s_folder = self;
    s_folder.resize(s_folder.find_last_of(L"\\/"));

    if (argc > 1) {
        s_folder = argv[1];
    }

    // The test works in a folder of its own: a folder there stands for an archive, and a loose file lies beside it.
    char temp[MAX_PATH];
    GetTempPathA(MAX_PATH, temp);

    // A run that crashed left its folder: the ones of runs that are over go.
    {
        std::error_code ignored;

        for (const auto& entry : std::filesystem::directory_iterator(temp, ignored)) {
            std::string name = entry.path().filename().string();

            if (name.rfind("ext-tables-test-", 0) == 0) {
                HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(strtoul(name.c_str() + 16, nullptr, 10)));

                if (process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT) {
                    CloseHandle(process);
                    continue;
                }

                if (process) {
                    CloseHandle(process);
                }

                std::filesystem::remove_all(entry.path(), ignored);
            }
        }
    }

    std::string work = std::string(temp) + "ext-tables-test-" + std::to_string(GetCurrentProcessId());
    CreateDirectoryA(work.c_str(), nullptr);
    SetCurrentDirectoryA(work.c_str());
    SFile::SetBasePath(work.c_str());
    CreateDirectoryA("archive.MPQ", nullptr);
    CreateDirectoryA("archive.MPQ\\Interface", nullptr);
    CreateDirectoryA("archive.MPQ\\Interface\\GlueXML", nullptr);
    CreateDirectoryA("archive.MPQ\\Probe", nullptr);
    CreateDirectoryA("Probe", nullptr);
    CreateDirectoryA("Interface", nullptr);
    CreateDirectoryA("Interface\\GlueXML", nullptr);
    WriteFile("archive.MPQ\\Interface\\GlueXML\\GlueXML.toc", s_tocBytes);
    WriteFile("Probe\\Loose.lua", "LOOSE = 1");
    // Names as a player's disk has them, some of them in other letters than the client asks for.
    CreateDirectoryA("archive.MPQ\\sHADERS", nullptr);
    CreateDirectoryA("archive.MPQ\\sHADERS\\pixel", nullptr);
    CreateDirectoryA("archive.MPQ\\sHADERS\\pixel\\DX_6_0", nullptr);
    WriteFile("archive.MPQ\\sHADERS\\pixel\\DX_6_0\\MadeUp.BLS", "in the folder of an archive");
    CreateDirectoryA("shaders", nullptr);
    CreateDirectoryA("shaders\\VERTEX", nullptr);
    CreateDirectoryA("shaders\\VERTEX\\Dx_6_0", nullptr);
    WriteFile("shaders\\VERTEX\\Dx_6_0\\MADEUP.bls", "loose");
    WriteFile("Interface\\GlueXML\\ProbeCode.lua", "LOOSE_CODE = 1");

    OsTimeStartup(OsTimeManager::BestAvailable);
    Ecs::Initialize();
    Ecs::Client ecsClient = {};
    ecsClient.log = ClientLog;
    Ecs::SetClient(ecsClient);

    // Its table of handlers is empty: the memory is zero before the constructor. It is never destroyed.
    NetClient* client = new (calloc(1, sizeof(TestNetClient))) TestNetClient();
    uint32_t read = 0;
    uint8_t unknown[] = { static_cast<uint8_t>(NUM_MSG_TYPES & 0xFF), static_cast<uint8_t>(NUM_MSG_TYPES >> 8), 10, 20, 30 };
    uint8_t dropped[] = { static_cast<uint8_t>((NUM_MSG_TYPES + 1) & 0xFF), static_cast<uint8_t>((NUM_MSG_TYPES + 1) >> 8), 9 };
    uint8_t bare[] = { static_cast<uint8_t>((NUM_MSG_TYPES + 5) & 0xFF), static_cast<uint8_t>((NUM_MSG_TYPES + 5) >> 8) };
    uint8_t known[] = { 0x10, 0x00, 1, 2, 3 };
    uint8_t cut[] = { 0xFF };

    Case("no extension host: the client is as before");
    {
        ExtensionTables::Publish();
        CHECK(!ExtensionTables::g_eventNames && !ExtensionTables::g_loadWork && !ExtensionTables::g_characterCreate);
        CHECK(!NetClient::s_unknownMessageHandler);
        CHECK(Message(client, unknown, sizeof(unknown), &read) == 0 && read == DROPPED);
        const char* names[] = { "ONE", "TWO" };
        const char** asked = names;
        uint32_t count = 2;
        ExtensionTables::EventNames(EXT_INTERFACE_GLUE, asked, count);
        CHECK(asked == names && count == 2);
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_GLUE, false, "x.toc", nullptr);
        ExtensionTables::CharacterCreate();
        CHECK(s_log.empty());
    }

    Case("start: tables by name, functions registered before any context");
    {
        CHECK(Load());
        CHECK(Logged("FAIL") == 0);
        CHECK(Logged("ok unknown names and versions answer null") == 1);
        CHECK(Logged("ok progress size and version") == 1 && Logged("ok shaders size and version") == 1);
        CHECK(Logged("ok progress start") == 1 && Logged("ok shaders start") == 1);
        CHECK(Logged("ok looks size and version") == 1 && Logged("ok looks start, no tables") == 1);
        // It leaves one open.
        CHECK(ProgressWindows() == 1);
        CHECK(Logged("ok lua size and version") == 1 && Logged("ok lua: the first 216 bytes too") == 1 && Logged("ok objects size and version") == 1 && Logged("ok xml size and version") == 1 && Logged("ok interface size and version") == 1 && Logged("ok net size and version") == 1 && Logged("ok files size and version") == 1);
        CHECK(Logged("start state=0 connected=0 first=1311") == 1);
        CHECK(Logged("ok register the functions") == 1);
        CHECK(Logged("ok objects: ") == 7 && Logged("ok objects: none without a script context") == 1 && Logged("ok names with a dot out of place answer 0") == 1 && Logged("ok an entry of a global that will be no table") == 1);
        CHECK(ExtensionTables::g_eventNames && ExtensionTables::g_loadWork && ExtensionTables::g_characterCreate && NetClient::s_unknownMessageHandler);
        // No archive is open: nothing is found, and nothing breaks.
        CHECK(Logged("read toc status=1 exists=0") == 1);
        PrintLog("read ");
    }

    Case("lua: calls, results, tables");
    {
        FrameScript_Initialize(0);
        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        Run("T_TYPES = type(ProbeAdd) .. type(ProbeFail) .. type(ProbeDo)");
        CHECK(String("T_TYPES") == "functionfunctionfunction");
        Run("T_ADD = ProbeAdd(2, 3)");
        CHECK(Number("T_ADD") == 5);
        Run("local a, b, c, d = ProbeEcho(1, 'a', nil, true); T_ECHO = tostring(a) .. tostring(b) .. tostring(c) .. tostring(d) .. select('#', ProbeEcho(1, 'a', nil, true))");
        CHECK(String("T_ECHO") == "1aniltrue4");
        Run("local t = ProbeTable({ 5, 'abc', true, x = 2.5, y = 'de' }); T_TABLE = t.sum .. ' ' .. t.bytes .. ' ' .. t.pairs .. ' ' .. #t.zero .. ' ' .. tostring(t[7]) .. ' ' .. type(t.inner) .. ' ' .. (t.zero == 'a\\0b' and 'same' or 'other')");
        CHECK(String("T_TABLE") == "1507.5 5 5 3 true table same");
        Run("T_ISSECURE = issecurevariable('ProbeAdd') and 1 or 0");
        CHECK(Number("T_ISSECURE") == 1);
        CHECK(Number("ERRS") == -12345);
    }

    Case("lua: errors come out as script errors, with the place of the script");
    {
        Run("local ok, message = pcall(ProbeFail, 'boom')\nT_FAIL = tostring(ok) .. ' ' .. message");
        printf("    %s\n", String("T_FAIL").c_str());
        CHECK(String("T_FAIL") == "false [string \"test\"]:1: boom");
        Run("local function call()\n  ProbeFail('boom')\nend\nlocal ok, message = pcall(call)\nT_FAIL = tostring(ok) .. ' ' .. message");
        printf("    %s\n", String("T_FAIL").c_str());
        CHECK(String("T_FAIL") == "false [string \"test\"]:2: boom");
        Run("T_NESTED = ProbeNested()");
        printf("    %s\n", String("T_NESTED").c_str());
        CHECK(String("T_NESTED") == "[string \"test\"]:1: inner");
        Run("local function call()\n  return ProbeNested()\nend\nT_NESTED = call()");
        CHECK(String("T_NESTED") == "[string \"test\"]:2: inner");

        ExtensionTables::Taint before = ExtensionTables::TaintNow();
        Run("local n = 0\nfor i = 1, 1000 do\n  local ok, message = pcall(ProbeFail, 'e' .. i)\n  if not ok and message == '[string \"test\"]:3: e' .. i then n = n + 1 end\nend\nT_THOUSAND = n");
        CHECK(Number("T_THOUSAND") == 1000);
        CHECK(SameTaint(before, ExtensionTables::TaintNow()));
        Run("local n = 0\nfor i = 1, 1000 do\n  if ProbeAdd(i, 1) == i + 1 then n = n + 1 end\nend\nT_AFTER = n");
        CHECK(Number("T_AFTER") == 1000);

        // Not caught by the script: it goes to the error handler of the interface.
        Run("ProbeFail('to the handler')\nT_NOT_REACHED = 1");
        printf("    %s\n", String("ERR").c_str());
        CHECK(String("ERR") == "[string \"test\"]:1: to the handler" && Number("ERRS") == 1 && Number("T_NOT_REACHED") == -12345);

        Run("local a, b = pcall(ProbeBad, 1); local c, d = pcall(ProbeBad, 2); local e, f = pcall(ProbeBad, 3); local g, h = pcall(ProbeBad, 4)\nT_BAD = tostring(a) .. '|' .. tostring(b) .. '|' .. tostring(c) .. '|' .. tostring(d) .. '|' .. tostring(e) .. '|' .. tostring(f) .. '|' .. tostring(g) .. '|' .. tostring(h)");
        printf("    %s\n", String("T_BAD").c_str());
        CHECK(String("T_BAD") == "false|[string \"test\"]:1: a function of the extension host answered more results than its stack holds|false|error without a value|false|[string \"test\"]:1: a function of the extension host answered more results than its stack holds|false|error without a value");

        Run("local co = coroutine.wrap(function() local ok, message = pcall(ProbeFail, 'in a coroutine'); coroutine.yield(ProbeAdd(20, 1)); return message end)\nT_CO = co() .. ' ' .. co()");
        CHECK(String("T_CO") == "21 [string \"test\"]:1: in a coroutine");
        Run("ProbeDo('wrong')");
        CHECK(Logged("ok protect without a function") == 1 && Logged("ok protect with too many arguments") == 1 && Logged("ok protect with a negative count") == 1 && Logged("ok protect without a state") == 1 && Logged("ok null state") == 1 && Logged("ok wrong uses leave the stack") == 1 && Logged("ok send without a body") == 1);
        CHECK(Logged("FAIL") == 0);
    }

    Case("lua: taint");
    {
        Run("T_SECURE = ProbeSecure() and 1 or 0");
        CHECK(Number("T_SECURE") == 1);
        Run("T_SECURE = ProbeSecure() and 1 or 0", "Addon");
        CHECK(Number("T_SECURE") == 0);

        // An error under an addon's taint: the three globals are as they were once the script is over.
        ExtensionTables::Taint before = ExtensionTables::TaintNow();
        Run("local ok = pcall(ProbeFail, 'tainted'); T_TAINTED_ADD = ProbeAdd(1, 1); T_STILL = issecure() and 1 or 0", "Addon");
        CHECK(Number("T_TAINTED_ADD") == 2 && Number("T_STILL") == 0);
        CHECK(SameTaint(before, ExtensionTables::TaintNow()));

        // protect itself: found tainted, left as found; found clean, left with the taint the function ended with.
        lua_State* L = FrameScript_GetContext();
        lua_tainted = "Addon";
        lua_taintexpected = 1;
        ExtensionTables::Taint found = ExtensionTables::TaintNow();
        CHECK(ExtensionTables::g_lua.protect(L, 0, [](void* state, void*) -> int { ExtensionTables::g_lua.error(state, "x"); return 0; }, nullptr) == -1);
        CHECK(SameTaint(found, ExtensionTables::TaintNow()));
        lua_settop(L, 0);
        lua_tainted = nullptr;
        found = ExtensionTables::TaintNow();
        CHECK(ExtensionTables::g_lua.protect(L, 0, [](void*, void*) -> int { lua_tainted = "Other"; lua_taintedclosure = 1; return 0; }, nullptr) == 0);
        CHECK(lua_tainted && !strcmp(lua_tainted, "Other") && lua_taintexpected == found.expected && lua_taintedclosure == found.closure);
        lua_tainted = nullptr;
        lua_taintexpected = 0;

        // as_own from an addon's code: what it runs and writes is the client's.
        Run("ProbeOwn(); T_OWN = issecurevariable('PROBE_OWN') and 1 or 0; T_MINE = 1; T_MINE_SECURE = issecurevariable('T_MINE') and 1 or 0", "Addon");
        CHECK(Number("PROBE_OWN") == 1 && Number("T_OWN") == 1 && Number("T_MINE_SECURE") == 0);

        // A function registered while an addon's code runs is written without taint.
        Run("ProbeDo('late'); T_LATE = issecurevariable('ProbeLate') and 1 or 0", "Addon");
        CHECK(Number("T_LATE") == 1);
        Run("T_LATE_CALL = ProbeLate() and 1 or 0");
        CHECK(Number("T_LATE_CALL") == 1);

        // A finalizer of an addon that runs during a push leaves the code that runs as it was. Inside as_own none
        // runs.
        Run("T_PROXY = type(newproxy)");

        if (String("T_PROXY") == "function") {
            const char* garbage = "local p = newproxy(true); getmetatable(p).__gc = function() GC_RAN = (GC_RAN or 0) + 1 end";
            Run(garbage, "Addon");
            lua_tainted = nullptr;
            lua_taintexpected = 1;
            PushUntilFinalizer(L);
            const char* without = lua_tainted;
            const char* withoutValue = (L->top - 1)->taint;
            printf("    without as_own: finalizer ran %g, taint of the code %s, of the pushed value %s\n", Number("GC_RAN"), without ? without : "none", withoutValue ? withoutValue : "none");
            CHECK(Number("GC_RAN") == 1 && !without && !withoutValue);
            lua_settop(L, 0);
            lua_tainted = nullptr;
            lua_taintexpected = 0;
            Run("GC_RAN = nil");

            Run(garbage, "Addon");
            lua_tainted = nullptr;
            lua_taintexpected = 1;
            found = ExtensionTables::TaintNow();
            ExtensionTables::g_lua.as_own(PushUntilFinalizer, L);
            const char* value = (L->top - 1)->taint;
            printf("    inside as_own: finalizer ran %g, taint of the pushed value %s\n", Number("GC_RAN"), value ? value : "none");
            // No finalizer runs while the taint is set aside; it runs afterwards, with its taint.
            CHECK(Number("GC_RAN") == -12345 && !value);
            CHECK(SameTaint(found, ExtensionTables::TaintNow()));
            lua_settop(L, 0);
            lua_taintexpected = 0;
        } else {
            printf("    newproxy is not there: the finalizer case is NOT RUN\n");
            g_failures++;
        }

        CHECK(Logged("FAIL") == 0);
    }

    Case("interface: replaced, removed, and what a script still holds");
    {
        Run("T_HELD = ProbeAdd; ProbeDo('replace'); T_NEW = ProbeAdd(2, 3); local ok, message = pcall(T_HELD, 2, 3); T_OLD = tostring(ok) .. ' ' .. message");
        printf("    %s\n", String("T_OLD").c_str());
        CHECK(Number("T_NEW") == 6);
        CHECK(String("T_OLD") == "false [string \"test\"]:1: the function ProbeAdd of an extension is no longer there");
        Run("T_HELD = ProbeAdd; ProbeDo('remove'); T_GONE = type(ProbeAdd); local ok, message = pcall(T_HELD, 2, 3); T_OLD = tostring(ok) .. ' ' .. message");
        CHECK(String("T_GONE") == "nil" && String("T_OLD") == "false [string \"test\"]:1: the function ProbeAdd of an extension is no longer there");
        CHECK(Logged("ok remove ProbeAdd") == 2 && Logged("ok remove an unknown name answers 0") == 1 && Logged("ok no name answers 0") == 1);
        // A global a script has since put something else into is left alone by the removal.
        Run("ProbeEcho = function() return 'script' end; ProbeDo('remove-echo'); T_KEPT = ProbeEcho()");
        CHECK(String("T_KEPT") == "script");
        Run("ProbeDo('replace')");

        // A new context gets them all again; a name the client registers after that is the DLL's again at the load.
        FrameScript_Flush();
        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        Run("T_AGAIN = ProbeAdd(4, 5) .. type(ProbeEcho) .. type(ProbeLate)");
        CHECK(String("T_AGAIN") == "20nilfunction");
        FrameScript_RegisterFunction("ProbeLog", ClientEcho);
        Run("T_CLIENT = ProbeLog('x')");
        CHECK(String("T_CLIENT") == "client");
        s_log.clear();
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_GLUE, false, "Interface\\GlueXML\\GlueXML.toc", nullptr);
        Run("T_CLIENT = select('#', ProbeLog('written again'))");
        CHECK(Number("T_CLIENT") == 0 && Logged("written again") == 1);
        CHECK(Logged("FAIL") == 0);
    }

    Case("interface: load notices");
    {
        CHECK(Logged("load where=1 after=0 toc=Interface\\GlueXML\\GlueXML.toc addon=(null) secure=1") == 1);
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_GLUE, true, "Interface\\GlueXML\\GlueXML.toc", "ignored");
        CHECK(Logged("load where=1 after=1 toc=Interface\\GlueXML\\GlueXML.toc addon=(null) secure=1") == 1);
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_GAME, false, "Interface\\FrameXML\\FrameXML.toc", nullptr);
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_GAME, true, "Interface\\FrameXML\\FrameXML.toc", nullptr);
        CHECK(Logged("load where=2 after=0") == 1 && Logged("load where=2 after=1") == 1);

        // An addon's files load under its taint: the notice runs as the client's code, and the taint is back after.
        lua_tainted = "Addon";
        lua_taintexpected = 1;
        ExtensionTables::Taint found = ExtensionTables::TaintNow();
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_ADDON, false, "Interface\\AddOns\\Addon\\Addon.toc", "Addon");
        CHECK(SameTaint(found, ExtensionTables::TaintNow()));
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_ADDON, true, "Interface\\AddOns\\Addon\\Addon.toc", "Addon");
        lua_tainted = nullptr;
        lua_taintexpected = 0;
        CHECK(Logged("load where=4 after=0 toc=Interface\\AddOns\\Addon\\Addon.toc addon=Addon secure=1") == 1 && Logged("load where=4 after=1") == 1);
        Run("T_LOADS = PROBE_LOADS .. (issecurevariable('PROBE_LOADS') and ' secure' or ' tainted')");
        CHECK(String("T_LOADS") == "3 secure");
        PrintLog("load where");
    }

    Case("no finalizer runs while the taint is set aside, and an error that crosses puts all back");
    {
        lua_State* L = FrameScript_GetContext();
        bool ran = true;
        FrameScript_RegisterFunction("ClientLoad", ClientLoad);
        // The finalizers below raise wherever the collector happens to run: the count of errors is put back after.
        Run("T_ERRS = ERRS; collectgarbage('setstepmul', 1000)");
        // An addon whose garbage has a finalizer that raises, and that calls the host in a loop. The finalizers must
        // only ever run with the taint of the addon, and the addon must stay tainted.
        const char* addon =
            "local what = ...\n"
            "local function trash() local p = newproxy(true); getmetatable(p).__gc = function() GC_RUNS = GC_RUNS + 1; if ProbeSecure() or ProbeInside() then GC_SECURE = GC_SECURE + 1 end; error('finalizer') end end\n"
            "for i = 1, 300 do pcall(trash); pcall(collectgarbage, 'restart'); if what == 'load' then pcall(ClientLoad) else pcall(ProbeDo, what) end; if ProbeSecure() then ESCAPED = ESCAPED + 1 end end\n";

        for (const char* what : { "push", "rewrite", "load", "own-nested" }) {
            Run("GC_RUNS, GC_SECURE, ESCAPED = 0, 0, 0");

            if (!strcmp(what, "load")) {
                Run("ProbeDo('load-push')");
            }

            std::string source = std::string("local function addon(...)\n") + addon + "end\naddon('" + what + "')";
            Run(source.c_str(), "Addon");
            Run("ProbeDo('load-quiet')");
            printf("    %s: finalizers ran %g, as secure code or in the middle of pushes %g, the addon left its taint %g times\n", what, Number("GC_RUNS"), Number("GC_SECURE"), Number("ESCAPED"));
            CHECK(Number("GC_RUNS") > 100 && Number("GC_SECURE") == 0 && Number("ESCAPED") == 0);
            CHECK(CollectorRuns(L) && !ExtensionTables::AsideActive() && !lua_tainted);
        }

        // The notice left three values: they are gone, the files of the addon find the stack as the loader made it.
        Run("ProbeDo('load-push')");
        lua_pushstring(L, "the private table of the addon");
        int top = lua_gettop(L);
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_ADDON, false, "Interface\\AddOns\\Addon\\Addon.toc", "Addon");
        CHECK(lua_gettop(L) == top && lua_type(L, -1) == LUA_TSTRING);
        lua_settop(L, top - 1);
        Run("ProbeDo('load-quiet')");

        Run("for i = 1, 200 do pcall(collectgarbage) end collectgarbage('setstepmul', 200)");

        // A script error that leaves as_own, which the header forbids: taint and collector are as found, on the
        // state of the call and on the context, from a coroutine too.
        Run("local ok, message = pcall(ProbeDo, 'own-raise'); T_RAISE = tostring(ok) .. ' ' .. tostring(message) .. ' ' .. tostring(ProbeSecure())", "Addon");
        printf("    %s\n", String("T_RAISE").c_str());
        CHECK(String("T_RAISE") == "false [string \"test\"]:1: raised inside as_own false");
        CHECK(CollectorRuns(L) && !ExtensionTables::AsideActive());
        Run("local co = coroutine.wrap(function() local ok, message = pcall(ProbeDo, 'own-raise'); return tostring(ok) .. ' ' .. tostring(message) .. ' ' .. tostring(ProbeSecure()) end)\nT_RAISE = co()", "Addon");
        printf("    %s\n", String("T_RAISE").c_str());
        CHECK(String("T_RAISE") == "false [string \"test\"]:1: raised inside as_own false");
        CHECK(CollectorRuns(L) && !ExtensionTables::AsideActive());
        Run("local co = coroutine.wrap(function() ProbeDo('own-raise-context') end)\nlocal ok, message = pcall(co); T_RAISE = tostring(ok) .. ' ' .. tostring(ProbeSecure()); T_AFTER = ProbeAdd(1, 2)", "Addon");
        printf("    %s\n", String("T_RAISE").c_str());
        CHECK(String("T_RAISE") == "false false" && Number("T_AFTER") == 3);
        CHECK(CollectorRuns(L) && !ExtensionTables::AsideActive());

        // The error handler of an addon, of xpcall or of the interface, is called once the taint is back: never as
        // the code of the client.
        for (const char* what : { "own-raise", "own-rawset", "own-nested-raise", "load" }) {
            for (bool coroutine : { false, true }) {
                if (coroutine && !strcmp(what, "load")) {
                    continue;
                }

                Run("H_CALLS, H_SECURE, T_OK, T_AFTER = 0, nil, nil, nil");
                Run(!strcmp(what, "load") ? "ProbeDo('load-raise')" : "");
                std::string call = !strcmp(what, "load") ? "ClientLoad()" : std::string("ProbeDo('") + what + "')";
                std::string source = "local function handler(m) H_CALLS = H_CALLS + 1; H_SECURE = ProbeSecure(); return m end\n";
                source += coroutine ? "T_OK = coroutine.wrap(function() return (xpcall(function() " + call + " end, handler)) end)()" : "T_OK = xpcall(function() " + call + " end, handler)";
                source += "\nT_AFTER = ProbeSecure()";
                Run(source.c_str(), "Addon");
                Run("ProbeDo('load-quiet')");
                Run("T_H = tostring(H_CALLS) .. ' ' .. tostring(H_SECURE) .. ' ' .. tostring(T_OK) .. ' ' .. tostring(T_AFTER)");
                printf("    handler of xpcall, %s%s: calls, secure in it, result, secure after: %s\n", what, coroutine ? " in a coroutine" : "", String("T_H").c_str());
                CHECK(String("T_H") == "1 false false false");
                CHECK(CollectorRuns(L) && !ExtensionTables::AsideActive() && !lua_tainted);
            }
        }

        Run("H_CALLS, H_SECURE = 0, nil");
        Run("seterrorhandler(function(m) H_CALLS = H_CALLS + 1; H_SECURE = ProbeSecure() end)", "Addon");
        Run("ProbeDo('own-raise')", "Addon");
        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        Run("T_H = tostring(H_CALLS) .. ' ' .. tostring(H_SECURE)");
        printf("    handler of the interface: calls, secure in it: %s\n", String("T_H").c_str());
        CHECK(String("T_H") == "1 false");
        CHECK(CollectorRuns(L) && !ExtensionTables::AsideActive() && !lua_tainted);

        // An error that leaves an as_own inside a protect: protect answers it, taint and collector as found.
        Run("ProbeDo('protect-own-raise'); T_RAISE = tostring(ProbeSecure())", "Addon");
        CHECK(String("T_RAISE") == "false" && Logged("ok protect puts the taint back after an error out of as_own") == 1);
        CHECK(CollectorRuns(L) && !ExtensionTables::AsideActive());

        // A script that collects inside execute, itself inside as_own: the collector is stopped again afterwards,
        // and runs again once as_own is left.
        Run("GC_RUNS, GC_SECURE, ESCAPED = 0, 0, 0");
        Run("local p = newproxy(true); getmetatable(p).__gc = function() GC_RUNS = GC_RUNS + 1; if ProbeSecure() then GC_SECURE = GC_SECURE + 1 end end", "Addon");
        ExtensionTables::g_lua.as_own([](void* user) {
            ExtensionTables::g_interface.execute("collectgarbage('collect'); collectgarbage('restart')", "collect");
            *static_cast<bool*>(user) = CollectorRuns(FrameScript_GetContext());
        }, &ran);
        printf("    collected inside execute inside as_own: finalizers ran %g, as secure code %g\n", Number("GC_RUNS"), Number("GC_SECURE"));
        CHECK(!ran && CollectorRuns(L) && Number("GC_RUNS") == 1 && Number("GC_SECURE") == 0);

        // Secure code removes a function whose global an addon has replaced: it stays secure, the global stays.
        CHECK(ExtensionTables::g_interface.register_function("TestTemp", TestTemp, nullptr) == 1);
        Run("TestTemp = function() return 'of the addon' end", "Addon");
        lua_tainted = nullptr;
        lua_taintexpected = 1;
        CHECK(ExtensionTables::g_interface.register_function("TestTemp", nullptr, nullptr) == 1);
        CHECK(!lua_tainted);
        lua_taintexpected = 0;
        Run("T_TEMP = TestTemp()");
        CHECK(String("T_TEMP") == "of the addon");
        Run("ERRS = T_ERRS");
    }

    Case("interface: execute");
    {
        Run("ProbeDo('execute'); T_EXECUTED = issecurevariable('PROBE_EXECUTED') and 1 or 0", "Addon");
        CHECK(Number("PROBE_EXECUTED") == 1 && Number("T_EXECUTED") == 1);
        printf("    %s\n", String("ERR").c_str());
        CHECK(Number("ERRS") == 2);
        CHECK(String("ERR").find("probe-execute-syntax") != std::string::npos);
    }

    Case("interface: event names and signals");
    {
        const char* names[] = { "FIRST_EVENT", nullptr, "THIRD_EVENT" };
        const char** asked = names;
        uint32_t count = 3;
        s_log.clear();
        ExtensionTables::EventNames(EXT_INTERFACE_GLUE, asked, count);
        CHECK(count == 6 && asked != names && asked[0] == names[0] && asked[1] == nullptr && asked[2] == names[2]);
        CHECK(count == 6 && !strcmp(asked[3], "PROBE_EVENT") && asked[4] == nullptr && !strcmp(asked[5], "PROBE_SECOND"));
        CHECK(Logged("names where=1 count=3 bad=0") == 1);
        FrameScript_CreateEvents(asked, count);
        CHECK(FrameScript_GetEventCount() == 6);
        Run("ProbeDo('index')");
        CHECK(Logged("index probe_event=3 hinted=3 second=5") == 1);

        lua_State* L = FrameScript_GetContext();
        {
            TestFrame frame;
            lua_newtable(L);
            frame.m_meta = luaL_ref(L, LUA_REGISTRYINDEX);
            Run("function T_ONEVENT(self, event, a, b) T_EVENT = event .. ' ' .. tostring(a) .. ' ' .. tostring(b) .. ' ' .. (issecure() and 'secure' or 'tainted'); T_EVENTS = (T_EVENTS or 0) + 1 end");
            lua_getglobal(L, "T_ONEVENT");
            frame.m_onEvent.m_luaRef = luaL_ref(L, LUA_REGISTRYINDEX);
            CHECK(frame.RegisterScriptEvent("PROBE_EVENT") == 1);
            CHECK(frame.RegisterScriptEvent("PROBE_SECOND") == 1);
            CHECK(frame.RegisterScriptEvent("") == 0);

            Run("T_INDEX = ProbeSignal('PROBE_EVENT', 12, 'twelve')");
            printf("    %s\n", String("T_EVENT").c_str());
            CHECK(Number("T_INDEX") == 3 && String("T_EVENT") == "PROBE_EVENT 12 twelve secure" && Number("T_EVENTS") == 1);
            Run("T_INDEX = ProbeSignal('probe_second')");
            CHECK(Number("T_INDEX") == 5 && String("T_EVENT") == "probe_second nil nil secure" && Number("T_EVENTS") == 2);
            Run("T_INDEX = ProbeSignal('NO_SUCH_EVENT', 1)");
            CHECK(Number("T_INDEX") == -1 && Number("T_EVENTS") == 2);
            // The wrong uses of signal_event reach no frame.
            Run("ProbeDo('wrong')");
            CHECK(Logged("ok event_index wrong arguments") == 1 && Logged("ok wrong uses leave the stack") == 1);
            CHECK(Number("T_EVENTS") == 2);
            // From a coroutine: the function gets the state of the coroutine, protect hands it over, an event
            // takes the context.
            Run("coroutine.wrap(function() ProbeDo('co-state') end)()");
            CHECK(Logged("ok a coroutine has its own state") == 1 && Logged("ok protect hands over the state it was given") == 1);
            CHECK(Number("T_EVENTS") == 3 && String("T_EVENT") == "PROBE_EVENT 77 nil secure");
            frame.UnregisterAllScriptEvents();
        }

        // Refused answers: the table of the client is created as it is, and a line says why.
        for (const char* bad : { "names-short", "names-moved", "names-null" }) {
            Run((std::string("ProbeDo('") + bad + "')").c_str());
            asked = names;
            count = 3;
            s_log.clear();
            ExtensionTables::EventNames(EXT_INTERFACE_GAME, asked, count);
            CHECK(asked == names && count == 3);
            CHECK(Logged("the event names of the extension host are refused") == 1);
        }

        // The game interface after the glue: its own table, other indexes.
        FrameScript_Flush();
        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        const char* gameNames[] = { "A", "B", "C", "D", "E" };
        asked = gameNames;
        count = 5;
        ExtensionTables::EventNames(EXT_INTERFACE_GAME, asked, count);
        CHECK(count == 8);
        FrameScript_CreateEvents(asked, count);
        s_log.clear();
        Run("ProbeDo('index')");
        CHECK(Logged("index probe_event=5 hinted=5 second=7") == 1);
    }

    Case("net: made-up messages through the dispatch of the client");
    {
        s_log.clear();
        CHECK(Message(client, unknown, sizeof(unknown), &read) == 1 && read == sizeof(unknown));
        CHECK(Logged("recv opcode=1311 time=77 size=3 first=10 last=30") == 1);
        CHECK(Message(client, dropped, sizeof(dropped), &read) == 0 && read == DROPPED);
        CHECK(Logged("recv opcode=1312 time=77 size=1 first=9 last=9") == 1);
        CHECK(Message(client, bare, sizeof(bare), &read) == 1 && read == 2);
        CHECK(Logged("recv opcode=1316 time=77 size=0 first=-1 last=-1") >= 1);
        // A message the client knows, one byte, no byte: never handed over. The cut ones come right after one that was
        // taken, whose number is what an unset one most likely holds.
        CHECK(Message(client, known, sizeof(known), &read) == 0);
        CHECK(Message(client, bare, sizeof(bare), &read) == 1);
        CHECK(Message(client, cut, sizeof(cut), &read) == 0);
        CHECK(Message(client, bare, sizeof(bare), &read) == 1);
        CHECK(Message(client, cut, 0, &read) == 0);
        CHECK(Logged("recv ") == 5);
        PrintLog("recv ");

        Run("ProbeDo('net')");
        CHECK(Logged("net first=1311 connected=0 send=0") == 1);
        ExtensionTables::CharacterCreate();
        CHECK(Logged("create 1 sent=0") == 1);
        Run("ProbeDo('net-off')");
        CHECK(!NetClient::s_unknownMessageHandler && !ExtensionTables::g_characterCreate);
        CHECK(Message(client, unknown, sizeof(unknown), &read) == 0 && read == DROPPED);
        ExtensionTables::CharacterCreate();
        CHECK(Logged("recv ") == 5 && Logged("create ") == 1);
        Run("ProbeDo('net-on')");
        CHECK(Message(client, unknown, sizeof(unknown), &read) == 1);

        // Long messages through the reading of the connection: a size on two bytes up to 0x7FFF, on three above.
        SOCKET writer = INVALID_SOCKET;
        SOCKET reader = INVALID_SOCKET;
        CHECK(SocketPair(writer, reader));
        WowConnection* connection = new WowConnection(static_cast<int32_t>(reader), nullptr, client);
        client->m_serverConnection = connection;
        client->m_netEventQueue = new NETEVENTQUEUE(client);
        client->m_netState = NS_CONNECTED;

        for (uint32_t size : { 0x7FFEu, 0x7FFFu, 0x8000u, 65600u }) {
            int events = 0;
            std::string line = LongMessage(client, connection, writer, size, &events);
            printf("    %u bytes: %d message, expected %s\n", size, events, line.c_str());
            CHECK(events == 1 && Logged(line.c_str()) == 1);
        }

        PrintLog("recv-big");
        // Connected, a body too long for a size on two bytes is refused before anything is built. Only the state of
        // the network client is read for it.
        g_clientConnection = reinterpret_cast<ClientConnection*>(client);
        Run("ProbeDo('send-long')");
        CHECK(Logged("ok a body above EXT_NET_SEND_MAX is not sent") == 1);
        g_clientConnection = nullptr;
        client->m_netState = NS_INITIALIZED;
        client->m_serverConnection = nullptr;
    }

    SArchive* archive = nullptr;

    Case("files: a folder opened as an archive, the resolver of names, the code of the interface");
    {
        int32_t opened = SFile::OpenArchive("archive.MPQ", 100, 0, &archive);
        CHECK(opened && archive);
        s_log.clear();
        Run("ProbeDo('files')");
        PrintLog("read ");
        PrintLog("bytes ");
        char expected[160];
        uint32_t sum = 0;

        for (const char* at = s_tocBytes; *at; at++) {
            sum = sum * 31 + static_cast<uint8_t>(*at);
        }

        snprintf(expected, sizeof(expected), "bytes toc size=%u sum=%08x", static_cast<unsigned>(strlen(s_tocBytes)), static_cast<unsigned>(sum));
        CHECK(Logged(expected) == 1);
        snprintf(expected, sizeof(expected), "size=%u sum=%08x", static_cast<unsigned>(strlen(s_tocBytes)), static_cast<unsigned>(sum));
        // The same bytes by its name, raw, by the alias, and by a name resolved from inside the resolver.
        CHECK(Logged(expected) == 4 && Logged("bytes toc-raw") == 1 && Logged("bytes alias size") == 1 && Logged("bytes again") == 1);
        CHECK(Logged("read toc status=0 exists=1") == 1 && Logged("read toc-raw status=0 exists=1") == 1);
        CHECK(Logged("read small status=2 exists=1") == 1 && Logged("bytes small") == 0);
        CHECK(Logged("read none status=1 exists=0") == 1);
        CHECK(Logged("read alias status=0 exists=1") == 1);
        CHECK(Logged("read alias-raw status=1 exists=0") == 1);
        // The code of the interface: its loose file is not read, by its name or by the name the resolver gave.
        CHECK(Logged("read code status=1 exists=0") == 1 && Logged("bytes code") == 0);
        CHECK(Logged("read empty status=1 exists=0") == 1);
        CHECK(Logged("read again status=0 exists=1") == 1);
        CHECK(Logged("ok files null arguments") == 1);

        // The file layer itself, as the client calls it.
        CHECK(SFile::FileExists("Probe\\Alias.txt") && SFile::FileExistsEx("Probe\\Alias.txt", 0) && SFile::FileExistsInArchives("Probe\\Alias.txt"));
        CHECK(!SFile::FileExists("Interface\\GlueXML\\ProbeCode.lua") && !SFile::FileExistsEx("Interface\\GlueXML\\ProbeCode.lua", 1));
        void* data = nullptr;
        uint32_t size = 0;
        CHECK(SFile::ReadFile(nullptr, "Probe\\Alias.txt", &data, &size, 0, 1, nullptr) && size == strlen(s_tocBytes) && !memcmp(data, s_tocBytes, size));

        if (data) {
            SFile::Unload(data);
        }

        CHECK(!SFile::ReadFile(nullptr, "Interface\\GlueXML\\ProbeCode.lua", &data, &size, 0, 1, nullptr));
        Run("ProbeDo('resolver-off')");
        CHECK(!SFile::FileExists("Probe\\Alias.txt") && SFile::FileExists("Interface\\GlueXML\\GlueXML.toc"));
        Run("ProbeDo('resolver-on')");
        CHECK(SFile::FileExists("Probe\\Alias.txt"));

        // Whatever the case of a name, and on any thread, as the programs of the ground are read. The client does not look
        // for loose files unless it is asked to.
        SFile::EnableDirectAccess(0);
        const auto holds = [](const char* name, const char* text) {
            std::vector<std::byte> bytes;
            return GxVk::ReadGameFile(name, 100, bytes) && bytes.size() == strlen(text) && !memcmp(bytes.data(), text, bytes.size());
        };
        CHECK(holds("Shaders\\Pixel\\dx_6_0\\madeup.bls", "in the folder of an archive"));
        CHECK(holds("Shaders\\Vertex\\dx_6_0\\madeup.bls", "loose"));
        CHECK(!holds("Shaders\\Pixel\\dx_6_0\\madeup2.bls", ""));
        bool onThread = false;
        std::thread([&] { onThread = holds("SHADERS\\pixel\\DX_6_0\\Madeup.bls", "in the folder of an archive") && holds("shaders\\vertex\\dx_6_0\\madeup.BLS", "loose"); }).join();
        CHECK(onThread);
        std::vector<std::byte> tooMany(3);
        CHECK(!GxVk::ReadGameFile("Shaders\\Vertex\\dx_6_0\\madeup.bls", 4, tooMany) && tooMany.empty() && GxVk::ReadGameFile("Shaders\\Vertex\\dx_6_0\\madeup.bls", 5, tooMany));

        // An archive on a damaged disk: a file that cannot be read is one the client goes without, on any thread, and it runs on.
        SArchive* damaged = nullptr;
        WriteDamagedArchive("damaged.MPQ");
        CHECK(SFile::OpenArchive("damaged.MPQ", 101, 0, &damaged) && damaged);
        int failed = 0;
        bool good = false;
        std::thread([&] {
            for (const char* name : { "Damaged\\Compressed.bls", "Damaged\\Beyond.bls" }) {
                std::vector<std::byte> bytes(7);
                failed += SFile::FileExists(name) && !GxVk::ReadGameFile(name, 1u << 20, bytes) && bytes.empty();
            }

            good = holds("damaged\\WHOLE.bls", "whole");
        }).join();
        CHECK(failed == 2);
        CHECK(good && holds("Damaged\\Whole.bls", "whole"));
        SFile::CloseArchive(damaged);
        SFile::EnableDirectAccess(1);

        // Two threads in the resolver at once, while the main thread takes it away and puts it back.
        static volatile LONG stop;
        static volatile LONG found;
        stop = 0;
        found = 0;
        HANDLE threads[2];

        for (HANDLE& thread : threads) {
            thread = CreateThread(nullptr, 0, [](void*) -> DWORD {
                while (!stop) {
                    if (SFile::FileExists("Probe\\Alias.txt")) {
                        InterlockedIncrement(&found);
                    }
                }

                return 0;
            }, nullptr, 0, nullptr);
        }

        for (int i = 0; i < 200; i++) {
            Run("ProbeDo('resolver-off')");
            Run("ProbeDo('resolver-on')");
        }

        Sleep(50);
        stop = 1;
        WaitForMultipleObjects(2, threads, TRUE, 10000);
        CloseHandle(threads[0]);
        CloseHandle(threads[1]);
        printf("    two threads found the alias %ld times\n", static_cast<long>(found));
        CHECK(found > 0);
        CHECK(Logged("FAIL") == 0);
    }

    Case("files: the provider of files that are in no archive");
    {
        CHECK(!SFile::FileExists("Probe\\Given.txt"));
        s_log.clear();
        Run("ProbeDo('provider-on')");
        Run("ProbeDo('provided')");
        PrintLog("read ");
        CHECK(Logged("read given status=0 exists=1") == 1 && Logged("bytes given size=10") == 1);
        CHECK(Logged("read given-raw status=1 exists=0") == 1);
        CHECK(Logged("read given-small status=2 exists=1") == 1 && Logged("bytes given-small") == 0);
        CHECK(Logged("read renamed status=0 exists=1") == 1 && Logged("bytes renamed size=10") == 1);
        CHECK(Logged("read hollow status=0 exists=1") == 1 && Logged("bytes hollow") == 0);
        CHECK(Logged("read refused status=1 exists=0") == 1 && Logged("bytes refused") == 0);
        CHECK(Logged("read within status=1 exists=0") == 1);
        CHECK(Logged("read toc-kept status=0 exists=1") == 1 && Logged("read alias-kept status=0 exists=1") == 1);
        // Two questions each for given, given-small, renamed, hollow, refused and within; none for the raw name and the code.
        CHECK(Logged("provides 12") == 1);

        // The file layer itself: parts, places, the end, and a file read into memory when it is opened.
        CHECK(SFile::FileExists("Probe\\Given.txt") && SFile::FileExistsEx("Probe\\Given.txt", 0) && SFile::FileExistsInArchives("Probe\\Given.txt"));

        for (const uint32_t flags : { 0u, 1u, 0x20000u }) {
            SFileImpl* file = nullptr;
            char part[16] = {};
            uint32_t read = 0;
            uint32_t high = 1;
            CHECK(SFile::OpenEx(nullptr, "Probe\\Given.txt", flags, &file) && file);
            CHECK(SFileGetFileSize(file, &high) == 10 && high == 0);
            CHECK(SFileReadFile(file, part, 4, &read, nullptr, 0) && read == 4 && !memcmp(part, "0123", 4));
            CHECK(SFile::SetFilePointer(file, 2, nullptr, 1) == 6 && SFileReadFile(file, part, 4, &read, nullptr, 0) && !memcmp(part, "6789", 4));
            CHECK(!SFileReadFile(file, part, 1, &read, nullptr, 0) && read == 0);
            CHECK(SFile::SetFilePointer(file, -3, nullptr, 2) == 7 && !SFileReadFile(file, part, 16, &read, nullptr, 0) && read == 3 && !memcmp(part, "789", 3));
            CHECK(SFile::SetFilePointer(file, -99, nullptr, 1) == 0 && SFileReadFile(file, part, 10, &read, nullptr, 0) && read == 10);
            CHECK(SFile::FileIsLocal(file, 6) == SFILE_LOCAL_YES && SFile::MakeFileLocal(file, 1, true));
            char name[64];
            SFile::GetActualFileName(file, name, sizeof(name));
            CHECK(!strcmp(name, "Probe\\Given.txt"));
            CHECK(SFileCloseFile(file));
            CHECK(SFile::OpenEx(nullptr, "Probe\\Hollow.txt", flags, &file) && file && SFileGetFileSize(file, nullptr) == 0);
            CHECK(SFileReadFile(file, part, 0, &read, nullptr, 0) && !SFileReadFile(file, part, 1, &read, nullptr, 0) && read == 0);
            CHECK(SFile::SetFilePointer(file, 0, nullptr, 0) == 0 && SFileCloseFile(file));
        }

        void* data = nullptr;
        uint32_t size = 0;
        CHECK(SFile::ReadFile(nullptr, "Probe\\Given.txt", &data, &size, 1, 1, nullptr) && size == 10 && !strcmp(static_cast<char*>(data), "0123456789"));

        if (data) {
            SFile::Unload(data);
        }

        // Two threads read the file while the main thread takes the provider away and puts it back.
        static volatile LONG stop;
        static volatile LONG found;
        static volatile LONG wrong;
        stop = 0;
        found = 0;
        wrong = 0;
        HANDLE threads[2];

        for (HANDLE& thread : threads) {
            thread = CreateThread(nullptr, 0, [](void*) -> DWORD {
                while (!stop) {
                    void* bytes = nullptr;
                    uint32_t count = 0;

                    if (SFile::ReadFile(nullptr, "Probe\\Given.txt", &bytes, &count, 0, 1, nullptr)) {
                        InterlockedIncrement(count == 10 && !memcmp(bytes, "0123456789", 10) ? &found : &wrong);
                        SFile::Unload(bytes);
                    }
                }

                return 0;
            }, nullptr, 0, nullptr);
        }

        for (int i = 0; i < 200; i++) {
            Run("ProbeDo('provider-off')");
            CHECK(!SFile::FileExists("Probe\\Given.txt"));
            Run("ProbeDo('provider-on')");
        }

        Sleep(50);
        stop = 1;
        CHECK(WaitForMultipleObjects(2, threads, TRUE, 10000) == WAIT_OBJECT_0);
        CloseHandle(threads[0]);
        CloseHandle(threads[1]);
        printf("    two threads read the file %ld times\n", static_cast<long>(found));
        CHECK(found > 0 && wrong == 0);

        // One provider replaced by another: only the new one is asked. It wins over the disk, and has no say in a named archive.
        auto holds = [](const char* name, const char* bytes) {
            void* got = nullptr;
            uint32_t count = 0;
            bool same = SFile::ReadFile(nullptr, name, &got, &count, 0, 1, nullptr) && count == strlen(bytes) && !memcmp(got, bytes, count);

            if (got) {
                SFile::Unload(got);
            }

            return same;
        };

        CHECK(holds("Probe\\Loose.lua", "LOOSE = 1") && holds("Probe\\Given.txt", "0123456789"));
        Run("ProbeDo('provider-other'); ProbeDo('provider-counts')");
        s_log.clear();
        CHECK(holds("Probe\\Loose.lua", "other") && holds("Probe\\Given.txt", "other") && holds("PROBE\\GIVEN.TXT", "other"));
        SFileImpl* named = nullptr;
        CHECK(!SFile::OpenEx(archive, "Probe\\Given.txt", 0, &named) && !named);
        Run("ProbeDo('provider-counts')");
        CHECK(Logged("provider counts 0 3") == 1);
        Run("ProbeDo('provider-off')");
        CHECK(holds("Probe\\Loose.lua", "LOOSE = 1") && !SFile::FileExists("Probe\\Given.txt"));
        Run("ProbeDo('provider-counts')");
        CHECK(Logged("provider counts 0 0") == 1);
        Run("ProbeDo('provider-on')");
        CHECK(Logged("FAIL") == 0);
        // Left in place: the client forgets it when it closes.
    }

    Case("a step of the collector that is due, and a finalizer that raises, inside the functions that allocate");
    {
        lua_State* L = FrameScript_GetContext();
        const ext_lua_api& lua = ExtensionTables::g_lua;
        const ext_widgets_api& widgets = ExtensionTables::g_widgets;
        const char* raises = "GcCount() error('finalizer raised')";
        FrameScript_RegisterFunction("GcCount", ClientGcCount);
        FrameScript_RegisterFunction("GcWork", ClientGcWork);
        Run("ERR, ERRS = nil, 0; GC_KEPT = 0; function GcKept() GC_KEPT = GC_KEPT + 1 end; function GcAlloc() local t = {} end");
        TestMetaTables();

        // Objects without a script table: `push` has one to make for each.
        TestObject* child = new TestObject();
        child->SetName("GcObject");
        uint64_t widget = WidgetOfGlobal("GcObject");
        std::vector<TestObject*> owners;
        auto fresh = [&]() {
            owners.push_back(new TestObject());
            child->m_owner = owners.back();
            return widgets.parent(widget);
        };

        // The first call of a kept function in this context: the closure the client calls through is made in it.
        uint64_t kept = KeepGlobal("GcKept");
        s_gcRan = 0;
        CHECK(Arm(L, raises));
        Quiet found = QuietNow(L);
        int first = lua.call_function(kept, nullptr, nullptr);
        Quiet left = QuietNow(L);
        printf("    call_function, the first of the context: %d, the function ran %g, finalizers %d, errors to the handler %g: %s\n", first, Number("GC_KEPT"), s_gcRan, Number("ERRS"), String("ERR").c_str());
        // No finalizer ran while the call was prepared: the function was called. Lua looks at the collector as a
        // call returns, inside the protected call: the finalizer raised there, an error of the call as any other.
        CHECK(first == 0 && Number("GC_KEPT") == 1 && s_gcRan == 1 && Number("ERRS") == 1 && String("ERR").find("finalizer raised") != std::string::npos);
        CHECK(found.ci == left.ci && found.calls == left.calls && found.top == left.top && SameTaint(found.taint, left.taint));
        Run("ERR, ERRS = nil, 0");

        uint64_t parent = fresh();
        Armed("push, a script table to make", raises, [&]() {
            CHECK(widgets.push(L, parent) == 1 && widgets.from_script(L, -1) == parent);
            lua_settop(L, -2);
        });

        uint64_t made = 0;
        lua_getglobal(L, "GcKept");
        Armed("keep_function", raises, [&]() {
            made = lua.keep_function(L, -1);
            CHECK(made != 0);
        });
        lua_settop(L, 0);
        Armed("drop_function", raises, [&]() {
            lua.drop_function(made);
        });
        CHECK(lua.call_function(made, nullptr, nullptr) == 0);
        Armed("register_function", raises, [&]() {
            CHECK(ExtensionTables::g_interface.register_function("GcMade", TestTemp, nullptr) == 1);
        });
        Armed("register_function, to remove", raises, [&]() {
            CHECK(ExtensionTables::g_interface.register_function("GcMade", nullptr, nullptr) == 1);
        });
        lua_getglobal(L, "GcObject");
        Armed("from_script, parent, alive", raises, [&]() {
            CHECK(widgets.from_script(L, -1) == widget && widgets.parent(widget) != 0 && widgets.alive(widget) == 1);
        });
        lua_settop(L, 0);

        // A layout that is pending: the client pushes names for the script of a size that changes, outside any
        // protected call.
        TestRegion* top = new TestRegion();
        top->m_rect = { 0.0f, 0.0f, 0.75f, 1.0f };
        top->m_layoutFlags |= CLayoutFrame::LAYOUT_RECT_VALID;
        TestRegion* region = new TestRegion();
        region->SetName("GcRegion");
        uint64_t regionWidget = WidgetOfGlobal("GcRegion");
        region->SetPoint(FRAMEPOINT_BOTTOMLEFT, top, FRAMEPOINT_BOTTOMLEFT, 0.125f, 0.0625f, 0);
        region->SetWidth(0.3f);
        region->SetHeight(0.11f);
        region->m_onSize = [](TestRegion*) {
            lua_State* context = FrameScript_GetContext();
            lua_pushstring(context, "a name the client pushes before the script of a size that changed");
            lua_settop(context, -2);
        };
        CHECK(region->IsResizePending());
        Armed("rect, a layout that is pending", raises, [&]() {
            float rect[4] = { 7, 7, 7, 7 };
            CHECK(widgets.rect(regionWidget, &rect[0], &rect[1], &rect[2], &rect[3]) == 1 && rect[2] > 0 && region->m_sized == 1);
        });
        region->m_onSize = nullptr;

        // Nested: inside as_own, inside protect, on a coroutine.
        GcPush own = { fresh(), 0, false };
        Armed("push inside as_own", raises, [&]() {
            lua.as_own(GcPushOwn, &own);
            CHECK(own.result == 1);
        });
        GcPush guarded = { fresh(), 0, false };
        // Inside protect the push is as quiet. The protected call itself looks at the collector as `fn` returns:
        // the finalizer raises there, and protect answers it as the error of `fn`.
        s_gcRan = 0;
        CHECK(Arm(L, raises));
        found = QuietNow(L);
        int answer = lua.protect(L, 0, GcPushProtected, &guarded);
        CHECK(guarded.result == 1 && guarded.quiet && answer == -1 && s_gcRan == 1 && lua_type(L, -1) == LUA_TSTRING && strstr(lua_tostring(L, -1), "finalizer raised"));
        lua_settop(L, 0);
        left = QuietNow(L);
        CHECK(found.ci == left.ci && found.calls == left.calls && found.top == left.top && SameTaint(found.taint, left.taint));
        lua_State* co = lua_newthread(L);
        lua_getglobal(co, "GcKept");
        CallInfo* coFrame = co->ci;
        uint64_t coParent = fresh();
        uint64_t coKept = 0;
        Armed("push and keep_function on a coroutine", raises, [&]() {
            coKept = lua.keep_function(co, 1);
            CHECK(coKept != 0 && widgets.push(co, coParent) == 1 && lua_gettop(co) == 2 && widgets.from_script(co, 2) == coParent && co->ci == coFrame);
            lua_settop(co, 1);
        });
        lua_settop(L, 0);
        CHECK(lua.call_function(coKept, nullptr, nullptr) == 1 && Number("GC_KEPT") == 2);

        // A finalizer that calls the tables itself, from inside the step of the collector: each works, and leaves
        // the threshold the collector set for its finalizer.
        s_gcParent = fresh();
        s_gcWork = {};
        s_gcRan = 0;
        CHECK(Arm(L, "GcCount() GcWork(function() GC_KEPT = GC_KEPT + 10 end)"));
        Fire();
        printf("    a finalizer calls the tables: ran %d, kept %d, registered %d, pushed %d, threshold %s, frames %s\n", s_gcWork.ran, s_gcWork.kept != 0, s_gcWork.registered, s_gcWork.pushed, s_gcWork.threshold ? "same" : "MOVED", s_gcWork.frames ? "same" : "MOVED");
        CHECK(s_gcRan == 1 && s_gcWork.ran && s_gcWork.kept != 0 && s_gcWork.registered == 1 && s_gcWork.pushed == 1 && s_gcWork.threshold && s_gcWork.frames && CollectorRuns(L));
        CHECK(lua.call_function(s_gcWork.kept, nullptr, nullptr) == 1 && Number("GC_KEPT") == 12);
        ExtensionTables::g_interface.register_function("GcMade", nullptr, nullptr);
        CHECK(Number("ERRS") != -12345);

        // call_function lets the collector run while the script runs: a finalizer runs during the call.
        uint64_t allocates = KeepGlobal("GcAlloc");
        s_gcRan = 0;
        CHECK(Arm(L, "GcCount()"));
        CHECK(lua.call_function(allocates, nullptr, nullptr) == 1 && s_gcRan == 1);
        // One that raises there is an error of the call: 0, through the error handler, all else as found.
        Run("ERR, ERRS = nil, 0");
        s_gcRan = 0;
        CHECK(Arm(L, raises));
        Quiet before = QuietNow(L);
        int result = lua.call_function(allocates, nullptr, nullptr);
        Quiet after = QuietNow(L);
        CHECK(result == 0 && s_gcRan == 1 && before.ci == after.ci && before.calls == after.calls && before.top == after.top && SameTaint(before.taint, after.taint));
        printf("    a finalizer that raises during the script: %d, %s\n", result, String("ERR").c_str());
        CHECK(Number("ERRS") == 1 && String("ERR").find("finalizer raised") != std::string::npos);

        for (TestObject* owner : owners) {
            delete owner;
        }

        delete child;
        delete region;
        delete top;
        lua.drop_function(kept);
        lua.drop_function(coKept);
        lua.drop_function(allocates);
        lua.drop_function(s_gcWork.kept);
        Run("collectgarbage(); ERR, ERRS = nil, nil");
        CHECK(lua_gettop(L) == 0 && CollectorRuns(L) && !lua_tainted);
    }

    Case("lua: values that can be called, the very value kept, values forwarded");
    {
        lua_State* L = FrameScript_GetContext();
        const ext_lua_api& lua = ExtensionTables::g_lua;
        FrameScript_RegisterFunction("ArgTaints", ClientArgTaints);
        FrameScript_RegisterFunction("ArgText", ClientArgText);
        Run("ERR, ERRS = nil, 0\n"
            "F_FN = function(a) F_CALLED = 'function ' .. tostring(a) end\n"
            "F_TABLE = setmetatable({}, { __call = function(self, a) F_CALLED = 'table ' .. tostring(self == F_TABLE) .. ' ' .. tostring(a) end })\n"
            "F_UD = newproxy(true); getmetatable(F_UD).__call = function(self, a) F_CALLED = 'userdata ' .. tostring(self == F_UD) .. ' ' .. tostring(a) end\n"
            "F_HIDDEN = setmetatable({}, { __call = function(self, a) F_CALLED = 'hidden ' .. tostring(a) end, __metatable = false })\n"
            "F_PLAIN = setmetatable({}, {}); F_NUMBER = setmetatable({}, { __call = 5 }); F_BARE = {}; F_TEXT = 'text'; F_PROXY = newproxy()\n"
            "local function make() return function() end end; F_A = make(); F_B = make()\n"
            "function FSee(...) F_TAINTS = ArgTaints(...); F_N = select('#', ...); F_ARGS = ArgText(...); F_SAME = select('#', ...) > 0 and select(F_N, ...) == F_TABLE end\n"
            "function FSum(...) local sum = 0; for i = 1, select('#', ...) do sum = sum + select(i, ...) end; F_N = select('#', ...); F_SUM = sum end\n"
            "function FErr(...) error('forward raised ' .. select('#', ...)) end");

        // The three kinds of value that can be called, a metatable hidden from the scripts, and what cannot be called.
        uint64_t function = KeepGlobal("F_FN");
        uint64_t table = KeepGlobal("F_TABLE");
        uint64_t userdata = KeepGlobal("F_UD");
        uint64_t hidden = KeepGlobal("F_HIDDEN");
        CHECK(function && table && userdata && hidden);
        CHECK(!KeepGlobal("F_PLAIN") && !KeepGlobal("F_NUMBER") && !KeepGlobal("F_BARE") && !KeepGlobal("F_TEXT") && !KeepGlobal("F_PROXY") && !KeepGlobal("F_NO_SUCH"));
        CHECK(WatchedCall(function, PushTwo, nullptr) == 1 && String("F_CALLED") == "function 7");
        CHECK(WatchedCall(table, PushTwo, nullptr) == 1 && String("F_CALLED") == "table true 7");
        CHECK(WatchedCall(userdata, PushTwo, nullptr) == 1 && String("F_CALLED") == "userdata true 7");
        CHECK(WatchedCall(hidden, PushTwo, nullptr) == 1 && String("F_CALLED") == "hidden 7");
        printf("    kept and called: a function, a table, a userdata, a table with a hidden metatable (%s)\n", String("F_CALLED").c_str());
        // Its __call gone: an error of the call as any other.
        Run("getmetatable(F_TABLE).__call = nil");
        CHECK(WatchedCall(table, PushTwo, nullptr) == 0 && Number("ERRS") == 1 && String("ERR").find("attempt to call") != std::string::npos);
        printf("    __call gone: %s\n", String("ERR").c_str());
        Run("ERR, ERRS = nil, 0");

        // The very value kept.
        uint64_t closure = KeepGlobal("F_A");
        Watch before = WatchNow();
        lua_getglobal(L, "F_A");
        lua_getglobal(L, "F_B");
        lua_getglobal(L, "F_TABLE");
        lua_getglobal(L, "F_UD");
        CHECK(lua.is_function(closure, L, 1) == 1 && lua.is_function(closure, L, -4) == 1 && lua.is_function(closure, L, 2) == 0 && lua.is_function(closure, L, 3) == 0);
        CHECK(lua.is_function(table, L, 3) == 1 && lua.is_function(userdata, L, 4) == 1 && lua.is_function(table, L, 4) == 0 && lua.is_function(hidden, L, 3) == 0);
        CHECK(lua.is_function(0, L, 1) == 0 && lua.is_function(closure + 1000, L, 1) == 0 && lua.is_function(closure ^ (uint64_t(1) << 24), L, 1) == 0);
        CHECK(lua.is_function(closure, nullptr, 1) == 0 && lua.is_function(closure, L, 0) == 0 && lua.is_function(closure, L, 5) == 0 && lua.is_function(closure, L, -5) == 0 && lua.is_function(closure, L, LUA_GLOBALSINDEX) == 0);
        lua_State* co = lua_newthread(L);
        lua_getglobal(co, "F_A");
        CHECK(lua.is_function(closure, co, 1) == 1 && lua.is_function(table, co, 1) == 0 && lua_gettop(co) == 1);
        lua_settop(L, 0);
        // A tainted copy of the value, read by code that can be tainted: the code stays clean.
        Run("F_TAINTED = F_A", "AddonT");
        lua_getglobal(L, "F_TAINTED");
        lua_tainted = nullptr;
        lua_taintexpected = 1;
        CHECK((L->top - 1)->taint != nullptr && lua.is_function(closure, L, -1) == 1 && !lua_tainted && lua_gettop(L) == 1);
        lua_taintexpected = 0;
        lua_settop(L, 0);
        CHECK(Same(before, WatchNow()));
        Run("F_IS = tostring(ProbeIs(" + std::to_string(closure) + ", F_A)) .. tostring(ProbeIs(" + std::to_string(closure) + ", F_B)) .. tostring(coroutine.wrap(function() return ProbeIs(" + std::to_string(closure) + ", F_A) end)())");
        CHECK(String("F_IS") == "truefalsetrue");
        lua.drop_function(closure);
        lua_getglobal(L, "F_A");
        CHECK(lua.is_function(closure, L, 1) == 0);
        lua_settop(L, 0);

        // Values forwarded: none, one, with and without `push`, nil in the middle and at the end.
        uint64_t see = KeepGlobal("FSee");
        CHECK(WatchedForward(see, nullptr, L, 1) == 1 && Number("F_N") == 0 && String("F_ARGS") == "");
        CHECK(WatchedForward(see, PushTwo, L, 1) == 1 && Number("F_N") == 2 && String("F_ARGS") == "7,12");
        lua_pushnumber(L, 5);
        CHECK(WatchedForward(see, nullptr, L, 1) == 1 && String("F_ARGS") == "5" && lua_tonumber(L, 1) == 5);
        CHECK(WatchedForward(see, PushTwo, L, 1) == 1 && String("F_ARGS") == "7,12,5");
        CHECK(WatchedForward(see, nullptr, L, 2) == 1 && Number("F_N") == 0 && WatchedForward(see, nullptr, L, 9) == 1 && Number("F_N") == 0);
        lua_pushnil(L);
        lua_pushstring(L, "x");
        lua_pushnil(L);
        CHECK(WatchedForward(see, nullptr, L, 1) == 1 && Number("F_N") == 4 && String("F_ARGS") == "5,nil,x,nil");
        CHECK(WatchedForward(see, PushTwo, L, 2) == 1 && Number("F_N") == 5 && String("F_ARGS") == "7,12,nil,x,nil");
        CHECK(lua_gettop(L) == 4 && lua_tonumber(L, 1) == 5 && lua_type(L, 2) == LUA_TNIL && !strcmp(lua_tostring(L, 3), "x") && lua_type(L, 4) == LUA_TNIL);
        // The same table, not a copy of it.
        lua_getglobal(L, "F_TABLE");
        CHECK(WatchedForward(see, nullptr, L, 4) == 1 && Number("F_N") == 2 && String("F_ARGS") == "nil,table" && String("F_SAME") == "boolean");
        Run("F_SAME_TEXT = tostring(F_SAME)");
        CHECK(String("F_SAME_TEXT") == "true");
        // Wrong uses: nothing is called.
        Run("F_N = -1");
        CHECK(lua.forward_function(see, nullptr, nullptr, nullptr, 1) == 0 && lua.forward_function(see, nullptr, nullptr, L, 0) == 0 && lua.forward_function(see, nullptr, nullptr, L, -1) == 0 && lua.forward_function(0, nullptr, nullptr, L, 1) == 0);
        void* pool = luaM_initPool();
        lua_State* other = lua_newstate(luaM_reallocPool, pool, 0);
        lua_pushnumber(other, 1);
        CHECK(lua.forward_function(see, nullptr, nullptr, other, 1) == 0 && lua.is_function(see, other, 1) == 0 && lua_gettop(other) == 1);
        lua_close(other);
        luaM_freePool(pool);
        CHECK(Number("F_N") == -1 && lua_gettop(L) == 5);
        lua_settop(L, 0);

        // One tainted value among clean ones: the function is told which, the others and the code stay clean.
        FrameScript_RegisterFunction("SeeTaints", ClientSeeTaints);
        uint64_t taints = KeepGlobal("SeeTaints");
        lua_pushnumber(L, 1);
        lua_pushnumber(L, 2);
        lua_pushnumber(L, 3);
        lua_settaint(L, 2, "AddonT");
        lua_tainted = nullptr;
        lua_taintexpected = 1;
        int result = lua.forward_function(taints, PushTwo, nullptr, L, 1);
        const char* after = lua_tainted;
        int seen = lua.forward_function(see, PushTwo, nullptr, L, 1);
        lua_taintexpected = 0;
        lua_tainted = nullptr;
        // A script that reads the tainted one becomes tainted, and what it copies from there on with it: that is
        // the reading of Lua, not the copy.
        printf("    one tainted value among three, after two pushed: the function is given %s, the code is %s after; a script that reads them in turn sees %s\n", s_argTaints.c_str(), after ? after : "clean", String("F_TAINTS").c_str());
        CHECK(result == 1 && !after && s_argTaints == "none,none,none,AddonT,none" && seen == 1 && String("F_ARGS") == "7,12,1,2,3");
        CHECK(lua_gettop(L) == 3 && !(L->base)->taint && (L->base + 1)->taint && !strcmp((L->base + 1)->taint, "AddonT") && !(L->base + 2)->taint);
        lua_settop(L, 0);

        // Two hundred values.
        uint64_t sum = KeepGlobal("FSum");
        CHECK(lua_checkstack(L, 200));

        for (int i = 1; i <= 200; i++) {
            lua_pushnumber(L, i);
        }

        CHECK(WatchedForward(sum, nullptr, L, 1) == 1 && Number("F_N") == 200 && Number("F_SUM") == 20100);
        CHECK(WatchedForward(sum, PushTwo, L, 101) == 1 && Number("F_N") == 102 && Number("F_SUM") == 15050 + 19);
        CHECK(lua_gettop(L) == 200 && lua_tonumber(L, 1) == 1 && lua_tonumber(L, 200) == 200);
        lua_settop(L, 0);

        // From a coroutine, by the host and by a script.
        co = lua_newthread(L);
        lua_pushstring(co, "a");
        lua_pushnil(co);
        lua_pushstring(co, "c");
        lua_settaint(co, 3, "AddonT");
        CHECK(WatchedForward(taints, PushTwo, co, 1) == 1 && s_argTaints == "none,none,none,none,AddonT");
        CHECK(WatchedForward(see, PushTwo, co, 1) == 1 && String("F_ARGS") == "7,12,a,nil,c");
        CHECK(lua_gettop(co) == 3 && !strcmp(lua_tostring(co, 1), "a") && lua_type(co, 2) == LUA_TNIL && !strcmp((co->base + 2)->taint, "AddonT") && !lua_tainted);
        lua_settop(L, 0);
        Run("F_R = coroutine.wrap(function(...) return ProbeForward(" + std::to_string(see) + ", true, ...) end)('a', nil, 'c', nil)");
        CHECK(Number("F_R") == 1 && Number("F_N") == 6 && String("F_ARGS") == "7,12,a,nil,c,nil");
        Run("F_R = ProbeForward(" + std::to_string(see) + ", false, 'b', nil)");
        CHECK(Number("F_R") == 1 && String("F_ARGS") == "b,nil");

        // An error in the function: 0 through the error handler, `from` as found.
        uint64_t raises = KeepGlobal("FErr");
        lua_pushnumber(L, 1);
        lua_pushnil(L);
        lua_settaint(L, 1, "AddonT");
        CHECK(WatchedForward(raises, PushTwo, L, 1) == 0 && Number("ERRS") == 1 && String("ERR").find("forward raised 4") != std::string::npos);
        CHECK(lua_gettop(L) == 2 && lua_tonumber(L, 1) == 1 && !strcmp((L->base)->taint, "AddonT") && lua_type(L, 2) == LUA_TNIL);
        lua_settop(L, 0);
        Run("ERR, ERRS = nil, 0");

        // The function drops itself while it runs with forwarded values.
        Run("function FDrop(...) ProbeDrop(F_DROP); F_N = select('#', ...) end");
        uint64_t drops = KeepGlobal("FDrop");
        lua_pushnumber(L, static_cast<double>(drops));
        lua_setglobal(L, "F_DROP");
        lua_pushnumber(L, 1);
        CHECK(WatchedForward(drops, nullptr, L, 1) == 1 && Number("F_N") == 1 && lua.forward_function(drops, nullptr, nullptr, L, 1) == 0);
        lua_settop(L, 0);

        // No room on the stack of the context for the values: nothing is called.
        co = lua_newthread(L);
        CHECK(lua_checkstack(co, LUAI_MAXCSTACK - 4));

        for (int i = 0; i < LUAI_MAXCSTACK - 4; i++) {
            lua_pushnumber(co, i);
        }

        Run("F_N = -1");
        CHECK(WatchedForward(see, nullptr, co, 1) == 0 && Number("F_N") == -1 && Number("ERRS") == 0 && lua_gettop(co) == LUAI_MAXCSTACK - 4);
        // One that fits.
        CHECK(WatchedForward(sum, nullptr, co, LUAI_MAXCSTACK - 4 - 999) == 1 && Number("F_N") == 1000);
        lua_settop(L, 0);

        for (uint64_t kept : { function, table, userdata, hidden, see, sum, raises, taints }) {
            lua.drop_function(kept);
        }

        Run("ERR, ERRS = nil, nil");
        CHECK(lua_gettop(L) == 0 && !lua_tainted && CollectorRuns(L));
    }

    TestObject* probeObject = nullptr;

    Case("lua: kept functions");
    {
        lua_State* L = FrameScript_GetContext();
        const ext_lua_api& lua = ExtensionTables::g_lua;
        FrameScript_RegisterFunction("ClientTaint", ClientTaint);
        FrameScript_RegisterFunction("ClientProtected", ClientProtected);
        Run("ERR, ERRS = nil, nil");
        Run("function K_PLAIN(...) local a, b = ...; K_SEEN = tostring(a) .. ' ' .. tostring(b) .. ' ' .. select('#', ...) .. ' ' .. tostring(this) .. tostring(event) .. tostring(arg1); K_TAINT = ClientTaint(); K_PROTECTED = ClientProtected(); K_ISSECURE = issecure() and 1 or 0; K_CALLS = (K_CALLS or 0) + 1; return 1, 2, 3 end");

        // From the code of the client, outside every script: arguments, no global, results dropped, nothing left.
        uint64_t plain = KeepGlobal("K_PLAIN");
        CHECK(plain != 0 && KeepGlobal("K_PLAIN") != plain);
        lua_pushstring(L, "below");
        CHECK(WatchedCall(plain, PushTwo, nullptr) == 1);
        CHECK(lua_gettop(L) == 1 && lua_type(L, -1) == LUA_TSTRING);
        lua_settop(L, 0);
        printf("    %s, taint %s\n", String("K_SEEN").c_str(), String("K_TAINT").c_str());
        CHECK(String("K_SEEN") == "7 12 2 nilnilnil" && String("K_TAINT") == "none" && String("K_PROTECTED") == "done" && Number("K_ISSECURE") == 1 && Number("K_CALLS") == 1);
        CHECK(WatchedCall(plain, nullptr, nullptr) == 1 && String("K_SEEN") == "nil nil 0 nilnilnil" && Number("K_CALLS") == 2);

        // The security kept. A clean function read by the code of an addon is kept with the taint of that code; read
        // out of a tainted global, with the taint of the global, while the taint is set aside too.
        Run("K_KEPT_B = ProbeKeep(K_PLAIN)", "AddonB");
        uint64_t keptB = static_cast<uint64_t>(Number("K_KEPT_B"));
        CHECK(keptB != 0 && keptB != plain);
        Run("K_SLOT = K_PLAIN", "AddonD");
        ExtensionTables::Taint aside = ExtensionTables::TaintSetAside();
        lua_getglobal(L, "K_SLOT");
        CHECK((L->top - 1)->taint != nullptr);
        uint64_t keptAside = lua.keep_function(L, -1);
        CHECK(!lua_tainted && !lua_taintexpected && lua_gettop(L) == 1 && !strcmp((L->top - 1)->taint, "AddonD"));
        lua_taintexpected = 1;
        uint64_t keptD = lua.keep_function(L, -1);
        // The read is not left on the code that kept it.
        CHECK(!lua_tainted && lua_taintexpected == 1 && lua_gettop(L) == 1);
        lua_settop(L, 0);
        ExtensionTables::TaintSet(aside);
        CHECK(WatchedCall(keptAside, nullptr, nullptr) == 1 && String("K_TAINT") == "AddonD" && String("K_PROTECTED") == "blocked");
        CHECK(WatchedCall(keptD, nullptr, nullptr) == 1 && String("K_TAINT") == "AddonD" && String("K_PROTECTED") == "blocked");

        // The four cases, in the open, inside as_own and inside protect: a taint kept is set whatever is in place;
        // none kept leaves what is in place. as_own sets the taint in place aside, so nothing is in place in it.
        for (const char* place : { "open", "as_own", "protect" }) {
            for (const char* inPlace : { static_cast<const char*>(nullptr), "AddonA" }) {
                for (uint64_t kept : { plain, keptB }) {
                    KeptCase test = { kept, -1 };
                    lua_tainted = inPlace;
                    lua_taintexpected = inPlace ? 1 : 0;
                    Watch before = WatchNow();

                    if (!strcmp(place, "open")) {
                        CallInside(&test);
                    } else if (!strcmp(place, "as_own")) {
                        lua.as_own(CallInside, &test);
                    } else {
                        CHECK(lua.protect(L, 0, CallProtected, &test) == 0);
                    }

                    CHECK(Same(before, WatchNow()));
                    lua_tainted = nullptr;
                    lua_taintexpected = 0;
                    std::string expected = kept == keptB ? "AddonB" : (inPlace && strcmp(place, "as_own") ? inPlace : "none");
                    printf("    %-7s kept %-6s in place %-6s: runs %-6s, a protected function answers %s\n", place, kept == keptB ? "AddonB" : "none", inPlace ? inPlace : "none", String("K_TAINT").c_str(), String("K_PROTECTED").c_str());
                    CHECK(test.result == 1 && String("K_TAINT") == expected && String("K_PROTECTED") == (expected == "none" ? "done" : "blocked") && Number("K_ISSECURE") == (expected == "none" ? 1 : 0));
                }
            }
        }

        // The same from scripts: the code of an addon that calls a function kept without taint runs it tainted, and
        // stays what it was.
        Run((std::string("K_R = ProbeCall(") + std::to_string(keptB) + ", 0); K_AFTER = ClientTaint()").c_str());
        printf("    from a script: %g %s %s\n", Number("K_R"), String("K_TAINT").c_str(), String("K_AFTER").c_str());
        CHECK(Number("K_R") == 1 && String("K_TAINT") == "AddonB" && String("K_AFTER") == "none");
        Run((std::string("K_R = ProbeCall(") + std::to_string(plain) + ", 0); K_AFTER = ClientTaint()").c_str(), "AddonA");
        CHECK(Number("K_R") == 1 && String("K_TAINT") == "AddonA" && String("K_AFTER") == "AddonA");
        Run((std::string("K_R = ProbeCall(") + std::to_string(plain) + ", 0); K_AFTER = ClientTaint()").c_str());
        CHECK(Number("K_R") == 1 && String("K_TAINT") == "none" && String("K_AFTER") == "none");

        // A function of an addon carries its taint in itself: it runs tainted however it was kept.
        Run("function K_ADDON() K_TAINT = ClientTaint(); K_PROTECTED = ClientProtected() end", "AddonC");
        uint64_t addon = KeepGlobal("K_ADDON");
        CHECK(WatchedCall(addon, nullptr, nullptr) == 1 && String("K_TAINT") == "AddonC" && String("K_PROTECTED") == "blocked");
        CHECK(!lua_tainted);

        // Arguments from a script, and the errors of `push`: each a 0 through the error handler, the function not
        // called, nothing left.
        Run("K_CALLS = 0");
        Run((std::string("K = ") + std::to_string(plain) + "; K_R = ProbeCall(K, 0, 1.5, -2)").c_str());
        CHECK(Number("K_R") == 1 && String("K_SEEN") == "1.5 -2 2 nilnilnil");
        Run("K_R = ProbeCall(K, 5)");
        CHECK(Number("K_R") == 1 && String("K_SEEN") == "nil nil 0 nilnilnil");
        Run("K_R = ProbeCall(K, 4)");
        CHECK(Number("K_R") == 1 && String("K_SEEN") == "103 nil 1 nilnilnil" && Number("K_CALLS") == 3 && Number("ERRS") == -12345);

        int errors = 0;

        for (const auto& bad : { std::pair<int, const char*>(1, "push raised"), { 2, "push answered -1" }, { 3, "answered more arguments than its stack holds" }, { 7, "error without a value" } }) {
            Watch before = WatchNow();
            Run((std::string("K_R = ProbeCall(K, ") + std::to_string(bad.first) + ", 1, 2)").c_str());
            CHECK(Same(before, WatchNow()));
            errors++;
            printf("    push %d: %s\n", bad.first, String("ERR").c_str());
            CHECK(Number("K_R") == 0 && Number("ERRS") == errors && String("ERR").find(bad.second) != std::string::npos && Number("K_CALLS") == 3);
        }

        // A function that raises: 0, the error handler once, and the next call works.
        Run("K_RAISES = ProbeKeep(function(a) error('kept raised ' .. tostring(a)) end)");
        Run("K_R = ProbeCall(K_RAISES, 0, 9)");
        errors++;
        printf("    %s\n", String("ERR").c_str());
        CHECK(Number("K_R") == 0 && Number("ERRS") == errors && String("ERR").find("kept raised 9") != std::string::npos);
        Run("K_R = ProbeCall(K_RAISES, 0, 9)", "AddonA");
        errors++;
        CHECK(Number("K_R") == 0 && Number("ERRS") == errors);
        CHECK(WatchedCall(static_cast<uint64_t>(Number("K_RAISES")), PushTwo, nullptr) == 0);
        errors++;
        CHECK(Number("ERRS") == errors && WatchedCall(plain, nullptr, nullptr) == 1);
        // A yield across the call is an error as any other.
        Run("K_YIELDS = ProbeKeep(function() coroutine.yield() end); K_R = coroutine.wrap(function() return ProbeCall(K_YIELDS, 0) end)()");
        errors++;
        CHECK(Number("K_R") == 0 && Number("ERRS") == errors);

        // Kept and called from a coroutine: it runs on the context.
        Run("local co = coroutine.wrap(function() K_CO = ProbeKeep(function(a) K_SEEN = 'co ' .. tostring(a) end); coroutine.yield(); K_CO_R = ProbeCall(K_CO, 0, 5); K_CO_SEEN = K_SEEN end)\nco() co()\nK_R = ProbeCall(K_CO, 0, 6)");
        CHECK(Number("K_CO") > 0 && Number("K_CO_R") == 1 && String("K_CO_SEEN") == "co 5" && Number("K_R") == 1 && String("K_SEEN") == "co 6");

        // Dropped inside its own call, by itself and by `push`: it runs to its end, once.
        Run("K_SELF = ProbeKeep(function() ProbeDrop(K_SELF); K_INSIDE = ProbeCall(K_SELF, 0); K_RAN = (K_RAN or 0) + 1 end)\nK_R = ProbeCall(K_SELF, 0); K_R2 = ProbeCall(K_SELF, 0)");
        CHECK(Number("K_R") == 1 && Number("K_INSIDE") == 0 && Number("K_RAN") == 1 && Number("K_R2") == 0);
        Run("K_SELF = ProbeKeep(function(a) K_RAN = K_RAN + a end)\nK_R = ProbeCall(K_SELF, 6, 10); K_R2 = ProbeCall(K_SELF, 0, 10)");
        CHECK(Number("K_R") == 1 && Number("K_RAN") == 11 && Number("K_R2") == 0);

        // Thousands kept, called and dropped inside a call, which moves the list the running one is in; the slots
        // are used again and no number comes back.
        Run("K_SUM, K_SEEN_NUMBERS, K_TWICE, K_HIGH = 0, {}, 0, 0\n"
            "local function round()\n"
            "  local t = {}\n"
            "  for i = 1, 3000 do t[i] = ProbeKeep(function(a) K_SUM = K_SUM + a end); if K_SEEN_NUMBERS[t[i]] then K_TWICE = K_TWICE + 1 end; K_SEEN_NUMBERS[t[i]] = true; K_HIGH = math.max(K_HIGH, t[i] % 16777216) end\n"
            "  for i = 1, 3000 do if ProbeCall(t[i], 0, i) ~= 1 then K_SUM = -1e9 end end\n"
            "  for i = 1, 3000 do ProbeDrop(t[i]) end\n"
            "  for i = 1, 3000 do if ProbeCall(t[i], 0, i) ~= 0 then K_SUM = -1e9 end end\n"
            "end\n"
            "K_OUTER = ProbeKeep(function() for n = 1, 4 do round() end end)\n"
            "K_R = ProbeCall(K_OUTER, 0)");
        printf("    12000 kept and dropped inside a call: sum %.0f, numbers seen twice %.0f, highest slot %.0f\n", Number("K_SUM"), Number("K_TWICE"), Number("K_HIGH"));
        CHECK(Number("K_R") == 1 && Number("K_SUM") == 4 * 4501500.0 && Number("K_TWICE") == 0 && Number("K_HIGH") < 3100);
        CHECK(Number("ERRS") == errors);

        // The wrong uses, by the host itself.
        s_log.clear();
        Run("K_P = 0; ProbeDo('points', function() K_P = K_P + 1 end)");
        PrintLog("points");
        CHECK(Logged("FAIL") == 0 && Logged("ok a slot used again has another number") == 1 && Logged("ok points: stack and taint as found") == 1 && Number("K_P") == 4);
        Run("K_P = 0; ProbeDo('points', function() K_P = K_P + 1 end)", "AddonA");
        CHECK(Logged("FAIL") == 0 && Logged("ok points: stack and taint as found") == 2);

        // A state of another Lua, and a function of the client itself.
        void* pool = luaM_initPool();
        lua_State* other = lua_newstate(luaM_reallocPool, pool, 0);
        lua_pushcclosure(other, ClientTaint, 0);
        lua_newtable(other);
        CHECK(lua.keep_function(other, 1) == 0 && ExtensionTables::g_widgets.from_script(other, 2) == 0 && lua_gettop(other) == 2);
        lua_close(other);
        luaM_freePool(pool);
        uint64_t native = KeepGlobal("ClientTaint");
        CHECK(native != 0 && WatchedCall(native, nullptr, nullptr) == 1);

        // The context closes. A script asks for it and the client does it once no script runs: nothing kept is
        // known after it, in the new context either.
        Run("K_RELOAD = ProbeKeep(function() K_WANTS_RELOAD = 1 end); K_R = ProbeCall(K_RELOAD, 0)");
        uint64_t reload = static_cast<uint64_t>(Number("K_RELOAD"));
        CHECK(Number("K_R") == 1 && Number("K_WANTS_RELOAD") == 1);
        FrameScript_Flush();
        {
            // The first protected call of a context, made on a coroutine with a finalizer due: its closure is made
            // with the collector stopped, so the finalizer waits for `fn` to return and is the error of the call.
            lua_State* context = FrameScript_GetContext();
            FrameScript_RegisterFunction("GcCount", ClientGcCount);
            FirstProtect first = { lua_newthread(context), -1, 0 };

            // Without the memory for that closure: -1 with the error on top in place of the arguments, nothing called,
            // nothing raised, all as found.
            for (lua_State* state : { context, static_cast<lua_State*>(first.state) }) {
                int answer = 0;
                int ran = 0;
                int top = lua_gettop(state);
                lua_tainted = "AddonB";
                lua_taintexpected = 1;
                Quiet found = QuietNow(context);
                std::function<void()> call = [&]() {
                    lua_pushnumber(state, 5);
                    MemoryOut();
                    answer = lua.protect(state, 1, [](void*, void* user) -> int { ++*static_cast<int*>(user); return 0; }, &ran);
                };
                int status = luaD_rawrunprotected(context, RunThunk, &call);
                MemoryBack();
                ExtensionTables::Taint left = ExtensionTables::TaintNow();
                printf("    protect, the first of the context, without memory: raised %d, answered %d, threshold %s\n", status, answer, G(context)->GCthreshold == found.threshold ? "same" : "MOVED");
                CHECK(status == 0 && answer == -1 && ran == 0 && lua_gettop(state) == top + 1 && lua_isstring(state, -1) && !strcmp(lua_tostring(state, -1), "not enough memory"));
                CHECK(SameTaint(found.taint, left) && G(context)->GCthreshold == found.threshold && CollectorRuns(context) && !ExtensionTables::AsideActive());
                lua_tainted = nullptr;
                lua_taintexpected = 0;
                lua_settop(state, top);
            }

            s_gcRan = 0;
            CHECK(Arm(context, "GcCount() error('finalizer raised')"));
            Quiet found = QuietNow(context);
            int status = luaD_rawrunprotected(context, FirstProtectCall, &first);
            Quiet left = QuietNow(context);
            lua_State* co = static_cast<lua_State*>(first.state);
            printf("    protect, the first of the context, on a coroutine: raised %d, finalizers before the function %d, answered %d\n", status, first.inside, first.results);
            CHECK(status == 0 && first.inside == 0 && first.results == -1 && s_gcRan == 1 && lua_gettop(co) == 1 && strstr(lua_tostring(co, 1), "finalizer raised"));
            CHECK(found.ci == left.ci && found.calls == left.calls && found.top == left.top && SameTaint(found.taint, left.taint) && CollectorRuns(context));
            lua_settop(context, 0);
        }

        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        CHECK(lua.call_function(reload, nullptr, nullptr) == 0 && lua.call_function(plain, PushTwo, nullptr) == 0 && lua.call_function(native, nullptr, nullptr) == 0);
        lua.drop_function(reload);
        lua.drop_function(plain);
        Run("K_NEW = ProbeKeep(function() K_NEW_RAN = 1 end); K_R = ProbeCall(K_NEW, 0)");
        CHECK(Number("K_R") == 1 && Number("K_NEW_RAN") == 1 && Number("K_NEW") != static_cast<double>(reload) && Number("K_NEW") != static_cast<double>(plain));
        CHECK(lua.call_function(reload, nullptr, nullptr) == 0 && lua.call_function(plain, nullptr, nullptr) == 0);
        CHECK(Number("ERRS") == -12345 && Logged("FAIL") == 0);
        // The event table went with the context: the cases below signal none.
    }

    Case("lua: a global read raw, and the taint that leaves a protected call");
    {
        lua_State* L = FrameScript_GetContext();
        const ext_lua_api& lua = ExtensionTables::g_lua;
        FrameScript_RegisterFunction("ClientTaint", ClientTaint);
        FrameScript_RegisterFunction("ClientProtected", ClientProtected);
        FrameScript_RegisterFunction("GcCount", ClientGcCount);
        Run("G_BOOL, G_NUM, G_STR, G_TAB, G_FN, G_CO, G_UD, G_NIL, G_OVER, G_FIELDS = false, 12.5, 'text', {}, function() end, coroutine.create(function() end), newproxy(), nil, 'client', {}");
        lua_pushlightuserdata(L, L);
        lua_setglobal(L, "G_LIGHT");
        Run("G_ADDON = 'addon'; G_ADDON_NIL = 1; G_ADDON_NIL = nil; G_FIELDS[1] = 5", "AddonA");
        Run("G_OVER = 'over'", "AddonB");

        struct Global {
            const char* name;
            int type;
            const char* taint;
        };

        // The type, the taint of the value, the taint of the code after: those of a script that reads the global.
        for (const Global& global : { Global { "G_ABSENT", 0, nullptr }, { "G_NIL", 0, nullptr }, { "G_BOOL", 1, nullptr }, { "G_LIGHT", 2, nullptr }, { "G_NUM", 3, nullptr }, { "G_STR", 4, nullptr }, { "G_TAB", 5, nullptr }, { "G_FN", 6, nullptr },
                 { "G_UD", 7, nullptr }, { "G_CO", 8, nullptr }, { "pcall", 6, nullptr }, { "G_ADDON", 4, "AddonA" }, { "G_ADDON_NIL", 0, "AddonA" }, { "G_OVER", 4, "AddonB" } }) {
            const char* expected = global.taint ? global.taint : "none";
            ReadGlobal read = ReadTheGlobal(L, global.name);
            Run(std::string("local value = ") + global.name + "; local taint = ClientTaint(); T_TAINT, T_TYPE = taint, type(value)");
            printf("    %-12s type %d, the value %s, the code after %s; in a script the code after %s, type %s\n", global.name, read.type, read.value.c_str(), read.code.c_str(), String("T_TAINT").c_str(), String("T_TYPE").c_str());
            CHECK(read.type == global.type && read.pushed == 1 && read.value == expected && read.code == expected);
            CHECK(String("T_TAINT") == expected && String("T_TYPE") == lua_typename(L, global.type));

            // Where the taint is set aside the code takes none; the value carries its own.
            ExtensionTables::g_lua.as_own([](void* user) {
                *static_cast<ReadGlobal*>(user) = ReadTheGlobal(FrameScript_GetContext(), static_cast<ReadGlobal*>(user)->name, false);
            }, &read);
            CHECK(read.type == global.type && read.pushed == 1 && read.value == expected && read.code == "none" && !lua_tainted);
        }

        CHECK(lua_gettop(L) == 0);

        // Code that is tainted already stays so, by the last one read as in a script, and a clean value gets its taint.
        lua_tainted = "AddonC";
        lua_taintexpected = 1;
        CHECK(lua.get_global(L, "G_STR") == 4 && !strcmp(lua_tainted, "AddonC") && !strcmp((L->top - 1)->taint, "AddonC"));
        lua_settop(L, 0);
        lua_tainted = nullptr;
        lua_taintexpected = 0;

        // From a coroutine, from a function with an environment of its own, from a thread with other globals.
        Run("local read = ProbeGlobal\n"
            "local function other() setfenv(1, { G_NUM = 99 }); return read('G_NUM') end\n"
            "local a, b = read('G_NUM'), other()\n"
            "local c = coroutine.wrap(function() return (read('G_NUM')) end)()\n"
            "local d = coroutine.wrap(function() setfenv(0, { G_NUM = 77 }); return (read('G_NUM')) end)()\n"
            "T_READ = a .. ' ' .. b .. ' ' .. c .. ' ' .. d");
        CHECK(String("T_READ") == "12.5 12.5 12.5 12.5");

        // The metatable of the globals has no say.
        Run("G_HITS = 0; setmetatable(_G, { __index = function() rawset(_G, 'G_HITS', rawget(_G, 'G_HITS') + 1) return 1 end })");
        CHECK(lua.get_global(L, "G_NOT_THERE") == 0 && lua_type(L, -1) == LUA_TNIL && Number("G_HITS") == 0);
        lua_settop(L, 0);
        Run("setmetatable(_G, nil)");

        const char* raises = "GcCount() error('finalizer raised')";
        Armed("get_global, a key to make", raises, [&]() {
            CHECK(lua.get_global(L, "G_A_KEY_NEVER_SEEN") == 0);
            lua_settop(L, 0);
        });
        lua_State* co = lua_newthread(L);
        Armed("get_global on a coroutine", raises, [&]() {
            CHECK(lua.get_global(co, "G_ANOTHER_KEY_NEVER_SEEN") == 0 && lua.get_global(co, "G_NUM") == 3 && lua_gettop(co) == 2);
        });
        lua_settop(L, 0);
        Run("ERR, ERRS = nil, nil");

        // The wrong uses. A key larger than a block of the client: no error handler hears of it.
        void* pool = luaM_initPool();
        lua_State* foreign = lua_newstate(luaM_reallocPool, pool, 0);
        CHECK(lua.get_global(foreign, "G_NUM") == -1 && lua_gettop(foreign) == 0 && lua.get_global(nullptr, "G_NUM") == -1 && lua.get_global(L, nullptr) == -1);
        lua_close(foreign);
        luaM_freePool(pool);
        std::string large(size_t(17) << 20, 'x');
        s_largeName = large.c_str();
        CHECK(lua.get_global(L, large.c_str()) == -1 && lua_gettop(L) == 0);
        FrameScript_RegisterFunction("ClientLargeName", ClientLargeName);
        Run("G_HEARD = 0; T_OK = tostring(xpcall(function() T_LARGE = ClientLargeName() end, function() G_HEARD = G_HEARD + 1 end))", "AddonA");
        CHECK(String("T_OK") == "true" && Number("T_LARGE") == -1 && Number("G_HEARD") == 0 && Number("ERRS") == -12345 && CollectorRuns(L));

        // ---- The taint that leaves `protect`: found clean on code that a script runs.
        lua_State* on = L;
        auto protect = [&](const char* found, int (*fn)(void* state, void* user), int results) {
            lua_tainted = found;
            lua_taintexpected = 1;
            lua_taintedclosure = 0;
            int got = lua.protect(on, 0, fn, nullptr);
            MemoryBack();
            std::string taint = lua_tainted ? lua_tainted : "none";
            CHECK(got == results && lua_taintexpected == 1 && lua_taintedclosure == 0 && CollectorRuns(L));
            CHECK(lua_gettop(on) == (results < 0 ? 1 : results));
            lua_tainted = nullptr;
            lua_taintexpected = 0;
            lua_settop(on, 0);
            return taint;
        };
        auto nothing = [](void*, void*) -> int { return 0; };
        auto clean = [](void* state, void*) -> int { ExtensionTables::g_lua.get_global(state, "G_STR"); return 1; };
        auto global = [](void* state, void*) -> int { ExtensionTables::g_lua.get_global(state, "G_ADDON"); return 1; };
        auto globalRaised = [](void* state, void*) -> int { ExtensionTables::g_lua.get_global(state, "G_ADDON"); ExtensionTables::g_lua.error(state, "x"); return 0; };
        auto globalMinus = [](void* state, void*) -> int { ExtensionTables::g_lua.get_global(state, "G_ADDON"); return -1; };
        auto field = [](void* state, void*) -> int { ExtensionTables::g_lua.get_global(state, "G_FIELDS"); ExtensionTables::g_lua.raw_geti(state, -1, 1); return 1; };
        auto fieldRaised = [](void* state, void*) -> int { ExtensionTables::g_lua.get_global(state, "G_FIELDS"); ExtensionTables::g_lua.raw_geti(state, -1, 1); ExtensionTables::g_lua.error(state, "x"); return 0; };
        // Read, then an error out of an as_own that reads nothing; and the read inside that as_own only.
        auto readThenOwn = [](void* state, void*) -> int { ExtensionTables::g_lua.get_global(state, "G_ADDON"); ExtensionTables::g_lua.as_own([](void* inner) { ExtensionTables::g_lua.error(inner, "x"); }, state); return 0; };
        auto ownReads = [](void* state, void*) -> int { ExtensionTables::g_lua.as_own([](void* inner) { ExtensionTables::g_lua.get_global(inner, "G_ADDON"); ExtensionTables::g_lua.error(inner, "x"); }, state); return 0; };
        auto nested = [](void* state, void*) -> int { return ExtensionTables::g_lua.protect(state, 0, [](void* inner, void*) -> int { ExtensionTables::g_lua.get_global(inner, "G_ADDON"); return 1; }, nullptr); };
        auto nestedRaised = [](void* state, void*) -> int { ExtensionTables::g_lua.protect(state, 0, [](void* inner, void*) -> int { ExtensionTables::g_lua.get_global(inner, "G_ADDON"); ExtensionTables::g_lua.error(inner, "x"); return 0; }, nullptr); return 0; };
        // The other two values of the state of the taint are put back whatever the function made of them.
        auto closure = [](void*, void*) -> int { lua_tainted = "Other"; lua_taintedclosure = 1; lua_taintexpected = 7; return 0; };

        // Read, then an error without a taint of its own: the memory runs out.
        auto readThenNoMemory = [](void* state, void*) -> int { ExtensionTables::g_lua.get_global(state, "G_ADDON"); MemoryOut(); ExtensionTables::g_lua.create_table(state, 0, 0); return 0; };
        auto noMemory = [](void* state, void*) -> int { MemoryOut(); ExtensionTables::g_lua.create_table(state, 0, 0); return 0; };

        lua_State* coroutine = lua_newthread(L);
        lua_setglobal(L, "G_COROUTINE");

        // The same on the context and on a coroutine.
        for (lua_State* state : { L, coroutine }) {
            on = state;
            CHECK(protect(nullptr, nothing, 0) == "none" && protect(nullptr, clean, 1) == "none");
            CHECK(protect(nullptr, global, 1) == "AddonA" && protect(nullptr, globalRaised, -1) == "AddonA" && protect(nullptr, globalMinus, -1) == "AddonA");
            CHECK(protect(nullptr, field, 1) == "AddonA" && protect(nullptr, fieldRaised, -1) == "AddonA");
            CHECK(protect(nullptr, readThenOwn, -1) == "AddonA" && protect(nullptr, ownReads, -1) == "none");
            CHECK(protect(nullptr, readThenNoMemory, -1) == "AddonA" && protect(nullptr, noMemory, -1) == "none" && protect("AddonB", readThenNoMemory, -1) == "AddonB");
            CHECK(protect(nullptr, nested, 1) == "AddonA" && protect(nullptr, nestedRaised, 0) == "AddonA");
            CHECK(protect(nullptr, closure, 0) == "Other");
            CHECK(protect("AddonB", global, 1) == "AddonB" && protect("AddonB", globalRaised, -1) == "AddonB" && protect("AddonB", nothing, 0) == "AddonB");

            // A finalizer of an addon that is due inside leaves nothing. When it raises, the function ends with that error,
            // whose value is of the addon: the taint is the one of the value, as for any error.
            auto allocates = [](void* state, void*) -> int { ExtensionTables::g_lua.push_lstring(state, "a text to make inside protect", 29); return 1; };
            s_gcRan = 0;
            CHECK(Arm(L, "GcCount() GC_X = GC_X"));
            CHECK(protect(nullptr, allocates, 1) == "none" && s_gcRan == 1);
            s_gcRan = 0;
            CHECK(Arm(L, raises));
            std::string raisedTaint = protect(nullptr, allocates, -1);
            printf("    protect%s, a finalizer inside that raises: %s, %d run\n", on == L ? "" : " on a coroutine", raisedTaint.c_str(), s_gcRan);
            CHECK(raisedTaint == "AddonG" && s_gcRan == 1);
        }

        // Where the taint is set aside nothing changes: as_own, a frame, a load notice, a message.
        Run("PROBE_OF_ADDON = 'of an addon'", "AddonA");
        s_log.clear();
        s_netClient = client;
        Run("ProbeDo('protect-reads')");
        Watch before = WatchNow();
        ExtensionTables::BeginFrame();
        ClientLoad(nullptr);
        ClientMessage(nullptr);
        CHECK(Same(before, WatchNow()));
        Run("ProbeDo('protect-quiet')");
        CHECK(Logged("ok protect leaves no taint in as_own") == 1 && Logged("ok protect leaves no taint in a frame") == 1 && Logged("ok protect leaves no taint in a load notice") == 1 && Logged("ok protect leaves no taint in a message") == 1 && Logged("FAIL") == 0);

        // The script that called: what is refused to an addon is refused to it from then on, and not before.
        Run("local b = ClientProtected(); ProbeGlobal('G_STR'); local c = ClientProtected(); ProbeGlobal('G_ADDON'); local d = ClientProtected(); T_ACTION = b .. ' ' .. c .. ' ' .. d");
        printf("    a protected action of the client before a read, after one of a clean global, after one of an addon's: %s\n", String("T_ACTION").c_str());
        CHECK(String("T_ACTION") == "done done blocked");
        Run("local b = ClientProtected(); ProbeTable(G_FIELDS); T_ACTION = b .. ' ' .. ClientProtected()");
        CHECK(String("T_ACTION") == "done blocked");
        Run("T_ACTION = ClientProtected()");
        CHECK(String("T_ACTION") == "done" && !lua_tainted);

        // ---- to_lstring on a number: the text keeps the taint of the number.
        for (int index : { 1, -1 }) {
            for (bool own : { false, true }) {
                for (const char* taint : { static_cast<const char*>(nullptr), "AddonA" }) {
                    lua_pushnumber(L, 42);
                    lua_settaint(L, -1, taint);
                    lua_taintexpected = 1;
                    s_convertIndex = index;
                    own ? lua.as_own(ConvertNumber, L) : ConvertNumber(L);
                    CHECK(lua_type(L, 1) == LUA_TSTRING && !strcmp(lua_tostring(L, 1), "42") && L->base->taint == taint && !lua_tainted);
                    lua_taintexpected = 0;
                    // A script that reads the text later is told.
                    lua_setglobal(L, "G_TEXT");
                    Run("local text = G_TEXT; T_TAINT = ClientTaint()");
                    CHECK(String("T_TAINT") == (taint ? taint : "none"));
                }
            }
        }

        // Code that is tainted, a clean number: the text is made by that code.
        lua_pushnumber(L, 42);
        lua_tainted = "AddonB";
        lua_taintexpected = 1;
        CHECK(!strcmp(lua.to_lstring(L, 1, nullptr), "42") && L->base->taint && !strcmp(L->base->taint, "AddonB"));
        lua_tainted = nullptr;
        lua_taintexpected = 0;
        lua_settop(L, 0);
        // A finalizer that raises right after the conversion: the text on the stack has the taint all the same.
        lua_pushnumber(L, 43.25);
        lua_settaint(L, 1, "AddonA");
        s_convertIndex = 1;
        s_gcRan = 0;
        CHECK(Arm(L, raises));
        CallInfo* frame = L->ci;
        CHECK(luaD_pcall(L, [](lua_State* state, void*) { ConvertNumber(state); }, nullptr, savestack(L, L->top), 0) != 0 && s_gcRan == 1 && L->ci == frame);
        CHECK(lua_type(L, 1) == LUA_TSTRING && L->base->taint && !strcmp(L->base->taint, "AddonA"));
        lua_settop(L, 0);
        Run("ERR, ERRS = nil, nil");
        // What is no number is as before.
        lua_pushnil(L);
        size_t length = 9;
        CHECK(!lua.to_lstring(L, 1, &length) && length == 0 && !lua.to_lstring(L, 2, nullptr));
        lua_settop(L, 0);
        Run("G_FN, G_CO, G_UD, G_TAB, G_FIELDS, G_LIGHT, G_TEXT = nil; collectgarbage()");
        CHECK(Number("ERRS") == -12345 && lua_gettop(L) == 0 && CollectorRuns(L));
    }

    Case("interface: an entry of a global table");
    {
        lua_State* L = FrameScript_GetContext();
        const ext_interface_api& interface_ = ExtensionTables::g_interface;
        FrameScript_RegisterFunction("DRegister", ClientRegister);
        CHECK(interface_.struct_size == 56);

        for (const char* wrong : { ".", ".Add", "DLib.", "DLib..Add", "DLib.Add.More", "a.b.c", ".DLib.Add" }) {
            CHECK(interface_.register_function(wrong, TestTemp, nullptr) == 0 && interface_.register_function(wrong, nullptr, nullptr) == 0);
        }

        CHECK(String("DLib") == "nil");
        // Registered while the code of an addon runs: the table, the entry and the function carry no taint.
        Run("DRegister('DLib.One', 1)", "AddonA");
        Run("T_D = type(DLib) .. (issecurevariable('DLib') and ' secure ' or ' tainted ') .. (issecurevariable(DLib, 'One') and 'secure ' or 'tainted ') .. DLib.One(); T_D = T_D .. ' ' .. ClientTaint()");
        printf("    made by the code of an addon: %s\n", String("T_D").c_str());
        CHECK(String("T_D") == "table secure secure 1 none");
        Run("D_TABLE = DLib; DRegister('DLib.Two', 2); T_D = tostring(D_TABLE == DLib) .. DLib.One() .. DLib.Two()");
        CHECK(String("T_D") == "true12");

        // Replaced, removed: the table stays, and so does what a script has put there.
        Run("D_OLD = DLib.One; DRegister('DLib.One', 3); T_D = DLib.One() .. ' ' .. select(2, pcall(D_OLD))");
        CHECK(String("T_D") == "3 [string \"test\"]:1: the function DLib.One of an extension is no longer there");
        CHECK(interface_.register_function("DLib.One", nullptr, nullptr) == 1 && interface_.register_function("DLib.One", nullptr, nullptr) == 0);
        Run("DLib.Two = 'of a script'", "AddonA");
        CHECK(interface_.register_function("DLib.Two", nullptr, nullptr) == 1);
        Run("T_D = type(DLib) .. type(DLib.One) .. DLib.Two");
        CHECK(String("T_D") == "tablenilof a script" && !lua_tainted);

        // A global that is not a table: left alone, and nothing changed.
        Run("DNumber, DText = 5, 'text'; DFunction = function() end");

        for (const char* name : { "DNumber.One", "DText.One", "DFunction.One" }) {
            CHECK(interface_.register_function(name, TestTemp, nullptr) == 0);
        }

        CHECK(Number("DNumber") == 5 && String("DText") == "text" && String("DFunction") == "function");
        CHECK(interface_.register_function("DNumber.One", nullptr, nullptr) == 0);
        // One registered before the global became something else goes on for who holds it.
        Run("DRegister('DLost.One', 4); D_OLD = DLost.One; DLost = 5; T_D = tostring(DRegister('DLost.One', 6)) .. D_OLD()");
        CHECK(String("T_D") == "04" && Number("DLost") == 5);
        CHECK(interface_.register_function("DLost.One", nullptr, nullptr) == 1 && Number("DLost") == 5);

        // Raw: the metatables of the globals and of the table have no say. A table of an addon taints nobody here.
        Run("D_HITS = 0; local function hit() D_HITS = D_HITS + 1 end; DMeta = setmetatable({}, { __index = hit, __newindex = hit })", "AddonA");
        lua_taintexpected = 1;
        CHECK(interface_.register_function("DMeta.One", TestTemp, nullptr) == 1 && !lua_tainted);
        CHECK(interface_.register_function("DMeta.One", nullptr, nullptr) == 1 && !lua_tainted);
        CHECK(interface_.register_function("DMeta.One", TestTemp, nullptr) == 1 && !lua_tainted);
        lua_taintexpected = 0;
        CHECK(Number("D_HITS") == 0);
        Run("T_D = type(rawget(DMeta, 'One'))");
        CHECK(String("T_D") == "function");
        const char* raises = "GcCount() error('finalizer raised')";
        Armed("register_function, an entry and its table", raises, [&]() {
            CHECK(interface_.register_function("DGc.One", TestTemp, nullptr) == 1);
        });
        Armed("register_function, an entry to remove", raises, [&]() {
            CHECK(interface_.register_function("DGc.One", nullptr, nullptr) == 1);
        });

        Run("ERR, ERRS = nil, nil");

        // A new context: written when it is made, and again before the first file, over what the client registered.
        CHECK(interface_.register_function("DNew.One", TestTemp, nullptr) == 1 && interface_.register_function("DTaken.One", TestTemp, nullptr) == 1);
        s_log.clear();
        FrameScript_Flush();
        L = FrameScript_GetContext();
        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        Run("T_D = type(DNew.One) .. type(ProbeLib.Add) .. ProbeLib.Add(1, 2) .. tostring(DLib) .. type(type)");
        CHECK(String("T_D") == "functionfunction3nilfunction");
        // The probe asked at its start for an entry of `type`, a function: one line in each context, nothing touched.
        CHECK(Logged("type.Never is not written: the global type is not a table") == 1);
        FrameScript_RegisterFunction("DTaken", ClientEcho);
        Run("DNew.One = nil; DNew.Mine = 1");
        ClientLoad(nullptr);
        Run("T_D = type(DNew.One)");
        CHECK(String("T_D") == "nil");
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_GAME, false, "Interface\\FrameXML\\FrameXML.toc", nullptr);
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_GAME, false, "Interface\\FrameXML\\FrameXML.toc", nullptr);
        Run("T_D = type(DNew.One) .. DNew.Mine .. DTaken()");
        CHECK(String("T_D") == "function1client");
        CHECK(Logged("DTaken.One is not written: the global DTaken is not a table") == 1 && Logged("type.Never is not written") == 1);
        PrintLog("is not written");
        FrameScript_Flush();
        CHECK(Logged("type.Never is not written") == 2 && Logged("DTaken.One is not written") == 1);

        for (const char* name : { "DNew.One", "DTaken.One", "DMeta.One" }) {
            CHECK(interface_.register_function(name, nullptr, nullptr) == 1);
        }

        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        CHECK(Logged("FAIL") == 0 && lua_gettop(FrameScript_GetContext()) == 0);
    }

    Case("objects: made, held, let go, over");
    ObjectCases();

    Case("widgets: a number for an object, what the methods answer, dead numbers");
    {
        lua_State* L = FrameScript_GetContext();
        const ext_widgets_api& widgets = ExtensionTables::g_widgets;
        printf("    an object of the script engine holds %u bytes\n", static_cast<unsigned>(sizeof(FrameScript_Object)));
        TestMetaTables();

        TestObject* owner = new TestObject();
        TestObject* object = new TestObject();
        object->m_owner = owner;
        object->SetName("TestObject");
        // No number asked: nothing is written in the object, and it goes as before.
        CHECK(object->m_handle == 0 && owner->m_handle == 0);
        delete new TestObject();

        Watch before = WatchNow();
        uint64_t widget = WidgetOfGlobal("TestObject");
        CHECK(widget != 0 && WidgetOfGlobal("TestObject") == widget && object->m_handle != 0);
        CHECK(widgets.alive(widget) == 1 && !strcmp(widgets.type(widget), "Object") && widgets.is_type(widget, "object") == 1 && widgets.is_type(widget, "OBJECT") == 1 && widgets.is_type(widget, "Frame") == 0 && widgets.is_type(widget, nullptr) == 0);
        CHECK(!strcmp(widgets.name(widget), "TestObject") && widgets.name(widget) == object->GetName());
        // Not a frame, not a region: nothing to say about what it shows.
        float rect[4] = { 7, 7, 7, 7 };
        CHECK(widgets.shown(widget) == 0 && widgets.visible(widget) == 0 && widgets.scale(widget) == 0 && widgets.alpha(widget) == 0 && widgets.rect(widget, &rect[0], &rect[1], &rect[2], &rect[3]) == 0 && rect[0] == 7);

        // Its parent has no name and no script table yet: `push` makes the table, as GetParent does.
        uint64_t parent = widgets.parent(widget);
        CHECK(parent != 0 && parent != widget && widgets.alive(parent) == 1 && widgets.name(parent) == nullptr && widgets.parent(parent) == 0 && owner->lua_registered == 0);
        CHECK(widgets.push(L, parent) == 1 && lua_gettop(L) == 1 && widgets.from_script(L, -1) == parent && widgets.from_script(L, 1) == parent && owner->lua_registered == 1);
        lua_setglobal(L, "T_OWNER");
        Run("T_SAME = (TestObject:GetParent() == T_OWNER and 1 or 0) + (ProbePush(ProbeWidget(TestObject)) == TestObject and 10 or 0) + (ProbeWidget(T_OWNER) == ProbeWidget(TestObject:GetParent()) and 100 or 0)");
        CHECK(Number("T_SAME") == 111);
        CHECK(Same(before, WatchNow()));

        // The rule of the methods for `self`: a table with the object at 0. No metamethod runs, nothing is raised.
        Run("T_COPY = { [0] = TestObject[0] }; T_EMPTY = setmetatable({}, { __index = function() error('a metamethod ran') end }); T_NUMBER = { [0] = 5 }; T_PROXY = { [0] = newproxy() }");
        CHECK(WidgetOfGlobal("T_COPY") == widget && WidgetOfGlobal("T_EMPTY") == 0 && WidgetOfGlobal("T_NUMBER") == 0 && WidgetOfGlobal("T_PROXY") == 0 && WidgetOfGlobal("ProbeAdd") == 0 && WidgetOfGlobal("T_NO_SUCH") == 0);
        // An object of the script engine that is not of these types: the frame of the events test.
        TestFrame stranger;
        lua_newtable(L);
        lua_pushlightuserdata(L, static_cast<FrameScript_Object*>(&stranger));
        lua_rawseti(L, -2, 0);
        CHECK(widgets.from_script(L, -1) == 0 && stranger.m_handle == 0);
        lua_settop(L, 0);
        // A tainted table, read by code that can be tainted: it stays clean.
        Run("T_TAINTED = TestObject", "AddonE");
        lua_getglobal(L, "T_TAINTED");
        lua_taintexpected = 1;
        CHECK((L->top - 1)->taint != nullptr && !lua_tainted && widgets.from_script(L, -1) == widget && !lua_tainted);
        CHECK(widgets.push(L, widget) == 1 && !lua_tainted && (L->top - 1)->taint == nullptr);
        lua_taintexpected = 0;
        lua_settop(L, 0);
        // From a coroutine: the same number, and its table pushed on the coroutine.
        Run("T_CO = coroutine.wrap(function() return (ProbeWidget(TestObject) == ProbeWidget(T_COPY) and 1 or 0) + (ProbePush(ProbeWidget(TestObject)) == TestObject and 10 or 0) end)()");
        CHECK(Number("T_CO") == 11 && Number("ERRS") == -12345);

        // What the probe reads is what the methods answer.
        Run("local alive, kind, name, parent, shown, visible, has, l, b, w, h, scale, alpha = ProbeRead(ProbeWidget(TestObject))\n"
            "T_READ = tostring(alive) .. ' ' .. tostring(kind == TestObject:GetObjectType()) .. ' ' .. tostring(name == TestObject:GetName()) .. ' ' .. tostring(parent == ProbeWidget(TestObject:GetParent())) .. ' ' .. tostring(shown) .. tostring(visible) .. tostring(has) .. ' ' .. scale .. alpha\n"
            "T_TYPES = tostring(ProbeIsType(ProbeWidget(TestObject), 'oBjEcT')) .. tostring(TestObject:IsObjectType('oBjEcT') == 1) .. tostring(ProbeIsType(ProbeWidget(TestObject), 'Region'))");
        printf("    %s, %s\n", String("T_READ").c_str(), String("T_TYPES").c_str());
        CHECK(String("T_READ") == "true true true true falsefalsefalse 00" && String("T_TYPES") == "truetruefalse");

        // A region: its rectangle after the layout that was pending, the same numbers as GetRect.
        TestRegion* top = new TestRegion();
        top->m_rect = { 0.0f, 0.0f, 0.75f, 1.0f };
        top->m_layoutFlags |= CLayoutFrame::LAYOUT_RECT_VALID;
        TestRegion* region = new TestRegion();
        region->SetName("TestRegion");
        TestRegion* loose = new TestRegion();
        loose->SetName("TestLoose");
        uint64_t regionWidget = WidgetOfGlobal("TestRegion");
        uint64_t looseWidget = WidgetOfGlobal("TestLoose");
        CHECK(regionWidget && looseWidget && !strcmp(widgets.type(regionWidget), "Region") && widgets.is_type(regionWidget, "OBJECT") == 1 && widgets.parent(regionWidget) == 0);
        // No anchor: no rectangle.
        CHECK(widgets.rect(looseWidget, &rect[0], &rect[1], &rect[2], &rect[3]) == 0 && rect[0] == 7 && widgets.rect(regionWidget, nullptr, nullptr, nullptr, nullptr) == 0);
        region->SetLayoutScale(0.8f, true);
        region->SetPoint(FRAMEPOINT_BOTTOMLEFT, top, FRAMEPOINT_BOTTOMLEFT, 0.125f, 0.0625f, 0);
        region->SetWidth(0.3f);
        region->SetHeight(0.11f);
        CHECK(region->IsResizePending() && region->m_sized == 0);
        // The layout runs what the client runs when a size changes: here it destroys another widget and taints.
        s_victim = new TestObject();
        s_victim->SetName("TestVictim");
        uint64_t victim = WidgetOfGlobal("TestVictim");
        CHECK(widgets.alive(victim) == 1);
        region->m_onSize = [](TestRegion*) {
            delete s_victim;
            s_victim = nullptr;
            lua_tainted = "OnSizeChanged";
        };
        before = WatchNow();
        CHECK(widgets.rect(regionWidget, &rect[0], &rect[1], &rect[2], &rect[3]) == 1 && region->m_sized == 1 && !region->IsResizePending());
        CHECK(Same(before, WatchNow()));
        CHECK(DeadWidget(victim) && widgets.alive(regionWidget) == 1);
        region->m_onSize = nullptr;
        printf("    rect %.9g %.9g %.9g %.9g\n", rect[0], rect[1], rect[2], rect[3]);
        Run("local l, b, w, h = TestRegion:GetRect(); local _, _, _, _, _, _, has, pl, pb, pw, ph = ProbeRead(ProbeWidget(TestRegion))\n"
            "T_RECT = tostring(has) .. ' ' .. tostring(pl == ProbeFloat(l)) .. tostring(pb == ProbeFloat(b)) .. tostring(pw == ProbeFloat(w)) .. tostring(ph == ProbeFloat(h)) .. ' ' .. tostring(w > 0 and h > 0 and l > 0 and b > 0)\n"
            "T_LEFT = tostring(pl == ProbeFloat(TestRegion:GetLeft())) .. tostring(pb == ProbeFloat(TestRegion:GetBottom())) .. tostring(pw == ProbeFloat(TestRegion:GetWidth())) .. tostring(ph == ProbeFloat(TestRegion:GetHeight()))");
        printf("    against GetRect %s, against GetLeft, GetBottom, GetWidth, GetHeight %s\n", String("T_RECT").c_str(), String("T_LEFT").c_str());
        CHECK(String("T_RECT") == "true truetruetruetrue true");
        CHECK(widgets.rect(regionWidget, nullptr, &rect[1], nullptr, nullptr) == 1 && widgets.shown(regionWidget) == 0 && widgets.scale(regionWidget) == 0 && widgets.alpha(regionWidget) == 0);

        // A font, which is not a script object as the others are.
        CSimpleFont::CreateScriptMetaTable();
        CSimpleFont* font = CSimpleFont::GetFont("TestFont", 1);
        font->m_color.a = 0x80;
        uint64_t fontWidget = WidgetOfGlobal("TestFont");
        CHECK(fontWidget != 0 && font->m_handle != 0 && !strcmp(widgets.type(fontWidget), "Font") && widgets.is_type(fontWidget, "FONT") == 1 && widgets.is_type(fontWidget, "Object") == 0 && !strcmp(widgets.name(fontWidget), "TestFont"));
        CHECK(widgets.parent(fontWidget) == 0 && widgets.shown(fontWidget) == 0 && widgets.visible(fontWidget) == 0 && widgets.scale(fontWidget) == 0 && widgets.rect(fontWidget, &rect[0], nullptr, nullptr, nullptr) == 0);
        Run("local alive, kind, name, parent, shown, visible, has, l, b, w, h, scale, alpha = ProbeRead(ProbeWidget(TestFont))\n"
            "T_FONT = tostring(kind == TestFont:GetObjectType()) .. tostring(name == TestFont:GetName()) .. tostring(alpha == ProbeFloat(TestFont:GetAlpha())) .. tostring(alpha > 0.4 and alpha < 0.6) .. tostring(ProbePush(ProbeWidget(TestFont)) == TestFont)");
        CHECK(String("T_FONT") == "truetruetruetruetrue");

        // The numbers made up, by the host; one function and one widget stay in its hands for the cases below.
        s_log.clear();
        Run("ProbeDo('points', function() end, TestObject)");
        PrintLog("FAIL");
        CHECK(Logged("FAIL") == 0 && Logged("ok push gives the script table") == 1 && Logged("ok widgets: the numbers next to a live one") == 1 && Logged("ok call_function: the number of a widget") == 1);

        // Destroyed: the number is dead at once, and the slot it leaves serves another number.
        uint32_t slot = loose->m_handle;
        delete loose;
        CHECK(DeadWidget(looseWidget) && widgets.push(L, looseWidget) == 0 && lua_gettop(L) == 0);
        TestObject* next = new TestObject();
        next->SetName("TestNext");
        uint64_t nextWidget = WidgetOfGlobal("TestNext");
        CHECK(next->m_handle == slot && nextWidget != looseWidget && widgets.alive(nextWidget) == 1 && DeadWidget(looseWidget));
        Run("T_GONE = ProbeWidget(TestLoose)");
        CHECK(Number("T_GONE") == 0);

        // Thousands of objects, each with a number, born and destroyed.
        {
            std::vector<TestObject*> many(5000);
            std::vector<uint64_t> numbers(5000);
            bool good = true;

            for (int round = 0; round < 3; round++) {
                for (size_t i = 0; i < many.size(); i++) {
                    many[i] = new TestObject();
                    many[i]->m_owner = object;
                    lua_rawgeti(L, LUA_REGISTRYINDEX, many[i]->GetLuaObjectRef());
                    numbers[i] = widgets.from_script(L, -1);
                    lua_settop(L, 0);
                    good = good && numbers[i] && widgets.parent(numbers[i]) == widget && (numbers[i] & 0xFFFFFF) < 5100;
                }

                for (size_t i = 0; i < many.size(); i++) {
                    delete many[i];
                    good = good && !widgets.alive(numbers[i]);
                }
            }

            CHECK(good && widgets.alive(widget) == 1);
        }

        // The context closes with objects still there, which the client never lets happen: their numbers are dead,
        // and none is given again in the context that follows.
        delete region;
        delete top;
        CHECK(DeadWidget(regionWidget));
        CSimpleFont::Destroy();
        CHECK(DeadWidget(fontWidget));
        FrameScript_Flush();
        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        CHECK(DeadWidget(widget) && DeadWidget(parent) && DeadWidget(nextWidget) && object->m_handle == 0 && owner->m_handle == 0 && next->m_handle == 0);
        DeleteOutOfContext(object);
        DeleteOutOfContext(owner);
        DeleteOutOfContext(next);
        TestMetaTables();
        probeObject = new TestObject();
        probeObject->SetName("TestObject");
        uint64_t reborn = WidgetOfGlobal("TestObject");
        CHECK(reborn != 0 && reborn != widget && reborn != parent && reborn != nextWidget && widgets.alive(reborn) == 1 && DeadWidget(widget));
        s_log.clear();
        Run("ProbeDo('points', function() end, TestObject)");
        CHECK(Logged("FAIL") == 0 && Logged("ok a live widget") == 1);
    }

    Case("no taint is in place when the client calls the host: frame, message, stage");
    {
        s_netClient = client;
        FrameScript_RegisterFunction("ClientTaint", ClientTaint);
        FrameScript_RegisterFunction("ClientFrame", ClientFrame);
        FrameScript_RegisterFunction("ClientRawFrame", ClientRawFrame);
        FrameScript_RegisterFunction("ClientMessage", ClientMessage);
        s_log.clear();
        // A frame that starts while the code of an addon runs: the client sets the taint aside around it.
        Run("ProbeDo('frame-say'); ClientFrame(); T_AFTER = ClientTaint()", "Addon");
        CHECK(Logged("frame secure=1") == 1 && String("T_AFTER") == "Addon");
        // Without that care the taint is there: the test would see it.
        Run("ProbeDo('frame-say'); ClientRawFrame()", "Addon");
        CHECK(Logged("frame secure=0") == 1);
        Run("ProbeDo('frame-say')");
        ExtensionTables::BeginFrame();
        CHECK(Logged("frame secure=1") == 2);
        // A message handled while the code of an addon runs.
        Run("ClientMessage(); T_AFTER = ClientTaint()", "Addon");
        PrintLog("recv ");
        CHECK(Logged("recv opcode=1311 time=77 size=3 first=41 last=43 secure=1") == 1 && String("T_AFTER") == "Addon");
        ClientMessage(nullptr);
        CHECK(Logged("recv opcode=1311 time=77 size=3 first=41 last=43 secure=1") == 2);

        // Kept from inside these calls, where the taint is set aside, and called from a later frame: a function of
        // the client and a table that calls it run with the taint their global carried, and clean when it had none.
        FrameScript_RegisterFunction("NoteTaint", ClientNoteTaint);
        Run("T_CALLABLE = setmetatable({}, { __call = NoteTaint })");

        for (const char* taint : { static_cast<const char*>(nullptr), "AddonN" }) {
            Run("_G[1] = NoteTaint; _G[2] = T_CALLABLE", taint);
            Run("ProbeDo('globals-keep')");
            ExtensionTables::BeginFrame();
            ClientLoad(nullptr);
            ClientMessage(nullptr);
            Run("ProbeDo('globals-call')");
            s_ranTaints.clear();
            Watch before = WatchNow();
            ExtensionTables::BeginFrame();
            CHECK(Same(before, WatchNow()));
            const char* expected = taint ? taint : "none";
            size_t right = 0;

            for (const std::string& ran : s_ranTaints) {
                right += ran == expected;
            }

            printf("    globals written by %s, kept in as_own, a frame, a load notice and a message: %zu calls, %zu with the taint %s\n", taint ? taint : "the client", s_ranTaints.size(), right, expected);
            CHECK(s_ranTaints.size() == 8 && right == 8);
        }

        CHECK(Logged("ok globals kept in as_own") == 2 && Logged("ok globals kept in a frame") == 2 && Logged("ok globals kept in a load notice") == 2 && Logged("ok globals kept in a message") == 2 && Logged("ok globals called from a frame") == 2);
        Run("_G[1], _G[2] = nil, nil");
        CHECK(Logged("FAIL") == 0 && Number("ERRS") == -12345);
    }

    ProgressCases();
    ShaderCases();
    XmlCases();
    EmoteCases();
    LooksCases();
    CHECK(ProgressWindows() == 1);

    Case("every function from another thread does nothing");
    {
        const uint64_t subject = 0x700000001;
        const GivenChoice choice = { 0, 101 };
        const uint32_t revision = CharacterChoices::Set(subject, &choice, 1);
        s_log.clear();
        Run("O_PROBE = ProbeObject(); O_BEFORE = O_PROBE:Number(); ProbeDo('object'); ProbeDo('threads')");
        PrintLog("threads");
        CHECK(Logged("ok threads failures=0") == 1);
        // The other thread dropped a kept function and asked about a widget: neither was touched.
        Run("ProbeDo('points-alive')");
        CHECK(Logged("ok the kept function is still called") == 1 && Logged("ok the widget is still alive") == 1 && Logged("ok the object is still alive") == 1 && Logged("ok objects: numbers made up, and those of a widget and of a function") == 1 && Logged("FAIL") == 0);
        Run("T_THREAD = type(ProbeNothing) .. type(PROBE_NOTHING)");
        CHECK(String("T_THREAD") == "nilnil");
        // Nothing was taken away either.
        CHECK(revision && CharacterChoices::RevisionOf(subject) == revision && CharacterChoices::Of(subject)[0] == choice);
        CHECK(ExtensionTables::g_eventNames && ExtensionTables::g_loadWork && NetClient::s_unknownMessageHandler && SFile::FileExists("Probe\\Alias.txt") && SFile::FileExists("Probe\\Given.txt"));
    }

    Case("cost of a call");
    {
        FrameScript_RegisterFunction("ClientAdd", ClientAdd);

        for (const char* name : { "ClientAdd", "ProbeAdd", "ProbeSecure" }) {
            std::string source = std::string("local f = ") + name + "\nfor i = 1, 1000000 do f(i, 1) end";
            double best = 1e9;

            for (int run = 0; run < 5; run++) {
                auto start = std::chrono::steady_clock::now();
                Run(source.c_str());
                double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / 1e6;
                best = ns < best ? ns : best;
            }

            printf("    %-12s %.1f ns a call (best of 5 runs of a million)\n", name, best);
        }

        CHECK(Number("ERRS") == -12345);
    }

    Case("the client closes: the last call works, then nothing answers");
    {
        s_log.clear();
        Run("T_HELD = ProbeAdd");
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ARCHIVES);
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ENGINE);
        // The client closes from inside the world: the stage comes first, the end of the world after it.
        Ecs::WorldEnter(1);
        Frame();
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_CLOSING);
        // During the call the tables still served.
        CHECK(Logged("stage 3") == 1 && Logged("read alias status=0 exists=1") == 2);
        // The stage is told outside every script, and with it the widgets and the kept functions are gone.
        CHECK(Logged("stage 3 secure=1") == 1 && probeObject->m_handle == 0);
        delete probeObject;
        CHECK(Logged("ok progress closing") == 1 && Logged("ok shaders closing") == 1);
        // The list it gave during the call is gone with all the others.
        CHECK(Logged("ok looks closing, kept") == 1 && LooksAreForgotten());
        CHECK(!LoadListener::g_elements && !LoadListener::g_parsed && !LoadListener::g_source && !LoadListener::g_loads);
        // The window the DLL opened at its start, and the one it opened during the call.
        CHECK(ProgressWindows() == 0);
        CHECK(!ExtensionTables::g_eventNames && !ExtensionTables::g_loadWork && !ExtensionTables::g_characterCreate && !NetClient::s_unknownMessageHandler);
        CHECK(!SFile::FileExists("Probe\\Alias.txt") && !SFile::FileExists("Probe\\Given.txt") && SFile::FileExists("Interface\\GlueXML\\GlueXML.toc"));
        CHECK(Message(client, unknown, sizeof(unknown), &read) == 0);
        Run("local ok, message = pcall(T_HELD, 2, 3); T_CLOSED = tostring(ok) .. ' ' .. message; local ok2, message2 = pcall(ProbeDo, 'files'); T_CLOSED2 = tostring(ok2) .. ' ' .. message2");
        printf("    %s\n", String("T_CLOSED").c_str());
        CHECK(String("T_CLOSED") == "false [string \"test\"]:1: the function ProbeAdd of an extension is no longer there");
        CHECK(String("T_CLOSED2") == "false [string \"test\"]:1: the function ProbeDo of an extension is no longer there");
        // An object a script still holds: its methods raise, and nobody is told of its end, then or with the context.
        Run("local ok, message = pcall(O_PROBE.Number, O_PROBE); T_CLOSED = tostring(ok) .. ' ' .. message .. ' ' .. type(O_PROBE) .. tostring(getmetatable(O_PROBE)); O_PROBE = nil; collectgarbage()");
        printf("    %s\n", String("T_CLOSED").c_str());
        CHECK(Number("O_BEFORE") > 0 && String("T_CLOSED") == "false [string \"test\"]:1: the function Probe.Number of an extension is no longer there userdatafalse");
        // A new context no longer gets them.
        FrameScript_Flush();
        Run("T_NONE = type(ProbeAdd) .. type(ProbeDo)");
        CHECK(String("T_NONE") == "nilnil");
        Frame();
        Ecs::WorldLeave();
        PrintLog("after-closing");
        CHECK(Logged("ok after-closing frame failures=0") == 1 && Logged("ok after-closing world-leave failures=0") == 1);
        Ecs::ExtensionHostStop();
        CHECK(Logged("ok after-closing stop failures=0") == 1 && Logged("stopped") == 1);
        PrintLog(" objects: ");
        CHECK(Logged("twice 0, after the closing stage 0") == 1);
        CHECK(Logged("FAIL") == 0);
    }

    Case("a host that sets everything and refuses to start");
    {
        s_log.clear();
        SetEnvironmentVariableA("EXT_TABLES_PROBE", "refuse");
        Run("seterrorhandler(function(message) ERR = message; ERRS = (ERRS or 0) + 1 end)");
        CHECK(!Load());
        SetEnvironmentVariableA("EXT_TABLES_PROBE", nullptr);
        CHECK(Logged("refusing to start") == 1 && Logged("did not start") == 1);
        CHECK(Logged("ok looks start, kept") == 1 && LooksAreForgotten());
        CHECK(ProgressWindows() == 0);
        CHECK(!GetModuleHandleW((s_folder + L"\\tables_probe.dll").c_str()));
        CHECK(!ExtensionTables::g_eventNames && !ExtensionTables::g_loadWork && !ExtensionTables::g_characterCreate && !NetClient::s_unknownMessageHandler);
        CHECK(!SFile::FileExists("Probe\\Alias.txt") && !SFile::FileExists("Probe\\Given.txt"));
        // It registered at once into the context in place: the closures are there and reach nothing.
        Run("local ok, message = pcall(ProbeAdd, 2, 3); T_REFUSED = tostring(ok) .. ' ' .. message");
        CHECK(String("T_REFUSED") == "false [string \"test\"]:1: the function ProbeAdd of an extension is no longer there");
        CHECK(Message(client, unknown, sizeof(unknown), &read) == 0);
    }

    Case("a host stopped without the closing stage, a script still holding its function");
    {
        s_log.clear();
        CHECK(Load());
        Run("T_AGAIN = ProbeAdd(2, 3)");
        CHECK(Number("T_AGAIN") == 5);
        CHECK(Message(client, unknown, sizeof(unknown), &read) == 1);
        // The world ends before any closing stage: the tables serve in the notice of its end.
        Ecs::WorldEnter(1);
        Frame();
        Ecs::WorldLeave();
        PrintLog("world-leave");
        CHECK(Logged("world-leave serving state=1 toc=1") == 1);
        Ecs::ExtensionHostStop();
        CHECK(Logged("stopped") == 1 && Logged("after-closing") == 0);
        CHECK(Logged("ok looks start, kept") == 1 && LooksAreForgotten());
        CHECK(!GetModuleHandleW((s_folder + L"\\tables_probe.dll").c_str()));
        // The function the probe gave went with its code.
        ShowLook();
        Run("local ok, message = pcall(ProbeAdd, 2, 3); T_STOPPED = tostring(ok) .. ' ' .. message");
        CHECK(String("T_STOPPED") == "false [string \"test\"]:1: the function ProbeAdd of an extension is no longer there");
        CHECK(Message(client, unknown, sizeof(unknown), &read) == 0);
        CHECK(!SFile::FileExists("Probe\\Alias.txt"));
        CHECK(Logged("FAIL") == 0);
    }

    Case("a small host gives a character its choices");
    {
        s_log.clear();
        ExtensionTables::Publish();
        CHECK(Ecs::ExtensionHostLoadFile((s_folder + L"\\host_looks.dll").c_str()));
        Frame();
        Frame();
        PrintLog("host-looks");
        CHECK(s_log.size() == 2 && Logged("host-looks revision 1 drawn 0 newer 0 set 0 kept 0 fates 255 255 255 last 0:999") == 1 && Logged("host-looks cleared 1 left 0") == 1);
        Ecs::ExtensionHostStop();
        CHECK(!GetModuleHandleW((s_folder + L"\\host_looks.dll").c_str()));
    }

    Case("the function for refused programs blocks on another thread while the host is stopped");
    {
        s_log.clear();
        CHECK(Load());
        Run("ProbeDo('shader-block')");
        Sleep(200);
        auto start = std::chrono::steady_clock::now();
        Ecs::ExtensionHostStop();
        double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        printf("    the stop took %.1f s\n", waited);
        CHECK(waited > 0.5 && waited < 3.0 && ProgressWindows() == 0 && Logged("left loaded") == 0);
        CHECK(!GetModuleHandleW((s_folder + L"\\tables_probe.dll").c_str()));
    }

    Case("a read that blocks on another thread while the host is stopped");
    {
        s_log.clear();
        CHECK(Load());
        Run("ProbeDo('read-block')");
        Sleep(300);
        auto start = std::chrono::steady_clock::now();
        Ecs::ExtensionHostStop();
        double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        printf("    the stop took %.1f s\n", waited);
        PrintLog("left loaded");
        // Five seconds, then the client goes on and the code of the DLL stays for the thread that is in it.
        CHECK(waited > 4.5 && waited < 6.3);
        CHECK(Logged("still inside a read of a file on another thread: left loaded") == 1);
        CHECK(GetModuleHandleW((s_folder + L"\\tables_probe.dll").c_str()) != nullptr);
        Sleep(2500);
    }

    FrameScript_Destroy();
    Ecs::Shutdown();

    SetCurrentDirectoryA(temp);
    std::string remove = "cmd /c rmdir /s /q \"" + work + "\"";
    system(remove.c_str());

    printf("RESULT %s: %d checks, %d failed\n", g_failures ? "FAIL" : "PASS", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
