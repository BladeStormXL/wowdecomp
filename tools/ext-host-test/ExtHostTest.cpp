// Drives the loading of the extension host DLL (game/ecs/ExtensionHost.cpp) as the client does, without the game. Prints
// one line a case and ends with RESULT.
//
// ExtHostTest [folder of the test DLLs] [--no-fault]
// ExtHostTest <folder> --child <mode>: one start, two stages, a world, three frames and the stop with the probe in that
// mode; the parent reads how it ended.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "game/ecs/Ecs.h"
#include "game/extensions/ext_tables.h"
#include "tools/ext-host-test/host_probe.h"

// How a process ends on a write to address 0: by the fault itself, or by the report of the address check.
#if defined(__has_feature) && __has_feature(address_sanitizer)
static const DWORD s_faultCode = 1;
#else
static const DWORD s_faultCode = 0xC0000005;
#endif

static int s_failures;
static int s_checks;

#define CHECK(condition) do { s_checks++; if (!(condition)) { s_failures++; printf("  FAIL line %d: %s\n", __LINE__, #condition); fflush(stdout); } } while (0)

static std::wstring s_folder;
static std::vector<std::string> s_log;
static host_probe_state s_state;
static const int s_subject = 1234;
static uint32_t s_lives;

static void ClientLog(const char* name, int32_t level, const char* text) {
    char line[700];
    snprintf(line, sizeof(line), "%s %d %s", name ? name : "client", level, text);
    s_log.push_back(line);
}

static void StartWorld() {
    Ecs::Client client = {};
    client.log = ClientLog;
    Ecs::SetClient(client);
    Ecs::ExtensionHostPublish(HOST_PROBE_SUBJECT, 2, &s_subject);
}

static std::wstring File(const wchar_t* name) {
    return s_folder + L"\\" + name;
}

static bool Load(const wchar_t* name) {
    return Ecs::ExtensionHostLoadFile(File(name).c_str());
}

static bool Loaded(const wchar_t* name) {
    return GetModuleHandleW(File(name).c_str()) != nullptr;
}

static void Probe(const char* mode) {
    char value[96];
    memset(&s_state, 0, sizeof(s_state));
    snprintf(value, sizeof(value), "%s %llx", mode, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(&s_state)));
    SetEnvironmentVariableA(HOST_PROBE_VARIABLE, value);
}

static void ProbeOk(const char* where) {
    CHECK(s_state.checks > 0);

    if (s_state.failures) {
        s_failures++;
        printf("  FAIL probe, %s: %u failures, first: %s\n", where, s_state.failures, s_state.first_failure);
    }
}

static void Frame() {
    for (uint32_t phase = 0; phase < Ecs::NUM_PHASES; phase++) {
        Ecs::RunPhase(static_cast<Ecs::Phase>(phase));
    }
}

static uint32_t LogLines(const char* part) {
    uint32_t count = 0;

    for (const std::string& line : s_log) {
        count += line.find(part) != std::string::npos;
    }

    return count;
}

// A case that hangs ends the program with a line instead: each has two minutes.
static ULONGLONG s_deadline;
static const char* s_case = "";

static void Case(const char* name) {
    s_case = name;
    InterlockedExchange64(reinterpret_cast<LONG64*>(&s_deadline), static_cast<LONG64>(GetTickCount64() + 120000));
    printf("%s\n", name);
    fflush(stdout);
}

static DWORD WINAPI WatchTime(void*) {
    for (;;) {
        Sleep(200);
        ULONGLONG deadline = static_cast<ULONGLONG>(InterlockedOr64(reinterpret_cast<LONG64*>(&s_deadline), 0));

        if (deadline && GetTickCount64() > deadline) {
            printf("  FAIL time limit of two minutes passed in: %s\nRESULT FAIL: stopped\n", s_case);
            fflush(stdout);
            TerminateProcess(GetCurrentProcess(), 2);
        }
    }
}

// What the client does with a host from its start to its end. No file: the one next to this program, found as the
// client finds its own.
static void Session(const wchar_t* file, bool* loaded) {
    if (file) {
        *loaded = Ecs::ExtensionHostLoadFile(file);
    } else {
        Ecs::ExtensionHostLoad();
        *loaded = GetModuleHandleW(L"WarcraftXL64.dll") != nullptr;
    }

    Ecs::ExtensionHostStage(EXT_HOST_STAGE_ARCHIVES);
    Ecs::ExtensionHostStage(EXT_HOST_STAGE_ENGINE);
    Frame();
    Ecs::WorldEnter(1);
    Frame();
    Frame();
    Ecs::WorldLeave();
    Ecs::ExtensionHostStage(EXT_HOST_STAGE_CLOSING);
    Ecs::ExtensionHostStop();
}

// The eight lines of the sample for a session.
static void SampleOk() {
    CHECK(s_log.size() == 8);

    if (s_log.size() == 8) {
        CHECK(s_log[0] == "host-sample 0 started");
        CHECK(s_log[1] == "host-sample 0 stage: the archives are about to be opened");
        CHECK(s_log[2] == "host-sample 0 stage: the engine starts, no graphics device yet");
        CHECK(s_log[3] == "host-sample 0 frame 1" && s_log[4] == "host-sample 0 frame 2" && s_log[5] == "host-sample 0 frame 3");
        CHECK(s_log[6] == "host-sample 0 stage: the client closes");
        CHECK(s_log[7] == "host-sample 0 stopped after 3 frames");
    }
}

// A table "looks" without a client: one list, a character that is always there, and a choice below 200 is one it has.
namespace StandIn {
    static std::vector<ext_look_choice> s_choices;
    static uint32_t s_revision;
    static void (*s_shown)(uint64_t subject, uint32_t revision);

    static uint32_t FateOf(const ext_look_choice& one) {
        return one.choice < 200 ? EXT_LOOK_KEPT : EXT_LOOK_UNKNOWN_CHOICE;
    }

    static uint32_t Set(uint64_t, const ext_look_choice* choices, uint32_t count) {
        s_choices.assign(choices, choices + count);
        return ++s_revision;
    }

    static uint32_t Clear(uint64_t) {
        s_choices.clear();
        return ++s_revision;
    }

    static int State(uint64_t, ext_look_state* out, uint32_t size) {
        ext_look_state state = {};
        state.revision = s_revision;
        state.drawn = 1;
        state.newer = 1;
        state.set_count = static_cast<uint32_t>(s_choices.size());

        for (const ext_look_choice& one : s_choices) {
            state.kept_count += FateOf(one) == EXT_LOOK_KEPT;
        }

        memcpy(out, &state, size < sizeof(state) ? size : sizeof(state));
        return 1;
    }

    static uint32_t List(uint64_t, ext_look_choice* out, uint32_t* fates, uint32_t capacity) {
        for (uint32_t i = 0; out && i < s_choices.size() && i < capacity; i++) {
            out[i] = s_choices[i];
            fates[i] = FateOf(s_choices[i]);
        }

        return static_cast<uint32_t>(s_choices.size());
    }

    static uint32_t Shown(uint64_t, ext_look_choice*, uint32_t) {
        return 0;
    }

    static void SetShown(void (*fn)(uint64_t subject, uint32_t revision)) {
        s_shown = fn;
    }

    static void Forget() {
        s_choices.clear();
        s_shown = nullptr;
    }

    static const ext_looks_api s_table = { sizeof(ext_looks_api), EXT_LOOKS_VERSION, Set, Clear, State, List, Shown, SetShown };
}

// The same file with the machine of its header changed to x86: Windows refuses it as it refuses a 32 bit DLL.
static bool MakeWrongArchitecture(const wchar_t* from, const wchar_t* to) {
    if (!CopyFileW(File(from).c_str(), File(to).c_str(), FALSE)) {
        return false;
    }

    HANDLE file = CreateFileW(File(to).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD done = 0;
    LONG header = 0;
    WORD machine = IMAGE_FILE_MACHINE_I386;
    bool ok = SetFilePointer(file, 0x3C, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER && ReadFile(file, &header, sizeof(header), &done, nullptr) && done == sizeof(header)
        && SetFilePointer(file, header + 4, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER && WriteFile(file, &machine, sizeof(machine), &done, nullptr) && done == sizeof(machine);
    CloseHandle(file);
    return ok;
}

// How a child of this program ends in a mode of the probe: its exit code, or 0xFFFFFFFF.
static DWORD Child(const char* mode) {
    wchar_t program[MAX_PATH];
    GetModuleFileNameW(nullptr, program, MAX_PATH);
    wchar_t wide[32];
    MultiByteToWideChar(CP_UTF8, 0, mode, -1, wide, 32);
    std::wstring command = std::wstring(L"\"") + program + L"\" \"" + s_folder + L"\" --child " + wide;
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};

    if (!CreateProcessW(program, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        return 0xFFFFFFFF;
    }

    DWORD code = 0xFFFFFFFF;

    if (WaitForSingleObject(process.hProcess, 30000) == WAIT_OBJECT_0) {
        GetExitCodeProcess(process.hProcess, &code);
    } else {
        TerminateProcess(process.hProcess, 0xFFFFFFFF);
    }

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}

int main(int argc, char** argv) {
    bool faults = true;
    const char* child = nullptr;

    {
        wchar_t program[MAX_PATH];
        GetModuleFileNameW(nullptr, program, MAX_PATH);
        s_folder = program;
        s_folder.resize(s_folder.find_last_of(L"\\/"));
    }

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--no-fault")) {
            faults = false;
        } else if (!strcmp(argv[i], "--child") && i + 1 < argc) {
            child = argv[++i];
        } else {
            wchar_t wide[MAX_PATH];
            MultiByteToWideChar(CP_ACP, 0, argv[i], -1, wide, MAX_PATH);
            wchar_t full[MAX_PATH];
            GetFullPathNameW(wide, MAX_PATH, full, nullptr);
            s_folder = full;
        }
    }

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    CloseHandle(CreateThread(nullptr, 0, WatchTime, nullptr, 0, nullptr));
    bool loaded = false;

    if (child) {
        // Ends by the fault, uncaught; an end without one is a failure for the parent.
        StartWorld();
        Probe(child);
        Session(File(L"host_probe.dll").c_str(), &loaded);
        Ecs::Shutdown();
        return loaded ? 0 : 3;
    }

    StartWorld();

    // ---------------------------------------------------------------------------------------------------------------
    Case("no DLL: nothing, not a line");
    {
        CHECK(!Load(L"host_absent.dll"));
        // The client's own way: no WarcraftXL64.dll next to this program.
        Ecs::ExtensionHostLoad();
        CHECK(!Ecs::ExtensionHostLoadFile(nullptr));
        CHECK(s_log.empty());
        // The stages and the end go on without one.
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ARCHIVES);
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ENGINE);
        Frame();
        Ecs::ExtensionHostStop();
        CHECK(s_log.empty());
        Ecs::Shutdown();
        StartWorld();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("not loadable: one line with the Windows error");
    {
        CHECK(MakeWrongArchitecture(L"host_sample.dll", L"host_wrong_architecture.dll"));
        CHECK(!Load(L"host_wrong_architecture.dll"));
        CHECK(s_log.size() == 1 && LogLines("client 2 host_wrong_architecture.dll is not loaded: Windows error 193, host_wrong_architecture.dll is not a valid Win32 application.") == 1);
        DeleteFileW(File(L"host_wrong_architecture.dll").c_str());

        // An import that is not there. Its DLL sits in a folder beside, and the current folder is not searched.
        wchar_t before[MAX_PATH];
        GetCurrentDirectoryW(MAX_PATH, before);
        CHECK(GetFileAttributesW(File(L"gone\\host_gone.dll").c_str()) != INVALID_FILE_ATTRIBUTES);
        SetCurrentDirectoryW(File(L"gone").c_str());
        CHECK(!Load(L"host_needs.dll"));
        SetCurrentDirectoryW(before);
        CHECK(s_log.size() == 2 && LogLines("client 2 host_needs.dll is not loaded: Windows error 126") == 1);

        // A file that is no DLL at all.
        HANDLE file = CreateFileW(File(L"host_text.dll").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD done = 0;
        WriteFile(file, "not a DLL", 9, &done, nullptr);
        CloseHandle(file);
        CHECK(!Load(L"host_text.dll"));
        DeleteFileW(File(L"host_text.dll").c_str());
        CHECK(s_log.size() == 3 && LogLines("client 2 host_text.dll is not loaded: Windows error") == 1);

        // A folder that is not there is not an absent file: it is said.
        CHECK(!Ecs::ExtensionHostLoadFile((s_folder + L"\\no-such-folder\\WarcraftXL64.dll").c_str()));
        CHECK(s_log.size() == 4 && LogLines("client 2 WarcraftXL64.dll is not loaded: Windows error 3,") == 1);

        for (const std::string& line : s_log) {
            printf("  %s\n", line.c_str());
        }

        s_log.clear();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("no ext_host_start: unloaded, one line");
    {
        CHECK(!Load(L"host_no_export.dll"));
        CHECK(!Loaded(L"host_no_export.dll"));
        CHECK(s_log.size() == 1 && LogLines("client 2 host_no_export.dll has no ext_host_start: unloaded") == 1);
        s_log.clear();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("ext_host_start returns 0: the defaults are back, its tables are closed, unloaded, one line");
    {
        Probe("refuse");
        CHECK(!Load(L"host_probe.dll"));
        CHECK(s_state.starts == 1 && s_state.stops == 0);
        ProbeOk("refuse");
        CHECK(!Loaded(L"host_probe.dll"));
        CHECK(s_log.size() == 1 && LogLines("client 2 host_probe.dll did not start (ext_host_start returned 0): unloaded") == 1);

        // Nothing of it is called any more: every address it gave lies in a DLL that is gone.
        CHECK(Ecs::g_phaseWork[Ecs::PHASE_BEGIN_FRAME] == 0 && Ecs::g_phaseWork[Ecs::PHASE_UPDATE] == 0);
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ARCHIVES);
        Frame();
        Ecs::WorldEnter(1);
        Frame();
        CHECK(s_state.stage_count == 0 && s_state.frames == 0 && s_state.calls == 0 && s_state.lives == 0);

        // Its names are free, and a table goes to the log and the calls of the client again.
        const ext_api* first = Ecs::Open("probe-first");
        const ext_api* second = Ecs::Open("probe-second");
        CHECK(first && second);

        if (first && second) {
            CHECK(second->component_register(second, "probe-second.Data", 8, 8, EXT_KIND_UNIT) != 0);
            CHECK(first->on_life(first, EXT_KIND_UNIT, [](const ext_life*) { s_lives++; }, nullptr) == EXT_OK);
            first->log(first, EXT_LOG_INFO, "mine");
            Frame();
            CHECK(s_lives == 1 && s_state.calls == 0 && s_state.logs == 0 && LogLines("probe-first 0 mine") == 1);
            Ecs::Close(first);
            Ecs::Close(second);
        }

        Ecs::WorldLeave();
        Ecs::ExtensionHostStop();
        Ecs::Shutdown();
        s_log.clear();
        StartWorld();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("a host that stays: each stage once and in order, the frames, the calls, the log, the stop");
    {
        Probe("ok");
        CHECK(Load(L"host_probe.dll"));
        CHECK(Loaded(L"host_probe.dll"));
        CHECK(s_state.starts == 1 && s_state.stage_count == 0 && s_state.thread_logs == 1);
        // One host at a time.
        CHECK(!Load(L"host_sample.dll") && !Loaded(L"host_sample.dll"));

        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ARCHIVES);
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ARCHIVES);
        Ecs::ExtensionHostStage(0);
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ENGINE);
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ARCHIVES);
        Ecs::ExtensionHostStage(7); // one a later client may add
        Ecs::ExtensionHostStage(EXT_HOST_STAGE_ENGINE);
        CHECK(s_state.stage_count == 3 && s_state.stages[0] == EXT_HOST_STAGE_ARCHIVES && s_state.stages[1] == EXT_HOST_STAGE_ENGINE && s_state.stages[2] == 7);

        // Outside the world the frame function runs alone; in it the world enter goes through the function of set_call.
        Frame();
        Frame();
        CHECK(s_state.frames == 2 && s_state.logs == 2 && s_state.calls == 0);
        Ecs::WorldEnter(1);
        Frame();
        CHECK(s_state.frames == 3 && s_state.lives == 1 && s_state.calls >= 1);
        // The lines of its tables went to its own function, not to the log of the client.
        CHECK(s_log.empty());

        // A stage is not told from another thread.
        HANDLE thread = CreateThread(nullptr, 0, [](void*) -> DWORD { Ecs::ExtensionHostStage(9); return 0; }, nullptr, 0, nullptr);
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
        CHECK(s_state.stage_count == 3);

        Ecs::WorldLeave();
        uint32_t calls = s_state.calls;
        Ecs::ExtensionHostStop();
        CHECK(s_state.stops == 1 && !Loaded(L"host_probe.dll"));
        ProbeOk("ok");

        // The table it left open is closed and the defaults are back.
        Frame();
        const ext_api* second = Ecs::Open("probe-second");
        CHECK(second != nullptr);
        CHECK(second && second->component_register(second, "probe-second.Data", 8, 8, EXT_KIND_UNIT) != 0);
        Ecs::WorldEnter(1);
        Frame();
        CHECK(s_state.frames == 3 && s_state.calls == calls);
        Ecs::WorldLeave();
        Ecs::Close(second);
        Ecs::ExtensionHostStop();
        CHECK(s_state.stops == 1);
        Ecs::Shutdown();
        StartWorld();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("the sample of the interface, three times");
    {
        for (int round = 0; round < 3; round++) {
            s_log.clear();
            Session(File(L"host_sample.dll").c_str(), &loaded);
            CHECK(loaded && !Loaded(L"host_sample.dll"));
            SampleOk();
        }

        for (const std::string& line : s_log) {
            printf("  %s\n", line.c_str());
        }

        s_log.clear();
        Ecs::Shutdown();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("WarcraftXL64.dll next to the program, found by the client's own search");
    {
        wchar_t program[MAX_PATH];
        GetModuleFileNameW(nullptr, program, MAX_PATH);
        std::wstring host = program;
        host.resize(host.find_last_of(L"\\/") + 1);
        host += L"WarcraftXL64.dll";
        StartWorld();
        CHECK(CopyFileW(File(L"host_sample.dll").c_str(), host.c_str(), FALSE));
        // Another folder as the current one changes nothing.
        wchar_t before[MAX_PATH];
        GetCurrentDirectoryW(MAX_PATH, before);
        SetCurrentDirectoryW(File(L"gone").c_str());
        Session(nullptr, &loaded);
        SetCurrentDirectoryW(before);
        CHECK(loaded && !GetModuleHandleW(L"WarcraftXL64.dll"));
        SampleOk();
        CHECK(DeleteFileW(host.c_str()));
        s_log.clear();
        Ecs::Shutdown();

        // One of another architecture: one line, and the session goes on without a host. No other name is looked for.
        std::wstring other = host.substr(0, host.find_last_of(L"\\/") + 1) + L"ExtensionHost.dll";
        StartWorld();
        CHECK(MakeWrongArchitecture(L"host_sample.dll", L"host_wrong_architecture.dll"));
        CHECK(MoveFileExW(File(L"host_wrong_architecture.dll").c_str(), host.c_str(), MOVEFILE_REPLACE_EXISTING));
        CHECK(CopyFileW(File(L"host_sample.dll").c_str(), other.c_str(), FALSE));
        Session(nullptr, &loaded);
        CHECK(!loaded && !GetModuleHandleW(L"ExtensionHost.dll"));
        CHECK(s_log.size() == 1 && LogLines("client 2 WarcraftXL64.dll is not loaded: Windows error 193, WarcraftXL64.dll is not a valid Win32 application.") == 1);
        CHECK(DeleteFileW(host.c_str()));
        CHECK(DeleteFileW(other.c_str()));
        s_log.clear();
        Ecs::Shutdown();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("a path longer than 260 characters");
    {
        // Three folders of 100 letters under the test folder, made and removed in the form that has no limit.
        std::wstring folder = L"\\\\?\\" + s_folder;
        std::wstring plain = s_folder;
        std::vector<std::wstring> made;

        for (int depth = 0; depth < 3; depth++) {
            folder += L"\\" + std::wstring(100, static_cast<wchar_t>(L'a' + depth));
            plain += L"\\" + std::wstring(100, static_cast<wchar_t>(L'a' + depth));
            CreateDirectoryW(folder.c_str(), nullptr);
            made.push_back(folder);
        }

        StartWorld();
        CHECK(plain.size() > 300);
        CHECK(CopyFileW(File(L"host_sample.dll").c_str(), (folder + L"\\WarcraftXL64.dll").c_str(), FALSE));
        // Written with "." and "..", which the form without a limit would take as names.
        std::wstring dotted = plain + L"\\.\\..\\" + std::wstring(100, L'c') + L"\\WarcraftXL64.dll";
        CHECK(Ecs::ExtensionHostLoadFile(dotted.c_str()));
        // A DLL loaded this way sees its own path in that form.
        HMODULE module = GetModuleHandleW((folder + L"\\WarcraftXL64.dll").c_str());
        wchar_t seen[1024] = L"";
        GetModuleFileNameW(module, seen, 1024);
        CHECK(module && !wcsncmp(seen, L"\\\\?\\", 4));
        Ecs::ExtensionHostStop();
        s_log.clear();
        Session(dotted.c_str(), &loaded);
        CHECK(loaded);
        SampleOk();
        s_log.clear();

        // Absent there is still silent, and a wrong file there is still said.
        CHECK(!Ecs::ExtensionHostLoadFile((plain + L"\\Absent.dll").c_str()));
        CHECK(s_log.empty());
        CHECK(DeleteFileW((folder + L"\\WarcraftXL64.dll").c_str()));

        while (!made.empty()) {
            CHECK(RemoveDirectoryW(made.back().c_str()));
            made.pop_back();
        }

        Ecs::Shutdown();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("a small host gives a character its choices with a table of the client");
    {
        // Another version alone is not the one it asks for: it leaves.
        StartWorld();
        Ecs::ExtensionHostPublish("looks", EXT_LOOKS_VERSION + 1, &StandIn::s_table, StandIn::Forget);
        CHECK(!Load(L"host_looks.dll"));
        CHECK(!Loaded(L"host_looks.dll") && LogLines("did not start") == 1);
        s_log.clear();

        Ecs::ExtensionHostPublish("looks", EXT_LOOKS_VERSION, &StandIn::s_table, StandIn::Forget);
        CHECK(Load(L"host_looks.dll"));
        CHECK(StandIn::s_shown != nullptr);
        Frame();
        Frame();
        StandIn::s_shown(0x700000002, 3);
        CHECK(s_log.size() == 3);
        CHECK(LogLines("host-looks 0 revision 1 drawn 1 newer 1 set 3 kept 2 fates 0 0 1 last 0:999") == 1);
        CHECK(LogLines("host-looks 0 cleared 1 left 0") == 1);
        CHECK(LogLines("host-looks 0 shown 1 revision 1") == 1);
        Ecs::ExtensionHostStop();
        // Its function is dropped before its code goes.
        CHECK(!StandIn::s_shown && !Loaded(L"host_looks.dll"));
        s_log.clear();
        Ecs::Shutdown();
    }

    // ---------------------------------------------------------------------------------------------------------------
    Case("a thread still inside the log function of the host when it stops: its code stays until the call returns");
    {
        StartWorld();
        Probe("slow-log");
        CHECK(Load(L"host_probe.dll"));
        uint32_t before = s_state.thread_logs;
        ULONGLONG start = GetTickCount64();
        Ecs::ExtensionHostStop();
        ULONGLONG waited = GetTickCount64() - start;
        printf("  waited %llu ms\n", waited);
        // The call ended before the stop did, and only then the DLL went.
        CHECK(s_state.stops == 1 && s_state.thread_logs == before + 1 && waited >= 300 && waited < 4000);
        CHECK(!Loaded(L"host_probe.dll") && s_log.empty());
        Ecs::Shutdown();

        // One that does not return in five seconds: a line, and the DLL stays rather than lose code that runs.
        StartWorld();
        Probe("stuck-log");
        CHECK(Load(L"host_probe.dll"));
        before = s_state.thread_logs;
        start = GetTickCount64();
        Ecs::ExtensionHostStop();
        waited = GetTickCount64() - start;
        printf("  waited %llu ms\n", waited);
        CHECK(s_state.stops == 1 && s_state.thread_logs == before && waited >= 4900 && waited < 7000);
        CHECK(Loaded(L"host_probe.dll"));
        CHECK(s_log.size() == 1 && LogLines("client 2 the extension host is still inside its log function on another thread: left loaded") == 1);

        for (int i = 0; i < 50 && s_state.thread_logs == before; i++) {
            Sleep(100);
        }

        CHECK(s_state.thread_logs == before + 1);
        s_log.clear();
        Ecs::Shutdown();
    }

    // ---------------------------------------------------------------------------------------------------------------
    if (faults) {
        Case("a fault in the host is not caught: the process ends with it");
        // The same run without a fault ends well, so each end below is the fault's.
        DWORD code = Child("ok");
        printf("  %-12s exit code %08lx\n", "ok", code);
        CHECK(code == 0);

        for (const char* mode : { "fault-start", "fault-stage", "fault-frame", "fault-log", "fault-call", "fault-stop" }) {
            code = Child(mode);
            printf("  %-12s exit code %08lx\n", mode, code);
            CHECK(code == s_faultCode);
        }
    }

    printf("RESULT %s: %d failed of %d checks\n", s_failures ? "FAIL" : "PASS", s_failures, s_checks);
    return s_failures ? 1 : 0;
}
