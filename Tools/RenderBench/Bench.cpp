#include <windows.h>
#include <dbghelp.h>
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "Engine/Source/Base/Base.h"
#include "Engine/Source/ConsoleBase/ConsoleCommand.h"
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/Event/Event.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Gx/GxPerf.h"
#include "Engine/Source/Gxu/GxuLight.h"
#include "Engine/Source/Os/OsIME.h"
#include "Engine/Source/Os/System.h"
#include "Engine/Source/Os/Time.h"
#include "Engine/Source/Scrn/Scrn.h"
#include "Engine/Source/Services/AsyncFile.h"
#include "Engine/Source/Services/SysMessage.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Engine/Source/Tempest/crandom.h"
#include "WoW/Common/ComponentCore/CharacterComponent.h"
#include "WoW/Source/Client.h"
#include "WoW/Source/ConsoleDevice/ConsoleDevice.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DB/Rec/Startup_StringsRec.h"
#include "WoW/Source/SoundInterface/SoundInterface2.h"
#include "WoW/Source/WorldClient/World.h"
#include "WoW/Source/WorldClient/WorldParam.h"
#include "WoW/Source/WorldClient/shadow.h"
#include "WoW/Source/WowSysMessageOutput.h"
#include "Tools/RenderBench/Clock.h"
#include "Tools/RenderBench/Image.h"
#include "Tools/RenderBench/Startup.h"
#include "Tools/RenderBench/World.h"

/**
 * RenderBench: draws scenes of the game world with a chosen graphics device, saves a picture of each and measures its
 * frames. See USAGE.
 *
 * Each scene goes through these steps, a frame of the screen layer at a time:
 *   load      the world's time stands still, and the frames go on until no file is asked for any more
 *   warm-up   a fixed number of frames of 1/60 s, for the fades, the light and the particles to settle: the picture then
 *             shows the same moment in every run
 *   picture   the last frame of the warm-up, read back before its present
 *   measure   the frames timed, the world still moving 1/60 s a frame whatever they take, for all the devices to draw
 *             the same thing
 */

static const char USAGE[] =
    "RenderBench64 -data <Data folder> [options]\n"
    "  -api <name>        graphics device, as the gxApi setting: D3D9, D3D9Ex, OpenGL, Vulkan (default D3D9)\n"
    "  -size <W>x<H>      window size, larger than the monitor too (default 1600x900)\n"
    "  -run <folder>      where the engine writes its WTF and Logs folders (default: the current folder)\n"
    "  -out <folder>      where the pictures and results-<api>.csv go (default: the run folder)\n"
    "  -scenes <file>     the scenes, one a line; default: the built-in list\n"
    "  -only <name>       draws only this scene of the list; can be repeated\n"
    "  -frames <count>    frames measured for each scene (default 300)\n"
    "  -warmup <count>    frames of 1/60 s before the picture (default 240)\n"
    "  -limit <seconds>   gives up when a scene takes longer (default 180)\n"
    "  -cvar <name=value> any setting of the client; can be repeated\n"
    "  A scene: name map x y z yaw pitch time\n"
    "    map: its ID or its folder's name; yaw: degrees from north to west; pitch: degrees up; time: HH:MM\n"
    "    # starts a comment\n"
    "RenderBench64 -compare <a.bmp> <b.bmp> [<difference.bmp>] [-threshold <0 to 255>]\n"
    "  prints the mean absolute difference (0 to 255) and the share of the pixels over the threshold (default 8);\n"
    "  the difference picture is 8 times brighter than the difference\n"
    "Exit code: 0 done, 1 bad arguments or files, 2 the device or the data does not start, 3 time limit, 4 a scene\n"
    "failed.\n";

static const char* const DEFAULT_SCENES[] = {
    "dalaran        571   5700    620   690    10   -10  18:00", // a capital city: many models and buildings
    "elwynn         0    -9440    -60    85  -110   -12  09:00", // open land, trees and a river
    "ironforge      0    -4960   -930   510   -45    -5  12:00", // inside a building
    "stormpeaks     571   6130  -1060   440    60    -8  12:00", // snow
    "zangarmarsh    530    300   6200    60     0   -10  15:00", // liquids and glowing plants
};

enum EXIT_CODE {
    EXIT_DONE = 0,
    EXIT_ARGUMENTS = 1,
    EXIT_START = 2,
    EXIT_TIME_LIMIT = 3,
    EXIT_SCENE = 4,
};

struct Scene {
    /// Its place in the whole list, from 1.
    uint32_t number;
    std::string name;
    std::string map;
    float position[3];
    float yaw;
    float pitch;
    int32_t timeOfDay;
};

struct Options {
    std::string data;
    std::string api = "D3D9";
    std::string size = "1600x900";
    std::string run = ".";
    std::string out;
    std::string scenes;
    std::vector<std::string> only;
    std::vector<std::string> cvars;
    uint32_t frames = 300;
    uint32_t warmup = 240;
    uint32_t limit = 180;
};

enum STEP {
    STEP_OPEN,
    STEP_LOAD,
    STEP_WARM_UP,
    STEP_MEASURE,
    STEP_DONE,
};

struct Frame {
    double total; // from the end of the present before to the end of this one's
    double present;
    uint32_t draws;
    uint32_t primitives;
    double gpu; // of the frame the GPU ended meanwhile, 0 when the device does not count it
};

static Options s_options;
static std::vector<Scene> s_scenes;
static int s_exitCode;

static HEVENTCONTEXT s_context;
static HLAYER s_layer;
static FILE* s_results;

static STEP s_step;
static size_t s_scene;
static uint32_t s_stepFrames;
static uint32_t s_idleFrames;
static double s_sceneStart;
static double s_loadSeconds;
static double s_lastPresentEnd;
static bool s_takePicture;
static std::vector<Frame> s_frames;
/** Set while frames are measured, for a profiler outside: "RenderBench.Measure.<process id>". */
static HANDLE s_measureEvent;

static const float FRAME_SEC = 1.0f / 60.0f;
/** Frames in a row with no file asked for, after which a scene is loaded. */
static const uint32_t LOADED_IDLE_FRAMES = 30;

// ---- Time limit

static std::atomic<uint64_t> s_deadline;

static void SetDeadline() {
    s_deadline = GetTickCount64() + static_cast<uint64_t>(s_options.limit) * 1000;
}

/** Ends the process, whatever the main thread is stuck in. */
static DWORD WINAPI WatchDeadline(LPVOID parameter) {
    while (GetTickCount64() < s_deadline) {
        Sleep(200);
    }

    printf("time limit of %u s reached%s%s\n", s_options.limit, s_scene < s_scenes.size() ? " in " : "", s_scene < s_scenes.size() ? s_scenes[s_scene].name.c_str() : "");
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), EXIT_TIME_LIMIT);
    return 0;
}

// ---- Results

static std::string PicturePath(const Scene& scene) {
    return s_options.out + "\\" + scene.name + "-" + s_options.api + ".bmp";
}

static void TakePicture(const Scene& scene) {
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    CiRect rect;
    rect.minX = 0;
    rect.minY = 0;
    rect.maxX = static_cast<int32_t>(window.maxX - window.minX);
    rect.maxY = static_cast<int32_t>(window.maxY - window.minY);
    TSGrowableArray<CImVector> pixels;
    GxReadPixels(rect, pixels);

    Image image;
    image.width = static_cast<uint32_t>(rect.maxX - rect.minX);
    image.height = static_cast<uint32_t>(rect.maxY - rect.minY);

    if (pixels.Count() != image.width * image.height || !pixels.Count()) {
        printf("%s: the device gave no picture\n", scene.name.c_str());
        s_exitCode = EXIT_SCENE;
        return;
    }

    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(pixels.Ptr());
    image.pixels.assign(bytes, bytes + static_cast<size_t>(pixels.Count()) * 4);
    const std::string path = PicturePath(scene);

    if (!ImageWriteBmp(path.c_str(), image)) {
        printf("%s: could not write %s\n", scene.name.c_str(), path.c_str());
        s_exitCode = EXIT_SCENE;
    }
}

static void WriteResults(const Scene& scene) {
    std::vector<double> totals;
    double total = 0.0;
    double present = 0.0;
    double draws = 0.0;
    double primitives = 0.0;
    double gpu = 0.0;

    for (const Frame& frame : s_frames) {
        totals.push_back(frame.total * 1000.0);
        total += frame.total * 1000.0;
        present += frame.present * 1000.0;
        draws += frame.draws;
        primitives += frame.primitives;
        gpu += frame.gpu * 1000.0;
    }

    if (totals.empty()) {
        return;
    }

    std::sort(totals.begin(), totals.end());
    const double count = static_cast<double>(totals.size());
    const double median = totals[totals.size() / 2];
    const double slowest = totals[std::min(totals.size() - 1, static_cast<size_t>(std::ceil(count * 0.99)) - 1)];

    printf("%-14s average %7.3f ms, median %7.3f, 99%% %7.3f; main thread %7.3f, present %7.3f; GPU %7.3f; %5.0f draws, %8.0f primitives; loaded in %.1f s\n",
        scene.name.c_str(), total / count, median, slowest, (total - present) / count, present / count, gpu / count, draws / count, primitives / count, s_loadSeconds);
    fflush(stdout);

    if (s_results) {
        fprintf(s_results, "%s,%s,%s,%zu,%.4f,%.4f,%.4f,%.4f,%.4f,%.0f,%.0f,%.2f,%.4f\n", scene.name.c_str(), s_options.api.c_str(), s_options.size.c_str(),
            totals.size(), total / count, median, slowest, (total - present) / count, present / count, draws / count, primitives / count, s_loadSeconds, gpu / count);
        fflush(s_results);
    }
}

// ---- Scenes

static void SetStep(STEP step) {
    s_step = step;
    s_stepFrames = 0;
    s_idleFrames = 0;
}

static void NextScene() {
    s_scene++;
    SetDeadline();
    SetStep(s_scene < s_scenes.size() ? STEP_OPEN : STEP_DONE);

    if (s_step == STEP_DONE) {
        EventPostCloseEx(s_context);
    }
}

static void OpenScene() {
    const Scene& scene = s_scenes[s_scene];
    // The clock must not go back, so each scene has its own moment. It comes from the whole list: a scene drawn alone
    // (-only) is then the same as after the others.
    ClockSet(scene.number * 0x100000);
    g_rndSeed.SetSeed(1);
    s_sceneStart = ClockRealSeconds();

    const int32_t mapId = WorldFindMap(scene.map.c_str());
    const C3Vector position(scene.position[0], scene.position[1], scene.position[2]);
    const float degree = 3.14159265f / 180.0f;

    if (mapId < 0 || !WorldOpen(mapId, position, scene.yaw * degree, scene.pitch * degree, scene.timeOfDay)) {
        printf("%s: no map %s\n", scene.name.c_str(), scene.map.c_str());
        s_exitCode = EXIT_SCENE;
        NextScene();
        return;
    }

    SetStep(STEP_LOAD);
}

/** The screen layer: a frame of the scene. */
static void PaintScene(void* param, const RECTF* rect, const RECTF* visible, float elapsedSec) {
    ClockScope clock;

    if (s_step == STEP_OPEN) {
        OpenScene();
    }

    float worldSec = 0.0f;

    if (s_step == STEP_LOAD) {
        s_idleFrames = AsyncFileReadIsReading() ? 0 : s_idleFrames + 1;
        AsyncFileReadWaitAll();

        if (s_idleFrames >= LOADED_IDLE_FRAMES) {
            s_loadSeconds = ClockRealSeconds() - s_sceneStart;
            g_rndSeed.SetSeed(1);
            SetStep(STEP_WARM_UP);
        }
    }

    if (s_step == STEP_WARM_UP) {
        AsyncFileReadWaitAll();
        s_takePicture = ++s_stepFrames >= s_options.warmup;
        worldSec = FRAME_SEC;
    } else if (s_step == STEP_MEASURE) {
        worldSec = FRAME_SEC;
    }

    if (worldSec > 0.0f) {
        // 17, 17, 16 ms: 1/60 s.
        ClockAdvance(s_stepFrames % 3 ? 17 : 16);
    }

    if (s_step != STEP_DONE) {
        WorldDraw(worldSec);
    }
}

extern "C" {
void __real__Z14GxScenePresentv();

/** The linker's --wrap: every present comes here (CMakeLists.txt). */
void __wrap__Z14GxScenePresentv() {
    const bool picture = s_takePicture;

    if (picture) {
        TakePicture(s_scenes[s_scene]);
        s_takePicture = false;
    }

    const double start = ClockRealSeconds();
    __real__Z14GxScenePresentv();
    const double end = ClockRealSeconds();

    if (picture) {
        s_frames.clear();
        SetStep(STEP_MEASURE);
    } else if (s_step == STEP_MEASURE) {
        // The first few frames after the picture pay for its read back.
        if (++s_stepFrames > 10) {
            SetEvent(s_measureEvent);
            Frame frame = { end - s_lastPresentEnd, end - start, 0, 0, 0.0 };
#ifdef WOWDECOMP_DEBUG_FEATURES
            frame.draws = GxPerfCounter(GxPerf_Batches);
            frame.primitives = GxPerfCounter(GxPerf_Primitives);
            frame.gpu = GxPerfCounter(GxPerf_GpuMicroseconds) * 0.000001;
#endif
            s_frames.push_back(frame);
        }

        if (s_frames.size() >= s_options.frames) {
            ResetEvent(s_measureEvent);
            WriteResults(s_scenes[s_scene]);
            NextScene();
        }
    }

    s_lastPresentEnd = end;
}
}

// ---- Engine

static int32_t InitializeContext(const void* data, void* param) {
    StartupInitializeServices();
    SysMsgInitialize();
    WowSysMessageOutput::Initialize();
    ClientDBInitialize();
    FrameScript_Initialize(0);
    SI2::Init(0);
    CCharacterComponent::Initialize();
    CWorldParam::Initialize();
    CWorld::Initialize();
    ShadowInit();
    GxuLightInitialize();
    GxuLightSetGridSize(16.665f);
    WorldInitialize();
    // Above the interface's layer (1), which it covers, and under the console's (6).
    ScrnLayerCreate(nullptr, 1.5f, SCRN_LAYER_FULLSCREEN_VIEWPORT, nullptr, PaintScene, &s_layer);
    ClockFixRandom();
    return 1;
}

static int32_t DestroyContext(const void* data, void* param) {
    WorldShutdown();
    CCharacterComponent::Destroy();
    SI2::ShutDown(0);
    FrameScript_Destroy();
    WowSysMessageOutput::Shutdown();
    ClientDBShutdown();
    SysMsgShutdown();
    StartupDestroyServices();
    return 1;
}

/** The settings of every run: a window, no limit on the frames, the highest quality of the client's video options. */
static bool WriteConfig() {
    CreateDirectoryA("WTF", nullptr);
    FILE* file = fopen("WTF\\RenderBench.wtf", "w");

    if (!file) {
        return false;
    }

    fprintf(file, "SET gxApi \"%s\"\nSET gxResolution \"%s\"\n", s_options.api.c_str(), s_options.size.c_str());
    fputs("SET hwDetect \"0\"\nSET videoOptionsVersion \"3\"\nSET gxWindow \"1\"\nSET gxMaximize \"0\"\nSET gxVSync \"0\"\n"
          "SET gxFixLag \"0\"\nSET gxMultisample \"1\"\nSET maxFPS \"0\"\nSET maxFPSBk \"0\"\nSET Sound_EnableAllSound \"0\"\n"
          "SET farclip \"1277\"\nSET horizonFarclipScale \"4\"\nSET environmentDetail \"1.5\"\nSET groundEffectDensity \"64\"\n"
          "SET groundEffectDist \"140\"\nSET particleDensity \"1\"\nSET weatherDensity \"3\"\nSET projectedTextures \"1\"\n"
          "SET extShadowQuality \"5\"\nSET specular \"1\"\nSET textureFilteringMode \"5\"\nSET baseMip \"0\"\nSET ffxGlow \"1\"\n",
        file);

    for (const std::string& cvar : s_options.cvars) {
        const size_t equal = cvar.find('=');
        fprintf(file, "SET %s \"%s\"\n", cvar.substr(0, equal).c_str(), cvar.substr(equal + 1).c_str());
    }

    return fclose(file) == 0;
}

/**
 * Prints where a crash comes from and ends the process. The addresses are those of the executable's own image (base
 * 0x140000000), for llvm-symbolizer or addr2line.
 */
static LONG WINAPI OnCrash(EXCEPTION_POINTERS* info) {
    const HANDLE process = GetCurrentProcess();
    const DWORD64 base = reinterpret_cast<DWORD64>(GetModuleHandleA(nullptr));
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    printf("crash %08lx, address %p\n", info->ExceptionRecord->ExceptionCode,
        info->ExceptionRecord->NumberParameters > 1 ? reinterpret_cast<void*>(info->ExceptionRecord->ExceptionInformation[1]) : nullptr);

    CONTEXT context = *info->ContextRecord;
    STACKFRAME64 frame = {};
    frame.AddrPC.Offset = context.Rip;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrStack.Offset = context.Rsp;
    frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
    SymInitialize(process, nullptr, TRUE);

    for (int i = 0; i < 40 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr) && frame.AddrPC.Offset; i++) {
        const DWORD64 offset = frame.AddrPC.Offset - base;

        if (offset < headers->OptionalHeader.SizeOfImage) {
            printf("  0x%llx\n", 0x140000000ull + offset);
        } else {
            char module[MAX_PATH] = "?";
            const DWORD64 moduleBase = SymGetModuleBase64(process, frame.AddrPC.Offset);
            GetModuleFileNameA(reinterpret_cast<HMODULE>(moduleBase), module, sizeof(module));
            printf("  %s+0x%llx\n", module, frame.AddrPC.Offset - moduleBase);
        }
    }

    fflush(nullptr);
    TerminateProcess(process, EXIT_SCENE);
    return EXCEPTION_EXECUTE_HANDLER;
}

/** Prints a fatal error of the engine and ends the process, in place of its message box. */
static int32_t STORMAPI OnFatalError(uint32_t error, const char* description, const char* file, int32_t line, const char* text) {
    printf("engine error %08x: %s\n%s:%d\n%s\n", error, description ? description : "", file ? file : "", line, text ? text : "");
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), EXIT_SCENE);
    return 0;
}

/**
 * Gives the window the size asked for when the client chose one of the monitor's modes instead: the pictures of a larger
 * monitor can then be measured on any. Windows keeps a window with a frame inside the screen, one without is free.
 */
static bool SetWindowSize() {
    const HWND window = static_cast<HWND>(g_theGxDevicePtr->DeviceWindow());
    int width = 0;
    int height = 0;
    RECT client = {};

    if (sscanf(s_options.size.c_str(), "%dx%d", &width, &height) != 2 || !GetClientRect(window, &client)) {
        return false;
    }

    if (client.right == width && client.bottom == height) {
        return true;
    }

    SetWindowLongPtrA(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowPos(window, nullptr, 0, 0, width, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSENDCHANGING | SWP_FRAMECHANGED);
    return GetClientRect(window, &client) && client.right == width && client.bottom == height;
}

static int RunEngine() {
    StormInitialize();
    SetUnhandledExceptionFilter(OnCrash);
    SErrRegisterHandler(OnFatalError);
    SErrSetLogTitleString("RenderBench");
    int32_t option = 1;
    StormSetOption(10, &option, sizeof(option));
    option = 1;
    StormSetOption(11, &option, sizeof(option));

    // The settings are the run folder's: CVar::Initialize makes a WTF folder in the base path, which only then becomes
    // the game's, never written to.
    SFile::SetBasePath((s_options.run + "\\").c_str());
    ConsoleInitializeClientCommand();
    CVar::Initialize("RenderBench.wtf");
    CVar::ArchiveCodeRegisteredOnly();

    if (!StartupOpenData((s_options.data + "\\").c_str())) {
        printf("no game data in %s\\Data\n", s_options.data.c_str());
        return EXIT_START;
    }

    BaseInitializeGlobal();
    EventInitialize(1, 0);
    OsTimeStartup(static_cast<OsTimeManager::TimingMethod>(0));
    g_startup_StringsDB.Load(__FILE__, __LINE__);
    ConsoleDeviceInitialize("RenderBench", 1, 1);

    if (!g_theGxDevicePtr || _stricmp(g_gxApiNames[g_theGxDevicePtr->DeviceApi()], s_options.api.c_str())) {
        printf("the %s device does not start\n", s_options.api.c_str());
        return EXIT_START;
    }

    if (!SetWindowSize()) {
        printf("the window cannot have %s\n", s_options.size.c_str());
        return EXIT_START;
    }

    OsIMEInitialize();
    s_context = EventCreateContextEx(1, InitializeContext, DestroyContext, 0, 0);

    if (!s_context) {
        return EXIT_START;
    }

    EventDoMessageLoop();

    OsIMEDestroy();
    OsTimeShutdown();
    EventDestroy();
    ConsoleDeviceDestroy();
    CVar::Destroy();
    ConsoleCommandDestroy();
    BaseDestroyGlobal();
    StartupCloseData();
    StormDestroy();

    if (s_step != STEP_DONE && !s_exitCode) {
        printf("closed before the end\n");
        return EXIT_SCENE;
    }

    return s_exitCode;
}

// ---- Command line

static bool ParseScene(const char* line, Scene& scene) {
    char name[64];
    char map[64];
    int hours;
    int minutes;
    const int count = sscanf(line, "%63s %63s %f %f %f %f %f %d:%d", name, map, &scene.position[0], &scene.position[1], &scene.position[2], &scene.yaw, &scene.pitch, &hours, &minutes);

    if (count != 9 || strpbrk(name, "\\/:*?\"<>|,") || hours < 0 || hours > 23 || minutes < 0 || minutes > 59) {
        return false;
    }

    scene.name = name;
    scene.map = map;
    scene.timeOfDay = hours * 60 + minutes;
    return true;
}

static bool LoadScenes() {
    std::vector<std::string> lines;

    if (s_options.scenes.empty()) {
        lines.assign(std::begin(DEFAULT_SCENES), std::end(DEFAULT_SCENES));
    } else {
        FILE* file = fopen(s_options.scenes.c_str(), "r");
        char line[512];

        if (!file) {
            printf("could not read %s\n", s_options.scenes.c_str());
            return false;
        }

        while (fgets(line, sizeof(line), file)) {
            lines.push_back(line);
        }

        fclose(file);
    }

    uint32_t number = 0;

    for (std::string& line : lines) {
        line = line.substr(0, line.find('#'));

        if (line.find_first_not_of(" \t\r\n") == std::string::npos) {
            continue;
        }

        Scene scene;

        if (!ParseScene(line.c_str(), scene)) {
            printf("not a scene: %s\n", line.c_str());
            return false;
        }

        scene.number = ++number;

        if (s_options.only.empty() || std::find(s_options.only.begin(), s_options.only.end(), scene.name) != s_options.only.end()) {
            s_scenes.push_back(scene);
        }
    }

    if (s_scenes.empty()) {
        printf("no scene to draw\n");
        return false;
    }

    return true;
}

static std::string FullPath(const std::string& path) {
    char full[MAX_PATH];
    const DWORD length = GetFullPathNameA(path.c_str(), sizeof(full), full, nullptr);
    std::string result = length && length < sizeof(full) ? full : path;

    while (result.size() > 3 && (result.back() == '\\' || result.back() == '/')) {
        result.pop_back();
    }

    return result;
}

static int Usage() {
    fputs(USAGE, stdout);
    return EXIT_ARGUMENTS;
}

static int Compare(int argc, char** argv) {
    std::vector<const char*> paths;
    uint32_t threshold = 8;

    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "-threshold") && i + 1 < argc) {
            threshold = static_cast<uint32_t>(atoi(argv[++i]));
        } else {
            paths.push_back(argv[i]);
        }
    }

    if (paths.size() < 2 || paths.size() > 3) {
        return Usage();
    }

    Image a;
    Image b;

    if (!ImageReadBmp(paths[0], a) || !ImageReadBmp(paths[1], b)) {
        printf("could not read the pictures\n");
        return EXIT_ARGUMENTS;
    }

    ImageDifference result;
    Image difference;

    if (!ImageCompare(a, b, threshold, 8, result, difference)) {
        printf("the pictures have different sizes: %ux%u and %ux%u\n", a.width, a.height, b.width, b.height);
        return EXIT_ARGUMENTS;
    }

    printf("mean difference %.4f, %.4f%% of the pixels over %u, largest %u\n", result.mean, result.share * 100.0, threshold, result.largest);

    if (paths.size() == 3 && !ImageWriteBmp(paths[2], difference)) {
        printf("could not write %s\n", paths[2]);
        return EXIT_ARGUMENTS;
    }

    return EXIT_DONE;
}

static int Run(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "-compare")) {
        return Compare(argc, argv);
    }

    for (int i = 1; i < argc; i += 2) {
        const std::string option = argv[i];

        if (i + 1 >= argc) {
            return Usage();
        }

        const char* value = argv[i + 1];

        if (option == "-data") {
            s_options.data = value;
        } else if (option == "-api") {
            s_options.api = value;
        } else if (option == "-size") {
            s_options.size = value;
        } else if (option == "-run") {
            s_options.run = value;
        } else if (option == "-out") {
            s_options.out = value;
        } else if (option == "-scenes") {
            s_options.scenes = value;
        } else if (option == "-only") {
            s_options.only.push_back(value);
        } else if (option == "-frames") {
            s_options.frames = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-warmup") {
            s_options.warmup = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-limit") {
            s_options.limit = static_cast<uint32_t>(std::max(atoi(value), 1));
        } else if (option == "-cvar" && strchr(value, '=')) {
            s_options.cvars.push_back(value);
        } else {
            return Usage();
        }
    }

    if (s_options.data.empty()) {
        return Usage();
    }

    if (!LoadScenes()) {
        return EXIT_ARGUMENTS;
    }

    s_options.run = FullPath(s_options.run);
    s_options.out = s_options.out.empty() ? s_options.run : FullPath(s_options.out);
    // The engine wants the folder that holds Data.
    s_options.data = FullPath(s_options.data + "\\..");
    CreateDirectoryA(s_options.run.c_str(), nullptr);
    CreateDirectoryA(s_options.out.c_str(), nullptr);

    if (!SetCurrentDirectoryA(s_options.run.c_str()) || !WriteConfig()) {
        printf("could not write in %s\n", s_options.run.c_str());
        return EXIT_ARGUMENTS;
    }

    s_results = fopen((s_options.out + "\\results-" + s_options.api + ".csv").c_str(), "w");

    if (s_results) {
        fputs("scene,api,size,frames,average_ms,median_ms,p99_ms,main_thread_ms,present_ms,draws,primitives,load_s,gpu_ms\n", s_results);
        fflush(s_results);
    }

    s_measureEvent = CreateEventA(nullptr, TRUE, FALSE, ("RenderBench.Measure." + std::to_string(GetCurrentProcessId())).c_str());
    SetDeadline();
    CloseHandle(CreateThread(nullptr, 0, WatchDeadline, nullptr, 0, nullptr));
    const int result = RunEngine();

    if (s_results) {
        fclose(s_results);
    }

    return result;
}

// ---- Entry point, as the client's (WoW/Source/Win64/WinMain.cpp): Storm before the C runtime, the engine on a fiber
// with an 8 MB stack and the client's floating point state.

extern "C" int mainCRTStartup();

extern "C" int start() {
    StormRtlInitialize();
    return mainCRTStartup();
}

struct MainFiber {
    LPVOID caller;
    int argc;
    char** argv;
    int result;
};

static void InvalidParameterHandler(const wchar_t* expression, const wchar_t* function, const wchar_t* file, unsigned int line, uintptr_t reserved) {
}

static VOID CALLBACK RunFiber(LPVOID parameter) {
    auto* fiber = static_cast<MainFiber*>(parameter);
    _set_invalid_parameter_handler(InvalidParameterHandler);
    _clearfp();
    _control87(0x9001F & ~(_MCW_PC | _MCW_IC), _MCW_DN | _MCW_EM | _MCW_RC);
    fiber->result = Run(fiber->argc, fiber->argv);
    SwitchToFiber(fiber->caller);
}

int main() {
    MainFiber fiber = { ConvertThreadToFiber(nullptr), __argc, __argv, EXIT_START };
    LPVOID engine = fiber.caller ? CreateFiberEx(0, 0x800000, 0, RunFiber, &fiber) : nullptr;

    if (engine) {
        SwitchToFiber(engine);
    }

    fflush(nullptr);
    return fiber.result;
}
