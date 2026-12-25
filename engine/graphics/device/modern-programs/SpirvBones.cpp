// The table that says which operations give an id: it has to be asked for before the first include of the header.
#define SPV_ENABLE_UTILITY_CODE
#include <spirv/unified1/spirv.hpp11>

#include "engine/graphics/device/modern-programs/SpirvBones.h"

#include <map>
#include <set>
#include <utility>
#include "engine/graphics/device/modern-programs/Bytes.h"
#include "engine/graphics/device/modern-programs/SpirvModule.h"

namespace ModernPrograms {

using namespace Spirv;

namespace {

/// The rows of a matrix, and so of a bone.
constexpr uint32_t ROWS = 3;
constexpr uint32_t ROW_BYTES = 16;
/// The most terms a sum is followed through. The row of a bone has two.
constexpr size_t MOST_TERMS = 8;

struct PointerType {
    uint32_t storage = 0;
    uint32_t pointee = 0;
};

struct VectorType {
    uint32_t component = 0;
    uint32_t count = 0;
};

/**
 * A whole number as a sum: each term an id times a number, plus a constant. Unsigned arithmetic wraps, and so do the sums
 * here.
 */
struct Sum {
    std::map<uint32_t, uint32_t> terms;
    uint32_t constant = 0;

    bool IsConstant() const { return this->terms.empty(); }

    void Add(const Sum& other) {
        for (const auto& [id, times] : other.terms) {
            if ((this->terms[id] += times) == 0) {
                this->terms.erase(id);
            }
        }

        this->constant += other.constant;
    }

    void Scale(uint32_t by) {
        if (by == 0) {
            this->terms.clear();
        }

        for (auto& [id, times] : this->terms) {
            times *= by;
        }

        this->constant *= by;
    }
};

/// A read of a row of a bone that is sent elsewhere.
struct Read {
    /// The word of the module where the access chain starts.
    size_t at = 0;
    uint32_t source = 0;
    uint32_t firstOfCopy = 0;
    uint32_t bone = 0;
    uint32_t row = 0;
};

/// What is read once for a block and a way to number the copies: the addresses and the first bone of the copy.
struct Shared {
    uint32_t source = 0;
    /// The id that is the matrices of a copy times the copy number, after which the reads are put.
    uint32_t matricesBefore = 0;
    uint32_t copy = 0;
    uint32_t rows = 0;
    uint32_t first = 0;
};

/**
 * What the pass knows of a module.
 */
struct Reader {
    std::span<const uint32_t> words;
    std::map<uint32_t, PointerType> pointers;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> pointerTo;
    std::map<uint32_t, VectorType> vectors;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> vectorOf;
    std::map<uint32_t, std::vector<uint32_t>> membersOfStruct;
    std::map<uint32_t, std::map<uint32_t, uint32_t>> memberOffsets;
    std::map<uint32_t, uint32_t> constants;
    std::map<uint32_t, uint32_t> constantOf;
    std::map<uint32_t, PointerType> variables;
    std::map<uint32_t, uint32_t> setOf;
    std::map<uint32_t, uint32_t> bindingOf;
    std::map<uint32_t, uint32_t> locationOf;
    std::map<uint32_t, uint32_t> builtInOf;
    std::set<uint32_t> floats;
    std::set<uint32_t> wholeNumbers;
    std::map<uint32_t, uint32_t> strides;
    /// Every id an instruction gives.
    std::set<uint32_t> given;
    bool givenTwice = false;
    uint32_t highestGiven = 0;
    /// Where the instruction that gives an id starts, for the operations the pass looks into.
    std::map<uint32_t, size_t> definedAt;
    std::map<uint32_t, Sum> sums;
    spv::ExecutionModel model = spv::ExecutionModel::Max;
    uint32_t entryPoints = 0;
    uint32_t unsignedType = 0;
    size_t firstDecoration = 0;
    size_t firstFunction = 0;

    PointerType Pointer(uint32_t type) const {
        const auto found = this->pointers.find(type);
        return found != this->pointers.end() ? found->second : PointerType();
    }

    void Give(uint32_t id) {
        this->givenTwice |= !this->given.insert(id).second;
        this->highestGiven = id > this->highestGiven ? id : this->highestGiven;
    }

    /// Notes the id an instruction gives.
    void NoteGiven(const Instruction& i) {
        bool gives = false;
        bool hasType = false;
        spv::HasResultAndType(i.op, &gives, &hasType);

        if (gives) {
            this->Give(i[hasType ? 2 : 1]);
        }
    }

    void Declare(const Instruction& i, size_t at) {
        switch (i.op) {
            case spv::Op::OpEntryPoint:
                this->entryPoints++;
                this->model = static_cast<spv::ExecutionModel>(i[1]);
                break;
            case spv::Op::OpDecorate:
                if (this->firstDecoration == 0) {
                    this->firstDecoration = at;
                }

                if (i[2] == Word(spv::Decoration::DescriptorSet)) {
                    this->setOf[i[1]] = i[3];
                } else if (i[2] == Word(spv::Decoration::Binding)) {
                    this->bindingOf[i[1]] = i[3];
                } else if (i[2] == Word(spv::Decoration::Location)) {
                    this->locationOf[i[1]] = i[3];
                } else if (i[2] == Word(spv::Decoration::BuiltIn) && i.Count() > 3) {
                    this->builtInOf[i[1]] = i[3];
                } else if (i[2] == Word(spv::Decoration::ArrayStride) && i.Count() > 3) {
                    this->strides[i[1]] = i[3];
                }

                break;
            case spv::Op::OpMemberDecorate:
                if (this->firstDecoration == 0) {
                    this->firstDecoration = at;
                }

                if (i[3] == Word(spv::Decoration::Offset) && i.Count() > 4) {
                    this->memberOffsets[i[1]][i[2]] = i[4];
                }

                break;
            case spv::Op::OpTypeInt:
                this->wholeNumbers.insert(i[1]);

                if (i[2] == 32 && i[3] == 0 && this->unsignedType == 0) {
                    this->unsignedType = i[1];
                }

                break;
            case spv::Op::OpTypeFloat:
                if (i[2] == 32) {
                    this->floats.insert(i[1]);
                }

                break;
            case spv::Op::OpTypeVector:
                this->vectors[i[1]] = { i[2], i[3] };
                this->vectorOf[{ i[2], i[3] }] = i[1];
                break;
            case spv::Op::OpTypeStruct:
                this->membersOfStruct[i[1]].assign(i.words.begin() + 2, i.words.end());
                break;
            case spv::Op::OpTypePointer:
                this->pointers[i[1]] = { i[2], i[3] };
                this->pointerTo[{ i[2], i[3] }] = i[1];
                break;
            case spv::Op::OpConstant:
                if (i[1] == this->unsignedType && this->unsignedType != 0 && i.Count() == 4) {
                    this->constants[i[2]] = i[3];
                    this->constantOf.emplace(i[3], i[2]);
                }

                break;
            case spv::Op::OpVariable:
                this->variables[i[2]] = { i[3], i[1] };
                break;
            default:
                break;
        }
    }

    /// The instruction that gives an id, if it has the operation asked for; one without words else.
    Instruction Defined(uint32_t id, spv::Op op) const {
        const auto found = this->definedAt.find(id);

        if (found == this->definedAt.end()) {
            return { spv::Op::OpNop, {} };
        }

        const size_t at = found->second;
        const Instruction i = { static_cast<spv::Op>(this->words[at] & 0xFFFF), this->words.subspan(at, this->words[at] >> 16) };
        return i.op == op ? i : Instruction{ spv::Op::OpNop, {} };
    }

    /// An id as a sum. What is no sum, no product by a constant and no constant is a term of its own.
    const Sum& SumOf(uint32_t id) {
        const auto known = this->sums.find(id);

        if (known != this->sums.end()) {
            return known->second;
        }

        Sum sum;
        const auto constant = this->constants.find(id);

        if (constant != this->constants.end()) {
            sum.constant = constant->second;
        } else {
            sum.terms[id] = 1;
        }

        return this->sums.emplace(id, std::move(sum)).first->second;
    }

    /// Whether the constant of this value is an index of a chain.
    bool IsConstant(uint32_t id, uint32_t value) const {
        const auto constant = this->constants.find(id);
        return constant != this->constants.end() && constant->second == value;
    }

    /// The register whose address an id is: the id is a load of that member of the record. UINT32_MAX for anything else.
    uint32_t RegisterOfAddress(uint32_t id, uint32_t records) const {
        const Instruction load = this->Defined(id, spv::Op::OpLoad);
        const Instruction chain = this->Defined(load[3], spv::Op::OpAccessChain);
        const auto member = this->constants.find(chain[4]);

        if (records == 0 || chain.Count() != 5 || chain[3] != records || member == this->constants.end()) {
            return UINT32_MAX;
        }

        return member->second;
    }

    /// The register of the block that a chain of two indexes reads, the first being 0; UINT32_MAX for another shape.
    uint32_t RegisterOfChain(const Instruction& chain, uint32_t records) const {
        if (chain.Count() != 6 || !this->IsConstant(chain[4], 0)) {
            return UINT32_MAX;
        }

        const Instruction cast = this->Defined(chain[3], spv::Op::OpBitcast);
        return cast.Count() == 4 ? this->RegisterOfAddress(cast[3], records) : UINT32_MAX;
    }
};

/// The words of an instruction that are ids it uses, for the operations that have numbers among their operands.
/// Every word after the first counts for the others: a number taken for an id can only refuse a program.
bool MayBeUsedId(const Instruction& i, size_t word) {
    switch (i.op) {
        case spv::Op::OpLoad:
        case spv::Op::OpCompositeExtract:
            return word == 3;
        case spv::Op::OpStore:
        case spv::Op::OpCopyMemory:
            return word == 1 || word == 2;
        case spv::Op::OpCompositeInsert:
        case spv::Op::OpVectorShuffle:
            return word == 3 || word == 4;
        case spv::Op::OpExtInst:
            return word >= 5;
        case spv::Op::OpSelectionMerge:
        case spv::Op::OpLoopMerge:
        case spv::Op::OpLabel:
        case spv::Op::OpBranch:
        case spv::Op::OpLine:
        case spv::Op::OpNoLine:
            return false;
        case spv::Op::OpBranchConditional:
            return word == 1;
        case spv::Op::OpSwitch:
            return word == 1;
        default:
            return word >= 1;
    }
}

} // namespace

bool ReadBonesApart(std::vector<uint32_t>& module, const BonesPlace& place, BonesResult& result, std::string* reason) {
    result = {};

    Reader read;
    read.words = module;
    bool shortInstruction = false;
    size_t at = HEADER_WORDS;

    const bool whole = ForEachInstruction(read.words, [&](const Instruction& i) {
        if (i.Count() < FewestWords(i.op)) {
            shortInstruction = true;
            return false;
        }

        read.NoteGiven(i);

        if (i.op == spv::Op::OpFunction && read.firstFunction == 0) {
            read.firstFunction = at;
        }

        if (read.firstFunction == 0) {
            read.Declare(i, at);
        }

        at += i.Count();
        return true;
    });

    if (!whole || shortInstruction) {
        return Refuse(reason, "the translated program is not whole");
    }

    if (read.entryPoints != 1 || read.firstFunction == 0) {
        return Refuse(reason, read.entryPoints > 1 ? "several entry points" : "no entry point");
    }

    // New ids are taken from the bound on: it has to be above every id, and an id given twice would make two things one.
    if (read.givenTwice) {
        return Refuse(reason, "an id of the program is given twice");
    }

    if (module[BOUND_WORD] > MOST_IDS) {
        return Refuse(reason, "the bound of the ids of the program is past what a module may have");
    }

    if (read.highestGiven >= module[BOUND_WORD]) {
        return Refuse(reason, "the bound of the ids of the program is not above them");
    }

    if (read.model != spv::ExecutionModel::Vertex) {
        return true;
    }

    // The input of the bones: four unsigned numbers at the location.
    uint32_t bones = 0;
    uint32_t records = 0;
    uint32_t instance = 0;
    uint32_t firstInstance = 0;
    bool otherNumbers = false;

    for (const auto& [variable, type] : read.variables) {
        const auto location = read.locationOf.find(variable);
        const auto builtIn = read.builtInOf.find(variable);
        const auto set = read.setOf.find(variable);
        const auto binding = read.bindingOf.find(variable);

        if (type.storage == Word(spv::StorageClass::Input)) {
            const auto vector = read.vectors.find(read.Pointer(type.pointee).pointee);

            if (location != read.locationOf.end() && location->second == place.location && vector != read.vectors.end() && vector->second.count == 4 && vector->second.component == read.unsignedType && read.unsignedType != 0) {
                bones = variable;
            } else if (location != read.locationOf.end() && location->second == place.location && read.wholeNumbers.count(vector != read.vectors.end() ? vector->second.component : read.Pointer(type.pointee).pointee)) {
                otherNumbers = true;
            } else if (builtIn != read.builtInOf.end() && builtIn->second == Word(spv::BuiltIn::InstanceIndex)) {
                instance = variable;
            } else if (builtIn != read.builtInOf.end() && builtIn->second == Word(spv::BuiltIn::BaseInstance)) {
                firstInstance = variable;
            }
        } else if (type.storage == Word(spv::StorageClass::Uniform) && set != read.setOf.end() && binding != read.bindingOf.end() && set->second == place.set && binding->second == place.binding) {
            records = variable;
        }
    }

    // Whole numbers there that are not four unsigned ones would be bones the pass cannot follow.
    if (otherNumbers) {
        return Refuse(reason, "the bones of a vertex are not four unsigned numbers");
    }

    if (bones == 0) {
        return true;
    }

    // What the functions do with the input.
    const uint32_t unsignedType = read.unsignedType;
    std::set<uint32_t> bonePointers;
    std::set<uint32_t> boneNumbers;
    std::set<uint32_t> fromBones;
    std::vector<Read> reads;
    std::vector<Shared> shared;
    const char* refusal = nullptr;
    uint32_t rowType = 0;
    uint32_t addressType = 0;
    at = read.firstFunction;

    const auto refuse = [&](const char* why) {
        refusal = why;
        return false;
    };

    // The copy number a product is made with, when the product is the matrices of a copy times that number; 0 else.
    const auto copyOf = [&](uint32_t product) -> uint32_t {
        const Instruction times = read.Defined(product, spv::Op::OpIMul);

        for (const uint32_t side : { 3u, 4u }) {
            const Instruction copy = read.Defined(times[side], spv::Op::OpISub);
            const Instruction matrices = read.Defined(times[7 - side], spv::Op::OpCompositeExtract);

            if (times.Count() != 5 || copy.Count() != 5 || matrices.Count() != 5 || matrices[4] != 0) {
                continue;
            }

            const Instruction current = read.Defined(copy[3], spv::Op::OpLoad);
            const Instruction first = read.Defined(copy[4], spv::Op::OpLoad);
            const Instruction row = read.Defined(matrices[3], spv::Op::OpLoad);
            Instruction chain = read.Defined(row[3], spv::Op::OpInBoundsAccessChain);

            if (chain.Count() == 0) {
                chain = read.Defined(row[3], spv::Op::OpAccessChain);
            }

            if (instance != 0 && firstInstance != 0 && current[3] == instance && first[3] == firstInstance && read.RegisterOfChain(chain, records) == place.matricesRegister && read.IsConstant(chain[5], place.matricesRow)) {
                return times[side];
            }
        }

        return 0;
    };

    ForEachInstruction(read.words.subspan(read.firstFunction - HEADER_WORDS), [&](const Instruction& i) {
        const size_t here = at;
        at += i.Count();

        if (i.Count() < FewestWords(i.op)) {
            shortInstruction = true;
            return false;
        }

        const bool chain = i.op == spv::Op::OpAccessChain || i.op == spv::Op::OpInBoundsAccessChain;

        switch (i.op) {
            case spv::Op::OpLoad:
            case spv::Op::OpAccessChain:
            case spv::Op::OpInBoundsAccessChain:
            case spv::Op::OpBitcast:
            case spv::Op::OpIMul:
            case spv::Op::OpIAdd:
            case spv::Op::OpISub:
            case spv::Op::OpCompositeExtract:
                read.definedAt.emplace(i[2], here);
                break;
            default:
                break;
        }

        // One number of the input: a chain to it, then a load.
        if (chain && i[3] == bones) {
            const auto component = read.constants.find(i[4]);

            if (i.Count() != 5 || component == read.constants.end() || component->second > 3) {
                return refuse("the bones of a vertex are not read one by one");
            }

            bonePointers.insert(i[2]);
            return true;
        }

        if (i.op == spv::Op::OpLoad && bonePointers.count(i[3])) {
            if (i[1] != unsignedType) {
                return refuse("the bones of a vertex are not read one by one");
            }

            boneNumbers.insert(i[2]);
            fromBones.insert(i[2]);
            return true;
        }

        // Sums and products by a constant keep what they are made of.
        if ((i.op == spv::Op::OpIAdd || i.op == spv::Op::OpIMul) && i.Count() == 5 && i[1] == unsignedType) {
            Sum sum = read.SumOf(i[3]);
            const Sum other = read.SumOf(i[4]);
            const bool depends = fromBones.count(i[3]) || fromBones.count(i[4]);

            if (i.op == spv::Op::OpIAdd) {
                sum.Add(other);

                // A sum of many things is no row of a bone. It is not followed further: each sum copies its terms.
                if (sum.terms.size() > MOST_TERMS) {
                    return depends ? refuse("the bones of a vertex are used for something else than the rows of their matrices") : true;
                }
            } else if (other.IsConstant()) {
                sum.Scale(other.constant);
            } else if (sum.IsConstant()) {
                const uint32_t by = sum.constant;
                sum = other;
                sum.Scale(by);
            } else if (depends) {
                return refuse("the bones of a vertex are used for something else than the rows of their matrices");
            } else {
                // A product of two things that are no constants is a term of its own.
                return true;
            }

            read.sums[i[2]] = std::move(sum);

            if (depends) {
                fromBones.insert(i[2]);
            }

            return true;
        }

        if (chain) {
            bool depends = false;

            for (size_t word = 4; word < i.Count(); word++) {
                depends |= fromBones.count(i[word]) != 0;
            }

            if (fromBones.count(i[3])) {
                return refuse("the bones of a vertex are used for something else than the rows of their matrices");
            }

            if (!depends) {
                return true;
            }

            // A row of a bone: 3 times the matrices before the copy, plus 3 times the bone, plus the rows before the bones
            // of the first copy and the row. A program that draws one copy alone has no matrices before it: 3 times the bone,
            // plus the rows before its bones and the row.
            const uint32_t blockRegister = read.RegisterOfChain(i, records);
            uint32_t source = 0;

            while (source < place.sources.size() && place.sources[source].blockRegister != blockRegister) {
                source++;
            }

            if (blockRegister == UINT32_MAX) {
                return refuse("a read by the bones of a vertex is not a row of a constant block");
            }

            if (source == place.sources.size() || source >= 32) {
                return refuse("the bones are read from a block that has no place for them apart");
            }

            // The rows of the block: 16 bytes each, from its first byte on.
            const uint32_t rowsOfBlock = read.Pointer(read.Defined(i[3], spv::Op::OpBitcast)[1]).pointee;
            const auto rowsMembers = read.membersOfStruct.find(rowsOfBlock);
            const auto rowsOffsets = read.memberOffsets.find(rowsOfBlock);
            const auto rowsStride = rowsMembers != read.membersOfStruct.end() && !rowsMembers->second.empty() ? read.strides.find(rowsMembers->second[0]) : read.strides.end();

            if (rowsStride == read.strides.end() || rowsStride->second != ROW_BYTES || rowsOffsets == read.memberOffsets.end() || !rowsOffsets->second.count(0) || rowsOffsets->second.at(0) != 0) {
                return refuse("the rows of a constant block are not 16 bytes apart");
            }

            const Sum& index = read.SumOf(i[5]);
            uint32_t bone = 0;
            uint32_t before = 0;

            for (const auto& [id, times] : index.terms) {
                if (times != ROWS) {
                    return refuse("a row of a bone is not where the pass expects it");
                }

                (boneNumbers.count(id) ? bone : before) = id;
            }

            const bool alone = index.terms.size() == 1 && before == 0;
            const uint32_t copy = alone ? 0 : copyOf(before);
            const uint32_t firstRow = alone ? place.sources[source].aloneRows : place.sources[source].headerRows + ROWS;

            if ((index.terms.size() != 2 && !alone) || bone == 0 || (copy == 0 && !alone) || index.constant < firstRow || index.constant - firstRow >= ROWS) {
                return refuse("a row of a bone is not where the pass expects it");
            }

            const PointerType pointer = read.Pointer(i[1]);
            const auto vector = read.vectors.find(pointer.pointee);

            if (pointer.storage != Word(spv::StorageClass::PhysicalStorageBuffer) || vector == read.vectors.end() || vector->second.count != 4 || !read.floats.count(vector->second.component) || (rowType != 0 && rowType != pointer.pointee)) {
                return refuse("a row of a bone is not four floats");
            }

            rowType = pointer.pointee;
            // The type of an address: what the block was found through.
            addressType = read.Defined(read.Defined(i[3], spv::Op::OpBitcast)[3], spv::Op::OpLoad)[1];
            reads.push_back({ here, source, before, bone, index.constant - firstRow });

            result.sources |= 1u << source;
            bool known = alone;

            for (const Shared& one : shared) {
                known |= one.source == source && one.matricesBefore == before;
            }

            if (!known) {
                shared.push_back({ source, before, copy, 0, 0 });
            }

            return true;
        }

        // Anything else that takes a number made of the bones, or the input itself.
        for (size_t word = 1; word < i.Count(); word++) {
            if (MayBeUsedId(i, word) && (i[word] == bones || bonePointers.count(i[word]) || fromBones.count(i[word]))) {
                return refuse("the bones of a vertex are used for something else than the rows of their matrices");
            }
        }

        return true;
    });

    const uint32_t sourcesRead = result.sources;
    result.sources = 0;

    if (shortInstruction) {
        return Refuse(reason, "the translated program is not whole");
    }

    if (refusal) {
        return Refuse(reason, refusal);
    }

    if (reads.empty()) {
        return true;
    }

    // The record: two words for each address.
    const uint32_t recordType = read.Pointer(read.variables[records].pointee).pointee;
    const auto members = read.membersOfStruct.find(recordType);
    const auto offsets = read.memberOffsets.find(recordType);
    const VectorType address = read.vectors.count(addressType) ? read.vectors[addressType] : VectorType();

    if (members == read.membersOfStruct.end() || offsets == read.memberOffsets.end() || address.component != unsignedType || address.count != 2 || read.firstDecoration == 0) {
        return Refuse(reason, "the record of the program is not what the translator writes");
    }

    // The member of the record at a byte, when it is an unsigned number; UINT32_MAX else.
    const auto memberAt = [&](uint32_t byte) {
        for (const auto& [member, offset] : offsets->second) {
            if (offset == byte && member < members->second.size() && members->second[member] == unsignedType) {
                return member;
            }
        }

        return UINT32_MAX;
    };

    // The new ids, and what has to be declared for them.
    uint32_t nextId = module[BOUND_WORD];
    std::vector<uint32_t> declarations;
    std::vector<uint32_t> decorations;

    const auto pointerTo = [&](spv::StorageClass storage, uint32_t pointee) {
        uint32_t& pointer = read.pointerTo[{ Word(storage), pointee }];

        if (pointer == 0) {
            pointer = nextId++;
            Emit(declarations, spv::Op::OpTypePointer, { pointer, Word(storage), pointee });
        }

        return pointer;
    };

    const auto constant = [&](uint32_t value) {
        const auto [found, isNew] = read.constantOf.emplace(value, 0);

        if (isNew) {
            found->second = nextId++;
            Emit(declarations, spv::Op::OpConstant, { unsignedType, found->second, value });
        }

        return found->second;
    };

    // A block that is an array without an end, read only, through an address.
    const auto listOf = [&](uint32_t element, uint32_t stride) {
        const uint32_t array = nextId++;
        const uint32_t holder = nextId++;
        Emit(declarations, spv::Op::OpTypeRuntimeArray, { array, element });
        Emit(declarations, spv::Op::OpTypeStruct, { holder, array });
        Emit(decorations, spv::Op::OpDecorate, { array, Word(spv::Decoration::ArrayStride), stride });
        Emit(decorations, spv::Op::OpDecorate, { holder, Word(spv::Decoration::Block) });
        Emit(decorations, spv::Op::OpMemberDecorate, { holder, 0, Word(spv::Decoration::Offset), 0 });
        Emit(decorations, spv::Op::OpMemberDecorate, { holder, 0, Word(spv::Decoration::NonWritable) });
        return pointerTo(spv::StorageClass::PhysicalStorageBuffer, holder);
    };

    struct SourceMembers {
        uint32_t bones = 0;
        uint32_t firstBones = 0;
    };

    std::map<uint32_t, SourceMembers> membersOfSource;

    for (uint32_t used = 0; used < place.sources.size(); used++) {
        if (!(sourcesRead >> used & 1)) {
            continue;
        }

        const BonesSource& source = place.sources[used];
        SourceMembers found = { memberAt(source.bonesByte), memberAt(source.firstBonesByte) };

        if (found.bones == UINT32_MAX || found.firstBones == UINT32_MAX || memberAt(source.bonesByte + 4) != found.bones + 1 || memberAt(source.firstBonesByte + 4) != found.firstBones + 1) {
            return Refuse(reason, "the record has no place for the addresses of the bones");
        }

        membersOfSource[used] = found;
    }

    const uint32_t rowsPointer = listOf(rowType, ROW_BYTES);
    const uint32_t numbersPointer = listOf(unsignedType, sizeof(uint32_t));
    const uint32_t numberInList = pointerTo(spv::StorageClass::PhysicalStorageBuffer, unsignedType);
    const uint32_t wordInRecord = pointerTo(spv::StorageClass::Uniform, unsignedType);
    const uint32_t zero = constant(0);
    const uint32_t three = constant(ROWS);
    const uint32_t rowConstants[ROWS] = { zero, constant(1), constant(2) };

    for (auto& [source, found] : membersOfSource) {
        // The constants that name the members, before the functions.
        for (const uint32_t member : { found.bones, found.bones + 1, found.firstBones, found.firstBones + 1 }) {
            constant(member);
        }
    }

    // The new module.
    std::vector<uint32_t> changed(module.begin(), module.begin() + HEADER_WORDS);
    changed.reserve(module.size() + 64 * shared.size() + 80 * reads.size() + 64);
    size_t nextRead = 0;
    at = HEADER_WORDS;

    // An address of the record, as the type of pointer asked for.
    const auto loadAddress = [&](uint32_t member, uint32_t pointerType) {
        uint32_t halves[2];

        for (uint32_t half = 0; half < 2; half++) {
            const uint32_t pointer = nextId++;
            halves[half] = nextId++;
            Emit(changed, spv::Op::OpAccessChain, { wordInRecord, pointer, records, constant(member + half) });
            Emit(changed, spv::Op::OpLoad, { unsignedType, halves[half], pointer });
        }

        const uint32_t both = nextId++;
        const uint32_t pointer = nextId++;
        Emit(changed, spv::Op::OpCompositeConstruct, { addressType, both, halves[0], halves[1] });
        Emit(changed, spv::Op::OpBitcast, { pointerType, pointer, both });
        return pointer;
    };

    // What the reads of a block share for a copy: where the bones are, and the first bone of the copy.
    const auto readShared = [&](Shared& one, uint32_t copy) {
        const SourceMembers& found = membersOfSource[one.source];
        one.rows = loadAddress(found.bones, rowsPointer);
        const uint32_t numbers = loadAddress(found.firstBones, numbersPointer);
        const uint32_t pointer = nextId++;
        one.first = nextId++;
        Emit(changed, spv::Op::OpAccessChain, { numberInList, pointer, numbers, zero, copy });
        Emit(changed, spv::Op::OpLoad, { unsignedType, one.first, pointer, Word(spv::MemoryAccessMask::Aligned), static_cast<uint32_t>(sizeof(uint32_t)) });
    };

    ForEachInstruction(read.words, [&](const Instruction& i) {
        const size_t here = at;
        at += i.Count();

        if (here == read.firstDecoration) {
            changed.insert(changed.end(), decorations.begin(), decorations.end());
        }

        if (here == read.firstFunction) {
            changed.insert(changed.end(), declarations.begin(), declarations.end());
        }

        if (nextRead < reads.size() && reads[nextRead].at == here) {
            const Read& one = reads[nextRead++];
            uint32_t rows = 0;
            uint32_t first = 0;

            for (const Shared& found : shared) {
                if (found.source == one.source && found.matricesBefore == one.firstOfCopy) {
                    rows = found.rows;
                    first = found.first;
                }
            }

            // The one copy of a program that counts none is the first of the draw. Nothing says which of these reads comes
            // before the others, so each finds the bones itself.
            if (one.firstOfCopy == 0) {
                Shared alone = { one.source, 0, 0, 0, 0 };
                readShared(alone, zero);
                rows = alone.rows;
                first = alone.first;
            }

            const uint32_t bone = nextId++;
            uint32_t row = nextId++;
            Emit(changed, spv::Op::OpIAdd, { unsignedType, bone, first, one.bone });
            Emit(changed, spv::Op::OpIMul, { unsignedType, row, bone, three });

            if (one.row != 0) {
                const uint32_t firstRow = row;
                row = nextId++;
                Emit(changed, spv::Op::OpIAdd, { unsignedType, row, firstRow, rowConstants[one.row] });
            }

            Emit(changed, i.op, { i[1], i[2], rows, i[4], row });
            result.reads++;
            return true;
        }

        changed.insert(changed.end(), i.words.begin(), i.words.end());

        // What the reads of a block share is read where the copy is known: after the product they all start from.
        if (here >= read.firstFunction && i.op == spv::Op::OpIMul) {
            for (Shared& one : shared) {
                if (one.matricesBefore != i[2]) {
                    continue;
                }

                readShared(one, one.copy);
            }
        }

        return true;
    });

    if (nextId > MOST_IDS) {
        result = {};
        return Refuse(reason, "the program has no ids left for the reads of the bones apart");
    }

    changed[BOUND_WORD] = nextId;
    result.sources = sourcesRead;
    module = std::move(changed);
    result.changed = true;
    return true;
}

} // namespace ModernPrograms
