// The table "progress": its windows as a player sees them, and what its functions answer from any thread.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <algorithm>
#include <windows.h>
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

// The client area, and its height in pixels at 96 dots per inch.
static int Height(HWND window) {
    RECT client = {};
    GetClientRect(window, &client);
    return MulDiv(client.bottom, 96, GetDpiForWindow(window));
}

// How much of the bar is filled, in hundredths, as the window has drawn it; -1 when the bar is not found.
static int BarFilled(HWND window) {
    RECT client = {};
    GetClientRect(window, &client);
    const HDC screen = GetDC(window);
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
    const HGDIOBJ previous = SelectObject(memory, bitmap);
    PrintWindow(window, memory, PW_CLIENTONLY | 2);
    const int margin = MulDiv(24, GetDpiForWindow(window), 96);
    const int width = client.right - 2 * margin;
    int filled = -1;

    for (int y = 0; y < client.bottom && filled < 0; y++) {
        const COLORREF left = GetPixel(memory, margin, y);
        const COLORREF right = GetPixel(memory, client.right - margin - 1, y);

        if ((left == GetSysColor(COLOR_HIGHLIGHT) || left == GetSysColor(COLOR_BTNFACE)) && (right == GetSysColor(COLOR_HIGHLIGHT) || right == GetSysColor(COLOR_BTNFACE))) {
            int count = 0;

            for (int x = 0; x < width; x++) {
                count += GetPixel(memory, margin + x, y) == GetSysColor(COLOR_HIGHLIGHT);
            }

            filled = (count * 100 + width / 2) / width;
        }
    }

    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(window, screen);
    return filled;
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
        CHECK(s_api.update(handle, 50, 200, nullptr, nullptr) == 1);
        Sleep(150);
        CHECK(BarFilled(window) == 25);
        CHECK(s_api.update(handle, 150, 200, "Another message", "150 of 200") == 1);
        Sleep(150);
        CHECK(BarFilled(window) == 75);
        // More than the total is the total.
        s_api.update(handle, 900, 200, nullptr, nullptr);
        Sleep(150);
        CHECK(BarFilled(window) == 100);
        s_api.update(handle, 4000000000u, 4294967295u, nullptr, nullptr);
        Sleep(150);
        CHECK(BarFilled(window) == 93);
        CHECK(s_api.is_cancelled(handle) == 0 && s_api.close(handle) == 1 && !IsWindow(window));
    }

    Case("progress: the defaults, the sizes, a bar without a total, long and damaged texts");
    {
        ext_progress_desc desc = Description(0, "A job", 0);
        ext_progress_handle handle = s_api.open(&desc);
        HWND window = OpenedAfter(before);
        CHECK(Text(window) == L"World of Warcraft" && Height(window) == 90);
        CHECK(!GetDlgItem(window, IDCANCEL));
        // A part of the bar moves, until an update gives a total.
        Sleep(100);
        CHECK(BarFilled(window) == 25);
        s_api.update(handle, 1, 2, nullptr, nullptr);
        Sleep(100);
        CHECK(BarFilled(window) == 50);
        s_api.update(handle, 1, 0, nullptr, nullptr);
        Sleep(100);
        CHECK(BarFilled(window) == 25);
        s_api.update(handle, 0, 0, nullptr, "A line");
        Sleep(100);
        CHECK(Height(window) == 110);
        s_api.update(handle, 0, 0, "One\nTwo\nThree\nFour\nFive", nullptr);
        Sleep(100);
        const int grown = Height(window);
        CHECK(grown > 130);
        // It does not get smaller.
        s_api.update(handle, 0, 0, "", "");
        Sleep(100);
        CHECK(Height(window) == grown);
        std::string lines;

        for (int i = 0; i < 100000; i++) {
            lines += "line\n";
        }

        s_api.update(handle, 0, 0, lines.c_str(), lines.c_str());
        Sleep(100);
        RECT place;
        MONITORINFO monitor = { sizeof(monitor), {}, {}, 0 };
        GetWindowRect(window, &place);
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
        CHECK(Height(window) > grown && place.top >= monitor.rcWork.top && place.bottom <= monitor.rcWork.bottom);
        // Bytes that are no UTF-8, and one word wider than the window.
        s_api.update(handle, 0, 0, "\xFF\xFE\x80 \xC3", std::string(5000, 'w').c_str());
        s_api.update(handle, 0, 0, std::string(8190, '\xE2').c_str(), "\xF0\x9F");
        Sleep(100);
        CHECK(IsWindow(window) && s_api.close(handle) == 1);

        // No total, whatever the totals.
        desc = Description(EXT_PROGRESS_NO_TOTAL | EXT_PROGRESS_CANCEL, "A job", 10);
        desc.heading = "A heading";
        desc.line = "A line";
        handle = s_api.open(&desc);
        window = OpenedAfter(before);
        CHECK(Height(window) == 140);
        s_api.update(handle, 10, 10, nullptr, nullptr);
        Sleep(100);
        CHECK(BarFilled(window) == 25);
        const std::wstring label = Text(GetDlgItem(window, IDCANCEL));
        CHECK(label == L"Cancel" || label == L"Annuler");
        CHECK(s_api.close(handle) == 1);

        desc.cancel_label = "Arr\xC3\xAAter";
        handle = s_api.open(&desc);
        CHECK(Text(GetDlgItem(OpenedAfter(before), IDCANCEL)) == L"Arr\u00EAter");
        CHECK(s_api.close(handle) == 1);
    }

    Case("progress: closed by the player");
    {
        for (int way = 0; way < 3; way++) {
            const ext_progress_desc desc = Description(EXT_PROGRESS_CANCEL, "A job", 10);
            const ext_progress_handle handle = s_api.open(&desc);
            const HWND window = OpenedAfter(before);
            CHECK(s_api.is_cancelled(handle) == 0);

            if (way == 0) {
                SendMessageW(GetDlgItem(window, IDCANCEL), BM_CLICK, 0, 0);
            } else if (way == 1) {
                SendMessageW(window, WM_CLOSE, 0, 0);
            } else {
                PostMessageW(GetDlgItem(window, IDCANCEL), WM_KEYDOWN, VK_ESCAPE, 0);
            }

            Sleep(100);
            CHECK(!IsWindow(window) && s_api.is_cancelled(handle) == 1);
            // The handle is still the caller's.
            CHECK(s_api.update(handle, 5, 10, "more", "more") == 1 && s_api.is_cancelled(handle) == 1);
            CHECK(s_api.close(handle) == 1 && s_api.is_cancelled(handle) == 0);
        }

        // Without a cancel button the window goes and nothing is cancelled.
        const ext_progress_desc desc = Description(0, "A job", 10);
        const ext_progress_handle handle = s_api.open(&desc);
        const HWND window = OpenedAfter(before);
        PostMessageW(window, WM_KEYDOWN, VK_ESCAPE, 0);
        Sleep(100);
        CHECK(IsWindow(window));
        SendMessageW(window, WM_CLOSE, 0, 0);
        CHECK(!IsWindow(window) && s_api.is_cancelled(handle) == 0 && s_api.update(handle, 1, 1, nullptr, nullptr) == 1 && s_api.close(handle) == 1);
    }

    Case("progress: wrong handles and descriptions");
    {
        ext_progress_desc desc = Description(0, "A job", 10);
        const ext_progress_handle first = s_api.open(&desc);
        CHECK(s_api.close(first) == 1);

        for (const ext_progress_handle wrong : { first, ext_progress_handle(0), first + 1, ~ext_progress_handle(0) }) {
            CHECK(s_api.update(wrong, 1, 2, "x", "x") == 0 && s_api.is_cancelled(wrong) == 0 && s_api.close(wrong) == 0);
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
                    for (uint32_t step = 0; s_api.update(handle, step, 1000, i & 1 ? "One\nTwo" : "One", "line"); step++) {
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
        printf("    the window %s being moved\n", info.flags & GUI_INMOVESIZE ? "was" : "was not");
        const auto start = std::chrono::steady_clock::now();
        CHECK(s_api.close(handle) == 1 && !IsWindow(window));
        CHECK(SecondsOf(start) < 1.0);
    }

    Case("progress: closed while the player holds a button of the title bar");
    {
        for (const WPARAM button : { HTCLOSE, HTMINBUTTON }) {
            const ext_progress_desc desc = Description(EXT_PROGRESS_CANCEL, "A job", 10);
            const ext_progress_handle handle = s_api.open(&desc);
            const HWND window = OpenedAfter(before);
            PostMessageW(window, WM_NCLBUTTONDOWN, button, 0);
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
        Sleep(400);
        CHECK(IsWindow(window) && IsIconic(window));
        ShowWindowAsync(window, SW_SHOWNOACTIVATE);
        Sleep(400);
        CHECK(!IsIconic(window));
        PostMessageW(window, WM_NCLBUTTONDOWN, HTCLOSE, 0);
        PostMessageW(window, WM_NCLBUTTONUP, HTCLOSE, 0);
        Sleep(400);
        CHECK(!IsWindow(window) && s_api.is_cancelled(handle) == 1);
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
