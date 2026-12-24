#include "engine/graphics/device/modern-programs/SpirvBarycentrics.h"

#include <cstring>
#include <map>
#include <set>
#include <string_view>
#include "engine/graphics/device/modern-programs/SpirvModule.h"

namespace ModernPrograms {

using namespace Spirv;

namespace {

/// The name an OpExtension gives: the bytes of its words up to the first zero.
std::string ExtensionName(const Instruction& instruction) {
    const std::span<const uint32_t> words = instruction.words.subspan(1);
    std::string name(words.size() * sizeof(uint32_t), '\0');
    std::memcpy(name.data(), words.data(), name.size());
    name.resize(std::strlen(name.c_str()));
    return name;
}

} // namespace

bool RemoveBarycentrics(std::vector<uint32_t>& module, std::string* reason) {
    std::set<uint32_t> barycentrics;
    std::map<uint32_t, uint32_t> pointeeOfPointer;
    std::map<uint32_t, uint32_t> componentOfVector;
    bool shortInstruction = false;

    const bool whole = ForEachInstruction(module, [&](const Instruction& i) {
        if (i.Count() < FewestWords(i.op)) {
            shortInstruction = true;
            return false;
        }

        if (i.op == spv::Op::OpDecorate && i.Count() == 4 && i[2] == Word(spv::Decoration::BuiltIn)
            && (i[3] == Word(spv::BuiltIn::BaryCoordKHR) || i[3] == Word(spv::BuiltIn::BaryCoordNoPerspKHR))) {
            barycentrics.insert(i[1]);
        } else if (i.op == spv::Op::OpTypePointer) {
            pointeeOfPointer[i[1]] = i[3];
        } else if (i.op == spv::Op::OpTypeVector) {
            componentOfVector[i[1]] = i[2];
        }

        return true;
    });

    if (!whole || shortInstruction) {
        if (reason) {
            *reason = "the translated program is not whole";
        }

        return false;
    }

    if (barycentrics.empty()) {
        return true;
    }

    std::vector<uint32_t> changed(module.begin(), module.begin() + HEADER_WORDS);
    changed.reserve(module.size() + 32);
    uint32_t nextId = module[BOUND_WORD];
    std::map<uint32_t, uint32_t> privatePointerTo;
    bool unknownType = false;

    // A pointer type is declared where it is first needed: before the variable that stands for an input.
    const auto privatePointer = [&](uint32_t type) {
        uint32_t& pointer = privatePointerTo[type];

        if (pointer == 0) {
            pointer = nextId++;
            Emit(changed, spv::Op::OpTypePointer, { pointer, Word(spv::StorageClass::Private), type });
        }

        return pointer;
    };

    ForEachInstruction(module, [&](const Instruction& i) {
        if (i.op == spv::Op::OpCapability && i[1] == Word(spv::Capability::FragmentBarycentricKHR)) {
            return true;
        }

        if (i.op == spv::Op::OpExtension && ExtensionName(i).find("barycentric") != std::string::npos) {
            return true;
        }

        if (i.op == spv::Op::OpDecorate && barycentrics.count(i[1])) {
            return true;
        }

        if (i.op == spv::Op::OpVariable && barycentrics.count(i[2])) {
            const auto vector = pointeeOfPointer.find(i[1]);
            const auto component = vector != pointeeOfPointer.end() ? componentOfVector.find(vector->second) : componentOfVector.end();

            if (component == componentOfVector.end()) {
                unknownType = true;
                return false;
            }

            const uint32_t pointer = privatePointer(vector->second);
            const uint32_t zero = nextId++;
            // What reads one of its components needs this type.
            privatePointer(component->second);
            Emit(changed, spv::Op::OpConstantNull, { vector->second, zero });
            Emit(changed, spv::Op::OpVariable, { pointer, i[2], Word(spv::StorageClass::Private), zero });
            return true;
        }

        const size_t at = changed.size();
        changed.insert(changed.end(), i.words.begin(), i.words.end());

        if ((i.op == spv::Op::OpAccessChain || i.op == spv::Op::OpInBoundsAccessChain) && barycentrics.count(i[3])) {
            const auto pointee = pointeeOfPointer.find(i[1]);
            const auto pointer = pointee != pointeeOfPointer.end() ? privatePointerTo.find(pointee->second) : privatePointerTo.end();

            if (pointer == privatePointerTo.end()) {
                unknownType = true;
                return false;
            }

            changed[at + 1] = pointer->second;
        }

        return true;
    });

    if (unknownType) {
        if (reason) {
            *reason = "the barycentric coordinates are read in a way that is not known";
        }

        return false;
    }

    changed[BOUND_WORD] = nextId;
    module = std::move(changed);
    return true;
}

} // namespace ModernPrograms
