#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <windows.h>
#include "engine/console/ConsoleVar.h"
#include "engine/event/Event.h"
#include "engine/ui/script/FrameScript.h"
#include "third-party/lua-5.1/src/lua.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "game/app/Client.h"
// The entity host is not in every client this tool is built on: without it, an "entity" is an object of the manager.
#if __has_include("game/ecs/Ecs.h")
#include "game/ecs/Ecs.h"
#define SCRIPTED_WORLD_HAS_ECS 1
#endif
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/AuraData.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/character-select/CharacterSelection.h"
#include "game/ui/login/CGlueMgr.h"

// The frame handler of the tool. It runs in each frame before the client polls its connection: it moves the clock,
// plays the step of the scene that is due, then hands the client what the server wrote.

static FILE* s_log;
static FILE* s_trace;
static uint32_t s_frame;
static const Scene* s_scene;
static Script s_script;
static size_t s_step;
static bool s_stepArmed;
static uint32_t s_stepSince;
static bool s_started;
static uint32_t s_sceneStart;
static uint32_t s_checks;
static uint32_t s_failedChecks;
static uint32_t s_assertions;
static bool s_ended;
static bool s_closing;
static char s_commandLine[2048];
static bool s_closed;
static bool s_badArguments;

const char* Option(const char* name, const char* fallback) {
    // "-name value" on the command line.
    static char values[8][256];
    static uint32_t next;

    if (!s_commandLine[0]) {
        strncpy(s_commandLine, GetCommandLineA(), sizeof(s_commandLine) - 1);
    }

    char key[64];
    snprintf(key, sizeof(key), " -%s ", name);
    const char* found = strstr(s_commandLine, key);

    if (!found) {
        return fallback;
    }

    found += strlen(key);
    char* value = values[next++ % 8];
    size_t length = 0;

    while (found[length] && found[length] != ' ' && length < 255) {
        value[length] = found[length];
        length++;
    }

    value[length] = '\0';
    return value;
}

static void Open() {
    if (!s_log && !s_closed) {
        CreateDirectoryA("Logs", nullptr);
        s_log = fopen("Logs\\ScriptedWorld.log", "w");
        s_trace = fopen("Logs\\ScriptedWorld.trace", "w");
    }
}

uint32_t SceneTime() {
    return s_started ? ClockNow() - s_sceneStart : 0;
}

static void Write(bool trace, const char* format, va_list args) {
    Open();
    char text[4096];
    vsnprintf(text, sizeof(text), format, args);

    if (s_log) {
        fprintf(s_log, "[%6u %7u] %s\n", s_frame, SceneTime(), text);
        fflush(s_log);
    }

    // The trace has no time: the same things in the same order, whatever the speed of the disk.
    if (trace && s_trace) {
        fprintf(s_trace, "step %u: %s\n", static_cast<uint32_t>(s_step), text);
        fflush(s_trace);
    }
}

void Log(const char* format, ...) {
    va_list args;
    va_start(args, format);
    Write(false, format, args);
    va_end(args);
}

void Trace(const char* format, ...) {
    va_list args;
    va_start(args, format);
    Write(true, format, args);
    va_end(args);
}

void Check(bool ok, const char* format, ...) {
    char text[4096];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    s_checks++;

    if (!ok) {
        s_failedChecks++;
    }

    Trace("check %s: %s", ok ? "ok" : "FAILED", text);
}

// Assertions come from any thread of the client. Each place is written once when it first fails and counted; the
// table is written at the end. The ones named here are in code this tool is not there to prove (the model loader, the
// character textures, the end of the threads): they are counted apart and do not fail a scene.
struct AssertionPlace {
    std::string where;
    uint32_t count = 0;
    bool outside = false;
};

static std::mutex s_assertionLock;
static std::map<std::string, AssertionPlace> s_assertionPlaces;
static uint32_t s_outsideAssertions;
static const uint32_t OUTSIDE_CEILING = 8;

// What happens after the verdict, when the log is closed: added at its end.
static void WriteLate(const char* what, const char* detail) {
    if (FILE* late = fopen("Logs\\ScriptedWorld.log", "a")) {
        fprintf(late, "%s %s\n", what, detail);
        fclose(late);
    }
}

// By file and by expression: another assertion of the same file counts.
static bool OutsideAssertion(const char* file, const char* text) {
    static const struct {
        const char* file;
        const char* expression;
    } outside[] = {
        // The count of mip levels of the character textures, when the client closes.
        { "game/entities/appearance/CharacterComponent.cpp", "mipBitsCount == 10" },
        // The slots of thread storage, at the start and at the end of the threads.
        { "engine/platform/win64/Tls.cpp", "index < (64 - 1)" },
        // The keyboard screen of one maker, started before the first frame.
        { "game/ui/lcd/LCDConnection.cpp", "CLCDConnection::g_lInitCount >= 0" },
    };

    for (const auto& place : outside) {
        if (!strcmp(file, place.file) && !strcmp(text, place.expression)) {
            return true;
        }
    }

    return false;
}

void NoteAssertion(const char* file, int32_t line, const char* text) {
    file = file ? file : "";
    text = text ? text : "";

    // The path from the root of the source.
    for (const char* root : { "/engine/", "/game/", "/common/", "/tools/" }) {
        const char* found = strstr(file, root);

        if (found) {
            file = found + 1;
            break;
        }
    }

    char where[1024];
    snprintf(where, sizeof(where), "%s (%d): %s", file, line, text);

    // The verdict is given under the same lock: an assertion of another thread is counted before it or written after it.
    std::lock_guard<std::mutex> lock(s_assertionLock);

    // After the verdict the log is closed and the exit code is given: what fails then is added to the log, where the
    // script that ran the program looks for it.
    if (s_closed) {
        if (!OutsideAssertion(file, text)) {
            WriteLate("ASSERTION AFTER THE VERDICT", where);
        }

        return;
    }

    AssertionPlace& place = s_assertionPlaces[where];

    if (!place.count) {
        place.where = where;
        place.outside = OutsideAssertion(file, text);
        Log("ASSERTION%s %s", place.outside ? " (outside)" : "", where);
    }

    place.count++;

    // A place outside is known for a few failures in a run: far more of them is something new.
    if (place.outside && place.count == OUTSIDE_CEILING + 1) {
        Log("ASSERTION %s: more than the %u times a run is known for", where, OUTSIDE_CEILING);
    }

    if (place.outside && place.count <= OUTSIDE_CEILING) {
        s_outsideAssertions++;
    } else {
        s_assertions++;
    }
}

// Called with the lock held.
static void WriteAssertions() {
    for (const auto& entry : s_assertionPlaces) {
        Log("assertion %u times%s: %s", entry.second.count, entry.second.outside ? " (outside)" : "", entry.second.where.c_str());
    }
}

// ---- The ways out (Network.cpp)

static std::atomic<uint32_t> s_waysOut{ 0 };
static uint32_t s_urls;

void NoteUrl(const char* how, const char* url) {
    s_urls++;
    Trace("network: the client wants to %s %s: answered no", how, url ? url : "");
}

void NoteWayOut(const char* function, const char* detail) {
    std::lock_guard<std::mutex> lock(s_assertionLock);
    s_waysOut++;

    // After the verdict, as an assertion: the script that ran the program finds it in the log.
    if (s_closed) {
        char what[1024];
        snprintf(what, sizeof(what), "%s %s", function, detail ? detail : "");
        WriteLate("WAY OUT AFTER THE VERDICT", what);
        return;
    }

    Log("network: WAY OUT refused: %s %s", function, detail ? detail : "");
}

void NoteUnread(uint32_t opcode, uint32_t read, uint32_t size) {
    if (g_server.unreadAllowed) {
        Trace("the handler of %s read %u of %u bytes (the scene allows it)", OpcodeName(opcode), read, size);
    } else {
        Check(false, "the handler of %s read %u of the %u bytes the server wrote", OpcodeName(opcode), read, size);
    }
}

void RunLua(const char* source) {
    Log("lua: %s", source);
    FrameScript_Execute(source, "ScriptedWorld", nullptr);
}

bool LuaGlobal(const char* name, std::string& value) {
    lua_State* L = FrameScript_GetContext();

    if (!L) {
        return false;
    }

    lua_getglobal(L, name);
    const char* text = lua_tostring(L, -1);
    bool found = text != nullptr;

    if (found) {
        value = text;
    }

    lua_pop(L, 1);
    return found;
}

void TraceLines(const char* table) {
    lua_State* L = FrameScript_GetContext();

    if (!L) {
        return;
    }

    lua_getglobal(L, table);

    if (lua_istable(L, -1)) {
        int32_t count = static_cast<int32_t>(lua_objlen(L, -1));

        for (int32_t i = 1; i <= count; i++) {
            lua_rawgeti(L, -1, i);
            const char* text = lua_tostring(L, -1);
            Trace("  addon: %s", text ? text : "(not a text)");
            lua_pop(L, 1);
        }

        for (int32_t i = count; i >= 1; i--) {
            lua_pushnil(L);
            lua_rawseti(L, -2, i);
        }
    }

    lua_pop(L, 1);
}

// ---- What the scenes test

// The screen of the glue, as its own Lua keeps it; empty while the glue sleeps under the game.
static bool GlueScreenIs(const char* screen) {
    if (ClntObjMgrGetCurrent() || !CGlueMgr::AreScriptFunctionsLoaded()) {
        return false;
    }

    lua_State* L = FrameScript_GetContext();
    lua_getglobal(L, "CURRENT_GLUE_SCREEN");
    const char* current = lua_tostring(L, -1);
    bool same = current && !SStrCmpI(current, screen, STORM_MAX_STR);
    lua_pop(L, 1);
    return same;
}

bool AtLogin() {
    return GlueScreenIs("login") && CGlueMgr::m_idleState == IDLE_NONE;
}

bool AtCharacterList() {
    return GlueScreenIs("charselect") && CGlueMgr::m_idleState == IDLE_NONE && CCharacterSelection::s_characterList.Count() > 0;
}

bool InWorld() {
    return ClntObjMgrGetCurrent() && ClntObjMgrGetActivePlayerObj() && g_clientConnection && g_clientConnection->m_inGame;
}

bool HasObject(uint64_t guid) {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();
    WOWGUID wowGuid;
    wowGuid.m_guid = guid;
    return mgr && mgr->m_objects.Ptr(wowGuid.GetLow(), CHashKeyGUID(guid));
}

bool InLazyList(uint64_t guid) {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();
    WOWGUID wowGuid;
    wowGuid.m_guid = guid;
    return mgr && mgr->m_lazyCleanupObjects.Ptr(wowGuid.GetLow(), CHashKeyGUID(guid));
}

// ---- What the client holds, read from its own objects: the scenes compare it with what the server sent.

static CGObject_C* FindObject(uint64_t guid) {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();
    WOWGUID wowGuid;
    wowGuid.m_guid = guid;
    return mgr ? mgr->m_objects.Ptr(wowGuid.GetLow(), CHashKeyGUID(guid)) : nullptr;
}

bool ClientField(uint64_t guid, uint16_t index, uint32_t& value) {
    CGObject_C* object = FindObject(guid);

    if (!object) {
        return false;
    }

    value = reinterpret_cast<const uint32_t*>(object->m_obj)[index];
    return true;
}

bool ClientPlace(uint64_t guid, float& x, float& y, float& z) {
    CGObject_C* object = FindObject(guid);

    if (!object || object->m_typeId == ID_ITEM || object->m_typeId == ID_CONTAINER) {
        return false;
    }

    C3Vector position = object->GetPosition();
    x = position.x;
    y = position.y;
    z = position.z;
    return true;
}

bool ClientFacing(uint64_t guid, float& facing) {
    CGObject_C* object = FindObject(guid);

    if (!object || object->m_typeId == ID_ITEM || object->m_typeId == ID_CONTAINER) {
        return false;
    }

    facing = object->GetFacing();
    return true;
}

std::vector<AuraSlot> ClientAuras(uint64_t guid) {
    std::vector<AuraSlot> auras;
    CGObject_C* object = FindObject(guid);

    if (!object || (object->m_typeId != ID_UNIT && object->m_typeId != ID_PLAYER)) {
        return auras;
    }

    Unit unit = Unit::From(object);

    // The index of an aura in the unit is its slot (Units::OnAuraUpdate).
    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        const AuraData* aura = Units::GetAura(unit, i);

        if (aura && aura->m_spellId) {
            auras.push_back({ static_cast<uint8_t>(i), static_cast<uint32_t>(aura->m_spellId), aura->m_flags, aura->m_level, aura->m_stackCount, aura->m_creator.m_guid, static_cast<uint32_t>(aura->m_duration) });
        }
    }

    return auras;
}

// ---- Observers of fields. The client calls functions when a message changes a field (the health bar, the model of a
// new display): that the word is stored says nothing of them. The tool adds one of its own on the health of units and
// players, called for every message that carries the field, and counts its calls for each object.

static std::map<uint64_t, uint32_t> s_healthObserved;
static bool s_observing;

static int32_t HealthObserved(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    s_healthObserved[guid.m_guid]++;
    return 1;
}

// From the first frame in a world: the tables of the types are there. The server starts its own count then.
static void ObserveFields() {
    if (s_observing || !InWorld()) {
        return;
    }

    s_observing = true;
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldHealth), sizeof(uint32_t), HealthObserved, nullptr, HANDLER_PRIORITY_NORMAL, 1);
    s_healthObserved.clear();
    g_server.healthSent.clear();
}

uint32_t ClientHealthObserved(uint64_t guid) {
    auto found = s_healthObserved.find(guid);
    return found == s_healthObserved.end() ? 0 : found->second;
}

// The display the model of a unit was made for: set by the client's own observer of the display field.
uint32_t ClientModelDisplay(uint64_t guid) {
    CGObject_C* object = FindObject(guid);

    if (!object || (object->m_typeId != ID_UNIT && object->m_typeId != ID_PLAYER)) {
        return 0;
    }

    const CreatureDisplayRow* display = Unit::From(object).State().m_appearance->m_displayInfo;
    return display ? display->id : 0;
}

// The file of the model a unit holds, as the model names it. Empty without a model.
std::string ClientModelFile(uint64_t guid) {
    CGObject_C* object = FindObject(guid);

    if (!object || (object->m_typeId != ID_UNIT && object->m_typeId != ID_PLAYER)) {
        return {};
    }

    const CM2Model* model = Unit::From(object)->m_worldModel;
    return model && model->m_shared ? model->m_shared->m_fileName : "";
}

// Whether the model a unit holds, and what hangs on it, is read from the disk.
bool ClientModelLoaded(uint64_t guid) {
    CGObject_C* object = FindObject(guid);

    if (!object || (object->m_typeId != ID_UNIT && object->m_typeId != ID_PLAYER)) {
        return false;
    }

    CM2Model* model = Unit::From(object)->m_worldModel;
    return model && model->IsLoaded(0, 1);
}

int32_t ClientDisplayState(uint64_t guid) {
    GameObject object = GameObject::Find(WOWGUID{ guid });
    return object ? GameObjects::GetDisplayState(object) : -1;
}

bool ClientDead(uint64_t guid) {
    CGObject_C* object = FindObject(guid);
    return object && (object->m_typeId == ID_UNIT || object->m_typeId == ID_PLAYER) && Units::IsDeadOrGhost(Unit::From(object));
}

uint32_t ObjectsInManager() {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();
    uint32_t count = 0;

    if (mgr) {
        for (CGObject_C* object = mgr->m_objects.Head(); object; object = mgr->m_objects.Next(object)) {
            count++;
        }
    }

    return count;
}

uint32_t ObjectsOutOfRange() {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();
    uint32_t count = 0;

    if (mgr) {
        for (CGObject_C* object = mgr->m_lazyCleanupObjects.Head(); object; object = mgr->m_lazyCleanupObjects.Next(object)) {
            count++;
        }
    }

    return count;
}

void CloseClient() {
    s_closing = true;
    ClientPostClose(STARTUP_STRING_NONE);
}

void TraceOutOfRange(uint32_t typeId) {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();

    if (!mgr) {
        return;
    }

    char text[1024] = "";
    size_t length = 0;

    for (CGObject_C* object = mgr->m_lazyCleanupFifo[typeId - 1].Head(); object && length < sizeof(text) - 40; object = mgr->m_lazyCleanupFifo[typeId - 1].Next(object)) {
        length += static_cast<size_t>(snprintf(text + length, sizeof(text) - length, " %u (for %u ms)", static_cast<uint32_t>(object->m_obj->m_guid.m_guid), ClockNow() - object->m_disableTime));
    }

    Trace("out of range, type %u, oldest first:%s", typeId, text);
}

uint32_t Entities() {
#if defined(SCRIPTED_WORLD_HAS_ECS)
    return Ecs::ObjectCount();
#else
    return ObjectsInManager() + ObjectsOutOfRange();
#endif
}

uint32_t MapOfManager() {
    return ClntObjMgrGetCurrent() ? ClntObjMgrGetMapID() : 0xFFFFFFFF;
}

// ---- The steps every scene has

void Script::After(uint32_t ms, const char* text, std::function<void()> action) {
    this->steps.push_back({ ms, 0, text, nullptr, std::move(action) });
}

void Script::When(const char* text, std::function<bool()> test, uint32_t timeoutMs, std::function<void()> action) {
    this->steps.push_back({ 0, timeoutMs, text, std::move(test), std::move(action) });
}

static ArgumentEntry s_list("list");

void StepsLogin(Script& script) {
    script.When("the login screen is there: log in", AtLogin, 120000, [] {
        LinkInstallLogin();

        if (CVar* realm = CVar::Lookup("realmName")) {
            realm->Set("Scripted", true, false, false, true);
        }

        CGlueMgr::m_acceptedTOS = 1;
        CGlueMgr::m_acceptedEULA = 1;
        RunLua("DefaultServerLogin('SCRIPT', 'x')");
    });
}

void StepsEnterWorld(Script& script) {
    StepsLogin(script);
    StepsEnterWorldFromList(script);
}

void StepsEnterWorldFromList(Script& script) {
    if (const uint32_t stay = atoi(Option("list", "0"))) {
        script.When("the character list is there: stay", AtCharacterList, 60000, [] {
            RunLua("SelectCharacter(1)");
        });
        script.After(stay, "the stay at the character list is over", [] {});
    }

    script.When("the character list is there: enter the world", AtCharacterList, 60000, [] {
        RunLua("SelectCharacter(1) EnterWorld()");
    });
    script.When("the character is in the world", InWorld, 300000, [] {
        Check(HasObject(g_server.player.guid), "the client has the character");
        Check(MapOfManager() == g_server.mapId, "the object manager is on map %u", g_server.mapId);
        Trace("objects %u, entities %u", ObjectsInManager(), Entities());

        // In the log only: two runs that differ by this setting must write the same trace.
        if (CVar* deferred = CVar::Lookup("entityLogicDeferred")) {
            Log("entityLogicDeferred is %d", deferred->m_intValue);
        }
    });
}

void StepsLogout(Script& script) {
    script.After(0, "log out", [] {
        RunLua("Logout()");
    });
    script.When("back at the character list", AtCharacterList, 60000, [] {
        Check(Entities() == 0, "no entity is left after the logout (%u)", Entities());
    });
}

void StepsQuit(Script& script) {
    script.After(500, "quit the game", [] {
        s_closing = true;
        RunLua("QuitGame()");
    });
}

// ---- The frame

static void End(const char* why) {
    if (!s_ended) {
        s_ended = true;
        Log("scene ended: %s", why);
    }

    if (!s_closing) {
        s_closing = true;
        ClientPostClose(STARTUP_STRING_NONE);
    }
}

static int32_t Frame(const void* data, void* param) {
    s_frame++;
    ClockFrame();

    // Nothing to play: the client is closed at once, with its verdict.
    if (s_badArguments && !s_closing) {
        s_closing = true;
        ClientPostClose(STARTUP_STRING_NONE);
    }

    if (!s_started) {
        s_started = true;
        s_sceneStart = ClockNow();
        s_stepSince = ClockNow();
    }

    if (!s_ended && s_step < s_script.steps.size()) {
        Script::Step& step = s_script.steps[s_step];
        uint32_t waited = ClockNow() - s_stepSince;
        bool due = step.test ? step.test() : waited >= step.delay;

        if (due) {
            Trace("== %s", step.text.c_str());

            if (step.action) {
                step.action();
            }

            s_step++;
            s_stepSince = ClockNow();
        } else if (step.test && waited > step.timeout) {
            Check(false, "waited %u ms for: %s", step.timeout, step.text.c_str());
            End("a step did not come");
        }
    } else if (!s_ended) {
        s_ended = true;
        Log("scene ended: every step was played");

        if (!s_closing) {
            s_closing = true;
            ClientPostClose(STARTUP_STRING_NONE);
        }
    }

    MemoryFrame();
    ObserveFields();
    LinkFrame();
    return 1;
}

// The arguments other source files entered. A function holds the list: it is there before the first entry is made.
static std::vector<std::string>& EnteredArguments() {
    static std::vector<std::string> names;
    return names;
}

ArgumentEntry::ArgumentEntry(const char* name) {
    EnteredArguments().push_back(name);
}

// Every argument is "-name value" with a name of this list: a misspelt one would otherwise be a default nobody chose.
// The values of the arguments of the program itself: a number read from letters would be 0 without a word.
static bool ValueUnderstood(const std::string& name, const std::string& value) {
    bool digits = !value.empty() && value.size() <= 9 && value.find_first_not_of("0123456789") == std::string::npos;

    if (name == "stay" || name == "memory" || name == "hair" || name == "hour") {
        return digits;
    }

    if (name == "looks") {
        return !value.empty() && value.find_first_not_of("0123456789,") == std::string::npos;
    }

    if (name == "pace") {
        return value == "0" || value == "1";
    }

    if (name == "clock") {
        return value == "frames" || value == "real";
    }

    return true;
}

static bool CheckArguments() {
    static const char* const known[] = { "scene", "pace", "clock", "stay", "drop", "memory" };
    const char* text = GetCommandLineA();
    bool ok = true;

    // The program itself, between quotes or not.
    if (*text == '"') {
        text = strchr(text + 1, '"');
        text = text ? text + 1 : "";
    } else {
        while (*text && *text != ' ') {
            text++;
        }
    }

    std::vector<std::string> words;

    while (*text) {
        while (*text == ' ') {
            text++;
        }

        const char* end = text;

        while (*end && *end != ' ') {
            end++;
        }

        if (end != text) {
            words.emplace_back(text, end);
        }

        text = end;
    }

    for (size_t i = 0; i < words.size(); i += 2) {
        bool found = false;

        for (const char* name : known) {
            found = found || (words[i][0] == '-' && words[i].substr(1) == name);
        }

        for (const std::string& name : EnteredArguments()) {
            found = found || (words[i][0] == '-' && words[i].substr(1) == name);
        }

        // The first of two would be the one taken, without a word.
        for (size_t j = 0; found && j < i; j += 2) {
            if (words[j] == words[i]) {
                Trace("argument not understood: %s is given twice", words[i].c_str());
                ok = false;
                break;
            }
        }

        if (!found) {
            Trace("argument not understood: %s", words[i].c_str());
            ok = false;
        } else if (i + 1 >= words.size() || (words[i + 1][0] == '-' && !isdigit(static_cast<uint8_t>(words[i + 1][1])))) {
            Trace("argument not understood: %s has no value", words[i].c_str());
            ok = false;
            i--;
        } else if (!ValueUnderstood(words[i].substr(1), words[i + 1])) {
            Trace("argument not understood: %s does not take %s", words[i].c_str(), words[i + 1].c_str());
            ok = false;
        }
    }

    return ok;
}

#if defined(WOWDECOMP_ASSERTIONS)
static const char* const s_assertionsBuilt = "assertions compiled in";
#else
static const char* const s_assertionsBuilt = "NO assertion compiled in";
#endif

void DriverVerdict(const char* verdict) {
    const char* scene = s_scene ? s_scene->name : Option("scene", "1");
    Open();

    // The peak of memory is not the same in two runs: it is kept out of the trace.
    if (s_trace) {
        fprintf(s_trace, "VERDICT: %s | scene %s | %s\n", verdict, scene, s_assertionsBuilt);
        fflush(s_trace);
    }

    Log("VERDICT: %s | scene %s | %s | peak memory %u MB", verdict, scene, s_assertionsBuilt, MemoryPeakMb());
}

void DriverStart() {
    Open();
    const char* name = Option("scene", "1");
    s_scene = FindScene(name);
    ClockConfigure(!strcmp(Option("clock", "frames"), "real"), strcmp(Option("pace", "1"), "0") != 0);
    Trace("this program: %s", s_assertionsBuilt);

    const char* drop = Option("drop", "");
    bool dropKnown = !*drop || !strcmp(drop, "auras") || !strcmp(drop, "moves") || !strcmp(drop, "values") || !strcmp(drop, "destroy");

    if (!dropKnown) {
        Trace("argument not understood: -drop %s", drop);
    }

    bool memory = MemoryLimit();

    if (!CheckArguments() || !dropKnown || !memory) {
        s_badArguments = true;
        s_ended = true;
    } else if (!s_scene) {
        Trace("argument not understood: no scene named %s", name);
        s_badArguments = true;
        s_ended = true;
    } else {
        Trace("scene %s: %s", s_scene->name, s_scene->text);
        g_server.drop = Option("drop", "");

        if (!g_server.drop.empty()) {
            Trace("the server keeps back: %s", g_server.drop.c_str());
        }

        s_scene->build(s_script);
    }

    // The tables of the real functions behind the wrapped names are kept in the program by this.
    Log("wrapped names: %p %p", g_linkReal[0], g_networkReal[0]);
    EventRegisterEx(EVENT_ID_POLL, Frame, nullptr, 10.0f);
}

int32_t DriverExitCode(int32_t clientResult) {
    // Held to the end: no assertion and no way out of another thread falls between the count and the closed log.
    std::lock_guard<std::mutex> lock(s_assertionLock);
    bool played = s_scene && s_step >= s_script.steps.size();
    int32_t code = 0;
    const char* verdict = "PASS";

    if (MemoryRefused()) {
        code = 123;
        verdict = "FAIL (more memory than allowed)";
    } else if (s_badArguments) {
        code = 7;
        verdict = "FAIL (an argument was not understood)";
    } else if (s_waysOut) {
        code = 6;
        verdict = "FAIL (the client tried to leave the computer)";
    } else if (s_failedChecks) {
        code = 1;
        verdict = "FAIL (a check of the scene)";
    } else if (!played) {
        code = 2;
        verdict = "FAIL (the scene did not reach its end)";
    } else if (s_assertions) {
        code = 3;
        verdict = "FAIL (assertions of the client)";
    } else if (clientResult) {
        code = 5;
        verdict = "FAIL (the client returned an error)";
    }

    WriteAssertions();
    Log("network: %u addresses asked for and answered no, %u ways out refused", s_urls, s_waysOut.load());
    Log("steps %u of %u, checks %u, failed %u, assertions %u, assertions outside %u, client result %d", static_cast<uint32_t>(s_step), static_cast<uint32_t>(s_script.steps.size()), s_checks, s_failedChecks, s_assertions, s_outsideAssertions, clientResult);
    DriverVerdict(verdict);

    if (s_log) {
        fclose(s_log);
        fclose(s_trace);
        s_log = nullptr;
        s_trace = nullptr;
        s_closed = true;
    }

    return code;
}
