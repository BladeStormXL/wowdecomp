#include <algorithm>
#include <bit>
#include "engine/graphics/device/shader-translator/SpirvWriter.h"

namespace GxVk {

using enum spv::Op;

SpirvWriter::SpirvWriter(uint32_t version) : m_version(version) {
}

void SpirvWriter::Put(Words& section, spv::Op opcode, std::span<const uint32_t> operands) {
    const uint32_t count = static_cast<uint32_t>(operands.size()) + 1;
    section.push_back((count << spv::WordCountShift) | static_cast<uint32_t>(opcode));
    section.insert(section.end(), operands.begin(), operands.end());
}

// A literal string: UTF-8, nul-terminated, padded with nuls to a whole number of words.
void SpirvWriter::PutString(Words& words, std::string_view text) {
    const size_t count = text.size() / 4 + 1;
    const size_t first = words.size();
    words.resize(first + count, 0);

    for (size_t i = 0; i < text.size(); i++) {
        words[first + i / 4] |= static_cast<uint32_t>(static_cast<uint8_t>(text[i])) << (8 * (i % 4));
    }
}

SpirvWriter::Id SpirvWriter::Shared(spv::Op opcode, std::initializer_list<uint32_t> operands, bool hasResultType) {
    return this->Shared(opcode, std::span<const uint32_t>(operands.begin(), operands.size()), hasResultType);
}

SpirvWriter::Id SpirvWriter::Shared(spv::Op opcode, std::span<const uint32_t> operands, bool hasResultType) {
    // No two of an opcode's operand lists differ by zeros at the end alone: an id is never 0, and an opcode has one length.
    SharedKey key = {};
    key[0] = static_cast<uint32_t>(opcode);
    std::copy(operands.begin(), operands.end(), key.begin() + 1);
    const auto [entry, added] = this->m_shared.try_emplace(key, 0);

    if (!added) {
        return entry->second;
    }

    // The result id follows the result type when there is one.
    const Id id = this->NewId();
    entry->second = id;
    const size_t typeWords = hasResultType ? 1 : 0;
    this->m_globals.push_back((static_cast<uint32_t>(operands.size() + 2) << spv::WordCountShift) | static_cast<uint32_t>(opcode));
    this->m_globals.insert(this->m_globals.end(), operands.begin(), operands.begin() + typeWords);
    this->m_globals.push_back(id);
    this->m_globals.insert(this->m_globals.end(), operands.begin() + typeWords, operands.end());
    return id;
}

void SpirvWriter::Capability(spv::Capability capability) {
    for (const spv::Capability known : this->m_capabilityList) {
        if (known == capability) {
            return;
        }
    }

    this->m_capabilityList.push_back(capability);
    const uint32_t operand = static_cast<uint32_t>(capability);
    Put(this->m_capabilities, OpCapability, { &operand, 1 });
}

SpirvWriter::Id SpirvWriter::Glsl450() {
    if (!this->m_glsl) {
        this->m_glsl = this->NewId();
        Words words = { this->m_glsl };
        PutString(words, "GLSL.std.450");
        Put(this->m_imports, OpExtInstImport, words);
    }

    return this->m_glsl;
}

void SpirvWriter::MemoryModel(spv::AddressingModel addressing, spv::MemoryModel memory) {
    this->m_memoryModel.clear();
    const uint32_t operands[] = { static_cast<uint32_t>(addressing), static_cast<uint32_t>(memory) };
    Put(this->m_memoryModel, OpMemoryModel, operands);
}

void SpirvWriter::EntryPoint(spv::ExecutionModel model, Id function, std::string_view name, std::span<const Id> interface) {
    Words words = { static_cast<uint32_t>(model), function };
    PutString(words, name);
    words.insert(words.end(), interface.begin(), interface.end());
    Put(this->m_entryPoints, OpEntryPoint, words);
}

void SpirvWriter::ExecutionMode(Id function, spv::ExecutionMode mode, std::initializer_list<uint32_t> literals) {
    Words words = { function, static_cast<uint32_t>(mode) };
    words.insert(words.end(), literals.begin(), literals.end());
    Put(this->m_executionModes, OpExecutionMode, words);
}

void SpirvWriter::Name(Id id, std::string_view name) {
    Words words = { id };
    PutString(words, name);
    Put(this->m_names, OpName, words);
}

void SpirvWriter::Decorate(Id id, spv::Decoration decoration, std::initializer_list<uint32_t> literals) {
    Words words = { id, static_cast<uint32_t>(decoration) };
    words.insert(words.end(), literals.begin(), literals.end());
    Put(this->m_decorations, OpDecorate, words);
}

void SpirvWriter::MemberDecorate(Id structure, uint32_t member, spv::Decoration decoration, std::initializer_list<uint32_t> literals) {
    Words words = { structure, member, static_cast<uint32_t>(decoration) };
    words.insert(words.end(), literals.begin(), literals.end());
    Put(this->m_decorations, OpMemberDecorate, words);
}

SpirvWriter::Id SpirvWriter::TypeVoid() {
    return this->Shared(OpTypeVoid, {}, false);
}

SpirvWriter::Id SpirvWriter::TypeBool() {
    return this->Shared(OpTypeBool, {}, false);
}

SpirvWriter::Id SpirvWriter::TypeFloat() {
    return this->Shared(OpTypeFloat, { 32 }, false);
}

SpirvWriter::Id SpirvWriter::TypeInt(bool isSigned) {
    return this->Shared(OpTypeInt, { 32, isSigned ? 1u : 0u }, false);
}

SpirvWriter::Id SpirvWriter::TypeVector(Id component, uint32_t count) {
    return this->Shared(OpTypeVector, { component, count }, false);
}

SpirvWriter::Id SpirvWriter::TypePointer(spv::StorageClass storage, Id pointee) {
    return this->Shared(OpTypePointer, { static_cast<uint32_t>(storage), pointee }, false);
}

SpirvWriter::Id SpirvWriter::TypeFunction(Id result) {
    return this->Shared(OpTypeFunction, { result }, false);
}

SpirvWriter::Id SpirvWriter::TypeImage(spv::Dim dim) {
    // Sampled type, dim, depth 0, arrayed 0, multisampled 0, sampled 1 (with a sampler), format unknown.
    return this->Shared(OpTypeImage, { this->TypeFloat(), static_cast<uint32_t>(dim), 0, 0, 0, 1, static_cast<uint32_t>(spv::ImageFormat::Unknown) }, false);
}

SpirvWriter::Id SpirvWriter::TypeDepthImage(spv::Dim dim) {
    return this->Shared(OpTypeImage, { this->TypeFloat(), static_cast<uint32_t>(dim), 1, 0, 0, 1, static_cast<uint32_t>(spv::ImageFormat::Unknown) }, false);
}

SpirvWriter::Id SpirvWriter::TypeSampler() {
    return this->Shared(OpTypeSampler, {}, false);
}

SpirvWriter::Id SpirvWriter::TypeSampledImage(Id image) {
    return this->Shared(OpTypeSampledImage, { image }, false);
}

SpirvWriter::Id SpirvWriter::TypeArray(Id element, uint32_t length) {
    const Id lengthId = this->ConstUint(length);
    const Id id = this->NewId();
    const uint32_t operands[] = { id, element, lengthId };
    Put(this->m_globals, OpTypeArray, operands);
    return id;
}

SpirvWriter::Id SpirvWriter::TypeRuntimeArray(Id element) {
    const Id id = this->NewId();
    const uint32_t operands[] = { id, element };
    Put(this->m_globals, OpTypeRuntimeArray, operands);
    return id;
}

SpirvWriter::Id SpirvWriter::TypeStruct(std::initializer_list<Id> members) {
    const Id id = this->NewId();
    Words words = { id };
    words.insert(words.end(), members.begin(), members.end());
    Put(this->m_globals, OpTypeStruct, words);
    return id;
}

SpirvWriter::Id SpirvWriter::ConstFloat(float value) {
    return this->Shared(OpConstant, { this->TypeFloat(), std::bit_cast<uint32_t>(value) }, true);
}

SpirvWriter::Id SpirvWriter::ConstInt(int32_t value) {
    return this->Shared(OpConstant, { this->TypeInt(true), static_cast<uint32_t>(value) }, true);
}

SpirvWriter::Id SpirvWriter::ConstUint(uint32_t value) {
    return this->Shared(OpConstant, { this->TypeInt(false), value }, true);
}

SpirvWriter::Id SpirvWriter::ConstBool(bool value) {
    return this->Shared(value ? OpConstantTrue : OpConstantFalse, { this->TypeBool() }, true);
}

SpirvWriter::Id SpirvWriter::ConstComposite(Id type, std::span<const Id> parts) {
    Id operands[5] = { type };
    std::copy(parts.begin(), parts.end(), operands + 1);
    return this->Shared(OpConstantComposite, std::span<const Id>(operands, parts.size() + 1), true);
}

SpirvWriter::Id SpirvWriter::ConstNull(Id type) {
    return this->Shared(OpConstantNull, { type }, true);
}

SpirvWriter::Id SpirvWriter::GlobalVariable(Id pointerType, spv::StorageClass storage, Id initializer) {
    const Id id = this->NewId();
    Words words = { pointerType, id, static_cast<uint32_t>(storage) };

    if (initializer) {
        words.push_back(initializer);
    }

    Put(this->m_globals, OpVariable, words);
    return id;
}

SpirvWriter::Id SpirvWriter::BeginFunction(Id resultType, Id functionType) {
    const Id id = this->NewId();
    const uint32_t operands[] = { resultType, id, static_cast<uint32_t>(spv::FunctionControlMask::MaskNone), functionType };
    this->m_head.clear();
    this->m_locals.clear();
    this->m_body.clear();
    Put(this->m_head, OpFunction, operands);
    const uint32_t label = this->NewId();
    Put(this->m_head, OpLabel, { &label, 1 });
    return id;
}

SpirvWriter::Id SpirvWriter::LocalVariable(Id pointerType, Id initializer) {
    const Id id = this->NewId();
    Words words = { pointerType, id, static_cast<uint32_t>(spv::StorageClass::Function) };

    if (initializer) {
        words.push_back(initializer);
    }

    Put(this->m_locals, OpVariable, words);
    return id;
}

void SpirvWriter::Label(Id label) {
    Put(this->m_body, OpLabel, { &label, 1 });
}

void SpirvWriter::EndFunction() {
    this->m_functions.insert(this->m_functions.end(), this->m_head.begin(), this->m_head.end());
    this->m_functions.insert(this->m_functions.end(), this->m_locals.begin(), this->m_locals.end());
    this->m_functions.insert(this->m_functions.end(), this->m_body.begin(), this->m_body.end());
    Put(this->m_functions, OpFunctionEnd, {});
    this->m_head.clear();
    this->m_locals.clear();
    this->m_body.clear();
}

SpirvWriter::Id SpirvWriter::Op(spv::Op opcode, Id resultType, std::initializer_list<uint32_t> operands) {
    return this->Op(opcode, resultType, std::span<const uint32_t>(operands.begin(), operands.size()));
}

SpirvWriter::Id SpirvWriter::Op(spv::Op opcode, Id resultType, std::span<const uint32_t> operands) {
    const Id id = this->NewId();
    this->m_body.push_back(static_cast<uint32_t>((operands.size() + 3) << spv::WordCountShift) | static_cast<uint32_t>(opcode));
    this->m_body.push_back(resultType);
    this->m_body.push_back(id);
    this->m_body.insert(this->m_body.end(), operands.begin(), operands.end());
    return id;
}

void SpirvWriter::OpVoid(spv::Op opcode, std::initializer_list<uint32_t> operands) {
    Put(this->m_body, opcode, std::span<const uint32_t>(operands.begin(), operands.size()));
}

void SpirvWriter::OpVoid(spv::Op opcode, std::span<const uint32_t> operands) {
    Put(this->m_body, opcode, operands);
}

SpirvWriter::Id SpirvWriter::Glsl(GLSLstd450 instruction, Id resultType, std::initializer_list<Id> operands) {
    uint32_t words[5] = { this->Glsl450(), static_cast<uint32_t>(instruction) };
    std::copy(operands.begin(), operands.end(), words + 2);
    return this->Op(OpExtInst, resultType, std::span<const uint32_t>(words, operands.size() + 2));
}

std::vector<uint32_t> SpirvWriter::Finish() {
    // Header: magic, version, generator (0: none registered), bound, schema.
    Words module = { spv::MagicNumber, this->m_version, 0, this->m_bound, 0 };
    module.reserve(5 + this->m_capabilities.size() + this->m_imports.size() + this->m_memoryModel.size() + this->m_entryPoints.size() + this->m_executionModes.size() + this->m_names.size() + this->m_decorations.size() + this->m_globals.size() + this->m_functions.size());

    for (const Words* section : { &this->m_capabilities, &this->m_imports, &this->m_memoryModel, &this->m_entryPoints, &this->m_executionModes, &this->m_names, &this->m_decorations, &this->m_globals, &this->m_functions }) {
        module.insert(module.end(), section->begin(), section->end());
    }

    return module;
}

} // namespace GxVk
