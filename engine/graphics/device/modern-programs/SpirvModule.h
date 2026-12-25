#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <vector>
#include <spirv/unified1/spirv.hpp11>

// What the steps that change a SPIR-V module in memory share: reading its instructions one by one and writing new ones.

namespace ModernPrograms::Spirv {

/// Magic, version, generator, bound of the ids, schema.
constexpr size_t HEADER_WORDS = 5;
constexpr size_t BOUND_WORD = 3;
/// The highest bound of the ids a module may have: every id is under it.
constexpr uint32_t MOST_IDS = 0x3FFFFF;

/**
 * One instruction of a module: its first word holds the count of its words and its operation.
 */
struct Instruction {
    spv::Op op;
    std::span<const uint32_t> words;

    /// A word of the instruction, the first being word 0; 0 for a word it does not have.
    uint32_t operator[](size_t word) const { return word < this->words.size() ? this->words[word] : 0; }

    size_t Count() const { return this->words.size(); }
};

/**
 * Gives each instruction of a module to @p visit, which returns false to stop there.
 *
 * @return false for a module whose instructions do not end where it ends
 */
template <typename Visit>
bool ForEachInstruction(std::span<const uint32_t> module, Visit&& visit) {
    if (module.size() < HEADER_WORDS) {
        return false;
    }

    for (size_t at = HEADER_WORDS; at < module.size();) {
        const size_t count = module[at] >> 16;

        if (count == 0 || count > module.size() - at) {
            return false;
        }

        if (!visit(Instruction{ static_cast<spv::Op>(module[at] & 0xFFFF), module.subspan(at, count) })) {
            return true;
        }

        at += count;
    }

    return true;
}

/// The fewest words an instruction must have for the steps here to read its operands by number.
inline size_t FewestWords(spv::Op op) {
    switch (op) {
        case spv::Op::OpCapability:
        case spv::Op::OpTypeSampler:
        case spv::Op::OpTypeStruct:
        case spv::Op::OpExtension:
            return 2;
        case spv::Op::OpDecorate:
        case spv::Op::OpTypeFloat:
        case spv::Op::OpTypeRuntimeArray:
        case spv::Op::OpTypeArray:
        case spv::Op::OpStore:
        case spv::Op::OpCopyMemory:
            return 3;
        case spv::Op::OpEntryPoint:
        case spv::Op::OpMemberDecorate:
        case spv::Op::OpTypeInt:
        case spv::Op::OpTypeVector:
        case spv::Op::OpTypePointer:
        case spv::Op::OpVariable:
        case spv::Op::OpLoad:
        case spv::Op::OpCopyObject:
        case spv::Op::OpImage:
        case spv::Op::OpAccessChain:
        case spv::Op::OpInBoundsAccessChain:
        case spv::Op::OpFunctionCall:
            return 4;
        case spv::Op::OpFunction:
        case spv::Op::OpSampledImage:
        case spv::Op::OpExtInst:
            return 5;
        case spv::Op::OpTypeImage:
            return 9;
        default:
            return 1;
    }
}

/// Adds an instruction to a module that is being written.
inline void Emit(std::vector<uint32_t>& module, spv::Op op, std::initializer_list<uint32_t> operands) {
    module.push_back(static_cast<uint32_t>(operands.size() + 1) << 16 | static_cast<uint32_t>(op));
    module.insert(module.end(), operands);
}

/// The number of an enumeration of SPIR-V, as an operand.
template <typename Enumeration>
constexpr uint32_t Word(Enumeration value) {
    return static_cast<uint32_t>(value);
}

} // namespace ModernPrograms::Spirv
