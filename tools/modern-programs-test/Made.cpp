// The checks that need no file: containers, programs and SPIR-V modules are made here, right ones and wrong ones.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <zlib.h>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/SpirvBarycentrics.h"
#include "engine/graphics/device/modern-programs/SpirvRecords.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

constexpr uint32_t BLOCK_BYTES = 16384;

void PutWord(Bytes& bytes, size_t at, uint32_t word) {
    std::memcpy(bytes.data() + at, &word, sizeof(word));
}

void AddWord(Bytes& bytes, uint32_t word) {
    bytes.resize(bytes.size() + sizeof(word));
    PutWord(bytes, bytes.size() - sizeof(word), word);
}

uint32_t WordAt(const Bytes& bytes, size_t at) {
    uint32_t word = 0;
    std::memcpy(&word, bytes.data() + at, sizeof(word));
    return word;
}

void AddLetters(Bytes& bytes, const char* letters) {
    for (size_t i = 0; i < 4; i++) {
        bytes.push_back(static_cast<std::byte>(letters[i]));
    }
}

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: %s\n", what);
    }
}

/// A SPIR-V module written instruction by instruction.
struct Module {
    std::vector<uint32_t> words = { spv::MagicNumber, 0x00010600, 0, 64, 0 };

    void Add(spv::Op op, std::initializer_list<uint32_t> operands) {
        this->words.push_back(static_cast<uint32_t>(operands.size() + 1) << 16 | static_cast<uint32_t>(op));
        this->words.insert(this->words.end(), operands);
    }

    /// An instruction that ends with a name: OpExtension, OpEntryPoint before its interface.
    void AddNamed(spv::Op op, std::initializer_list<uint32_t> operands, const char* name, std::initializer_list<uint32_t> after = {}) {
        std::vector<uint32_t> all(operands);
        const size_t nameWords = std::strlen(name) / 4 + 1;
        const size_t at = all.size();
        all.resize(at + nameWords, 0);
        std::memcpy(all.data() + at, name, std::strlen(name));
        all.insert(all.end(), after);
        this->words.push_back(static_cast<uint32_t>(all.size() + 1) << 16 | static_cast<uint32_t>(op));
        this->words.insert(this->words.end(), all.begin(), all.end());
    }
};

template <typename Enumeration>
constexpr uint32_t W(Enumeration value) {
    return static_cast<uint32_t>(value);
}

enum : uint32_t {
    ID_MAIN = 1, ID_VOID, ID_FUNCTION_TYPE, ID_FLOAT, ID_VEC4, ID_VEC2, ID_UINT, ID_RECORD, ID_RECORD_POINTER, ID_RECORDS, ID_UINT_IN_RECORD,
    ID_IMAGE, ID_IMAGE_ARRAY, ID_IMAGE_ARRAY_POINTER, ID_IMAGES, ID_SAMPLER, ID_SAMPLER_ARRAY, ID_SAMPLER_ARRAY_POINTER, ID_SAMPLERS,
    ID_SAMPLED_IMAGE, ID_IMAGE_POINTER, ID_SAMPLER_POINTER, ID_VEC4_OUTPUT, ID_OUTPUT, ID_ZERO, ID_ONE, ID_HALF, ID_HALVES, ID_VEC3,
    ID_VEC3_INPUT, ID_BARYCENTRICS, ID_FLOAT_INPUT, ID_FIRST_IN_FUNCTION = 40,
};

/**
 * A pixel program of the shape the translator writes: a record with the slot of an image and of a sampler, both read
 * from the shared arrays, and the colour that comes of them.
 *
 * @param barycentrics  the colour is also scaled by a barycentric coordinate
 */
std::vector<uint32_t> MakePixelModule(bool barycentrics) {
    Module m;
    m.Add(spv::Op::OpCapability, { W(spv::Capability::Shader) });
    m.Add(spv::Op::OpCapability, { W(spv::Capability::RuntimeDescriptorArray) });

    if (barycentrics) {
        m.Add(spv::Op::OpCapability, { W(spv::Capability::FragmentBarycentricKHR) });
        m.AddNamed(spv::Op::OpExtension, {}, "SPV_KHR_fragment_shader_barycentric");
    }

    m.Add(spv::Op::OpMemoryModel, { W(spv::AddressingModel::Logical), W(spv::MemoryModel::GLSL450) });

    if (barycentrics) {
        m.AddNamed(spv::Op::OpEntryPoint, { W(spv::ExecutionModel::Fragment), ID_MAIN }, "main", { ID_RECORDS, ID_IMAGES, ID_SAMPLERS, ID_OUTPUT, ID_BARYCENTRICS });
    } else {
        m.AddNamed(spv::Op::OpEntryPoint, { W(spv::ExecutionModel::Fragment), ID_MAIN }, "main", { ID_RECORDS, ID_IMAGES, ID_SAMPLERS, ID_OUTPUT });
    }

    m.Add(spv::Op::OpExecutionMode, { ID_MAIN, W(spv::ExecutionMode::OriginUpperLeft) });
    m.Add(spv::Op::OpDecorate, { ID_RECORD, W(spv::Decoration::Block) });
    m.Add(spv::Op::OpMemberDecorate, { ID_RECORD, 0, W(spv::Decoration::Offset), 0 });
    m.Add(spv::Op::OpMemberDecorate, { ID_RECORD, 1, W(spv::Decoration::Offset), 4 });
    m.Add(spv::Op::OpDecorate, { ID_RECORDS, W(spv::Decoration::DescriptorSet), RECORDS_SET });
    m.Add(spv::Op::OpDecorate, { ID_RECORDS, W(spv::Decoration::Binding), RECORDS_BINDING });
    m.Add(spv::Op::OpDecorate, { ID_IMAGES, W(spv::Decoration::DescriptorSet), SHARED_SET });
    m.Add(spv::Op::OpDecorate, { ID_IMAGES, W(spv::Decoration::Binding), IMAGES_BINDING });
    m.Add(spv::Op::OpDecorate, { ID_SAMPLERS, W(spv::Decoration::DescriptorSet), SHARED_SET });
    m.Add(spv::Op::OpDecorate, { ID_SAMPLERS, W(spv::Decoration::Binding), SAMPLERS_BINDING });
    m.Add(spv::Op::OpDecorate, { ID_OUTPUT, W(spv::Decoration::Location), 0 });

    if (barycentrics) {
        m.Add(spv::Op::OpDecorate, { ID_BARYCENTRICS, W(spv::Decoration::BuiltIn), W(spv::BuiltIn::BaryCoordKHR) });
    }

    m.Add(spv::Op::OpTypeVoid, { ID_VOID });
    m.Add(spv::Op::OpTypeFunction, { ID_FUNCTION_TYPE, ID_VOID });
    m.Add(spv::Op::OpTypeFloat, { ID_FLOAT, 32 });
    m.Add(spv::Op::OpTypeVector, { ID_VEC4, ID_FLOAT, 4 });
    m.Add(spv::Op::OpTypeVector, { ID_VEC2, ID_FLOAT, 2 });
    m.Add(spv::Op::OpTypeInt, { ID_UINT, 32, 0 });
    m.Add(spv::Op::OpTypeStruct, { ID_RECORD, ID_UINT, ID_UINT });
    m.Add(spv::Op::OpTypePointer, { ID_RECORD_POINTER, W(spv::StorageClass::Uniform), ID_RECORD });
    m.Add(spv::Op::OpVariable, { ID_RECORD_POINTER, ID_RECORDS, W(spv::StorageClass::Uniform) });
    m.Add(spv::Op::OpTypePointer, { ID_UINT_IN_RECORD, W(spv::StorageClass::Uniform), ID_UINT });
    m.Add(spv::Op::OpTypeImage, { ID_IMAGE, ID_FLOAT, W(spv::Dim::Dim2D), 0, 0, 0, 1, W(spv::ImageFormat::Unknown) });
    m.Add(spv::Op::OpTypeRuntimeArray, { ID_IMAGE_ARRAY, ID_IMAGE });
    m.Add(spv::Op::OpTypePointer, { ID_IMAGE_ARRAY_POINTER, W(spv::StorageClass::UniformConstant), ID_IMAGE_ARRAY });
    m.Add(spv::Op::OpVariable, { ID_IMAGE_ARRAY_POINTER, ID_IMAGES, W(spv::StorageClass::UniformConstant) });
    m.Add(spv::Op::OpTypeSampler, { ID_SAMPLER });
    m.Add(spv::Op::OpTypeRuntimeArray, { ID_SAMPLER_ARRAY, ID_SAMPLER });
    m.Add(spv::Op::OpTypePointer, { ID_SAMPLER_ARRAY_POINTER, W(spv::StorageClass::UniformConstant), ID_SAMPLER_ARRAY });
    m.Add(spv::Op::OpVariable, { ID_SAMPLER_ARRAY_POINTER, ID_SAMPLERS, W(spv::StorageClass::UniformConstant) });
    m.Add(spv::Op::OpTypeSampledImage, { ID_SAMPLED_IMAGE, ID_IMAGE });
    m.Add(spv::Op::OpTypePointer, { ID_IMAGE_POINTER, W(spv::StorageClass::UniformConstant), ID_IMAGE });
    m.Add(spv::Op::OpTypePointer, { ID_SAMPLER_POINTER, W(spv::StorageClass::UniformConstant), ID_SAMPLER });
    m.Add(spv::Op::OpTypePointer, { ID_VEC4_OUTPUT, W(spv::StorageClass::Output), ID_VEC4 });
    m.Add(spv::Op::OpVariable, { ID_VEC4_OUTPUT, ID_OUTPUT, W(spv::StorageClass::Output) });
    m.Add(spv::Op::OpConstant, { ID_UINT, ID_ZERO, 0 });
    m.Add(spv::Op::OpConstant, { ID_UINT, ID_ONE, 1 });
    m.Add(spv::Op::OpConstant, { ID_FLOAT, ID_HALF, 0x3F000000 });
    m.Add(spv::Op::OpConstantComposite, { ID_VEC2, ID_HALVES, ID_HALF, ID_HALF });

    if (barycentrics) {
        m.Add(spv::Op::OpTypeVector, { ID_VEC3, ID_FLOAT, 3 });
        m.Add(spv::Op::OpTypePointer, { ID_VEC3_INPUT, W(spv::StorageClass::Input), ID_VEC3 });
        m.Add(spv::Op::OpVariable, { ID_VEC3_INPUT, ID_BARYCENTRICS, W(spv::StorageClass::Input) });
        m.Add(spv::Op::OpTypePointer, { ID_FLOAT_INPUT, W(spv::StorageClass::Input), ID_FLOAT });
    }

    uint32_t id = ID_FIRST_IN_FUNCTION;
    const uint32_t label = id++, imageSlotAt = id++, imageSlot = id++, imageAt = id++, image = id++, samplerSlotAt = id++, samplerSlot = id++;
    const uint32_t samplerAt = id++, sampler = id++, sampled = id++, colour = id++, coordinateAt = id++, coordinate = id++, scaled = id++;

    m.Add(spv::Op::OpFunction, { ID_VOID, ID_MAIN, 0, ID_FUNCTION_TYPE });
    m.Add(spv::Op::OpLabel, { label });
    m.Add(spv::Op::OpAccessChain, { ID_UINT_IN_RECORD, imageSlotAt, ID_RECORDS, ID_ZERO });
    m.Add(spv::Op::OpLoad, { ID_UINT, imageSlot, imageSlotAt });
    m.Add(spv::Op::OpAccessChain, { ID_IMAGE_POINTER, imageAt, ID_IMAGES, imageSlot });
    m.Add(spv::Op::OpLoad, { ID_IMAGE, image, imageAt });
    m.Add(spv::Op::OpAccessChain, { ID_UINT_IN_RECORD, samplerSlotAt, ID_RECORDS, ID_ONE });
    m.Add(spv::Op::OpLoad, { ID_UINT, samplerSlot, samplerSlotAt });
    m.Add(spv::Op::OpAccessChain, { ID_SAMPLER_POINTER, samplerAt, ID_SAMPLERS, samplerSlot });
    m.Add(spv::Op::OpLoad, { ID_SAMPLER, sampler, samplerAt });
    m.Add(spv::Op::OpSampledImage, { ID_SAMPLED_IMAGE, sampled, image, sampler });
    m.Add(spv::Op::OpImageSampleImplicitLod, { ID_VEC4, colour, sampled, ID_HALVES });

    if (barycentrics) {
        m.Add(spv::Op::OpAccessChain, { ID_FLOAT_INPUT, coordinateAt, ID_BARYCENTRICS, ID_ZERO });
        m.Add(spv::Op::OpLoad, { ID_FLOAT, coordinate, coordinateAt });
        m.Add(spv::Op::OpVectorTimesScalar, { ID_VEC4, scaled, colour, coordinate });
        m.Add(spv::Op::OpStore, { ID_OUTPUT, scaled });
    } else {
        m.Add(spv::Op::OpStore, { ID_OUTPUT, colour });
    }

    m.Add(spv::Op::OpReturn, {});
    m.Add(spv::Op::OpFunctionEnd, {});
    return m.words;
}

/**
 * A vertex program that reads a number from its record and writes it as a position.
 *
 * @param outputAtLocation0  it also has an output at the location the record number would take
 */
std::vector<uint32_t> MakeVertexModule(bool outputAtLocation0, spv::ExecutionModel model = spv::ExecutionModel::Vertex) {
    Module m;
    m.Add(spv::Op::OpCapability, { W(spv::Capability::Shader) });
    m.Add(spv::Op::OpMemoryModel, { W(spv::AddressingModel::Logical), W(spv::MemoryModel::GLSL450) });
    m.AddNamed(spv::Op::OpEntryPoint, { W(model), ID_MAIN }, "main", { ID_RECORDS, ID_OUTPUT });
    m.Add(spv::Op::OpDecorate, { ID_RECORD, W(spv::Decoration::Block) });
    m.Add(spv::Op::OpMemberDecorate, { ID_RECORD, 0, W(spv::Decoration::Offset), 0 });
    m.Add(spv::Op::OpDecorate, { ID_RECORDS, W(spv::Decoration::DescriptorSet), RECORDS_SET });
    m.Add(spv::Op::OpDecorate, { ID_RECORDS, W(spv::Decoration::Binding), VERTEX_RECORDS_BINDING });

    if (outputAtLocation0) {
        m.Add(spv::Op::OpDecorate, { ID_OUTPUT, W(spv::Decoration::Location), 0 });
    } else {
        m.Add(spv::Op::OpDecorate, { ID_OUTPUT, W(spv::Decoration::BuiltIn), W(spv::BuiltIn::Position) });
    }

    m.Add(spv::Op::OpTypeVoid, { ID_VOID });
    m.Add(spv::Op::OpTypeFunction, { ID_FUNCTION_TYPE, ID_VOID });
    m.Add(spv::Op::OpTypeFloat, { ID_FLOAT, 32 });
    m.Add(spv::Op::OpTypeVector, { ID_VEC4, ID_FLOAT, 4 });
    m.Add(spv::Op::OpTypeInt, { ID_UINT, 32, 0 });
    m.Add(spv::Op::OpTypeStruct, { ID_RECORD, ID_UINT });
    m.Add(spv::Op::OpTypePointer, { ID_RECORD_POINTER, W(spv::StorageClass::Uniform), ID_RECORD });
    m.Add(spv::Op::OpVariable, { ID_RECORD_POINTER, ID_RECORDS, W(spv::StorageClass::Uniform) });
    m.Add(spv::Op::OpTypePointer, { ID_UINT_IN_RECORD, W(spv::StorageClass::Uniform), ID_UINT });
    m.Add(spv::Op::OpTypePointer, { ID_VEC4_OUTPUT, W(spv::StorageClass::Output), ID_VEC4 });
    m.Add(spv::Op::OpVariable, { ID_VEC4_OUTPUT, ID_OUTPUT, W(spv::StorageClass::Output) });
    m.Add(spv::Op::OpConstant, { ID_UINT, ID_ZERO, 0 });

    uint32_t id = ID_FIRST_IN_FUNCTION;
    const uint32_t label = id++, numberAt = id++, number = id++, asFloat = id++, position = id++;

    m.Add(spv::Op::OpFunction, { ID_VOID, ID_MAIN, 0, ID_FUNCTION_TYPE });
    m.Add(spv::Op::OpLabel, { label });
    m.Add(spv::Op::OpAccessChain, { ID_UINT_IN_RECORD, numberAt, ID_RECORDS, ID_ZERO });
    m.Add(spv::Op::OpLoad, { ID_UINT, number, numberAt });
    m.Add(spv::Op::OpConvertUToF, { ID_FLOAT, asFloat, number });
    m.Add(spv::Op::OpCompositeConstruct, { ID_VEC4, position, asFloat, asFloat, asFloat, asFloat });
    m.Add(spv::Op::OpStore, { ID_OUTPUT, position });
    m.Add(spv::Op::OpReturn, {});
    m.Add(spv::Op::OpFunctionEnd, {});
    return m.words;
}

/// How many instructions of a module have this operation and, when asked, these two operands after the first.
uint32_t Count(const std::vector<uint32_t>& module, spv::Op op, uint32_t second = UINT32_MAX, uint32_t third = UINT32_MAX) {
    uint32_t count = 0;

    for (size_t at = 5; at < module.size() && (module[at] >> 16) != 0; at += module[at] >> 16) {
        const size_t words = module[at] >> 16;

        if (static_cast<spv::Op>(module[at] & 0xFFFF) == op && (second == UINT32_MAX || (words > 2 && module[at + 2] == second))
            && (third == UINT32_MAX || (words > 3 && module[at + 3] == third))) {
            count++;
        }
    }

    return count;
}

void ExpectValid(const Validator& validator, const std::vector<uint32_t>& module, const char* what) {
    std::string message;

    // A validator that is missing is counted once, by the caller.
    if (validator.Available() && !validator.Validate(module, message)) {
        g_failures++;
        printf("wrong: %s is not valid: %s\n", what, message.c_str());
    }
}

void CheckModules(const Validator& validator) {
    const RecordsPlace pixelPlace = { RECORDS_SET, RECORDS_BINDING, RECORD_NUMBER_PUSH_OFFSET, 1 };
    const RecordsPlace vertexPlace = { RECORDS_SET, VERTEX_RECORDS_BINDING, RECORD_NUMBER_PUSH_OFFSET, RECORD_NUMBER_LOCATION };
    const uint32_t pushConstant = W(spv::StorageClass::PushConstant);
    RecordsResult result;
    std::string reason;

    const std::vector<uint32_t> pixel = MakePixelModule(false);
    const std::vector<uint32_t> vertex = MakeVertexModule(false);
    ExpectValid(validator, pixel, "the pixel program made here");
    ExpectValid(validator, vertex, "the vertex program made here");

    std::vector<uint32_t> module = pixel;
    Expect(NumberRecords(module, RecordForm::Single, pixelPlace, result, &reason) && module == pixel && !result.changed, "a single record leaves the program as it is");

    module = pixel;
    Expect(NumberRecords(module, RecordForm::Numbered, pixelPlace, result, &reason) && result.changed && result.recordBytes == 16, "pixel, numbered: changed, 16 bytes a record");
    ExpectValid(validator, module, "pixel, numbered");
    Expect(Count(module, spv::Op::OpVariable, UINT32_MAX, pushConstant) == 1, "pixel, numbered: the number is a push constant");
    Expect(Count(module, spv::Op::OpTypeRuntimeArray) == 3, "pixel, numbered: the records are an array");
    Expect(Count(module, spv::Op::OpDecorate, W(spv::Decoration::NonUniform)) == 0, "pixel, numbered: nothing is marked");

    module = pixel;
    Expect(NumberRecords(module, RecordForm::NumberedByDraw, pixelPlace, result, &reason) && result.changed, "pixel, by draw: changed");
    ExpectValid(validator, module, "pixel, by draw");
    Expect(Count(module, spv::Op::OpVariable, UINT32_MAX, pushConstant) == 0, "pixel, by draw: no push constant");
    Expect(Count(module, spv::Op::OpDecorate, W(spv::Decoration::Flat)) == 1, "pixel, by draw: the number comes in flat");
    Expect(Count(module, spv::Op::OpDecorate, W(spv::Decoration::NonUniform)) == 5, "pixel, by draw: the image, the sampler and their pair are marked");
    Expect(Count(module, spv::Op::OpCapability, UINT32_MAX) == 4, "pixel, by draw: two capabilities more");

    const RecordsPlace taken = { RECORDS_SET, RECORDS_BINDING, RECORD_NUMBER_PUSH_OFFSET, 0 };
    module = pixel;
    Expect(NumberRecords(module, RecordForm::NumberedByDraw, taken, result, &reason), "pixel, by draw: an output at the location does not hinder the input");

    module = vertex;
    Expect(NumberRecords(module, RecordForm::NumberedByDraw, vertexPlace, result, &reason) && result.changed && result.recordBytes == 16, "vertex, by draw: changed");
    ExpectValid(validator, module, "vertex, by draw");
    Expect(Count(module, spv::Op::OpDecorate, W(spv::Decoration::BuiltIn), W(spv::BuiltIn::DrawIndex)) == 1, "vertex, by draw: reads the draw index");
    Expect(Count(module, spv::Op::OpVariable, UINT32_MAX, pushConstant) == 1, "vertex, by draw: reads the push constant");
    Expect(Count(module, spv::Op::OpIAdd) == 1, "vertex, by draw: adds them");

    module = vertex;
    Expect(NumberRecords(module, RecordForm::Numbered, vertexPlace, result, &reason) && result.changed, "vertex, numbered: changed");
    ExpectValid(validator, module, "vertex, numbered");

    // A vertex program that reads no record at the place still hands the number on.
    module = vertex;
    Expect(NumberRecords(module, RecordForm::NumberedByDraw, pixelPlace, result, &reason) && result.changed && result.recordBytes == 0, "vertex without a record, by draw: hands the number on");
    ExpectValid(validator, module, "vertex without a record, by draw");
    module = vertex;
    Expect(NumberRecords(module, RecordForm::Numbered, pixelPlace, result, &reason) && !result.changed && module == vertex, "vertex without a record, numbered: left as it is");

    module = MakeVertexModule(true);
    reason.clear();
    Expect(!NumberRecords(module, RecordForm::NumberedByDraw, vertexPlace, result, &reason) && !reason.empty() && module == MakeVertexModule(true), "vertex, by draw: refused when the location is taken");

    module = MakeVertexModule(false, spv::ExecutionModel::Geometry);
    reason.clear();
    Expect(!NumberRecords(module, RecordForm::NumberedByDraw, vertexPlace, result, &reason) && !reason.empty(), "another stage, by draw: refused");

    // Cut anywhere, a module is refused or rewritten, and nothing is read past its end.
    for (size_t words = 0; words < pixel.size(); words++) {
        module.assign(pixel.begin(), pixel.begin() + words);
        NumberRecords(module, RecordForm::NumberedByDraw, pixelPlace, result, &reason);
        module.assign(pixel.begin(), pixel.begin() + words);
        RemoveBarycentrics(module, &reason);
    }

    // Every word made wrong in turn.
    for (size_t word = 0; word < pixel.size(); word++) {
        for (const uint32_t value : { 0u, 0xFFFFFFFFu, pixel[word] + 0x10000u, pixel[word] ^ 0x3Fu }) {
            module = pixel;
            module[word] = value;
            NumberRecords(module, RecordForm::NumberedByDraw, pixelPlace, result, &reason);
            module = vertex;
            module[word % vertex.size()] = value;
            NumberRecords(module, RecordForm::NumberedByDraw, vertexPlace, result, &reason);
        }
    }

    const std::vector<uint32_t> withBarycentrics = MakePixelModule(true);
    ExpectValid(validator, withBarycentrics, "the pixel program with barycentric coordinates made here");
    module = withBarycentrics;
    Expect(RemoveBarycentrics(module, &reason) && module != withBarycentrics, "barycentric coordinates: removed");
    ExpectValid(validator, module, "the pixel program without its barycentric coordinates");
    Expect(Count(module, spv::Op::OpCapability, UINT32_MAX) == 2 && Count(module, spv::Op::OpExtension) == 0, "barycentric coordinates: no capability, no extension");
    Expect(Count(module, spv::Op::OpDecorate, W(spv::Decoration::BuiltIn)) == 0, "barycentric coordinates: no built-in input");
    Expect(Count(module, spv::Op::OpConstantNull) == 1, "barycentric coordinates: a zero in their place");
    Expect(NumberRecords(module, RecordForm::NumberedByDraw, pixelPlace, result, &reason), "barycentric coordinates, then records by draw");
    ExpectValid(validator, module, "the pixel program without its barycentric coordinates, by draw");

    module = pixel;
    Expect(RemoveBarycentrics(module, &reason) && module == pixel, "no barycentric coordinates: left as it is");

    // An input read at each vertex needs the feature the coordinates need, whether they are there or not.
    for (const std::vector<uint32_t>& from : { pixel, withBarycentrics }) {
        Module perVertex;
        perVertex.words = from;
        perVertex.Add(spv::Op::OpDecorate, { ID_OUTPUT, W(spv::Decoration::PerVertexKHR) });
        module = perVertex.words;
        reason.clear();
        Expect(!RemoveBarycentrics(module, &reason) && !reason.empty() && module == perVertex.words, "an input read at each vertex: refused, the module left as it was");
    }

    // The records of a stage are looked for at its own binding, in the block of one record and in the array.
    module = pixel;
    Expect(NumberRecords(module, RecordForm::NumberedByDraw, pixelPlace, result, &reason) && ReadsRecords(module, pixelPlace) && !ReadsRecords(module, vertexPlace), "pixel, by draw: reads its records, not those of the vertex stage");
    Expect(ReadsRecords(pixel, pixelPlace) && !ReadsRecords(pixel, vertexPlace), "pixel, single: reads its records, not those of the vertex stage");
}

void CheckPrograms() {
    const Bytes code = NoiseAsCode(1000, 7);
    const Bytes program = MakeProgram(1, code);
    ProgramParts parts;
    std::string reason;

    Expect(ReadProgram(program, parts, &reason) && parts.stage == Stage::Vertex && parts.bitcode.size() == code.size() && std::equal(code.begin(), code.end(), parts.bitcode.begin()), "a program made here: its stage and its code are found");
    Expect(ReadProgram(MakeProgram(0, code), parts, &reason) && parts.stage == Stage::Pixel, "pixel stage");
    Expect(ReadProgram(MakeProgram(5, code), parts, &reason) && parts.stage == Stage::Compute, "compute stage");

    // Bytes after the end the program gives are not part of it.
    Bytes longer = program;
    longer.resize(longer.size() + 13);
    Expect(ReadProgram(longer, parts, &reason), "bytes after a program do not hinder");

    for (size_t byte = 20; byte < program.size(); byte += 37) {
        Bytes changed = program;
        changed[byte] ^= std::byte{ 0x10 };
        reason.clear();
        Expect(!ReadProgram(changed, parts, &reason) && !reason.empty(), "a changed byte: refused with a reason");
    }

    for (size_t bytes = 0; bytes < program.size(); bytes++) {
        reason.clear();
        Expect(!ReadProgram(std::span(program).first(bytes), parts, &reason) && !reason.empty(), "a program cut short: refused with a reason");
    }

    // Every word of the tables made wrong, with a right digest: refused or read, never past the end.
    for (size_t at = 24; at + 4 <= 80; at += 4) {
        for (const uint32_t value : { 0u, 1u, 0x7FFFFFFFu, 0xFFFFFFFFu, WordAt(program, at) + 1, WordAt(program, at) - 1, WordAt(program, at) + 4 }) {
            Bytes changed = program;
            PutWord(changed, at, value);
            SignProgram(changed);

            if (ReadProgram(changed, parts, &reason)) {
                Expect(parts.bitcode.data() >= changed.data() && parts.bitcode.data() + parts.bitcode.size() <= changed.data() + changed.size(), "the code lies in the program");
            }
        }
    }

    Translation translation;
    TranslationKey key;
    TranslationKey otherKey;
    reason.clear();
    // Noise behind the first word of bitcode would go to the translator: that is a case of Damaged.cpp, not of these checks.
    Expect(!Translate(MakeProgram(1, Noise(1000, 7)), {}, translation, &reason) && !reason.empty() && translation.spirv.empty(), "a program whose code is noise: refused with a reason");
    reason.clear();
    Expect(!Translate(MakeProgram(1, Bytes(64)), {}, translation, &reason) && !reason.empty(), "a program whose code is zeros: refused with a reason");
    reason.clear();
    Expect(!Translate(MakeProgram(6, code), {}, translation, &reason) && reason.find("library") != std::string::npos, "a library: refused");
    reason.clear();
    Expect(!Translate(MakeProgram(5, code), {}, translation, &reason) && reason.find("draw") != std::string::npos, "a compute program, by draw: refused");
    Expect(!Translate({}, {}, translation, &reason), "no bytes: refused");

    Expect(KeyOf(program, {}, key) && KeyOf(program, {}, otherKey) && key == otherKey && key.version == VERSION, "the key of a program is the same each time");
    Expect(KeyOf(program, { RecordForm::Single }, otherKey) && !(key == otherKey), "another form, another key");
    Expect(KeyOf(MakeProgram(1, NoiseAsCode(1000, 8)), {}, otherKey) && !(key == otherKey), "another program, another key");
    Expect(!KeyOf(std::span(program).first(20), {}, key), "no key for bytes that are no program");

    // A size under what a program has before its first part is the size of no program.
    for (const uint32_t size : { 0u, 31u }) {
        Bytes small = program;
        PutWord(small, 24, size);
        Expect(!KeyOf(small, {}, key) && key == TranslationKey(), "no key for a program that says it is smaller than its own header");
    }

    Bytes header(program.begin(), program.begin() + 32);
    PutWord(header, 24, 32);
    Expect(KeyOf(header, {}, key) && key.programBytes == 32, "a key for the smallest size a program can say");
}

/// Opens some bytes as a container and asks for every entry: whatever the bytes, this must come back.
void OpenAndReadAll(const Bytes& file) {
    Container container;
    std::string reason;
    Bytes program;

    if (!container.Open(file, &reason)) {
        Expect(!reason.empty() && container.EntryCount() == 0, "a refused container has a reason and no entry");
        return;
    }

    for (uint32_t entry = 0; entry < std::min<uint32_t>(container.EntryCount(), 64); entry++) {
        container.Present(entry);
        container.Identity(entry);
        container.Program(entry, program, &reason);
    }
}

/**
 * A deflated stream of no bytes, whose two tables have a single code each.
 *
 * @param literalBits   the length of the code that ends the block: 1, 2 or 15
 * @param distanceBits  the length of the code of the distances: 1, 2 or 15
 */
std::vector<unsigned char> StreamOfTables(uint32_t literalBits, uint32_t distanceBits) {
    std::vector<unsigned char> stream = { 0x78, 0x01 };
    uint32_t used = 0;

    const auto add = [&](uint32_t value, uint32_t bits) {
        for (uint32_t i = 0; i < bits; i++, used++) {
            if (used % 8 == 0) {
                stream.push_back(0);
            }

            stream.back() |= static_cast<unsigned char>((value >> i & 1) << used % 8);
        }
    };

    // How a length is written: "10" for 1, "110" for 2, "111" for 15; "0" repeats a length of zero.
    const auto addLength = [&](uint32_t length) { length == 1 ? add(1, 2) : add(length == 2 ? 3 : 7, 3); };

    // The last block, with tables of its own: 257 literals, 1 distance, 19 lengths of the codes that write lengths.
    add(1, 1);
    add(2, 2);
    add(0, 5);
    add(0, 5);
    add(15, 4);

    for (const uint32_t length : { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 }) {
        add(length == 18 ? 1 : length == 1 ? 2 : length == 2 || length == 15 ? 3 : 0, 3);
    }

    // 138 and 118 literals without a code, the end of the block, the distance.
    add(0, 1);
    add(127, 7);
    add(0, 1);
    add(107, 7);
    addLength(literalBits);
    addLength(distanceBits);
    add(0, literalBits);

    // The checksum of no bytes.
    stream.insert(stream.end(), { 0, 0, 0, 1 });
    return stream;
}

/// The tables of a stream come from a file: zlib must refuse those that would make it read or write past its own.
void CheckTables() {
    const auto inflate = [](const std::vector<unsigned char>& stream) {
        unsigned char bytes[16];
        uLongf written = sizeof(bytes);
        return uncompress(bytes, &written, stream.data(), static_cast<uLong>(stream.size()));
    };

    Expect(inflate(StreamOfTables(1, 1)) == Z_OK, "a stream with the smallest tables inflates");
    Expect(inflate(StreamOfTables(2, 1)) == Z_DATA_ERROR, "a stream with an incomplete table of literals is refused");
    Expect(inflate(StreamOfTables(1, 15)) == Z_DATA_ERROR, "a stream with an incomplete table of distances, of the longest code, is refused");
}

void CheckContainers() {
    const std::vector<Bytes> programs = { MakeProgram(1, NoiseAsCode(100, 1)), MakeProgram(1, NoiseAsCode(40000, 2)), MakeProgram(1, NoiseAsCode(20000, 4)), MakeProgram(1, NoiseAsCode(3 * BLOCK_BYTES, 3)) };
    const std::vector<uint32_t> entries = { 0, NO_PROGRAM, 1, 1, 2, NO_PROGRAM, 3 };
    const Bytes file = MakeContainer(programs, entries);
    Container container;
    std::string reason;
    Bytes program;

    Expect(container.Open(file, &reason), "a container made here opens");
    Expect(container.EntryCount() == entries.size() && container.ProgramStage() == Stage::Vertex, "its entries are counted, its stage is known");

    for (uint32_t entry = 0; entry < container.EntryCount(); entry++) {
        const bool present = entries[entry] != NO_PROGRAM;
        Expect(container.Present(entry) == present, "an entry is present when it names a program");
        reason.clear();

        if (present) {
            Expect(container.Program(entry, program, &reason) && program == programs[entries[entry]], "the program of an entry comes back as it was made");
        } else {
            Expect(!container.Program(entry, program, &reason) && !reason.empty() && program.empty(), "an entry without a program gives a reason");
        }
    }

    Expect(container.Identity(2) == container.Identity(3) && container.Identity(0) != container.Identity(2), "entries that share a program say so");
    Expect(container.Identity(1) == std::array<std::byte, 16>(), "no identity without a program");
    reason.clear();
    Expect(!container.Present(7) && !container.Program(7, program, &reason) && !reason.empty(), "no entry after the last one");
    Expect(!container.Present(UINT32_MAX), "no entry at the largest number");

    Container none;
    Expect(none.Open(MakeContainer({}, { NO_PROGRAM, NO_PROGRAM }), &reason) && none.EntryCount() == 2 && none.ProgramStage() == Stage::Unknown, "a container without programs opens");

    // Cut at every length.
    for (size_t bytes = 0; bytes < file.size(); bytes += bytes < 4096 ? 1 : 251) {
        OpenAndReadAll(Bytes(file.begin(), file.begin() + bytes));
    }

    reason.clear();
    Expect(!container.Open(std::span(file).first(file.size() - 1), &reason) && !reason.empty(), "a container cut by one byte is refused");

    // Every word of the header and of the tables made wrong in turn.
    const uint32_t tablesEnd = WordAt(file, 28);
    uint32_t refused = 0;

    for (size_t at = 0; at + 4 <= tablesEnd; at += 4) {
        const uint32_t was = WordAt(file, at);

        for (const uint32_t value : { 0u, 1u, 0x7FFFFFFFu, 0xFFFFFFF0u, 0xFFFFFFFFu, was + 1, was - 1, was + BLOCK_BYTES, was * 2 }) {
            Bytes changed = file;
            PutWord(changed, at, value);
            OpenAndReadAll(changed);
            refused += !container.Open(changed, &reason);
        }
    }

    Expect(refused > 100, "wrong tables are refused");

    // Where the tables end, from the head alone.
    uint64_t end = 0;
    reason.clear();
    Expect(Container::TablesEnd(std::span(file).first(Container::HEAD_BYTES), 0, end, &reason) && end == tablesEnd && reason.empty(), "the head alone says where the tables end");
    Expect(Container::TablesEnd(file, file.size(), end, nullptr) && end == tablesEnd, "the whole file says the same");
    Expect(Container::TablesEnd(file, tablesEnd, end, nullptr) && end == tablesEnd, "a file that ends with its tables has them");
    Expect(!Container::TablesEnd(file, tablesEnd - 1, end, &reason) && end == 0 && !reason.empty(), "tables that pass the end of the file are refused");
    Expect(!Container::TablesEnd(file, uint64_t(UINT32_MAX) + 1, end, nullptr), "a file too long for a container is refused");
    Expect(TablesBytes(std::span(file).first(Container::HEAD_BYTES)) == tablesEnd && TablesBytes(file) == tablesEnd, "the bytes of the tables are where they end");
    Expect(TablesBytes({}) == 0, "no bytes have no tables");

    {
        // More entries than 4 GiB hold: an end that TablesEnd gives when it is not told the size of the file.
        Bytes changed(file.begin(), file.begin() + Container::HEAD_BYTES);
        PutWord(changed, 16, 0x10000000u);
        Expect(Container::TablesEnd(changed, 0, end, nullptr) && end > UINT32_MAX && TablesBytes(changed) == 0, "tables longer than any file have no bytes");
    }

    for (size_t bytes = 0; bytes < Container::HEAD_BYTES; bytes++) {
        reason.clear();
        end = 1;
        Expect(!Container::TablesEnd(std::span(file).first(bytes), 0, end, &reason) && end == 0 && !reason.empty(), "a head cut short says nothing");
        Expect(TablesBytes(std::span(file).first(bytes)) == 0, "a head cut short has no tables");
    }

    // A damaged head: what names the file is refused, and no table is said to end before it starts or past the file.
    for (size_t at = 0; at + 4 <= Container::HEAD_BYTES; at += 4) {
        const uint32_t was = WordAt(file, at);

        for (const uint32_t value : { 0u, 1u, 0x7FFFFFFFu, 0xFFFFFFF0u, 0xFFFFFFFFu, was + 1, was - 1, was ^ 0x100u }) {
            Bytes changed(file.begin(), file.begin() + Container::HEAD_BYTES);
            PutWord(changed, at, value);
            const bool given = Container::TablesEnd(changed, file.size(), end, nullptr);
            uint64_t unknown = 0;
            const bool givenUnknown = Container::TablesEnd(changed, 0, unknown, nullptr);

            Expect(at >= 12 || (!given && !givenUnknown), "a head that names another kind of file is refused");
            Expect(given ? end >= Container::HEAD_BYTES && end <= file.size() : end == 0, "a damaged head gives no end outside the file");
            Expect(!given || (givenUnknown && unknown == end), "the size of the file only refuses");
            Expect(!givenUnknown || unknown >= uint64_t(WordAt(changed, 12)) + uint64_t(WordAt(changed, 16)) * 24, "the end is past the table of the entries");
            Expect(TablesBytes(changed) == (givenUnknown && unknown <= UINT32_MAX ? unknown : 0), "the bytes of the tables of a damaged head are its end, or none");
            // A file that opens has its tables where the head says.
            Bytes whole = file;
            PutWord(whole, at, value);
            Expect(!container.Open(whole, nullptr) || given, "a file that opens has an end of tables");
        }
    }

    // A bit turned anywhere in the blocks: the entry is refused, or its bytes are not a right program.
    for (size_t at = tablesEnd; at < file.size(); at += 13) {
        Bytes changed = file;
        changed[at] ^= std::byte{ 0x04 };
        OpenAndReadAll(changed);
    }

    // An entry that asks for more than a program may be.
    Bytes large = file;
    PutWord(large, WordAt(file, 12) + 4, Container::MAX_PROGRAM_BYTES + 1);
    reason.clear();
    Expect(!container.Open(large, &reason) && !reason.empty(), "an entry larger than any program is refused");
}

} // namespace

Bytes ReadFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    Bytes bytes;

    if (file) {
        bytes.resize(static_cast<size_t>(file.tellg()));
        file.seekg(0);
        file.read(static_cast<char*>(static_cast<void*>(bytes.data())), static_cast<std::streamsize>(bytes.size()));
    }

    return bytes;
}

Bytes Noise(size_t count, uint64_t seed) {
    Random random{ seed };
    Bytes bytes(count);

    for (std::byte& byte : bytes) {
        byte = static_cast<std::byte>(random.Next() >> 56);
    }

    return bytes;
}

Bytes NoiseAsCode(size_t count, uint64_t seed) {
    Bytes bytes = Noise(count, seed);
    const uint32_t magic = 0xDEC04342;

    if (bytes.size() >= sizeof(magic)) {
        std::memcpy(bytes.data(), &magic, sizeof(magic));
    }

    return bytes;
}

void SignProgram(Bytes& program) {
    ProgramDigest digest;

    if (ComputeProgramDigest(program, digest)) {
        std::memcpy(program.data() + 4, digest.data(), digest.size());
    }
}

Bytes MakeProgram(uint32_t kind, std::span<const std::byte> code) {
    Bytes program;
    AddLetters(program, "DXBC");
    program.resize(20);
    AddWord(program, 1);
    AddWord(program, 0); // the size, written below
    AddWord(program, 1);
    AddWord(program, 36);
    AddLetters(program, "DXIL");
    AddWord(program, static_cast<uint32_t>(24 + code.size()));
    AddWord(program, kind << 16 | 0x60);
    AddWord(program, static_cast<uint32_t>((24 + code.size()) / 4));
    AddLetters(program, "DXIL");
    AddWord(program, 0x100);
    AddWord(program, 16);
    AddWord(program, static_cast<uint32_t>(code.size()));
    program.insert(program.end(), code.begin(), code.end());
    PutWord(program, 24, static_cast<uint32_t>(program.size()));
    SignProgram(program);
    return program;
}

Bytes MakeContainer(const std::vector<Bytes>& programs, const std::vector<uint32_t>& entries) {
    // The stream: each program once, after a short header of the entry, on a multiple of 4 bytes.
    Bytes stream;
    std::vector<uint32_t> offsets;
    std::vector<uint32_t> sizes;

    for (const Bytes& program : programs) {
        offsets.push_back(static_cast<uint32_t>(stream.size()));
        AddWord(stream, 3);
        AddWord(stream, static_cast<uint32_t>(program.size()));
        AddWord(stream, 16);
        AddWord(stream, 0);
        stream.insert(stream.end(), program.begin(), program.end());
        sizes.push_back(static_cast<uint32_t>(stream.size()) - offsets.back());
        stream.resize((stream.size() + 3) / 4 * 4);
    }

    Bytes blocks;
    std::vector<uint32_t> blockOffsets = { 0 };

    for (size_t at = 0; at < stream.size(); at += BLOCK_BYTES) {
        const size_t bytes = std::min<size_t>(BLOCK_BYTES, stream.size() - at);
        std::vector<unsigned char> deflated(compressBound(static_cast<uLong>(bytes)));
        uLongf written = static_cast<uLongf>(deflated.size());
        compress(deflated.data(), &written, static_cast<const unsigned char*>(static_cast<const void*>(stream.data() + at)), static_cast<uLong>(bytes));
        blocks.resize(blocks.size() + written);
        std::memcpy(blocks.data() + blocks.size() - written, deflated.data(), written);
        blockOffsets.push_back(static_cast<uint32_t>(blocks.size()));
    }

    const uint32_t blockCount = static_cast<uint32_t>(blockOffsets.size() - 1);
    const uint32_t entriesOffset = 40;
    const uint32_t blocksOffset = entriesOffset + static_cast<uint32_t>(entries.size()) * 24;
    const uint32_t dataOffset = blocksOffset + (blockCount + 1) * 4;

    Bytes file;
    AddLetters(file, "HSXG");
    AddWord(file, 0x0001000E);
    AddLetters(file, "06XD");
    AddWord(file, entriesOffset);
    AddWord(file, static_cast<uint32_t>(entries.size()));
    AddWord(file, blocksOffset);
    AddWord(file, blockCount);
    AddWord(file, dataOffset);
    AddWord(file, 0x00010001);
    AddWord(file, 0);

    for (const uint32_t entry : entries) {
        const bool present = entry != NO_PROGRAM;
        AddWord(file, present ? offsets[entry] : 0);
        AddWord(file, present ? sizes[entry] : 0);

        // What tells programs apart: here, the digest of the program.
        for (size_t i = 0; i < 16; i++) {
            file.push_back(present ? programs[entry][4 + i] : std::byte{ 0 });
        }
    }

    for (const uint32_t offset : blockOffsets) {
        AddWord(file, offset);
    }

    file.insert(file.end(), blocks.begin(), blocks.end());
    return file;
}

uint32_t RunMadeChecks(const Validator& validator) {
    g_failures = 0;
    CheckContainers();
    CheckTables();
    CheckPrograms();
    CheckModules(validator);
    return g_failures;
}

} // namespace ModernProgramsTest
