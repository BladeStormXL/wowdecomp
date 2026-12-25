// Drives the world of entities and the extension host as the client does, without the game: a fake object manager, a
// small loader of extension DLLs, and the cases the host must stand. Prints one line a case and ends with RESULT.
//
// EcsHostTest [folder of probe.dll and sample.dll] [--no-fault]
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <psapi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "game/ecs/Ecs.h"
#include "game/ecs/Host.h"
#include "tools/ecs-host-test/probe.h"

// Counted by the threads of the cases too.
static std::atomic<int> s_failures;
static std::atomic<int> s_checks;

// The address check keeps freed memory aside: the process grows whatever the host does.
#if defined(__has_feature) && __has_feature(address_sanitizer)
static const bool s_memoryChecks = false;
#else
static const bool s_memoryChecks = true;
#endif

#define CHECK(condition) do { s_checks++; if (!(condition)) { s_failures++; printf("  FAIL line %d: %s\n", __LINE__, #condition); fflush(stdout); } } while (0)

// ---- A fake client

struct Object {
    uint64_t guid;
    uint32_t typeId;
    bool self;
    bool ready;
    uint64_t entity;
    std::vector<uint32_t> fields;
    std::vector<ext_aura> auras; // its slots that hold a spell
    ext_cast cast;
};

static std::unordered_map<uint64_t, Object*> s_objects; // present
static std::unordered_map<uint64_t, Object*> s_lazy;    // out of range, kept for a while
static std::vector<std::string> s_log;
static uint32_t s_logFromHostCode;
static bool s_transportGone; // the place of an object cannot be worked out any more
static float s_moved;         // how far every object went since it was made
static uint32_t s_transformCalls;
static uint32_t s_clock = 5000;
static uint32_t s_auraCalls;
static uint32_t s_castCalls;

static uint32_t FieldCount(const Object* object) {
    static const uint32_t counts[8] = { 6, 64, 138, 148, 324, 18, 12, 36 };
    return object->self ? 1326 : counts[object->typeId];
}

static void ClientLog(const char* name, int32_t level, const char* text) {
    char line[700];
    snprintf(line, sizeof(line), "%s %d %s", name ? name : "host", level, text);
    s_log.push_back(line);
}

static Ecs::Client MakeClient() {
    Ecs::Client client = {};
    client.ready = [](void* object) { return static_cast<Object*>(object)->ready; };
    client.fieldCount = [](void* object) { return static_cast<uint32_t>(static_cast<Object*>(object)->fields.size()); };
    client.fields = [](void* object) { return static_cast<const uint32_t*>(static_cast<Object*>(object)->fields.data()); };
    client.transform = [](void* object, ext_transform* out) {
        const Object* o = static_cast<Object*>(object);
        s_transformCalls++;
        out->x = s_transportGone ? -7.0f : static_cast<float>(o->guid & 0xFFFF) + s_moved;
        out->y = 2.0f;
        out->z = 3.0f;
        out->facing = 0.5f;
        out->scale = 1.0f;
        out->reserved = 0;
        out->transport = 0;
    };
    client.find = [](uint64_t guid) -> uint64_t {
        auto found = s_objects.find(guid);
        return found == s_objects.end() ? 0 : found->second->entity;
    };
    client.log = ClientLog;
    client.now = [] { return s_clock; };
    client.auras = [](void* object, ext_aura* out, uint32_t most) {
        const Object* o = static_cast<Object*>(object);
        s_auraCalls++;

        for (size_t i = 0; i < o->auras.size() && i < most; i++) {
            out[i] = o->auras[i];
        }

        return static_cast<uint32_t>(o->auras.size());
    };
    client.cast = [](void* object, ext_cast* out) {
        s_castCalls++;
        *out = static_cast<Object*>(object)->cast;
        // Not the client's to fill: the host must write over them.
        out->now_ms = 0xDEAD;
        out->reserved = 0xDEAD;
    };
    return client;
}

// CreateObject of the object manager: the fields are there before the entity; the object is complete later (PostInit).
static Object* Create(uint64_t guid, uint32_t typeId, bool self = false, bool ready = true) {
    Object* object = new Object();
    object->guid = guid;
    object->typeId = typeId;
    object->self = self;
    object->fields.assign(FieldCount(object), 0);
    object->fields[0] = static_cast<uint32_t>(guid);
    object->fields[1] = static_cast<uint32_t>(guid >> 32);
    object->fields[24 % object->fields.size()] = 100;
    object->entity = Ecs::ObjectBorn(object, guid, typeId, self);
    object->ready = ready;
    s_objects[guid] = object;
    return object;
}

// FillInPartialObjectData for one word.
static void SetField(Object* object, uint32_t field, uint32_t value) {
    const uint8_t* watched = Ecs::WatchedFields(object->entity);

    if (watched && (watched[field >> 3] & (1u << (field & 7)))) {
        Ecs::NoteField(object->entity, field, object->fields[field]);
    }

    object->fields[field] = value;
}

static void OutOfRange(Object* object) {
    s_objects.erase(object->guid);
    s_lazy[object->guid] = object;
    Ecs::ObjectAbsent(object->entity);
}

static void Return(Object* object) {
    s_lazy.erase(object->guid);
    s_objects[object->guid] = object;
    Ecs::ObjectReturned(object->entity);
}

static void Destroy(Object* object) {
    s_objects.erase(object->guid);
    s_lazy.erase(object->guid);
    Ecs::ObjectDying(object->entity);
    Ecs::ObjectDead(object->entity);
    delete object;
}

static void DestroyAll() {
    while (!s_objects.empty()) {
        Destroy(s_objects.begin()->second);
    }

    while (!s_lazy.empty()) {
        Destroy(s_lazy.begin()->second);
    }
}

template <class Packets>
static void Frame(Packets&& packets, bool painted = true) {
    Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
    packets();
    Ecs::RunPhase(Ecs::PHASE_AFTER_NETWORK);
    Ecs::RunPhase(Ecs::PHASE_AFTER_MOVE);

    if (painted) {
        Ecs::RunPhase(Ecs::PHASE_BEFORE_CAMERA);
        Ecs::RunPhase(Ecs::PHASE_UPDATE);
        Ecs::RunPhase(Ecs::PHASE_AFTER_ENTITIES);
        Ecs::RunPhase(Ecs::PHASE_AFTER_ANIMATE);
    }

    CHECK(Ecs::ObjectCount() == s_objects.size() + s_lazy.size());
}

static void Frame() {
    Frame([] {});
}

// ---- A small loader

struct Extension {
    HMODULE module;
    const ext_api* table;
    void (*unload)(const ext_api*);
    std::string name;
};

static std::string s_folder;
static bool s_faults = true;
static uint32_t s_guardCalls;

static uint32_t s_faultsCaught;
static bool s_faultExpected;

static int FaultFilter(EXCEPTION_POINTERS* info) {
    if (Ecs::InHostCode()) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    s_faultsCaught++;

    if (!s_faultExpected) {
        HMODULE module = nullptr;
        char name[MAX_PATH] = "?";
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<const char*>(info->ExceptionRecord->ExceptionAddress), &module);
        GetModuleFileNameA(module, name, sizeof(name));
        printf("  FAIL unexpected fault %08lx at %s+0x%llx\n", info->ExceptionRecord->ExceptionCode, name, static_cast<unsigned long long>(static_cast<const char*>(info->ExceptionRecord->ExceptionAddress) - reinterpret_cast<const char*>(module)));
        s_failures++;
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

static bool Guard(const ext_api* table, void (*thunk)(void* data), void* data) {
    s_guardCalls++;

    __try {
        thunk(data);
        return true;
    } __except (FaultFilter(GetExceptionInformation())) {
        return false;
    }
}

static bool Load(const char* file, Extension* extension) {
    std::string path = s_folder + "/" + file;
    extension->module = LoadLibraryA(path.c_str());

    if (!extension->module) {
        printf("  cannot load %s: error %lu\n", path.c_str(), GetLastError());
        return false;
    }

    auto describe = reinterpret_cast<const ext_manifest* (*)()>(reinterpret_cast<void*>(GetProcAddress(extension->module, "ext_describe")));
    auto load = reinterpret_cast<int32_t (*)(const ext_api*)>(reinterpret_cast<void*>(GetProcAddress(extension->module, "ext_load")));
    extension->unload = reinterpret_cast<void (*)(const ext_api*)>(reinterpret_cast<void*>(GetProcAddress(extension->module, "ext_unload")));
    const ext_manifest* manifest = describe ? describe() : nullptr;

    if (!manifest || !load || !extension->unload || manifest->abi != EXT_ABI || manifest->api_size > sizeof(ext_api)) {
        FreeLibrary(extension->module);
        return false;
    }

    extension->name = manifest->name;
    extension->table = Ecs::Open(manifest->name);

    if (!extension->table) {
        FreeLibrary(extension->module);
        return false;
    }

    if (load(extension->table) != EXT_OK) {
        Ecs::Close(extension->table);
        FreeLibrary(extension->module);
        return false;
    }

    return true;
}

static void Unload(Extension* extension, bool callUnload = true) {
    if (callUnload) {
        extension->unload(extension->table);
    }

    Ecs::Close(extension->table);
    FreeLibrary(extension->module);
    extension->module = nullptr;
    extension->table = nullptr;
}

static probe_state* ProbeState(const Extension& extension) {
    auto get = reinterpret_cast<probe_get_fn>(reinterpret_cast<void*>(GetProcAddress(extension.module, "probe_get")));
    return get();
}

static void ProbeOk(const probe_state* state, const char* where) {
    if (state->failures || state->order_errors) {
        s_failures++;
        printf("  FAIL probe, %s: %u failures, %u order errors, first: %s\n", where, state->failures, state->order_errors, state->first_failure);
    }
}

static size_t PrivateBytes() {
    PROCESS_MEMORY_COUNTERS_EX counters = {};
    K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
    return counters.PrivateUsage;
}

static double Seconds() {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(now.QuadPart) / static_cast<double>(frequency.QuadPart);
}

// A case that hangs ends the program with a line instead: each has two minutes.
static std::atomic<uint64_t> s_deadline;
static const char* s_case = "";

static void Case(const char* name) {
    s_case = name;
    s_deadline = GetTickCount64() + 120000;
    printf("%s\n", name);
    fflush(stdout);
}

static void WatchTime() {
    std::thread([] {
        for (;;) {
            Sleep(200);

            if (s_deadline.load() && GetTickCount64() > s_deadline.load()) {
                printf("  FAIL time limit of two minutes passed in: %s\nRESULT FAIL: stopped\n", s_case);
                fflush(stdout);
                TerminateProcess(GetCurrentProcess(), 2);
            }
        }
    }).detach();
}

static uint32_t LogLines(const char* part) {
    uint32_t count = 0;

    for (const std::string& line : s_log) {
        count += line.find(part) != std::string::npos;
    }

    return count;
}

// A world of 100 creatures, 100 players, self, 50 game objects and 50 items.
static void Populate(uint64_t base) {
    Create(base + 1, 4, true);

    for (uint64_t i = 0; i < 100; i++) {
        Create(base + 0x100 + i, 3);
        Create(base + 0x200 + i, 4);
    }

    for (uint64_t i = 0; i < 50; i++) {
        Create(base + 0x300 + i, 5);
        Create(base + 0x400 + i, 1);
    }
}

static Extension s_probe;
static probe_state* s_probeState;
static bool s_closedInside;
static uint32_t s_frameCalls;

int main(int argc, char** argv) {
    char exe[MAX_PATH];
    GetModuleFileNameA(nullptr, exe, sizeof(exe));
    s_folder = exe;
    s_folder.erase(s_folder.find_last_of("\\/"));

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--no-fault")) {
            s_faults = false;
        } else {
            s_folder = argv[i];
        }
    }

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    WatchTime();

    // ---------------------------------------------------------------------------------------------------------------
    Case("a table before anything else: the world makes itself");
    {
        const ext_api* early = Ecs::Open("early");
        CHECK(early != nullptr);
        CHECK(early && early->component_find(early, "client.Transform.1") != 0);
        CHECK(early && early->component_register(early, "early.Data", 8, 8, EXT_KIND_UNIT) != 0);
        CHECK(Ecs::Open("early") == nullptr);
        CHECK(Ecs::Open("Bad Name") == nullptr);
        CHECK(Ecs::Open("") == nullptr);
        CHECK(Ecs::Open(nullptr) == nullptr);
        CHECK(Ecs::Open("0123456789012345678901234567890x") == nullptr);
        Ecs::Close(early);
        CHECK(!Ecs::IsRunning(early));
        const ext_api* again = Ecs::Open("early");
        CHECK(again != nullptr);
        Ecs::Close(again);
        Ecs::Close(nullptr);
    }

    Ecs::SetClient(MakeClient());

    // ---------------------------------------------------------------------------------------------------------------
    Case("no extension: lives, a frame costs almost nothing");
    {
        for (uint32_t phase = 0; phase < Ecs::NUM_PHASES; phase++) {
            CHECK(Ecs::g_phaseWork[phase] == 0);
        }

        Ecs::WorldEnter(1);
        Populate(0x1000);
        Frame();
        CHECK(Ecs::ObjectCount() == 301);

        for (uint32_t phase = 0; phase < Ecs::NUM_PHASES; phase++) {
            CHECK(Ecs::g_phaseWork[phase] == 0);
        }

        const int frames = 1000000;
        double start = Seconds();

        for (int i = 0; i < frames; i++) {
            for (uint32_t phase = 0; phase < Ecs::NUM_PHASES; phase++) {
                Ecs::RunPhase(static_cast<Ecs::Phase>(phase));
            }
        }

        printf("  COST a frame of seven phases, 301 objects, no extension: %.2f ns\n", (Seconds() - start) / frames * 1e9);

        // 200 objects arrive, and 200 leave in the next frame.
        double arrive = 0.0, leave = 0.0, fieldTime = 0.0;
        const int rounds = 200;

        for (int round = 0; round < rounds; round++) {
            double t0 = Seconds();
            Frame([] {
                for (uint64_t i = 0; i < 200; i++) {
                    Create(0x9000 + i, 3);
                }
            });
            double t1 = Seconds();
            Frame([] {
                for (uint64_t i = 0; i < 200; i++) {
                    SetField(s_objects[0x9000 + i], 24, 50);
                }
            });
            double t2 = Seconds();
            Frame([] {
                for (uint64_t i = 0; i < 200; i++) {
                    Destroy(s_objects[0x9000 + i]);
                }
            });
            arrive += t1 - t0;
            fieldTime += t2 - t1;
            leave += Seconds() - t2;
        }

        printf("  COST no extension, a frame where 200 units arrive: %.1f us; where each gets a field: %.1f us; where they are destroyed: %.1f us (fake client included)\n", arrive / rounds * 1e6, fieldTime / rounds * 1e6, leave / rounds * 1e6);
        CHECK(Ecs::ObjectCount() == 301);
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("the probe: every function, rightly and wrongly; birth, death, absence, return");
    Ecs::SetCall(Guard);
    CHECK(Load("probe.dll", &s_probe));
    s_probeState = ProbeState(s_probe);
    probe_state* probe = s_probeState;
    ProbeOk(probe, "load");
    CHECK(LogLines("probe 99 probe loaded") == 1);
    {
        // Loaded with the world there: world enter and every object at the next AfterNetwork.
        CHECK(probe->world_enters == 0);
        Frame();
        CHECK(probe->world_enters == 1 && probe->last_map == 1);
        CHECK(probe->entered_entities == 301);
        CHECK(probe->system_runs[5] > 0 && probe->system_rows[5] == 201);
        CHECK(probe->system_rows[1] == 0); // BeginFrame came before its world enter
        CHECK(probe->system_rows[2] == 201 && probe->system_rows[7] == 201);
        CHECK(probe->system_rows[0] == 1); // the tag set by one system was seen by the next
        CHECK(probe->last_delta[5] == 0.0f);
        Frame();
        CHECK(probe->system_rows[1] == 201 && probe->system_rows[5] == 402);
        CHECK(probe->last_delta[5] > 0.0f);
        CHECK(probe->field_calls == 0);

        // Born but not complete: not announced. Complete later: announced then.
        uint32_t entered = probe->entered_entities;
        Object* late = nullptr;
        Frame([&] { late = Create(0x5001, 3, false, false); });
        CHECK(probe->entered_entities == entered);
        Frame();
        CHECK(probe->entered_entities == entered);
        late->ready = true;
        Frame();
        CHECK(probe->entered_entities == entered + 1);

        // Came and went between two frames: never announced.
        uint32_t left = probe->left_entities;
        Frame([] { Destroy(Create(0x5002, 3)); });
        Frame([] { OutOfRange(Create(0x5003, 3)); });
        CHECK(probe->entered_entities == entered + 1 && probe->left_entities == left);

        // Out of range: leave at the next AfterNetwork. Back from the lazy list: a new enter, fresh components.
        Frame([&] { OutOfRange(late); CHECK(probe->left_entities == left); });
        CHECK(probe->left_entities == left + 1);
        CHECK(late->entity && s_probe.table->is_alive(s_probe.table, late->entity) == 0);
        Frame([&] { Return(late); });
        CHECK(probe->entered_entities == entered + 2);

        // Out and back in one frame: nothing.
        Frame([&] { OutOfRange(late); Return(late); });
        CHECK(probe->entered_entities == entered + 2 && probe->left_entities == left + 1);

        // Out of range, then destroyed while unannounced: one leave only. Destroyed while announced: leave at once.
        Frame([&] { OutOfRange(s_lazy.count(0x5003) ? s_lazy[0x5003] : late); });
        Frame([&] {
            uint32_t before = probe->left_entities;
            Destroy(late);
            CHECK(probe->left_entities == before + 1);
        });
        ProbeOk(probe, "lives");
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("field changes in batches");
    {
        Object* unit = s_objects[0x1100];
        Object* player = s_objects[0x1200];
        Object* gameObject = s_objects[0x1300];
        uint32_t calls = probe->field_calls, records = probe->field_records;

        Frame([&] {
            SetField(unit, 24, 90);  // three packets on one word: one record, first old value, last new one
            SetField(unit, 24, 80);
            SetField(unit, 24, 70);
            SetField(unit, 30, 5);   // not watched
            SetField(gameObject, 10, 5); // kind not watched
            SetField(player, 25, 11);
            SetField(player, 24, 60);
            SetField(player, 24, 100); // back to the old value: nothing
        });
        CHECK(probe->field_calls == calls + 1 && probe->field_records == records + 2);
        Frame([&] { SetField(unit, 24, 100); });
        CHECK(probe->field_records == records + 3);
        CHECK(probe->last_change.entity == unit->entity && probe->last_change.before == 70 && probe->last_change.now == 100);

        // Many objects in one frame; an object that changes and dies gives nothing.
        records = probe->field_records;
        Frame([&] {
            for (uint64_t i = 0; i < 100; i++) {
                SetField(s_objects[0x1100 + i], 24, 1 + static_cast<uint32_t>(i));
                SetField(s_objects[0x1200 + i], 25, 1 + static_cast<uint32_t>(i));
            }

            Object* dying = Create(0x5010, 3);
            SetField(dying, 24, 1);
            Destroy(dying);
            SetField(s_objects[0x1101], 24, 77);
            OutOfRange(s_objects[0x1101]); // leaves in this frame: no record
        });
        CHECK(probe->field_records == records + 198); // 200, less the unit that already held its new value and the one that left
        Frame([&] { Return(s_lazy[0x1101]); });
        ProbeOk(probe, "fields");
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("map change in the middle of a packet");
    {
        uint32_t leaves = probe->left_entities, enters = probe->entered_entities;
        uint32_t known = static_cast<uint32_t>(s_objects.size());

        Frame([&] {
            Create(0x5020, 3);
            SetField(s_objects[0x1100], 24, 3);
            Ecs::WorldLeave();
            CHECK(probe->world_leaves == 1);
            CHECK(probe->left_entities == leaves + known); // the one just created was never announced
            DestroyAll();
            CHECK(probe->left_entities == leaves + known);
            CHECK(Ecs::ObjectCount() == 0);
            CHECK(!Ecs::WorldPresent());
            Ecs::WorldEnter(2);
            Populate(0x2000);
        });
        CHECK(probe->world_enters == 2 && probe->last_map == 2);
        CHECK(probe->entered_entities == enters + 301);
        ProbeOk(probe, "map change");

        // A logout and a new world in one poll, twice, with nothing between.
        Frame([&] {
            Ecs::WorldLeave();
            DestroyAll();
            Ecs::WorldEnter(3);
            Populate(0x3000);
            Ecs::WorldLeave();
            DestroyAll();
            Ecs::WorldEnter(4);
            Populate(0x4000);
        });
        CHECK(probe->world_enters == 3 && probe->world_leaves == 2 && probe->last_map == 4);
        ProbeOk(probe, "two map changes");
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("the last four phases missing for a long time");
    {
        uint32_t updates = probe->system_runs[5], moves = probe->system_runs[3];
        size_t before = 0;

        for (int i = 0; i < 20000; i++) {
            Frame([&] {
                Object* unit = s_objects[0x4100 + static_cast<uint64_t>(i % 100)];
                SetField(unit, 24, static_cast<uint32_t>(i));

                if (i % 7 == 0) {
                    Destroy(Create(0x5030, 3));
                }

                if (i % 11 == 0) {
                    Object* other = s_objects.count(0x4250) ? s_objects[0x4250] : nullptr;

                    if (other) {
                        OutOfRange(other);
                    } else {
                        Return(s_lazy[0x4250]);
                    }
                }
            }, false);

            if (i == 2000) {
                before = PrivateBytes();
            }
        }

        size_t after = PrivateBytes();
        printf("  private bytes after 2000 unpainted frames: %zu, after 20000: %zu (delta %lld)\n", before, after, static_cast<long long>(after) - static_cast<long long>(before));
        CHECK(!s_memoryChecks || after < before + 1024 * 1024);
        CHECK(probe->system_runs[5] == updates && probe->system_runs[3] > moves);
        Sleep(120);
        Frame();
        CHECK(probe->system_runs[5] > updates);
        CHECK(probe->last_delta[5] > 0.1f); // not capped: the time since Update last ran
        CHECK(probe->last_delta[3] < 0.5f);
        ProbeOk(probe, "missing phases");
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("setup at the wrong moments; host code flag; frame function");
    {
        const ext_api* table = s_probe.table;
        ext_component found = 1;
        const char* error = nullptr;

        // From another thread every function but the log refuses and nothing of the table is touched, its last error
        // included.
        CHECK(table->phase(table, "no such phase") == 0);
        const char* mine = table->last_error(table);
        bool running = true;

        std::thread([&] {
            found = table->component_find(table, "client.Guid.1");
            error = table->last_error(table);
            table->log(table, EXT_LOG_INFO, "from a thread");
            CHECK(table->self(table) == 0);
            CHECK(table->phase(table, "Update") == 0);
            CHECK(Ecs::Open("thread") == nullptr);
            running = Ecs::IsRunning(table);
            Ecs::Close(table);
        }).join();
        CHECK(found == 0 && error && strstr(error, "thread"));
        // But for the log: a line may come from a thread of the extension.
        CHECK(LogLines("from a thread") == 1);
        CHECK(!running && Ecs::IsRunning(table));
        CHECK(table->last_error(table) == mine && strstr(mine, "phase"));

        // Outside a callback, on the main thread, late: allowed, and in use from then on.
        static uint32_t lateEnters;
        lateEnters = 0;
        CHECK(table->on_life(table, EXT_KIND_UNIT, [](const ext_life* life) { lateEnters += life->event == EXT_LIFE_ENTER ? life->count : 0; }, nullptr) == EXT_OK);
        Frame([] { Create(0x5040, 3); Create(0x5041, 5); });
        CHECK(lateEnters == 1);

        // The log function of the loader is called from the table: host code.
        Ecs::SetLog([](const ext_api*, const char* name, int32_t, const char* text) {
            s_logFromHostCode += Ecs::InHostCode() && !strcmp(name, "probe") && !strcmp(text, "to the loader");
        });
        table->log(table, EXT_LOG_INFO, "to the loader");
        Ecs::SetLog(nullptr);
        CHECK(s_logFromHostCode == 1 && !Ecs::InHostCode());

        Ecs::SetFrame([] { s_frameCalls++; });
        Frame();
        Frame();
        CHECK(s_frameCalls == 2);
        Ecs::SetFrame(nullptr);
        ProbeOk(probe, "wrong moments");
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("the sample: 200 loads and unloads in the world");
    {
        size_t mark = 0;
        uint32_t hitLines = 0;
        uint32_t guards = s_guardCalls;

        for (int cycle = 1; cycle <= 200; cycle++) {
            Extension sample;
            bool loaded = Load("sample.dll", &sample);
            CHECK(loaded);

            if (!loaded) {
                break;
            }

            Frame();
            Frame([&] {
                SetField(s_objects[0x4100], 24, 50 + static_cast<uint32_t>(cycle)); // rises: no hit
                SetField(s_objects[0x4101], 24, 40);                                 // falls: a hit
                SetField(s_objects[0x4200], 24, 30);
            });
            Frame([&] { OutOfRange(s_objects[0x4101]); });
            Frame([&] {
                Return(s_lazy[0x4101]);
                SetField(s_objects[0x4101], 24, 100);
                SetField(s_objects[0x4200], 24, 100);
            });

            if (cycle % 2) {
                Frame();
                Unload(&sample);
            } else {
                // Unloaded in the same frame as its last events.
                Unload(&sample);
                Frame();
            }

            uint32_t lines = LogLines("was hit 1 times");
            CHECK(lines == hitLines + 1);
            hitLines = lines;

            if (cycle == 20) {
                mark = PrivateBytes();
            }
        }

        size_t end = PrivateBytes();
        printf("  private bytes after cycle 20: %zu, after cycle 200: %zu (delta %lld); %u guarded calls\n", mark, end, static_cast<long long>(end) - static_cast<long long>(mark), s_guardCalls - guards);
        CHECK(!s_memoryChecks || end < mark + 2 * 1024 * 1024);
        CHECK(LogLines("sample 2 ") == 0);
        ProbeOk(probe, "beside the sample");

        Extension sample;
        CHECK(Load("sample.dll", &sample));
        Frame();
        const int frames = 20000;
        double start = Seconds();

        for (int i = 0; i < frames; i++) {
            Frame();
        }

        printf("  COST a frame with the probe (10 systems) and the sample, 303 objects: %.2f us\n", (Seconds() - start) / frames * 1e6);
        Unload(&s_probe);
        start = Seconds();

        for (int i = 0; i < frames; i++) {
            Frame();
        }

        printf("  COST a frame with the sample alone, 303 objects: %.2f us\n", (Seconds() - start) / frames * 1e6);
        Unload(&sample);
        Frame();

        for (uint32_t phase = 0; phase < Ecs::NUM_PHASES; phase++) {
            CHECK(Ecs::g_phaseWork[phase] == 0);
        }

        CHECK(Ecs::g_fieldWatches == 0);
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("close from inside a phase");
    {
        static const ext_api* closing;
        Extension sample;
        CHECK(Load("sample.dll", &sample));

        for (uint32_t command : { PROBE_CLOSE_SYSTEM, PROBE_CLOSE_ENTER }) {
            CHECK(Load("probe.dll", &s_probe));
            probe = ProbeState(s_probe);
            Frame();
            closing = s_probe.table;
            s_closedInside = false;
            probe->close_me = [] {
                Ecs::Close(closing);
                s_closedInside = true;
            };
            probe->command = command;
            uint32_t runs = probe->system_runs[6] + probe->system_runs[7];
            uint32_t enters = probe->enters;
            Frame([] { Create(0x5050, 3); });
            CHECK(s_closedInside);
            // Nothing of it ran after the close, in that frame or later; the name is free at once.
            CHECK(probe->system_runs[6] + probe->system_runs[7] == runs + (command == PROBE_CLOSE_ENTER ? 0u : 0u));
            CHECK(probe->enters == enters + 1);
            const ext_api* again = Ecs::Open("probe");
            CHECK(again != nullptr);
            Frame();
            Frame();
            CHECK(probe->system_runs[6] + probe->system_runs[7] == runs);
            Ecs::Close(again);
            ProbeOk(probe, "close inside");
            FreeLibrary(s_probe.module);
            Frame([] { Destroy(s_objects[0x5050]); });
        }

        Unload(&sample);
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("not complete for a frame; a place that cannot be worked out any more; the first delta of a phase");
    {
        struct Seen {
            uint32_t enters, leaves;
            float leaveX;
            float delta;
            uint32_t runs;
            ext_component transform;
        };
        static Seen seen;
        seen = {};

        const ext_api* table = Ecs::Open("inline");
        CHECK(table != nullptr);
        seen.transform = table->component_find(table, "client.Transform.1");
        CHECK(table->on_life(table, EXT_KIND_UNIT, [](const ext_life* life) {
            if (life->event == EXT_LIFE_ENTER) {
                seen.enters += life->count;
            } else if (life->event == EXT_LIFE_LEAVE) {
                seen.leaves += life->count;
                const ext_transform* transform = static_cast<const ext_transform*>(life->api->get(life->api, life->entities[0], seen.transform));
                seen.leaveX = transform ? transform->x : -1.0f;
            }
        }, nullptr) == EXT_OK);
        Frame();
        uint32_t enters = seen.enters;
        CHECK(enters > 0 && seen.leaves == 0);

        // An object back from the lazy list that is not complete for a frame (its PostReenable waits): it leaves, and
        // it enters again when it is complete, with no other news of it in between.
        Object* unit = Create(0x5070, 3);
        Frame();
        CHECK(seen.enters == enters + 1);
        Frame([&] { OutOfRange(unit); Return(unit); unit->ready = false; });
        CHECK(seen.leaves == 1 && seen.enters == enters + 1);
        CHECK(table->is_alive(table, unit->entity) == 0);
        Frame();
        CHECK(seen.leaves == 1 && seen.enters == enters + 1);
        unit->ready = true;
        Frame();
        CHECK(seen.leaves == 1 && seen.enters == enters + 2);
        CHECK(table->is_alive(table, unit->entity) == 1);
        Frame();
        CHECK(seen.leaves == 1 && seen.enters == enters + 2);

        // Out of range in the packet that took its transport away: the leave reads the last place that was right, the
        // one of its enter here since nothing read it after. Still here, the place is worked out at the call.
        CHECK(static_cast<const ext_transform*>(table->get(table, unit->entity, seen.transform))->x == static_cast<float>(0x5070));
        Frame([&] { OutOfRange(unit); s_transportGone = true; });
        CHECK(seen.leaves == 2 && seen.leaveX == static_cast<float>(0x5070));
        Frame([&] { Return(unit); });
        CHECK(seen.enters == enters + 3);
        CHECK(static_cast<const ext_transform*>(table->get(table, unit->entity, seen.transform))->x == -7.0f);
        s_transportGone = false;
        // Destroyed straight from the lazy list, in the frame it went there: the leave comes at once, same rule.
        CHECK(static_cast<const ext_transform*>(table->get(table, unit->entity, seen.transform))->x == static_cast<float>(0x5070));
        Frame([&] { OutOfRange(unit); s_transportGone = true; Destroy(unit); });
        CHECK(seen.leaves == 3 && seen.leaveX == static_cast<float>(0x5070));
        s_transportGone = false;

        // The last system of a phase goes: the next one of that phase starts at 0, not at the time since the old one.
        ext_term term = { table->component_find(table, "client.Guid.1"), EXT_READ, 0 };
        ext_system_fn count = [](const ext_rows* rows) {
            if (!seen.runs++) {
                seen.delta = rows->delta;
            }
        };
        CHECK(table->system_create(table, "inline.First", table->phase(table, "AfterEntities"), &term, 1, count, nullptr) == EXT_OK);
        Frame();
        Sleep(30);
        seen.runs = 0;
        Frame();
        CHECK(seen.runs > 0 && seen.delta >= 0.02f);
        Ecs::Close(table);
        Sleep(30);
        table = Ecs::Open("inline");
        CHECK(table != nullptr);
        term.component = table->component_find(table, "client.Guid.1");
        CHECK(table->system_create(table, "inline.Second", table->phase(table, "AfterEntities"), &term, 1, count, nullptr) == EXT_OK);
        seen.runs = 0;
        seen.delta = -1.0f;
        Frame();
        CHECK(seen.runs > 0 && seen.delta == 0.0f);
        Ecs::Close(table);
        Frame();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("the place of every object: written at the call, read without working anything out");
    {
        Object* unit = Create(0x6101, 3);
        Object* chest = Create(0x6102, 5);
        Object* item = Create(0x6103, 1);
        Object* late = Create(0x6104, 3, false, false);
        uint64_t unitEntity = unit->entity;

        // An item has no place. The others are born with zeros, and are not written before they are complete and known.
        CHECK(Ecs::TransformOf(item->entity) == nullptr && Ecs::TransformOf(0) == nullptr);
        CHECK(Ecs::TransformOf(unit->entity) && Ecs::TransformOf(unit->entity)->x == 0.0f && Ecs::TransformOf(unit->entity)->scale == 0.0f);
        Ecs::PublishTransforms();
        CHECK(Ecs::TransformOf(unit->entity)->x == 0.0f && Ecs::TransformOf(chest->entity)->x == 0.0f);
        Frame();
        Ecs::PublishTransforms();
        CHECK(Ecs::TransformOf(unit->entity)->x == static_cast<float>(0x6101) && Ecs::TransformOf(chest->entity)->x == static_cast<float>(0x6102));
        CHECK(Ecs::TransformOf(unit->entity)->y == 2.0f && Ecs::TransformOf(unit->entity)->z == 3.0f && Ecs::TransformOf(unit->entity)->facing == 0.5f && Ecs::TransformOf(unit->entity)->scale == 1.0f);
        CHECK(Ecs::TransformOf(late->entity)->x == 0.0f);

        // The objects move: the copy is the old place until it is written, and reading it asks the client nothing.
        s_moved = 100.0f;
        uint32_t calls = s_transformCalls;
        CHECK(Ecs::TransformOf(unit->entity)->x == static_cast<float>(0x6101) && Ecs::TransformOf(chest->entity)->x == static_cast<float>(0x6102));
        CHECK(s_transformCalls == calls);
        Ecs::PublishTransforms();
        CHECK(s_transformCalls > calls);
        CHECK(Ecs::TransformOf(unit->entity)->x == static_cast<float>(0x6101) + 100.0f && Ecs::TransformOf(chest->entity)->x == static_cast<float>(0x6102) + 100.0f);
        CHECK(Ecs::TransformOf(late->entity)->x == 0.0f);

        // Out of range: the place it had when it left stays. Back: written again from its return on.
        Frame([&] { OutOfRange(unit); });
        s_moved = 200.0f;
        Ecs::PublishTransforms();
        CHECK(Ecs::TransformOf(unit->entity)->x == static_cast<float>(0x6101) + 100.0f && Ecs::TransformOf(chest->entity)->x == static_cast<float>(0x6102) + 200.0f);
        Frame([&] { Return(unit); });
        s_moved = 300.0f;
        Ecs::PublishTransforms();
        CHECK(Ecs::TransformOf(unit->entity)->x == static_cast<float>(0x6101) + 300.0f);

        // Complete at last: it has a place from the frame that makes it known.
        late->ready = true;
        Frame();
        Ecs::PublishTransforms();
        CHECK(Ecs::TransformOf(late->entity)->x == static_cast<float>(0x6104) + 300.0f);

        // A dead entity has none.
        Destroy(unit);
        CHECK(Ecs::TransformOf(unitEntity) == nullptr);
        s_moved = 0.0f;
        Destroy(chest);
        Destroy(item);
        Destroy(late);
        Frame();
    }

    // ---------------------------------------------------------------------------------------------------------------
    if (s_faults) {
        Case("a callback that faults");

        Extension sample;
        CHECK(Load("sample.dll", &sample));

        for (uint32_t command : { PROBE_FAULT_SYSTEM, PROBE_FAULT_ENTER, PROBE_FAULT_FIELD }) {
            CHECK(Load("probe.dll", &s_probe));
            probe = ProbeState(s_probe);
            Frame();
            CHECK(Ecs::IsRunning(s_probe.table));
            probe->command = command;
            uint32_t runs = probe->system_runs[6] + probe->system_runs[7] + probe->system_runs[2];
            uint32_t hits = LogLines("was hit 1 times");
            s_faultExpected = true;
            Frame([] {
                Create(0x5060, 3);
                SetField(s_objects[0x4100], 24, 5);
                SetField(s_objects[0x4102], 24, 5);
            });
            probe->command = PROBE_NONE;
            CHECK(!Ecs::IsRunning(s_probe.table));
            s_faultExpected = false;
            CHECK(s_faultsCaught == 1);
            s_faultsCaught = 0;
            uint32_t now = probe->system_runs[6] + probe->system_runs[7] + probe->system_runs[2];
            Frame();
            Frame();
            // Its callbacks stopped at once and for good.
            CHECK(probe->system_runs[6] + probe->system_runs[7] + probe->system_runs[2] == now);
            CHECK(command != PROBE_FAULT_SYSTEM || now == runs + 1); // AfterNetwork ran before the fault in Update
            // Its table answers no more, and the others go on: the sample still counts and logs.
            CHECK(s_probe.table->phase(s_probe.table, "Update") == 0 && strstr(s_probe.table->last_error(s_probe.table), "removed"));
            Frame([] { OutOfRange(s_objects[0x4102]); });
            CHECK(LogLines("was hit 1 times") == hits + 1);
            Frame([] {
                Return(s_lazy[0x4102]);
                SetField(s_objects[0x4100], 24, 100);
                SetField(s_objects[0x4102], 24, 100);
                Destroy(s_objects[0x5060]);
            });
            // The loader frees it without calling it again.
            Unload(&s_probe, false);
            Frame();
        }

        Unload(&sample);
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("a frame function: the field watch bits are worked out again only when a table changes them");
    {
        Ecs::SetFrame([] { s_frameCalls++; });
        CHECK(Load("probe.dll", &s_probe));
        probe = ProbeState(s_probe);
        Frame();
        uint32_t builds = Ecs::s_host->watchBuilds;
        uint32_t watches = Ecs::g_fieldWatches;
        uint32_t records = probe->field_records;
        CHECK(watches > 0);

        for (uint32_t i = 0; i < 10; i++) {
            Frame([i] { SetField(s_objects[0x4100], 24, 50 + i); });
        }

        CHECK(Ecs::s_host->watchBuilds == builds);
        CHECK(probe->field_records == records + 10);

        // A table that comes and one that goes change them at once.
        Extension sample;
        CHECK(Load("sample.dll", &sample));
        CHECK(Ecs::s_host->watchBuilds > builds && Ecs::g_fieldWatches == watches + 1);
        builds = Ecs::s_host->watchBuilds;
        Frame();
        Frame();
        CHECK(Ecs::s_host->watchBuilds == builds);
        Unload(&sample);
        CHECK(Ecs::s_host->watchBuilds > builds && Ecs::g_fieldWatches == watches);
        builds = Ecs::s_host->watchBuilds;
        Frame([] { SetField(s_objects[0x4100], 24, 100); });
        CHECK(Ecs::s_host->watchBuilds == builds && probe->field_records == records + 11);

        if (s_faults) {
            // One that faults loses its watches at the next BeginFrame.
            probe->command = PROBE_FAULT_FIELD;
            s_faultExpected = true;
            Frame([] { SetField(s_objects[0x4100], 24, 5); });
            probe->command = PROBE_NONE;
            s_faultExpected = false;
            CHECK(s_faultsCaught == 1 && !Ecs::IsRunning(s_probe.table));
            s_faultsCaught = 0;
            Frame([] { SetField(s_objects[0x4100], 24, 100); });
            CHECK(Ecs::s_host->watchBuilds == builds + 1 && Ecs::g_fieldWatches == 0);
            CHECK(Ecs::WatchedFields(s_objects[0x4100]->entity) == nullptr);
            Frame();
            CHECK(Ecs::s_host->watchBuilds == builds + 1);
            Unload(&s_probe, false);
        } else {
            Unload(&s_probe);
        }

        CHECK(Ecs::g_fieldWatches == 0);
        Frame();
        Ecs::SetFrame(nullptr);
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("the log of a table from four threads, 200 tables open, 5000 rounds of close and open");
    {
        enum { SLOTS = 200, THREADS = 4, ROUNDS = 5000 };
        // A thread logs through a table only while it holds a pin on its slot, and a slot is closed only when nobody
        // holds one: so every line is for an open table and must arrive, whatever happens to the other tables.
        static std::atomic<const ext_api*> tables[SLOTS];
        static std::atomic<uint32_t> pins[SLOTS];
        static char names[SLOTS][32];
        static std::atomic<uint32_t> ready, sent, received, wrong;
        static std::atomic<bool> stop;
        ready = 0;
        sent = 0;
        received = 0;
        wrong = 0;
        stop = false;

        for (int slot = 0; slot < SLOTS; slot++) {
            tables[slot] = nullptr;
            pins[slot] = 0;
        }

        Ecs::SetLog([](const ext_api* table, const char* name, int32_t level, const char* text) {
            received++;
            wrong += !table || level != EXT_LOG_INFO || strcmp(name, text) != 0 || !Ecs::InHostCode();
        });
        std::vector<std::thread> threads;

        for (uint32_t i = 0; i < THREADS; i++) {
            threads.emplace_back([i] {
                uint32_t seed = i * 7919 + 1;

                while (!stop.load()) {
                    uint32_t open = ready.load();

                    if (!open) {
                        continue;
                    }

                    seed = seed * 1664525 + 1013904223;
                    uint32_t slot = (seed >> 8) % open;
                    pins[slot]++;
                    const ext_api* table = tables[slot].load();

                    if (table) {
                        // Through the table itself, as an extension does.
                        table->log(table, EXT_LOG_INFO, names[slot]);
                        sent++;
                    }

                    pins[slot]--;
                }
            });
        }

        // The list grows under the threads that read it.
        for (uint32_t slot = 0; slot < SLOTS; slot++) {
            snprintf(names[slot], sizeof(names[slot]), "t%u-0", slot);
            const ext_api* table = Ecs::Open(names[slot]);
            CHECK(table != nullptr);
            tables[slot] = table;
            ready = slot + 1;
        }

        // Then it loses a table anywhere and gains one at its end, 5000 times.
        for (uint32_t round = 0; round < ROUNDS; round++) {
            uint32_t slot = (round * 37) % SLOTS;
            const ext_api* old = tables[slot].exchange(nullptr);

            while (pins[slot].load()) {
                std::this_thread::yield();
            }

            Ecs::Close(old);
            // Closed: its log is still there to call and drops the line.
            old->log(old, EXT_LOG_INFO, "closed");

            if (round % 16 == 0) {
                Frame();
            }

            snprintf(names[slot], sizeof(names[slot]), "t%u-%u", slot, round + 1);
            const ext_api* table = Ecs::Open(names[slot]);
            CHECK(table != nullptr && table != old);
            tables[slot] = table;
        }

        stop = true;

        for (std::thread& thread : threads) {
            thread.join();
        }

        Ecs::SetLog(nullptr);

        for (int slot = 0; slot < SLOTS; slot++) {
            Ecs::Close(tables[slot].load());
        }

        printf("  %u lines sent, %u received\n", sent.load(), received.load());
        CHECK(sent.load() > 0 && sent.load() == received.load());
        CHECK(wrong.load() == 0);
        Frame();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("a log function that logs, opens, closes its own table and changes the log function");
    {
        static uint32_t depth, lines;
        static bool opened;
        depth = 0;
        lines = 0;
        opened = false;
        const ext_api* own = Ecs::Open("own");
        CHECK(own != nullptr);
        static Ecs::LogFunc second = [](const ext_api*, const char*, int32_t, const char*) { lines += 100; };
        Ecs::SetLog([](const ext_api* table, const char*, int32_t, const char*) {
            lines++;

            // The line it logs itself comes back here, once.
            if (depth++) {
                return;
            }

            table->log(table, EXT_LOG_INFO, "again");
            const ext_api* other = Ecs::Open("own-other");
            opened = other != nullptr;
            Ecs::Close(other);
            Ecs::SetLog(second);
            table->log(table, EXT_LOG_INFO, "to the second");
            Ecs::Close(table);
            table->log(table, EXT_LOG_INFO, "closed");
        });
        own->log(own, EXT_LOG_INFO, "first");
        CHECK(lines == 102 && opened && !Ecs::IsRunning(own));
        own->log(own, EXT_LOG_INFO, "after");
        CHECK(lines == 102);
        // The name is free, and the new table is not at the address of the old one.
        const ext_api* again = Ecs::Open("own");
        CHECK(again != nullptr && again != own);
        Ecs::Close(again);
        Ecs::SetLog(nullptr);
        Frame();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("no world: BeginFrame goes on, nothing else runs; the end with a table open");
    {
        CHECK(Load("probe.dll", &s_probe));
        probe = ProbeState(s_probe);
        Frame();
        uint32_t enters = probe->entered_entities;
        Ecs::WorldLeave();
        DestroyAll();
        CHECK(probe->world_leaves == 1 && probe->left_entities == enters);
        uint32_t runs = 0;

        for (uint32_t phase = 1; phase < 8; phase++) {
            runs += probe->system_runs[phase];
        }

        s_frameCalls = 0;
        Ecs::SetFrame([] { s_frameCalls++; });

        for (int i = 0; i < 10; i++) {
            Frame();
        }

        CHECK(s_frameCalls == 10);
        uint32_t later = 0;

        for (uint32_t phase = 1; phase < 8; phase++) {
            later += probe->system_runs[phase];
        }

        CHECK(later == runs);
        ProbeOk(probe, "no world");
        Ecs::SetFrame(nullptr);
        Ecs::Shutdown();
        FreeLibrary(s_probe.module);
        CHECK(Ecs::ObjectCount() == 0 && Ecs::Open("x") != nullptr);
        Ecs::Shutdown();
    }
    // ---------------------------------------------------------------------------------------------------------------
    Case("the end of the world while four threads log");
    {
        // The threads keep the function and addresses that go stale: the host never reads through them, and after the
        // end of a world it finds no table.
        static std::atomic<const ext_api*> stale[8];
        static std::atomic<bool> stop;
        static std::atomic<uint32_t> calls;
        static void (*log)(const ext_api* api, int32_t level, const char* text);
        stop = false;
        calls = 0;
        std::vector<std::thread> threads;

        for (uint32_t cycle = 0; cycle < 30; cycle++) {
            Ecs::SetClient(MakeClient());

            for (uint32_t i = 0; i < 64; i++) {
                char name[16];
                snprintf(name, sizeof(name), "end-%u", i);
                const ext_api* table = Ecs::Open(name);
                CHECK(table != nullptr);
                log = table->log;
                stale[i % 8] = table;
            }

            if (!cycle) {
                for (uint32_t i = 0; i < 4; i++) {
                    threads.emplace_back([i] {
                        for (uint32_t line = i; !stop.load(); line++) {
                            log(stale[line % 8].load(), EXT_LOG_INFO, "late");
                            calls++;
                        }
                    });
                }
            }

            Sleep(2);
            Ecs::Shutdown();
        }

        stop = true;

        for (std::thread& thread : threads) {
            thread.join();
        }

        CHECK(calls.load() > 0 && Ecs::ObjectCount() == 0);
        s_log.clear();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("boxes: memory of the client that the entity of a unit owns");
    {
        static std::vector<std::pair<uint32_t, void*>> freed;
        freed.clear();
        s_log.clear();
        Ecs::Client client = MakeClient();
        client.freeBox = [](uint32_t box, void* data) {
            freed.push_back({ box, data });
            delete[] static_cast<uint32_t*>(data);
        };
        Ecs::SetClient(client);
        Ecs::WorldEnter(1);
        Object* unit = Create(0xB001, 3);
        Object* player = Create(0xB002, 4);
        Object* chest = Create(0xB003, 5);
        Object* item = Create(0xB004, 1);
        uint32_t* chestFade = nullptr;
        uint32_t* itemFade = nullptr;

        // The copy of the model in the world: every kind of object is born with none, keeps what it was last told
        // through an absence, each entity its own, and an entity that died answers none and takes none.
        {
            uint32_t models[4];
            Object* all[4] = { unit, player, chest, item };

            for (uint32_t i = 0; i < 4; i++) {
                CHECK(Ecs::ModelOf(all[i]->entity) == nullptr);
                Ecs::ModelSet(all[i]->entity, &models[i]);
            }

            Frame();
            OutOfRange(unit);
            Frame();

            for (uint32_t i = 0; i < 4; i++) {
                CHECK(Ecs::ModelOf(all[i]->entity) == &models[i]);
            }

            Return(unit);
            Ecs::ModelSet(unit->entity, &models[3]);
            CHECK(Ecs::ModelOf(unit->entity) == &models[3] && Ecs::ModelOf(player->entity) == &models[1]);
            Object* brief = Create(0xB006, 3);
            uint64_t gone = brief->entity;
            Ecs::ModelSet(gone, &models[0]);
            CHECK(Ecs::ModelOf(gone) == &models[0]);
            Destroy(brief);
            CHECK(Ecs::ModelOf(gone) == nullptr);
            Ecs::ModelSet(gone, &models[0]);
            Ecs::ModelSet(0, &models[0]);
            CHECK(Ecs::ModelOf(gone) == nullptr && Ecs::ModelOf(0) == nullptr);

            for (uint32_t i = 0; i < 4; i++) {
                Ecs::ModelSet(all[i]->entity, nullptr);
                CHECK(Ecs::ModelOf(all[i]->entity) == nullptr);
            }

            CHECK(freed.empty() && s_log.empty());
        }
        Frame();

        // Null from birth, and only units and players have the place for one.
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == nullptr && Ecs::BoxOf(player->entity, Ecs::BOX_AURAS) == nullptr);
        uint32_t* refused = new uint32_t[4];
        CHECK(!Ecs::BoxAttach(0, Ecs::BOX_AURAS, refused));
        CHECK(!Ecs::BoxAttach(chest->entity, Ecs::BOX_AURAS, refused));
        CHECK(!Ecs::BoxAttach(item->entity, Ecs::BOX_AURAS, refused));
        CHECK(!Ecs::BoxAttach(unit->entity, Ecs::NUM_BOXES, refused));
        CHECK(!Ecs::BoxAttach(unit->entity, Ecs::BOX_AURAS, nullptr));
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == nullptr && s_log.empty());

        uint32_t* first = new uint32_t[4];
        CHECK(Ecs::BoxAttach(unit->entity, Ecs::BOX_AURAS, first));
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == first);

        // A second one would lose the first: refused, the first stays, the caller keeps the second.
        CHECK(!Ecs::BoxAttach(unit->entity, Ecs::BOX_AURAS, refused));
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == first && LogLines("has one already") == 1);
        delete[] refused;

        // Out of range and back, and moved to other tables by a component of an extension: the box follows.
        OutOfRange(unit);
        Frame();
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == first);
        Return(unit);
        Frame();
        const ext_api* table = Ecs::Open("boxes");
        CHECK(table && table->component_register(table, "boxes.Data", 16, 8, EXT_KIND_UNIT | EXT_KIND_PLAYER) != 0);
        Frame();
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == first);
        OutOfRange(unit);
        Frame();
        Return(unit);
        Frame();
        Ecs::Close(table);
        Frame();
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == first && freed.empty());

        // Released: freed once, at once, and the place serves again.
        Ecs::BoxRelease(unit->entity, Ecs::BOX_AURAS);
        CHECK(freed.size() == 1 && freed[0].first == Ecs::BOX_AURAS && freed[0].second == first);
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == nullptr);
        Ecs::BoxRelease(unit->entity, Ecs::BOX_AURAS);
        Ecs::BoxRelease(chest->entity, Ecs::BOX_AURAS);
        Ecs::BoxRelease(0, Ecs::BOX_AURAS);
        CHECK(freed.size() == 1);
        uint32_t* second = new uint32_t[4];
        CHECK(Ecs::BoxAttach(unit->entity, Ecs::BOX_AURAS, second));

        // Each kind of box has its own place: a cast and a name plate come and go many times, one inside the other or
        // one after the other, while the auras stay.
        for (uint32_t round = 0; round < 3; round++) {
            uint32_t* cast = new uint32_t[4];
            uint32_t* plate = new uint32_t[4];
            CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_CAST) == nullptr && Ecs::BoxOf(unit->entity, Ecs::BOX_NAME_PLATE) == nullptr);
            CHECK(Ecs::BoxAttach(unit->entity, Ecs::BOX_CAST, cast));
            CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_CAST) == cast && Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == second && Ecs::BoxOf(unit->entity, Ecs::BOX_NAME_PLATE) == nullptr);
            CHECK(Ecs::BoxAttach(unit->entity, Ecs::BOX_NAME_PLATE, plate));
            CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_NAME_PLATE) == plate && Ecs::BoxOf(unit->entity, Ecs::BOX_CAST) == cast);
            Ecs::Box firstOut = round % 2 ? Ecs::BOX_CAST : Ecs::BOX_NAME_PLATE;
            Ecs::Box lastOut = round % 2 ? Ecs::BOX_NAME_PLATE : Ecs::BOX_CAST;
            Ecs::BoxRelease(unit->entity, firstOut);
            CHECK(freed.back().first == firstOut && freed.back().second == (round % 2 ? cast : plate));
            CHECK(Ecs::BoxOf(unit->entity, firstOut) == nullptr && Ecs::BoxOf(unit->entity, lastOut) == (round % 2 ? plate : cast));
            Ecs::BoxRelease(unit->entity, lastOut);
            CHECK(freed.back().first == lastOut && freed.back().second == (round % 2 ? plate : cast));
        }

        CHECK(freed.size() == 7 && Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == second);

        // A plate goes when its unit goes out of range and another comes with the return: the entity is the same one, and
        // its place for the plate serves while it is absent too.
        uint32_t* shown = new uint32_t[4];
        CHECK(Ecs::BoxAttach(unit->entity, Ecs::BOX_NAME_PLATE, shown));
        OutOfRange(unit);
        Ecs::BoxRelease(unit->entity, Ecs::BOX_NAME_PLATE);
        CHECK(freed.size() == 8 && freed.back().first == Ecs::BOX_NAME_PLATE && freed.back().second == shown);
        Frame();
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_NAME_PLATE) == nullptr);
        Return(unit);
        shown = new uint32_t[4];
        CHECK(Ecs::BoxAttach(unit->entity, Ecs::BOX_NAME_PLATE, shown));
        Frame();
        CHECK(Ecs::BoxOf(unit->entity, Ecs::BOX_NAME_PLATE) == shown);
        // An object that has no plate in the world has no place for one.
        uint32_t* none = new uint32_t[4];
        CHECK(!Ecs::BoxAttach(chest->entity, Ecs::BOX_NAME_PLATE, none) && !Ecs::BoxAttach(item->entity, Ecs::BOX_NAME_PLATE, none));
        CHECK(!Ecs::BoxAttach(unit->entity, Ecs::BOX_NAME_PLATE, none) && LogLines("has one already") == 2);
        delete[] none;
        Ecs::BoxRelease(unit->entity, Ecs::BOX_NAME_PLATE);

        // Many units: each has its own plate, half of them lose it, the others keep theirs when their neighbours die.
        std::vector<std::pair<Object*, uint32_t*>> many;

        for (uint32_t i = 0; i < 40; i++) {
            Object* one = Create(0xB100 + i, i % 5 ? 3 : 4);
            uint32_t* plate = new uint32_t[4];
            plate[0] = i;
            CHECK(Ecs::BoxAttach(one->entity, Ecs::BOX_NAME_PLATE, plate));
            many.push_back({ one, plate });
        }

        Frame();
        freed.clear();

        for (uint32_t i = 0; i < 40; i += 2) {
            Ecs::BoxRelease(many[i].first->entity, Ecs::BOX_NAME_PLATE);
        }

        CHECK(freed.size() == 20);

        for (uint32_t i = 0; i < 40; i += 4) {
            Destroy(many[i].first);
        }

        CHECK(freed.size() == 20);

        for (uint32_t i = 1; i < 40; i += 2) {
            uint32_t* plate = static_cast<uint32_t*>(Ecs::BoxOf(many[i].first->entity, Ecs::BOX_NAME_PLATE));
            CHECK(plate == many[i].second && plate[0] == i);
            Destroy(many[i].first);
        }

        CHECK(freed.size() == 40);

        for (uint32_t i = 2; i < 40; i += 4) {
            Destroy(many[i].first);
        }

        CHECK(freed.size() == 40);

        // Every kind of box, the three above and each one after them: its own place on a unit and on a player and none
        // elsewhere, but for the fade, which every object has, and for those of the other kinds of objects, which no unit
        // has; counted while it is held; kept through an absence; given back at once when it is released, another taken in its place; given back once when its unit dies, in range or not, whatever the other kinds do.
        {
            freed.clear();
            constexpr uint32_t NUM_UNIT_BOXES = Ecs::NUM_BOXES - 5;
            static_assert(Ecs::BOX_ITEM == NUM_UNIT_BOXES && Ecs::BOX_BAG == NUM_UNIT_BOXES + 1 && Ecs::BOX_DYNAMIC_OBJECT == NUM_UNIT_BOXES + 2 && Ecs::BOX_CORPSE == NUM_UNIT_BOXES + 3 && Ecs::BOX_GAME_OBJECT == NUM_UNIT_BOXES + 4, "the boxes no unit has come last");
            uint32_t before[Ecs::NUM_BOXES];
            uint32_t* held[3][Ecs::NUM_BOXES];
            Object* holders[3] = { Create(0xB200, 3), Create(0xB201, 4), Create(0xB202, 3) };
            chestFade = new uint32_t[4];
            itemFade = new uint32_t[4];
            Frame();

            for (uint32_t kind = 0; kind < NUM_UNIT_BOXES; kind++) {
                Ecs::Box box = static_cast<Ecs::Box>(kind);
                before[kind] = Ecs::BoxCount(box);
                uint32_t* none = new uint32_t[4];

                if (box == Ecs::BOX_FADE) {
                    // A chest and an item take one each, keep it to their end, and take no other kind.
                    CHECK(Ecs::BoxOf(chest->entity, box) == nullptr && Ecs::BoxOf(item->entity, box) == nullptr);
                    CHECK(Ecs::BoxAttach(chest->entity, box, chestFade) && Ecs::BoxAttach(item->entity, box, itemFade) && Ecs::BoxCount(box) == before[kind] + 2);
                    CHECK(Ecs::BoxOf(chest->entity, box) == chestFade && Ecs::BoxOf(item->entity, box) == itemFade);
                    before[kind] += 2;
                } else {
                    CHECK(!Ecs::BoxAttach(chest->entity, box, none) && !Ecs::BoxAttach(item->entity, box, none) && Ecs::BoxCount(box) == before[kind]);
                }

                delete[] none;

                for (uint32_t who = 0; who < 3; who++) {
                    CHECK(Ecs::BoxOf(holders[who]->entity, box) == nullptr);
                    held[who][kind] = new uint32_t[4];
                    held[who][kind][0] = 100 * who + kind;
                    CHECK(Ecs::BoxAttach(holders[who]->entity, box, held[who][kind]) && Ecs::BoxCount(box) == before[kind] + who + 1);
                }

                for (uint32_t earlier = 0; earlier <= kind; earlier++) {
                    CHECK(Ecs::BoxOf(holders[0]->entity, static_cast<Ecs::Box>(earlier)) == held[0][earlier]);
                }
            }

            CHECK(freed.empty());
            OutOfRange(holders[2]);
            Frame();

            for (uint32_t kind = NUM_UNIT_BOXES; kind-- > 0;) {
                Ecs::Box box = static_cast<Ecs::Box>(kind);
                CHECK(Ecs::BoxOf(holders[2]->entity, box) == held[2][kind] && held[2][kind][0] == 200 + kind);
                Ecs::BoxRelease(holders[2]->entity, box);
                CHECK(freed.back() == (std::pair<uint32_t, void*>{ kind, held[2][kind] }));
                CHECK(Ecs::BoxOf(holders[2]->entity, box) == nullptr && Ecs::BoxCount(box) == before[kind] + 2);
                Ecs::BoxRelease(holders[2]->entity, box);
                held[2][kind] = new uint32_t[4];
                held[2][kind][0] = 300 + kind;
                CHECK(Ecs::BoxAttach(holders[2]->entity, box, held[2][kind]) && Ecs::BoxCount(box) == before[kind] + 3);
            }

            CHECK(freed.size() == NUM_UNIT_BOXES);
            Return(holders[2]);
            Frame();

            for (uint32_t kind = 0; kind < NUM_UNIT_BOXES; kind++) {
                Ecs::Box box = static_cast<Ecs::Box>(kind);
                CHECK(Ecs::BoxOf(holders[2]->entity, box) == held[2][kind] && held[2][kind][0] == 300 + kind);
                CHECK(Ecs::BoxOf(holders[0]->entity, box) == held[0][kind] && held[0][kind][0] == kind);
            }

            // A player dies in range, a unit out of range: each of their boxes is given back once, under its own kind.
            freed.clear();
            Destroy(holders[1]);
            CHECK(freed.size() == NUM_UNIT_BOXES);
            OutOfRange(holders[2]);
            Destroy(holders[2]);
            CHECK(freed.size() == 2 * NUM_UNIT_BOXES);

            for (uint32_t kind = 0; kind < NUM_UNIT_BOXES; kind++) {
                CHECK(std::count(freed.begin(), freed.end(), std::pair<uint32_t, void*>{ kind, held[1][kind] }) == 1);
                CHECK(std::count(freed.begin(), freed.end(), std::pair<uint32_t, void*>{ kind, held[2][kind] }) == 1);
                CHECK(Ecs::BoxCount(static_cast<Ecs::Box>(kind)) == before[kind] + 1);
            }

            // A unit that gave all its boxes back dies with none.
            for (uint32_t kind = 0; kind < NUM_UNIT_BOXES; kind++) {
                Ecs::BoxRelease(holders[0]->entity, static_cast<Ecs::Box>(kind));
                CHECK(Ecs::BoxCount(static_cast<Ecs::Box>(kind)) == before[kind]);
            }

            CHECK(freed.size() == 3 * NUM_UNIT_BOXES);
            Destroy(holders[0]);
            CHECK(freed.size() == 3 * NUM_UNIT_BOXES);
        }

        // The two boxes of items: an item has a place for the first, a bag for both, a chest, a unit and a player for
        // none. They are kept through an absence and given back once with the bag, its fade too.
        {
            freed.clear();
            Object* bag = Create(0xB210, 2);
            Object* sword = Create(0xB211, 1);
            uint32_t* none = new uint32_t[4];
            uint32_t* states[2] = { new uint32_t[4], new uint32_t[4] };
            uint32_t* slots = new uint32_t[4];
            uint32_t* fade = new uint32_t[4];
            CHECK(Ecs::BoxAttach(bag->entity, Ecs::BOX_ITEM, states[0]) && Ecs::BoxAttach(sword->entity, Ecs::BOX_ITEM, states[1]) && Ecs::BoxCount(Ecs::BOX_ITEM) == 2);
            CHECK(Ecs::BoxAttach(bag->entity, Ecs::BOX_BAG, slots) && Ecs::BoxAttach(bag->entity, Ecs::BOX_FADE, fade) && Ecs::BoxCount(Ecs::BOX_BAG) == 1);
            CHECK(!Ecs::BoxAttach(sword->entity, Ecs::BOX_BAG, none));

            for (const Object* other : { chest, unit, player }) {
                CHECK(!Ecs::BoxAttach(other->entity, Ecs::BOX_ITEM, none) && !Ecs::BoxAttach(other->entity, Ecs::BOX_BAG, none));
            }

            delete[] none;
            OutOfRange(bag);
            Frame();
            CHECK(Ecs::BoxOf(bag->entity, Ecs::BOX_ITEM) == states[0] && Ecs::BoxOf(bag->entity, Ecs::BOX_BAG) == slots);
            Return(bag);
            Frame();
            CHECK(Ecs::BoxOf(bag->entity, Ecs::BOX_ITEM) == states[0] && Ecs::BoxOf(bag->entity, Ecs::BOX_BAG) == slots && freed.empty());
            Destroy(bag);
            CHECK(freed.size() == 3 && Ecs::BoxCount(Ecs::BOX_ITEM) == 1 && Ecs::BoxCount(Ecs::BOX_BAG) == 0);

            for (const std::pair<uint32_t, void*>& box : { std::pair<uint32_t, void*>{ Ecs::BOX_ITEM, states[0] }, { Ecs::BOX_BAG, slots }, { Ecs::BOX_FADE, fade } }) {
                CHECK(std::count(freed.begin(), freed.end(), box) == 1);
            }

            Destroy(sword);
            CHECK(freed.size() == 4 && freed[3] == (std::pair<uint32_t, void*>{ Ecs::BOX_ITEM, states[1] }) && Ecs::BoxCount(Ecs::BOX_ITEM) == 0);
        }

        // The box of a dynamic object, the one of a corpse and the one of a game object: a place for it on its own kind
        // and on no other. Each is kept through an absence and given back once with the object, whether it dies in range or out of it.
        {
            freed.clear();
            Object* area = Create(0xB220, 6);
            Object* corpse = Create(0xB221, 7);
            Object* door = Create(0xB222, 5);
            uint32_t* none = new uint32_t[4];
            uint32_t* areaState = new uint32_t[4];
            uint32_t* corpseState = new uint32_t[4];
            uint32_t* doorState = new uint32_t[4];
            CHECK(Ecs::BoxAttach(area->entity, Ecs::BOX_DYNAMIC_OBJECT, areaState) && Ecs::BoxAttach(corpse->entity, Ecs::BOX_CORPSE, corpseState) && Ecs::BoxAttach(door->entity, Ecs::BOX_GAME_OBJECT, doorState));
            CHECK(!Ecs::BoxAttach(area->entity, Ecs::BOX_CORPSE, none) && !Ecs::BoxAttach(corpse->entity, Ecs::BOX_DYNAMIC_OBJECT, none));
            CHECK(!Ecs::BoxAttach(area->entity, Ecs::BOX_GAME_OBJECT, none) && !Ecs::BoxAttach(corpse->entity, Ecs::BOX_GAME_OBJECT, none));

            for (const Object* other : { chest, item, unit, player }) {
                CHECK(!Ecs::BoxAttach(other->entity, Ecs::BOX_DYNAMIC_OBJECT, none) && !Ecs::BoxAttach(other->entity, Ecs::BOX_CORPSE, none));
            }

            for (const Object* other : { item, unit, player }) {
                CHECK(!Ecs::BoxAttach(other->entity, Ecs::BOX_GAME_OBJECT, none));
            }

            delete[] none;
            CHECK(Ecs::BoxCount(Ecs::BOX_DYNAMIC_OBJECT) == 1 && Ecs::BoxCount(Ecs::BOX_CORPSE) == 1 && Ecs::BoxCount(Ecs::BOX_GAME_OBJECT) == 1);
            OutOfRange(area);
            OutOfRange(corpse);
            OutOfRange(door);
            Frame();
            CHECK(Ecs::BoxOf(door->entity, Ecs::BOX_GAME_OBJECT) == doorState);
            CHECK(Ecs::BoxOf(area->entity, Ecs::BOX_DYNAMIC_OBJECT) == areaState && Ecs::BoxOf(corpse->entity, Ecs::BOX_CORPSE) == corpseState);
            Return(area);
            Frame();
            CHECK(Ecs::BoxOf(area->entity, Ecs::BOX_DYNAMIC_OBJECT) == areaState && freed.empty());
            Destroy(area);
            CHECK(freed.size() == 1 && freed[0] == (std::pair<uint32_t, void*>{ Ecs::BOX_DYNAMIC_OBJECT, areaState }) && Ecs::BoxCount(Ecs::BOX_DYNAMIC_OBJECT) == 0);
            Destroy(corpse);
            CHECK(freed.size() == 2 && freed[1] == (std::pair<uint32_t, void*>{ Ecs::BOX_CORPSE, corpseState }) && Ecs::BoxCount(Ecs::BOX_CORPSE) == 0);
            Destroy(door);
            CHECK(freed.size() == 3 && freed[2] == (std::pair<uint32_t, void*>{ Ecs::BOX_GAME_OBJECT, doorState }) && Ecs::BoxCount(Ecs::BOX_GAME_OBJECT) == 0);
        }

        freed.assign(1, std::pair<uint32_t, void*>{ Ecs::BOX_AURAS, nullptr });
        uint32_t* dying = new uint32_t[4];
        uint32_t* lastPlate = new uint32_t[4];
        CHECK(Ecs::BoxAttach(unit->entity, Ecs::BOX_CAST, dying) && Ecs::BoxAttach(unit->entity, Ecs::BOX_NAME_PLATE, lastPlate));

        // The death of the entity frees it, after the object said it was dying; out of range or not.
        uint32_t* third = new uint32_t[4];
        CHECK(Ecs::BoxAttach(player->entity, Ecs::BOX_AURAS, third));
        Destroy(player);
        CHECK(freed.size() == 2 && freed[1].second == third);
        OutOfRange(unit);
        Destroy(unit);
        CHECK(freed.size() == 5);

        // The three boxes of a unit that dies, each given back once and under its own name, in any order.
        const std::pair<uint32_t, void*> boxes[3] = { { Ecs::BOX_AURAS, second }, { Ecs::BOX_CAST, dying }, { Ecs::BOX_NAME_PLATE, lastPlate } };

        for (const std::pair<uint32_t, void*>& box : boxes) {
            CHECK(std::count(freed.begin() + 2, freed.end(), box) == 1);
        }

        // The chest and the item die with their fade, the only box they hold: each is given back once.
        CHECK(Ecs::BoxOf(chest->entity, Ecs::BOX_FADE) == chestFade && Ecs::BoxOf(item->entity, Ecs::BOX_FADE) == itemFade && Ecs::BoxCount(Ecs::BOX_FADE) == 2);
        Destroy(chest);
        CHECK(freed.size() == 6 && freed[5] == (std::pair<uint32_t, void*>{ Ecs::BOX_FADE, chestFade }) && Ecs::BoxCount(Ecs::BOX_FADE) == 1);
        Destroy(item);
        CHECK(freed.size() == 7 && freed[6] == (std::pair<uint32_t, void*>{ Ecs::BOX_FADE, itemFade }) && Ecs::BoxCount(Ecs::BOX_FADE) == 0);
        freed.resize(3);

        // The world of the game ends and the box stays with its entity; the end of all the entities frees it.
        Object* last = Create(0xB005, 3);
        uint32_t* fourth = new uint32_t[4];
        CHECK(Ecs::BoxAttach(last->entity, Ecs::BOX_AURAS, fourth));
        Frame();
        Ecs::WorldLeave();
        CHECK(Ecs::BoxOf(last->entity, Ecs::BOX_AURAS) == fourth && freed.size() == 3);
        Ecs::Shutdown();
        CHECK(freed.size() == 4 && freed[3].second == fourth);
        CHECK(Ecs::BoxOf(last->entity, Ecs::BOX_AURAS) == nullptr);
        uint32_t* late = new uint32_t[4];
        CHECK(!Ecs::BoxAttach(last->entity, Ecs::BOX_AURAS, late));
        delete[] late;
        s_objects.erase(last->guid);
        delete last;
        s_log.clear();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("client.Auras.1 and client.Cast.1: copies for the extensions that ask for them");
    {
        struct Seen {
            std::unordered_map<uint64_t, uint32_t> auras; // entity to count
            std::unordered_map<uint64_t, uint32_t> casts; // entity to spell
            uint32_t rows;
            uint32_t rowsWithoutAuras;
        };
        static Seen seen;
        auto has = [](const Object* object, uint32_t copy) { return ecs_has_id(Ecs::s_host->world, object->entity, Ecs::s_host->copyIds[copy]); };
        auto aura = [](uint32_t spell, uint8_t slot) {
            ext_aura value = {};
            value.caster = 0xCA57E4;
            value.spell = spell;
            value.slot = slot;
            value.flags = EXT_AURA_EFFECT_1 | EXT_AURA_HAS_DURATION;
            value.level = 80;
            value.stacks = 2;
            value.duration_ms = 30000;
            value.end_ms = s_clock + 20000;
            return value;
        };

        s_log.clear();
        s_auraCalls = 0;
        s_castCalls = 0;
        Ecs::SetClient(MakeClient());
        Ecs::WorldEnter(1);
        Object* self = Create(0xC001, 4, true);
        Object* unit = Create(0xC002, 3);
        Object* plain = Create(0xC003, 3);
        Object* chest = Create(0xC004, 5);
        Object* away = Create(0xC005, 3);
        unit->auras = { aura(100, 0), aura(200, 3), aura(300, 7) };
        away->auras = { aura(900, 1) };
        self->cast.spell = 133;
        self->cast.start_ms = 4000;
        self->cast.end_ms = 7000;
        self->cast.target = 0xC002;
        self->cast.cast_count = 9;
        self->cast.flags = EXT_CAST_NOT_INTERRUPTIBLE;
        unit->cast.channel_spell = 689;
        unit->cast.channel_start_ms = 4500;
        unit->cast.channel_end_ms = 9500;
        Frame();
        OutOfRange(away);
        Frame();

        // Nobody asked: the copies are on no entity and the client is asked nothing.
        const ext_api* table = Ecs::Open("copies");
        const ext_api* other = Ecs::Open("no-copies");
        CHECK(table && other);
        Frame();
        CHECK(!has(unit, Ecs::COPY_AURAS) && !has(unit, Ecs::COPY_CAST) && !has(self, Ecs::COPY_AURAS) && s_auraCalls == 0 && s_castCalls == 0);

        // Another version is another layout: this client has only the first.
        CHECK(table->component_find(table, "client.Auras.2") == 0 && strstr(table->last_error(table), "no component"));
        CHECK(table->component_find(table, "client.Cast.2") == 0 && table->component_find(table, "client.Auras.0") == 0);
        CHECK(table->component_find(table, "client.Auras") == 0 && table->component_find(table, "client.Auras.10") == 0 && table->component_find(table, "client.Cast.1 ") == 0);
        CHECK(!has(unit, Ecs::COPY_AURAS) && !has(unit, Ecs::COPY_CAST));

        // Found by name: every unit and player gets one, here or out of range, empty; nothing else does.
        ext_component aurasId = table->component_find(table, "client.Auras.1");
        ext_component castId = table->component_find(table, "client.Cast.1");
        CHECK(aurasId && castId && aurasId != castId && table->component_find(table, "client.Auras.1") == aurasId);
        CHECK(has(unit, Ecs::COPY_AURAS) && has(unit, Ecs::COPY_CAST) && has(self, Ecs::COPY_AURAS) && has(plain, Ecs::COPY_CAST) && has(away, Ecs::COPY_AURAS));
        CHECK(!has(chest, Ecs::COPY_AURAS) && !has(chest, Ecs::COPY_CAST));
        CHECK(Ecs::s_host->copyUsers[Ecs::COPY_AURAS] == 1 && s_auraCalls == 0);
        const ext_auras* raw = static_cast<const ext_auras*>(ecs_get_id(Ecs::s_host->world, unit->entity, aurasId));
        CHECK(raw && raw->count == 0 && raw->total == 0);

        // get: worked out for this one entity at the call.
        const ext_auras* auras = static_cast<const ext_auras*>(table->get(table, unit->entity, aurasId));
        CHECK(auras && auras->count == 3 && auras->total == 3 && auras->now_ms == s_clock && auras->reserved == 0 && s_auraCalls == 1);
        CHECK(auras && auras->aura[0].spell == 100 && auras->aura[1].spell == 200 && auras->aura[1].slot == 3 && auras->aura[2].spell == 300 && auras->aura[2].slot == 7);
        CHECK(auras && auras->aura[2].caster == 0xCA57E4 && auras->aura[2].flags == (EXT_AURA_EFFECT_1 | EXT_AURA_HAS_DURATION) && auras->aura[2].level == 80 && auras->aura[2].stacks == 2
            && auras->aura[2].duration_ms == 30000 && auras->aura[2].end_ms == s_clock + 20000);
        const ext_cast* cast = static_cast<const ext_cast*>(table->get(table, self->entity, castId));
        CHECK(cast && cast->spell == 133 && cast->start_ms == 4000 && cast->end_ms == 7000 && cast->target == 0xC002 && cast->channel_spell == 0 && cast->now_ms == s_clock && cast->reserved == 0);
        CHECK(cast && cast->cast_count == 9 && cast->flags == EXT_CAST_NOT_INTERRUPTIBLE);
        cast = static_cast<const ext_cast*>(table->get(table, unit->entity, castId));
        CHECK(cast && cast->spell == 0 && cast->channel_spell == 689 && cast->channel_start_ms == 4500 && cast->channel_end_ms == 9500 && cast->cast_count == 0 && cast->flags == 0 && cast->reserved == 0);

        // Absent: a unit that has neither aura nor cast reads an empty list and no spell; a chest has no such component.
        auras = static_cast<const ext_auras*>(table->get(table, plain->entity, aurasId));
        cast = static_cast<const ext_cast*>(table->get(table, plain->entity, castId));
        CHECK(auras && auras->count == 0 && auras->total == 0 && auras->now_ms == s_clock);
        CHECK(cast && cast->spell == 0 && cast->channel_spell == 0 && cast->target == 0 && cast->cast_count == 0 && cast->flags == 0 && cast->now_ms == s_clock);
        CHECK(table->get(table, chest->entity, aurasId) == nullptr && table->get(table, chest->entity, castId) == nullptr);
        CHECK(table->get(table, away->entity, aurasId) == nullptr && strstr(table->last_error(table), "entity"));

        // A table that did not find the name reads none of it.
        CHECK(other->get(other, unit->entity, aurasId) == nullptr && strstr(other->last_error(other), "not a component"));
        ext_term stolen = { aurasId, EXT_READ, 0 };
        CHECK(other->system_create(other, "stolen", other->phase(other, "Update"), &stolen, 1, [](const ext_rows*) {}, nullptr) == EXT_ERR_ACCESS);
        ext_term written = { aurasId, EXT_WRITE, 0 };
        CHECK(table->system_create(table, "written", table->phase(table, "Update"), &written, 1, [](const ext_rows*) {}, nullptr) == EXT_ERR_ACCESS);
        ext_auras forged = {};
        CHECK(table->set(table, unit->entity, aurasId, &forged) != EXT_OK && table->edit(table, unit->entity, aurasId) == nullptr && table->unset(table, unit->entity, castId) != EXT_OK);
        CHECK(has(unit, Ecs::COPY_CAST));

        // True at the call: the client changed its data, the next get says so; without a system nothing else is written.
        s_clock += 100;
        unit->auras.erase(unit->auras.begin());
        s_auraCalls = 0;
        s_castCalls = 0;
        Frame();
        Frame();
        CHECK(s_auraCalls == 0 && s_castCalls == 0);
        auras = static_cast<const ext_auras*>(table->get(table, unit->entity, aurasId));
        CHECK(auras && auras->count == 2 && auras->total == 2 && auras->aura[0].spell == 200 && auras->now_ms == s_clock && s_auraCalls == 1);

        // The list is full: 64 are read, the total says how many there are.
        plain->auras.clear();

        for (uint32_t i = 0; i < 100; i++) {
            plain->auras.push_back(aura(1000 + i, static_cast<uint8_t>(2 * i)));
        }

        auras = static_cast<const ext_auras*>(table->get(table, plain->entity, aurasId));
        CHECK(auras && auras->count == EXT_AURAS_MOST && auras->total == 100 && auras->aura[0].spell == 1000 && auras->aura[63].spell == 1063 && auras->aura[63].slot == 126);
        plain->auras.resize(64);
        auras = static_cast<const ext_auras*>(table->get(table, plain->entity, aurasId));
        CHECK(auras && auras->count == 64 && auras->total == 64);
        plain->auras.resize(65);
        auras = static_cast<const ext_auras*>(table->get(table, plain->entity, aurasId));
        CHECK(auras && auras->count == 64 && auras->total == 65);

        // A system reads them: written once for the frame at the end of the network poll, for those in range.
        ext_term terms[3] = { { table->component_find(table, "client.Guid.1"), EXT_READ, 0 }, { aurasId, EXT_READ | EXT_OPTIONAL, 0 }, { castId, EXT_READ | EXT_OPTIONAL, 0 } };
        auto read = [](const ext_rows* rows) {
            for (uint32_t i = 0; i < rows->count; i++) {
                seen.rows++;

                if (!rows->columns[1].base) {
                    seen.rowsWithoutAuras++;
                    continue;
                }

                seen.auras[rows->entities[i]] = EXT_AT(const ext_auras, rows->columns[1], i)->count;
                seen.casts[rows->entities[i]] = EXT_AT(const ext_cast, rows->columns[2], i)->spell;
            }
        };
        CHECK(table->system_create(table, "read", table->phase(table, "Update"), terms, 3, read, nullptr) == EXT_OK);
        CHECK(Ecs::s_host->copyReaders[Ecs::COPY_AURAS] == 1 && Ecs::s_host->copyReaders[Ecs::COPY_CAST] == 1);
        seen = {};
        s_auraCalls = 0;
        s_castCalls = 0;
        plain->auras.resize(5);
        Frame();
        // self, unit and plain are in range; the chest comes without the columns; the one out of range does not come.
        CHECK(s_auraCalls == 3 && s_castCalls == 3 && seen.rows == 4 && seen.rowsWithoutAuras == 1);
        CHECK(seen.auras[unit->entity] == 2 && seen.auras[plain->entity] == 5 && seen.auras[self->entity] == 0 && seen.casts[self->entity] == 133 && !seen.auras.count(away->entity));

        // Not painted: the systems of Update do not run, the copies are written all the same, at their named place.
        s_auraCalls = 0;
        Frame([] {}, false);
        CHECK(s_auraCalls == 3);

        // Born later, back in range: they have their copies and the system is given them.
        Object* late = Create(0xC006, 3);
        late->auras = { aura(7, 0) };
        CHECK(has(late, Ecs::COPY_AURAS) && has(late, Ecs::COPY_CAST));
        raw = static_cast<const ext_auras*>(ecs_get_id(Ecs::s_host->world, late->entity, aurasId));
        CHECK(raw && raw->count == 0 && raw->total == 0);
        Return(away);
        seen = {};
        Frame();
        CHECK(seen.rows == 6 && seen.auras[late->entity] == 1 && seen.auras[away->entity] == 1);
        OutOfRange(unit);
        seen = {};
        s_auraCalls = 0;
        Frame();
        CHECK(seen.rows == 5 && !seen.auras.count(unit->entity) && s_auraCalls == 4 && has(unit, Ecs::COPY_AURAS));
        Return(unit);
        Frame();

        // A box and a copy on one entity: each goes its own way.
        uint32_t* box = new uint32_t[4];
        Ecs::Client client = MakeClient();
        client.freeBox = [](uint32_t, void* data) { delete[] static_cast<uint32_t*>(data); };
        Ecs::SetClient(client);
        CHECK(Ecs::BoxAttach(unit->entity, Ecs::BOX_AURAS, box));

        // A second table uses them; the first goes: they stay. The last one goes: they leave every entity.
        CHECK(other->component_find(other, "client.Cast.1") == castId && Ecs::s_host->copyUsers[Ecs::COPY_CAST] == 2 && Ecs::s_host->copyUsers[Ecs::COPY_AURAS] == 1);
        cast = static_cast<const ext_cast*>(other->get(other, self->entity, castId));
        CHECK(cast && cast->spell == 133 && other->get(other, self->entity, aurasId) == nullptr);
        Ecs::Close(table);
        Frame();
        CHECK(!has(unit, Ecs::COPY_AURAS) && !has(away, Ecs::COPY_AURAS) && has(unit, Ecs::COPY_CAST) && has(late, Ecs::COPY_CAST));
        CHECK(Ecs::s_host->copyReaders[Ecs::COPY_AURAS] == 0 && Ecs::s_host->copyReaders[Ecs::COPY_CAST] == 0 && Ecs::s_host->copyUsers[Ecs::COPY_AURAS] == 0);
        s_auraCalls = 0;
        s_castCalls = 0;
        Frame();
        CHECK(s_auraCalls == 0 && s_castCalls == 0);
        Object* later = Create(0xC007, 4);
        CHECK(!has(later, Ecs::COPY_AURAS) && has(later, Ecs::COPY_CAST));
        Ecs::Close(other);
        Frame();
        CHECK(!has(unit, Ecs::COPY_CAST) && !has(later, Ecs::COPY_CAST) && Ecs::BoxOf(unit->entity, Ecs::BOX_AURAS) == box);

        // Asked for again, with objects that die and a world that ends while a table holds them.
        const ext_api* again = Ecs::Open("copies-again");
        aurasId = again->component_find(again, "client.Auras.1");
        CHECK(aurasId && has(unit, Ecs::COPY_AURAS) && has(later, Ecs::COPY_AURAS));
        Frame();
        auras = static_cast<const ext_auras*>(again->get(again, unit->entity, aurasId));
        CHECK(auras && auras->count == 2);
        Destroy(unit);
        Destroy(late);
        Frame();
        Ecs::WorldLeave();
        DestroyAll();
        Ecs::Shutdown();
        CHECK(Ecs::ObjectCount() == 0);
        s_log.clear();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("copies: the first reader, a name found inside a callback, readers that stop");
    {
        struct Read {
            uint32_t runs;
            uint32_t auras; // of the unit
            uint32_t aurasNow;
            uint32_t spell; // of the player
            uint32_t castNow;
        };
        struct State {
            const ext_api* table;
            ext_component guidId, aurasId, castId;
            uint64_t unit, self;
            Read read;
            bool tick;        // the loader's tick has work
            bool find;        // which is to find the names first
            bool closeInside; // the system closes its table
            bool fault;       // the system faults
            bool foundInside;
            const void* gotInside;
            char errorInside[128];
            uint32_t leaves;
            uint32_t leaveAuras;
            uint32_t leaveSpell;
        };
        static State s;
        s = {};
        auto has = [](const Object* object, uint32_t copy) { return ecs_has_id(Ecs::s_host->world, object->entity, Ecs::s_host->copyIds[copy]); };
        auto find = [] {
            s.guidId = s.table->component_find(s.table, "client.Guid.1");
            s.aurasId = s.table->component_find(s.table, "client.Auras.1");
            s.castId = s.table->component_find(s.table, "client.Cast.1");
        };
        static auto system = [](const char* phase) {
            ext_term terms[3] = { { s.guidId, EXT_READ, 0 }, { s.aurasId, EXT_READ, 0 }, { s.castId, EXT_READ, 0 } };
            return s.table->system_create(s.table, "first", s.table->phase(s.table, phase), terms, 3, [](const ext_rows* rows) {
                s.read.runs++;

                for (uint32_t i = 0; i < rows->count; i++) {
                    if (rows->entities[i] == s.unit) {
                        s.read.auras = EXT_AT(const ext_auras, rows->columns[1], i)->count;
                        s.read.aurasNow = EXT_AT(const ext_auras, rows->columns[1], i)->now_ms;
                    } else if (rows->entities[i] == s.self) {
                        s.read.spell = EXT_AT(const ext_cast, rows->columns[2], i)->spell;
                        s.read.castNow = EXT_AT(const ext_cast, rows->columns[2], i)->now_ms;
                    }
                }

                if (s.closeInside) {
                    s.closeInside = false;
                    Ecs::Close(s.table);
                }

                if (s.fault) {
                    s.fault = false;
                    RaiseException(0xE0000001, 0, 0, nullptr);
                }
            }, nullptr);
        };
        auto readers = [] { return Ecs::s_host->copyReaders[Ecs::COPY_AURAS] + Ecs::s_host->copyReaders[Ecs::COPY_CAST]; };
        auto users = [] { return Ecs::s_host->copyUsers[Ecs::COPY_AURAS] + Ecs::s_host->copyUsers[Ecs::COPY_CAST]; };

        s_log.clear();
        Ecs::SetClient(MakeClient());
        Ecs::SetCall(Guard);
        Ecs::WorldEnter(1);
        Object* self = Create(0xD001, 4, true);
        Object* unit = Create(0xD002, 3);
        s.self = self->entity;
        s.unit = unit->entity;
        unit->auras.resize(2);
        unit->auras[0].spell = 11;
        unit->auras[1].spell = 12;
        self->cast.spell = 133;
        Ecs::SetFrame([] {
            if (!s.tick) {
                return;
            }

            s.tick = false;

            if (s.find) {
                s.guidId = s.table->component_find(s.table, "client.Guid.1");
                s.aurasId = s.table->component_find(s.table, "client.Auras.1");
                s.castId = s.table->component_find(s.table, "client.Cast.1");
            }

            CHECK(system("BeginFrame") == EXT_OK);
        });

        // A table in the world finds the names and starts a BeginFrame system from the tick of the loader: the system
        // runs in that same call, before any network poll, and reads what the units hold.
        s.table = Ecs::Open("first-tick");
        Frame();
        s.tick = true;
        s.find = true;
        s_clock += 10;
        Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
        CHECK(s.read.runs == 1 && s.read.auras == 2 && s.read.aurasNow == s_clock && s.read.spell == 133 && s.read.castNow == s_clock);
        Ecs::RunPhase(Ecs::PHASE_AFTER_NETWORK);
        Ecs::Close(s.table);
        Frame();
        CHECK(readers() == 0 && users() == 0 && !has(unit, Ecs::COPY_AURAS));

        // The copy is there and was only read with `get`, long ago: the first system is not given that old row.
        s.table = Ecs::Open("first-after-get");
        Frame();
        find();
        const ext_auras* old = static_cast<const ext_auras*>(s.table->get(s.table, unit->entity, s.aurasId));
        const ext_cast* oldCast = static_cast<const ext_cast*>(s.table->get(s.table, self->entity, s.castId));
        CHECK(old && old->count == 2 && oldCast && oldCast->spell == 133);
        uint32_t before = s_clock;
        s_clock += 500;
        unit->auras.resize(5);
        self->cast.spell = 8936;
        Frame();
        CHECK(old->count == 2 && old->now_ms == before && oldCast->spell == 133);
        s.read = {};
        s.tick = true;
        s.find = false;
        Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
        CHECK(s.read.runs == 1 && s.read.auras == 5 && s.read.aurasNow == s_clock && s.read.spell == 8936 && s.read.castNow == s_clock);
        Ecs::RunPhase(Ecs::PHASE_AFTER_NETWORK);
        Ecs::Close(s.table);
        Frame();
        CHECK(readers() == 0 && users() == 0);

        // Found and started between two phases, after the network poll of the frame: the system of Update reads values
        // of the moment it started.
        s.table = Ecs::Open("first-between");
        Frame();
        Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
        Ecs::RunPhase(Ecs::PHASE_AFTER_NETWORK);
        Ecs::RunPhase(Ecs::PHASE_AFTER_MOVE);
        s_clock += 20;
        unit->auras.resize(3);
        find();
        s.read = {};
        s_auraCalls = 0;
        CHECK(system("Update") == EXT_OK && s_auraCalls == 2 && readers() == 2);
        s_clock += 5;
        unit->auras.resize(4);
        Ecs::RunPhase(Ecs::PHASE_BEFORE_CAMERA);
        Ecs::RunPhase(Ecs::PHASE_UPDATE);
        CHECK(s.read.runs == 1 && s.read.auras == 3 && s.read.aurasNow == s_clock - 5 && s.read.spell == 8936);
        Ecs::RunPhase(Ecs::PHASE_AFTER_ENTITIES);
        Ecs::RunPhase(Ecs::PHASE_AFTER_ANIMATE);

        // A second reader of a copy that has one is not a first reader: nothing more is written for it.
        const ext_api* second = Ecs::Open("second-reader");
        Frame();
        ext_component secondId = second->component_find(second, "client.Auras.1");
        ext_term secondTerm = { secondId, EXT_READ, 0 };
        s_auraCalls = 0;
        CHECK(second->system_create(second, "second", second->phase(second, "Update"), &secondTerm, 1, [](const ext_rows*) {}, nullptr) == EXT_OK);
        CHECK(s_auraCalls == 0 && Ecs::s_host->copyReaders[Ecs::COPY_AURAS] == 2);
        Ecs::Close(second);
        Frame();
        CHECK(readers() == 2 && users() == 2);

        // The reader closes its table from inside its system: it is not called again, the copies are written until the
        // next BeginFrame takes the table away, and with it they leave every entity.
        s.read = {};
        s.closeInside = true;
        Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
        Ecs::RunPhase(Ecs::PHASE_AFTER_NETWORK);
        Ecs::RunPhase(Ecs::PHASE_AFTER_MOVE);
        Ecs::RunPhase(Ecs::PHASE_BEFORE_CAMERA);
        Ecs::RunPhase(Ecs::PHASE_UPDATE);
        CHECK(s.read.runs == 1 && !s.closeInside && readers() == 2 && users() == 2 && has(unit, Ecs::COPY_AURAS));
        Ecs::RunPhase(Ecs::PHASE_AFTER_ENTITIES);
        Ecs::RunPhase(Ecs::PHASE_AFTER_ANIMATE);
        s_auraCalls = 0;
        s_castCalls = 0;
        Frame();
        CHECK(s.read.runs == 1 && readers() == 0 && users() == 0 && !has(unit, Ecs::COPY_AURAS) && !has(self, Ecs::COPY_CAST) && s_auraCalls == 0 && s_castCalls == 0);
        Frame();
        CHECK(s_auraCalls == 0 && s_castCalls == 0);

        // The names are found while the host is inside a callback of another table: the copies wait for the next
        // BeginFrame, `get` answers null and says why, and the system started there is given written values in its
        // first run.
        s.table = Ecs::Open("found-inside");
        const ext_api* caller = Ecs::Open("caller");
        Frame();
        CHECK(caller->on_life(caller, EXT_KIND_UNIT, [](const ext_life* life) {
            if (life->event != EXT_LIFE_ENTER || s.foundInside) {
                return;
            }

            s.foundInside = true;
            s.guidId = s.table->component_find(s.table, "client.Guid.1");
            s.aurasId = s.table->component_find(s.table, "client.Auras.1");
            s.castId = s.table->component_find(s.table, "client.Cast.1");
            s.gotInside = s.aurasId ? s.table->get(s.table, s.unit, s.aurasId) : &s;
            snprintf(s.errorInside, sizeof(s.errorInside), "%s", s.table->last_error(s.table));
            CHECK(system("BeginFrame") == EXT_OK);
        }, nullptr) == EXT_OK);
        s.read = {};
        Frame([] { Create(0xD003, 3); });
        CHECK(s.foundInside && s.aurasId && s.castId && s.gotInside == nullptr && strstr(s.errorInside, "next frame"));
        CHECK(s.read.runs == 0 && readers() == 0 && users() == 0 && !has(unit, Ecs::COPY_AURAS));
        CHECK(s.table->get(s.table, unit->entity, s.aurasId) == nullptr && strstr(s.table->last_error(s.table), "next frame"));
        s_clock += 30;
        Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
        CHECK(s.read.runs == 1 && s.read.auras == 4 && s.read.aurasNow == s_clock && s.read.spell == 8936 && s.read.castNow == s_clock);
        CHECK(readers() == 2 && users() == 2 && has(unit, Ecs::COPY_AURAS) && has(s_objects[0xD003], Ecs::COPY_CAST));
        const ext_auras* now = static_cast<const ext_auras*>(s.table->get(s.table, unit->entity, s.aurasId));
        CHECK(now && now->count == 4);
        Ecs::RunPhase(Ecs::PHASE_AFTER_NETWORK);
        Ecs::Close(caller);

        // `get` of a copy inside a leave callback, for a unit that goes out of range and for one that is destroyed:
        // the object is whole, the copy is written at the call.
        CHECK(s.table->on_life(s.table, EXT_KIND_UNIT, [](const ext_life* life) {
            if (life->event != EXT_LIFE_LEAVE) {
                return;
            }

            for (uint32_t i = 0; i < life->count; i++) {
                const ext_auras* auras = static_cast<const ext_auras*>(life->api->get(life->api, life->entities[i], s.aurasId));
                const ext_cast* cast = static_cast<const ext_cast*>(life->api->get(life->api, life->entities[i], s.castId));
                s.leaves++;
                s.leaveAuras = auras ? auras->count : 0xBAD;
                s.leaveSpell = cast ? cast->channel_spell : 0xBAD;
            }
        }, nullptr) == EXT_OK);
        Frame();
        unit->auras.resize(6);
        unit->cast.channel_spell = 689;
        OutOfRange(unit);
        Frame();
        CHECK(s.leaves == 1 && s.leaveAuras == 6 && s.leaveSpell == 689);
        Return(unit);
        Frame();
        unit->auras.resize(1);
        unit->cast.channel_spell = 690;
        s.unit = 0;
        Destroy(unit);
        CHECK(s.leaves == 2 && s.leaveAuras == 1 && s.leaveSpell == 690);
        Frame();

        // The system of the reader faults: the table is stopped, and what it read stops being written and leaves.
        if (s_faults) {
            uint32_t runs = s.read.runs;
            s.fault = true;
            s_faultExpected = true;
            s_faultsCaught = 0;
            Frame();
            s_faultExpected = false;
            CHECK(s_faultsCaught == 1 && !s.fault && s.read.runs == runs + 1 && !Ecs::IsRunning(s.table));
            s_faultsCaught = 0;
            s_auraCalls = 0;
            s_castCalls = 0;
            Frame();
            CHECK(s.read.runs == runs + 1 && readers() == 0 && users() == 0 && !has(self, Ecs::COPY_AURAS) && !has(self, Ecs::COPY_CAST) && s_auraCalls == 0 && s_castCalls == 0);
            // What a stopped table asks for again is refused, and brings nothing back.
            CHECK(s.table->get(s.table, self->entity, s.castId) == nullptr && !has(self, Ecs::COPY_CAST));
        }

        Ecs::Close(s.table);
        Ecs::SetFrame(nullptr);
        Frame();
        Ecs::WorldLeave();
        DestroyAll();
        Ecs::Shutdown();
        CHECK(Ecs::ObjectCount() == 0);
        s_log.clear();
    }

    printf("RESULT %s: %d failed of %d checks\n", s_failures.load() ? "FAIL" : "PASS", s_failures.load(), s_checks.load());
    return s_failures.load() ? 1 : 0;
}
