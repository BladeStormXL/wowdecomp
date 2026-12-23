// The functions of windows for each monitor's DPI, for which Windows.h asks for Windows 10. Vulkan 1.3 does too.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <windows.h>
#include <ankerl/unordered_dense.h>
#include "engine/base/Processor.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/mpq/MPQGlobals.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/ShaderPack.h"
#include "engine/graphics/device/vulkan/ShaderSetup.h"
#include "engine/platform/OsFile.h"

namespace GxVk {

using Clock = std::chrono::steady_clock;

static const char* const s_packFolder = "Cache\\Vulkan";
static const char* const s_packFile = "Cache\\Vulkan\\Shaders.pack";

/// No window before this many milliseconds, nor when the rest should take less.
static constexpr double WINDOW_DELAY_MS = 300.0;

static double MsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// The shaders of the archives.

struct ShaderFolder {
    EGxShTarget target;
    const char* path;
};

static const ShaderFolder s_folders[] = {
    { GxSh_Vertex, "Shaders\\Vertex" },
    { GxSh_Pixel, "Shaders\\Pixel" },
};

/// The profiles CGxDevice::IShaderLoad tries for a device of shader model 3, in its order.
static const int32_t s_profiles[2][4] = {
    { GxShVS_vs_3_0, GxShVS_vs_2_0, GxShVS_vs_1_1, 0 },
    { GxShPS_ps_3_0, GxShPS_ps_2_0, GxShPS_ps_1_4, GxShPS_ps_1_1 },
};

/// The names of each folder, in lower case, without the profile and the extension.
struct ShaderNames {
    std::set<std::string> names[2];
};

struct ShaderFile {
    std::string name;
    std::vector<uint8_t> bytes;
};

struct ShaderProgram {
    const ShaderFile* file;
    uint32_t permutation;
    const uint8_t* code;
    uint32_t size;
    bool pixel;
};

struct GameShaders {
    std::vector<std::unique_ptr<ShaderFile>> files;
    /// The distinct ones.
    std::vector<ShaderProgram> programs;
};

static const char* ProfileName(uint32_t folder, int32_t profile) {
    return s_folders[folder].target == GxSh_Pixel ? CGxDevice::s_pixelShaderTargetNames[profile] : CGxDevice::s_vertexShaderTargetNames[profile];
}

static int32_t AddShaderName(const char* fileName, void* param) {
    if (_strnicmp(fileName, "Shaders\\", 8) != 0) {
        return 1;
    }

    const size_t total = strlen(fileName);

    for (uint32_t folder = 0; folder < 2; folder++) {
        for (const int32_t profile : s_profiles[folder]) {
            if (!profile) {
                continue;
            }

            char prefix[64];
            const size_t length = snprintf(prefix, sizeof(prefix), "%s\\%s\\", s_folders[folder].path, ProfileName(folder, profile));

            if (total > length + 4 && !_strnicmp(fileName, prefix, length) && !_stricmp(fileName + total - 4, ".bls")) {
                std::string name(fileName + length, total - length - 4);
                std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
                static_cast<ShaderNames*>(param)->names[folder].insert(std::move(name));
                return 1;
            }
        }
    }

    return 1;
}

/**
 * The names of all open archives, whatever opened them: an archive adds names, the client's search order chooses the file.
 */
static void ListShaders(ShaderNames& names) {
    std::vector<System_SFile::ARCHIVEREC*> archives;

    {
        Blizzard::Lock::ScopedMutex lock(System_MPQGlobals::GetArchiveLock()->m_mutex);
        const System_MPQGlobals::ArchiveList* list = System_MPQGlobals::GetArchiveList();
        archives.assign(list->begin(), list->end());
    }

    for (System_SFile::ARCHIVEREC* record : archives) {
        SArchive archive = { SARCHIVE_MPQ, record };
        SFile::List(&archive, AddShaderName, &names);
    }
}

/**
 * Cuts a .bls file into its programs: the magic, the version and a count, then for each permutation 12 bytes, the size of
 * its code and the code, padded to 4 bytes (CGxShader::Load).
 *
 * @return false when IShaderLoad refuses the file and tries the next profile
 */
static bool ReadPrograms(const ShaderFile& file, bool pixel, std::vector<ShaderProgram>& programs) {
    const std::vector<uint8_t>& bytes = file.bytes;
    uint32_t header[3];

    if (bytes.size() < sizeof(header)) {
        return false;
    }

    memcpy(header, bytes.data(), sizeof(header));

    if (header[0] != 0x47585348 || header[1] != 0x10003) {
        return false;
    }

    size_t at = sizeof(header);

    for (uint32_t i = 0; at + 16 <= bytes.size(); i++) {
        uint32_t size;
        memcpy(&size, bytes.data() + at + 12, sizeof(size));
        at += 16;

        if (size > bytes.size() - at) {
            break;
        }

        if (size) {
            programs.push_back({ &file, i, bytes.data() + at, size, pixel });
        }

        at += (static_cast<size_t>(size) + 3) & ~static_cast<size_t>(3);
    }

    return true;
}

static void ReadShaders(const ShaderNames& names, const std::atomic<bool>& stop, GameShaders& shaders) {
    std::vector<ShaderProgram> programs;

    for (uint32_t folder = 0; folder < 2; folder++) {
        const bool pixel = s_folders[folder].target == GxSh_Pixel;

        for (const std::string& name : names.names[folder]) {
            if (stop) {
                return;
            }

            for (const int32_t profile : s_profiles[folder]) {
                if (!profile) {
                    continue;
                }

                auto file = std::make_unique<ShaderFile>();
                file->name = std::string(s_folders[folder].path) + "\\" + ProfileName(folder, profile) + "\\" + name + ".bls";

                void* data;
                uint32_t bytes;

                if (!SFile::LoadFile(file->name.c_str(), &data, &bytes, 0, nullptr)) {
                    continue;
                }

                file->bytes.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + bytes);
                SFile::Unload(data);

                if (ReadPrograms(*file, pixel, programs)) {
                    shaders.files.push_back(std::move(file));
                    break;
                }
            }
        }
    }

    // Permutations share many programs.
    ankerl::unordered_dense::set<std::string_view> seen;
    seen.reserve(programs.size());

    for (const ShaderProgram& program : programs) {
        if (seen.insert(std::string_view(reinterpret_cast<const char*>(program.code), program.size)).second) {
            shaders.programs.push_back(program);
        }
    }
}

// The window.

struct SetupTexts {
    const wchar_t* heading;
    const wchar_t* explanation;
    const wchar_t* reading;
    /// The programs done, then all of them.
    const wchar_t* count;
};

static const SetupTexts s_english = {
    L"Preparing the shaders for Vulkan",
    L"This is only done once. The game starts right after.",
    L"Reading the game\u2019s files\u2026",
    L"%u of %u shaders",
};

static const SetupTexts s_french = {
    L"Pr\u00E9paration des shaders pour Vulkan",
    L"Cette op\u00E9ration n\u2019a lieu qu\u2019une seule fois. Le jeu d\u00E9marre juste apr\u00E8s.",
    L"Lecture des fichiers du jeu\u2026",
    L"%u shaders sur %u",
};

/**
 * What the job says and the window reads, at its own pace.
 */
struct SetupProgress {
    std::atomic<uint32_t> done = 0;
    /// 0 while the files are read.
    std::atomic<uint32_t> total = 0;
    /// The player closed the window: the job stops where it is.
    std::atomic<bool> closed = false;
};

/**
 * The window of the setup, on a thread of its own: it opens when the job lasts, and answers whatever the job does. It draws
 * itself, in the system's colours and font.
 */
class SetupWindow {
    public:
    SetupWindow(const SetupTexts& texts, SetupProgress& progress);
    /// Closes the window.
    ~SetupWindow();

    bool Shown() const { return this->m_shown; }

    private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    void Run();
    bool WaitUntilWorthShowing() const;
    void Open();
    void SetDpi(uint32_t dpi);
    void Paint(HDC dc, const RECT& client) const;
    int32_t Scale(int32_t pixels) const { return MulDiv(pixels, this->m_dpi, 96); }

    /// Pixels at 96 dots per inch, as all sizes given to Scale.
    static constexpr int32_t WIDTH = 460;
    static constexpr int32_t HEIGHT = 140;
    static constexpr DWORD STYLE = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

    const SetupTexts& m_texts;
    SetupProgress& m_progress;
    const Clock::time_point m_start = Clock::now();
    HANDLE m_finished = nullptr;
    HWND m_window = nullptr;
    HFONT m_font = nullptr;
    HFONT m_headingFont = nullptr;
    uint32_t m_dpi = 96;
    uint32_t m_painted = 0;
    std::atomic<bool> m_shown = false;
    std::thread m_thread;
};

SetupWindow::SetupWindow(const SetupTexts& texts, SetupProgress& progress) : m_texts(texts), m_progress(progress) {
    this->m_finished = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    if (this->m_finished) {
        this->m_thread = std::thread(&SetupWindow::Run, this);
    }
}

SetupWindow::~SetupWindow() {
    if (this->m_finished) {
        SetEvent(this->m_finished);
        this->m_thread.join();
        CloseHandle(this->m_finished);
    }
}

bool SetupWindow::WaitUntilWorthShowing() const {
    for (DWORD wait = static_cast<DWORD>(WINDOW_DELAY_MS); WaitForSingleObject(this->m_finished, wait) == WAIT_TIMEOUT; wait = 50) {
        const uint32_t total = this->m_progress.total;
        const uint32_t done = this->m_progress.done;

        // Still reading: the archives are slow, and all is still to do.
        if (!total) {
            return true;
        }

        if (MsSince(this->m_start) * (total - done) > WINDOW_DELAY_MS * std::max(done, 1u)) {
            return true;
        }
    }

    return false;
}

void SetupWindow::Run() {
    if (!this->WaitUntilWorthShowing()) {
        return;
    }

    // Of this thread only: the game's own windows keep the mode of the process.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    this->Open();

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

    DeleteObject(this->m_font);
    DeleteObject(this->m_headingFont);
}

void SetupWindow::Open() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &SetupWindow::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = static_cast<HICON>(LoadImageA(instance, "BlizzardIcon.ico", IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
    windowClass.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"GxVkShaderSetup";
    RegisterClassExW(&windowClass);

    if (!CreateWindowExW(0, windowClass.lpszClassName, L"World of Warcraft", STYLE, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, instance, this)) {
        return;
    }

    this->SetDpi(GetDpiForWindow(this->m_window));

    RECT frame = { 0, 0, this->Scale(WIDTH), this->Scale(HEIGHT) };
    AdjustWindowRectExForDpi(&frame, STYLE, FALSE, 0, this->m_dpi);
    const int32_t width = frame.right - frame.left;
    const int32_t height = frame.bottom - frame.top;

    MONITORINFO monitor = {};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(this->m_window, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const RECT& work = monitor.rcWork;

    SetWindowPos(this->m_window, nullptr, (work.left + work.right - width) / 2, (work.top + work.bottom - height) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    SetTimer(this->m_window, 1, 33, nullptr);
    ShowWindow(this->m_window, SW_SHOWNORMAL);
    this->m_shown = true;
}

void SetupWindow::SetDpi(uint32_t dpi) {
    this->m_dpi = dpi;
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

void SetupWindow::Paint(HDC dc, const RECT& client) const {
    const uint32_t total = this->m_progress.total;
    const uint32_t done = this->m_progress.done;
    const int32_t margin = this->Scale(24);

    FillRect(dc, &client, GetSysColorBrush(COLOR_WINDOW));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));

    const HGDIOBJ previous = SelectObject(dc, this->m_headingFont);
    RECT text = { margin, this->Scale(18), client.right - margin, client.bottom };
    text.top += DrawTextW(dc, this->m_texts.heading, -1, &text, DT_SINGLELINE | DT_NOPREFIX) + this->Scale(6);

    SelectObject(dc, this->m_font);
    DrawTextW(dc, this->m_texts.explanation, -1, &text, DT_WORDBREAK | DT_NOPREFIX);

    RECT bar = { margin, this->Scale(84), client.right - margin, this->Scale(92) };
    FillRect(dc, &bar, GetSysColorBrush(COLOR_BTNFACE));
    text.top = bar.bottom + this->Scale(8);
    bar.right = bar.left + (total ? MulDiv(bar.right - bar.left, done, total) : 0);
    FillRect(dc, &bar, GetSysColorBrush(COLOR_HIGHLIGHT));

    wchar_t count[128];
    _snwprintf(count, 128, total ? this->m_texts.count : this->m_texts.reading, done, total);
    DrawTextW(dc, count, -1, &text, DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, previous);
}

LRESULT CALLBACK SetupWindow::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        SetupWindow* created = static_cast<SetupWindow*>(reinterpret_cast<const CREATESTRUCTW*>(lParam)->lpCreateParams);
        created->m_window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
    }

    SetupWindow* self = reinterpret_cast<SetupWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));

    if (!self) {
        return DefWindowProcW(window, message, wParam, lParam);
    }

    switch (message) {
        case WM_TIMER: {
            // One more than what is done, so that the total appears with nothing done yet.
            const uint32_t step = self->m_progress.total ? self->m_progress.done + 1 : 0;

            if (step != self->m_painted) {
                self->m_painted = step;
                InvalidateRect(window, nullptr, FALSE);
            }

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

        case WM_DPICHANGED: {
            const RECT* place = reinterpret_cast<const RECT*>(lParam);
            self->SetDpi(LOWORD(wParam));
            SetWindowPos(window, nullptr, place->left, place->top, place->right - place->left, place->bottom - place->top, SWP_NOZORDER | SWP_NOACTIVATE);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }

        case WM_CLOSE: {
            self->m_progress.closed = true;
            DestroyWindow(window);
            return 0;
        }

        case WM_NCDESTROY: {
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            self->m_window = nullptr;
            break;
        }

        default: {
            break;
        }
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

// The job.

struct Refusal {
    const ShaderProgram* program;
    std::string error;
};

/**
 * Tells whether a vertex program can draw a model: it reads bones from c31 through a0, or one bone there by number. Those that
 * have something else in these registers read more of them by number.
 */
static bool ReadsBones(const Translation& translation) {
    static_assert(GXVK_BONE_REGISTER + GXVK_BONE_ROWS < 64);
    constexpr uint64_t BONE = static_cast<uint64_t>((1u << GXVK_BONE_ROWS) - 1) << GXVK_BONE_REGISTER;
    constexpr uint64_t LATER = ~0ull << (GXVK_BONE_REGISTER + GXVK_BONE_ROWS);
    const std::array<uint64_t, 4>& reads = translation.floatReads;
    const bool other = (reads[0] & LATER) || reads[1] || reads[2] || (reads[3] & ((1ull << (GXVK_BONE_REGISTERS_END - 192)) - 1));
    return !other && (translation.floatRows == GXVK_FLOAT_REGISTERS || (reads[0] & BONE) == BONE);
}

/**
 * Translates all programs, a pixel program with and without the alpha test, a vertex program that can draw a model with its
 * bones in the registers and in the bone buffer, on every processor the client may use but one. The few vertex programs drawn
 * with a clip plane are translated at their first draw.
 *
 * @return the number of threads
 */
static uint32_t TranslateShaders(const std::vector<ShaderProgram>& programs, ShaderPack& pack, SetupProgress& progress, std::vector<Refusal>& refusals) {
    std::atomic<size_t> next = 0;
    std::mutex refusalLock;

    auto work = [&]() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);

        for (size_t i = next++; i < programs.size() && !progress.closed; i = next++) {
            const ShaderProgram& program = programs[i];
            std::string error;

            const Translation* first = pack.Add(program.code, program.size, { .alphaTest = program.pixel }, &error);
            bool done = first != nullptr;

            if (done && program.pixel) {
                done = pack.Add(program.code, program.size, {}, &error);
            } else if (done && ReadsBones(*first)) {
                done = pack.Add(program.code, program.size, { .bones = true }, &error);
            }

            if (!done) {
                std::lock_guard<std::mutex> lock(refusalLock);
                refusals.push_back({ &program, error });
            }

            progress.done++;
        }
    };

    std::vector<std::thread> threads(std::max(Processor::GetProcessorCount(), 2u) - 1);

    for (std::thread& thread : threads) {
        thread = std::thread(work);
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    return static_cast<uint32_t>(threads.size());
}

void PrepareShaders(const char* locale) {
    ShaderPack& pack = GetShaderPack();
    const Clock::time_point start = Clock::now();
    const ShaderPack::State state = pack.Open(s_packFile);

    if (state == ShaderPack::State::Ready) {
        CGxDevice::Log("Shader pack: %u modules, %.1f MB, opened in %.2f ms", pack.Count(), pack.Bytes() / 1048576.0, MsSince(start));
        return;
    }

    CGxDevice::Log("Shader pack: %s, it is made from the game's archives", state == ShaderPack::State::Missing ? "none yet" : state == ShaderPack::State::Damaged ? "damaged" : "made by another version");

    SetupProgress progress;
    SetupWindow window(locale && !_stricmp(locale, "frFR") ? s_french : s_english, progress);

    ShaderNames names;
    ListShaders(names);
    const double listed = MsSince(start);

    GameShaders shaders;
    ReadShaders(names, progress.closed, shaders);
    const double read = MsSince(start);
    progress.total = static_cast<uint32_t>(shaders.programs.size());

    std::vector<Refusal> refusals;
    const uint32_t threads = TranslateShaders(shaders.programs, pack, progress, refusals);
    const double translated = MsSince(start);

    for (const Refusal& refusal : refusals) {
        CGxDevice::Log("Shader pack: %s, permutation %u, cannot be translated: %s", refusal.program->file->name.c_str(), refusal.program->permutation, refusal.error.c_str());
    }

    OsCreateDirectory(s_packFolder, 1);

    if (!pack.Save()) {
        CGxDevice::Log("Shader pack: %s cannot be written, the next start makes it again", s_packFile);
    }

    const double saved = MsSince(start);
    CGxDevice::Log("Shader pack: %u files, %u of %u programs done, %u refused, %u modules, %.1f MB%s", static_cast<uint32_t>(shaders.files.size()), progress.done.load(), static_cast<uint32_t>(shaders.programs.size()), static_cast<uint32_t>(refusals.size()), pack.Count(), pack.Bytes() / 1048576.0, progress.closed ? ", closed by the player" : "");
    CGxDevice::Log("Shader pack: made in %.0f ms: names %.0f, files %.0f, translation %.0f on %u threads, writing %.0f; window %s", saved, listed, read - listed, translated - read, threads, saved - translated, window.Shown() ? "shown" : "not needed");
}

void SaveShaders() {
    if (!GetShaderPack().Save()) {
        CGxDevice::Log("Shader pack: %s cannot be written", s_packFile);
    }
}

} // namespace GxVk
