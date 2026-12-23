#ifndef ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_SPIRVWRITER_H
#define ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_SPIRVWRITER_H

#include <array>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string_view>
#include <vector>
#include <ankerl/unordered_dense.h>
#include <spirv/unified1/GLSL.std.450.h>
#include <spirv/unified1/spirv.hpp11>

namespace GxVk {

/**
 * Writes a SPIR-V module: its ids, its sections in the order the specification lays them out, and the instructions of one
 * function at a time.
 *
 * Types without a layout and constants are made once and shared, as the specification asks. Arrays and structures are made
 * anew on each call, since they carry their own layout decorations. Nothing is checked: ShaderTranslatorTest validates what
 * the translator writes.
 */
class SpirvWriter {
    public:
    using Id = uint32_t;

    /// The SPIR-V version word: 1.6, what Vulkan 1.3 reads.
    explicit SpirvWriter(uint32_t version = 0x00010600);

    Id NewId() { return this->m_bound++; }

    // --- Module sections
    void Capability(spv::Capability capability);
    /// The GLSL.std.450 instructions, imported on first use.
    Id Glsl450();
    void MemoryModel(spv::AddressingModel addressing, spv::MemoryModel memory);
    void EntryPoint(spv::ExecutionModel model, Id function, std::string_view name, std::span<const Id> interface);
    void ExecutionMode(Id function, spv::ExecutionMode mode, std::initializer_list<uint32_t> literals = {});
    void Name(Id id, std::string_view name);
    void Decorate(Id id, spv::Decoration decoration, std::initializer_list<uint32_t> literals = {});
    void MemberDecorate(Id structure, uint32_t member, spv::Decoration decoration, std::initializer_list<uint32_t> literals = {});

    // --- Types
    Id TypeVoid();
    Id TypeBool();
    Id TypeFloat();
    Id TypeInt(bool isSigned);
    Id TypeVector(Id component, uint32_t count);
    Id TypePointer(spv::StorageClass storage, Id pointee);
    /// Without parameters.
    Id TypeFunction(Id result);
    /// A sampled float image, neither arrayed, multisampled nor depth.
    Id TypeImage(spv::Dim dim);
    /// The same, read with a depth comparison.
    Id TypeDepthImage(spv::Dim dim);
    Id TypeSampler();
    Id TypeSampledImage(Id image);
    /// New on each call: the caller decorates its stride.
    Id TypeArray(Id element, uint32_t length);
    Id TypeRuntimeArray(Id element);
    /// New on each call: the caller decorates its members.
    Id TypeStruct(std::initializer_list<Id> members);

    // --- Constants
    Id ConstFloat(float value);
    Id ConstInt(int32_t value);
    Id ConstUint(uint32_t value);
    Id ConstBool(bool value);
    Id ConstComposite(Id type, std::span<const Id> parts);
    Id ConstNull(Id type);

    /// A variable of any storage class but Function.
    Id GlobalVariable(Id pointerType, spv::StorageClass storage, Id initializer = 0);

    // --- Functions
    /// Opens a function without parameters and its first block.
    Id BeginFunction(Id resultType, Id functionType);
    /// A Function variable: it goes to the head of the first block, wherever it is asked for.
    Id LocalVariable(Id pointerType, Id initializer = 0);
    /// Opens a block. The caller has ended the one before it.
    void Label(Id label);
    void EndFunction();

    /// An instruction with a result.
    Id Op(spv::Op opcode, Id resultType, std::initializer_list<uint32_t> operands);
    Id Op(spv::Op opcode, Id resultType, std::span<const uint32_t> operands);
    /// An instruction without a result.
    void OpVoid(spv::Op opcode, std::initializer_list<uint32_t> operands);
    void OpVoid(spv::Op opcode, std::span<const uint32_t> operands);
    Id Glsl(GLSLstd450 instruction, Id resultType, std::initializer_list<Id> operands);

    /// The module's words. The writer cannot be used after it.
    std::vector<uint32_t> Finish();

    private:
    using Words = std::vector<uint32_t>;

    /// The opcode and the operands of a shared type or constant, zeros after them: the longest is an image type.
    using SharedKey = std::array<uint32_t, 8>;

    struct SharedKeyHash {
        using is_avalanching = void;

        uint64_t operator()(const SharedKey& key) const noexcept { return ankerl::unordered_dense::hash<std::string_view>{}({ reinterpret_cast<const char*>(key.data()), sizeof(key) }); }
    };

    static void Put(Words& section, spv::Op opcode, std::span<const uint32_t> operands);
    static void PutString(Words& words, std::string_view text);
    /// The type or constant of these operands (the result type first), made once.
    Id Shared(spv::Op opcode, std::initializer_list<uint32_t> operands, bool hasResultType);
    Id Shared(spv::Op opcode, std::span<const uint32_t> operands, bool hasResultType);

    uint32_t m_version;
    Id m_bound = 1;
    Id m_glsl = 0;
    Words m_capabilities;
    Words m_imports;
    Words m_memoryModel;
    Words m_entryPoints;
    Words m_executionModes;
    Words m_names;
    Words m_decorations;
    /// Types, constants and global variables, in the order they were asked for.
    Words m_globals;
    Words m_functions;
    /// The open function: its head and first label, its variables, the rest.
    Words m_head;
    Words m_locals;
    Words m_body;
    ankerl::unordered_dense::map<SharedKey, Id, SharedKeyHash> m_shared;
    std::vector<spv::Capability> m_capabilityList;
};

} // namespace GxVk

#endif
