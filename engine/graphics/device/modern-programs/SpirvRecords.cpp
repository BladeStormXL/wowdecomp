#include "engine/graphics/device/modern-programs/SpirvRecords.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>
#include "engine/graphics/device/modern-programs/Bytes.h"
#include "engine/graphics/device/modern-programs/SpirvModule.h"

namespace ModernPrograms {

using namespace Spirv;

namespace {

struct PointerType {
    uint32_t storage = 0;
    uint32_t pointee = 0;
};

struct ImageType {
    uint32_t dimension = 0;
    /// 2 for an image that is written or read without a sampler.
    uint32_t sampled = 0;
};

/**
 * What the declarations of a module say, as far as the rewrite needs them.
 */
struct Declarations {
    std::map<uint32_t, PointerType> pointers;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> pointerTo;
    std::map<uint32_t, uint32_t> typeOfVariable;
    std::map<uint32_t, uint32_t> storageOfVariable;
    std::map<uint32_t, uint32_t> elementOfArray;
    std::map<uint32_t, uint32_t> setOf;
    std::map<uint32_t, uint32_t> bindingOf;
    std::map<uint32_t, uint32_t> locationOf;
    std::map<uint32_t, uint32_t> bytesOfType;
    std::map<uint32_t, std::vector<uint32_t>> membersOfStruct;
    std::map<uint32_t, std::map<uint32_t, uint32_t>> memberOffsets;
    std::map<uint32_t, ImageType> images;
    std::set<uint32_t> samplers;
    std::set<uint32_t> blocks;
    std::set<uint32_t> capabilities;
    /// What the module already marks as not uniform.
    std::set<uint32_t> nonUniform;
    spv::ExecutionModel model = spv::ExecutionModel::Max;
    uint32_t entryPoint = 0;
    uint32_t entryPoints = 0;
    uint32_t unsignedType = 0;
    uint32_t pushConstants = 0;
    /// Places in the module, in words: 0 when there is none.
    size_t lastCapability = 0;
    size_t firstDecoration = 0;
    size_t firstFunction = 0;

    PointerType Pointer(uint32_t type) const {
        const auto found = this->pointers.find(type);
        return found != this->pointers.end() ? found->second : PointerType();
    }

    void Read(const Instruction& i, size_t at) {
        switch (i.op) {
            case spv::Op::OpCapability:
                this->capabilities.insert(i[1]);
                this->lastCapability = at;
                break;
            case spv::Op::OpEntryPoint:
                this->entryPoints++;
                this->model = static_cast<spv::ExecutionModel>(i[1]);
                this->entryPoint = i[2];
                break;
            case spv::Op::OpDecorate:
                if (this->firstDecoration == 0) {
                    this->firstDecoration = at;
                }

                if (i[2] == Word(spv::Decoration::Block)) {
                    this->blocks.insert(i[1]);
                } else if (i[2] == Word(spv::Decoration::DescriptorSet)) {
                    this->setOf[i[1]] = i[3];
                } else if (i[2] == Word(spv::Decoration::Binding)) {
                    this->bindingOf[i[1]] = i[3];
                } else if (i[2] == Word(spv::Decoration::Location)) {
                    this->locationOf[i[1]] = i[3];
                } else if (i[2] == Word(spv::Decoration::NonUniform)) {
                    this->nonUniform.insert(i[1]);
                }

                break;
            case spv::Op::OpMemberDecorate:
                if (this->firstDecoration == 0) {
                    this->firstDecoration = at;
                }

                if (i[3] == Word(spv::Decoration::Offset)) {
                    this->memberOffsets[i[1]][i[2]] = i[4];
                }

                break;
            case spv::Op::OpTypeInt:
                this->bytesOfType[i[1]] = i[2] / 8;

                if (i[2] == 32 && i[3] == 0) {
                    this->unsignedType = i[1];
                }

                break;
            case spv::Op::OpTypeFloat:
                this->bytesOfType[i[1]] = i[2] / 8;
                break;
            case spv::Op::OpTypeVector: {
                const auto component = this->bytesOfType.find(i[2]);

                if (component != this->bytesOfType.end()) {
                    this->bytesOfType[i[1]] = component->second * i[3];
                }

                break;
            }
            case spv::Op::OpTypeImage:
                this->images[i[1]] = { i[3], i[7] };
                break;
            case spv::Op::OpTypeSampler:
                this->samplers.insert(i[1]);
                break;
            case spv::Op::OpTypeArray:
            case spv::Op::OpTypeRuntimeArray:
                this->elementOfArray[i[1]] = i[2];
                break;
            case spv::Op::OpTypeStruct:
                this->membersOfStruct[i[1]].assign(i.words.begin() + 2, i.words.end());
                break;
            case spv::Op::OpTypePointer:
                this->pointers[i[1]] = { i[2], i[3] };
                this->pointerTo[{ i[2], i[3] }] = i[1];
                break;
            case spv::Op::OpVariable:
                this->typeOfVariable[i[2]] = i[1];
                this->storageOfVariable[i[2]] = i[3];

                if (i[3] == Word(spv::StorageClass::PushConstant)) {
                    this->pushConstants = i[2];
                }

                break;
            default:
                break;
        }
    }
};

/// The capability a device needs for an array of this kind of descriptor to be read with an index that is not uniform.
uint32_t NonUniformCapability(const Declarations& declared, uint32_t element, uint32_t storage) {
    const auto image = declared.images.find(element);

    if (image != declared.images.end()) {
        const bool written = image->second.sampled == 2;

        if (image->second.dimension == Word(spv::Dim::SubpassData)) {
            return Word(spv::Capability::InputAttachmentArrayNonUniformIndexing);
        }

        if (image->second.dimension == Word(spv::Dim::Buffer)) {
            return Word(written ? spv::Capability::StorageTexelBufferArrayNonUniformIndexing : spv::Capability::UniformTexelBufferArrayNonUniformIndexing);
        }

        return Word(written ? spv::Capability::StorageImageArrayNonUniformIndexing : spv::Capability::SampledImageArrayNonUniformIndexing);
    }

    if (declared.samplers.count(element)) {
        return Word(spv::Capability::SampledImageArrayNonUniformIndexing);
    }

    if (declared.blocks.count(element)) {
        if (storage == Word(spv::StorageClass::Uniform)) {
            return Word(spv::Capability::UniformBufferArrayNonUniformIndexing);
        }

        if (storage == Word(spv::StorageClass::StorageBuffer)) {
            return Word(spv::Capability::StorageBufferArrayNonUniformIndexing);
        }
    }

    return 0;
}

} // namespace

bool NumberRecords(std::vector<uint32_t>& module, RecordForm form, const RecordsPlace& place, RecordsResult& result, std::string* reason) {
    result = {};

    if (form == RecordForm::Single) {
        return true;
    }

    const bool byDraw = form == RecordForm::NumberedByDraw;
    const std::span<const uint32_t> words(module);

    // What the module declares, up to its first function.
    Declarations declared;
    bool shortInstruction = false;
    size_t at = HEADER_WORDS;

    const bool whole = ForEachInstruction(words, [&](const Instruction& i) {
        if (i.Count() < FewestWords(i.op)) {
            shortInstruction = true;
            return false;
        }

        if (i.op == spv::Op::OpFunction && declared.firstFunction == 0) {
            declared.firstFunction = at;
        }

        if (declared.firstFunction == 0) {
            declared.Read(i, at);
        }

        at += i.Count();
        return true;
    });

    if (!whole || shortInstruction) {
        return Refuse(reason, "the translated program is not whole");
    }

    if (declared.entryPoints != 1 || declared.firstDecoration == 0 || declared.lastCapability == 0 || declared.firstFunction == 0) {
        return Refuse(reason, declared.entryPoints > 1 ? "several entry points" : "no entry point");
    }

    const bool vertex = declared.model == spv::ExecutionModel::Vertex;
    const bool pixel = declared.model == spv::ExecutionModel::Fragment;

    if (byDraw && !vertex && !pixel) {
        return Refuse(reason, "only vertex and pixel programs can take the record number from the draw");
    }

    // The records: the uniform block at the place.
    uint32_t records = 0;

    for (const auto& [variable, storage] : declared.storageOfVariable) {
        const auto set = declared.setOf.find(variable);
        const auto binding = declared.bindingOf.find(variable);

        if (storage == Word(spv::StorageClass::Uniform) && set != declared.setOf.end() && binding != declared.bindingOf.end() && set->second == place.set && binding->second == place.binding) {
            records = variable;
        }
    }

    // A vertex program hands the record number on even when it reads no record itself.
    const bool handsOn = byDraw && vertex;

    if (records == 0 && !handsOn) {
        return true;
    }

    if (declared.pushConstants != 0) {
        return Refuse(reason, "the program already has push constants");
    }

    if (declared.unsignedType == 0) {
        return Refuse(reason, "the program has no unsigned 32-bit type");
    }

    if (byDraw) {
        const uint32_t carrying = Word(vertex ? spv::StorageClass::Output : spv::StorageClass::Input);

        for (const auto& [variable, location] : declared.locationOf) {
            const auto storage = declared.storageOfVariable.find(variable);

            if (location == place.location && storage != declared.storageOfVariable.end() && storage->second == carrying) {
                return Refuse(reason, "the location of the record number is taken");
            }
        }
    }

    const uint32_t recordsPointer = records ? declared.typeOfVariable[records] : 0;
    const uint32_t recordType = declared.Pointer(recordsPointer).pointee;

    if (records != 0) {
        const auto members = declared.membersOfStruct.find(recordType);

        if (!declared.blocks.count(recordType) || members == declared.membersOfStruct.end()) {
            return Refuse(reason, "the record is not a block");
        }

        for (const auto& [variable, type] : declared.typeOfVariable) {
            if (variable != records && type == recordsPointer) {
                return Refuse(reason, "the type of the record is used by something else");
            }
        }

        uint32_t end = 0;

        for (uint32_t member = 0; member < members->second.size(); member++) {
            const auto bytes = declared.bytesOfType.find(members->second[member]);
            const auto& offsets = declared.memberOffsets[recordType];
            const auto offset = offsets.find(member);

            if (bytes == declared.bytesOfType.end() || offset == offsets.end()) {
                return Refuse(reason, "a member of the record has no known size");
            }

            end = std::max(end, offset->second + bytes->second);
        }

        // A multiple of 16 is right under the strictest layout rule.
        result.recordBytes = (end + 15) / 16 * 16;
    }

    // What the functions do with the records, and what they reach through arrays of descriptors.
    std::set<uint32_t> nonUniform;
    std::set<uint32_t> wantedCapabilities;
    std::set<uint32_t> recordMemberPointers;
    bool usedWhole = false;

    ForEachInstruction(words.subspan(declared.firstFunction - HEADER_WORDS), [&](const Instruction& i) {
        if (i.Count() < FewestWords(i.op)) {
            shortInstruction = true;
            return false;
        }

        const bool chain = i.op == spv::Op::OpAccessChain || i.op == spv::Op::OpInBoundsAccessChain;

        if (records != 0) {
            if (i.op == spv::Op::OpLoad || i.op == spv::Op::OpCopyObject) {
                usedWhole |= i[3] == records;
            } else if (i.op == spv::Op::OpStore || i.op == spv::Op::OpCopyMemory) {
                usedWhole |= i[1] == records || i[2] == records;
            } else if (i.op == spv::Op::OpFunctionCall) {
                usedWhole |= std::find(i.words.begin() + 4, i.words.end(), records) != i.words.end();
            } else if (chain && i[3] == records) {
                recordMemberPointers.insert(i[1]);
            }
        }

        if (!byDraw) {
            return true;
        }

        if (chain) {
            // A chain that goes on from a marked one reaches the same descriptor.
            if (nonUniform.count(i[3])) {
                nonUniform.insert(i[2]);
                return true;
            }

            const auto storage = declared.storageOfVariable.find(i[3]);

            if (storage == declared.storageOfVariable.end() || i[3] == records) {
                return true;
            }

            const auto array = declared.elementOfArray.find(declared.Pointer(declared.typeOfVariable[i[3]]).pointee);
            const uint32_t capability = array != declared.elementOfArray.end() ? NonUniformCapability(declared, array->second, storage->second) : 0;

            if (capability != 0) {
                nonUniform.insert(i[2]);
                wantedCapabilities.insert(capability);
            }
        } else if (i.op == spv::Op::OpLoad || i.op == spv::Op::OpCopyObject || i.op == spv::Op::OpImage) {
            if (nonUniform.count(i[3])) {
                nonUniform.insert(i[2]);
            }
        } else if (i.op == spv::Op::OpSampledImage) {
            if (nonUniform.count(i[3]) || nonUniform.count(i[4])) {
                nonUniform.insert(i[2]);
            }
        }

        return true;
    });

    if (shortInstruction) {
        return Refuse(reason, "the translated program is not whole");
    }

    if (usedWhole) {
        return Refuse(reason, "the record is used whole");
    }

    if (!nonUniform.empty()) {
        wantedCapabilities.insert(Word(spv::Capability::ShaderNonUniform));
    }

    if (handsOn) {
        wantedCapabilities.insert(Word(spv::Capability::DrawParameters));
    }

    // The new ids.
    uint32_t nextId = module[BOUND_WORD];
    const bool reads = records != 0;
    const bool usesPush = handsOn || (reads && (!byDraw || vertex));
    const uint32_t unsignedType = declared.unsignedType;
    const uint32_t zero = nextId++;
    const uint32_t arrayType = reads ? nextId++ : 0;
    const uint32_t holderType = reads ? nextId++ : 0;
    const uint32_t pushType = usesPush ? nextId++ : 0;
    const uint32_t pushPointer = usesPush ? nextId++ : 0;
    const uint32_t pushVariable = usesPush ? nextId++ : 0;
    // Pointer types the module does not have yet, declared after all its types.
    std::vector<uint32_t> newPointerTypes;

    const auto pointerTo = [&](spv::StorageClass storage, uint32_t pointee) {
        uint32_t& pointer = declared.pointerTo[{ Word(storage), pointee }];

        if (pointer == 0) {
            pointer = nextId++;
            Emit(newPointerTypes, spv::Op::OpTypePointer, { pointer, Word(storage), pointee });
        }

        return pointer;
    };

    const uint32_t pushNumberPointer = usesPush ? pointerTo(spv::StorageClass::PushConstant, unsignedType) : 0;
    const uint32_t drawIndex = handsOn ? nextId++ : 0;
    // The vertex output or the pixel input that carries the number.
    const uint32_t carried = byDraw ? nextId++ : 0;
    const uint32_t inputPointer = byDraw ? pointerTo(spv::StorageClass::Input, unsignedType) : 0;
    const uint32_t outputPointer = handsOn ? pointerTo(spv::StorageClass::Output, unsignedType) : 0;
    // The pointer type of each read of a member, in the storage class of the array.
    std::map<uint32_t, uint32_t> inStorageBuffer;

    for (const uint32_t type : recordMemberPointers) {
        inStorageBuffer[type] = pointerTo(spv::StorageClass::StorageBuffer, declared.Pointer(type).pointee);
    }

    // The new module.
    std::vector<uint32_t> changed(module.begin(), module.begin() + HEADER_WORDS);
    changed.reserve(module.size() + 256);
    bool numberRead = true;
    uint32_t function = 0;
    uint32_t number = 0;
    at = HEADER_WORDS;

    ForEachInstruction(words, [&](const Instruction& i) {
        const size_t here = at;
        at += i.Count();

        if (here == declared.firstDecoration) {
            if (reads) {
                Emit(changed, spv::Op::OpDecorate, { holderType, Word(spv::Decoration::Block) });
                Emit(changed, spv::Op::OpMemberDecorate, { holderType, 0, Word(spv::Decoration::Offset), 0 });
                Emit(changed, spv::Op::OpDecorate, { arrayType, Word(spv::Decoration::ArrayStride), result.recordBytes });
                Emit(changed, spv::Op::OpMemberDecorate, { holderType, 0, Word(spv::Decoration::NonWritable) });
            }

            if (usesPush) {
                Emit(changed, spv::Op::OpDecorate, { pushType, Word(spv::Decoration::Block) });
                Emit(changed, spv::Op::OpMemberDecorate, { pushType, 0, Word(spv::Decoration::Offset), place.pushOffset });
            }

            if (handsOn) {
                Emit(changed, spv::Op::OpDecorate, { drawIndex, Word(spv::Decoration::BuiltIn), Word(spv::BuiltIn::DrawIndex) });
            }

            if (byDraw) {
                Emit(changed, spv::Op::OpDecorate, { carried, Word(spv::Decoration::Location), place.location });

                if (pixel) {
                    Emit(changed, spv::Op::OpDecorate, { carried, Word(spv::Decoration::Flat) });
                }
            }

            for (const uint32_t id : nonUniform) {
                // A decoration may be given once only.
                if (!declared.nonUniform.count(id)) {
                    Emit(changed, spv::Op::OpDecorate, { id, Word(spv::Decoration::NonUniform) });
                }
            }
        }

        if (here == declared.firstFunction) {
            changed.insert(changed.end(), newPointerTypes.begin(), newPointerTypes.end());
            Emit(changed, spv::Op::OpConstant, { unsignedType, zero, 0 });

            if (usesPush) {
                Emit(changed, spv::Op::OpTypeStruct, { pushType, unsignedType });
                Emit(changed, spv::Op::OpTypePointer, { pushPointer, Word(spv::StorageClass::PushConstant), pushType });
                Emit(changed, spv::Op::OpVariable, { pushPointer, pushVariable, Word(spv::StorageClass::PushConstant) });
            }

            if (handsOn) {
                Emit(changed, spv::Op::OpVariable, { inputPointer, drawIndex, Word(spv::StorageClass::Input) });
                Emit(changed, spv::Op::OpVariable, { outputPointer, carried, Word(spv::StorageClass::Output) });
            } else if (byDraw) {
                Emit(changed, spv::Op::OpVariable, { inputPointer, carried, Word(spv::StorageClass::Input) });
            }
        }

        if (i.op == spv::Op::OpFunction) {
            numberRead = false;
            function = i[2];
        }

        // The record number is read once in each function, after its local variables.
        const bool opensFunction = i.op == spv::Op::OpFunction || i.op == spv::Op::OpFunctionParameter || i.op == spv::Op::OpLabel || i.op == spv::Op::OpVariable;

        if (!numberRead && !opensFunction && i.op != spv::Op::OpFunctionEnd) {
            numberRead = true;

            if (usesPush) {
                const uint32_t pointer = nextId++;
                number = nextId++;
                Emit(changed, spv::Op::OpAccessChain, { pushNumberPointer, pointer, pushVariable, zero });
                Emit(changed, spv::Op::OpLoad, { unsignedType, number, pointer });
            }

            if (handsOn) {
                const uint32_t draw = nextId++;
                const uint32_t sum = nextId++;
                Emit(changed, spv::Op::OpLoad, { unsignedType, draw, drawIndex });
                Emit(changed, spv::Op::OpIAdd, { unsignedType, sum, number, draw });
                number = sum;

                if (function == declared.entryPoint) {
                    Emit(changed, spv::Op::OpStore, { carried, number });
                }
            } else if (byDraw) {
                number = nextId++;
                Emit(changed, spv::Op::OpLoad, { unsignedType, number, carried });
            }
        }

        if (i.op == spv::Op::OpCapability && here == declared.lastCapability) {
            changed.insert(changed.end(), i.words.begin(), i.words.end());

            for (const uint32_t capability : wantedCapabilities) {
                if (!declared.capabilities.count(capability)) {
                    Emit(changed, spv::Op::OpCapability, { capability });
                }
            }

            return true;
        }

        if (i.op == spv::Op::OpEntryPoint) {
            const size_t start = changed.size();
            changed.insert(changed.end(), i.words.begin(), i.words.end());

            if (usesPush) {
                changed.push_back(pushVariable);
            }

            if (handsOn) {
                changed.push_back(drawIndex);
            }

            if (byDraw) {
                changed.push_back(carried);
            }

            changed[start] = static_cast<uint32_t>(changed.size() - start) << 16 | Word(spv::Op::OpEntryPoint);
            return true;
        }

        if (!reads) {
            changed.insert(changed.end(), i.words.begin(), i.words.end());
            return true;
        }

        if (i.op == spv::Op::OpDecorate && i[1] == recordType && i[2] == Word(spv::Decoration::Block)) {
            // The holder of the array is the block now.
            return true;
        }

        if (i.op == spv::Op::OpTypePointer && i[1] == recordsPointer) {
            Emit(changed, spv::Op::OpTypeRuntimeArray, { arrayType, recordType });
            Emit(changed, spv::Op::OpTypeStruct, { holderType, arrayType });
            Emit(changed, spv::Op::OpTypePointer, { recordsPointer, Word(spv::StorageClass::StorageBuffer), holderType });
            return true;
        }

        if (i.op == spv::Op::OpVariable && i[2] == records) {
            Emit(changed, spv::Op::OpVariable, { i[1], i[2], Word(spv::StorageClass::StorageBuffer) });
            return true;
        }

        if ((i.op == spv::Op::OpAccessChain || i.op == spv::Op::OpInBoundsAccessChain) && i[3] == records) {
            // Member 0 of the holder is the array; then the record; then what the program asked for.
            changed.push_back(static_cast<uint32_t>(i.Count() + 2) << 16 | Word(i.op));
            changed.insert(changed.end(), { inStorageBuffer[i[1]], i[2], records, zero, number });
            changed.insert(changed.end(), i.words.begin() + 4, i.words.end());
            return true;
        }

        changed.insert(changed.end(), i.words.begin(), i.words.end());
        return true;
    });

    changed[BOUND_WORD] = nextId;
    module = std::move(changed);
    result.changed = true;
    return true;
}

bool ReadsRecords(std::span<const uint32_t> module, const RecordsPlace& place) {
    std::map<uint32_t, uint32_t> setOf;
    std::map<uint32_t, uint32_t> bindingOf;
    uint32_t records = 0;
    bool reads = false;

    ForEachInstruction(module, [&](const Instruction& i) {
        if (i.Count() < FewestWords(i.op)) {
            return false;
        }

        if (i.op == spv::Op::OpDecorate && i[2] == Word(spv::Decoration::DescriptorSet)) {
            setOf[i[1]] = i[3];
        } else if (i.op == spv::Op::OpDecorate && i[2] == Word(spv::Decoration::Binding)) {
            bindingOf[i[1]] = i[3];
        } else if (i.op == spv::Op::OpVariable && (i[3] == Word(spv::StorageClass::Uniform) || i[3] == Word(spv::StorageClass::StorageBuffer))) {
            const auto set = setOf.find(i[2]);
            const auto binding = bindingOf.find(i[2]);

            if (set != setOf.end() && binding != bindingOf.end() && set->second == place.set && binding->second == place.binding) {
                records = i[2];
            }
        } else if ((i.op == spv::Op::OpAccessChain || i.op == spv::Op::OpInBoundsAccessChain) && records != 0 && i[3] == records) {
            reads = true;
            return false;
        }

        return true;
    });

    return reads;
}

} // namespace ModernPrograms
