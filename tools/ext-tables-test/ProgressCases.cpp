// The table "progress": its windows as a player sees them, and what its functions answer from any thread.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <algorithm>
#include <windows.h>
#include <commctrl.h>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>
#include "engine/platform/Gui.h"
#include "game/extensions/Common.h"
#include "tools/ext-tables-test/Checks.h"

static const ext_progress_api& s_api = ExtensionTables::g_progress;

static BOOL CALLBACK Collect(HWND window, LPARAM param) {
    wchar_t name[64] = L"";
    DWORD process = 0;
    GetClassNameW(window, name, 64);
    GetWindowThreadProcessId(window, &process);

    if (process == GetCurrentProcessId() && !wcscmp(name, L"ProgressWindow")) {
        reinterpret_cast<std::vector<HWND>*>(param)->push_back(window);
    }

    return TRUE;
}

static std::vector<HWND> Windows() {
    std::vector<HWND> windows;
    EnumWindows(Collect, reinterpret_cast<LPARAM>(&windows));
    return windows;
}

int ProgressWindows() {
    return static_cast<int>(Windows().size());
}

// The window opened last: it is the first in front. Null when there is not one more than `before`.
static HWND OpenedAfter(const std::vector<HWND>& before) {
    for (HWND window : Windows()) {
        if (std::find(before.begin(), before.end(), window) == before.end()) {
            return window;
        }
    }

    return nullptr;
}

/// Waits until the window is minimised, or no longer is: the first time in a program takes the system half a second.
static bool BecomesIconic(HWND window, bool iconic) {
    for (int i = 0; i < 300 && (IsIconic(window) != FALSE) != iconic; i++) {
        Sleep(10);
    }

    return IsWindow(window) && (IsIconic(window) != FALSE) == iconic;
}

/// What a check of a window that failed cannot tell: whether its thread still handles messages.
static void PrintWindow(HWND window) {
    const auto start = std::chrono::steady_clock::now();
    DWORD_PTR result = 0;
    SetLastError(0);
    const bool answers = SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_NORMAL, 1000, &result) != 0;
    const DWORD error = GetLastError();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    printf("    the window is %s, %s; its thread %s after %.3f s, error %lu\n", IsWindow(window) ? "there" : "gone", IsIconic(window) ? "minimised" : "not minimised", answers ? "answers" : "does not answer", seconds, error);
}

static std::wstring Text(HWND window) {
    wchar_t text[256] = L"";
    GetWindowTextW(window, text, 256);
    return text;
}

static ext_progress_desc Description(uint32_t flags, const char* message, uint32_t total) {
    ext_progress_desc desc = {};
    desc.struct_size = sizeof(desc);
    desc.flags = flags;
    desc.message = message;
    desc.total = total;
    return desc;
}

static HWND Control(HWND window, const wchar_t* name) {
    return FindWindowExW(window, nullptr, name, nullptr);
}

static std::wstring Message(HWND window) {
    return Text(Control(window, WC_STATICW));
}

// The place of a control in its window, in pixels at 96 dots per inch.
static bool IsAt(HWND window, HWND control, int left, int top, int right, int bottom) {
    RECT place = {};
    GetWindowRect(control, &place);
    MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&place), 2);
    const int dpi = GetDpiForWindow(window);
    auto near96 = [dpi](int pixels, int expected) { return abs(MulDiv(pixels, 96, dpi) - expected) <= 1; };
    return near96(place.left, left) && near96(place.top, top) && near96(place.right, right) && near96(place.bottom, bottom);
}

// How much of the bar is filled, in hundredths.
static int BarFilled(HWND window) {
    const HWND bar = Control(window, PROGRESS_CLASSW);
    const LRESULT full = SendMessageW(bar, PBM_GETRANGE, FALSE, 0);
    return full ? static_cast<int>(SendMessageW(bar, PBM_GETPOS, 0, 0) * 100 / full) : -1;
}

static double SecondsOf(const std::chrono::steady_clock::time_point& start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

static std::atomic<int> s_deactivated;

static LRESULT CALLBACK GameProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) {
        s_deactivated++;
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

static void Pump() {
    MSG message;

    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void ProgressCases() {
    const std::vector<HWND> before = Windows();

    Case("progress: a window that lives while the thread that opened it works");
    {
        // The texts are copied: these change right after the call.
        char title[] = "Titre \xC3\xA9t\xC3\xA9";
        char message[] = "A job";
        ext_progress_desc desc = Description(0, message, 200);
        desc.title = title;
        const ext_progress_handle handle = s_api.open(&desc);
        memset(title, 'x', sizeof(title) - 1);
        memset(message, 'x', sizeof(message) - 1);
        const HWND window = OpenedAfter(before);
        CHECK(handle && window);
        Sleep(100);
        CHECK(IsWindowVisible(window));
        CHECK(Text(window) == L"Titre \u00E9t\u00E9");
        CHECK(GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId());
        // This thread handles no message in between.
        CHECK(s_api.update(handle, 50, 200, nullptr) == 1);
        Sleep(150);
        CHECK(BarFilled(window) == 25);
        CHECK(s_api.update(handle, 150, 200, "Another message\n150 of 200") == 1);
        Sleep(150);
        CHECK(BarFilled(window) == 75 && Message(window) == L"Another message\n150 of 200");
        // More than the total is the total.
        s_api.update(handle, 900, 200, nullptr);
        Sleep(150);
        CHECK(BarFilled(window) == 100);
        s_api.update(handle, 4000000000u, 4294967295u, nullptr);
        Sleep(150);
        CHECK(BarFilled(window) == 93);
        CHECK(s_api.is_cancelled(handle) == 0 && s_api.close(handle) == 1 && !IsWindow(window));
    }

    Case("progress: the defaults, the places, a bar without a total, long and damaged texts");
    {
        ext_progress_desc desc = Description(0, "A job", 0);
        ext_progress_handle handle = s_api.open(&desc);
        HWND window = OpenedAfter(before);
        CHECK(Text(window) == L"World of Warcraft" && Message(window) == L"A job");
        RECT client, place;
        MONITORINFO monitor = { sizeof(monitor), {}, {}, 0 };
        GetClientRect(window, &client);
        GetWindowRect(window, &place);
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
        const int dpi = GetDpiForWindow(window);
        CHECK(client.right == MulDiv(440, dpi, 96) && client.bottom == MulDiv(134, dpi, 96));
        // One step further for each window that was open.
        const int corner = MulDiv(24 + 32 * static_cast<int>(before.size()), dpi, 96);
        CHECK(place.left == monitor.rcWork.left + corner && place.top == monitor.rcWork.top + corner);
        CHECK(IsAt(window, Control(window, WC_STATICW), 16, 16, 424, 84));
        CHECK(IsAt(window, Control(window, PROGRESS_CLASSW), 16, 95, 320, 117));
        CHECK(IsAt(window, Control(window, WC_BUTTONW), 332, 94, 424, 118));
        const std::wstring label = Text(GetDlgItem(window, IDCANCEL));
        CHECK(label == L"Cancel" || label == L"Annuler");
        CHECK(!IsWindowEnabled(GetDlgItem(window, IDCANCEL)));

        // The bar fills over and over, until an update gives a total.
        auto moves = [&] {
            Sleep(100);
            const int first = BarFilled(window);
            Sleep(300);
            return BarFilled(window) != first;
        };
        CHECK(moves());
        s_api.update(handle, 1, 2, nullptr);
        CHECK(!moves() && BarFilled(window) == 50);
        s_api.update(handle, 1, 0, nullptr);
        CHECK(moves());

        s_api.update(handle, 0, 0, "One\nTwo\nThree\nFour\nFive");
        Sleep(100);
        CHECK(Message(window) == L"One\nTwo\nThree\nFour\nFive");
        s_api.update(handle, 0, 0, "");
        Sleep(100);
        CHECK(Message(window).empty());
        s_api.update(handle, 0, 0, std::string(500000, 'w').c_str());
        Sleep(100);
        CHECK(GetWindowTextLengthW(Control(window, WC_STATICW)) == 8192);
        // Bytes that are no UTF-8.
        s_api.update(handle, 0, 0, "\xFF\xFE\x80 \xC3");
        Sleep(100);
        CHECK(Message(window) == L"\uFFFD\uFFFD\uFFFD \uFFFD");
        // Cut before the character that goes over the limit, not inside it.
        s_api.update(handle, 0, 0, (std::string(8191, 'w') + "\xC3\xA9").c_str());
        Sleep(100);
        CHECK(GetWindowTextLengthW(Control(window, WC_STATICW)) == 8191);
        CHECK(s_api.close(handle) == 1);

        // No total, whatever the totals.
        desc = Description(EXT_PROGRESS_NO_TOTAL | EXT_PROGRESS_CANCEL, "A job", 10);
        desc.cancel_label = "Arr\xC3\xAAter";
        handle = s_api.open(&desc);
        window = OpenedAfter(before);
        s_api.update(handle, 10, 10, nullptr);
        CHECK(moves());
        CHECK(Text(GetDlgItem(window, IDCANCEL)) == L"Arr\u00EAter" && IsWindowEnabled(GetDlgItem(window, IDCANCEL)));
        CHECK(s_api.close(handle) == 1);
    }

    Case("progress: cancelled by the player");
    {
        for (const bool byButton : { true, false }) {
            const ext_progress_desc desc = Description(EXT_PROGRESS_CANCEL, "A job", 10);
            const ext_progress_handle handle = s_api.open(&desc);
            const HWND window = OpenedAfter(before);
            CHECK(s_api.is_cancelled(handle) == 0);

            if (byButton) {
                SendMessageW(GetDlgItem(window, IDCANCEL), BM_CLICK, 0, 0);
            } else {
                SendMessageW(window, WM_CLOSE, 0, 0);
            }

            // The window stays until the job closes it.
            Sleep(100);
            CHECK(IsWindow(window) && !IsWindowEnabled(GetDlgItem(window, IDCANCEL)) && s_api.is_cancelled(handle) == 1);
            CHECK(s_api.update(handle, 5, 10, "more") == 1 && s_api.is_cancelled(handle) == 1);
            CHECK(s_api.close(handle) == 1 && !IsWindow(window) && s_api.is_cancelled(handle) == 0);
        }

        // A job that cannot be cancelled.
        const ext_progress_desc desc = Description(0, "A job", 10);
        const ext_progress_handle handle = s_api.open(&desc);
        const HWND window = OpenedAfter(before);
        SendMessageW(window, WM_CLOSE, 0, 0);
        SendMessageW(window, WM_COMMAND, IDCANCEL, 0);
        CHECK(IsWindow(window) && s_api.is_cancelled(handle) == 0 && s_api.update(handle, 1, 1, nullptr) == 1 && s_api.close(handle) == 1);
    }

    Case("progress: wrong handles and descriptions");
    {
        ext_progress_desc desc = Description(0, "A job", 10);
        const ext_progress_handle first = s_api.open(&desc);
        CHECK(s_api.close(first) == 1);

        for (const ext_progress_handle wrong : { first, ext_progress_handle(0), first + 1, ~ext_progress_handle(0) }) {
            CHECK(s_api.update(wrong, 1, 2, "x") == 0 && s_api.is_cancelled(wrong) == 0 && s_api.close(wrong) == 0);
        }

        const ext_progress_handle second = s_api.open(&desc);
        CHECK(second && second != first && s_api.close(second) == 1);
        CHECK(!s_api.open(nullptr));
        desc.struct_size = sizeof(desc) - 8;
        CHECK(!s_api.open(&desc));
        desc.struct_size = sizeof(desc);
        desc.flags = 4;
        CHECK(!s_api.open(&desc));
        CHECK(Windows() == before);
    }

    Case("progress: several windows, none over another");
    {
        const ext_progress_desc desc = Description(0, "A job", 10);
        std::vector<ext_progress_handle> handles;

        for (int i = 0; i < 12; i++) {
            handles.push_back(s_api.open(&desc));
        }

        std::vector<RECT> places;

        for (HWND window : Windows()) {
            RECT place;
            GetWindowRect(window, &place);

            for (const RECT& other : places) {
                CHECK(place.left != other.left || place.top != other.top);
            }

            places.push_back(place);
        }

        CHECK(places.size() == before.size() + 12);

        for (const ext_progress_handle handle : handles) {
            CHECK(s_api.close(handle) == 1);
        }

        CHECK(Windows() == before);
    }

    Case("progress: updated, read and closed by several threads at once");
    {
        const auto start = std::chrono::steady_clock::now();
        std::atomic<int> closed = 0;

        for (int round = 0; round < 40; round++) {
            const ext_progress_desc desc = Description(EXT_PROGRESS_CANCEL, "A job", 10);
            const ext_progress_handle handle = s_api.open(&desc);
            std::vector<std::thread> threads;

            for (int i = 0; i < 6; i++) {
                threads.emplace_back([&, i] {
                    for (uint32_t step = 0; s_api.update(handle, step, 1000, i & 1 ? "One\nTwo" : "One"); step++) {
                        s_api.is_cancelled(handle);
                    }
                });
            }

            for (int i = 0; i < 2; i++) {
                threads.emplace_back([&, round] {
                    Sleep(round % 8);
                    closed += s_api.close(handle);
                });
            }

            for (std::thread& thread : threads) {
                thread.join();
            }
        }

        // One of the two threads closed each.
        CHECK(closed == 40 && Windows() == before);
        printf("    40 windows in %.2f s\n", SecondsOf(start));
    }

    Case("progress: closed while the player moves it");
    {
        const ext_progress_desc desc = Description(0, "A job", 10);
        const ext_progress_handle handle = s_api.open(&desc);
        const HWND window = OpenedAfter(before);
        // The loop of the system runs in the window's thread until the player lets go.
        PostMessageW(window, WM_SYSCOMMAND, SC_MOVE, 0);
        Sleep(200);
        GUITHREADINFO info = { sizeof(info), 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, {} };
        GetGUIThreadInfo(GetWindowThreadProcessId(window, nullptr), &info);
        CHECK(info.flags & GUI_INMOVESIZE);
        const auto start = std::chrono::steady_clock::now();
        CHECK(s_api.close(handle) == 1 && !IsWindow(window));
        CHECK(SecondsOf(start) < 1.0);
    }

    Case("progress: closed while the player holds a mouse button on the title bar");
    {
        struct Press {
            UINT message;
            WPARAM place;
        };

        for (const Press& press : { Press { WM_NCLBUTTONDOWN, HTCLOSE }, Press { WM_NCLBUTTONDOWN, HTMINBUTTON }, Press { WM_NCLBUTTONDOWN, HTMAXBUTTON }, Press { WM_NCLBUTTONDBLCLK, HTMAXBUTTON },
                 Press { WM_NCRBUTTONDOWN, HTCAPTION }, Press { WM_NCRBUTTONDOWN, HTSYSMENU }, Press { WM_NCRBUTTONDOWN, HTMINBUTTON }, Press { WM_NCRBUTTONDBLCLK, HTCAPTION } }) {
            const ext_progress_desc desc = Description(EXT_PROGRESS_CANCEL, "A job", 10);
            const ext_progress_handle handle = s_api.open(&desc);
            const HWND window = OpenedAfter(before);
            PostMessageW(window, press.message, press.place, 0);
            Sleep(100);
            CHECK(IsWindow(window) && !IsIconic(window) && !s_api.is_cancelled(handle));

            // The job may end from a thread of its own: a wait without end fails here instead of stopping the test.
            std::atomic<bool> closed = false;
            std::thread([&closed, handle] {
                closed = s_api.close(handle) == 1;
            }).detach();

            for (int i = 0; i < 100 && !closed; i++) {
                Sleep(10);
            }

            CHECK(closed && !IsWindow(window));

            if (!closed) {
                ExitProcess(1);
            }
        }
    }

    Case("progress: the buttons of the title bar still work");
    {
        const ext_progress_desc desc = Description(EXT_PROGRESS_CANCEL, "A job", 10);
        const ext_progress_handle handle = s_api.open(&desc);
        const HWND window = OpenedAfter(before);
        // Let go beside the button: nothing.
        PostMessageW(window, WM_NCLBUTTONDOWN, HTCLOSE, 0);
        PostMessageW(window, WM_NCLBUTTONUP, HTCAPTION, 0);
        PostMessageW(window, WM_NCLBUTTONUP, HTCLOSE, 0);
        Sleep(100);
        CHECK(IsWindow(window) && !s_api.is_cancelled(handle));
        PostMessageW(window, WM_NCLBUTTONDOWN, HTMINBUTTON, 0);
        PostMessageW(window, WM_NCLBUTTONUP, HTMINBUTTON, 0);
        const bool minimised = BecomesIconic(window, true);
        CHECK(minimised);

        if (!minimised) {
            PrintWindow(window);
        }

        ShowWindowAsync(window, SW_SHOWNOACTIVATE);
        CHECK(BecomesIconic(window, false));
        PostMessageW(window, WM_NCLBUTTONDOWN, HTCLOSE, 0);
        PostMessageW(window, WM_NCLBUTTONUP, HTCLOSE, 0);
        Sleep(400);
        const bool cancelled = IsWindow(window) && s_api.is_cancelled(handle) == 1;
        CHECK(cancelled);

        if (!cancelled) {
            PrintWindow(window);
        }

        CHECK(s_api.close(handle) == 1);
    }

    Case("progress: many windows leave nothing behind");
    {
        auto round = [] {
            const ext_progress_desc desc = Description(EXT_PROGRESS_CANCEL, "A job", 10);
            CHECK(s_api.close(s_api.open(&desc)) == 1);
        };

        round();
        const DWORD user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        const DWORD gdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);

        for (int i = 0; i < 40; i++) {
            round();
        }

        const DWORD userAfter = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        const DWORD gdiAfter = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        printf("    user objects %lu then %lu, gdi objects %lu then %lu\n", user, userAfter, gdi, gdiAfter);
        CHECK(userAfter < user + 20 && gdiAfter < gdi + 20);
    }

    Case("progress: beside a game that fills the screen, whose thread handles no message");
    {
        WNDCLASSW gameClass = {};
        gameClass.lpfnWndProc = GameProc;
        gameClass.hInstance = GetModuleHandleW(nullptr);
        gameClass.lpszClassName = L"ProgressTestGame";
        RegisterClassW(&gameClass);
        const HWND game = CreateWindowExW(WS_EX_APPWINDOW, gameClass.lpszClassName, L"Game", WS_POPUP | WS_VISIBLE, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, gameClass.hInstance, nullptr);
        SetForegroundWindow(game);
        Pump();
        OsGuiSetGxWindow(game);
        const bool front = GetForegroundWindow() == game;
        s_deactivated = 0;

        const ext_progress_desc desc = Description(EXT_PROGRESS_CANCEL, "A job", 10);
        const auto start = std::chrono::steady_clock::now();
        const ext_progress_handle handle = s_api.open(&desc);
        CHECK(handle && SecondsOf(start) < 1.0);
        const HWND window = OpenedAfter(before);
        Sleep(200);
        const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
        CHECK((style & WS_EX_NOACTIVATE) && IsWindowVisible(window));
        CHECK(SendMessageW(window, WM_MOUSEACTIVATE, reinterpret_cast<WPARAM>(window), MAKELPARAM(HTCLIENT, WM_LBUTTONDOWN)) == MA_NOACTIVATE);
        CHECK(((style & WS_EX_TOPMOST) != 0) == front);
        SendMessageW(GetDlgItem(window, IDCANCEL), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(5, 5));
        SendMessageW(GetDlgItem(window, IDCANCEL), WM_LBUTTONUP, 0, MAKELPARAM(5, 5));
        Sleep(100);
        CHECK(s_api.is_cancelled(handle) == 1);
        CHECK(s_api.close(handle) == 1 && SecondsOf(start) < 2.0);
        Pump();
        CHECK(s_deactivated == 0 && (!front || GetForegroundWindow() == game));
        printf("    the game %s in front of the player\n", front ? "was" : "was not");

        // A window that was there first gives way when the game comes, and is itself again when it goes.
        OsGuiSetGxWindow(nullptr);
        const ext_progress_handle early = s_api.open(&desc);
        const HWND earlyWindow = OpenedAfter(before);
        CHECK(!(GetWindowLongPtrW(earlyWindow, GWL_EXSTYLE) & WS_EX_NOACTIVATE));
        OsGuiSetGxWindow(game);
        Sleep(150);
        CHECK((GetWindowLongPtrW(earlyWindow, GWL_EXSTYLE) & WS_EX_NOACTIVATE) != 0);
        DestroyWindow(game);
        Sleep(150);
        CHECK(!(GetWindowLongPtrW(earlyWindow, GWL_EXSTYLE) & (WS_EX_NOACTIVATE | WS_EX_TOPMOST)));
        CHECK(s_api.close(early) == 1);
        OsGuiSetGxWindow(nullptr);
        Pump();
    }
}
