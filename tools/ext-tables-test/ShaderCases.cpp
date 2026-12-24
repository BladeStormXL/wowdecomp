// The table "shaders": the pack over a few starts of the client, with programs written here.
#include <windows.h>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <thread>
#include <vector>
#include "engine/graphics/device/vulkan/ShaderSetup.h"
#include "game/extensions/Common.h"
#include "tools/ext-tables-test/Checks.h"

using Code = std::vector<uint32_t>;

static const ext_shaders_api& s_api = ExtensionTables::g_shaders;

static const char* const s_pack = "Cache\\Vulkan\\Shaders.pack";
static const char* const s_again = "Cache\\Vulkan\\Shaders.again";

// ps_2_0: mov oC0, c<number>.
static Code PixelProgram(uint32_t number) {
    return { 0xFFFF0200, 0x02000001, 0x800F0800, 0xA0E40000 | number, 0x0000FFFF };
}

// vs_2_0: dcl_position v0; dp4 oPos.x, v0, c<first> and the two rows after it.
static Code VertexProgram(uint32_t first) {
    return { 0xFFFE0200, 0x0200001F, 0x80000000, 0x900F0000,
        0x03000009, 0xC0010000, 0x90E40000, 0xA0E40000 | first,
        0x03000009, 0xC0020000, 0x90E40000, 0xA0E40000 | (first + 1),
        0x03000009, 0xC0040000, 0x90E40000, 0xA0E40000 | (first + 2), 0x0000FFFF };
}

static std::vector<uint8_t> Bls(const std::vector<Code>& programs) {
    Code words = { 0x47585348, 0x10003, static_cast<uint32_t>(programs.size()) };

    for (const Code& program : programs) {
        words.insert(words.end(), { 0, 0, 0, static_cast<uint32_t>(program.size() * 4) });
        words.insert(words.end(), program.begin(), program.end());
    }

    std::vector<uint8_t> bytes(words.size() * 4);
    memcpy(bytes.data(), words.data(), bytes.size());
    return bytes;
}

static void Write(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

static std::string Read(const char* path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

struct Refusals {
    std::vector<uint32_t> permutations;
    std::string last;
};

static void OnRefused(void* user, uint32_t permutation, const char* why) {
    static_cast<Refusals*>(user)->permutations.push_back(permutation);
    static_cast<Refusals*>(user)->last = why;
}

static int Add(const std::vector<uint8_t>& bytes, Refusals* refusals = nullptr) {
    return s_api.add(bytes.data(), static_cast<uint32_t>(bytes.size()), refusals ? OnRefused : nullptr, refusals);
}

static int Add(const Code& code, Refusals* refusals = nullptr) {
    return s_api.add(code.data(), static_cast<uint32_t>(code.size() * 4), refusals ? OnRefused : nullptr, refusals);
}

static ext_shaders_info Info() {
    ext_shaders_info info = {};
    info.struct_size = sizeof(info);
    CHECK(s_api.info(&info) == 1);
    return info;
}

static bool Holds(uint32_t flags, uint32_t programs, uint32_t modules, uint32_t added) {
    const ext_shaders_info info = Info();

    if (info.flags != flags || info.programs != programs || info.modules != modules || info.added != added) {
        printf("    flags %u programs %u modules %u refused %u added %u bytes %llu\n", info.flags, info.programs, info.modules, info.refused, info.added, static_cast<unsigned long long>(info.bytes));
        return false;
    }

    return true;
}

void ShaderCases() {
    // Of the game: a pixel program and a vertex one that draws no model, two modules and one.
    Write("archive.MPQ\\Shaders\\Pixel\\ps_3_0\\Test.bls", Bls({ PixelProgram(1) }));
    Write("archive.MPQ\\Shaders\\Vertex\\vs_3_0\\Test.bls", Bls({ VertexProgram(2), VertexProgram(2) }));
    // A folder that stands for an archive names its files as an archive does.
    std::ofstream("archive.MPQ\\(listfile)", std::ios::binary) << "Shaders\\Pixel\\ps_3_0\\Test.bls\r\nShaders\\Vertex\\vs_3_0\\Test.bls\r\nExtension\\Own.bls\r\n";
    // Not in the folder of a profile: the client does not make it by itself.
    Write("archive.MPQ\\Extension\\Own.bls", Bls({ PixelProgram(3), VertexProgram(31), {} }));

    // What the DLL added when it started goes.
    GxVk::CloseShaders();
    std::filesystem::remove(s_pack);

    Case("shaders: the first start, with programs added before the pack is made");
    {
        CHECK(Holds(0, 0, 0, 0));
        // A model's rows: with the bones in registers and in the buffer.
        CHECK(Add(VertexProgram(31)) == EXT_SHADERS_ADDED);
        CHECK(Holds(0, 1, 2, 2));
        CHECK(Add(VertexProgram(31)) == EXT_SHADERS_ADDED && Info().modules == 2);
        CHECK(s_api.add_file("Extension\\Own.bls", nullptr, nullptr) == EXT_SHADERS_ADDED);
        CHECK(Holds(0, 2, 4, 4));
        GxVk::PrepareShaders("enUS");
        CHECK(Holds(EXT_SHADERS_READY | EXT_SHADERS_MADE, 4, 7, 0));
        CHECK(Info().bytes == std::filesystem::file_size(s_pack));
        GxVk::CloseShaders();
    }

    const std::string first = Read(s_pack);

    Case("shaders: the next start finds the pack, and what was added in it");
    {
        CHECK(Add(PixelProgram(3)) == EXT_SHADERS_ADDED && s_api.add_file("extension/own.bls", nullptr, nullptr) == EXT_SHADERS_ADDED);
        GxVk::PrepareShaders("enUS");
        CHECK(Holds(EXT_SHADERS_READY, 4, 7, 0));
        CHECK(Add(PixelProgram(4)) == EXT_SHADERS_ADDED);
        CHECK(Holds(EXT_SHADERS_READY, 5, 9, 2) && Read(s_pack) == first);
        GxVk::CloseShaders();
        CHECK(Read(s_pack) != first);
    }

    Case("shaders: made again at this start, without what nobody added");
    {
        CHECK(s_api.add_file("Extension\\Own.bls", nullptr, nullptr) == EXT_SHADERS_ADDED);
        CHECK(s_api.rebuild() == EXT_SHADERS_THIS_START && Holds(EXT_SHADERS_READY | EXT_SHADERS_AGAIN, 5, 9, 0));
        GxVk::PrepareShaders("frFR");
        CHECK(Holds(EXT_SHADERS_READY | EXT_SHADERS_MADE, 4, 7, 0) && Read(s_pack) == first);

        Case("shaders: made again at the next start");
        // The pack in use does not change.
        CHECK(s_api.rebuild() == EXT_SHADERS_NEXT_START && s_api.rebuild() == EXT_SHADERS_NEXT_START);
        CHECK(Holds(EXT_SHADERS_READY | EXT_SHADERS_MADE | EXT_SHADERS_AGAIN, 4, 7, 0) && Read(s_pack) == first && std::filesystem::exists(s_again));
        CHECK(Add(PixelProgram(5)) == EXT_SHADERS_ADDED);
        GxVk::CloseShaders();
        CHECK(Holds(EXT_SHADERS_READY | EXT_SHADERS_AGAIN, 5, 9, 0));
        GxVk::PrepareShaders("enUS");
        // The two programs of the archives alone.
        CHECK(Holds(EXT_SHADERS_READY | EXT_SHADERS_MADE, 2, 3, 0) && !std::filesystem::exists(s_again));
        const std::string alone = Read(s_pack);
        GxVk::CloseShaders();
        GxVk::PrepareShaders("enUS");
        CHECK(Holds(EXT_SHADERS_READY, 2, 3, 0) && Read(s_pack) == alone);
    }

    Case("shaders: wrong and damaged programs");
    {
        Refusals refusals;
        std::vector<uint8_t> file = Bls({ PixelProgram(6), VertexProgram(7) });
        ext_shaders_info info = {};
        info.struct_size = sizeof(info) - 1;
        CHECK(!s_api.info(nullptr) && !s_api.info(&info));
        CHECK(s_api.add(nullptr, 100, OnRefused, &refusals) == EXT_SHADERS_NOTHING && s_api.add(file.data(), 0, OnRefused, &refusals) == EXT_SHADERS_NOTHING);
        CHECK(s_api.add_file(nullptr, OnRefused, &refusals) == EXT_SHADERS_NOTHING && s_api.add_file("", OnRefused, &refusals) == EXT_SHADERS_NOTHING);
        CHECK(s_api.add_file("Extension\\None.bls", OnRefused, &refusals) == EXT_SHADERS_NOT_FOUND);
        CHECK(s_api.add(file.data(), 0xFFFFFFFF, OnRefused, &refusals) == EXT_SHADERS_TOO_LARGE);
        CHECK(s_api.add("text that is no shader", 22, OnRefused, &refusals) == EXT_SHADERS_NOT_SHADERS);

        // Cut anywhere, a file is refused whole.
        for (uint32_t size = 1; size < file.size(); size++) {
            CHECK(s_api.add(file.data(), size, OnRefused, &refusals) == EXT_SHADERS_NOT_SHADERS);
        }

        // Counts and sizes that lie.
        for (const uint32_t lie : { 0u, 1u, 3u, 0x7FFFFFFFu, 0xFFFFFFFFu }) {
            std::vector<uint8_t> wrong = file;
            memcpy(wrong.data() + 8, &lie, 4);
            CHECK(Add(wrong, &refusals) == EXT_SHADERS_NOT_SHADERS);
            wrong = file;
            memcpy(wrong.data() + 24, &lie, 4);
            CHECK(Add(wrong, &refusals) == EXT_SHADERS_NOT_SHADERS);
        }

        CHECK(Add(Bls({})) == EXT_SHADERS_NOT_SHADERS && Add(Bls({ {}, {} })) == EXT_SHADERS_NOT_SHADERS);
        CHECK(refusals.permutations.empty() && Holds(EXT_SHADERS_READY, 2, 3, 0));

        // One program of three is damaged: it is told, the others are added.
        Code damaged = PixelProgram(8);
        damaged.pop_back();
        CHECK(Add(Bls({ PixelProgram(6), damaged, VertexProgram(7) }), &refusals) == EXT_SHADERS_REFUSED);
        CHECK(refusals.permutations == std::vector<uint32_t>({ 1 }) && refusals.last == "no end token");
        CHECK(Info().refused == 1);
        // It is told again, and without a function to tell nothing breaks.
        CHECK(Add(damaged, &refusals) == EXT_SHADERS_REFUSED && refusals.permutations.size() == 2 && Add(damaged) == EXT_SHADERS_REFUSED);
        CHECK(Add(Code { 0xFFFF0900, 0x0000FFFF }, &refusals) == EXT_SHADERS_REFUSED);
        printf("    %s\n", refusals.last.c_str());
        Code large = PixelProgram(0);
        large.insert(large.begin() + 1, EXT_SHADERS_CODE_MAX / 4, 0);
        CHECK(Add(large, &refusals) == EXT_SHADERS_REFUSED);
        printf("    %s\n", refusals.last.c_str());
    }

    Case("shaders: bytes changed at random");
    {
        std::mt19937 random(12340);
        const std::vector<uint8_t> file = Bls({ PixelProgram(6), VertexProgram(7), VertexProgram(31) });
        int results[7] = {};

        for (int i = 0; i < 20000; i++) {
            std::vector<uint8_t> wrong = file;

            for (uint32_t change = random() % 6 + 1; change; change--) {
                wrong[random() % wrong.size()] = static_cast<uint8_t>(random());
            }

            results[Add(wrong)]++;
        }

        printf("    added %d, refused %d, not shaders %d\n", results[EXT_SHADERS_ADDED], results[EXT_SHADERS_REFUSED], results[EXT_SHADERS_NOT_SHADERS]);
        CHECK(results[EXT_SHADERS_ADDED] + results[EXT_SHADERS_REFUSED] + results[EXT_SHADERS_NOT_SHADERS] == 20000);
    }

    Case("shaders: added, read and asked for by several threads while the pack is made");
    {
        GxVk::CloseShaders();
        CHECK(s_api.rebuild() == EXT_SHADERS_THIS_START);
        std::vector<std::thread> threads;
        std::atomic<bool> stop = false;
        std::atomic<int> wrong = 0;

        for (uint32_t i = 0; i < 6; i++) {
            threads.emplace_back([&, i] {
                for (uint32_t number = 0; number < 200 || !stop; number++) {
                    wrong += Add(PixelProgram(number % 200)) != EXT_SHADERS_ADDED;
                    ext_shaders_info info = {};
                    info.struct_size = sizeof(info);
                    wrong += s_api.info(&info) != 1;

                    if (!i && number == 100) {
                        wrong += s_api.rebuild() == 0;
                    }
                }
            });
        }

        GxVk::PrepareShaders("enUS");
        GxVk::SaveShaders();
        stop = true;

        for (std::thread& thread : threads) {
            thread.join();
        }

        // The 200 programs, of which the archives have one, and the vertex program of the archives.
        CHECK(!wrong && Info().programs == 201 && Info().modules == 401);
        GxVk::CloseShaders();
        GxVk::PrepareShaders("enUS");
        const ext_shaders_info info = Info();
        CHECK((info.flags & EXT_SHADERS_READY) && (info.programs == 201 || (info.flags & EXT_SHADERS_MADE)));
        GxVk::CloseShaders();
    }
}
