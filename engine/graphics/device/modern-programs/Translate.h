#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Program.h"
#include "engine/graphics/device/modern-programs/SpirvRecords.h"

namespace ModernPrograms {

/// Raise it with each change to the SPIR-V that Translate gives: what was kept of an older version is made again.
constexpr uint32_t VERSION = 1;

struct TranslateOptions {
    RecordForm form = RecordForm::NumberedByDraw;
    /// The vertex program of a model reads the bones of its copies from the bones of the frame, through the addresses of its
    /// record (Layout.h), and no longer from the block of the places. A program whose reads by the bones are not what this
    /// expects is refused. Programs of other stages, and vertex programs without the input of the bones, are what they are
    /// without it.
    bool bonesApart = false;
    /// With bonesApart: the program is one that draws into the maps of the sun, whose block of the places starts otherwise
    /// (Layout.h). It reads the bones of this frame alone.
    bool sunCaster = false;
    /// The buffer of register t is at this binding plus t in the set of the records (Layout.h), for a caller whose set has
    /// something else at the usual places. From BUFFERS_FIRST_BINDING to VERTEX_RECORDS_BINDING - 1; every program is refused
    /// with another, and a program that names a register which would then come to the records of the vertex stage or past them.
    uint32_t buffersFirstBinding = BUFFERS_FIRST_BINDING;

    bool operator==(const TranslateOptions&) const = default;

    /// All the options in one number.
    uint32_t Key() const {
        return static_cast<uint32_t>(this->form) | (this->bonesApart ? 0x100u : 0u) | (this->sunCaster ? 0x200u : 0u) | (this->buffersFirstBinding - BUFFERS_FIRST_BINDING) << 16;
    }
};

/**
 * A Direct3D 12 program as a SPIR-V 1.6 module for Vulkan 1.3, against Layout.h. Its entry is "main".
 */
struct Translation {
    std::vector<uint32_t> spirv;
    Stage stage = Stage::Unknown;
    /// False for a program that reads no record, in any form: nothing has to be bound at the records' place for it.
    /// Its module still declares the records and, in the forms that push it, the record number: the layout of its
    /// pipeline keeps the binding and the push constant.
    bool readsRecords = false;
    /// With TranslateOptions::bonesApart: the program reads the bones of the frame and the first bones of its draw through the
    /// addresses of its record, and those of the frame before. False for a program the option left as it was. True: the
    /// record of every draw with this program must hold these addresses, none 0, and the block of the places must be the
    /// one without bones (Model.h says what else the caller answers for).
    bool readsBonesApart = false;
    bool readsPreviousBonesApart = false;
};

/**
 * Translates a program.
 *
 * Constant blocks are read through the addresses of the record, images and samplers through its slots in the two
 * shared arrays (Layout.h). The barycentric coordinates read as zero. A pixel program that discards keeps its
 * derivatives (it demotes itself to a helper).
 *
 * May be called from any thread at the same time. Nothing is printed, and nothing of a program is kept for the next: only
 * memory to work in, bounded (MAX_KEPT_TRANSLATOR_MEMORY).
 *
 * A program whose bytes changed by accident is refused for its digest. One that was altered on purpose, with its
 * digest made right again, reaches the translator, which was not written for such code: it can end the process.
 * Bytes that do not come from the player's own files should be translated in a process that may be lost.
 *
 * Memory that lacks is never a refusal: Translate then leaves by std::bad_alloc and gives no answer, so a caller cannot take
 * it for a program that does not translate. The translation and the reason are then empty, nothing is lost, the thread keeps
 * its pieces within their bound and holds nothing half made: the same program can be given again at once, on this thread or
 * another, and translates to the same words as ever. The translator never sees a null pointer. Which lack comes out so
 * depends on the operator new of the program Translate is in:
 * - the pieces the translator works in, 64 KiB each or more, come from malloc: one that lacks leaves by std::bad_alloc in
 *   every program;
 * - all else comes from operator new: what holds the parsed program and the converter, the lists of the pieces, the words
 *   given and what the steps after the translator keep, the reason. One that lacks leaves by std::bad_alloc where operator
 *   new throws. Where the caller has replaced it by one that ends the process instead, the process ends there.
 * Neither covers a system that ends the process instead of refusing memory, nor the stack, which is not memory that is
 * asked for.
 *
 * @param program  a whole program, as Container::Program gives it
 * @return false with the reason in @p reason: a damaged program, a library, or a program that needs what this
 *         layout does not have (Layout.h) or whose code is for another stage than it says; with NumberedByDraw,
 *         also a program of another stage than vertex and pixel; and a program with a count that no memory could hold,
 *         which is a fault of the program and not a lack of memory
 * @throws std::bad_alloc when memory lacks, as told above; nothing else is thrown
 */
bool Translate(std::span<const std::byte> program, const TranslateOptions& options, Translation& translation, std::string* reason);

/**
 * A thread that translates keeps the memory the translator worked in for its next program, this much at most. It gives
 * it back when it ends, or when it calls ReleaseTranslatorMemory. Only the thread itself can give back what it keeps: a
 * pool of threads that has no more to translate for a while calls ReleaseTranslatorMemory from each of its workers.
 *
 * Translate is not to be called from the destructor of a thread_local object: what the thread then keeps may not be given
 * back.
 */
constexpr size_t MAX_KEPT_TRANSLATOR_MEMORY = size_t{ 8 } << 20;

/// The bytes all the threads keep so at this time.
size_t KeptTranslatorMemory();

/// Gives back what the calling thread keeps: for a thread that goes on living and has nothing more to translate for a while.
void ReleaseTranslatorMemory();

/**
 * Takes the translator's pieces from other functions than malloc and free: for a test that makes a piece lack, and for
 * nothing else. To call while no thread translates or keeps a piece, since a piece goes back to the functions of the time
 * it is given back.
 *
 * @param take  gives null when it has no memory; null in its place: malloc
 * @param give  null in its place: free
 */
void SetTranslatorMemoryFunctions(void* (*take)(size_t), void (*give)(void*));

/**
 * What tells a translation from every other one: the program, the options and VERSION. The same on every machine
 * and in every run, so it can name what is kept on a disk.
 */
struct TranslationKey {
    ProgramDigest digest = {};
    uint32_t programBytes = 0;
    uint32_t options = 0;
    uint32_t version = 0;

    bool operator==(const TranslationKey&) const = default;
};

/**
 * The key of a program's translation. It reads the first bytes of the program only: a program that Translate
 * refuses for its digest has a key too.
 *
 * @return false for bytes that are no program, or that give a size no program can have
 */
bool KeyOf(std::span<const std::byte> program, const TranslateOptions& options, TranslationKey& key);

} // namespace ModernPrograms
