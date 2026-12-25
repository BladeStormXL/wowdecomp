// The checks of the bones read apart: vertex programs of the shape the translator writes are made here, right ones and wrong
// ones, and what the pass makes of them is read back row by row. With a player's files, the same reading back for every vertex
// program of the models.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <set>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/SpirvBones.h"
#include "engine/graphics/device/modern-programs/SpirvModule.h"
#include "engine/graphics/device/modern-programs/SpirvRecords.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Blocks.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;
using Spirv::Instruction;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: %s\n", what);
    }
}

template <typename Enumeration>
constexpr uint32_t W(Enumeration value) {
    return static_cast<uint32_t>(value);
}

const BonesSource SOURCES[] = {
    { MODEL_PLACES_REGISTER, MODEL_PLACES_HEADER_ROWS, RECORD_BONES_BYTE, RECORD_FIRST_BONES_BYTE, MODEL_ALONE_BONES_ROW },
    { MODEL_PREVIOUS_PLACES_REGISTER, 0, RECORD_PREVIOUS_BONES_BYTE, RECORD_PREVIOUS_FIRST_BONES_BYTE, MODEL_PREVIOUS_ALONE_BONES_ROW },
};

BonesPlace PlaceOfBones() {
    BonesPlace place;
    place.set = RECORDS_SET;
    place.binding = VERTEX_RECORDS_BINDING;
    place.location = MODEL_BONES_LOCATION;
    place.matricesRegister = MODEL_PLACES_REGISTER;
    place.matricesRow = MODEL_MATRICES_ROW;
    place.sources = SOURCES;
    return place;
}

// ---------------------------------------------------------------------------------------------------------------
// A program made here
// ---------------------------------------------------------------------------------------------------------------

/// What the vertex program made here does. The defaults are what a program of a model does; each other value is a program the
/// pass has to refuse or to leave alone.
struct Shape {
    /// How many of the four bones of a vertex it reads.
    uint32_t bones = 4;
    /// It reads the rows of the frame before too, from the block that has them.
    bool previous = false;
    /// The sum is written as the programs that write motion write it: the bone, plus one, plus the matrices before.
    bool boneFirst = false;
    uint32_t times = 3;
    uint32_t firstRow = MODEL_PLACES_HEADER_ROWS + 3;
    uint32_t matricesRow = MODEL_MATRICES_ROW;
    uint32_t matricesNumber = 0;
    uint32_t block = MODEL_PLACES_REGISTER;
    /// The matrices before a copy are counted with the instance, not with the copy.
    bool byInstance = false;
    /// The bytes from a row of a block to the next.
    uint32_t rowStride = 16;
    /// The input at the location of the bones is one unsigned number.
    bool oneNumber = false;
    /// A sum of this many things that no read uses; with the next, it starts from a bone.
    uint32_t longSum = 0;
    bool longSumOfBone = false;
    /// The copy is the first instance minus the instance.
    bool copyBackwards = false;
    /// The matrices before a copy are a sum, not a product.
    bool summed = false;
    /// One copy alone: no matrices before a copy, and the bones follow each other from a row of the block.
    bool alone = false;
    /// A bone goes to the position as a number too.
    bool boneAsNumber = false;
    /// The four bones are loaded at once.
    bool whole = false;
    /// The record ends after its addresses.
    bool shortRecord = false;
    /// The input at the location of the bones is four floats.
    bool floats = false;
    /// The rows are four unsigned numbers.
    bool unsignedRows = false;
    spv::ExecutionModel model = spv::ExecutionModel::Vertex;
};

enum : uint32_t {
    ID_MAIN = 1, ID_VOID, ID_FUNCTION_TYPE, ID_FLOAT, ID_VEC4, ID_UINT, ID_UVEC2, ID_UVEC4, ID_RECORD, ID_RECORD_POINTER, ID_RECORDS,
    ID_ADDRESS_IN_RECORD, ID_VEC4_INPUT, ID_WEIGHTS, ID_UVEC4_INPUT, ID_BONES, ID_UINT_INPUT, ID_INSTANCE, ID_FIRST_INSTANCE,
    ID_VEC4_OUTPUT, ID_POSITION, ID_ROWS_ARRAY, ID_ROWS, ID_ROWS_POINTER, ID_ROW_POINTER, ID_WORDS_ARRAY, ID_WORDS, ID_WORDS_POINTER,
    ID_WORDS_ROW_POINTER, ID_FIRST_FREE,
};

struct Maker {
    std::vector<uint32_t> head = { spv::MagicNumber, 0x00010600, 0, 0, 0 };
    std::vector<uint32_t> constants;
    std::vector<uint32_t> body;
    std::map<uint32_t, uint32_t> constantOf;
    uint32_t next = ID_FIRST_FREE;

    static void Add(std::vector<uint32_t>& to, spv::Op op, std::initializer_list<uint32_t> operands) { Spirv::Emit(to, op, operands); }

    void AddNamed(spv::Op op, std::initializer_list<uint32_t> operands, const char* name, std::initializer_list<uint32_t> after = {}) {
        std::vector<uint32_t> all(operands);
        const size_t at = all.size();
        all.resize(at + std::strlen(name) / 4 + 1, 0);
        std::memcpy(all.data() + at, name, std::strlen(name));
        all.insert(all.end(), after);
        this->head.push_back(static_cast<uint32_t>(all.size() + 1) << 16 | W(op));
        this->head.insert(this->head.end(), all.begin(), all.end());
    }

    uint32_t Constant(uint32_t value) {
        uint32_t& id = this->constantOf[value];

        if (id == 0) {
            id = this->next++;
            Add(this->constants, spv::Op::OpConstant, { ID_UINT, id, value });
        }

        return id;
    }

    /// An instruction of the function that gives a value: its id.
    uint32_t Do(spv::Op op, uint32_t type, std::initializer_list<uint32_t> operands) {
        const uint32_t id = this->next++;
        std::vector<uint32_t> all = { type, id };
        all.insert(all.end(), operands);
        this->body.push_back(static_cast<uint32_t>(all.size() + 1) << 16 | W(op));
        this->body.insert(this->body.end(), all.begin(), all.end());
        return id;
    }

    std::vector<uint32_t> Whole() {
        std::vector<uint32_t> module = this->head;
        module.insert(module.end(), this->constants.begin(), this->constants.end());
        module.insert(module.end(), this->body.begin(), this->body.end());
        module[Spirv::BOUND_WORD] = this->next;
        return module;
    }
};

std::vector<uint32_t> MakeSkinned(const Shape& shape) {
    Maker m;
    const uint32_t aligned = W(spv::MemoryAccessMask::Aligned);
    const uint32_t rowType = shape.unsignedRows ? ID_UVEC4 : ID_VEC4;

    Maker::Add(m.head, spv::Op::OpCapability, { W(spv::Capability::Shader) });
    Maker::Add(m.head, spv::Op::OpCapability, { W(spv::Capability::DrawParameters) });
    Maker::Add(m.head, spv::Op::OpCapability, { W(spv::Capability::VulkanMemoryModel) });
    Maker::Add(m.head, spv::Op::OpCapability, { W(spv::Capability::PhysicalStorageBufferAddresses) });
    Maker::Add(m.head, spv::Op::OpMemoryModel, { W(spv::AddressingModel::PhysicalStorageBuffer64), W(spv::MemoryModel::Vulkan) });
    m.AddNamed(spv::Op::OpEntryPoint, { W(shape.model), ID_MAIN }, "main", { ID_RECORDS, ID_WEIGHTS, ID_BONES, ID_INSTANCE, ID_FIRST_INSTANCE, ID_POSITION });

    if (shape.model == spv::ExecutionModel::Fragment) {
        Maker::Add(m.head, spv::Op::OpExecutionMode, { ID_MAIN, W(spv::ExecutionMode::OriginUpperLeft) });
    }

    Maker::Add(m.head, spv::Op::OpDecorate, { ID_RECORD, W(spv::Decoration::Block) });

    for (uint32_t address = 0; address < RECORD_BLOCK_ADDRESSES; address++) {
        Maker::Add(m.head, spv::Op::OpMemberDecorate, { ID_RECORD, address, W(spv::Decoration::Offset), address * 8 });
    }

    const uint32_t words = shape.shortRecord ? 0 : RECORD_WORDS;

    for (uint32_t word = 0; word < words; word++) {
        Maker::Add(m.head, spv::Op::OpMemberDecorate, { ID_RECORD, RECORD_BLOCK_ADDRESSES + word, W(spv::Decoration::Offset), RECORD_BLOCK_ADDRESSES * 8 + word * 4 });
    }

    Maker::Add(m.head, spv::Op::OpDecorate, { ID_RECORDS, W(spv::Decoration::DescriptorSet), RECORDS_SET });
    Maker::Add(m.head, spv::Op::OpDecorate, { ID_RECORDS, W(spv::Decoration::Binding), VERTEX_RECORDS_BINDING });
    Maker::Add(m.head, spv::Op::OpDecorate, { ID_WEIGHTS, W(spv::Decoration::Location), 1 });
    Maker::Add(m.head, spv::Op::OpDecorate, { ID_BONES, W(spv::Decoration::Location), MODEL_BONES_LOCATION });
    Maker::Add(m.head, spv::Op::OpDecorate, { ID_INSTANCE, W(spv::Decoration::BuiltIn), W(spv::BuiltIn::InstanceIndex) });
    Maker::Add(m.head, spv::Op::OpDecorate, { ID_FIRST_INSTANCE, W(spv::Decoration::BuiltIn), W(spv::BuiltIn::BaseInstance) });
    Maker::Add(m.head, spv::Op::OpDecorate, { ID_POSITION, W(shape.model == spv::ExecutionModel::Vertex ? spv::Decoration::BuiltIn : spv::Decoration::Location), W(spv::BuiltIn::Position) });

    for (const uint32_t list : { ID_ROWS, ID_WORDS }) {
        Maker::Add(m.head, spv::Op::OpDecorate, { list == ID_ROWS ? ID_ROWS_ARRAY : ID_WORDS_ARRAY, W(spv::Decoration::ArrayStride), list == ID_ROWS ? shape.rowStride : 16 });
        Maker::Add(m.head, spv::Op::OpMemberDecorate, { list, 0, W(spv::Decoration::Offset), 0 });
        Maker::Add(m.head, spv::Op::OpDecorate, { list, W(spv::Decoration::Block) });
        Maker::Add(m.head, spv::Op::OpMemberDecorate, { list, 0, W(spv::Decoration::NonWritable) });
    }

    if (shape.model == spv::ExecutionModel::Fragment) {
        for (const uint32_t input : { ID_BONES, ID_INSTANCE, ID_FIRST_INSTANCE }) {
            Maker::Add(m.head, spv::Op::OpDecorate, { input, W(spv::Decoration::Flat) });
        }
    }

    Maker::Add(m.head, spv::Op::OpTypeVoid, { ID_VOID });
    Maker::Add(m.head, spv::Op::OpTypeFunction, { ID_FUNCTION_TYPE, ID_VOID });
    Maker::Add(m.head, spv::Op::OpTypeFloat, { ID_FLOAT, 32 });
    Maker::Add(m.head, spv::Op::OpTypeVector, { ID_VEC4, ID_FLOAT, 4 });
    Maker::Add(m.head, spv::Op::OpTypeInt, { ID_UINT, 32, 0 });
    Maker::Add(m.head, spv::Op::OpTypeVector, { ID_UVEC2, ID_UINT, 2 });
    Maker::Add(m.head, spv::Op::OpTypeVector, { ID_UVEC4, ID_UINT, 4 });

    std::vector<uint32_t> record = { ID_RECORD };
    record.insert(record.end(), RECORD_BLOCK_ADDRESSES, ID_UVEC2);
    record.insert(record.end(), words, ID_UINT);
    m.head.push_back(static_cast<uint32_t>(record.size() + 1) << 16 | W(spv::Op::OpTypeStruct));
    m.head.insert(m.head.end(), record.begin(), record.end());

    Maker::Add(m.head, spv::Op::OpTypePointer, { ID_RECORD_POINTER, W(spv::StorageClass::Uniform), ID_RECORD });
    Maker::Add(m.head, spv::Op::OpVariable, { ID_RECORD_POINTER, ID_RECORDS, W(spv::StorageClass::Uniform) });
    Maker::Add(m.head, spv::Op::OpTypePointer, { ID_ADDRESS_IN_RECORD, W(spv::StorageClass::Uniform), ID_UVEC2 });
    Maker::Add(m.head, spv::Op::OpTypePointer, { ID_VEC4_INPUT, W(spv::StorageClass::Input), ID_VEC4 });
    Maker::Add(m.head, spv::Op::OpVariable, { ID_VEC4_INPUT, ID_WEIGHTS, W(spv::StorageClass::Input) });
    Maker::Add(m.head, spv::Op::OpTypePointer, { ID_UVEC4_INPUT, W(spv::StorageClass::Input), ID_UVEC4 });
    Maker::Add(m.head, spv::Op::OpVariable, { shape.floats ? ID_VEC4_INPUT : shape.oneNumber ? ID_UINT_INPUT : ID_UVEC4_INPUT, ID_BONES, W(spv::StorageClass::Input) });
    Maker::Add(m.head, spv::Op::OpTypePointer, { ID_UINT_INPUT, W(spv::StorageClass::Input), ID_UINT });
    Maker::Add(m.head, spv::Op::OpVariable, { ID_UINT_INPUT, ID_INSTANCE, W(spv::StorageClass::Input) });
    Maker::Add(m.head, spv::Op::OpVariable, { ID_UINT_INPUT, ID_FIRST_INSTANCE, W(spv::StorageClass::Input) });
    Maker::Add(m.head, spv::Op::OpTypePointer, { ID_VEC4_OUTPUT, W(spv::StorageClass::Output), ID_VEC4 });
    Maker::Add(m.head, spv::Op::OpVariable, { ID_VEC4_OUTPUT, ID_POSITION, W(spv::StorageClass::Output) });

    const uint32_t rowsInBlock = m.Constant(4096);
    Maker::Add(m.constants, spv::Op::OpTypeArray, { ID_ROWS_ARRAY, rowType, rowsInBlock });
    Maker::Add(m.constants, spv::Op::OpTypeStruct, { ID_ROWS, ID_ROWS_ARRAY });
    Maker::Add(m.constants, spv::Op::OpTypePointer, { ID_ROWS_POINTER, W(spv::StorageClass::PhysicalStorageBuffer), ID_ROWS });
    Maker::Add(m.constants, spv::Op::OpTypePointer, { ID_ROW_POINTER, W(spv::StorageClass::PhysicalStorageBuffer), rowType });
    Maker::Add(m.constants, spv::Op::OpTypeArray, { ID_WORDS_ARRAY, ID_UVEC4, rowsInBlock });
    Maker::Add(m.constants, spv::Op::OpTypeStruct, { ID_WORDS, ID_WORDS_ARRAY });
    Maker::Add(m.constants, spv::Op::OpTypePointer, { ID_WORDS_POINTER, W(spv::StorageClass::PhysicalStorageBuffer), ID_WORDS });
    Maker::Add(m.constants, spv::Op::OpTypePointer, { ID_WORDS_ROW_POINTER, W(spv::StorageClass::PhysicalStorageBuffer), ID_UVEC4 });

    Maker::Add(m.body, spv::Op::OpFunction, { ID_VOID, ID_MAIN, 0, ID_FUNCTION_TYPE });
    Maker::Add(m.body, spv::Op::OpLabel, { m.next++ });

    const auto address = [&](uint32_t blockRegister) {
        return m.Do(spv::Op::OpLoad, ID_UVEC2, { m.Do(spv::Op::OpAccessChain, ID_ADDRESS_IN_RECORD, { ID_RECORDS, m.Constant(blockRegister) }) });
    };

    const uint32_t places = address(MODEL_PLACES_REGISTER);
    const uint32_t rowsOf = shape.block == MODEL_PLACES_REGISTER ? places : address(shape.block);
    const uint32_t before = shape.previous ? address(MODEL_PREVIOUS_PLACES_REGISTER) : 0;
    const uint32_t instance = m.Do(spv::Op::OpLoad, ID_UINT, { ID_INSTANCE });
    const uint32_t firstInstance = m.Do(spv::Op::OpLoad, ID_UINT, { ID_FIRST_INSTANCE });
    const uint32_t copy = shape.copyBackwards ? m.Do(spv::Op::OpISub, ID_UINT, { firstInstance, instance }) : m.Do(spv::Op::OpISub, ID_UINT, { instance, firstInstance });
    const uint32_t wordsOfPlaces = m.Do(spv::Op::OpBitcast, ID_WORDS_POINTER, { places });
    const uint32_t matricesAt = m.Do(spv::Op::OpInBoundsAccessChain, ID_WORDS_ROW_POINTER, { wordsOfPlaces, m.Constant(0), m.Constant(shape.matricesRow) });
    const uint32_t matricesRow = m.Do(spv::Op::OpLoad, ID_UVEC4, { matricesAt, aligned, 16 });
    const uint32_t matrices = m.Do(spv::Op::OpCompositeExtract, ID_UINT, { matricesRow, shape.matricesNumber });
    const uint32_t matricesBefore = m.Do(shape.summed ? spv::Op::OpIAdd : spv::Op::OpIMul, ID_UINT, { matrices, shape.byInstance ? instance : copy });
    uint32_t sum = m.Do(spv::Op::OpLoad, ID_VEC4, { ID_WEIGHTS });

    const auto readRow = [&](uint32_t block, uint32_t index) {
        const uint32_t rows = m.Do(spv::Op::OpBitcast, ID_ROWS_POINTER, { block });
        const uint32_t at = m.Do(spv::Op::OpInBoundsAccessChain, ID_ROW_POINTER, { rows, m.Constant(0), index });
        const uint32_t row = m.Do(spv::Op::OpLoad, rowType, { at, aligned, 16 });
        sum = shape.unsignedRows ? sum : m.Do(spv::Op::OpFAdd, ID_VEC4, { sum, row });
    };

    if (shape.whole) {
        m.Do(spv::Op::OpLoad, ID_UVEC4, { ID_BONES });
    }

    if (shape.longSum != 0) {
        uint32_t all = shape.longSumOfBone ? m.Do(spv::Op::OpLoad, ID_UINT, { m.Do(spv::Op::OpAccessChain, ID_UINT_INPUT, { ID_BONES, m.Constant(0) }) }) : m.Do(spv::Op::OpLoad, ID_UINT, { ID_INSTANCE });

        for (uint32_t i = 0; i < shape.longSum; i++) {
            all = m.Do(spv::Op::OpIAdd, ID_UINT, { all, m.Do(spv::Op::OpLoad, ID_UINT, { ID_INSTANCE }) });
        }
    }

    for (uint32_t i = 0; i < shape.bones && !shape.floats; i++) {
        const uint32_t bone = m.Do(spv::Op::OpLoad, ID_UINT, { m.Do(spv::Op::OpAccessChain, ID_UINT_INPUT, { ID_BONES, m.Constant(i) }) });

        if (shape.boneAsNumber && i == 0) {
            const uint32_t number = m.Do(spv::Op::OpConvertUToF, ID_FLOAT, { bone });
            sum = m.Do(spv::Op::OpFAdd, ID_VEC4, { sum, m.Do(spv::Op::OpCompositeConstruct, ID_VEC4, { number, number, number, number }) });
        }

        for (uint32_t row = 0; row < 3; row++) {
            if (shape.alone) {
                const uint32_t first = m.Do(spv::Op::OpIMul, ID_UINT, { bone, m.Constant(shape.times) });
                readRow(rowsOf, m.Do(spv::Op::OpIAdd, ID_UINT, { first, m.Constant(shape.firstRow - 3 + row) }));

                if (shape.previous) {
                    readRow(before, m.Do(spv::Op::OpIAdd, ID_UINT, { first, m.Constant(MODEL_PREVIOUS_ALONE_BONES_ROW + row) }));
                }

                continue;
            }

            if (shape.boneFirst) {
                const uint32_t matrix = m.Do(spv::Op::OpIAdd, ID_UINT, { m.Do(spv::Op::OpIAdd, ID_UINT, { bone, m.Constant(1) }), matricesBefore });
                const uint32_t first = m.Do(spv::Op::OpIMul, ID_UINT, { matrix, m.Constant(shape.times) });
                readRow(rowsOf, m.Do(spv::Op::OpIAdd, ID_UINT, { first, m.Constant(shape.firstRow - 3 + row) }));
            } else {
                const uint32_t matrix = m.Do(spv::Op::OpIAdd, ID_UINT, { matricesBefore, bone });
                const uint32_t first = m.Do(spv::Op::OpIMul, ID_UINT, { matrix, m.Constant(shape.times) });
                readRow(rowsOf, m.Do(spv::Op::OpIAdd, ID_UINT, { first, m.Constant(shape.firstRow + row) }));
            }

            if (shape.previous) {
                // The block of the frame before starts with its first copy: no row has to be added for the first row of a matrix.
                const uint32_t matrix = m.Do(spv::Op::OpIAdd, ID_UINT, { m.Do(spv::Op::OpIAdd, ID_UINT, { bone, m.Constant(1) }), matricesBefore });
                const uint32_t first = m.Do(spv::Op::OpIMul, ID_UINT, { matrix, m.Constant(3) });
                readRow(before, row == 0 ? first : m.Do(spv::Op::OpIAdd, ID_UINT, { first, m.Constant(row) }));
            }
        }
    }

    Maker::Add(m.body, spv::Op::OpStore, { ID_POSITION, sum });
    Maker::Add(m.body, spv::Op::OpReturn, {});
    Maker::Add(m.body, spv::Op::OpFunctionEnd, {});
    return m.Whole();
}

// ---------------------------------------------------------------------------------------------------------------
// Reading a module back
// ---------------------------------------------------------------------------------------------------------------

/// A read of a row through an address, as far as its place depends on a bone.
struct RowRead {
    /// The register of the block for an address a register has; RECORD_BLOCK_ADDRESSES plus the byte of the record for the others.
    uint32_t from = 0;
    uint32_t bone = 0;
    /// The row when every bone and the term that stands for the copy are 0.
    uint32_t row = 0;
    /// What the chain starts from.
    uint32_t base = 0;
    /// What stands for the copy, and how often it is taken.
    uint32_t copyTerm = 0;
    uint32_t copyTimes = 0;
};

struct Read {
    std::vector<Instruction> all;
    std::map<uint32_t, size_t> definedAt;
    std::map<uint32_t, uint32_t> constants;
    std::map<uint32_t, uint32_t> recordOffsets;
    std::map<uint32_t, uint32_t> locationOf;
    std::map<uint32_t, uint32_t> variableStorage;
    std::map<uint32_t, uint32_t> pointeeOf;
    std::map<uint32_t, uint32_t> firstMember;
    std::map<uint32_t, uint32_t> strides;
    std::set<uint32_t> startsAtZero;
    uint32_t bound = 0;
    uint32_t unsignedType = 0;
    uint32_t record = 0;
    uint32_t records = 0;
    uint32_t bones = 0;
    size_t firstFunction = 0;

    explicit Read(const std::vector<uint32_t>& module) {
        this->bound = module.size() > Spirv::BOUND_WORD ? module[Spirv::BOUND_WORD] : 0;
        std::map<uint32_t, uint32_t> setOf;
        std::map<uint32_t, uint32_t> bindingOf;
        std::map<uint32_t, uint32_t> pointee;

        Spirv::ForEachInstruction(module, [&](const Instruction& i) {
            if (i.op == spv::Op::OpFunction && this->firstFunction == 0) {
                this->firstFunction = this->all.size();
            }

            switch (i.op) {
                case spv::Op::OpTypeInt:
                    this->unsignedType = i[2] == 32 && i[3] == 0 && this->unsignedType == 0 ? i[1] : this->unsignedType;
                    break;
                case spv::Op::OpConstant:
                    if (i[1] == this->unsignedType) {
                        this->constants[i[2]] = i[3];
                    }

                    break;
                case spv::Op::OpDecorate:
                    if (i[2] == W(spv::Decoration::DescriptorSet)) {
                        setOf[i[1]] = i[3];
                    } else if (i[2] == W(spv::Decoration::Binding)) {
                        bindingOf[i[1]] = i[3];
                    } else if (i[2] == W(spv::Decoration::Location)) {
                        this->locationOf[i[1]] = i[3];
                    } else if (i[2] == W(spv::Decoration::ArrayStride)) {
                        this->strides[i[1]] = i[3];
                    }

                    break;
                case spv::Op::OpMemberDecorate:
                    if (i[2] == 0 && i[3] == W(spv::Decoration::Offset) && i[4] == 0) {
                        this->startsAtZero.insert(i[1]);
                    }

                    break;
                case spv::Op::OpTypeStruct:
                    this->firstMember[i[1]] = i[2];
                    break;
                case spv::Op::OpTypePointer:
                    pointee[i[1]] = i[3];
                    this->pointeeOf[i[1]] = i[3];
                    break;
                case spv::Op::OpVariable:
                    this->variableStorage[i[2]] = i[3];

                    if (i[3] == W(spv::StorageClass::Uniform) && setOf.count(i[2]) && setOf[i[2]] == RECORDS_SET && bindingOf.count(i[2]) && bindingOf[i[2]] == VERTEX_RECORDS_BINDING) {
                        this->records = i[2];
                        this->record = pointee[i[1]];
                    } else if (i[3] == W(spv::StorageClass::Input) && this->locationOf.count(i[2]) && this->locationOf[i[2]] == MODEL_BONES_LOCATION) {
                        this->bones = i[2];
                    }

                    break;
                case spv::Op::OpLoad:
                case spv::Op::OpAccessChain:
                case spv::Op::OpInBoundsAccessChain:
                case spv::Op::OpBitcast:
                case spv::Op::OpIAdd:
                case spv::Op::OpIMul:
                case spv::Op::OpISub:
                case spv::Op::OpCompositeExtract:
                case spv::Op::OpCompositeConstruct:
                    this->definedAt[i[2]] = this->all.size();
                    break;
                default:
                    break;
            }

            this->all.push_back(i);
            return true;
        });

        // The offsets of the record's members, once the record is known.
        for (const Instruction& i : this->all) {
            if (i.op == spv::Op::OpMemberDecorate && i[1] == this->record && i[3] == W(spv::Decoration::Offset)) {
                this->recordOffsets[i[2]] = i[4];
            }
        }
    }

    Instruction Defined(uint32_t id, spv::Op op) const {
        const auto found = this->definedAt.find(id);
        return found != this->definedAt.end() && this->all[found->second].op == op ? this->all[found->second] : Instruction{ spv::Op::OpNop, {} };
    }

    /// The bytes from one element to the next of the list a cast address is read as, when the list starts at its first byte; 0 else.
    uint32_t StrideOf(uint32_t cast) const {
        const auto list = this->pointeeOf.find(this->Defined(cast, spv::Op::OpBitcast)[1]);
        const auto array = list != this->pointeeOf.end() ? this->firstMember.find(list->second) : this->firstMember.end();
        const auto stride = array != this->firstMember.end() ? this->strides.find(array->second) : this->strides.end();
        return stride != this->strides.end() && this->startsAtZero.count(list->second) ? stride->second : 0;
    }

    /// The member of the record an id is loaded from; UINT32_MAX for anything else.
    uint32_t MemberLoaded(uint32_t id) const {
        const Instruction chain = this->Defined(this->Defined(id, spv::Op::OpLoad)[3], spv::Op::OpAccessChain);
        const auto member = this->constants.find(chain[4]);
        return chain.Count() == 5 && chain[3] == this->records && member != this->constants.end() ? member->second : UINT32_MAX;
    }

    /// Where an address comes from, as RowRead::from says it; UINT32_MAX when it is neither.
    uint32_t From(uint32_t address) const {
        const uint32_t member = this->MemberLoaded(address);

        if (member != UINT32_MAX) {
            return member < RECORD_BLOCK_ADDRESSES ? member : UINT32_MAX;
        }

        const Instruction both = this->Defined(address, spv::Op::OpCompositeConstruct);
        const uint32_t low = this->MemberLoaded(both[3]);
        const uint32_t high = this->MemberLoaded(both[4]);

        if (both.Count() != 5 || low == UINT32_MAX || high != low + 1 || !this->recordOffsets.count(low) || !this->recordOffsets.count(high) || this->recordOffsets.at(high) != this->recordOffsets.at(low) + 4) {
            return UINT32_MAX;
        }

        return RECORD_BLOCK_ADDRESSES + this->recordOffsets.at(low);
    }

    /// The bone of the input a number is, 0 to 3; UINT32_MAX for anything else.
    uint32_t BoneOf(uint32_t id) const {
        const uint32_t pointer = this->Defined(id, spv::Op::OpLoad)[3];
        const Instruction inBounds = this->Defined(pointer, spv::Op::OpInBoundsAccessChain);
        const Instruction chain = inBounds.Count() != 0 ? inBounds : this->Defined(pointer, spv::Op::OpAccessChain);
        const auto component = this->constants.find(chain[4]);
        return chain.Count() == 5 && this->bones != 0 && chain[3] == this->bones && component != this->constants.end() ? component->second : UINT32_MAX;
    }

    /// The value of an index with one bone at 1, or with what stands for the copy at 1; the others are 0.
    uint32_t Value(uint32_t id, uint32_t boneAtOne, bool copyAtOne, uint32_t& copyTerm, uint32_t depth = 0) const {
        const auto constant = this->constants.find(id);

        if (constant != this->constants.end()) {
            return constant->second;
        }

        const uint32_t bone = this->BoneOf(id);

        if (bone != UINT32_MAX) {
            return bone == boneAtOne ? 1 : 0;
        }

        const Instruction sum = this->Defined(id, spv::Op::OpIAdd);
        const Instruction product = this->Defined(id, spv::Op::OpIMul);

        if (depth < 16 && sum.Count() == 5) {
            return this->Value(sum[3], boneAtOne, copyAtOne, copyTerm, depth + 1) + this->Value(sum[4], boneAtOne, copyAtOne, copyTerm, depth + 1);
        }

        if (depth < 16 && product.Count() == 5 && (this->constants.count(product[3]) || this->constants.count(product[4]))) {
            return this->Value(product[3], boneAtOne, copyAtOne, copyTerm, depth + 1) * this->Value(product[4], boneAtOne, copyAtOne, copyTerm, depth + 1);
        }

        copyTerm = copyTerm == 0 || copyTerm == id ? id : UINT32_MAX;
        return copyAtOne ? 1 : 0;
    }

    /// The reads of rows whose place depends on a bone, by the id of their pointer.
    std::map<uint32_t, RowRead> RowReads(bool& understood) const {
        std::map<uint32_t, RowRead> reads;
        understood = true;

        for (size_t at = this->firstFunction; at < this->all.size(); at++) {
            const Instruction& i = this->all[at];

            if ((i.op != spv::Op::OpAccessChain && i.op != spv::Op::OpInBoundsAccessChain) || i[3] == this->bones || i[3] == this->records) {
                continue;
            }

            RowRead read;
            uint32_t copyTerm = 0;
            read.row = this->Value(i[i.Count() - 1], UINT32_MAX, false, copyTerm);
            uint32_t boneTimes = 0;

            for (uint32_t bone = 0; bone < 4; bone++) {
                const uint32_t times = this->Value(i[i.Count() - 1], bone, false, copyTerm) - read.row;

                if (times != 0) {
                    understood &= boneTimes == 0 && times == 3;
                    boneTimes = times;
                    read.bone = bone;
                }
            }

            if (boneTimes == 0) {
                continue;
            }

            read.copyTimes = this->Value(i[i.Count() - 1], UINT32_MAX, true, copyTerm) - read.row;
            read.copyTerm = copyTerm;
            read.base = i[3];
            read.from = i.Count() == 6 ? this->From(this->Defined(i[3], spv::Op::OpBitcast)[3]) : UINT32_MAX;
            understood &= read.from != UINT32_MAX && copyTerm != UINT32_MAX && read.copyTimes == (copyTerm == 0 ? 0u : 3u);
            reads[i[2]] = read;
        }

        return reads;
    }
};

/// The id an instruction adds to a module, for those the pass may add: 0 for another instruction.
uint32_t AddedId(const Instruction& i, bool inFunction) {
    if (inFunction) {
        switch (i.op) {
            case spv::Op::OpAccessChain:
            case spv::Op::OpLoad:
            case spv::Op::OpCompositeConstruct:
            case spv::Op::OpBitcast:
            case spv::Op::OpIAdd:
            case spv::Op::OpIMul:
                return i[2];
            default:
                return 0;
        }
    }

    switch (i.op) {
        case spv::Op::OpDecorate:
        case spv::Op::OpMemberDecorate:
        case spv::Op::OpTypePointer:
        case spv::Op::OpTypeRuntimeArray:
        case spv::Op::OpTypeStruct:
            return i[1];
        case spv::Op::OpConstant:
            return i[2];
        default:
            return 0;
    }
}

/**
 * Whether the second module is the first with its rows of bones read apart and nothing else changed: every instruction of the
 * first is in the second, in its order, but the reads by a bone; each of these reads the same row of the same bone of the same
 * copy from the bones apart of its block; and what was added names new ids only.
 *
 * @param reads  how many reads were sent apart
 * @return an empty text when it is; else what is not
 */
std::string ComparedApart(const std::vector<uint32_t>& before, const std::vector<uint32_t>& after, uint32_t& reads, uint32_t& sources) {
    const Read a(before);
    const Read b(after);
    bool understoodBefore = false;
    bool understoodAfter = false;
    const std::map<uint32_t, RowRead> readsBefore = a.RowReads(understoodBefore);
    const std::map<uint32_t, RowRead> readsAfter = b.RowReads(understoodAfter);
    reads = 0;
    sources = 0;

    if (!understoodBefore || !understoodAfter) {
        return understoodBefore ? "a read by a bone of the changed program is not understood" : "a read by a bone of the program is not understood";
    }

    if (readsBefore.size() != readsAfter.size()) {
        return "the count of reads by a bone changed";
    }

    for (const auto& [id, old] : readsBefore) {
        const auto found = readsAfter.find(id);
        uint32_t source = 0;

        while (source < std::size(SOURCES) && SOURCES[source].blockRegister != old.from) {
            source++;
        }

        if (found == readsAfter.end() || source == std::size(SOURCES)) {
            return "a read by a bone is gone, or was of a block without a source";
        }

        const RowRead& moved = found->second;
        // A read that counts no copy starts at the row the source names.
        const uint32_t firstRow = old.copyTerm == 0 ? SOURCES[source].aloneRows : SOURCES[source].headerRows + 3;

        if (moved.from != RECORD_BLOCK_ADDRESSES + SOURCES[source].bonesByte || moved.bone != old.bone || old.row < firstRow || moved.row != old.row - firstRow || moved.row > 2) {
            return "a read by a bone does not take the row it took, of the bones of its block";
        }

        // The copy: the product the old read started from is made with it, and the new read takes the first bone at its number.
        const Instruction product = a.Defined(old.copyTerm, spv::Op::OpIMul);
        const Instruction first = b.Defined(moved.copyTerm, spv::Op::OpLoad);
        const Instruction number = b.Defined(first[3], spv::Op::OpAccessChain);
        const uint32_t copy = number[5];

        const bool counted = old.copyTerm != 0 ? product.Count() == 5 && (product[3] == copy || product[4] == copy) && a.Defined(copy, spv::Op::OpISub).Count() == 5 : b.constants.count(copy) && b.constants.at(copy) == 0;

        if (!counted || number.Count() != 6 || b.From(b.Defined(number[3], spv::Op::OpBitcast)[3]) != RECORD_BLOCK_ADDRESSES + SOURCES[source].firstBonesByte
            || first.Count() != 6 || first[1] != b.unsignedType || first[5] != 4) {
            return "a read by a bone does not start from the first bone of its copy";
        }

        // The two lists as the caller writes them: 16 bytes a row, 4 a first bone.
        if (b.StrideOf(moved.base) != 16 || b.StrideOf(number[3]) != 4) {
            return "the bones apart or the first bones are not read as they are written";
        }

        sources |= 1u << source;
    }

    // Everything else, instruction by instruction.
    size_t at = 0;

    for (size_t other = 0; other < b.all.size(); other++) {
        const Instruction& now = b.all[other];
        const bool same = at < a.all.size() && std::ranges::equal(a.all[at].words, now.words);

        if (same) {
            at++;
            continue;
        }

        // A read by a bone: the same pointer of the same type, from another place.
        if (at < a.all.size() && a.all[at].op == now.op && readsBefore.count(a.all[at][2]) && a.all[at][2] == now[2] && a.all[at][1] == now[1] && a.all[at].Count() == now.Count()) {
            reads++;
            at++;
            continue;
        }

        if (AddedId(now, other >= b.firstFunction) < a.bound) {
            return "an instruction changed that is no read by a bone: instruction " + std::to_string(other) + ", operation " + std::to_string(static_cast<uint32_t>(now.op));
        }
    }

    if (at != a.all.size()) {
        return "an instruction of the program is gone";
    }

    return reads == readsBefore.size() ? "" : "a read by a bone was left where it was";
}

void ExpectApart(const Validator& validator, const Shape& shape, uint32_t reads, uint32_t sources, const char* what) {
    const std::vector<uint32_t> made = MakeSkinned(shape);
    std::vector<uint32_t> module = made;
    std::string message;
    BonesResult result;

    if (validator.Available() && !validator.Validate(made, message)) {
        g_failures++;
        printf("wrong: %s: the program made here is not valid: %s\n", what, message.c_str());
    }

    if (!ReadBonesApart(module, PlaceOfBones(), result, &message)) {
        g_failures++;
        printf("wrong: %s: refused: %s\n", what, message.c_str());
        return;
    }

    uint32_t found = 0;
    uint32_t foundSources = 0;
    const std::string compared = ComparedApart(made, module, found, foundSources);

    if (!compared.empty() || !result.changed || result.reads != reads || found != reads || result.sources != sources || foundSources != sources) {
        g_failures++;
        printf("wrong: %s: %s (%u reads, %u read back, sources %u and %u)\n", what, compared.c_str(), result.reads, found, result.sources, foundSources);
    }

    // Valid as it is, and once its records are numbered in each way.
    for (const RecordForm form : { RecordForm::Single, RecordForm::Numbered, RecordForm::NumberedByDraw }) {
        std::vector<uint32_t> numbered = module;
        RecordsResult records;

        if (!NumberRecords(numbered, form, { RECORDS_SET, VERTEX_RECORDS_BINDING, RECORD_NUMBER_PUSH_OFFSET, RECORD_NUMBER_LOCATION }, records, &message) || (form != RecordForm::Single && records.recordBytes != RECORD_BYTES)) {
            g_failures++;
            printf("wrong: %s: its records cannot be numbered: %s\n", what, message.c_str());
        } else if (validator.Available() && !validator.Validate(numbered, message)) {
            g_failures++;
            printf("wrong: %s: not valid, form %u: %s\n", what, static_cast<uint32_t>(form), message.c_str());
        }
    }
}

/// A program the pass has to refuse, and leave as it was.
void ExpectRefused(const Shape& shape, const char* what) {
    const std::vector<uint32_t> made = MakeSkinned(shape);
    std::vector<uint32_t> module = made;
    std::string message;
    BonesResult result;
    result.changed = true;
    const bool done = ReadBonesApart(module, PlaceOfBones(), result, &message);

    if (done || message.empty() || module != made || result.changed || result.reads != 0) {
        g_failures++;
        printf("wrong: %s: %s\n", what, done ? "not refused" : "refused, but without a reason or with the program changed");
    }
}

/// A program the pass has nothing to do with.
void ExpectLeft(const Shape& shape, const char* what) {
    const std::vector<uint32_t> made = MakeSkinned(shape);
    std::vector<uint32_t> module = made;
    std::string message;
    BonesResult result;
    result.changed = true;

    if (!ReadBonesApart(module, PlaceOfBones(), result, &message) || module != made || result.changed || result.reads != 0 || result.sources != 0) {
        g_failures++;
        printf("wrong: %s: not left as it was: %s\n", what, message.c_str());
    }
}

/// Says which instruction of a module a word is in.
void Where(const std::vector<uint32_t>& module, size_t word) {
    size_t at = Spirv::HEADER_WORDS;
    size_t number = 0;

    while (at < module.size() && at + (module[at] >> 16) <= word && (module[at] >> 16) != 0) {
        at += module[at] >> 16;
        number++;
    }

    printf("       word %zu of %zu: word %zu of instruction %zu, operation %u, was %u\n", word, module.size(), word - at, number, at < module.size() ? module[at] & 0xFFFF : 0, module[word]);
}

void CheckPass(const Validator& validator) {
    Shape shape;
    ExpectApart(validator, shape, 12, 1, "four bones");
    shape.bones = 1;
    ExpectApart(validator, shape, 3, 1, "one bone");
    shape = {};
    shape.boneFirst = true;
    ExpectApart(validator, shape, 12, 1, "four bones, the bone first in the sum");
    shape.previous = true;
    ExpectApart(validator, shape, 24, 3, "four bones of this frame and of the one before");
    shape.bones = 1;
    ExpectApart(validator, shape, 6, 3, "one bone of this frame and of the one before");
    shape = {};
    shape.block = MODEL_PREVIOUS_PLACES_REGISTER;
    shape.firstRow = 3;
    ExpectApart(validator, shape, 12, 2, "the bones of the frame before alone");
    shape = {};
    shape.alone = true;
    ExpectApart(validator, shape, 12, 1, "four bones of one copy alone");
    shape.previous = true;
    shape.bones = 1;
    ExpectApart(validator, shape, 6, 3, "one bone of one copy alone, of this frame and of the one before");
    shape = {};
    shape.alone = true;
    shape.firstRow = MODEL_PLACES_HEADER_ROWS + 6;
    ExpectRefused(shape, "one copy alone, rows past those of a bone");
    shape.firstRow = MODEL_PLACES_HEADER_ROWS + 2;
    ExpectRefused(shape, "one copy alone, rows before the matrices");
    shape.firstRow = MODEL_PLACES_HEADER_ROWS + 3;
    shape.times = 4;
    ExpectRefused(shape, "one copy alone, matrices of four rows");

    shape = {};
    shape.bones = 0;
    ExpectLeft(shape, "a program that reads no bone");
    shape = {};
    shape.floats = true;
    ExpectLeft(shape, "a program with floats where the bones would be");
    shape = {};
    shape.model = spv::ExecutionModel::Fragment;
    ExpectLeft(shape, "a program of another stage");

    shape = {};
    shape.times = 4;
    ExpectRefused(shape, "matrices of four rows");
    shape = {};
    shape.times = 1;
    ExpectRefused(shape, "matrices of one row");
    shape = {};
    shape.firstRow = MODEL_PLACES_HEADER_ROWS + 6;
    ExpectRefused(shape, "rows past those of a bone");
    shape.firstRow = MODEL_PLACES_HEADER_ROWS + 2;
    ExpectRefused(shape, "rows before those of a bone");
    shape.firstRow = MODEL_PLACES_HEADER_ROWS;
    ExpectRefused(shape, "the rows of the placement, by the bones");
    shape = {};
    shape.block = 1;
    ExpectRefused(shape, "bones in a block without a source");
    shape = {};
    shape.block = MODEL_PREVIOUS_PLACES_REGISTER;
    ExpectRefused(shape, "the rows of this frame's block asked of the block of the frame before");
    shape = {};
    shape.matricesRow = MODEL_MATRICES_ROW - 1;
    ExpectRefused(shape, "the matrices of a copy read in another row");
    shape = {};
    shape.matricesNumber = 1;
    ExpectRefused(shape, "the matrices of a copy read in another number of the row");
    shape = {};
    shape.byInstance = true;
    ExpectRefused(shape, "copies counted from the instance");
    shape = {};
    shape.copyBackwards = true;
    ExpectRefused(shape, "copies counted backwards");
    shape = {};
    shape.rowStride = 32;
    ExpectRefused(shape, "a block whose rows are 32 bytes apart");
    shape = {};
    shape.oneNumber = true;
    ExpectRefused(shape, "one unsigned number where the four bones would be");

    // Long sums: followed for a few terms only, so that they cost no time and no memory.
    {
        const auto before = std::chrono::steady_clock::now();
        shape = {};
        shape.longSum = 20000;
        ExpectApart(validator, shape, 12, 1, "four bones beside a sum of 20,000 things");
        shape.longSumOfBone = true;
        ExpectRefused(shape, "a bone in a sum of 20,000 things");
        Expect(std::chrono::steady_clock::now() - before < std::chrono::seconds(10), "long sums take no time");
    }
    shape = {};
    shape.summed = true;
    ExpectRefused(shape, "the matrices before a copy made by a sum");
    shape = {};
    shape.boneAsNumber = true;
    ExpectRefused(shape, "a bone that is also a number of the position");
    shape = {};
    shape.whole = true;
    ExpectRefused(shape, "the bones loaded all four at once");
    shape = {};
    shape.shortRecord = true;
    ExpectRefused(shape, "a record that ends after its addresses");
    shape = {};
    shape.unsignedRows = true;
    ExpectRefused(shape, "rows that are no floats");

    // A place whose sources miss the block: refused. Without the row of the matrices at its place: refused.
    {
        const std::vector<uint32_t> made = MakeSkinned({});
        std::vector<uint32_t> module = made;
        std::string message;
        BonesResult result;
        BonesPlace place = PlaceOfBones();
        place.sources = std::span<const BonesSource>(SOURCES).subspan(1);
        Expect(!ReadBonesApart(module, place, result, &message) && module == made, "no source for the block: refused");
        place = PlaceOfBones();
        place.matricesRow = 3;
        Expect(!ReadBonesApart(module, place, result, &message) && module == made, "the matrices expected in another row: refused");
        place = PlaceOfBones();
        place.location = 1;
        Expect(ReadBonesApart(module, place, result, &message) && module == made && !result.changed, "the bones expected at the location of the weights: left as it was");
        // Addresses that would lie on the slots of the pictures are members of the record too; past its end there is none.
        const BonesSource outside[] = { { MODEL_PLACES_REGISTER, MODEL_PLACES_HEADER_ROWS, RECORD_BYTES - 4, RECORD_FIRST_BONES_BYTE } };
        place = PlaceOfBones();
        place.sources = outside;
        Expect(!ReadBonesApart(module, place, result, &message) && module == made, "an address past the end of the record: refused");
        const BonesSource onAddress[] = { { MODEL_PLACES_REGISTER, MODEL_PLACES_HEADER_ROWS, 8, RECORD_FIRST_BONES_BYTE } };
        place.sources = onAddress;
        Expect(!ReadBonesApart(module, place, result, &message) && module == made, "an address on that of a register: refused");
    }

    // The bound of the ids: above every id, and with room for the new ones under the most a module may have.
    {
        const std::vector<uint32_t> made = MakeSkinned({});

        for (const uint32_t bound : { made[Spirv::BOUND_WORD] - 1, 0xFFFFFFFCu, Spirv::MOST_IDS + 1, Spirv::MOST_IDS - 2 }) {
            std::vector<uint32_t> module = made;
            module[Spirv::BOUND_WORD] = bound;
            const std::vector<uint32_t> given = module;
            std::string message;
            BonesResult result;
            Expect(!ReadBonesApart(module, PlaceOfBones(), result, &message) && module == given && !result.changed && result.reads == 0 && result.sources == 0, "a bound of the ids too low, or without room: refused");
        }

        // A structure of one word has no id.
        std::vector<uint32_t> module = made;
        module.insert(module.begin() + Spirv::HEADER_WORDS, 0x0001001Eu);
        std::string message;
        BonesResult result;
        Expect(!ReadBonesApart(module, PlaceOfBones(), result, &message), "a structure of one word: refused");
    }

    // Cut anywhere and with every word made wrong in turn: refused or changed, nothing read past the end, and a refused
    // program is as it was.
    Shape both;
    both.previous = true;
    const std::vector<uint32_t> made = MakeSkinned(both);
    uint32_t changedCount = 0;

    for (size_t words = 0; words < made.size(); words++) {
        std::vector<uint32_t> module(made.begin(), made.begin() + words);
        const std::vector<uint32_t> cut = module;
        BonesResult result;
        std::string message;

        if (!ReadBonesApart(module, PlaceOfBones(), result, &message) && module != cut) {
            g_failures++;
            printf("wrong: a program cut at word %zu is refused and changed\n", words);
        }
    }

    for (size_t word = 0; word < made.size(); word++) {
        for (const uint32_t value : { 0u, 0xFFFFFFFFu, made[word] + 0x10000u, made[word] ^ 0x3Fu, made[word] + 1u, made[word] - 1u }) {
            std::vector<uint32_t> module = made;
            module[word] = value;
            const std::vector<uint32_t> damaged = module;
            BonesResult result;
            std::string message;
            const bool done = ReadBonesApart(module, PlaceOfBones(), result, &message);
            changedCount += done && result.changed;

            if ((!done || !result.changed) && module != damaged) {
                g_failures++;
                printf("wrong: a program with word %zu wrong is changed without saying so\n", word);
            }

            // What the pass makes of a damaged program that is still a valid one reads the same rows. One that is no longer
            // valid is no program the translator gives: there the pass has only to stay within the module.
            uint32_t reads = 0;
            uint32_t sources = 0;
            bool understood = false;

            if (done && result.changed && !Read(damaged).RowReads(understood).empty() && understood) {
                const std::string compared = ComparedApart(damaged, module, reads, sources);

                std::string invalid;

                if (!compared.empty() && validator.Available() && validator.Validate(damaged, invalid)) {
                    g_failures++;
                    printf("wrong: a program with word %zu made %u: %s\n", word, value, compared.c_str());
                    Where(made, word);
                }
            }
        }
    }

    Expect(changedCount > 0, "some damaged programs are still changed");
}

void CheckKeys() {
    TranslateOptions options;
    Expect(!options.bonesApart, "the bones are not apart by default");

    for (const RecordForm form : { RecordForm::Single, RecordForm::Numbered, RecordForm::NumberedByDraw }) {
        options.form = form;
        options.bonesApart = false;
        const uint32_t without = options.Key();
        options.bonesApart = true;
        Expect(without == static_cast<uint32_t>(form), "the key of a translation without the bones apart is the one it had");
        Expect(options.Key() != without && options.Key() > 2, "the key of a translation with the bones apart is no key of one without");
    }
}

void CheckFills() {
    const SceneFrame frame = SomeFrame();
    ModelState state;
    state.colour = { 0.25f, 0.5f, 0.75f };
    state.alpha = 0.6f;
    state.inRoom = true;
    state.transforms[1].move = { 0.3f, 0.7f };
    std::vector<ModelPlacement> copies(5);

    for (size_t i = 0; i < copies.size(); i++) {
        copies[i].toGround.m[3] = 10.0f + static_cast<float>(i);
        copies[i].toGround.m[7] = 20.0f - static_cast<float>(i);
        copies[i].bonesToView = i == 3;
    }

    const uint32_t bonesOfCopy = 7;
    std::vector<ModelBone> bones(copies.size() * bonesOfCopy);

    for (size_t i = 0; i < bones.size(); i++) {
        bones[i].rows[3] = static_cast<float>(i);
    }

    Bytes together(ModelPlacesBytes(copies.size(), bonesOfCopy));
    Bytes apart(ModelPlacesApartBytes(copies.size()), std::byte{ 0xAA });
    Expect(FillModelPlaces(frame, state, copies, bonesOfCopy, bones, together), "the places with their bones");
    Expect(FillModelPlacesApart(frame, state, copies, apart), "the places without bones");
    Expect(ModelPlacesApartBytes(1) == MODEL_PLACES_START_BYTES + MODEL_MATRIX_BYTES && ModelPlacesApartBytes(MODEL_MAX_COPIES) == MODEL_PLACES_START_BYTES + MODEL_MAX_COPIES * MODEL_MATRIX_BYTES, "the size of the places without bones");

    // The start is the same but for the matrices of a copy; each placement is the one written with the bones.
    const size_t matricesAt = MODEL_MATRICES_ROW * ROW;
    Expect(WordAt(together, matricesAt) == bonesOfCopy + 1 && WordAt(apart, matricesAt) == 1, "one matrix a copy without bones");
    Bytes startTogether(together.begin(), together.begin() + MODEL_PLACES_START_BYTES);
    Bytes startApart(apart.begin(), apart.begin() + MODEL_PLACES_START_BYTES);
    std::memset(startTogether.data() + matricesAt, 0, 4);
    std::memset(startApart.data() + matricesAt, 0, 4);
    Expect(startTogether == startApart, "the start of the places is the same with and without bones");

    for (size_t i = 0; i < copies.size(); i++) {
        Expect(std::memcmp(together.data() + ModelPlacesBytes(i, bonesOfCopy), apart.data() + ModelPlacesApartBytes(i), MODEL_MATRIX_BYTES) == 0, "the placement of a copy is the same with and without bones");
    }

    Bytes small(ModelPlacesApartBytes(copies.size()) - 1);
    Expect(!FillModelPlacesApart(frame, state, copies, small), "the places without bones: too few bytes are refused");
    Expect(!FillModelPlacesApart(frame, state, {}, apart), "the places without bones: no copy is refused");
    std::vector<ModelPlacement> many(MODEL_MAX_COPIES + 1);
    Bytes large(ModelPlacesApartBytes(many.size()));
    Expect(!FillModelPlacesApart(frame, state, many, large), "the places without bones: too many copies are refused");
    many.pop_back();
    Expect(FillModelPlacesApart(frame, state, many, large), "the places without bones: the most copies");

    // Nothing is written past the block.
    Bytes guarded(ModelPlacesApartBytes(copies.size()) + 16, std::byte{ 0x5C });
    Expect(FillModelPlacesApart(frame, state, copies, guarded) && std::all_of(guarded.end() - 16, guarded.end(), [](std::byte b) { return b == std::byte{ 0x5C }; }), "the places without bones: nothing past their size");

    const uint32_t firstBones[] = { 40, 7, 0, 65000, 123456 };
    Bytes numbers(ModelFirstBonesBytes(std::size(firstBones)) + 4, std::byte{ 0x5C });
    Expect(FillModelFirstBones(firstBones, numbers), "the first bones");

    for (size_t i = 0; i < std::size(firstBones); i++) {
        Expect(WordAt(numbers, i * MODEL_FIRST_BONE_BYTES) == firstBones[i], "the first bone of a copy is at its number");
    }

    Expect(WordAt(numbers, ModelFirstBonesBytes(std::size(firstBones))) == 0x5C5C5C5C, "the first bones: nothing past their size");
    Bytes few(ModelFirstBonesBytes(std::size(firstBones)) - 1);
    Expect(!FillModelFirstBones(firstBones, few), "the first bones: too few bytes are refused");
    Expect(!FillModelFirstBones({}, numbers), "the first bones: none is refused");
    std::vector<uint32_t> tooMany(MODEL_MAX_COPIES + 1);
    Bytes room(ModelFirstBonesBytes(tooMany.size()));
    Expect(!FillModelFirstBones(tooMany, room), "the first bones: too many copies are refused");

    // The record: the four addresses in the bytes no register has, and nothing else moves.
    ModelVertexBlocks blocks;
    blocks.places = 0x1000;
    blocks.edgeFade = 0x2000;
    blocks.projection = 0x3000;
    blocks.unread = 0x4000;
    Bytes without(RECORD_BYTES);
    Bytes with(RECORD_BYTES);
    Expect(FillModelVertexRecord(frame, blocks, without), "the vertex record without the bones apart");
    Expect(std::all_of(without.begin() + RECORD_BONES_BYTE, without.begin() + IMAGES_AT, [](std::byte b) { return b == std::byte{ 0 }; }), "the vertex record without the bones apart: zeros where no register is");
    blocks.bones = 0x1122334455667780ull;
    blocks.firstBones = 0x2122334455667784ull;
    blocks.previousBones = 0x3122334455667790ull;
    blocks.previousFirstBones = 0x4122334455667788ull;
    Expect(FillModelVertexRecord(frame, blocks, with), "the vertex record with the bones apart");
    Expect(AddressAt(with, RECORD_BONES_BYTE) == blocks.bones && AddressAt(with, RECORD_FIRST_BONES_BYTE) == blocks.firstBones, "the addresses of the bones and of the first bones");
    Expect(AddressAt(with, RECORD_PREVIOUS_BONES_BYTE) == blocks.previousBones && AddressAt(with, RECORD_PREVIOUS_FIRST_BONES_BYTE) == blocks.previousFirstBones, "the addresses of the frame before");
    Expect(RECORD_BONES_BYTE == 128 && RECORD_FIRST_BONES_BYTE == 136 && RECORD_PREVIOUS_BONES_BYTE == 144 && RECORD_PREVIOUS_FIRST_BONES_BYTE == 152, "the bytes of the addresses");
    std::memset(with.data() + RECORD_BONES_BYTE, 0, 32);
    Expect(with == without, "the vertex record: nothing else moves");

    for (int fault = 0; fault < 9; fault++) {
        ModelVertexBlocks wrong = blocks;

        switch (fault) {
            case 0: wrong.bones = 0; break;
            case 1: wrong.firstBones = 0; break;
            case 2: wrong.previousBones = 0; break;
            case 3: wrong.previousFirstBones = 0; break;
            case 4: wrong.bones += 8; break;
            case 5: wrong.firstBones += 2; break;
            case 6: wrong.previousBones += 8; break;
            case 7: wrong.previousFirstBones += 2; break;
            default: wrong.bones = wrong.firstBones = 0; break;
        }

        Expect(!FillModelVertexRecord(frame, wrong, with), "the vertex record: an address without its pair, at no multiple, or of the frame before alone, is refused");
    }

    blocks.previousBones = 0;
    blocks.previousFirstBones = 0;
    Expect(FillModelVertexRecord(frame, blocks, with) && AddressAt(with, RECORD_PREVIOUS_BONES_BYTE) == 0, "the vertex record: the bones of this frame alone");
}

} // namespace

uint32_t RunBoneChecks(const Validator& validator) {
    g_failures = 0;
    CheckPass(validator);
    CheckKeys();
    CheckFills();
    return g_failures;
}

namespace {

// Vertex programs that lay their matrices as those of the models do: fifteen rows first, the thirteenth of which holds the
// matrices of a copy; then for each copy its placement and its bones. The block of the frame before starts with its first copy.
const char* const SKINNED_START = R"(
cbuffer Places : register(b0) { float4 start[12]; uint4 matrices; float4 rest[2]; float4 rows[4081]; };
cbuffer Before : register(b2) { float4 rowsBefore[4096]; };
float3 By(float4 a, float4 b, float4 c, float3 p) { return float3(dot(a, float4(p, 1)), dot(b, float4(p, 1)), dot(c, float4(p, 1))); }
float3 Bone(uint matrixNumber, float3 p) { uint row = matrixNumber * 3; return By(rows[row], rows[row + 1], rows[row + 2], p); }
float3 BoneBefore(uint matrixNumber, float3 p) { uint row = matrixNumber * 3; return By(rowsBefore[row], rowsBefore[row + 1], rowsBefore[row + 2], p); }
)";

const char* const SKINNED_FOUR = R"(
float4 main(float3 position : POSITION, float4 weights : BLENDWEIGHT, uint4 bones : BLENDINDICES, uint instance : SV_InstanceID) : SV_Position {
    uint first = matrices.x * instance;
    float3 p = weights.x * Bone(first + 1 + bones.x, position) + weights.y * Bone(first + 1 + bones.y, position) + weights.z * Bone(first + 1 + bones.z, position) + weights.w * Bone(first + 1 + bones.w, position);
    return float4(Bone(first, p), 1);
}
)";

const char* const SKINNED_ONE = R"(
float4 main(float3 position : POSITION, float4 weights : BLENDWEIGHT, uint4 bones : BLENDINDICES, uint instance : SV_InstanceID) : SV_Position {
    uint first = matrices.x * instance;
    return float4(Bone(first, Bone(first + 1 + bones.x, position)), 1);
}
)";

const char* const SKINNED_BOTH = R"(
float4 main(float3 position : POSITION, float4 weights : BLENDWEIGHT, uint4 bones : BLENDINDICES, uint instance : SV_InstanceID, out float3 before : BEFORE) : SV_Position {
    uint first = matrices.x * instance;
    before = BoneBefore(first, BoneBefore(first + 1 + bones.x, position));
    return float4(Bone(first, Bone(first + 1 + bones.x, position)), 1);
}
)";

const char* const SKINNED_STILL = R"(
float4 main(float3 position : POSITION, uint instance : SV_InstanceID) : SV_Position {
    return float4(Bone(matrices.x * instance, position), 1);
}
)";

// The bone is also a number of the position.
const char* const SKINNED_AND_USED = R"(
float4 main(float3 position : POSITION, float4 weights : BLENDWEIGHT, uint4 bones : BLENDINDICES, uint instance : SV_InstanceID) : SV_Position {
    uint first = matrices.x * instance;
    return float4(Bone(first, Bone(first + 1 + bones.x, position)), bones.y);
}
)";

// The copies are counted by another row of the block.
const char* const SKINNED_OTHER_COUNT = R"(
float4 main(float3 position : POSITION, float4 weights : BLENDWEIGHT, uint4 bones : BLENDINDICES, uint instance : SV_InstanceID) : SV_Position {
    uint first = uint(start[3].x) * instance;
    return float4(Bone(first, Bone(first + 1 + bones.x, position)), 1);
}
)";

// Matrices of four rows.
const char* const SKINNED_FOUR_ROWS = R"(
float4 main(float3 position : POSITION, float4 weights : BLENDWEIGHT, uint4 bones : BLENDINDICES, uint instance : SV_InstanceID) : SV_Position {
    uint row = (matrices.x * instance + 1 + bones.x) * 4;
    return float4(By(rows[row], rows[row + 1], rows[row + 2], position), 1);
}
)";

} // namespace

uint32_t RunBoneCompiledChecks(const Validator& validator, const Compiler& compiler) {
    g_failures = 0;

    struct Case {
        const char* name;
        const char* source;
        // UINT32_MAX: refused.
        uint32_t reads;
        uint32_t sources;
    };

    const Case cases[] = {
        { "compiled, four bones", SKINNED_FOUR, 12, 1 },
        { "compiled, one bone", SKINNED_ONE, 3, 1 },
        { "compiled, one bone of two frames", SKINNED_BOTH, 6, 3 },
        { "compiled, no bone", SKINNED_STILL, 0, 0 },
        { "compiled, a bone used as a number", SKINNED_AND_USED, UINT32_MAX, 0 },
        { "compiled, copies counted by another row", SKINNED_OTHER_COUNT, UINT32_MAX, 0 },
        { "compiled, matrices of four rows", SKINNED_FOUR_ROWS, UINT32_MAX, 0 },
    };

    for (const Case& one : cases) {
        Bytes program;
        std::string message;
        Translation plain;
        Translation apart;
        TranslateOptions options;
        options.form = RecordForm::Single;

        if (!compiler.Compile((std::string(SKINNED_START) + one.source).c_str(), "vs_6_0", program, message) || !Translate(program, options, plain, &message)) {
            g_failures++;
            printf("wrong: %s: not compiled or not translated: %s\n", one.name, message.c_str());
            continue;
        }

        options.bonesApart = true;
        message.clear();
        const bool done = Translate(program, options, apart, &message);

        if (one.reads == UINT32_MAX) {
            if (done || message.empty() || !apart.spirv.empty()) {
                g_failures++;
                printf("wrong: %s: not refused\n", one.name);
            }

            continue;
        }

        uint32_t reads = 0;
        uint32_t sources = 0;
        const std::string compared = done ? ComparedApart(plain.spirv, apart.spirv, reads, sources) : message;

        if (!done || !compared.empty() || reads != one.reads || sources != one.sources || apart.readsBonesApart != ((one.sources & 1) != 0) || apart.readsPreviousBonesApart != ((one.sources & 2) != 0) || (one.reads == 0 && apart.spirv != plain.spirv)) {
            g_failures++;
            printf("wrong: %s: %s (%u reads, sources %u)\n", one.name, compared.c_str(), reads, sources);
            continue;
        }

        for (const RecordForm form : { RecordForm::Single, RecordForm::Numbered, RecordForm::NumberedByDraw }) {
            options.form = form;

            if (!Translate(program, options, apart, &message) || (validator.Available() && !validator.Validate(apart.spirv, message))) {
                g_failures++;
                printf("wrong: %s: not valid, form %u: %s\n", one.name, static_cast<uint32_t>(form), message.c_str());
            }
        }
    }

    return g_failures;
}

uint32_t RunBoneFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    // The vertex files of the models: those the choice can give.
    std::set<std::string> files;

    for (uint32_t shader = 0; shader < 0x8030; shader++) {
        for (uint32_t choice = 0; choice < MODEL_MAX_PICTURES * 2 * 3; choice++) {
            ModelMaterial material;
            material.shader = static_cast<uint16_t>(shader);
            material.textureCount = static_cast<uint8_t>(1 + choice % MODEL_MAX_PICTURES);
            material.numbering = choice / MODEL_MAX_PICTURES % 2 ? ModelNumbering::Stock : ModelNumbering::Newer;
            material.blend = choice / MODEL_MAX_PICTURES / 2 == 0 ? ModelBlend::Opaque : choice / MODEL_MAX_PICTURES / 2 == 1 ? ModelBlend::Blended : ModelBlend::Multiplied;
            ProgramPair programs;

            if (ChooseModelPrograms(MakeModelKind(material, ModelVertices::FourBones, ModelQuality(), SceneWays()), programs) == ModelChoice::Chosen) {
                std::string name(programs.vertex.container);
                std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                files.insert(name);
            }
        }
    }

    struct Counts {
        uint32_t programs = 0;
        uint32_t apart = 0;
        uint32_t left = 0;
        uint32_t reads = 0;
        uint32_t previous = 0;
    };

    Counts counts;
    std::map<uint32_t, uint32_t> byReads;
    std::set<std::string> found;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        std::string name = entry.path().stem().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (!entry.is_regular_file() || entry.path().extension() != ".bls" || !files.count(name)) {
            continue;
        }

        const Bytes bytes = ReadFile(entry.path());
        Container container;

        if (!container.Open(bytes, nullptr) || container.ProgramStage() != Stage::Vertex) {
            continue;
        }

        found.insert(name);
        std::set<std::array<std::byte, 16>> seen;

        for (uint32_t number = 0; number < container.EntryCount(); number++) {
            Bytes program;

            if (!container.Present(number) || !seen.insert(container.Identity(number)).second || !container.Program(number, program, nullptr)) {
                continue;
            }

            counts.programs++;
            Translation plain;
            Translation apart;
            std::string reason;
            TranslateOptions options;
            options.form = RecordForm::Single;

            if (!Translate(program, options, plain, &reason)) {
                g_failures++;
                printf("wrong: %s %u is not translated: %s\n", name.c_str(), number, reason.c_str());
                continue;
            }

            options.bonesApart = true;

            if (!Translate(program, options, apart, &reason)) {
                g_failures++;
                printf("wrong: %s %u is refused with the bones apart: %s\n", name.c_str(), number, reason.c_str());
                continue;
            }

            uint32_t reads = 0;
            uint32_t sources = 0;
            const std::string compared = ComparedApart(plain.spirv, apart.spirv, reads, sources);

            if (!compared.empty() || (reads != 0) != apart.readsBonesApart || ((sources & 2) != 0) != apart.readsPreviousBonesApart || (reads == 0 && plain.spirv != apart.spirv)) {
                g_failures++;
                printf("wrong: %s %u: %s\n", name.c_str(), number, compared.empty() ? "what the translation says of its bones is not what it reads" : compared.c_str());
                continue;
            }

            // The reads by a bone of the program as it was: as many as were sent apart, three rows a bone and a block.
            const Reads inputs = ReadsOf(plain.spirv, Stage::Vertex);
            Expect(reads == 0 || inputs.places.count(300 + MODEL_BONES_LOCATION), "a program whose bones are apart has the input of the bones");
            Expect(reads % 3 == 0 && (reads == 0 || reads == 3 || reads == 6 || reads == 12 || reads == 24), "one bone or four, of one block or two");

            counts.apart += reads != 0;
            counts.left += reads == 0;
            counts.reads += reads;
            counts.previous += (sources & 2) != 0;
            byReads[reads]++;

            // Valid, with its records numbered by draw as the draws have them; the key tells the two apart.
            options.form = RecordForm::NumberedByDraw;
            Translation byDraw;
            std::string message;
            TranslationKey keyApart;
            TranslationKey keyPlain;
            TranslateOptions plainOptions;

            if (!Translate(program, options, byDraw, &reason) || (validator.Available() && !validator.Validate(byDraw.spirv, message))) {
                g_failures++;
                printf("wrong: %s %u with the bones apart is not valid: %s%s\n", name.c_str(), number, reason.c_str(), message.c_str());
            }

            Expect(KeyOf(program, options, keyApart) && KeyOf(program, plainOptions, keyPlain) && !(keyApart == keyPlain), "the key of a program with the bones apart is its own");

            if (validator.Available() && !validator.Validate(apart.spirv, message)) {
                g_failures++;
                printf("wrong: %s %u with the bones apart and one record is not valid: %s\n", name.c_str(), number, message.c_str());
            }
        }
    }

    Expect(found.size() == files.size() && !files.empty(), "the folder has the vertex files of the models");
    Expect(counts.apart != 0 && counts.previous != 0, "some programs read their bones apart, some those of the frame before");
    printf("bones apart, %zu vertex files of the models: %u programs, %u changed (%u read the frame before too), %u left as they were, %u reads sent apart;", found.size(), counts.programs, counts.apart, counts.previous, counts.left, counts.reads);

    for (const auto& [reads, programs] : byReads) {
        printf(" %u reads: %u;", reads, programs);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
