#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "game/app/console/ConsoleDevice.h"
#include "game/app/console/ConsoleDetect.h"
#include "game/app/console/HardwareChoice.h"
#include "engine/base/CmdLine.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/Types.h"
#include "engine/graphics/device/CGxFormat.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/vulkan/Notice.h"
#include "engine/graphics/device/vulkan/ShaderSetup.h"
#include "engine/platform/Gui.h"
#include "engine/platform/Input.h"
#include "engine/platform/System.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"
#include "game/app/Hardware.h"
#include "game/ui/framework/GameUI.h"

static int32_t s_consoleGxOverrideSet[GxOverrides_Last];

DefaultSettings s_defaults;

Hardware s_hardware;

static uint32_t s_consoleGxOverrideVal[GxOverrides_Last];

char s_windowTitle[256];

static CGxDevice* s_device;

static bool s_hardwareDetected;

static bool s_hwChanged;

static bool s_hwDetect;

static int32_t s_defaultsApplied;

static int32_t s_consoleAccessEnabled;

static TSGrowableArray<CGxMonitorMode> s_gxMonitorModes;

CGxFormat s_requestedFormat;

static TSGrowableArray<void (*)(OPTION_PAGE)> s_defaultCallbacks;

CGxFormat s_desktopFormat(true, { 800, 600 }, CGxFormat::Fmt_ArgbX888, CGxFormat::Fmt_Ds24X, 60, 1, false, true, true, 0);

CGxFormat s_fallbackFormat(false, { 640, 480 }, CGxFormat::Fmt_Rgb565, CGxFormat::Fmt_Ds160, 60, 1, false, true, true, 0);

CGxFormat s_lastGoodFormat;

static const uint32_t s_formatToBpp[] = { 16, 32, 32, 32 };

int32_t ConsoleDeviceExists() {
    return s_device != nullptr;
}

BOOL IsConsoleEnabled() {
    return s_consoleAccessEnabled;
}

void ConsoleGxOverride(const char* list) {
    while (*list) {
        char key[256];
        char value[256];
        SStrTokenize(&list, key, sizeof(key), " ,", nullptr);
        SStrTokenize(&list, value, sizeof(value), " ;", nullptr);

        if (!key[0] || !value[0]) {
            continue;
        }

        uint32_t override = atol(key);
        uint32_t overrideValue = atol(value);

        if (override >= GxOverrides_Last) {
            continue;
        }

        if (override == GxOverride_PixelShader) {
            switch (overrideValue) {
                case CONSOLE_PIXEL_SHADER_PROFILE::CONSOLE_PROFILE_PS_1_1:
                case CONSOLE_PIXEL_SHADER_PROFILE::CONSOLE_PROFILE_PS_1_2:
                case CONSOLE_PIXEL_SHADER_PROFILE::CONSOLE_PROFILE_PS_1_3:
                    overrideValue = 1;
                    break;

                case CONSOLE_PIXEL_SHADER_PROFILE::CONSOLE_PROFILE_PS_1_4:
                    overrideValue = 2;
                    break;

                case CONSOLE_PIXEL_SHADER_PROFILE::CONSOLE_PROFILE_PS_2_0:
                    overrideValue = 3;
                    break;

                // The other profiles were OpenGL's: the device keeps the one it found.
                default:
                    continue;
            }
        }

        s_consoleGxOverrideSet[override] = 1;
        s_consoleGxOverrideVal[override] = overrideValue;
    }
}

Hardware* ConsoleGetHardware() {
    return s_hardwareDetected ? &s_hardware : nullptr;
}

int32_t ConsoleDeviceHardwareChanged() {
    return s_hwDetect || s_hwChanged;
}

DefaultSettings* ConsoleDeviceGetDefaultSettings() {
    return &s_defaults;
}

void ConsoleDeviceDestroy() {
    s_cvVideoOptionsVersion->Update();
    GxDevDestroy(s_device);
    s_device = nullptr;
    GxVk::CloseShaders();
    GxLogClose();
}

/**
 * Brings a format to what the screen can show. Full screen, or in a window larger than the desktop, a size the screen
 * does not have gives way to the desktop's own size and rate, and where the desktop is not known, to the largest of the
 * usual sizes below it that the screen has. A refresh rate the screen does not have at that size gives way to the
 * nearest one it has.
 */
void ValidateFormatMonitor(CGxFormat& fmt) {
    static const std::array<C2iVector, 7> s_usualSizes = { {
        { 1600, 1200 },
        { 1280, 1024 },
        { 1280, 960 },
        { 1152, 864 },
        { 1024, 768 },
        { 800, 600 },
        { 640, 480 },
    } };

    STORM_ASSERT(static_cast<uint32_t>(fmt.colorFormat) < ARRSIZE(s_formatToBpp));
    const uint32_t bpp = s_formatToBpp[fmt.colorFormat];

    const auto screenHasSize = [](const C2iVector& size) {
        for (uint32_t i = 0; i < s_gxMonitorModes.Count(); i++) {
            if (size.x == s_gxMonitorModes[i].size.x && size.y == s_gxMonitorModes[i].size.y) {
                return true;
            }
        }

        return false;
    };

    CGxMonitorMode desktop;
    desktop.size.x = 0;
    desktop.size.y = 0;
    const bool desktopKnown = GxAdapterDesktopMode(desktop);

    if (!fmt.window || !desktopKnown || desktop.size.x < fmt.size.x || desktop.size.y < fmt.size.y) {
        C2iVector size = fmt.size;
        auto usual = s_usualSizes.begin();

        if (desktopKnown && screenHasSize(desktop.size) && !screenHasSize(size)) {
            // A size kept from another screen: the usual sizes are of another shape than most screens of today.
            GxLog("ValidateFormatMonitor(): the screen has no size %d x %d, set to the desktop's %d x %d", size.x, size.y, desktop.size.x, desktop.size.y);
            size = desktop.size;
            fmt.refreshRate = desktop.refreshRate;
        }

        while (!screenHasSize(size)) {
            usual = std::find_if(usual, s_usualSizes.end(), [&size](const C2iVector& smaller) { return smaller.x < size.x && smaller.y < size.y; });

            if (usual == s_usualSizes.end()) {
                size = fmt.size;
                break;
            }

            size = *usual;
        }

        fmt.size = size;
    }

    std::vector<uint32_t> rates;

    for (uint32_t i = 0; i < s_gxMonitorModes.Count(); i++) {
        const CGxMonitorMode& mode = s_gxMonitorModes[i];

        if (fmt.size.x == mode.size.x && fmt.size.y == mode.size.y && bpp == mode.bpp) {
            rates.push_back(mode.refreshRate);
        }
    }

    if (std::find(rates.begin(), rates.end(), fmt.refreshRate) != rates.end()) {
        return;
    }

    uint32_t refreshRate = HardwareChoice::NearestRefreshRate(rates, fmt.refreshRate);

    if (!refreshRate) {
        refreshRate = 60;
        GxLog("ValidateFormatMonitor(): unable to find monitor refresh");
    }

    GxLog("ValidateFormatMonitor(): invalid refresh rate %d, set to %d", fmt.refreshRate, refreshRate);
    fmt.refreshRate = refreshRate;
}

void ConsoleDeviceDefaults(OPTION_PAGE page) {
    ConsoleDetectSetDefaults(s_defaults, s_hardware);
    s_cvFixedFunction->Set("0", true, false, false, true);

    if (page == OPTION_PAGE_0) {
        s_requestedFormat = *s_defaults.format;
        SetGxCVars(s_requestedFormat);
        CCGxRestart(nullptr, nullptr);
    }

    for (uint32_t i = 0; i < s_defaultCallbacks.Count(); i++) {
        s_defaultCallbacks[i](page);
    }
}

void AddConsoleDeviceDefaultCallback(void (*callback)(OPTION_PAGE page)) {
    s_defaultCallbacks.New(callback);

    if (s_defaultsApplied) {
        for (uint32_t page = OPTION_PAGE_0; page < NUM_OPTION_PAGES; page++) {
            callback(static_cast<OPTION_PAGE>(page));
        }
    }
}

void RemoveConsoleDeviceDefaultCallback(void (*callback)(OPTION_PAGE page)) {
    uint32_t count = s_defaultCallbacks.Count();

    for (uint32_t i = 0; i < count; i++) {
        if (s_defaultCallbacks[i] == callback) {
            s_defaultCallbacks[i] = s_defaultCallbacks[--count];
            s_defaultCallbacks.SetCount(count);
        }
    }
}

void ConsoleDeviceInitialize(const char* title, bool unused2, bool unused3) {
    GxLogOpen();

    const char* locale = CVar::Lookup("locale")->m_stringValue.m_str;

    // (port) Before the detection of the hardware, whose own message does not say what is missing, and before the search
    // for a format, which opens a window for each one it tries.
    if (!GxVk::CheckGpu(locale)) {
        GxLogClose();
        exit(0);
    }

    s_cvHwDetect = CVar::Register("hwDetect", "do hardware detection", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    ConsoleDetectDetectHardware(s_hardware, s_hwChanged);
    s_hardwareDetected = true;

    if (CmdLineGetBool(static_cast<CMDOPT>(CMD_HW_DETECT)) || s_cvHwDetect->m_intValue) {
        s_hwDetect = true;
        s_cvHwDetect->Set("0", true, false, false, true);
    } else {
        s_hwDetect = false;
    }

    s_consoleAccessEnabled = CmdLineGetBool(static_cast<CMDOPT>(CMD_CONSOLE));

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: the console is always available, without the -console argument.
    s_consoleAccessEnabled = 1;
#endif

    ConsoleDetectSetDefaultsFormat(s_defaults, s_hardware);
    RegisterGxCVars();
    ConsoleCommandRegister("gxRestart", CCGxRestart, CATEGORY_GRAPHICS, nullptr);

    GxAdapterMonitorModes(s_gxMonitorModes);
    ValidateFormatMonitor(s_fallbackFormat);

    CGxMonitorMode desktop;
    desktop.size.x = 0;
    desktop.size.y = 0;

    if (GxAdapterDesktopMode(desktop)) {
        s_desktopFormat.size.x = desktop.size.x;
        s_desktopFormat.size.y = desktop.size.y;
        s_desktopFormat.colorFormat = desktop.bpp > 16 ? CGxFormat::Fmt_ArgbX888 : CGxFormat::Fmt_Rgb565;
        s_desktopFormat.refreshRate = desktop.refreshRate;
    }

    GxLog("ConsoleDeviceInitialize(): hwDetect = %d, hwChanged = %d", s_hwDetect, s_hwChanged);

    if (CmdLineGetBool(static_cast<CMDOPT>(CMD_RES_800x600))) {
        s_requestedFormat.size.x = 800;
        s_requestedFormat.size.y = 600;
    } else if (CmdLineGetBool(static_cast<CMDOPT>(CMD_RES_1024x768))) {
        s_requestedFormat.size.x = 1024;
        s_requestedFormat.size.y = 768;
    } else if (CmdLineGetBool(static_cast<CMDOPT>(CMD_RES_1280x960))) {
        s_requestedFormat.size.x = 1280;
        s_requestedFormat.size.y = 960;
    } else if (CmdLineGetBool(static_cast<CMDOPT>(CMD_RES_1280x1024))) {
        s_requestedFormat.size.x = 1280;
        s_requestedFormat.size.y = 1024;
    } else if (CmdLineGetBool(static_cast<CMDOPT>(CMD_RES_1600x1200))) {
        s_requestedFormat.size.x = 1600;
        s_requestedFormat.size.y = 1200;
    }

    if (s_cvFixedFunction->m_intValue) {
        s_requestedFormat.fixedFunction[4] = 0;
        s_requestedFormat.fixedFunction[0] = 0;
    }

    if (s_hwDetect || s_hwChanged) {
        ConsoleDetectSetDefaults(s_defaults, s_hardware);
        s_cvFixedFunction->Set("0", true, false, false, true);
        s_requestedFormat = *s_defaults.format;
        s_requestedFormat.window = s_cvGxWindow->m_intValue != 0;
        s_requestedFormat.maximize = s_cvGxMaximize->m_intValue != 0;
        SetGxCVars(s_requestedFormat);
    }

    s_requestedFormat.fixLag = s_cvGxFixLag->m_intValue != 0;

    bool window = s_cvGxWindow->m_intValue != 0;

    if (CmdLineGetBool(CMD_FULL_SCREEN)) {
        window = false;
    } else if (CmdLineGetBool(static_cast<CMDOPT>(CMD_WINDOWED))) {
        window = true;
    }

    s_requestedFormat.window = window;
    s_desktopFormat.window = window;

    std::unique_ptr<ProgressWindow> shaderWindow = GxVk::PrepareShaders(locale);

    bool desktopTried = false;
    CGxFormat format = s_requestedFormat;
    ValidateFormatMonitor(format);

    for (s_device = CreateGxDevice(OsWindowProc, format); !s_device; s_device = CreateGxDevice(OsWindowProc, format)) {
        if (format.multisampleCount > 1) {
            if (format.multisampleCount >= 2 && format.multisampleCount <= 3) {
                format.multisampleCount = 1;
            } else {
                format.multisampleCount -= 2;
            }
        } else if (format.colorFormat > CGxFormat::Fmt_Rgb565) {
            if (format.depthFormat <= CGxFormat::Fmt_Ds160) {
                format.depthFormat = format.colorFormat == CGxFormat::Fmt_ArgbX888 ? CGxFormat::Fmt_Ds160 : CGxFormat::Fmt_Ds320;
                format.colorFormat = static_cast<CGxFormat::Format>(format.colorFormat - 1);
            } else {
                format.depthFormat = static_cast<CGxFormat::Format>(format.depthFormat - 1);
            }
        } else {
            if (desktopTried) {
                GxLog("ConsoleDeviceInitialize(): no output device available!");

                Startup_StringsRec* titleRec = g_startup_StringsDB.GetRecord(MSG_TITLE_WOW);
                const char* caption = titleRec ? titleRec->m_message : "World of Warcraft";
                Startup_StringsRec* rec = g_startup_StringsDB.GetRecord(MSG_GX_INIT_FAILED);
                const char* message = rec ? rec->m_message : "World of Warcraft was unable to start up 3D acceleration.";

                OsGuiMessageBox(nullptr, OSGUI_MESSAGE_STYLE_OK, message, caption);
                GxLogClose();
                exit(0);
            }

            format = s_desktopFormat;
            desktopTried = true;
        }

        ValidateFormatMonitor(format);
    }

    if (shaderWindow) {
        const HWND gameWindow = static_cast<HWND>(g_theGxDevicePtr->DeviceWindow());

        // While the other one still holds the front for this process: once it is closed the system may refuse.
        if (gameWindow && IsWindowVisible(gameWindow) && !IsIconic(gameWindow)) {
            SetForegroundWindow(gameWindow);
        }

        shaderWindow.reset();
    }

    s_requestedFormat = format;
    s_lastGoodFormat = format;
    SetGxCVars(s_requestedFormat);

    if (g_theGxDevicePtr->Caps().m_numTmus < 2) {
        GxDevDestroy(s_device);
        GxLog("ConsoleDeviceInitialize(): output device does not have dual TMUs!");
    } else if (!g_theGxDevicePtr->Caps().m_numStreams) {
        GxDevDestroy(s_device);
        GxLog("ConsoleDeviceInitialize(): output device has 0 streams");
    } else {
        // (port) The overrides of VideoHardware.dbc are not read: the ones for Direct3D only lower the pixel shaders of old
        // cards.
        ConsoleGxOverride(CmdLineGetString(static_cast<CMDOPT>(CMD_GX_OVERRIDE)));

        for (uint32_t i = 0; i < GxOverrides_Last; i++) {
            if (s_consoleGxOverrideSet[i]) {
                g_theGxDevicePtr->DeviceOverride(static_cast<EGxOverride>(i), s_consoleGxOverrideVal[i]);
            }
        }

        OsGuiSetGxWindow(g_theGxDevicePtr->DeviceWindow());
        SStrCopy(s_windowTitle, title ? title : "", sizeof(s_windowTitle));

        void* window = g_theGxDevicePtr->DeviceWindow();

        if (window) {
            OsGuiSetWindowTitle(window, s_windowTitle);
        }

        if (s_hwDetect || s_hwChanged) {
            s_defaults.unk_0019 = g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel] != GxShPS_none;
        }

        char version[32];
        SStrPrintf(version, sizeof(version), "%d", 3);
        s_cvVideoOptionsVersion->Set(version, true, false, false, true);

        RegisterStereoCVars();
        OsSetSleepInBackground(1);
        OsSetBackgroundSleepMs(250);

        return;
    }

    Startup_StringsRec* titleRec = g_startup_StringsDB.GetRecord(MSG_TITLE_WOW);
    const char* caption = titleRec ? titleRec->m_message : "World of Warcraft";
    Startup_StringsRec* rec = g_startup_StringsDB.GetRecord(MSG_HW_UNSUPPORTED);
    const char* message = rec ? rec->m_message : "Your 3D accelerator card is not supported by World of Warcraft. Please install a 3D accelerator card with dual-TMU support.";

    OsGuiMessageBox(nullptr, OSGUI_MESSAGE_STYLE_OK, message, caption);
    GxLogClose();
    exit(0);
}

static CVar* s_cvGxStereoEnabled;

static CVar* s_cvGxRefresh;

CVar* s_cvGxMaximize;

static CVar* s_cvGxMultisample;

static CVar* s_cvGxCursor;

static CVar* s_cvGxStereoSeparation;

static CVar* s_cvGxMultisampleQuality;

static CVar* s_cvGxResolution;

CVar* s_cvHwDetect;

static CVar* s_cvGxOverride;

CVar* s_cvGxFixLag;

static CVar* s_cvMaxFPS;

static CVar* s_cvGxVSync;

CVar* s_cvVideoOptionsVersion;

static CVar* s_cvGxStereoConvergence;

static CVar* s_cvMaxFPSBk;

static CVar* s_cvGxTripleBuffer;

static CVar* s_cvGxDepthBits;

static CVar* s_cvGxColorBits;

static CVar* s_cvGxAspect;

CVar* s_cvFixedFunction;

static CVar* s_cvWidescreen;

CVar* s_cvGxWindow;

static CVar* s_cvWindowResizeLock;

static bool CVGxColorBitsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    switch (SStrToInt(value)) {
        case 16:
            s_requestedFormat.colorFormat = CGxFormat::Fmt_Rgb565;
            ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
            return true;

        case 24:
            s_requestedFormat.colorFormat = CGxFormat::Fmt_ArgbX888;
            ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
            return true;

        case 30:
            s_requestedFormat.colorFormat = CGxFormat::Fmt_Argb2101010;
            ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
            return true;

        default:
            ConsoleWrite("Color bits must be 16, 24, or 30", DEFAULT_COLOR);
            return false;
    }
}

static bool CVGxDepthBitsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    switch (SStrToInt(value)) {
        case 16:
            s_requestedFormat.depthFormat = CGxFormat::Fmt_Ds160;
            ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
            return true;

        case 24:
            s_requestedFormat.depthFormat = CGxFormat::Fmt_Ds24X;
            ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
            return true;

        case 32:
            s_requestedFormat.depthFormat = CGxFormat::Fmt_Ds320;
            ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
            return true;

        default:
            ConsoleWrite("Depth bits must be 16, 24, or 32", DEFAULT_COLOR);
            return false;
    }
}

static bool CVGxTripleBufferCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t tripleBuffer = SStrToInt(value);

    if (tripleBuffer >= 2) {
        ConsoleWrite("TripleBuffer must be 0 or 1", DEFAULT_COLOR);
        return false;
    }

    s_requestedFormat.backBufferCount = (tripleBuffer != 0) + 1;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);

    return true;
}

static const char GX_API_NAME[] = "Vulkan";

// (port) There is one API: any other value is refused, also the one an older Config.wtf holds when the setting is registered.
static bool CVGxApiCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    return !SStrCmpI(value, GX_API_NAME, STORM_MAX_STR);
}

static bool CVGxVSyncCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    s_requestedFormat.vsync = SStrToInt(value);
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
    return true;
}

static bool CVGxWindowCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    s_requestedFormat.window = SStrToInt(value) != 0;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
    return true;
}

static bool CVGxAspectCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    s_requestedFormat.aspect = SStrToInt(value) != 0;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
    return true;
}

static bool CVGxMaximizeCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    s_requestedFormat.maximize = SStrToInt(value) != 0;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
    return true;
}

static bool CVGxCursorCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    s_requestedFormat.hwCursor = SStrToInt(value) != 0;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
    return true;
}

static bool CVGxMultisampleCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t multisample = SStrToInt(value);

    if (multisample <= 1) {
        multisample = 1;
    } else if (multisample >= 16) {
        multisample = 16;
    }

    s_requestedFormat.multisampleCount = multisample;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);

    return true;
}

static bool CVGxMultisampleQualityCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float quality = SStrToFloat(value);

    if (quality < 0.0f) {
        quality = 0.0f;
    } else if (quality >= 1.0f) {
        quality = 1.0f;
    }

    s_requestedFormat.multisampleQuality = quality;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);

    return true;
}

static bool CVGxFixLagCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    s_requestedFormat.fixLag = SStrToInt(value) != 0;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
    return true;
}

static bool CVGxOverrideCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    ConsoleGxOverride(value);
    return true;
}

static bool CVGxMaxFPSCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t maxFPS = SStrToInt(value);

    if (maxFPS >= 1 && maxFPS <= 7) {
        maxFPS = 8;
    }

    GxSetMaxFPS(maxFPS);

    return true;
}

static bool CVGxMaxFPSBkCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t maxFPSBk = SStrToInt(value);

    if (maxFPSBk >= 1 && maxFPSBk <= 7) {
        maxFPSBk = 8;
    }

    GxSetMaxFPSBk(maxFPSBk);

    return true;
}

static bool CVGxWindowResizeLockCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    OsInputSetWindowResizeLock(SStrToInt(value));
    return true;
}

bool UpdateGxCVars() {
    s_cvGxColorBits->Update();
    s_cvGxDepthBits->Update();
    s_cvGxWindow->Update();
    s_cvGxResolution->Update();
    s_cvGxRefresh->Update();
    s_cvGxTripleBuffer->Update();
    s_cvGxVSync->Update();
    s_cvGxAspect->Update();
    s_cvGxMaximize->Update();
    s_cvGxCursor->Update();
    s_cvGxMultisample->Update();
    s_cvGxMultisampleQuality->Update();
    return s_cvGxFixLag->Update();
}

bool SetGxCVars(const CGxFormat& format) {
    char value[1024];

    s_cvGxColorBits->Set(s_formatToInt[format.colorFormat], true, false, false, true);
    s_cvGxDepthBits->Set(s_formatToInt[format.depthFormat], true, false, false, true);

    SStrPrintf(value, sizeof(value), "%d", format.window);
    s_cvGxWindow->Set(value, true, false, false, true);

    SStrPrintf(value, sizeof(value), "%dx%d", format.size.x, format.size.y);
    s_cvGxResolution->Set(value, true, false, false, true);

    SStrPrintf(value, sizeof(value), "%d", format.refreshRate);
    s_cvGxRefresh->Set(value, true, false, false, true);

    s_cvGxTripleBuffer->Set(format.backBufferCount > 1 ? "1" : "0", true, false, false, true);

    SStrPrintf(value, sizeof(value), "%d", format.vsync);
    s_cvGxVSync->Set(value, true, false, false, true);

    SStrPrintf(value, sizeof(value), "%d", format.aspect);
    s_cvGxAspect->Set(value, true, false, false, true);

    SStrPrintf(value, sizeof(value), "%d", format.maximize);
    s_cvGxMaximize->Set(value, true, false, false, true);

    SStrPrintf(value, sizeof(value), "%d", format.hwCursor);
    s_cvGxCursor->Set(value, true, false, false, true);

    SStrPrintf(value, sizeof(value), "%d", format.multisampleCount);
    s_cvGxMultisample->Set(value, true, false, false, true);

    SStrPrintf(value, sizeof(value), "%f", format.multisampleQuality);
    s_cvGxMultisampleQuality->Set(value, true, false, false, true);

    SStrPrintf(value, sizeof(value), "%d", format.fixLag);
    s_cvGxFixLag->Set(value, true, false, false, true);

    return UpdateGxCVars();
}

static bool CVGxResolutionCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t width = -1;
    int32_t height = -1;
    char separator;
    sscanf(value, "%d%c%d", &width, &separator, &height);

    if (s_requestedFormat.window) {
        s_requestedFormat.size.x = width;
        s_requestedFormat.size.y = height;
        ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);
        return true;
    }

    TSGrowableArray<C2iVector> resolutions;
    C2iVector resolution;

    if (s_cvWidescreen->m_intValue) {
        TSGrowableArray<CGxMonitorMode> modes;
        GxAdapterMonitorModes(modes);

        C2iVector last = { 0, 0 };

        for (uint32_t i = 0; i < modes.Count(); i++) {
            const C2iVector& size = modes[i].size;

            if (static_cast<float>(size.x) / size.y >= 1.248f && size.x >= 640 && size.y >= 480 && (size.x != last.x || size.y != last.y)) {
                last = size;
                resolutions.New(last);
            }
        }
    }

    if (!resolutions.Count()) {
        resolution.x = 640;
        resolution.y = 480;
        resolutions.New(resolution);
        resolution.x = 800;
        resolution.y = 600;
        resolutions.New(resolution);
        resolution.x = 1024;
        resolution.y = 768;
        resolutions.New(resolution);
        resolution.x = 1152;
        resolution.y = 864;
        resolutions.New(resolution);
        resolution.x = 1280;
        resolution.y = 960;
        resolutions.New(resolution);
        resolution.x = 1280;
        resolution.y = 1024;
        resolutions.New(resolution);
        resolution.x = 1600;
        resolution.y = 1200;
        resolutions.New(resolution);
    }

    uint32_t i;

    for (i = 0; i < resolutions.Count(); i++) {
        if (width == resolutions[i].x && height == resolutions[i].y) {
            break;
        }
    }

    if (i == resolutions.Count()) {
        char message[256] = "invalid resolution, must be one of ";

        for (uint32_t j = 0; j < resolutions.Count(); j++) {
            if (j) {
                strcat(message, ", ");
            }

            if (SStrLen(message) > 100) {
                ConsoleWrite(message, DEFAULT_COLOR);
                message[0] = '\0';
            }

            char entry[16];
            SStrPrintf(entry, 32, "%dx%d", resolutions[j].x, resolutions[j].y);
            strcat(message, entry);
        }

        ConsoleWrite(message, DEFAULT_COLOR);

        return false;
    }

    s_requestedFormat.size.x = width;
    s_requestedFormat.size.y = height;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);

    return true;
}

static bool CVGxRefreshCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t refreshRate = SStrToUnsigned(value);

    TSGrowableArray<CGxMonitorMode> modes;
    GxAdapterMonitorModes(modes);

    uint32_t i;

    for (i = 0; i < modes.Count(); i++) {
        if (refreshRate == modes[i].refreshRate) {
            break;
        }
    }

    if (i == modes.Count()) {
        ConsoleWrite("Unsupported refresh rate", DEFAULT_COLOR);
        return false;
    }

    s_requestedFormat.refreshRate = refreshRate;
    ConsoleWrite("set pending gxRestart", DEFAULT_COLOR);

    return true;
}

static bool CVVideoOptionsVersionCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    return true;
}

// (port) No device has stereoscopic rendering any more: the settings stay for the options panel of the interface, which
// reads them when it loads.
void RegisterStereoCVars() {
    s_cvGxStereoConvergence = CVar::Register("gxStereoConvergence", "Set stereoscopic rendering convergence depth", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvGxStereoSeparation = CVar::Register("gxStereoSeparation", "Set stereoscopic rendering separation percentage", CVAR_FLAGS::CVAR_ARCHIVE, "25", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

void RegisterGxCVars() {
    const CGxFormat& format = *s_defaults.format;
    bool window = s_locale == LOCALE_zh_CN;
    char value[260];

    s_cvWidescreen = CVar::Register("widescreen", "Allow widescreen support", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvGxWindow = CVar::Register("gxWindow", "toggle fullscreen/window", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, window ? "1" : "0", CVGxWindowCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvGxMaximize = CVar::Register("gxMaximize", "maximize game window", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, window ? "1" : "0", CVGxMaximizeCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    SStrPrintf(value, sizeof(value), "%s", s_formatToInt[format.colorFormat]);
    s_cvGxColorBits = CVar::Register("gxColorBits", "color bits", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, value, CVGxColorBitsCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    SStrPrintf(value, sizeof(value), "%s", s_formatToInt[format.depthFormat]);
    s_cvGxDepthBits = CVar::Register("gxDepthBits", "depth bits", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, value, CVGxDepthBitsCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    SStrPrintf(value, sizeof(value), "%dx%d", format.size.x, format.size.y);
    s_cvGxResolution = CVar::Register("gxResolution", "resolution", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, value, CVGxResolutionCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    // The rate of the first format, the desktop's: a rate no screen is asked about would fall on any nearby one.
    SStrPrintf(value, sizeof(value), "%u", format.refreshRate);
    s_cvGxRefresh = CVar::Register("gxRefresh", "refresh rate", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, value, CVGxRefreshCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvGxTripleBuffer = CVar::Register("gxTripleBuffer", "triple buffer", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, "0", CVGxTripleBufferCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CVar::Register("gxApi", "graphics api", CVAR_FLAGS::CVAR_NONE, GX_API_NAME, CVGxApiCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvGxVSync = CVar::Register("gxVSync", "vsync on or off (above 1 is on, at every refresh)", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, "1", CVGxVSyncCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvGxAspect = CVar::Register("gxAspect", "constrain window aspect", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, "1", CVGxAspectCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvGxCursor = CVar::Register("gxCursor", "toggle hardware cursor", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, "1", CVGxCursorCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    STORM_ASSERT(s_hardware.videoHw);
    SStrPrintf(value, sizeof(value), "%d", s_hardware.videoHw->m_multisample);
    s_cvGxMultisample = CVar::Register("gxMultisample", "multisample", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, value, CVGxMultisampleCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    s_cvGxMultisampleQuality = CVar::Register("gxMultisampleQuality", "multisample quality", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, "0.0", CVGxMultisampleQualityCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    SStrPrintf(value, sizeof(value), "%d", s_hardware.videoHw->m_fixLag);
    s_cvGxFixLag = CVar::Register("gxFixLag", "prevent cursor lag", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, value, CVGxFixLagCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    s_cvGxStereoEnabled = CVar::Register("gxStereoEnabled", "Enable stereoscopic rendering", CVAR_FLAGS::CVAR_ARCHIVE, "0", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvGxOverride = CVar::Register("gxOverride", "gx overrides", CVAR_FLAGS::CVAR_ARCHIVE, "", CVGxOverrideCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvMaxFPS = CVar::Register("maxFPS", "Set FPS limit", CVAR_FLAGS::CVAR_ARCHIVE, "200", CVGxMaxFPSCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvMaxFPSBk = CVar::Register("maxFPSBk", "Set background FPS limit", CVAR_FLAGS::CVAR_ARCHIVE, "30", CVGxMaxFPSBkCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvVideoOptionsVersion = CVar::Register("videoOptionsVersion", "Video options version", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, "0", CVVideoOptionsVersionCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvWindowResizeLock = CVar::Register("windowResizeLock", "prevent resizing in windowed mode", CVAR_FLAGS::CVAR_ARCHIVE, "0", CVGxWindowResizeLockCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvFixedFunction = CVar::Register("fixedFunction", "Force fixed function rendering", CVAR_FLAGS::CVAR_ARCHIVE_LATCH, "0", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

int32_t CCGxRestart(const char* command, const char* arguments) {
    OnGxRestartClearWorld();
    ValidateFormatMonitor(s_requestedFormat);

    if (g_theGxDevicePtr->DeviceSetFormat(s_requestedFormat)) {
        s_lastGoodFormat = s_requestedFormat;
        UpdateGxCVars();
    } else {
        ConsoleWrite("unable to set requested display mode", DEFAULT_COLOR);
        s_requestedFormat = s_lastGoodFormat;

        if (!g_theGxDevicePtr->DeviceSetFormat(s_requestedFormat)) {
            ConsoleWrite("unable to set last good mode", DEFAULT_COLOR);
            s_requestedFormat = s_desktopFormat;

            if (!g_theGxDevicePtr->DeviceSetFormat(s_requestedFormat)) {
                ConsoleWrite("unable to set default format", DEFAULT_COLOR);
                s_requestedFormat = s_fallbackFormat;

                if (!g_theGxDevicePtr->DeviceSetFormat(s_requestedFormat)) {
                    goto done;
                }
            }

            s_lastGoodFormat = s_requestedFormat;
        }

        SetGxCVars(s_requestedFormat);
    }

done:
    OsGuiSetGxWindow(g_theGxDevicePtr->DeviceWindow());
    OsGuiSetWindowTitle(g_theGxDevicePtr->DeviceWindow(), s_windowTitle);
    TextureNotifyGxRestart();

    return 1;
}
