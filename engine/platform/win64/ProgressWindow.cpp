// The functions of windows for each monitor's DPI, for which Windows.h asks for Windows 10. Vulkan 1.3 does too.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <windows.h>
#include "engine/platform/Gui.h"
#include "engine/platform/ProgressWindow.h"

namespace {

using Clock = std::chrono::steady_clock;

/// The most bytes of a text that are shown.
constexpr size_t TEXT_LIMIT = 8192;

std::wstring Wide(std::string_view text) {
    if (text.size() > TEXT_LIMIT) {
        text = text.substr(0, TEXT_LIMIT);

        // Not in the middle of a character.
        while (!text.empty() && (text.back() & 0xC0) == 0x80) {
            text.remove_suffix(1);
        }

        if (!text.empty() && (text.back() & 0x80)) {
            text.remove_suffix(1);
        }
    }

    std::wstring wide(text.size(), L'\0');
    wide.resize(text.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size())));
    return wide;
}

std::wstring CancelLabel(const std::string& label) {
    if (!label.empty()) {
        return Wide(label);
    }

    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH ? L"Annuler" : L"Cancel";
}

/**
 * The place of a window among those that are open: two of them do not cover each other exactly.
 */
class Place {
    public:
    Place() {
        while (this->m_number < s_taken.size() && s_taken[this->m_number].exchange(true)) {
            this->m_number++;
        }
    }

    Place(const Place&) = delete;
    Place& operator=(const Place&) = delete;

    ~Place() {
        if (this->m_number < s_taken.size()) {
            s_taken[this->m_number] = false;
        }
    }

    /// How far from the middle of the screen, in steps of the height of a title bar.
    int32_t Right() const { return static_cast<int32_t>(this->m_number % 8 + this->m_number / 8); }
    int32_t Down() const { return static_cast<int32_t>(this->m_number % 8); }

    private:
    static inline std::array<std::atomic<bool>, 64> s_taken = {};
    size_t m_number = 0;
};

/**
 * The game's window, or null while there is none that can be seen.
 *
 * @param fills  whether it is in front of the player and fills its screen
 */
HWND GameWindow(bool& fills) {
    const HWND game = static_cast<HWND>(OsGuiFindGxWindow());
    fills = false;

    DWORD process = 0;

    if (!game || !GetWindowThreadProcessId(game, &process) || process != GetCurrentProcessId() || !IsWindowVisible(game)) {
        return nullptr;
    }

    const HWND front = GetForegroundWindow();
    RECT window;
    MONITORINFO monitor = {};
    monitor.cbSize = sizeof(monitor);
    process = 0;
    GetWindowThreadProcessId(front, &process);

    if (process == GetCurrentProcessId() && !IsIconic(game) && GetWindowRect(game, &window) && GetMonitorInfoW(MonitorFromWindow(game, MONITOR_DEFAULTTONEAREST), &monitor)) {
        const RECT& screen = monitor.rcMonitor;
        fills = window.left <= screen.left && window.top <= screen.top && window.right >= screen.right && window.bottom >= screen.bottom;
    }

    return game;
}

} // namespace

class ProgressWindow::Window {
    public:
    explicit Window(const Description& description);
    ~Window();

    void Update(uint32_t done, uint32_t total, const char* message, const char* line);
    void Close();

    std::atomic<bool> m_shown = false;
    std::atomic<bool> m_closedByPlayer = false;

    private:
    /// What the job says and the window shows, at its own pace.
    struct State {
        std::wstring message;
        std::wstring line;
        uint32_t done = 0;
        uint32_t total = 0;
        /// One more at each change.
        uint32_t version = 0;
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    /// The buttons of the title bar that WindowProc handles without the system.
    static bool IsCaptionButton(WPARAM hit) { return hit == HTCLOSE || hit == HTMINBUTTON; }

    void Run();
    bool WaitUntilWorthShowing();
    void Open();
    void SetDpi(uint32_t dpi);
    void Tick();
    /// Follows the game's window, which may come, go and fill the screen while this one is open.
    void FollowGame();
    void Measure();
    void Resize();
    void PlaceButton() const;
    void Paint(HDC dc, const RECT& client) const;
    void PaintButton(const DRAWITEMSTRUCT& item) const;
    RECT BarRect() const;
    SIZE FrameSize() const;
    RECT WorkArea() const;
    void ClosePlayer();
    int32_t Scale(int32_t pixels) const { return MulDiv(pixels, this->m_dpi, 96); }

    /// Pixels at 96 dots per inch, as all sizes given to Scale.
    static constexpr int32_t WIDTH = 460;
    static constexpr int32_t MARGIN = 24;
    static constexpr int32_t BAR_HEIGHT = 8;
    static constexpr int32_t BUTTON_WIDTH = 92;
    static constexpr int32_t BUTTON_HEIGHT = 26;
    static constexpr DWORD STYLE = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    static constexpr UINT_PTR TIMER = 1;
    static constexpr UINT TICK_MS = 33;
    /// How long the moving part of a bar without a total takes from one end to the other.
    static constexpr uint32_t SWEEP_MS = 1500;

    const std::wstring m_title;
    const std::wstring m_heading;
    const std::wstring m_cancelLabel;
    const bool m_cancelButton;
    const bool m_noTotal;
    const bool m_still;
    const uint32_t m_delay;
    const Clock::time_point m_start = Clock::now();

    std::mutex m_lock;
    State m_state;

    /// Set when the job closes the window.
    HANDLE m_finished = nullptr;
    /// Set once there is a window, or none will come.
    HANDLE m_ready = nullptr;
    std::mutex m_threadLock;
    std::thread m_thread;

    // Of the window's thread.
    State m_painted;
    HWND m_window = nullptr;
    HWND m_button = nullptr;
    /// The button of the title bar the player holds down, or HTNOWHERE.
    WPARAM m_held = HTNOWHERE;
    HFONT m_font = nullptr;
    HFONT m_headingFont = nullptr;
    uint32_t m_dpi = 96;
    int32_t m_messageTop = 0;
    int32_t m_messageHeight = 0;
    int32_t m_barTop = 0;
    /// Of the client area. It only grows.
    int32_t m_height = 0;
    bool m_beside = false;
    bool m_above = false;
};

ProgressWindow::Window::Window(const Description& description) :
    m_title(description.title.empty() ? L"World of Warcraft" : Wide(description.title)), m_heading(Wide(description.heading)), m_cancelLabel(CancelLabel(description.cancelLabel)),
    m_cancelButton(description.cancelButton), m_noTotal(description.noTotal), m_still(description.still), m_delay(description.delay) {
    this->m_state.message = Wide(description.message);
    this->m_state.line = Wide(description.line);
    this->m_state.total = this->m_noTotal ? 0 : description.total;
    this->m_finished = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    this->m_ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    if (!this->m_finished || !this->m_ready) {
        return;
    }

    try {
        this->m_thread = std::thread(&Window::Run, this);
    } catch (const std::system_error&) {
        return;
    }

    if (!this->m_delay) {
        WaitForSingleObject(this->m_ready, INFINITE);
    }
}

ProgressWindow::Window::~Window() {
    this->Close();

    if (this->m_finished) {
        CloseHandle(this->m_finished);
    }

    if (this->m_ready) {
        CloseHandle(this->m_ready);
    }
}

void ProgressWindow::Window::Close() {
    if (this->m_finished) {
        SetEvent(this->m_finished);
    }

    std::lock_guard<std::mutex> lock(this->m_threadLock);

    if (this->m_thread.joinable()) {
        this->m_thread.join();
    }
}

void ProgressWindow::Window::Update(uint32_t done, uint32_t total, const char* message, const char* line) {
    // Converted before the lock: the window waits for it to draw.
    std::wstring wideMessage = message ? Wide({ message, strnlen(message, TEXT_LIMIT + 1) }) : std::wstring();
    std::wstring wideLine = line ? Wide({ line, strnlen(line, TEXT_LIMIT + 1) }) : std::wstring();
    std::lock_guard<std::mutex> lock(this->m_lock);
    State& state = this->m_state;

    state.total = this->m_noTotal ? 0 : total;
    state.done = std::min(done, total);
    state.version++;

    if (message) {
        state.message.swap(wideMessage);
    }

    if (line) {
        state.line.swap(wideLine);
    }
}

bool ProgressWindow::Window::WaitUntilWorthShowing() {
    for (DWORD wait = this->m_delay; WaitForSingleObject(this->m_finished, wait) == WAIT_TIMEOUT; wait = 50) {
        std::lock_guard<std::mutex> lock(this->m_lock);
        const uint32_t total = this->m_state.total;
        const uint32_t done = this->m_state.done;

        // What is still to do is not known.
        if (!total) {
            return true;
        }

        const double passed = std::chrono::duration<double, std::milli>(Clock::now() - this->m_start).count();

        if (passed * (total - done) > static_cast<double>(this->m_delay) * std::max(done, 1u)) {
            return true;
        }
    }

    return false;
}

void ProgressWindow::Window::Run() {
    if (this->m_delay && !this->WaitUntilWorthShowing()) {
        SetEvent(this->m_ready);
        return;
    }

    // Of this thread only: the game's own windows keep the mode of the process.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    {
        const Place place;
        this->Open();

        if (this->m_window) {
            const RECT work = this->WorkArea();
            const SIZE frame = this->FrameSize();
            const int32_t step = this->Scale(32);
            const int32_t x = (work.left + work.right - frame.cx) / 2 + step * place.Right();
            const int32_t y = (work.top + work.bottom - frame.cy) / 2 + step * place.Down();
            SetWindowPos(this->m_window, nullptr, std::max<int32_t>(work.left, std::min<int32_t>(x, work.right - frame.cx)), std::max<int32_t>(work.top, std::min<int32_t>(y, work.bottom - frame.cy)), frame.cx, frame.cy, SWP_NOZORDER | SWP_NOACTIVATE);
            this->PlaceButton();
            SetTimer(this->m_window, TIMER, TICK_MS, nullptr);
        }

        // Before it is shown: to show it may take the focus from a window of the thread that waits.
        SetEvent(this->m_ready);

        if (this->m_window) {
            ShowWindow(this->m_window, this->m_beside ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
        }

        while (this->m_window) {
            const DWORD woken = MsgWaitForMultipleObjects(1, &this->m_finished, FALSE, INFINITE, QS_ALLINPUT);

            if (woken == WAIT_OBJECT_0 || woken == WAIT_FAILED) {
                DestroyWindow(this->m_window);
            }

            MSG message;

            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (!this->m_button || !this->m_window || !IsDialogMessageW(this->m_window, &message)) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }
        }
    }

    DeleteObject(this->m_font);
    DeleteObject(this->m_headingFont);
}

void ProgressWindow::Window::Open() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &Window::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = static_cast<HICON>(LoadImageA(instance, "BlizzardIcon.ico", IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED));
    windowClass.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"ProgressWindow";
    RegisterClassExW(&windowClass);

    {
        std::lock_guard<std::mutex> lock(this->m_lock);
        this->m_painted = this->m_state;
    }

    if (!CreateWindowExW(0, windowClass.lpszClassName, this->m_title.c_str(), STYLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, instance, this)) {
        return;
    }

    if (this->m_cancelButton) {
        this->m_button = CreateWindowExW(0, L"BUTTON", this->m_cancelLabel.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, this->m_window, reinterpret_cast<HMENU>(IDCANCEL), instance, nullptr);
    }

    this->FollowGame();
    this->SetDpi(GetDpiForWindow(this->m_window));
    this->Measure();
    this->m_shown = true;
}

void ProgressWindow::Window::SetDpi(uint32_t dpi) {
    this->m_dpi = dpi;
    this->m_height = 0;
    DeleteObject(this->m_font);
    DeleteObject(this->m_headingFont);

    NONCLIENTMETRICSW metrics = {};
    metrics.cbSize = sizeof(metrics);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi);
    this->m_font = CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight = MulDiv(metrics.lfMessageFont.lfHeight, 4, 3);
    metrics.lfMessageFont.lfWeight = FW_SEMIBOLD;
    this->m_headingFont = CreateFontIndirectW(&metrics.lfMessageFont);
}

RECT ProgressWindow::Window::WorkArea() const {
    bool fills;
    const HWND game = GameWindow(fills);
    MONITORINFO monitor = {};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(game ? game : this->m_window, MONITOR_DEFAULTTOPRIMARY), &monitor);
    return monitor.rcWork;
}

SIZE ProgressWindow::Window::FrameSize() const {
    RECT frame = { 0, 0, this->Scale(WIDTH), this->m_height };
    AdjustWindowRectExForDpi(&frame, STYLE, FALSE, static_cast<DWORD>(GetWindowLongPtrW(this->m_window, GWL_EXSTYLE)), this->m_dpi);
    return { frame.right - frame.left, frame.bottom - frame.top };
}

RECT ProgressWindow::Window::BarRect() const {
    const int32_t margin = this->Scale(MARGIN);
    return { margin, this->m_barTop, this->Scale(WIDTH) - margin, this->m_barTop + this->Scale(BAR_HEIGHT) };
}

void ProgressWindow::Window::Measure() {
    const HDC dc = GetDC(this->m_window);
    const int32_t width = this->Scale(WIDTH) - 2 * this->Scale(MARGIN);
    const HGDIOBJ previous = SelectObject(dc, this->m_headingFont);
    this->m_messageTop = this->Scale(18);

    if (!this->m_heading.empty()) {
        RECT text = { 0, 0, width, 0 };
        this->m_messageTop += DrawTextW(dc, this->m_heading.c_str(), -1, &text, DT_SINGLELINE | DT_NOPREFIX | DT_CALCRECT) + this->Scale(6);
    }

    SelectObject(dc, this->m_font);
    RECT text = { 0, 0, width, 0 };
    this->m_messageHeight = this->m_painted.message.empty() ? 0 : DrawTextW(dc, this->m_painted.message.c_str(), -1, &text, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL | DT_CALCRECT);
    SelectObject(dc, previous);
    ReleaseDC(this->m_window, dc);

    const RECT work = this->WorkArea();
    this->m_messageHeight = std::min<int32_t>(this->m_messageHeight, (work.bottom - work.top) / 2);

    // The usual texts leave the bar where it is; a window without a heading is smaller.
    this->m_barTop = std::max(this->Scale(this->m_heading.empty() ? 54 : 84), this->m_messageTop + this->m_messageHeight + this->Scale(16));
    const int32_t below = this->m_button || !this->m_painted.line.empty() ? 48 : 28;
    const int32_t height = this->m_barTop + this->Scale(BAR_HEIGHT + below);

    if (height < this->m_height) {
        this->m_barTop += this->m_height - height;
    } else {
        this->m_height = height;
    }
}

void ProgressWindow::Window::Resize() {
    RECT client;
    GetClientRect(this->m_window, &client);
    this->PlaceButton();

    if (client.bottom == this->m_height || IsIconic(this->m_window)) {
        return;
    }

    // It grows downwards, and up only when the screen ends.
    RECT window;
    GetWindowRect(this->m_window, &window);
    const RECT work = this->WorkArea();
    const SIZE frame = this->FrameSize();
    const int32_t top = window.top + frame.cy > work.bottom ? std::max<int32_t>(work.top, work.bottom - frame.cy) : window.top;
    SetWindowPos(this->m_window, nullptr, window.left, std::min<int32_t>(top, window.top), frame.cx, frame.cy, SWP_NOZORDER | SWP_NOACTIVATE);
}

void ProgressWindow::Window::PlaceButton() const {
    if (this->m_button) {
        const RECT bar = this->BarRect();
        const int32_t width = this->Scale(BUTTON_WIDTH);
        SetWindowPos(this->m_button, nullptr, bar.right - width, bar.bottom + this->Scale(11), width, this->Scale(BUTTON_HEIGHT), SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void ProgressWindow::Window::Paint(HDC dc, const RECT& client) const {
    const State& state = this->m_painted;
    const int32_t margin = this->Scale(MARGIN);

    FillRect(dc, &client, GetSysColorBrush(COLOR_WINDOW));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));

    const HGDIOBJ previous = SelectObject(dc, this->m_headingFont);
    RECT text = { margin, this->Scale(18), client.right - margin, client.bottom };
    DrawTextW(dc, this->m_heading.c_str(), -1, &text, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    SelectObject(dc, this->m_font);
    text.top = this->m_messageTop;
    text.bottom = text.top + this->m_messageHeight;
    DrawTextW(dc, state.message.c_str(), -1, &text, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);

    RECT bar = this->BarRect();
    FillRect(dc, &bar, GetSysColorBrush(COLOR_BTNFACE));
    text.top = bar.bottom + this->Scale(8);
    text.right = this->m_button ? bar.right - this->Scale(BUTTON_WIDTH + 12) : bar.right;
    text.bottom = client.bottom;
    const int32_t width = bar.right - bar.left;

    if (state.total) {
        bar.right = bar.left + static_cast<int32_t>((static_cast<uint64_t>(width) * state.done + state.total / 2) / state.total);
        FillRect(dc, &bar, GetSysColorBrush(COLOR_HIGHLIGHT));
    } else if (!this->m_still) {
        // To and fro.
        const int32_t part = width / 4;
        const uint32_t time = static_cast<uint32_t>(GetTickCount64() % (2 * SWEEP_MS));
        bar.left += MulDiv(width - part, static_cast<int>(time < SWEEP_MS ? time : 2 * SWEEP_MS - time), SWEEP_MS);
        bar.right = bar.left + part;
        FillRect(dc, &bar, GetSysColorBrush(COLOR_HIGHLIGHT));
    }

    DrawTextW(dc, state.line.c_str(), -1, &text, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, previous);
}

void ProgressWindow::Window::PaintButton(const DRAWITEMSTRUCT& item) const {
    RECT rect = item.rcItem;
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const HGDIOBJ previous = SelectObject(item.hDC, this->m_font);
    FillRect(item.hDC, &rect, GetSysColorBrush(pressed ? COLOR_HIGHLIGHT : COLOR_BTNFACE));
    FrameRect(item.hDC, &rect, GetSysColorBrush(item.itemState & ODS_FOCUS ? COLOR_HIGHLIGHT : COLOR_BTNSHADOW));
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, GetSysColor(pressed ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT));
    DrawTextW(item.hDC, this->m_cancelLabel.c_str(), -1, &rect, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(item.hDC, previous);
}

void ProgressWindow::Window::FollowGame() {
    bool fills;
    const bool beside = GameWindow(fills) != nullptr;

    // A click on it must not take the focus: a game that fills the screen leaves it then.
    if (beside != this->m_beside) {
        this->m_beside = beside;
        const LONG_PTR style = GetWindowLongPtrW(this->m_window, GWL_EXSTYLE);
        constexpr LONG_PTR BESIDE = WS_EX_NOACTIVATE | WS_EX_APPWINDOW;
        SetWindowLongPtrW(this->m_window, GWL_EXSTYLE, beside ? style | BESIDE : style & ~BESIDE);
    }

    if (fills != this->m_above) {
        this->m_above = fills;
        SetWindowPos(this->m_window, fills ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void ProgressWindow::Window::Tick() {
    // Here too: while the player moves the window, its own loop runs and the one of Run does not.
    if (WaitForSingleObject(this->m_finished, 0) == WAIT_OBJECT_0) {
        DestroyWindow(this->m_window);
        return;
    }

    this->FollowGame();
    bool changed = false;
    bool text = false;

    {
        std::lock_guard<std::mutex> lock(this->m_lock);
        changed = this->m_state.version != this->m_painted.version;

        if (changed) {
            text = this->m_state.message != this->m_painted.message || this->m_state.line.empty() != this->m_painted.line.empty();
            this->m_painted = this->m_state;
        }
    }

    if (text) {
        this->Measure();
        this->Resize();
    }

    if (changed) {
        InvalidateRect(this->m_window, nullptr, FALSE);
    } else if (!this->m_painted.total && !this->m_still) {
        const RECT bar = this->BarRect();
        InvalidateRect(this->m_window, &bar, FALSE);
    }
}

void ProgressWindow::Window::ClosePlayer() {
    this->m_closedByPlayer = true;
    DestroyWindow(this->m_window);
}

LRESULT CALLBACK ProgressWindow::Window::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        Window* created = static_cast<Window*>(reinterpret_cast<const CREATESTRUCTW*>(lParam)->lpCreateParams);
        created->m_window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
    }

    Window* self = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));

    if (!self) {
        return DefWindowProcW(window, message, wParam, lParam);
    }

    switch (message) {
        case WM_TIMER: {
            self->Tick();
            return 0;
        }

        case WM_ERASEBKGND: {
            return 1;
        }

        case WM_PAINT: {
            // Through a bitmap: text erased and drawn again at each step would flicker.
            PAINTSTRUCT paint;
            const HDC dc = BeginPaint(window, &paint);
            RECT client;
            GetClientRect(window, &client);
            const HDC memory = CreateCompatibleDC(dc);
            const HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, client.bottom);
            const HGDIOBJ previous = SelectObject(memory, bitmap);
            self->Paint(memory, client);
            BitBlt(dc, 0, 0, client.right, client.bottom, memory, 0, 0, SRCCOPY);
            SelectObject(memory, previous);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(window, &paint);
            return 0;
        }

        case WM_DRAWITEM: {
            self->PaintButton(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;
        }

        case WM_COMMAND: {
            if (LOWORD(wParam) == IDCANCEL && self->m_button) {
                self->ClosePlayer();
            }

            return 0;
        }

        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK: {
            self->m_held = HTNOWHERE;

            // While one of these is held down the system runs a loop without timers: a job that closes the window would wait for it.
            if (IsCaptionButton(wParam)) {
                self->m_held = wParam;
                return 0;
            }

            break;
        }

        case WM_NCLBUTTONUP: {
            const WPARAM held = std::exchange(self->m_held, HTNOWHERE);

            if (IsCaptionButton(wParam)) {
                if (held == wParam) {
                    PostMessageW(window, WM_SYSCOMMAND, wParam == HTCLOSE ? SC_CLOSE : SC_MINIMIZE, lParam);
                }

                return 0;
            }

            break;
        }

        case WM_MOUSEACTIVATE: {
            if (self->m_beside) {
                return MA_NOACTIVATE;
            }

            break;
        }

        case WM_DPICHANGED: {
            const RECT* place = reinterpret_cast<const RECT*>(lParam);
            self->SetDpi(LOWORD(wParam));
            self->Measure();
            const SIZE frame = self->FrameSize();
            SetWindowPos(window, nullptr, place->left, place->top, frame.cx, frame.cy, SWP_NOZORDER | SWP_NOACTIVATE);
            self->PlaceButton();
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }

        case WM_CLOSE: {
            self->ClosePlayer();
            return 0;
        }

        case WM_NCDESTROY: {
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            self->m_window = nullptr;
            self->m_button = nullptr;
            break;
        }

        default: {
            break;
        }
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

ProgressWindow::ProgressWindow(const Description& description) : m_window(std::make_unique<Window>(description)) {
}

ProgressWindow::~ProgressWindow() = default;

bool ProgressWindow::Shown() const {
    return this->m_window->m_shown;
}

bool ProgressWindow::ClosedByPlayer() const {
    return this->m_window->m_closedByPlayer;
}

void ProgressWindow::Update(uint32_t done, uint32_t total, const char* message, const char* line) {
    this->m_window->Update(done, total, message, line);
}

void ProgressWindow::Close() {
    this->m_window->Close();
}
