#include "engine/graphics/device/modern-programs/Translate.h"

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <stdexcept>
#include <dxil_spirv_c.h>
#include "engine/graphics/device/modern-programs/Bytes.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/SpirvBarycentrics.h"
#include "engine/graphics/device/modern-programs/SpirvBones.h"
#include "engine/graphics/device/modern-programs/SpirvModule.h"

namespace ModernPrograms {

namespace {

bool IsBuffer(dxil_spv_resource_kind kind) {
    return kind == DXIL_SPV_RESOURCE_KIND_STRUCTURED_BUFFER || kind == DXIL_SPV_RESOURCE_KIND_RAW_BUFFER;
}

bool IsImage(dxil_spv_resource_kind kind) {
    return !IsBuffer(kind) && kind != DXIL_SPV_RESOURCE_KIND_TYPED_BUFFER;
}

/// What the translator is given along with each register it asks a place for.
struct Places {
    /// TranslateOptions::buffersFirstBinding.
    uint32_t buffersFirstBinding = BUFFERS_FIRST_BINDING;
    /// The first reason for which a register has no place in the layout.
    const char* outside = nullptr;
};

/**
 * Whether a register is one of the first @p registers of space 0. If not, the reason is kept and the translation
 * stops there.
 */
bool HasPlace(void* places, const dxil_spv_d3d_binding& from, uint32_t registers, const char* outside) {
    if (from.register_space == 0 && from.register_index < registers) {
        return true;
    }

    Places* kept = static_cast<Places*>(places);

    if (!kept->outside) {
        // A descriptor taken from the heap by its index has no register at all.
        const bool fromHeap = from.register_space == UINT32_MAX && from.register_index == UINT32_MAX;
        kept->outside = fromHeap ? "the program takes a descriptor from the heap by its index" : outside;
    }

    return false;
}

/// What a program reads: an image from the shared array, at the slot the record gives; a buffer at its own binding.
dxil_spv_bool PlaceOfRead(void* places, const dxil_spv_d3d_binding* from, dxil_spv_srv_vulkan_binding* to) {
    *to = {};
    dxil_spv_vulkan_binding& place = to->buffer_binding;

    if (IsImage(from->kind)) {
        // Only the first register of a range is checked: its other images follow in the shared array, not in the record.
        if (!HasPlace(places, *from, RECORD_IMAGES, "an image register outside the layout")) {
            return DXIL_SPV_FALSE;
        }

        place.set = SHARED_SET;
        place.binding = IMAGES_BINDING;
        place.bindless.use_heap = DXIL_SPV_TRUE;
        place.root_constant_index = RECORD_FIRST_IMAGE_WORD + from->register_index;
        return DXIL_SPV_TRUE;
    }

    const uint32_t first = static_cast<const Places*>(places)->buffersFirstBinding;

    if (!HasPlace(places, *from, VERTEX_RECORDS_BINDING - first, "a buffer register outside the layout")) {
        return DXIL_SPV_FALSE;
    }

    place.set = RECORDS_SET;
    place.binding = first + from->register_index;

    if (IsBuffer(from->kind)) {
        place.descriptor_type = DXIL_SPV_VULKAN_DESCRIPTOR_TYPE_SSBO;
    }

    return DXIL_SPV_TRUE;
}

dxil_spv_bool PlaceOfSampler(void* places, const dxil_spv_d3d_binding* from, dxil_spv_vulkan_binding* to) {
    *to = {};

    if (!HasPlace(places, *from, RECORD_SAMPLERS, "a sampler register outside the layout")) {
        return DXIL_SPV_FALSE;
    }

    to->set = SHARED_SET;
    to->binding = SAMPLERS_BINDING;
    to->bindless.use_heap = DXIL_SPV_TRUE;
    to->root_constant_index = RECORD_FIRST_SAMPLER_WORD + from->register_index;
    return DXIL_SPV_TRUE;
}

dxil_spv_bool PlaceOfWritten(void* places, const dxil_spv_uav_d3d_binding* from, dxil_spv_uav_vulkan_binding* to) {
    *to = {};

    if (!HasPlace(places, from->d3d_binding, WRITTEN_REGISTERS, "a written register outside the layout")) {
        return DXIL_SPV_FALSE;
    }

    to->buffer_binding.set = WRITTEN_SET;
    to->buffer_binding.binding = from->d3d_binding.register_index;
    to->counter_binding.set = WRITTEN_SET;
    to->counter_binding.binding = COUNTERS_FIRST_BINDING + from->d3d_binding.register_index;
    to->counter_binding.descriptor_type = DXIL_SPV_VULKAN_DESCRIPTOR_TYPE_SSBO;

    if (IsBuffer(from->d3d_binding.kind)) {
        to->buffer_binding.descriptor_type = DXIL_SPV_VULKAN_DESCRIPTOR_TYPE_SSBO;
    }

    return DXIL_SPV_TRUE;
}

/// A constant block is read through its address in the record.
dxil_spv_bool PlaceOfConstants(void* places, const dxil_spv_d3d_binding* from, dxil_spv_cbv_vulkan_binding* to) {
    *to = {};

    if (!HasPlace(places, *from, RECORD_BLOCK_ADDRESSES, "a constant block register outside the layout")) {
        return DXIL_SPV_FALSE;
    }

    to->vulkan.uniform_binding.descriptor_type = DXIL_SPV_VULKAN_DESCRIPTOR_TYPE_BUFFER_DEVICE_ADDRESS;
    to->vulkan.uniform_binding.root_constant_index = from->register_index;
    return DXIL_SPV_TRUE;
}

/// The stage a module is for, as its one entry point says; Unknown without an entry point.
Stage StageOfModule(std::span<const uint32_t> module) {
    Stage stage = Stage::Unknown;

    Spirv::ForEachInstruction(module, [&](const Spirv::Instruction& i) {
        if (i.op != spv::Op::OpEntryPoint) {
            return i.op != spv::Op::OpFunction;
        }

        switch (static_cast<spv::ExecutionModel>(i[1])) {
            case spv::ExecutionModel::Fragment:
                stage = Stage::Pixel;
                break;
            case spv::ExecutionModel::Vertex:
                stage = Stage::Vertex;
                break;
            case spv::ExecutionModel::Geometry:
                stage = Stage::Geometry;
                break;
            case spv::ExecutionModel::TessellationControl:
                stage = Stage::Hull;
                break;
            case spv::ExecutionModel::TessellationEvaluation:
                stage = Stage::Domain;
                break;
            case spv::ExecutionModel::GLCompute:
                stage = Stage::Compute;
                break;
            default:
                stage = Stage::Other;
                break;
        }

        return false;
    });

    return stage;
}

std::atomic<size_t> g_keptBytes = 0;

/// Where a piece comes from and goes back to. Not operator new, not even the one that does not throw: a program can put its own
/// in place of the library's, and one that ends the process for lack of memory is then behind both.
void* (*g_takeMemory)(size_t) = std::malloc;
void (*g_giveMemory)(void*) = std::free;

/**
 * The pieces of memory the translator works in, kept by a thread from one program to the next. The translator asks for
 * pieces of 64 KiB, and for a larger one now and then; taking each from the system and giving it back for every program
 * makes the threads wait on each other. A kept piece is not cleared, no more than one the
 * system gives: the translator reads only what it wrote.
 */
class KeptPieces {
    public:
    KeptPieces() = default;
    KeptPieces(const KeptPieces&) = delete;
    KeptPieces& operator=(const KeptPieces&) = delete;

    ~KeptPieces() { this->Release(); }

    /// A piece of at least @p bytes, aligned as malloc aligns; null when there is no memory.
    void* Take(size_t bytes) {
        const uint32_t size = SizeFor(bytes);

        if (size < SIZES && this->m_kept[size]) {
            Head* const head = this->m_kept[size];
            this->m_kept[size] = head->next;
            this->m_bytes -= BytesOf(size);
            g_keptBytes.fetch_sub(BytesOf(size), std::memory_order_relaxed);
            return head + 1;
        }

        // Not a lack of memory: a count in the program that is wrong, and would be at every try.
        if (bytes > MAX_PIECE_BYTES) {
            throw std::length_error("a piece longer than any program needs");
        }

        void* const memory = g_takeMemory(sizeof(Head) + (size < SIZES ? BytesOf(size) : bytes));

        if (!memory) {
            return nullptr;
        }

        return new (memory) Head{ nullptr, size } + 1;
    }

    /// Takes back a piece that Take gave, on any thread: kept while this thread keeps less than its bound, else freed.
    void Give(void* piece) {
        if (!piece) {
            return;
        }

        Head* const head = static_cast<Head*>(piece) - 1;
        const uint32_t size = head->size;

        if (size >= SIZES || this->m_bytes + BytesOf(size) > MAX_KEPT_TRANSLATOR_MEMORY) {
            g_giveMemory(head);
            return;
        }

        head->next = this->m_kept[size];
        this->m_kept[size] = head;
        this->m_bytes += BytesOf(size);
        g_keptBytes.fetch_add(BytesOf(size), std::memory_order_relaxed);
    }

    void Release() {
        for (Head*& first : this->m_kept) {
            while (first) {
                Head* const head = first;
                first = head->next;
                g_giveMemory(head);
            }
        }

        g_keptBytes.fetch_sub(this->m_bytes, std::memory_order_relaxed);
        this->m_bytes = 0;
    }

    private:
    /// Before each piece. Its size keeps the alignment of what follows.
    struct alignas(std::max_align_t) Head {
        Head* next;
        /// The piece has SMALLEST_BYTES << size bytes; SIZES for a piece too large to be kept, which has what was asked.
        uint32_t size;
    };

    static constexpr size_t SMALLEST_BYTES = 64 * 1024;
    /// A whole file of programs has less than 4 GiB. No program needs one piece of that length.
    static constexpr size_t MAX_PIECE_BYTES = UINT32_MAX;
    /// Pieces of 64 KiB to the bound itself, each size twice the one before.
    static constexpr uint32_t SIZES = std::bit_width(MAX_KEPT_TRANSLATOR_MEMORY / SMALLEST_BYTES);

    static constexpr size_t BytesOf(uint32_t size) { return SMALLEST_BYTES << size; }

    static constexpr uint32_t SizeFor(size_t bytes) {
        return bytes <= SMALLEST_BYTES ? 0 : bytes > MAX_KEPT_TRANSLATOR_MEMORY ? SIZES : static_cast<uint32_t>(std::bit_width((bytes - 1) / SMALLEST_BYTES));
    }

    std::array<Head*, SIZES> m_kept = {};
    size_t m_bytes = 0;
};

thread_local KeptPieces t_pieces;

/**
 * The translator was not written for a piece that is missing: it writes through the null pointer. So none is ever given
 * to it. What lacks leaves the translation from here, as an exception that goes up through the translator, which is
 * compiled with exceptions for that: its objects are destroyed on the way as at any return.
 */
void* TakePiece(size_t bytes) {
    void* const piece = t_pieces.Take(bytes);

    if (!piece) {
        throw std::bad_alloc();
    }

    return piece;
}

void GivePiece(void* piece) {
    t_pieces.Give(piece);
}

/**
 * What the translator keeps for the thread that calls it, for the time of one translation: its memory, which begins
 * and ends here, so that nothing it made for a program is there for the next, and the place where it says why it
 * stopped, which would else be the standard error stream. The pieces the memory is made of go back to the thread.
 */
class TranslatorThread {
    public:
    TranslatorThread() {
        static std::once_flag once;
        std::call_once(once, [] { dxil_spv_set_thread_allocator_block_functions(TakePiece, GivePiece); });
        dxil_spv_begin_thread_allocator_context();
        dxil_spv_set_thread_log_callback(&TranslatorThread::Heard, this);
    }

    TranslatorThread(const TranslatorThread&) = delete;
    TranslatorThread& operator=(const TranslatorThread&) = delete;

    ~TranslatorThread() {
        dxil_spv_set_thread_log_callback(nullptr, nullptr);
        dxil_spv_end_thread_allocator_context();
    }

    /// The first error the translator gave, without its line end; empty when it gave none.
    const std::string& FirstError() const { return this->m_firstError; }

    private:
    static void Heard(void* self, dxil_spv_log_level level, const char* message) {
        TranslatorThread* thread = static_cast<TranslatorThread*>(self);

        if (level != DXIL_SPV_LOG_LEVEL_ERROR || !thread->m_firstError.empty() || !message) {
            return;
        }

        thread->m_firstError = message;

        while (!thread->m_firstError.empty() && (thread->m_firstError.back() == '\n' || thread->m_firstError.back() == '\r')) {
            thread->m_firstError.pop_back();
        }
    }

    std::string m_firstError;
};

/// The translator's objects for one program, freed in the order it asks for.
struct TranslatorObjects {
    dxil_spv_parsed_blob blob = nullptr;
    dxil_spv_converter converter = nullptr;

    TranslatorObjects() = default;
    TranslatorObjects(const TranslatorObjects&) = delete;
    TranslatorObjects& operator=(const TranslatorObjects&) = delete;

    ~TranslatorObjects() {
        if (this->converter) {
            dxil_spv_converter_free(this->converter);
        }

        if (this->blob) {
            dxil_spv_parsed_blob_free(this->blob);
        }
    }
};

template <typename Option>
void AddOption(dxil_spv_converter converter, const Option& option) {
    dxil_spv_converter_add_option(converter, &option.base);
}

/// A refusal at a step of the translator, with what the translator said of it.
bool RefuseStep(std::string* reason, const TranslatorThread& thread, const char* step) {
    if (reason) {
        *reason = step;

        if (!thread.FirstError().empty()) {
            *reason += ": " + thread.FirstError();
        }
    }

    return false;
}

/// Where the translator itself sees that memory lacks, it says so by a result: the same exception as everywhere else.
bool Succeeded(dxil_spv_result result) {
    if (result == DXIL_SPV_ERROR_OUT_OF_MEMORY) {
        throw std::bad_alloc();
    }

    return result == DXIL_SPV_SUCCESS;
}

uint32_t RecordsBinding(Stage stage) {
    return stage == Stage::Vertex ? VERTEX_RECORDS_BINDING : RECORDS_BINDING;
}

/**
 * The bitcode of a program as the SPIR-V the translator gives for the layout, with one record.
 */
bool TranslateBitcode(const ProgramParts& parts, uint32_t buffersFirstBinding, std::vector<uint32_t>& spirv, std::string* reason) {
    const TranslatorThread thread;
    TranslatorObjects objects;
    Places places;
    places.buffersFirstBinding = buffersFirstBinding;

    if (!Succeeded(dxil_spv_parse_dxil(parts.bitcode.data(), parts.bitcode.size(), &objects.blob))) {
        return RefuseStep(reason, thread, "the code of the program cannot be read");
    }

    if (!Succeeded(dxil_spv_create_converter(objects.blob, &objects.converter))) {
        return RefuseStep(reason, thread, "the translator cannot start");
    }

    const dxil_spv_converter converter = objects.converter;
    dxil_spv_converter_set_srv_remapper(converter, PlaceOfRead, &places);
    dxil_spv_converter_set_sampler_remapper(converter, PlaceOfSampler, &places);
    dxil_spv_converter_set_uav_remapper(converter, PlaceOfWritten, &places);
    dxil_spv_converter_set_cbv_remapper(converter, PlaceOfConstants, &places);

    AddOption(converter, dxil_spv_option_shader_demote_to_helper{ { DXIL_SPV_OPTION_SHADER_DEMOTE_TO_HELPER }, DXIL_SPV_TRUE });
    AddOption(converter, dxil_spv_option_physical_storage_buffer{ { DXIL_SPV_OPTION_PHYSICAL_STORAGE_BUFFER }, DXIL_SPV_TRUE });
    // The record: a uniform block of the addresses, then of the words.
    AddOption(converter, dxil_spv_option_root_constant_inline_uniform_block{ { DXIL_SPV_OPTION_ROOT_CONSTANT_INLINE_UNIFORM_BLOCK }, RECORDS_SET, RecordsBinding(parts.stage), DXIL_SPV_TRUE });
    dxil_spv_converter_set_root_descriptor_count(converter, RECORD_BLOCK_ADDRESSES);
    dxil_spv_converter_set_root_constant_word_count(converter, RECORD_WORDS);
    AddOption(converter, dxil_spv_option_ssbo_alignment{ { DXIL_SPV_OPTION_SSBO_ALIGNMENT }, 4 });
    AddOption(converter, dxil_spv_option_scalar_block_layout{ { DXIL_SPV_OPTION_SCALAR_BLOCK_LAYOUT }, DXIL_SPV_TRUE, DXIL_SPV_TRUE });
    AddOption(converter, dxil_spv_option_barycentric_khr{ { DXIL_SPV_OPTION_BARYCENTRIC_KHR }, DXIL_SPV_TRUE });
    AddOption(converter, dxil_spv_option_typed_uav_read_without_format{ { DXIL_SPV_OPTION_TYPED_UAV_READ_WITHOUT_FORMAT }, DXIL_SPV_TRUE });

    dxil_spv_compiled_spirv compiled = {};

    const bool ran = Succeeded(dxil_spv_converter_run(converter));

    if (places.outside) {
        return Refuse(reason, places.outside);
    }

    if (!ran || !Succeeded(dxil_spv_converter_get_compiled_spirv(converter, &compiled))) {
        return RefuseStep(reason, thread, "the program cannot be translated");
    }

    if (compiled.size == 0 || compiled.size % sizeof(uint32_t) != 0) {
        return RefuseStep(reason, thread, "the translator gave no program");
    }

    // The words belong to the converter: they are copied before it goes.
    spirv.resize(compiled.size / sizeof(uint32_t));
    std::memcpy(spirv.data(), compiled.data, compiled.size);
    return true;
}

/// Translate, but for what is thrown on the way.
bool TranslateProgram(std::span<const std::byte> program, const TranslateOptions& options, Translation& translation, std::string* reason) {
    translation = {};

    ProgramParts parts;

    if (!ReadProgram(program, parts, reason)) {
        return false;
    }

    const auto refuse = [&](const char* why) {
        translation = {};
        return why ? Refuse(reason, why) : false;
    };

    if (parts.stage == Stage::Library) {
        return refuse("a library of programs is not translated");
    }

    if (options.form == RecordForm::NumberedByDraw && parts.stage != Stage::Vertex && parts.stage != Stage::Pixel) {
        return refuse("only vertex and pixel programs can take the record number from the draw");
    }

    if (options.buffersFirstBinding < BUFFERS_FIRST_BINDING || options.buffersFirstBinding >= VERTEX_RECORDS_BINDING) {
        return refuse("the first binding of the buffers is outside the layout");
    }

    translation.stage = parts.stage;

    if (!TranslateBitcode(parts, options.buffersFirstBinding, translation.spirv, reason)) {
        return refuse(nullptr);
    }

    // The code says its stage too, and the translator follows the code.
    if (StageOfModule(translation.spirv) != parts.stage) {
        return refuse("the code of the program is for another stage than the program says");
    }

    if (!RemoveBarycentrics(translation.spirv, reason)) {
        return refuse(nullptr);
    }

    if (options.bonesApart && parts.stage == Stage::Vertex) {
        // The translator writes the record as a block at the place the records take; the bones are found through it.
        const BonesSource ofModel[] = {
            { MODEL_PLACES_REGISTER, MODEL_PLACES_HEADER_ROWS, RECORD_BONES_BYTE, RECORD_FIRST_BONES_BYTE, MODEL_ALONE_BONES_ROW },
            { MODEL_PREVIOUS_PLACES_REGISTER, 0, RECORD_PREVIOUS_BONES_BYTE, RECORD_PREVIOUS_FIRST_BONES_BYTE, MODEL_PREVIOUS_ALONE_BONES_ROW },
        };
        const BonesSource ofSunCaster[] = {
            { SUN_CASTER_PLACES_REGISTER, SUN_CASTER_HEADER_ROWS, RECORD_BONES_BYTE, RECORD_FIRST_BONES_BYTE, SUN_CASTER_HEADER_ROWS },
        };
        BonesPlace bones;
        bones.set = RECORDS_SET;
        bones.binding = RecordsBinding(parts.stage);
        bones.location = options.sunCaster ? SUN_CASTER_BONES_LOCATION : MODEL_BONES_LOCATION;
        bones.matricesRegister = options.sunCaster ? SUN_CASTER_PLACES_REGISTER : MODEL_PLACES_REGISTER;
        bones.matricesRow = options.sunCaster ? SUN_CASTER_MATRICES_ROW : MODEL_MATRICES_ROW;

        if (options.sunCaster) {
            bones.sources = ofSunCaster;
        } else {
            bones.sources = ofModel;
        }

        BonesResult apart;

        if (!ReadBonesApart(translation.spirv, bones, apart, reason)) {
            return refuse(nullptr);
        }

        translation.readsBonesApart = (apart.sources & 1) != 0;
        translation.readsPreviousBonesApart = (apart.sources & 2) != 0;
    }

    RecordsPlace place;
    place.set = RECORDS_SET;
    place.binding = RecordsBinding(parts.stage);
    place.pushOffset = RECORD_NUMBER_PUSH_OFFSET;
    place.location = RECORD_NUMBER_LOCATION;

    RecordsResult records;

    if (!NumberRecords(translation.spirv, options.form, place, records, reason)) {
        return refuse(nullptr);
    }

    if (records.recordBytes != 0 && records.recordBytes != RECORD_BYTES) {
        return refuse("the record of the program has another size than the layout's");
    }

    translation.readsRecords = ReadsRecords(translation.spirv, place);

    return true;
}

} // namespace

bool Translate(std::span<const std::byte> program, const TranslateOptions& options, Translation& translation, std::string* reason) {
    try {
        try {
            return TranslateProgram(program, options, translation, reason);
        } catch (const std::length_error&) {
            // The program is at fault, not the memory: a count it gives is more than a container can ever hold.
            translation = {};
            return Refuse(reason, "the program counts more of something than there can be");
        }
    } catch (const std::bad_alloc&) {
        // Nothing half made is left to read.
        translation = {};

        if (reason) {
            reason->clear();
        }

        throw;
    }
}

size_t KeptTranslatorMemory() {
    return g_keptBytes.load(std::memory_order_relaxed);
}

void ReleaseTranslatorMemory() {
    t_pieces.Release();
}

void SetTranslatorMemoryFunctions(void* (*take)(size_t), void (*give)(void*)) {
    g_takeMemory = take ? take : std::malloc;
    g_giveMemory = give ? give : std::free;
}

bool KeyOf(std::span<const std::byte> program, const TranslateOptions& options, TranslationKey& key) {
    key = {};

    uint32_t magic = 0;
    uint32_t size = 0;

    if (!ReadWord(program, 0, magic) || magic != FourLetters('D', 'X', 'B', 'C') || !ReadWord(program, 24, size) || size < PROGRAM_HEADER_BYTES || size > program.size()) {
        return false;
    }

    std::memcpy(key.digest.data(), program.data() + 4, key.digest.size());
    key.programBytes = size;
    key.options = options.Key();
    key.version = VERSION;
    return true;
}

} // namespace ModernPrograms
