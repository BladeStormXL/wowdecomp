// Runs a program on a Windows desktop of its own, which is never shown: its windows, focus and message boxes stay off
// the user's screen. The program is stopped when the time is over, with everything it started.
//
// With --offscreen first, it stays on the active desktop and its windows are moved out of the screen: Direct3D 9 needs
// it.
//
// The program and what it starts may commit 8 GB together, or --memory: past that it is stopped. A test program
// without a limit can take all the memory of the computer, and the system with it.
//
// hidden-run [--offscreen] [--time <seconds>] [--memory <GB>] [--cwd <folder>] [--shot <file.bmp> --at <seconds>]
//            -- <program> [arguments]
// Exit code: the program's; 123 when it was stopped by the memory limit; 124 by the time limit; 125 when it could not
// be started.

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const double GIGABYTE = 1024.0 * 1024.0 * 1024.0;

static HWND s_largest;
static LONG s_area;
static DWORD s_process;
static HANDLE s_job;
static HANDLE s_port;
static bool s_memoryReached;

// Writes each visible window, and the text of a message box, and keeps the largest one for the picture.
static BOOL CALLBACK Pick(HWND window, LPARAM) {
    RECT rect;
    char title[256] = "";
    char name[128] = "";
    GetWindowTextA(window, title, sizeof(title));
    GetClassNameA(window, name, sizeof(name));

    if (IsWindowVisible(window) && GetClientRect(window, &rect)) {
        char text[512] = "";

        if (HWND label = GetDlgItem(window, 0xFFFF)) {
            GetWindowTextA(label, text, sizeof(text));
        }

        if (*text) {
            printf("message: %s\n", text);
        }

        printf("window \"%s\" class %s %ldx%ld\n", title, name, rect.right, rect.bottom);

        if (strcmp(name, "ConsoleWindowClass") && rect.right * rect.bottom > s_area) {
            s_area = rect.right * rect.bottom;
            s_largest = window;
        }
    }

    return TRUE;
}

static BOOL CALLBACK PickOwn(HWND window, LPARAM param) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process == s_process ? Pick(window, param) : TRUE;
}

// The picture of the largest window of the program, as a 32 bit BMP file.
static void Shot(HDESK desktop, const char* file) {
    s_largest = nullptr;
    s_area = 0;

    if (desktop) {
        EnumDesktopWindows(desktop, Pick, 0);
    } else {
        EnumWindows(PickOwn, 0);
    }

    if (!s_largest) {
        printf("no visible window to capture\n");
        return;
    }

    RECT rect;
    GetClientRect(s_largest, &rect);
    HDC screen = GetDC(s_largest);
    HDC memory = CreateCompatibleDC(screen);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = rect.right;
    info.bmiHeader.biHeight = -rect.bottom;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    info.bmiHeader.biSizeImage = static_cast<DWORD>(rect.right * rect.bottom * 4);
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    SelectObject(memory, bitmap);
    // 2: PW_RENDERFULLCONTENT, the content a graphics device drew.
    BOOL done = PrintWindow(s_largest, memory, PW_CLIENTONLY | 2);
    GdiFlush();
    BITMAPFILEHEADER header = {};
    header.bfType = 0x4D42;
    header.bfSize = static_cast<DWORD>(sizeof(header) + sizeof(info.bmiHeader) + info.bmiHeader.biSizeImage);
    header.bfOffBits = sizeof(header) + sizeof(info.bmiHeader);

    if (FILE* out = fopen(file, "wb")) {
        fwrite(&header, sizeof(header), 1, out);
        fwrite(&info.bmiHeader, sizeof(info.bmiHeader), 1, out);
        fwrite(bits, 1, info.bmiHeader.biSizeImage, out);
        fclose(out);
        printf("%s written (PrintWindow %d)\n", file, done);
    }
}

// Off-screen mode: each window of the program goes out of the screen as soon as it exists, and never takes the focus.
static void CALLBACK Away(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (object != OBJID_WINDOW || child != CHILDID_SELF || GetAncestor(window, GA_ROOT) != window) {
        return;
    }

    RECT rect;

    if (GetWindowRect(window, &rect) && rect.left > -15000) {
        SetWindowLongPtrA(window, GWL_EXSTYLE, GetWindowLongPtrA(window, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
        SetWindowPos(window, HWND_BOTTOM, -20000, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
}

static SIZE_T PeakMemory() {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    return QueryInformationJobObject(s_job, JobObjectExtendedLimitInformation, &info, sizeof(info), nullptr) ? info.PeakJobMemoryUsed : 0;
}

// The system refuses what would pass the limit, so the peak stays a little under it when a large block was asked for:
// the port of the job says that it happened.
static bool MemoryReached() {
    DWORD message;
    ULONG_PTR key;
    LPOVERLAPPED data;

    while (GetQueuedCompletionStatus(s_port, &message, &key, &data, 0)) {
        if (message == JOB_OBJECT_MSG_JOB_MEMORY_LIMIT || message == JOB_OBJECT_MSG_PROCESS_MEMORY_LIMIT) {
            s_memoryReached = true;
        }
    }

    return s_memoryReached;
}

// Waits for the process while the window events are delivered. True when it ended, or was stopped for its memory.
static bool Wait(HANDLE process, double seconds) {
    ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(seconds * 1000);

    for (;;) {
        ULONGLONG now = GetTickCount64();

        if (now >= end) {
            return false;
        }

        if (!s_memoryReached && MemoryReached()) {
            TerminateJobObject(s_job, 123);
        }

        ULONGLONG left = end - now;
        DWORD result = MsgWaitForMultipleObjects(1, &process, FALSE, static_cast<DWORD>(left < 100 ? left : 100), QS_ALLINPUT);

        if (result == WAIT_OBJECT_0) {
            return true;
        }

        MSG message;

        while (PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE)) {
            DispatchMessageA(&message);
        }
    }
}

static BOOL CALLBACK Close(HWND window, LPARAM) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    char name[64] = "";
    GetClassNameA(window, name, sizeof(name));

    if (process == s_process && IsWindowVisible(window) && strcmp(name, "ConsoleWindowClass")) {
        PostMessageA(window, WM_CLOSE, 0, 0);
    }

    return TRUE;
}

static std::string Quote(const char* text) {
    return strchr(text, ' ') || !*text ? "\"" + std::string(text) + "\"" : text;
}

int main(int argc, char** argv) {
    double limit = 60;
    double at = 15;
    double memory = 8;
    const char* folder = nullptr;
    const char* shot = nullptr;
    int i = 1;
    bool offscreen = false;

    if (i < argc && !strcmp(argv[i], "--offscreen")) {
        offscreen = true;
        i++;
    }

    for (; i < argc && strcmp(argv[i], "--"); i += 2) {
        if (i + 1 >= argc) {
            break;
        }

        if (!strcmp(argv[i], "--time")) {
            limit = atof(argv[i + 1]);
        } else if (!strcmp(argv[i], "--memory")) {
            memory = atof(argv[i + 1]);
        } else if (!strcmp(argv[i], "--at")) {
            at = atof(argv[i + 1]);
        } else if (!strcmp(argv[i], "--cwd")) {
            folder = argv[i + 1];
        } else if (!strcmp(argv[i], "--shot")) {
            shot = argv[i + 1];
        }
    }

    if (i + 1 >= argc || !(memory > 0)) {
        printf("usage: hidden-run [--offscreen] [--time s] [--memory GB] [--cwd folder] [--shot file.bmp --at s] -- program [arguments]\n");
        return 125;
    }

    std::string command;

    for (int a = i + 1; a < argc; a++) {
        command += (command.empty() ? "" : " ") + Quote(argv[a]);
    }

    char name[64];
    snprintf(name, sizeof(name), "HiddenRun%lu", GetCurrentProcessId());
    HDESK desktop = offscreen ? nullptr : CreateDesktopA(name, nullptr, nullptr, 0, GENERIC_ALL, nullptr);

    if (!desktop && !offscreen) {
        printf("CreateDesktop failed: %lu\n", GetLastError());
        return 125;
    }

    if (desktop) {
        SetThreadDesktop(desktop);
    }

    // The job holds the program and what it starts: its memory, and its end with this launcher.
    s_job = CreateJobObjectA(nullptr, nullptr);
    s_port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
    JOBOBJECT_ASSOCIATE_COMPLETION_PORT port = {};
    port.CompletionKey = s_job;
    port.CompletionPort = s_port;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_JOB_MEMORY;
    limits.JobMemoryLimit = static_cast<SIZE_T>(memory * GIGABYTE);

    if (!s_job || !s_port || !SetInformationJobObject(s_job, JobObjectAssociateCompletionPortInformation, &port, sizeof(port))
        || !SetInformationJobObject(s_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits))) {
        printf("no memory limit can be set: %lu\n", GetLastError());
        return 125;
    }

    STARTUPINFOA startup = {};
    startup.cb = sizeof(startup);

    if (desktop) {
        startup.lpDesktop = name;
    }

    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process = {};
    std::vector<char> line(command.begin(), command.end());
    line.push_back(0);

    // Suspended: the program runs no instruction before it is under the limit.
    if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, folder, &startup, &process)) {
        printf("cannot start %s: %lu\n", command.c_str(), GetLastError());
        return 125;
    }

    if (!AssignProcessToJobObject(s_job, process.hProcess)) {
        printf("the program cannot be put under the memory limit: %lu\n", GetLastError());
        TerminateProcess(process.hProcess, 125);
        return 125;
    }

    s_process = process.dwProcessId;

    if (offscreen) {
        SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, Away, s_process, 0, WINEVENT_OUTOFCONTEXT);
    }

    ResumeThread(process.hThread);

    bool ended = false;

    if (shot && at < limit) {
        ended = Wait(process.hProcess, at);

        if (!ended) {
            Shot(desktop, shot);
        }

        limit -= at;
    }

    DWORD code = 124;

    if (ended || Wait(process.hProcess, limit)) {
        GetExitCodeProcess(process.hProcess, &code);
    } else {
        // Ask first, so that the program writes its logs and caches.
        if (desktop) {
            EnumDesktopWindows(desktop, Close, 0);
        } else {
            EnumWindows(Close, 0);
        }

        printf("time limit: %s\n", Wait(process.hProcess, 6) ? "closed" : "stopped by force");
    }

    if (MemoryReached()) {
        printf("memory limit of %.1f GB reached: stopped\n", memory);
        code = 123;
    }

    printf("memory: %.2f GB at most\n", PeakMemory() / GIGABYTE);
    CloseHandle(s_job);
    WaitForSingleObject(process.hProcess, 5000);

    if (desktop) {
        CloseDesktop(desktop);
    }

    return static_cast<int>(code);
}
