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
// It needs the types of Windows.h.
#include <commctrl.h>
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

    /// How far from the corner of the screen, in steps of the height of a title bar.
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

    void Update(uint32_t done, uint32_t total, const char* message);
    void Close();

    std::atomic<bool> m_shown = false;
    std::atomic<bool> m_cancelled = false;

    private:
    /// What the job says and the window shows, at its own pace.
    struct State {
        std::wstring message;
        uint32_t done = 0;
        uint32_t total = 0;
        /// One more at each change.
        uint32_t version = 0;
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    /// The buttons of the title bar that WindowProc handles without the system.
    static bool IsCaptionButton(WPARAM hit) { return hit == HTCLOSE || hit == HTMINBUTTON || hit == HTMAXBUTTON; }

    void Run();
    bool WaitUntilWorthShowing();
    void Open();
    void SetDpi(uint32_t dpi);
    void Tick();
    /// Follows the game's window, which may come, go and fill the screen while this one is open.
    void FollowGame();
    void PlaceControls() const;
    void ShowProgress() const;
    SIZE FrameSize() const;
    RECT WorkArea() const;
    void Cancel();
    int32_t Scale(int32_t pixels) const { return MulDiv(pixels, this->m_dpi, 96); }

    /// Pixels at 96 dots per inch, as all sizes given to Scale.
    static constexpr int32_t WIDTH = 440;
    static constexpr int32_t HEIGHT = 134;
    static constexpr int32_t MARGIN = 16;
    static constexpr int32_t GAP = 12;
    static constexpr int32_t BAR_HEIGHT = 22;
    static constexpr int32_t BUTTON_WIDTH = 92;
    static constexpr int32_t BUTTON_HEIGHT = 24;
    /// From the corner of the screen to the first window.
    static constexpr int32_t CORNER = 24;
    static constexpr DWORD STYLE = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    static constexpr UINT_PTR TIMER = 1;
    static constexpr UINT TICK_MS = 33;
    /// What a full bar is to its control.
    static constexpr uint32_t BAR_STEPS = 1000;
    /// How long a bar without a total takes to fill, over and over.
    static constexpr uint32_t SWEEP_MS = 2000;

    const std::wstring m_title;
    const std::wstring m_cancelLabel;
    const bool m_canCancel;
    const bool m_noTotal;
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
    HWND m_label = nullptr;
    HWND m_bar = nullptr;
    HWND m_button = nullptr;
    /// The button of the title bar the player holds down, or HTNOWHERE.
    WPARAM m_held = HTNOWHERE;
    HFONT m_font = nullptr;
    uint32_t m_dpi = 96;
    bool m_beside = false;
    bool m_above = false;
};

ProgressWindow::Window::Window(const Description& description) :
    m_title(description.title.empty() ? L"World of Warcraft" : Wide(description.title)), m_cancelLabel(CancelLabel(description.cancelLabel)), m_canCancel(description.canCancel),
    m_noTotal(description.noTotal), m_delay(description.delay) {
    this->m_state.message = Wide(description.message);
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

void ProgressWindow::Window::Update(uint32_t done, uint32_t total, const char* message) {
    // Converted before the lock: the window waits for it to draw.
    std::wstring wideMessage = message ? Wide({ message, strnlen(message, TEXT_LIMIT + 1) }) : std::wstring();
    std::lock_guard<std::mutex> lock(this->m_lock);
    State& state = this->m_state;

    state.total = this->m_noTotal ? 0 : total;
    state.done = std::min(done, total);
    state.version++;

    if (message) {
        state.message.swap(wideMessage);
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
            const int32_t x = work.left + this->Scale(CORNER + 32 * place.Right());
            const int32_t y = work.top + this->Scale(CORNER + 32 * place.Down());
            SetWindowPos(this->m_window, nullptr, std::max<int32_t>(work.left, std::min<int32_t>(x, work.right - frame.cx)), std::max<int32_t>(work.top, std::min<int32_t>(y, work.bottom - frame.cy)), frame.cx, frame.cy, SWP_NOZORDER | SWP_NOACTIVATE);
            this->PlaceControls();
            SetTimer(this->m_window, TIMER, TICK_MS, nullptr);
        }

        // Before it is shown: to show it may take the focus from a window of the thread that waits.
        SetEvent(this->m_ready);

        if (this->m_window) {
            // Not ShowWindow: its first call takes the state that a shortcut asks for, which is meant for the game's window.
            SetWindowPos(this->m_window, HWND_TOP, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE | (this->m_beside ? SWP_NOACTIVATE | SWP_NOZORDER : 0));
        }

        while (this->m_window) {
            const DWORD woken = MsgWaitForMultipleObjects(1, &this->m_finished, FALSE, INFINITE, QS_ALLINPUT);

            if (woken == WAIT_OBJECT_0 || woken == WAIT_FAILED) {
                DestroyWindow(this->m_window);
            }

            MSG message;

            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
    }

    DeleteObject(this->m_font);
}

void ProgressWindow::Window::Open() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &Window::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = static_cast<HICON>(LoadImageA(instance, "BlizzardIcon.ico", IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED));
    windowClass.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    windowClass.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    windowClass.lpszClassName = L"ProgressWindow";
    RegisterClassExW(&windowClass);

    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_PROGRESS_CLASS };
    InitCommonControlsEx(&controls);

    {
        std::lock_guard<std::mutex> lock(this->m_lock);
        this->m_painted = this->m_state;
    }

    // Composited: a text that changes at each step would flicker.
    if (!CreateWindowExW(WS_EX_COMPOSITED, windowClass.lpszClassName, this->m_title.c_str(), STYLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, instance, this)) {
        return;
    }

    auto control = [&](const wchar_t* name, const std::wstring& text, DWORD style, HMENU id) {
        return CreateWindowExW(0, name, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, this->m_window, id, instance, nullptr);
    };
    // As an edit control: a word wider than the window goes on in the next line, and a line that does not fit is left out.
    this->m_label = control(WC_STATICW, this->m_painted.message, SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, nullptr);
    this->m_bar = control(PROGRESS_CLASSW, {}, PBS_SMOOTH, nullptr);
    this->m_button = control(WC_BUTTONW, this->m_cancelLabel, BS_PUSHBUTTON | (this->m_canCancel ? 0 : WS_DISABLED), reinterpret_cast<HMENU>(IDCANCEL));
    SendMessageW(this->m_bar, PBM_SETRANGE32, 0, BAR_STEPS);

    this->FollowGame();
    this->SetDpi(GetDpiForWindow(this->m_window));
    this->ShowProgress();
    this->m_shown = true;
}

void ProgressWindow::Window::SetDpi(uint32_t dpi) {
    this->m_dpi = dpi;
    const HFONT previous = this->m_font;

    NONCLIENTMETRICSW metrics = {};
    metrics.cbSize = sizeof(metrics);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi);
    this->m_font = CreateFontIndirectW(&metrics.lfMessageFont);

    for (const HWND control : { this->m_label, this->m_button }) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(this->m_font), TRUE);
    }

    DeleteObject(previous);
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
    RECT frame = { 0, 0, this->Scale(WIDTH), this->Scale(HEIGHT) };
    AdjustWindowRectExForDpi(&frame, STYLE, FALSE, static_cast<DWORD>(GetWindowLongPtrW(this->m_window, GWL_EXSTYLE)), this->m_dpi);
    return { frame.right - frame.left, frame.bottom - frame.top };
}

void ProgressWindow::Window::PlaceControls() const {
    // The message above; the bar and the button in one row, along the lower edge.
    constexpr int32_t ROW = HEIGHT - MARGIN - BUTTON_HEIGHT;
    constexpr int32_t BUTTON = WIDTH - MARGIN - BUTTON_WIDTH;

    auto place = [this](HWND control, int32_t left, int32_t top, int32_t width, int32_t height) {
        SetWindowPos(control, nullptr, this->Scale(left), this->Scale(top), this->Scale(width), this->Scale(height), SWP_NOZORDER | SWP_NOACTIVATE);
    };
    place(this->m_label, MARGIN, MARGIN, WIDTH - 2 * MARGIN, ROW - MARGIN - 10);
    place(this->m_bar, MARGIN, ROW + (BUTTON_HEIGHT - BAR_HEIGHT) / 2, BUTTON - GAP - MARGIN, BAR_HEIGHT);
    place(this->m_button, BUTTON, ROW, BUTTON_WIDTH, BUTTON_HEIGHT);
}

void ProgressWindow::Window::ShowProgress() const {
    const State& state = this->m_painted;
    const uint64_t done = state.total ? state.done : GetTickCount64() % SWEEP_MS;
    SendMessageW(this->m_bar, PBM_SETPOS, static_cast<WPARAM>(done * BAR_STEPS / (state.total ? state.total : SWEEP_MS)), 0);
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
            text = this->m_state.message != this->m_painted.message;
            this->m_painted = this->m_state;
        }
    }

    if (text) {
        SetWindowTextW(this->m_label, this->m_painted.message.c_str());
    }

    if (changed || !this->m_painted.total) {
        this->ShowProgress();
    }
}

void ProgressWindow::Window::Cancel() {
    // The window stays until the job, which may take a moment to stop, closes it.
    if (this->m_canCancel) {
        this->m_cancelled = true;
        EnableWindow(this->m_button, FALSE);
    }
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

        case WM_COMMAND: {
            if (LOWORD(wParam) == IDCANCEL) {
                self->Cancel();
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

        case WM_NCRBUTTONDOWN:
        case WM_NCRBUTTONDBLCLK: {
            // The same loop, wherever the title bar is held.
            return 0;
        }

        case WM_NCLBUTTONUP: {
            const WPARAM held = std::exchange(self->m_held, HTNOWHERE);

            if (IsCaptionButton(wParam)) {
                // The one that maximizes is grey.
                if (held == wParam && wParam != HTMAXBUTTON) {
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
            const SIZE frame = self->FrameSize();
            SetWindowPos(window, nullptr, place->left, place->top, frame.cx, frame.cy, SWP_NOZORDER | SWP_NOACTIVATE);
            self->PlaceControls();
            return 0;
        }

        case WM_CLOSE: {
            self->Cancel();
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

bool ProgressWindow::Cancelled() const {
    return this->m_window->m_cancelled;
}

void ProgressWindow::Update(uint32_t done, uint32_t total, const char* message) {
    this->m_window->Update(done, total, message);
}

void ProgressWindow::Close() {
    this->m_window->Close();
}
