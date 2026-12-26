#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>
#include "engine/graphics/device/modern-programs/Program.h"
#include "engine/graphics/device/modern-programs/SpirvRecords.h"

namespace ModernProgramsTest {

using Bytes = std::vector<std::byte>;

/**
 * The validator of SPIRV-Tools, through its C interface (libspirv.h), for Vulkan 1.3 with the scalar block layout the
 * translated programs use. One for each thread.
 */
class Validator {
    public:
    explicit Validator(const std::string& dll);
    ~Validator();
    Validator(const Validator&) = delete;
    Validator& operator=(const Validator&) = delete;

    bool Available() const { return this->m_context != nullptr; }

    bool Validate(std::span<const uint32_t> module, std::string& message) const;

    private:
    struct Functions;

    std::unique_ptr<Functions> m_functions;
    void* m_context = nullptr;
    void* m_options = nullptr;
};

/**
 * The HLSL compiler, started once for each program.
 */
class Compiler {
    public:
    explicit Compiler(std::string executable) : m_executable(std::move(executable)) {}

    /**
     * Compiles a program whose entry is "main".
     *
     * @param profile  "ps_6_0", "vs_6_0"...
     * @return false with the reason in @p message
     */
    bool Compile(const char* source, const char* profile, Bytes& program, std::string& message) const;

    private:
    std::string m_executable;
};

/// What a container made here holds at one entry: the number of one of the programs, or NO_PROGRAM.
constexpr uint32_t NO_PROGRAM = UINT32_MAX;

/**
 * A program as a container holds it, around any bytes for code, with the digest such bytes must have.
 *
 * @param kind  0 pixel, 1 vertex, 5 compute, 6 library
 */
Bytes MakeProgram(uint32_t kind, std::span<const std::byte> code);

/// Writes the digest of a program again after its bytes were changed.
void SignProgram(Bytes& program);

/// A container of the given programs, the stream cut and deflated as in a player's file.
Bytes MakeContainer(const std::vector<Bytes>& programs, const std::vector<uint32_t>& entries);

/// Bytes that do not deflate well, the same for the same seed.
Bytes Noise(size_t count, uint64_t seed);

/// Such bytes behind the first word of bitcode: what a program made here has for code. No translator can read it.
Bytes NoiseAsCode(size_t count, uint64_t seed);

/**
 * The checks on what the test makes: containers and programs, right and wrong, and SPIR-V modules given to the steps
 * that follow the translator.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunMadeChecks(const Validator& validator);

/**
 * The checks of the ground: the choice of programs, the sizes and the places of what the blocks hold, the values
 * that could break a picture, and fills from several threads.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunGroundChecks();

/**
 * With a player's files: the programs chosen for 1, 4, 5 and 8 layers and each way to mix them, with and without the
 * shadow mask, are in the folder, translate for their stage, are valid, and read the slots of pictures the library names.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunGroundFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the ground seen from far: the choice of programs, the sizes and the places of what the blocks hold, where a
 * vertex falls beside the near ground, the axes of the light, and the records of both passes.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunFarGroundChecks();

/**
 * With a player's files: the programs of the far ground are in the folder, translate, are valid, and read exactly what their
 * records name.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunFarGroundFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the buildings: the choice of programs for every shader, blend, quality and way, the sizes and the places of
 * what the blocks hold, what stands for a picture that is missing or switched off, and fills from several threads.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunBuildingChecks();

/**
 * With a player's files: every program the choice can give for a building is in the folder, translates for its stage, is
 * valid, and reads no register, no list and no vertex location but those the library names.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunBuildingFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the models: the choice of programs for every shader of the files, every blend, quality and way, the sizes and
 * the places of what the blocks hold, the bones written apart from the rest, and fills from several threads.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunModelChecks();

/**
 * With a player's files: every program the choice can give for a model is in the folder, translates for its stage, is valid, and
 * reads no register, no list and no vertex location but those the library names.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunModelFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the bones read apart, on vertex programs made here: the rows of the bones are read from the bones of the frame
 * and nothing else changes, programs that do something else with their bones are refused, damaged ones change nothing
 * silently; and the fills that go with it.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunBoneChecks(const Validator& validator);

/**
 * The same on small vertex programs written in the test and compiled when it runs, so on what the translator itself gives.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunBoneCompiledChecks(const Validator& validator, const Compiler& compiler);

/**
 * With a player's files: every vertex program of the models is translated with the bones apart, is valid, and differs from
 * its translation without by the reads of the rows of its bones alone, each read back.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunBoneFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the passes over the screen: the pictures by setting, the order of the draws of the occlusion, the places of what
 * the blocks of the occlusion, of the mask and of the lamps hold, their records, and the programs of the prepass.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunPassChecks();

/**
 * With a player's files: every program the passes name is in the folder, translates for its stage, is valid, reads what its
 * record gives and no other register.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunPassFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the list of programs: every name that a function of the library gives, over all its inputs, is in the list
 * with the options of its kind, a draw is told the same options, and the list has no line that no input gives.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunListChecks();

/**
 * With a player's files, after RunListChecks: every file of the list is there, every name a function gives is a program that
 * translates with the options a draw is told and is valid. Then every program of the folder is translated as a client does
 * at its first start, without validation, and the time is printed.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunListFolderChecks(const std::filesystem::path& folder, const std::string& validatorDll, unsigned threads);

/**
 * The checks of the fog grid and of the fog over the screen: the pictures by setting, the steps of a frame, the blend with the
 * frame before and when it starts again, the places of what the blocks hold, the records, and the bodies of a file.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunFogChecks();

/**
 * With a player's files: every program the fog names is in the folder, translates for its stage, is valid, reads what its
 * record gives and no other register.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunFogFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the smoothing of the edges: what it needs by size, its steps and their order, its entries by setting, and the record.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunSmoothingChecks();

/**
 * With a player's files: every program the smoothing names is in the folder, translates, is valid, and reads and writes what
 * its step says and nothing else.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunSmoothingFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the sky: what is planned for a frame, the meshes no file holds, the places of what the blocks hold, the
 * records, and what its models are given.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunSkyChecks();

/**
 * With a player's files: every program the sky names is in the folder, translates for its stage, is valid, reads what its
 * record gives and no other register.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunSkyFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the standing grass: where the plants of a made chunk stand and how they are turned, the runs and what a lower
 * density draws of them, the programs by setting, the places of what the blocks hold, the records, and the picture of the
 * lamps and when it is made again.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunGrassChecks();

/**
 * With a player's files: every program the grass names is in the folder, translates for its stage, is valid, reads what its
 * record gives and no other register.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunGrassFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the decals: the shape of a sheet, the choice of programs, where a place of the screen falls in the box and on
 * the textures, and the records.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunDecalChecks();

/**
 * With a player's files: every program the decals name is in the folder, translates for its stage, is valid, reads what its
 * record gives and no other register.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunDecalFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the water: the surface of a sheet, the choice of programs by setting, the steps of a frame, the places of
 * what the blocks hold and the records.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunWaterChecks();

/**
 * With a player's files: every program the water names is in the folder, translates for its stage, is valid, reads what
 * its record gives and no other register.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunWaterFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks of the particles that bend what is behind them: which emitters, the programs by setting, the heights, the steps,
 * the blocks, by what the program makes of them, and the records.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunBendingChecks();

/**
 * With a player's files: every program of the particles that bend is in the folder, translates for its stage, is valid, reads
 * what its record gives and no other register.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunBendingFolderChecks(const std::filesystem::path& folder, const Validator& validator);

/**
 * The checks on small programs written in the test and compiled when it runs: what the layout has no place for is
 * refused, and a translated program reads the record of its draw, at the bytes of the layout, from the binding of
 * its stage.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunCompiledChecks(const Validator& validator, const Compiler& compiler);

struct DamagedOptions {
    std::vector<std::filesystem::path> files;
    /// The cases are numbered from first to cases - 1; the same number is the same damage.
    uint32_t first = 0;
    uint32_t cases = 0;
    uint64_t seed = 1;
    /// A program that runs cases may not hold more memory than this.
    uint64_t memoryLimit = 2ull << 30;
    /// A case that takes longer ends the program that runs it.
    uint32_t secondsForACase = 20;
};

/**
 * Damages the containers and the programs of the files, case after case, in programs started from this one, so that
 * a case that ends its program is counted and the next ones still run.
 *
 * @param self  the path of this executable
 * @return the number of cases that ended their program
 */
uint32_t RunDamaged(const std::string& self, const DamagedOptions& options);

/// What a program started by RunDamaged does: the cases from @p first on, each named on the standard output first.
int RunDamagedCases(const DamagedOptions& options, uint32_t first);

/**
 * The checks on the memory a thread keeps between two programs, on programs compiled here: a program gives the same after any
 * other one, a refused one too, on threads that come and go; a thread keeps no more than its bound and gives it back when it
 * releases it or ends.
 *
 * The translator's pieces ask nothing of operator new, which may end the process of a program that has its own.
 *
 * Then memory that lacks: every allocation of a translation fails in turn, alone and with all that follow it. Translate must
 * leave by std::bad_alloc each time, lose nothing, and give the same as ever for the same program right after. A
 * std::length_error in the translator is a refusal with a reason instead.
 *
 * @return the number of failed checks, each printed
 */
uint32_t RunMemoryChecks(const Compiler& compiler);

/// The allocations of the whole test go through its own operator new (Allocations.cpp), but for the translator's pieces unless
/// TakePiecesHere. How many the heap holds at this time.
int64_t HeldAllocations();

/// How many the calling thread asked for since it started.
uint64_t AllocationsAsked();

/**
 * Makes an allocation of the calling thread fail as when memory lacks: the one that comes after @p after others.
 *
 * @param andAllTheNext  every one that follows it fails too, until StopFailingAllocations
 */
void FailAllocation(uint64_t after, bool andAllTheNext);

/// @return whether an allocation failed since FailAllocation
bool StopFailingAllocations();

/// Whether the translator's pieces are counted and made to fail with the other allocations, or come from where the library takes
/// them by itself. To call while no thread keeps a piece.
void TakePiecesHere(bool here);

/// How many pieces the calling thread took from here since it started.
uint64_t PiecesTaken();

/// The piece the calling thread takes from here after @p after others leaves by std::length_error; UINT64_MAX: none does.
void LengthenPiece(uint64_t after);

struct TimedOptions {
    std::filesystem::path folder;
    unsigned threads = 1;
    /// The form of the records; the options of each file are those of the list, with the bones apart.
    ModernPrograms::RecordForm form = ModernPrograms::RecordForm::NumberedByDraw;
    /// The last program is translated first: the mark must not change.
    bool backwards = false;
};

/**
 * With a player's files: translates every program with each set of options of its file, as a client does at its first start, and
 * prints the time of the translation alone and one mark for all it gave, modules and reasons. The files are read and inflated
 * before the clock starts, and nothing is validated.
 *
 * @return 1 when the folder has no program, else 0
 */
uint32_t RunTranslateOnly(const TimedOptions& options);

Bytes ReadFile(const std::filesystem::path& path);

/// A random number generator that gives the same numbers everywhere (SplitMix64).
struct Random {
    uint64_t state;

    uint64_t Next() {
        this->state += 0x9E3779B97F4A7C15ull;
        uint64_t z = this->state;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    /// A number under @p limit; 0 when the limit is 0.
    uint64_t Under(uint64_t limit) { return limit ? this->Next() % limit : 0; }
};

} // namespace ModernProgramsTest
