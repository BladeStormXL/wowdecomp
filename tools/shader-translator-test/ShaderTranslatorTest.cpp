// Translates every program of the game's .bls files to SPIR-V, with each of its options (the alpha test of a pixel program,
// one or all the clip planes of a vertex program, the bone buffer), and validates each module for Vulkan 1.3. Before them come
// a few programs written here for what the game's own do not show: the malformed ones, that must be refused, and the defaults.
//
//   ShaderTranslatorTest [--dump <folder>] [--spirv-tools <SPIRV-Tools-shared.dll>] <.bls files or folders>
//
// Returns 0 when every program is translated and every module is valid. A program that is refused counts apart when the client
// never loads it, because the folder of a higher profile has the same file.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <windows.h>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/shader-translator/Fixed.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/shader-translator/Translator.h"

namespace {

namespace fs = std::filesystem;

/**
 * The validator of SPIRV-Tools, through its C interface (libspirv.h).
 */
class Validator {
    public:
    explicit Validator(const std::string& path) {
        HMODULE module = LoadLibraryA(path.c_str());

        if (!module) {
            return;
        }

        this->m_create = reinterpret_cast<void* (*)(int)>(GetProcAddress(module, "spvContextCreate"));
        this->m_validate = reinterpret_cast<int (*)(void*, const uint32_t*, size_t, Diagnostic**)>(GetProcAddress(module, "spvValidateBinary"));
        this->m_destroyDiagnostic = reinterpret_cast<void (*)(Diagnostic*)>(GetProcAddress(module, "spvDiagnosticDestroy"));

        if (this->m_create && this->m_validate && this->m_destroyDiagnostic) {
            // SPV_ENV_VULKAN_1_3.
            this->m_context = this->m_create(25);
        }
    }

    bool Available() const { return this->m_context != nullptr; }

    bool Validate(const uint32_t* words, size_t count, std::string& message) const {
        Diagnostic* diagnostic = nullptr;
        const bool valid = this->m_validate(this->m_context, words, count, &diagnostic) == 0;
        message = diagnostic && diagnostic->error ? diagnostic->error : "";
        this->m_destroyDiagnostic(diagnostic);
        return valid;
    }

    private:
    /// spv_diagnostic_t.
    struct Diagnostic {
        size_t line;
        size_t column;
        size_t index;
        char* error;
        bool isTextSource;
    };

    void* (*m_create)(int) = nullptr;
    int (*m_validate)(void*, const uint32_t*, size_t, Diagnostic**) = nullptr;
    void (*m_destroyDiagnostic)(Diagnostic*) = nullptr;
    void* m_context = nullptr;
};

struct Program {
    std::string name;
    std::vector<uint8_t> code;
};

/**
 * The programs of a .bls file, one for each permutation: "HSXG", the version, a word, then for each a header of three words,
 * the size of its code and the code, padded to 4 bytes.
 */
bool ReadBls(const fs::path& path, const std::string& name, std::vector<Program>& programs) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    const uint8_t header[] = { 'H', 'S', 'X', 'G', 3, 0, 1, 0 };

    if (bytes.size() < 12 || std::memcmp(bytes.data(), header, sizeof(header)) != 0) {
        return false;
    }

    size_t at = 12;

    for (uint32_t i = 0; at + 16 <= bytes.size(); i++) {
        uint32_t size;
        std::memcpy(&size, bytes.data() + at + 12, 4);
        at += 16;

        if (size > bytes.size() - at) {
            return false;
        }

        Program program;
        program.name = name + "#" + std::to_string(i);
        program.code.assign(bytes.begin() + at, bytes.begin() + at + size);
        programs.push_back(std::move(program));
        at += (size + 3) & ~3u;
    }

    return at >= bytes.size();
}

/// "vs_3_0"; empty for a program in another language (the ones for OpenGL).
std::string Profile(const std::vector<uint8_t>& code) {
    uint32_t version = 0;

    if (code.size() >= 4) {
        std::memcpy(&version, code.data(), 4);
    }

    const uint32_t kind = version >> 16;

    if (kind != 0xFFFE && kind != 0xFFFF) {
        return "";
    }

    return std::string(kind == 0xFFFE ? "vs_" : "ps_") + std::to_string((version >> 8) & 0xFF) + "_" + std::to_string(version & 0xFF);
}

/// The path of a file in lower case; that of a permutation without its number.
std::string FileKey(const std::string& name) {
    std::string key = name.substr(0, name.find('#'));
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    return key;
}

/**
 * Tells whether the client takes a file of the same name from the folder of a higher profile: it tries them from shader model
 * 3 down (CGxDevice::IShaderLoad), and stops at the first file it can read.
 *
 * @param files the keys of the files that can be read
 */
bool Superseded(const std::string& name, const std::set<std::string>& files) {
    static const std::string profiles[] = { "/ps_3_0/", "/ps_2_0/", "/ps_1_4/", "/ps_1_1/" };
    const std::string key = FileKey(name);

    for (size_t i = 0; i < std::size(profiles); i++) {
        const size_t at = key.find(profiles[i]);

        if (at != std::string::npos) {
            return std::any_of(profiles, profiles + i, [&](const std::string& higher) { return files.count(std::string(key).replace(at, higher.size(), higher)) != 0; });
        }
    }

    return false;
}

struct Counts {
    uint32_t programs = 0;
    uint32_t unique = 0;
    uint32_t refused = 0;
    uint32_t modules = 0;
    uint32_t invalid = 0;
    double totalUs = 0.0;
    double worstUs = 0.0;
};

struct Case {
    const char* name;
    std::vector<uint32_t> tokens;
    /// The program is malformed: it must be refused.
    bool refused;
    /// An instruction its SPIR-V must have, or 0.
    spv::Op expected;
};

constexpr uint32_t VS_2_0 = 0xFFFE0200;
constexpr uint32_t VS_3_0 = 0xFFFE0300;
constexpr uint32_t PS_3_0 = 0xFFFF0300;
constexpr uint32_t END = 0x0000FFFF;

/**
 * What a module stores in COLOR0, an output at location 0: true for the constant (1, 1, 1, 1).
 */
bool StoresWhite(const std::vector<uint32_t>& spirv) {
    std::map<uint32_t, bool> white;
    std::set<uint32_t> ones;
    std::set<uint32_t> outputs;
    std::set<uint32_t> color;

    for (size_t at = 5; at < spirv.size(); at += std::max<uint32_t>(spirv[at] >> 16, 1)) {
        const uint32_t* word = &spirv[at];
        const uint32_t count = word[0] >> 16;

        switch (static_cast<spv::Op>(word[0] & 0xFFFF)) {
            case spv::Op::OpDecorate:
                if (word[2] == static_cast<uint32_t>(spv::Decoration::Location) && word[3] == GXVK_VARYING_COLOR0) {
                    color.insert(word[1]);
                }
                break;
            case spv::Op::OpVariable:
                if (word[3] == static_cast<uint32_t>(spv::StorageClass::Output)) {
                    outputs.insert(word[2]);
                }
                break;
            case spv::Op::OpConstant:
                if (word[3] == 0x3F800000) {
                    ones.insert(word[2]);
                }
                break;
            case spv::Op::OpConstantComposite:
                white[word[2]] = count == 7 && std::all_of(word + 3, word + 7, [&](uint32_t part) { return ones.count(part) != 0; });
                break;
            case spv::Op::OpStore:
                if (color.count(word[1]) && outputs.count(word[1])) {
                    return white[word[2]];
                }
                break;
            default:
                break;
        }
    }

    return false;
}

bool Has(const std::vector<uint32_t>& spirv, spv::Op op) {
    for (size_t at = 5; at < spirv.size(); at += std::max<uint32_t>(spirv[at] >> 16, 1)) {
        if ((spirv[at] & 0xFFFF) == static_cast<uint32_t>(op)) {
            return true;
        }
    }

    return false;
}

/**
 * The programs written here.
 *
 * @return how many do not translate as they must
 */
uint32_t CheckCases(const Validator& validator) {
    // dcl_position v0; mov oPos, v0, or mov o0, v0 after its dcl.
    const std::vector<uint32_t> plain2 = { VS_2_0, 0x0200001F, 0x80000000, 0x900F0000, 0x02000001, 0xC00F0000, 0x90E40000, END };
    const std::vector<uint32_t> plain3 = { VS_3_0, 0x0200001F, 0x80000000, 0x900F0000, 0x0200001F, 0x80000000, 0xE00F0000, 0x02000001, 0xE00F0000, 0x90E40000, END };
    const Case cases[] = {
        { "vs_2_0 without oD0", plain2, false, spv::Op::OpNop },
        { "vs_3_0 without COLOR0", plain3, false, spv::Op::OpNop },
        { "rep of an undefined i0", { PS_3_0, 0x01000026, 0xF0E40000, 0x00000027, 0x02000001, 0x800F0800, 0xA0E40000, END }, false, spv::Op::OpLoopMerge },
        { "if of an undefined b0", { PS_3_0, 0x02000001, 0x800F0800, 0xA0E40000, 0x01000028, 0xE0E40800, 0x02000001, 0x800F0800, 0xA0E40001, 0x0000002B, END }, false, spv::Op::OpSelectionMerge },
        { "if of !b0", { PS_3_0, 0x02000001, 0x800F0800, 0xA0E40000, 0x01000028, 0xEDE40800, 0x02000001, 0x800F0800, 0xA0E40001, 0x0000002B, END }, false, spv::Op::OpLogicalNot },
        { "mov of length 0", { PS_3_0, 0x00000001, END }, true, spv::Op::OpNop },
        { "mov without its source", { PS_3_0, 0x01000001, 0x800F0800, END }, true, spv::Op::OpNop },
        { "add of one source", { PS_3_0, 0x02000002, 0x800F0800, 0xA0E40000, END }, true, spv::Op::OpNop },
        { "mov of two sources", { PS_3_0, 0x03000001, 0x800F0800, 0xA0E40000, 0xA0E40001, END }, true, spv::Op::OpNop },
        { "a destination that is no operand", { PS_3_0, 0x02000001, 0x000F0800, 0xA0E40000, END }, true, spv::Op::OpNop },
        { "ifc of one source", { PS_3_0, 0x01010029, 0xA0E40000, 0x0000002B, END }, true, spv::Op::OpNop },
        { "def of two values", { PS_3_0, 0x03000051, 0xA00F0000, 0, 0, END }, true, spv::Op::OpNop },
        { "texkill without its register", { PS_3_0, 0x00000041, END }, true, spv::Op::OpNop },
        { "a relative source without its address", { VS_3_0, 0x02000001, 0xE00F0000, 0xA0E42000, END }, true, spv::Op::OpNop },
        { "an instruction past the end", { PS_3_0, 0x0F000001, 0x800F0800, END }, true, spv::Op::OpNop },
    };
    uint32_t failures = 0;

    for (const Case& test : cases) {
        GxVk::Translation translation;
        std::string error;
        std::string message;
        const bool translated = GxVk::Translate(reinterpret_cast<const uint8_t*>(test.tokens.data()), test.tokens.size() * 4, {}, translation, &error);

        if (translated && !test.refused && !validator.Validate(translation.spirv.data(), translation.spirv.size(), message)) {
            error = "invalid: " + message;
        } else if (translated == test.refused) {
            error = translated ? "translated, though malformed" : "refused: " + error;
        } else if (translated && test.expected != spv::Op::OpNop && !Has(translation.spirv, test.expected)) {
            error = "without the instruction expected";
        } else if (translated && !translation.pixel && !StoresWhite(translation.spirv)) {
            error = "COLOR0 is not white";
        } else {
            continue;
        }

        printf("%s: %s\n", test.name, error.c_str());
        failures++;
    }

    printf("%zu programs written here, %u wrong\n", std::size(cases), failures);
    return failures;
}

/**
 * Compares what a program reads of its file with its bones in the bone buffer, and without: the same below c31 and above
 * c223, nothing between but the addresses.
 *
 * @return what is wrong, or null
 */
const char* WrongBones(const GxVk::Translation& plain, const GxVk::Translation& bones) {
    for (uint32_t i = 0; i < GXVK_FLOAT_REGISTERS; i++) {
        const bool expected = (i < GXVK_BONE_REGISTER || i >= GXVK_BONE_REGISTERS_END) && (plain.floatReads[i / 64] >> (i % 64) & 1);

        if ((bones.floatReads[i / 64] >> (i % 64) & 1) != expected) {
            return "reads other registers of the file";
        }
    }

    if (bones.floatRows != GXVK_BONE_REGISTER + 1) {
        return "reads the file past the addresses";
    }

    if (bones.inputs != plain.inputs) {
        return "reads other inputs";
    }

    return Has(bones.spirv, spv::Op::OpTypeRuntimeArray) ? nullptr : "does not read the bone buffer";
}

} // namespace

int main(int argc, char** argv) {
    std::string dump;
    std::string dll = SPIRV_TOOLS_DLL;
    std::vector<Program> programs;
    std::set<std::string> readable;
    uint32_t files = 0;
    uint32_t skipped = 0;

    for (int i = 1; i < argc; i++) {
        const std::string argument = argv[i];

        if (argument == "--dump" && i + 1 < argc) {
            dump = argv[++i];
            continue;
        }

        if (argument == "--spirv-tools" && i + 1 < argc) {
            dll = argv[++i];
            continue;
        }

        std::vector<fs::path> paths;

        if (fs::is_directory(argument)) {
            for (const fs::directory_entry& entry : fs::recursive_directory_iterator(argument)) {
                std::string extension = entry.path().extension().string();
                std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });

                if (entry.is_regular_file() && extension == ".bls") {
                    paths.push_back(entry.path());
                }
            }

            std::sort(paths.begin(), paths.end());
        } else {
            paths.push_back(argument);
        }

        for (const fs::path& path : paths) {
            files++;
            const std::string name = fs::is_directory(argument) ? path.lexically_relative(argument).generic_string() : path.filename().string();

            if (ReadBls(path, name, programs)) {
                readable.insert(FileKey(name));
            } else {
                skipped++;
            }
        }
    }

    if (programs.empty()) {
        printf("usage: ShaderTranslatorTest [--dump <folder>] [--spirv-tools <SPIRV-Tools-shared.dll>] <.bls files or folders>\n");
        return 2;
    }

    const Validator validator(dll);

    if (!validator.Available()) {
        printf("the validator cannot be loaded: %s\n", dll.c_str());
        return 2;
    }

    if (!dump.empty()) {
        fs::create_directories(dump);
    }

    std::map<std::string, Counts> counts;
    std::map<std::string, uint32_t> refusals;
    std::set<std::vector<uint8_t>> seen;
    uint32_t failures = CheckCases(validator);
    uint32_t otherLanguage = 0;
    uint32_t neverLoaded = 0;

    for (const Program& program : programs) {
        const std::string profile = Profile(program.code);

        if (profile.empty()) {
            otherLanguage++;
            continue;
        }

        Counts& count = counts[profile];
        count.programs++;

        if (!seen.insert(program.code).second) {
            continue;
        }

        count.unique++;

        std::vector<GxVk::TranslateOptions> variants(1);

        if (profile[0] == 'p') {
            variants.push_back({ .alphaTest = true });
        } else {
            variants.push_back({ .clipPlanes = 1 });
            variants.push_back({ .clipPlanes = GXVK_CLIP_PLANES });
            variants.push_back({ .bones = true });
            variants.push_back({ .clipPlanes = GXVK_CLIP_PLANES, .bones = true });
        }

        // The first variant: what the program reads without an option.
        GxVk::Translation plain;

        for (const GxVk::TranslateOptions& options : variants) {
            GxVk::Translation translation;
            std::string error;
            const auto start = std::chrono::steady_clock::now();
            const bool translated = GxVk::Translate(program.code.data(), program.code.size(), options, translation, &error);
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();

            if (!translated) {
                const bool loaded = std::any_of(programs.begin(), programs.end(), [&](const Program& other) { return other.code == program.code && !Superseded(other.name, readable); });

                if (!loaded) {
                    printf("refused, but never loaded: %s (%s): %s\n", program.name.c_str(), profile.c_str(), error.c_str());
                    neverLoaded++;
                    break;
                }

                if (refusals[profile + ": " + error]++ == 0) {
                    printf("refused: %s (%s): %s\n", program.name.c_str(), profile.c_str(), error.c_str());
                }

                count.refused++;
                break;
            }

            if (const char* wrong = options.bones ? WrongBones(plain, translation) : nullptr) {
                printf("wrong: %s, options %u: %s\n", program.name.c_str(), options.Key(), wrong);
                failures++;
            }

            if (options == GxVk::TranslateOptions()) {
                plain = translation;
            }

            count.modules++;
            count.totalUs += us;
            count.worstUs = std::max(count.worstUs, us);
            std::string message;

            if (!validator.Validate(translation.spirv.data(), translation.spirv.size(), message)) {
                printf("invalid: %s, options %u: %s\n", program.name.c_str(), options.Key(), message.c_str());
                count.invalid++;
            }

            if (!dump.empty()) {
                std::string name = program.name + "." + std::to_string(options.Key()) + ".spv";
                std::replace(name.begin(), name.end(), '/', '_');
                std::ofstream(fs::path(dump) / name, std::ios::binary).write(reinterpret_cast<const char*>(translation.spirv.data()), translation.spirv.size() * 4);
            }
        }
    }

    printf("%u files (%u of an older format, which the client does not read), %zu programs (%u in another language)\n", files, skipped, programs.size(), otherLanguage);
    printf("%-8s %9s %9s %9s %9s %9s %10s %10s\n", "profile", "programs", "distinct", "refused", "modules", "invalid", "average us", "worst us");
    Counts total;

    auto print = [](const std::string& name, const Counts& count) {
        printf("%-8s %9u %9u %9u %9u %9u %10.1f %10.1f\n", name.c_str(), count.programs, count.unique, count.refused, count.modules, count.invalid, count.modules ? count.totalUs / count.modules : 0.0, count.worstUs);
    };

    for (const auto& [profile, count] : counts) {
        print(profile, count);
        total.programs += count.programs;
        total.unique += count.unique;
        total.refused += count.refused;
        total.modules += count.modules;
        total.invalid += count.invalid;
        total.totalUs += count.totalUs;
        total.worstUs = std::max(total.worstUs, count.worstUs);
    }

    print("total", total);

    if (neverLoaded) {
        printf("%u refused that the client never loads: a higher profile has the file\n", neverLoaded);
    }

    for (const auto& [reason, count] : refusals) {
        printf("refused %u: %s\n", count, reason.c_str());
    }

    for (const std::span<const uint32_t> fixed : { GxVk::FixedVertexProgram(), GxVk::FixedPixelProgram() }) {
        std::string message;

        if (!validator.Validate(fixed.data(), fixed.size(), message)) {
            printf("invalid fixed function program: %s\n", message.c_str());
            failures++;
        }
    }

    return failures || total.refused || total.invalid ? 1 : 0;
}
