#include "engine/graphics/device/modern-programs/SpirvBarycentrics.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include "engine/graphics/device/modern-programs/Bytes.h"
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

bool IsChain(spv::Op op) {
    return op == spv::Op::OpAccessChain || op == spv::Op::OpInBoundsAccessChain;
}

} // namespace

bool RemoveBarycentrics(std::vector<uint32_t>& module, std::string* reason) {
    std::set<uint32_t> barycentrics;
    // The coordinates and every pointer into them.
    std::set<uint32_t> pointers;
    std::map<uint32_t, uint32_t> pointeeOfPointer;
    std::map<uint32_t, uint32_t> componentOfVector;
    bool shortInstruction = false;
    bool perVertex = false;
    bool interpolated = false;

    const bool whole = ForEachInstruction(module, [&](const Instruction& i) {
        if (i.Count() < FewestWords(i.op)) {
            shortInstruction = true;
            return false;
        }

        if (i.op == spv::Op::OpDecorate && i.Count() == 4 && i[2] == Word(spv::Decoration::BuiltIn)
            && (i[3] == Word(spv::BuiltIn::BaryCoordKHR) || i[3] == Word(spv::BuiltIn::BaryCoordNoPerspKHR))) {
            barycentrics.insert(i[1]);
            pointers.insert(i[1]);
        } else if (i.op == spv::Op::OpDecorate && i[2] == Word(spv::Decoration::PerVertexKHR)) {
            perVertex = true;
        } else if (i.op == spv::Op::OpTypePointer) {
            pointeeOfPointer[i[1]] = i[3];
        } else if (i.op == spv::Op::OpTypeVector) {
            componentOfVector[i[1]] = i[2];
        } else if (IsChain(i.op) && pointers.count(i[3])) {
            pointers.insert(i[2]);
        } else if (i.op == spv::Op::OpExtInst) {
            // An interpolation function takes the input itself, which a private variable cannot stand for.
            interpolated |= std::any_of(i.words.begin() + 5, i.words.end(), [&](uint32_t operand) { return pointers.count(operand) != 0; });
        }

        return true;
    });

    if (!whole || shortInstruction) {
        return Refuse(reason, "the translated program is not whole");
    }

    // An input read at each vertex asks a device for the same feature as the coordinates, and stays when they go.
    if (perVertex) {
        return Refuse(reason, "the program reads an input at the vertices of its triangle");
    }

    if (interpolated) {
        return Refuse(reason, "the program interpolates the barycentric coordinates itself");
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

        if (IsChain(i.op) && barycentrics.count(i[3])) {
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
        return Refuse(reason, "the barycentric coordinates are read in a way that is not known");
    }

    changed[BOUND_WORD] = nextId;
    module = std::move(changed);
    return true;
}

} // namespace ModernPrograms
