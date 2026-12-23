#include <cstdint>
#include <cstring>
#include <windows.h>
#include "Engine/Source/Gx/CGxDeviceVulkan/CGxDeviceVulkan.h"
#include "Engine/Source/Os/Error.h"
#include "GameVersion.h"

static const char* const s_windowClassName = "GxWindowClassVulkan";

struct CGxDeviceVulkan::WindowState {
    HCURSOR cursor = nullptr;
    /// The image and the hotspot the cursor was made from.
    uint32_t cursorImage[32 * 32] = {};
    uint32_t cursorHotspotX = 0;
    uint32_t cursorHotspotY = 0;
    bool cursorDirty = true;
    /// The monitor is in the format's display mode, not in the desktop's.
    bool displayChanged = false;
    bool gammaChanged = false;
    /// The device is moving the window or changing the display itself: the messages this sends start nothing more.
    bool changing = false;
    /// The format the window was last placed for, as it was asked and as it was placed.
    CGxFormat requested;
    CGxFormat placed;
};

namespace {

/**
 * Marks the window as being changed by the device for the length of a scope.
 */
class ScopedChange {
    public:
    explicit ScopedChange(bool& changing) : m_changing(changing), m_before(changing) { changing = true; }
    ~ScopedChange() { this->m_changing = this->m_before; }
    ScopedChange(const ScopedChange&) = delete;
    ScopedChange& operator=(const ScopedChange&) = delete;

    private:
    bool& m_changing;
    bool m_before;
};

struct Placement {
    DWORD style;
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
};

/// The primary monitor, the one the display modes are listed for.
RECT MonitorRect() {
    MONITORINFO info;
    info.cbSize = sizeof(info);

    if (GetMonitorInfoA(MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &info)) {
        return info.rcMonitor;
    }

    return { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
}

/**
 * Chooses the style and the place of a window for a format, and writes the size and the position it gets to the format.
 */
Placement PlaceWindow(CGxFormat& format) {
    Placement placement;

    if (!format.window) {
        RECT monitor = MonitorRect();
        CGxDevice::s_clientAdjust.x = 0;
        CGxDevice::s_clientAdjust.y = 0;
        placement.style = WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_SYSMENU;
        placement.x = monitor.left;
        placement.y = monitor.top;
        placement.width = monitor.right - monitor.left;
        placement.height = monitor.bottom - monitor.top;

        return placement;
    }

    if (format.maximize == CGxFormat::Maximize_Screen) {
        placement.style = WS_POPUP | WS_VISIBLE;
    } else if (format.maximize == CGxFormat::Maximize_Unknown_2) {
        placement.style = WS_POPUP;
    } else {
        placement.style = WS_OVERLAPPEDWINDOW | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
    }

    float aspectRatio = 0.0f;

    if (format.aspect && format.size.x && format.size.y) {
        aspectRatio = static_cast<float>(format.size.x) / format.size.y;
    }

    RECT clientRect = { 0, 0, format.size.x, format.size.y };
    AdjustWindowRectEx(&clientRect, placement.style, FALSE, 0);
    CGxDevice::s_clientAdjust.x = clientRect.right - format.size.x - clientRect.left;
    CGxDevice::s_clientAdjust.y = clientRect.bottom - format.size.y - clientRect.top;

    if (format.maximize == CGxFormat::Maximize_Screen) {
        format.pos.x = 0;
        format.pos.y = 0;
        format.size.x = GetSystemMetrics(SM_CXSCREEN);
        format.size.y = GetSystemMetrics(SM_CYSCREEN);
    } else {
        RECT windowRect = { 0, 0, format.size.x, format.size.y };

        if (CGxDevice::AdjustWindowRectToWorkArea(aspectRatio, &CGxDevice::s_clientAdjust, &windowRect)) {
            format.pos.x = windowRect.left;
            format.pos.y = windowRect.top;
            format.size.x = windowRect.right - windowRect.left;
            format.size.y = windowRect.bottom - windowRect.top;
        } else {
            format.pos.x = 0;
            format.pos.y = 0;
        }
    }

    placement.x = format.pos.x;
    placement.y = format.pos.y;
    placement.width = format.size.x ? format.size.x : CW_USEDEFAULT;
    placement.height = format.size.y ? format.size.y : CW_USEDEFAULT;

    if (format.maximize != CGxFormat::Maximize_Screen && format.size.x && format.size.y) {
        placement.width += CGxDevice::s_clientAdjust.x;
        placement.height += CGxDevice::s_clientAdjust.y;
    }

    return placement;
}

bool SamePlace(const CGxFormat& a, const CGxFormat& b) {
    return a.window == b.window && a.maximize == b.maximize && a.aspect == b.aspect && a.size.x == b.size.x && a.size.y == b.size.y;
}

/**
 * Makes a Win32 cursor from a 32x32 ARGB image, rows from the top.
 */
HCURSOR CreateArgbCursor(const uint32_t* image, uint32_t hotspotX, uint32_t hotspotY) {
    BITMAPV5HEADER header = {};
    header.bV5Size = sizeof(header);
    header.bV5Width = 32;
    header.bV5Height = -32;
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = BI_BITFIELDS;
    header.bV5RedMask = 0x00FF0000;
    header.bV5GreenMask = 0x0000FF00;
    header.bV5BlueMask = 0x000000FF;
    header.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC dc = GetDC(nullptr);
    HBITMAP color = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO*>(&header), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, dc);

    if (!color) {
        return nullptr;
    }

    // Windows falls back to the mask when no pixel has any alpha: a transparent pixel is one the mask keeps, and black.
    uint8_t maskBits[32 * 4] = {};
    uint32_t* texels = static_cast<uint32_t*>(bits);

    for (uint32_t i = 0; i < 32 * 32; i++) {
        if (image[i] & 0xFF000000) {
            texels[i] = image[i];
        } else {
            texels[i] = 0;
            maskBits[i / 8] |= 0x80 >> (i % 8);
        }
    }

    HBITMAP mask = CreateBitmap(32, 32, 1, 1, maskBits);
    ICONINFO info = { FALSE, hotspotX, hotspotY, mask, color };
    HCURSOR cursor = mask ? CreateIconIndirect(&info) : nullptr;
    DeleteObject(color);

    if (mask) {
        DeleteObject(mask);
    }

    return cursor;
}

} // namespace

void* CGxDeviceVulkan::DeviceWindow() {
    return this->m_hwnd;
}

int32_t CGxDeviceVulkan::ICreateWindow(CGxFormat& format) {
    HINSTANCE instance = GetModuleHandleA(nullptr);

    if (!this->m_windowState) {
        this->m_windowState = new WindowState();
    }

    // A window the caller made keeps its own window procedure: the device only draws in it.
    if (!this->m_ownhwnd) {
        RECT client = {};
        GetClientRect(this->m_hwnd, &client);

        CRect rect;
        rect.minY = 0.0f;
        rect.minX = 0.0f;
        rect.maxY = static_cast<float>(client.bottom);
        rect.maxX = static_cast<float>(client.right);
        this->DeviceSetDefWindow(rect);
        this->m_windowVisible = 1;

        return this->m_hwnd != nullptr;
    }

    if (!this->m_hwndClass) {
        WNDCLASSEXA windowClass = {};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.style = CS_OWNDC;
        windowClass.lpfnWndProc = CGxDeviceVulkan::WindowProc;
        windowClass.hInstance = instance;
        windowClass.lpszClassName = s_windowClassName;
        windowClass.hIcon = static_cast<HICON>(LoadImageA(instance, "BlizzardIcon.ico", IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
        windowClass.hCursor = LoadCursorA(instance, "BlizzardCursor.cur");

        if (!windowClass.hCursor) {
            windowClass.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        }

        this->m_hwndClass = RegisterClassExA(&windowClass);

        if (!this->m_hwndClass) {
            char* error = OsGetLastErrorStr();
            CGxDevice::Log("CGxDeviceVulkan::ICreateWindow(): RegisterClassExA() failed: %s", error);
            OsFreeLastErrorStr(error);
            return 0;
        }
    }

    this->m_windowState->requested = format;

#ifdef WOWDECOMP_TOOL_FEATURES
    if (CGxDevice::s_hostWindow) {
        this->m_hwnd = CGxDevice::CreateHostedWindow(s_windowClassName, format, this);
        this->m_windowState->placed = format;
        return this->m_hwnd != nullptr;
    }
#endif

    // Full screen starts at the desktop's display mode: IEnterFullScreen changes it once the Vulkan device is up, so that
    // nothing that fails before leaves the display changed.
    Placement placement = PlaceWindow(format);
    this->m_windowState->placed = format;
    this->m_hwnd = CreateWindowExA(WS_EX_APPWINDOW, s_windowClassName, CLIENT_NAME, placement.style, placement.x, placement.y, placement.width, placement.height, nullptr, nullptr, instance, this);

    if (this->m_hwnd && format.maximize != CGxFormat::Maximize_Unknown_2) {
        ShowWindow(this->m_hwnd, SW_SHOWNORMAL);
    }

    return this->m_hwnd != nullptr;
}

void CGxDeviceVulkan::IUpdateWindow(CGxFormat& format) {
    if (!this->m_ownhwnd || !this->m_hwnd) {
        return;
    }

    WindowState& state = *this->m_windowState;

#ifdef WOWDECOMP_TOOL_FEATURES
    // The host decides the size of its child.
    if (GetWindowLongPtrA(this->m_hwnd, GWL_STYLE) & WS_CHILD) {
        format.window = state.placed.window;
        format.maximize = state.placed.maximize;
        format.pos = state.placed.pos;
        format.size.x = static_cast<int32_t>(this->DeviceDefWindow().maxX);
        format.size.y = static_cast<int32_t>(this->DeviceDefWindow().maxY);
        return;
    }
#endif

    if (SamePlace(format, state.requested)) {
        format.pos = state.placed.pos;
        format.size = state.placed.size;
    } else {
        // A window is measured against the desktop, not against the display mode of the game.
        if (format.window) {
            this->ILeaveFullScreen(false);
        }

        ScopedChange change(state.changing);
        state.requested = format;
        Placement placement = PlaceWindow(format);
        state.placed = format;

        if (IsIconic(this->m_hwnd) || IsZoomed(this->m_hwnd)) {
            ShowWindow(this->m_hwnd, SW_SHOWNORMAL);
        }

        bool hidden = format.maximize == CGxFormat::Maximize_Unknown_2;
        UINT flags = SWP_FRAMECHANGED | (hidden ? SWP_HIDEWINDOW : SWP_SHOWWINDOW);

        if (placement.width == CW_USEDEFAULT || placement.height == CW_USEDEFAULT) {
            flags |= SWP_NOSIZE | SWP_NOMOVE;
        }

        SetWindowLongPtrA(this->m_hwnd, GWL_STYLE, placement.style | (hidden ? 0 : WS_VISIBLE));
        SetWindowPos(this->m_hwnd, HWND_TOP, placement.x, placement.y, placement.width, placement.height, flags);
    }

    this->IEnterFullScreen();
}

void CGxDeviceVulkan::IDestroyWindow() {
    if (this->m_windowState) {
        this->ILeaveFullScreen(false);
    }

    if (this->m_hwnd && this->m_ownhwnd) {
        DestroyWindow(this->m_hwnd);
    }

    this->m_hwnd = nullptr;

    if (this->m_hwndClass) {
        UnregisterClassA(MAKEINTATOM(this->m_hwndClass), GetModuleHandleA(nullptr));
        this->m_hwndClass = 0;
    }

    if (this->m_windowState) {
        if (this->m_windowState->cursor) {
            DestroyCursor(this->m_windowState->cursor);
        }

        delete this->m_windowState;
        this->m_windowState = nullptr;
    }
}

void CGxDeviceVulkan::IEnterFullScreen() {
    if (this->m_format.window || !this->m_ownhwnd || !this->m_hwnd || this->m_windowState->changing) {
        return;
    }

    WindowState& state = *this->m_windowState;
    ScopedChange change(state.changing);

    DEVMODEA desktop = {};
    desktop.dmSize = sizeof(desktop);
    DEVMODEA current = {};
    current.dmSize = sizeof(current);

    if (EnumDisplaySettingsA(nullptr, ENUM_REGISTRY_SETTINGS, &desktop) && EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &current)) {
        DEVMODEA mode = {};
        mode.dmSize = sizeof(mode);
        mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
        mode.dmPelsWidth = this->m_format.size.x > 0 ? this->m_format.size.x : desktop.dmPelsWidth;
        mode.dmPelsHeight = this->m_format.size.y > 0 ? this->m_format.size.y : desktop.dmPelsHeight;
        mode.dmDisplayFrequency = this->m_format.refreshRate ? this->m_format.refreshRate : desktop.dmDisplayFrequency;

        const auto same = [&mode](const DEVMODEA& other) {
            return mode.dmPelsWidth == other.dmPelsWidth && mode.dmPelsHeight == other.dmPelsHeight && mode.dmDisplayFrequency == other.dmDisplayFrequency;
        };

        if (same(desktop)) {
            if (state.displayChanged) {
                ChangeDisplaySettingsExA(nullptr, nullptr, nullptr, 0, nullptr);
                state.displayChanged = false;
            }
        } else if (!same(current)) {
            LONG result = ChangeDisplaySettingsExA(nullptr, &mode, nullptr, CDS_FULLSCREEN, nullptr);

            if (result != DISP_CHANGE_SUCCESSFUL) {
                mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
                result = ChangeDisplaySettingsExA(nullptr, &mode, nullptr, CDS_FULLSCREEN, nullptr);
            }

            if (result == DISP_CHANGE_SUCCESSFUL) {
                state.displayChanged = true;
            } else {
                CGxDevice::Log("CGxDeviceVulkan::IEnterFullScreen(): display mode %d x %d @ %d refused (%d), the desktop's is kept", mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency, result);
            }
        }
    }

    RECT monitor = MonitorRect();
    RECT window;

    if (!GetWindowRect(this->m_hwnd, &window) || !EqualRect(&monitor, &window)) {
        SetWindowPos(this->m_hwnd, nullptr, monitor.left, monitor.top, monitor.right - monitor.left, monitor.bottom - monitor.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void CGxDeviceVulkan::ILeaveFullScreen(bool minimize) {
    WindowState& state = *this->m_windowState;
    this->IApplyGamma(false);

    // A game window never clips the pointer: only full screen did.
    ClipCursor(nullptr);

    if (!state.displayChanged) {
        return;
    }

    ScopedChange change(state.changing);
    state.displayChanged = false;
    ChangeDisplaySettingsExA(nullptr, nullptr, nullptr, 0, nullptr);

    if (minimize) {
        ShowWindow(this->m_hwnd, SW_SHOWMINNOACTIVE);
    }
}

void CGxDeviceVulkan::IApplyGamma(bool enable) {
    if (!this->m_hwnd || !this->m_windowState) {
        return;
    }

    WindowState& state = *this->m_windowState;
    enable = enable && !this->IDevIsWindowed();

    // The system's own ramp is left alone until the game asks for another one: it may be a color profile's.
    if (!state.gammaChanged && (!enable || !memcmp(&this->m_gammaRamp, &this->m_systemGammaRamp, sizeof(this->m_gammaRamp)))) {
        return;
    }

    HDC dc = GetDC(this->m_hwnd);
    SetDeviceGammaRamp(dc, enable ? &this->m_gammaRamp : &this->m_systemGammaRamp);
    ReleaseDC(this->m_hwnd, dc);
    state.gammaChanged = enable;
}

void CGxDeviceVulkan::ISetWindowFocus(int32_t focus) {
    this->m_windowFocus = focus;

    if (!focus) {
        this->IApplyGamma(false);
        return;
    }

    if (!this->m_context) {
        return;
    }

    this->m_windowState->cursorDirty = true;

    if (!this->m_format.window && !IsIconic(this->m_hwnd)) {
        this->IEnterFullScreen();
        this->IUpdateBackBuffer();
        this->IApplyGamma(true);

        RECT rect;
        GetWindowRect(this->m_hwnd, &rect);
        ClipCursor(&rect);
    }
}

int32_t CGxDeviceVulkan::DeviceWM(EGxWM wm, uintptr_t param1, uintptr_t param2) {
    switch (wm) {
        case GxWM_Size:
            if (param2 == Gx_SizeMinimized || param2 == Gx_SizeMaxHide) {
                this->m_windowVisible = 0;
                break;
            }

            this->m_windowVisible = 1;
            this->DeviceSetDefWindow(*reinterpret_cast<const CRect*>(param1));
            this->m_viewportDirty = 1;

            // Nothing on the GPU is lost with the back buffer, so the game has nothing to restore. The device's own
            // changes end with an update of the back buffer: one for all the messages they send.
            if (this->m_context && !this->m_windowState->changing) {
                if (this->m_windowFocus) {
                    this->ISetWindowFocus(1);
                }

                this->IUpdateBackBuffer();
            }

            break;

        case GxWM_DisplayChange:
            // The desktop's mode changed under a full screen window: it covers the monitor again, and WM_SIZE does the rest.
            if (this->m_windowVisible && this->m_context && !this->m_windowState->changing && this->m_ownhwnd) {
                RECT monitor = MonitorRect();
                SetWindowPos(this->m_hwnd, nullptr, monitor.left, monitor.top, monitor.right - monitor.left, monitor.bottom - monitor.top, SWP_NOZORDER | SWP_NOACTIVATE);
            }

            break;

        case GxWM_Destroy:
        case GxWM_KillFocus:
            this->ISetWindowFocus(0);
            break;

        case GxWM_SetFocus:
            this->ISetWindowFocus(1);
            break;

        default:
            break;
    }

    return 0;
}

void CGxDeviceVulkan::CapsWindowSize(CRect& rect) {
    rect = this->DeviceCurWindow();
}

void CGxDeviceVulkan::CapsWindowSizeInScreenCoords(CRect& rect) {
    rect = this->DeviceCurWindow();

    if (this->IDevIsWindowed()) {
        POINT points[2] = { { 0, 0 }, { static_cast<LONG>(rect.maxX), static_cast<LONG>(rect.maxY) } };
        MapWindowPoints(this->m_hwnd, nullptr, points, 2);
        rect.minY = static_cast<float>(points[0].y);
        rect.minX = static_cast<float>(points[0].x);
        rect.maxY = static_cast<float>(points[1].y);
        rect.maxX = static_cast<float>(points[1].x);
    }
}

void CGxDeviceVulkan::ICursorCreate(const CGxFormat& format) {
    CGxDevice::ICursorCreate(format);

    if (this->m_hwCursor) {
        this->m_windowState->cursorDirty = true;
        this->ICursorDraw();
    }
}

void CGxDeviceVulkan::ICursorDestroy() {
    CGxDevice::ICursorDestroy();

    WindowState& state = *this->m_windowState;

    if (state.cursor) {
        if (GetCursor() == state.cursor) {
            SetCursor(nullptr);
        }

        DestroyCursor(state.cursor);
        state.cursor = nullptr;
    }
}

void CGxDeviceVulkan::ICursorDraw() {
    CGxDevice::ICursorDraw();

    WindowState& state = *this->m_windowState;

    if (!this->m_hwCursor || !state.cursorDirty || !this->m_context) {
        return;
    }

    state.cursorDirty = false;

    // The game unlocks the same image many times.
    if (!state.cursor || state.cursorHotspotX != this->m_cursorHotspotX || state.cursorHotspotY != this->m_cursorHotspotY || memcmp(state.cursorImage, this->m_cursor, sizeof(state.cursorImage))) {
        HCURSOR cursor = CreateArgbCursor(this->m_cursor, this->m_cursorHotspotX, this->m_cursorHotspotY);

        if (cursor) {
            HCURSOR before = state.cursor;
            state.cursor = cursor;
            state.cursorHotspotX = this->m_cursorHotspotX;
            state.cursorHotspotY = this->m_cursorHotspotY;
            memcpy(state.cursorImage, this->m_cursor, sizeof(state.cursorImage));

            // Windows does not destroy the cursor on screen.
            if (before) {
                if (GetCursor() == before) {
                    SetCursor(this->m_cursorVisible ? cursor : nullptr);
                }

                DestroyCursor(before);
            }
        }
    }

    this->ICursorShow();
}

void CGxDeviceVulkan::ICursorShow() {
    POINT point;

    if (!GetCursorPos(&point) || WindowFromPoint(point) != this->m_hwnd) {
        return;
    }

    ScreenToClient(this->m_hwnd, &point);

    RECT rect;
    GetClientRect(this->m_hwnd, &rect);

    if (PtInRect(&rect, point)) {
        SetCursor(this->m_cursorVisible ? this->m_windowState->cursor : nullptr);
    }
}

void CGxDeviceVulkan::CursorSetVisible(BOOL visible) {
    CGxDevice::CursorSetVisible(visible);

    if (this->m_hwCursor && this->m_context) {
        this->ICursorShow();
    }
}

void CGxDeviceVulkan::CursorUnlock(uint32_t x, uint32_t y) {
    CGxDevice::CursorUnlock(x, y);

    if (this->m_windowState) {
        this->m_windowState->cursorDirty = true;
    }
}

LRESULT CALLBACK CGxDeviceVulkan::WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    CGxDeviceVulkan* device = reinterpret_cast<CGxDeviceVulkan*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));

    if (message == WM_CREATE) {
        device = static_cast<CGxDeviceVulkan*>(reinterpret_cast<CREATESTRUCTA*>(lparam)->lpCreateParams);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(device));

        // A window created visible gets its first messages before CreateWindowExA returns.
        device->m_hwnd = hwnd;
        return 0;
    }

    if (!device) {
        return DefWindowProcA(hwnd, message, wparam, lparam);
    }

    switch (message) {
        case WM_DESTROY:
            device->DeviceWM(GxWM_Destroy, 0, 0);
            return 0;

        case WM_SIZE: {
            CRect rect;
            rect.minY = 0.0f;
            rect.minX = 0.0f;
            rect.maxY = HIWORD(lparam);
            rect.maxX = LOWORD(lparam);

            uint32_t resizeType = 0;

            if (wparam == SIZE_MINIMIZED) {
                resizeType = Gx_SizeMinimized;
            } else if (wparam == SIZE_MAXHIDE) {
                resizeType = Gx_SizeMaxHide;
            }

            device->DeviceWM(GxWM_Size, reinterpret_cast<uintptr_t>(&rect), resizeType);
            break;
        }

        case WM_ACTIVATE:
            if (device->IDevIsWindowed() || device->m_windowState->changing) {
                break;
            }

            // A full screen window at the desktop's resolution stays on its monitor, drawn, while another program is used.
            if (LOWORD(wparam) == WA_INACTIVE) {
                device->ILeaveFullScreen(true);
            }

            break;

        case WM_SETFOCUS:
            device->DeviceWM(GxWM_SetFocus, 0, 0);
            return 0;

        case WM_KILLFOCUS:
            device->DeviceWM(GxWM_KillFocus, 0, 0);
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT paint;
            BeginPaint(hwnd, &paint);
            EndPaint(hwnd, &paint);
            return 0;
        }

        case WM_ERASEBKGND:
            return 0;

        case WM_SETCURSOR:
            if (device->m_context && LOWORD(lparam) == HTCLIENT) {
                SetCursor(device->m_cursorVisible && device->m_hwCursor ? device->m_windowState->cursor : nullptr);
                return 1;
            }

            break;

        case WM_DISPLAYCHANGE:
            if (!device->IDevIsWindowed()) {
                CRect rect;
                rect.minY = 0.0f;
                rect.minX = 0.0f;
                rect.maxY = HIWORD(lparam);
                rect.maxX = LOWORD(lparam);
                device->DeviceWM(GxWM_DisplayChange, reinterpret_cast<uintptr_t>(&rect), 0);
            }

            break;

        case WM_SYSCOMMAND:
            if (wparam == SC_SCREENSAVE || wparam == SC_MONITORPOWER) {
                return 0;
            }

            break;

        case WM_SIZING: {
            RECT* sizingRect = reinterpret_cast<RECT*>(lparam);

            CiRect rect;
            rect.minX = sizingRect->left;
            rect.minY = sizingRect->top;
            rect.maxX = sizingRect->right;
            rect.maxY = sizingRect->bottom;

            if (rect.maxX - rect.minX <= 0 || rect.maxY - rect.minY <= 0) {
                return 0;
            }

            switch (wparam) {
                case WMSZ_LEFT:
                    CGxDevice::ClampRectLeft(rect);
                    CGxDevice::ClampRectTopByAspect(rect);
                    break;

                case WMSZ_RIGHT:
                    CGxDevice::ClampRectRight(rect);
                    CGxDevice::ClampRectBottomByAspect(rect);
                    break;

                case WMSZ_TOP:
                    CGxDevice::ClampRectTop(rect);
                    CGxDevice::ClampRectLeftByAspect(rect);
                    break;

                case WMSZ_TOPLEFT:
                    CGxDevice::ClampRectTop(rect);
                    CGxDevice::ClampRectLeft(rect);
                    CGxDevice::ClampRectTopByAspect(rect);
                    CGxDevice::ClampRectLeftByAspect(rect);
                    break;

                case WMSZ_TOPRIGHT:
                    CGxDevice::ClampRectTop(rect);
                    CGxDevice::ClampRectRight(rect);
                    CGxDevice::ClampRectTopByAspect(rect);
                    CGxDevice::ClampRectRightByAspect(rect);
                    break;

                case WMSZ_BOTTOM:
                    CGxDevice::ClampRectBottom(rect);
                    CGxDevice::ClampRectRightByAspect(rect);
                    break;

                case WMSZ_BOTTOMLEFT:
                    CGxDevice::ClampRectBottom(rect);
                    CGxDevice::ClampRectLeft(rect);
                    CGxDevice::ClampRectLeftByAspect(rect);
                    CGxDevice::ClampRectBottomByAspect(rect);
                    break;

                case WMSZ_BOTTOMRIGHT:
                    CGxDevice::ClampRectBottom(rect);
                    CGxDevice::ClampRectRight(rect);
                    CGxDevice::ClampRectBottomByAspect(rect);
                    CGxDevice::ClampRectRightByAspect(rect);
                    break;

                default:
                    break;
            }

            sizingRect->left = rect.minX;
            sizingRect->bottom = rect.maxY;
            sizingRect->top = rect.minY;
            sizingRect->right = rect.maxX;

            return 1;
        }

        default:
            break;
    }

    if (device->m_windowProc) {
        return device->m_windowProc(hwnd, message, wparam, lparam);
    }

    return DefWindowProcA(hwnd, message, wparam, lparam);
}
