#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
#include "engine/graphics/device/vulkan/PlayerProgramSetup.h"
#include "engine/graphics/device/vulkan/ShaderPack.h"
#include "engine/graphics/device/vulkan/ShaderSetup.h"
#include "engine/graphics/device/vulkan/WholeFile.h"
#include "engine/platform/OsFile.h"
#include "engine/platform/ProgressWindow.h"

namespace GxVk {

using Clock = std::chrono::steady_clock;

static const char* const s_packFolder = "Cache\\Vulkan";
static const char* const s_packFile = "Cache\\Vulkan\\Shaders.pack";
/// There when the next start is to make the pack again.
static const char* const s_againFile = "Cache\\Vulkan\\Shaders.again";

/// No window before this many milliseconds, nor when the rest should take less.
static constexpr uint32_t WINDOW_DELAY_MS = 300;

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
    /// Null for a program an extension gives.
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

/// The start of a .bls file.
struct ShaderFileHeader {
    static constexpr uint32_t MAGIC = 0x47585348;
    static constexpr uint32_t VERSION = 0x10003;

    uint32_t magic;
    uint32_t version;
    uint32_t count;
};

/**
 * Cuts a .bls file into its programs: its header, then for each permutation 12 bytes, the size of its code and the code,
 * padded to 4 bytes (CGxShader::Load).
 *
 * @param whole  told whether the file holds what its header says and nothing else; may be null
 * @return false when IShaderLoad refuses the file and tries the next profile
 */
static bool ReadPrograms(const ShaderFile* file, const uint8_t* bytes, size_t size, bool pixel, std::vector<ShaderProgram>& programs, bool* whole) {
    ShaderFileHeader header;

    if (size < sizeof(header)) {
        return false;
    }

    memcpy(&header, bytes, sizeof(header));

    if (header.magic != ShaderFileHeader::MAGIC || header.version != ShaderFileHeader::VERSION) {
        return false;
    }

    size_t at = sizeof(header);
    uint32_t count = 0;

    for (; at + 16 <= size; count++) {
        uint32_t codeSize;
        memcpy(&codeSize, bytes + at + 12, sizeof(codeSize));

        if (codeSize > size - at - 16) {
            break;
        }

        at += 16;

        if (codeSize) {
            programs.push_back({ file, count, bytes + at, codeSize, pixel });
        }

        at += (static_cast<size_t>(codeSize) + 3) & ~static_cast<size_t>(3);
    }

    if (whole) {
        *whole = count == header.count && at >= size;
    }

    return true;
}

static void ReadShaders(const ShaderNames& names, const ProgressWindow& window, GameShaders& shaders) {
    std::vector<ShaderProgram> programs;

    for (uint32_t folder = 0; folder < 2; folder++) {
        const bool pixel = s_folders[folder].target == GxSh_Pixel;

        for (const std::string& name : names.names[folder]) {
            if (window.Cancelled()) {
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

                if (ReadPrograms(file.get(), file->bytes.data(), file->bytes.size(), pixel, programs, nullptr)) {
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
    /// What stays, above the line that changes.
    const char* explanation;
    const char* reading;
    /// The programs done, then all of them.
    const char* count;
    /// The programs done, the files begun, then all the files: the programs of a file are counted when it is read.
    const char* countByFile;
    /// In place of the explanation while another client of the game does the work, then the files it has done and all of them.
    const char* otherClient;
    const char* fileCount;
    const char* cancel;
};

static const SetupTexts s_english = {
    "Preparing the shaders for Vulkan\nThis is only done once. The game starts right after.\n",
    "Reading the game\xE2\x80\x99s files\xE2\x80\xA6",
    "%u of %u shaders",
    "%u shaders, file %u of %u",
    "Preparing the shaders for Vulkan\nAnother window of the game is doing it. This one starts right after.\n",
    "File %u of %u",
    "Cancel",
};

static const SetupTexts s_french = {
    "Pr\xC3\xA9paration des shaders pour Vulkan\nCette op\xC3\xA9ration n\xE2\x80\x99" "a lieu qu\xE2\x80\x99une seule fois. Le jeu d\xC3\xA9marre juste apr\xC3\xA8s.\n",
    "Lecture des fichiers du jeu\xE2\x80\xA6",
    "%u shaders sur %u",
    "%u shaders, fichier %u sur %u",
    "Pr\xC3\xA9paration des shaders pour Vulkan\nUne autre fen\xC3\xAAtre du jeu s\xE2\x80\x99" "en occupe. Celle-ci d\xC3\xA9marre juste apr\xC3\xA8s.\n",
    "Fichier %u sur %u",
    "Annuler",
};

/**
 * The window of the start, made by the first job that has work: a start that has none makes no window.
 */
class SetupWindow {
    public:
    explicit SetupWindow(const SetupTexts& texts) : m_texts(texts) {}

    const SetupTexts& Texts() const { return this->m_texts; }

    ProgressWindow& Get() {
        if (!this->m_window) {
            this->m_window.reset(new ProgressWindow({ .message = std::string(this->m_texts.explanation) + this->m_texts.reading, .cancelLabel = this->m_texts.cancel, .canCancel = true, .delay = WINDOW_DELAY_MS }));
        }

        return *this->m_window;
    }

    /// False without a window too.
    bool Cancelled() const { return this->m_window && this->m_window->Cancelled(); }
    bool Shown() const { return this->m_window && this->m_window->Shown(); }
    /// The window, when the player has seen it. The last call.
    std::unique_ptr<ProgressWindow> Take() { return this->Shown() ? std::move(this->m_window) : nullptr; }

    private:
    const SetupTexts& m_texts;
    std::unique_ptr<ProgressWindow> m_window;
};

/**
 * What is done of the programs, and what the window shows of it.
 */
class SetupProgress {
    public:
    explicit SetupProgress(SetupWindow& window) : m_texts(window.Texts()), m_window(&window.Get()) {}

    /// The programs are read, all are still to do.
    void Start(uint32_t total) {
        std::lock_guard<std::mutex> lock(this->m_lock);
        this->m_total = total;
        this->Show();
    }

    void Step() {
        std::lock_guard<std::mutex> lock(this->m_lock);
        this->m_done++;
        this->Show();
    }

    /// Once no thread is left that calls Step.
    uint32_t Done() const { return this->m_done; }
    const ProgressWindow& Window() const { return *this->m_window; }

    private:
    void Show() {
        char line[128];
        snprintf(line, sizeof(line), this->m_texts.count, this->m_done, this->m_total);
        this->m_window->Update(this->m_done, this->m_total, (std::string(this->m_texts.explanation) + line).c_str());
    }

    const SetupTexts& m_texts;
    std::mutex m_lock;
    uint32_t m_done = 0;
    uint32_t m_total = 0;
    ProgressWindow* m_window;
};

// The job.

struct Refusal {
    const ShaderProgram* program;
    std::string error;
};

bool ReadsBones(const Translation& translation) {
    static_assert(GXVK_BONE_REGISTER + GXVK_BONE_ROWS < 64);
    constexpr uint64_t BONE = static_cast<uint64_t>((1u << GXVK_BONE_ROWS) - 1) << GXVK_BONE_REGISTER;
    constexpr uint64_t LATER = ~0ull << (GXVK_BONE_REGISTER + GXVK_BONE_ROWS);
    const std::array<uint64_t, 4>& reads = translation.floatReads;
    const bool other = (reads[0] & LATER) || reads[1] || reads[2] || (reads[3] & ((1ull << (GXVK_BONE_REGISTERS_END - 192)) - 1));
    return !other && (translation.floatRows == GXVK_FLOAT_REGISTERS || (reads[0] & BONE) == BONE);
}

/**
 * Translates a program with each of the options its draws ask for: a pixel program with and without the alpha test, a vertex
 * program that can draw a model with its bones in the registers and in the bone buffer. The few vertex programs drawn with a
 * clip plane are translated at their first draw.
 *
 * @param translate  gives the translation for some options, or null when the program is refused
 * @return false when it is refused
 */
template <typename T>
static bool TranslateVariants(bool pixel, T&& translate) {
    const Translation* first = translate(TranslateOptions{ .alphaTest = pixel });

    if (!first) {
        return false;
    }

    if (pixel) {
        return translate(TranslateOptions{}) != nullptr;
    }

    return !ReadsBones(*first) || translate(TranslateOptions{ .bones = true }) != nullptr;
}

/**
 * Translates all programs, on every processor the client may use but one.
 *
 * @return the number of threads
 */
static uint32_t TranslateShaders(const std::vector<ShaderProgram>& programs, ShaderPack& pack, SetupProgress& progress, std::vector<Refusal>& refusals) {
    std::atomic<size_t> next = 0;
    std::mutex refusalLock;

    auto work = [&]() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);

        for (size_t i = next++; i < programs.size() && !progress.Window().Cancelled(); i = next++) {
            const ShaderProgram& program = programs[i];
            std::string error;

            const bool done = TranslateVariants(program.pixel, [&](const TranslateOptions& options) {
                return pack.Add(program.code, program.size, options, &error);
            });

            if (!done) {
                std::lock_guard<std::mutex> lock(refusalLock);
                refusals.push_back({ &program, error });
            }

            progress.Step();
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

/**
 * Where the pack is in the life of the client. An extension may ask for it before PrepareShaders and from any thread.
 */
struct Setup {
    std::mutex lock;
    bool opened = false;
    ShaderPack::State state = ShaderPack::State::Missing;
    /// PrepareShaders has begun: what is asked from now on is for the next start.
    bool prepared = false;
    /// The pack is to be made again: by PrepareShaders, and once it has begun, by the next start.
    bool again = false;
    bool made = false;
};

static Setup s_setup;

/// Opens the pack, the first time.
static ShaderPack::State OpenPack() {
    std::lock_guard<std::mutex> lock(s_setup.lock);

    if (!s_setup.opened) {
        s_setup.opened = true;
        s_setup.state = GetShaderPack().Open(s_packFile);
        s_setup.again |= OsFileExists(s_againFile) != 0;
    }

    return s_setup.state;
}

/// @return whether the pack is to be made again, asked during this start or the one before
static bool BeginSetup() {
    std::lock_guard<std::mutex> lock(s_setup.lock);
    s_setup.prepared = true;
    const bool again = s_setup.again;
    s_setup.again = false;
    return again;
}

/// The pack was made: the demand of an earlier start is met once it is written, one that came meanwhile stays.
static void EndSetup(bool written) {
    std::lock_guard<std::mutex> lock(s_setup.lock);
    s_setup.made = true;

    if (written && !s_setup.again) {
        OsDeleteFile(s_againFile);
    }
}

/// The older programs: the pack of the archives.
static void PrepareOlderShaders(SetupWindow& setupWindow) {
    ShaderPack& pack = GetShaderPack();
    const Clock::time_point start = Clock::now();
    const ShaderPack::State state = OpenPack();
    const bool again = BeginSetup();

    if (state == ShaderPack::State::Ready && !again) {
        CGxDevice::Log("Shader pack: %u modules, %.1f MB, opened in %.2f ms", pack.Count(), pack.Bytes() / 1048576.0, MsSince(start));

        // What an extension added before this.
        SaveShaders();
        return;
    }

    if (again) {
        pack.StartAgain();
    }

    CGxDevice::Log("Shader pack: %s, it is made from the game's archives", state == ShaderPack::State::Missing ? "none yet" : state == ShaderPack::State::Damaged ? "damaged" : state == ShaderPack::State::OtherVersion ? "made by another version" : "asked for again");

    SetupProgress progress(setupWindow);
    const ProgressWindow& window = progress.Window();

    ShaderNames names;
    ListShaders(names);
    const double listed = MsSince(start);

    GameShaders shaders;
    ReadShaders(names, window, shaders);
    const double read = MsSince(start);
    progress.Start(static_cast<uint32_t>(shaders.programs.size()));

    std::vector<Refusal> refusals;
    const uint32_t threads = TranslateShaders(shaders.programs, pack, progress, refusals);
    const double translated = MsSince(start);

    for (const Refusal& refusal : refusals) {
        CGxDevice::Log("Shader pack: %s, permutation %u, cannot be translated: %s", refusal.program->file->name.c_str(), refusal.program->permutation, refusal.error.c_str());
    }

    OsCreateDirectory(s_packFolder, 1);

    const bool written = pack.Save();

    if (!written) {
        CGxDevice::Log("Shader pack: %s cannot be written, the next start makes it again", s_packFile);
    }

    EndSetup(written);
    const double saved = MsSince(start);
    CGxDevice::Log("Shader pack: %u files, %u of %u programs done, %u refused, %u modules, %.1f MB%s", static_cast<uint32_t>(shaders.files.size()), progress.Done(), static_cast<uint32_t>(shaders.programs.size()), static_cast<uint32_t>(refusals.size()), pack.Count(), pack.Bytes() / 1048576.0, window.Cancelled() ? ", stopped by the player" : "");
    CGxDevice::Log("Shader pack: made in %.0f ms: names %.0f, files %.0f, translation %.0f on %u threads, writing %.0f; window %s", saved, listed, read - listed, translated - read, threads, saved - translated, window.Shown() ? "shown" : "not needed");
}

/**
 * The newer programs, of the files the player has: all of them, with the same window.
 *
 * Debug feature: the environment variable WOW_VK_SETUP_STOP holds a number of milliseconds after which the work stops as if
 * the player had cancelled it.
 */
static void PrepareNewerShaders(SetupWindow& setupWindow) {
    const SetupTexts& texts = setupWindow.Texts();
    const char* const stop = getenv("WOW_VK_SETUP_STOP");
    const double stopMs = stop ? atof(stop) : 0.0;
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

    const auto show = [&](const ProgramSetup::Progress& progress) {
        // Before the files are known: the window is there, with a bar that has no total yet.
        if (!progress.totalBytes) {
            setupWindow.Get().Update(0, 0, (std::string(texts.explanation) + texts.reading).c_str());
            return;
        }

        char line[128];

        if (progress.waiting) {
            snprintf(line, sizeof(line), texts.fileCount, progress.files, progress.totalFiles);
        } else {
            snprintf(line, sizeof(line), texts.countByFile, progress.programs, progress.files, progress.totalFiles);
        }

        // In units the bar can count: the bytes of the files whose programs are done.
        setupWindow.Get().Update(static_cast<uint32_t>(progress.doneBytes >> 8), static_cast<uint32_t>(std::max<uint64_t>(progress.totalBytes >> 8, 1)),
            (std::string(progress.waiting ? texts.otherClient : texts.explanation) + line).c_str());
    };

    const ProgramSetup::Result result = PreparePlayerPrograms([&] { return setupWindow.Cancelled() || (stop && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() >= stopMs); }, show);

    if ((result.outcome != ProgramSetup::Outcome::NoFiles && result.outcome != ProgramSetup::Outcome::AllThere) || result.waitedMs > 0.0) {
        CGxDevice::Log("Program pack: window %s", setupWindow.Shown() ? "shown" : "not needed");
    }
}

std::unique_ptr<ProgressWindow> PrepareShaders(const char* locale) {
    SetupWindow window(locale && !_stricmp(locale, "frFR") ? s_french : s_english);
    PrepareOlderShaders(window);

    // For a player who cancelled too: the pack is opened and compared with the files, so that what it holds is used; only
    // the translation is left out.
    PrepareNewerShaders(window);
    return window.Take();
}

void SaveShaders() {
    // The player may empty the Cache folder while the game runs.
    OsCreateDirectory(s_packFolder, 1);

    if (!GetShaderPack().Save()) {
        CGxDevice::Log("Shader pack: %s cannot be written", s_packFile);
    }
}

void CloseShaders() {
    SaveShaders();
    ClosePlayerPrograms();
    std::lock_guard<std::mutex> lock(s_setup.lock);
    GetShaderPack().Close();
    s_setup.opened = false;
    s_setup.prepared = false;
    s_setup.again = false;
    s_setup.made = false;
}

ShadersAgain MakeShadersAgain() {
    std::lock_guard<std::mutex> lock(s_setup.lock);

    if (s_setup.prepared) {
        OsCreateDirectory(s_packFolder, 1);

        if (!WriteWholeFile(s_againFile, s_packFile, strlen(s_packFile))) {
            return ShadersAgain::No;
        }
    }

    s_setup.again = true;
    return s_setup.prepared ? ShadersAgain::NextStart : ShadersAgain::ThisStart;
}

ShadersHeld DescribeShaders() {
    ShadersHeld held;
    held.ready = OpenPack() == ShaderPack::State::Ready;
    const ShaderPack::Contents contents = GetShaderPack().Describe();
    held.programs = contents.programs;
    held.modules = contents.modules;
    held.refused = contents.refused;
    held.added = contents.added;
    held.bytes = contents.bytes;
    std::lock_guard<std::mutex> lock(s_setup.lock);
    held.ready |= s_setup.made;
    held.made = s_setup.made;
    held.again = s_setup.again;
    return held;
}

ShadersAdded AddShaders(const uint8_t* bytes, size_t size, const std::function<void(uint32_t permutation, const char* why)>& refused, const std::function<bool()>& stop) {
    uint32_t kind = 0;

    if (size < sizeof(kind)) {
        return ShadersAdded::NotShaders;
    }

    memcpy(&kind, bytes, sizeof(kind));
    std::vector<ShaderProgram> programs;

    if (kind == ShaderFileHeader::MAGIC) {
        bool whole = false;

        if (!ReadPrograms(nullptr, bytes, size, false, programs, &whole) || !whole || programs.empty()) {
            return ShadersAdded::NotShaders;
        }
    } else if (kind >> 16 == 0xFFFE || kind >> 16 == 0xFFFF) {
        if (size > UINT32_MAX) {
            return ShadersAdded::NotShaders;
        }

        programs.push_back({ nullptr, 0, bytes, static_cast<uint32_t>(size), false });
    } else {
        return ShadersAdded::NotShaders;
    }

    OpenPack();
    ShaderPack& pack = GetShaderPack();
    ShadersAdded result = ShadersAdded::All;
    Translation translation;

    for (const ShaderProgram& program : programs) {
        if (stop()) {
            return ShadersAdded::Stopped;
        }

        std::string error;
        bool done = false;

        if (program.size > SHADER_CODE_LIMIT) {
            error = "larger than any program of the game";
        } else {
            // Its first word names the stage. One that is neither is refused with either set of options.
            const bool pixel = program.size >= 4 && program.code[2] == 0xFF && program.code[3] == 0xFF;
            done = TranslateVariants(pixel, [&](const TranslateOptions& options) {
                return pack.Want(program.code, program.size, options, translation, &error) ? &translation : nullptr;
            });
        }

        if (!done) {
            result = ShadersAdded::Some;
            refused(program.permutation, error.c_str());
        }
    }

    return result;
}

} // namespace GxVk
