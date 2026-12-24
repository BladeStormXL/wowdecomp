// The checks on programs compiled here: a few lines of HLSL go through the compiler and through Translate, and what
// comes out is read back: where the records are bound, which record a read names and which bytes of it.

#include <cstdio>
#include <map>
#include <set>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const std::string& program, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: %s: %s\n", program.c_str(), what);
    }
}

template <typename Enumeration>
constexpr uint32_t W(Enumeration value) {
    return static_cast<uint32_t>(value);
}

const char* const PIXEL = R"(
Texture2D image : register(t5);
SamplerState how : register(s3);
cbuffer Constants : register(b2) { float4 tint; };
float4 main(float4 position : SV_Position, float2 uv : TEXCOORD1) : SV_Target { return image.Sample(how, uv) * tint; }
)";

const char* const VERTEX = R"(
cbuffer Constants : register(b1) { float4 scale; };
float4 main(float4 position : POSITION) : SV_Position { return position * scale; }
)";

const char* const VERTEX_WITHOUT_CONSTANTS = "float4 main(float4 position : POSITION) : SV_Position { return position; }";

const char* const NOTHING_READ = "float4 main() : SV_Target { return 1; }";

// The last register of each kind that has a place.
const char* const LAST_REGISTERS = R"(
Texture2D image : register(t63);
SamplerState how : register(s15);
cbuffer Constants : register(b15) { float4 tint; };
StructuredBuffer<float4> list : register(t198);
RWTexture2D<float4> written : register(u63);
float4 main(float4 position : SV_Position, float2 uv : TEXCOORD1) : SV_Target {
    written[uint2(position.xy)] = tint;
    return image.Sample(how, uv) + list[1];
}
)";

// A range of images may pass the last register: only its first slot comes from the record.
const char* const LONG_RANGE = R"(
Texture2D images[68] : register(t17);
SamplerState how : register(s0);
float4 main(float4 position : SV_Position, float2 uv : TEXCOORD1, nointerpolation uint which : WHICH) : SV_Target { return images[which].Sample(how, uv); }
)";

const char* const COUNTED = R"(
RWStructuredBuffer<uint> counted : register(u2);
[numthreads(1, 1, 1)] void main() { counted[counted.IncrementCounter()] = 1; }
)";

// The program marks one of its reads itself, and reaches a buffer of an array through two chains.
const char* const MARKED = R"(
Texture2D images[5] : register(t17);
SamplerState how : register(s0);
StructuredBuffer<float4> lists[4] : register(t1);
float4 main(float4 position : SV_Position, float2 uv : TEXCOORD1, nointerpolation uint which : WHICH) : SV_Target {
    return images[NonUniformResourceIndex(which)].Sample(how, uv) + images[3].Load(int3(1, 2, 0)) + lists[which][3];
}
)";

const char* const BARYCENTRICS = R"(
float4 main(float4 position : SV_Position, float3 weights : SV_Barycentrics) : SV_Target { return float4(weights, 1); }
)";

struct Refused {
    const char* name;
    const char* profile;
    const char* source;
    /// A part of the reason that must come back.
    const char* reason;
};

const Refused REFUSED[] = {
    { "an image in space 1", "ps_6_0", "Texture2D image : register(t0, space1); float4 main() : SV_Target { return image.Load(int3(0, 0, 0)); }", "image register" },
    { "an image at t64", "ps_6_0", "Texture2D image : register(t64); float4 main() : SV_Target { return image.Load(int3(0, 0, 0)); }", "image register" },
    { "a buffer at t199", "ps_6_0", "StructuredBuffer<float4> list : register(t199); float4 main() : SV_Target { return list[0]; }", "buffer register" },
    { "a buffer in space 1", "ps_6_0", "StructuredBuffer<float4> list : register(t2, space1); float4 main() : SV_Target { return list[0]; }", "buffer register" },
    { "a sampler at s16", "ps_6_0", "Texture2D image : register(t0); SamplerState how : register(s16); float4 main() : SV_Target { return image.Sample(how, float2(0, 0)); }", "sampler register" },
    { "a sampler in space 2", "ps_6_0", "Texture2D image : register(t0); SamplerState how : register(s0, space2); float4 main() : SV_Target { return image.Sample(how, float2(0, 0)); }", "sampler register" },
    { "constants at b16", "ps_6_0", "cbuffer Constants : register(b16) { float4 tint; }; float4 main() : SV_Target { return tint; }", "constant block register" },
    { "constants in space 1", "ps_6_0", "cbuffer Constants : register(b0, space1) { float4 tint; }; float4 main() : SV_Target { return tint; }", "constant block register" },
    { "a written image at u64", "ps_6_0", "RWTexture2D<float4> written : register(u64); float4 main(float4 position : SV_Position) : SV_Target { written[uint2(position.xy)] = 1; return 0; }", "written register" },
    { "a written image in space 1", "ps_6_0", "RWTexture2D<float4> written : register(u0, space1); float4 main(float4 position : SV_Position) : SV_Target { written[uint2(position.xy)] = 1; return 0; }", "written register" },
    { "a counter that would land on a register", "ps_6_0", "RWStructuredBuffer<uint> counted : register(u65); float4 main() : SV_Target { counted[counted.IncrementCounter()] = 1; return 0; }", "written register" },
    { "an image taken from the heap", "ps_6_6", "float4 main(nointerpolation uint which : WHICH) : SV_Target { Texture2D image = ResourceDescriptorHeap[which]; return image.Load(int3(0, 0, 0)); }", "heap" },
    { "an input read at the vertices", "ps_6_1", "float4 main(nointerpolation float4 colour : COLOR0) : SV_Target { return GetAttributeAtVertex(colour, 0) + GetAttributeAtVertex(colour, 1); }", "vertices" },
    { "an input read at the vertices, with the coordinates", "ps_6_1",
        "float4 main(float3 weights : SV_Barycentrics, nointerpolation float4 colour : COLOR0) : SV_Target { return GetAttributeAtVertex(colour, 0) * weights.x + GetAttributeAtVertex(colour, 1) * weights.y; }", "vertices" },
    { "the coordinates interpolated by the program", "ps_6_1", "float4 main(float3 weights : SV_Barycentrics) : SV_Target { return float4(EvaluateAttributeSnapped(weights, int2(1, 2)), 1); }", "interpolates" },
};

constexpr RecordForm FORMS[] = { RecordForm::Single, RecordForm::Numbered, RecordForm::NumberedByDraw };

const char* FormName(RecordForm form) {
    return form == RecordForm::Single ? "single" : form == RecordForm::Numbered ? "numbered" : "by draw";
}

/**
 * What a module says, as far as these checks ask: the instructions that make a type, a variable, a constant or one of
 * the few values a record number is made of, and the decorations.
 */
struct Seen {
    std::map<uint32_t, std::vector<uint32_t>> made;
    /// Of an id and a decoration: the operand of the decoration, 0 when it has none.
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> decorations;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> memberOffsets;
    std::map<uint32_t, uint32_t> timesNonUniform;
    std::vector<std::pair<uint32_t, uint32_t>> stores;
    std::vector<uint32_t> chains;
    std::vector<uint32_t> variables;
    std::set<uint32_t> capabilities;

    explicit Seen(const std::vector<uint32_t>& module) {
        for (size_t at = 5; at < module.size() && (module[at] >> 16) != 0; at += module[at] >> 16) {
            const std::vector<uint32_t> i(module.begin() + at, module.begin() + at + (module[at] >> 16));
            const auto word = [&](size_t n) { return n < i.size() ? i[n] : 0; };

            switch (static_cast<spv::Op>(i[0] & 0xFFFF)) {
                case spv::Op::OpCapability:
                    this->capabilities.insert(word(1));
                    break;
                case spv::Op::OpDecorate:
                    this->decorations[{ word(1), word(2) }] = word(3);
                    this->timesNonUniform[word(1)] += word(2) == W(spv::Decoration::NonUniform);
                    break;
                case spv::Op::OpMemberDecorate:
                    if (word(3) == W(spv::Decoration::Offset)) {
                        this->memberOffsets[{ word(1), word(2) }] = word(4);
                    }

                    break;
                case spv::Op::OpTypePointer:
                case spv::Op::OpTypeStruct:
                case spv::Op::OpTypeRuntimeArray:
                    this->made[word(1)] = i;
                    break;
                case spv::Op::OpVariable:
                    this->variables.push_back(word(2));
                    this->made[word(2)] = i;
                    break;
                case spv::Op::OpAccessChain:
                case spv::Op::OpInBoundsAccessChain:
                    this->chains.push_back(word(2));
                    this->made[word(2)] = i;
                    break;
                case spv::Op::OpConstant:
                case spv::Op::OpLoad:
                case spv::Op::OpIAdd:
                    this->made[word(2)] = i;
                    break;
                case spv::Op::OpStore:
                    this->stores.push_back({ word(1), word(2) });
                    break;
                default:
                    break;
            }
        }
    }

    /// A word of the instruction that makes an id; 0 for an id made by an operation that is not kept, or without that word.
    uint32_t Word(uint32_t id, size_t word) const {
        const auto found = this->made.find(id);
        return found != this->made.end() && word < found->second.size() ? found->second[word] : 0;
    }

    bool Is(uint32_t id, spv::Op op) const { return id != 0 && static_cast<spv::Op>(this->Word(id, 0) & 0xFFFF) == op; }

    bool IsChain(uint32_t id) const { return this->Is(id, spv::Op::OpAccessChain) || this->Is(id, spv::Op::OpInBoundsAccessChain); }

    bool Has(uint32_t id, spv::Decoration decoration) const { return this->decorations.count({ id, W(decoration) }) != 0; }

    bool Has(uint32_t id, spv::Decoration decoration, uint32_t operand) const {
        const auto found = this->decorations.find({ id, W(decoration) });
        return found != this->decorations.end() && found->second == operand;
    }

    /// The variable of a storage class, 0 for any, at a set and a binding; 0 when there is none.
    uint32_t VariableAt(uint32_t set, uint32_t binding, spv::StorageClass storage = spv::StorageClass::Max) const {
        for (const uint32_t variable : this->variables) {
            if (this->Has(variable, spv::Decoration::DescriptorSet, set) && this->Has(variable, spv::Decoration::Binding, binding)
                && (storage == spv::StorageClass::Max || this->Word(variable, 3) == W(storage))) {
                return variable;
            }
        }

        return 0;
    }

    bool IsVariable(uint32_t id, spv::StorageClass storage) const { return this->Is(id, spv::Op::OpVariable) && this->Word(id, 3) == W(storage); }

    /// The type a variable holds.
    uint32_t TypeIn(uint32_t variable) const { return this->Word(this->Word(variable, 1), 3); }

    bool IsZero(uint32_t id) const { return this->Is(id, spv::Op::OpConstant) && this->Word(id, 3) == 0; }

    /// The variable a value was loaded from; 0 for a value that was not loaded from one.
    uint32_t LoadedFrom(uint32_t id) const { return this->Is(id, spv::Op::OpLoad) && this->Is(this->Word(id, 3), spv::Op::OpVariable) ? this->Word(id, 3) : 0; }

    /// Whether a value is the 32 bits at the layout's offset in the push constants.
    bool IsPushedNumber(uint32_t id) const {
        const uint32_t chain = this->Is(id, spv::Op::OpLoad) ? this->Word(id, 3) : 0;
        const uint32_t pushed = this->Word(chain, 3);
        const auto offset = this->memberOffsets.find({ this->TypeIn(pushed), 0 });

        return this->IsChain(chain) && this->Word(chain, 0) >> 16 == 5 && this->IsZero(this->Word(chain, 4)) && this->IsVariable(pushed, spv::StorageClass::PushConstant)
            && offset != this->memberOffsets.end() && offset->second == RECORD_NUMBER_PUSH_OFFSET;
    }

    bool HasPushConstants() const {
        for (const uint32_t variable : this->variables) {
            if (this->IsVariable(variable, spv::StorageClass::PushConstant)) {
                return true;
            }
        }

        return false;
    }
};

/**
 * Checks that a vertex program by draw hands the record number on: the push constant plus the index of the draw,
 * stored at the layout's location. It does so whether it reads a record or not.
 *
 * @return the number that is handed on, 0 when none is
 */
uint32_t CheckHandedOn(const Seen& seen, const std::string& name) {
    uint32_t handedOn = 0;

    for (const auto& [pointer, value] : seen.stores) {
        if (seen.IsVariable(pointer, spv::StorageClass::Output) && seen.Has(pointer, spv::Decoration::Location, RECORD_NUMBER_LOCATION)) {
            handedOn = value;
        }
    }

    Expect(handedOn != 0, name, "a record number is stored at the layout's location");

    if (handedOn == 0) {
        return 0;
    }

    const uint32_t first = seen.Word(handedOn, 3);
    const uint32_t second = seen.Word(handedOn, 4);
    const uint32_t pushed = seen.IsPushedNumber(first) ? first : second;
    const uint32_t draw = seen.LoadedFrom(pushed == first ? second : first);

    Expect(seen.Is(handedOn, spv::Op::OpIAdd) && seen.IsPushedNumber(pushed) && seen.IsVariable(draw, spv::StorageClass::Input) && seen.Has(draw, spv::Decoration::BuiltIn, W(spv::BuiltIn::DrawIndex)), name,
        "the record number is the push constant plus the index of the draw");
    return handedOn;
}

/**
 * Checks the records of a translated program: their binding, their storage, the record each read names, and the bytes
 * of the record that are read.
 *
 * @return of each read of the records, the byte of the record it starts at
 */
std::map<uint32_t, uint32_t> CheckRecords(const Seen& seen, Stage stage, RecordForm form, const std::set<uint32_t>& expectedBytes, const std::string& name) {
    const bool vertex = stage == Stage::Vertex;
    const bool single = form == RecordForm::Single;
    const uint32_t records = seen.VariableAt(RECORDS_SET, vertex ? VERTEX_RECORDS_BINDING : RECORDS_BINDING, single ? spv::StorageClass::Uniform : spv::StorageClass::StorageBuffer);
    std::map<uint32_t, uint32_t> byteOfRead;
    std::set<uint32_t> bytes;
    // Checked here and not with the reads: a program that reads nothing hands the number on as well.
    const uint32_t handedOn = form == RecordForm::NumberedByDraw && vertex ? CheckHandedOn(seen, name) : 0;

    Expect(records != 0, name, "the records are at the binding of the stage, in the storage of the form");
    Expect(seen.VariableAt(RECORDS_SET, vertex ? RECORDS_BINDING : VERTEX_RECORDS_BINDING) == 0, name, "nothing is at the binding of the other stage's records");

    if (records == 0) {
        return byteOfRead;
    }

    uint32_t record = seen.TypeIn(records);

    if (!single) {
        const uint32_t array = seen.Word(record, 2);
        Expect(seen.Is(array, spv::Op::OpTypeRuntimeArray) && seen.Has(array, spv::Decoration::ArrayStride, RECORD_BYTES), name, "the records are an array, one every RECORD_BYTES");
        record = seen.Word(array, 2);
    }

    for (const uint32_t chain : seen.chains) {
        if (seen.Word(chain, 3) != records) {
            continue;
        }

        const uint32_t member = seen.Word(chain, single ? 4 : 6);
        const auto offset = seen.memberOffsets.find({ record, seen.Word(member, 3) });
        Expect(seen.Is(member, spv::Op::OpConstant) && offset != seen.memberOffsets.end(), name, "a read names a member of the record");

        if (offset != seen.memberOffsets.end()) {
            byteOfRead[chain] = offset->second;
            bytes.insert(offset->second);
        }

        if (single) {
            continue;
        }

        const uint32_t number = seen.Word(chain, 5);
        Expect(seen.IsZero(seen.Word(chain, 4)), name, "a read goes through the array of records");

        if (form == RecordForm::Numbered) {
            Expect(seen.IsPushedNumber(number), name, "the record number is the push constant");
        } else if (vertex) {
            Expect(number == handedOn, name, "the record number that is read is the one stored at the layout's location");
        } else {
            const uint32_t carried = seen.LoadedFrom(number);
            Expect(seen.IsVariable(carried, spv::StorageClass::Input) && seen.Has(carried, spv::Decoration::Location, RECORD_NUMBER_LOCATION) && seen.Has(carried, spv::Decoration::Flat), name,
                "the record number comes in flat at the layout's location");
        }
    }

    if (form == RecordForm::NumberedByDraw && !vertex) {
        Expect(!seen.HasPushConstants(), name, "a pixel program by draw has no push constant");
    }

    Expect(bytes == expectedBytes, name, "the bytes of the record that are read are those of the registers");
    return byteOfRead;
}

/// Whether what indexes an array of descriptors at a binding of the shared set was read from this byte of the record.
bool SlotComesFrom(const Seen& seen, const std::map<uint32_t, uint32_t>& byteOfRead, uint32_t binding, uint32_t byte) {
    const uint32_t array = seen.VariableAt(SHARED_SET, binding);
    bool found = false;

    for (const uint32_t chain : seen.chains) {
        if (array != 0 && seen.Word(chain, 3) == array) {
            const uint32_t slot = seen.Word(chain, 4);
            const auto read = byteOfRead.find(seen.Is(slot, spv::Op::OpLoad) ? seen.Word(slot, 3) : 0);

            if (read == byteOfRead.end() || read->second != byte) {
                return false;
            }

            found = true;
        }
    }

    return found;
}

struct Checks {
    const Validator& validator;
    const Compiler& compiler;

    bool Compile(const char* name, const char* profile, const char* source, Bytes& program) const {
        std::string message;

        if (!this->compiler.Compile(source, profile, program, message)) {
            g_failures++;
            printf("wrong: %s: %s\n", name, message.c_str());
            return false;
        }

        return true;
    }

    /// Translates a program that must be accepted, and validates what comes out.
    bool Translated(const std::string& name, const Bytes& program, RecordForm form, Translation& translation) const {
        std::string reason;
        std::string message;

        if (!Translate(program, { form }, translation, &reason)) {
            g_failures++;
            printf("wrong: %s: refused: %s\n", name.c_str(), reason.c_str());
            return false;
        }

        if (this->validator.Available() && !this->validator.Validate(translation.spirv, message)) {
            g_failures++;
            printf("wrong: %s: not valid: %s\n", name.c_str(), message.c_str());
        }

        return true;
    }

    void Layout() const {
        Bytes pixel;
        Bytes vertex;
        Translation translation;

        if (!this->Compile("pixel", "ps_6_0", PIXEL, pixel) || !this->Compile("vertex", "vs_6_0", VERTEX, vertex)) {
            return;
        }

        for (const RecordForm form : FORMS) {
            const std::string pixelName = std::string("pixel, ") + FormName(form);
            const std::string vertexName = std::string("vertex, ") + FormName(form);

            if (this->Translated(pixelName, pixel, form, translation)) {
                const Seen seen(translation.spirv);
                const uint32_t imageByte = (RECORD_FIRST_IMAGE_WORD + 5) * 4 + RECORD_BLOCK_ADDRESSES * 8;
                const uint32_t samplerByte = (RECORD_FIRST_SAMPLER_WORD + 3) * 4 + RECORD_BLOCK_ADDRESSES * 8;
                const auto byteOfRead = CheckRecords(seen, Stage::Pixel, form, { 2 * 8, imageByte, samplerByte }, pixelName);
                Expect(translation.stage == Stage::Pixel && translation.readsRecords, pixelName, "a pixel program that reads its record");
                Expect(SlotComesFrom(seen, byteOfRead, IMAGES_BINDING, imageByte), pixelName, "the slot of the image is read at the place of its register");
                Expect(SlotComesFrom(seen, byteOfRead, SAMPLERS_BINDING, samplerByte), pixelName, "the slot of the sampler is read at the place of its register");
            }

            if (this->Translated(vertexName, vertex, form, translation)) {
                CheckRecords(Seen(translation.spirv), Stage::Vertex, form, { 1 * 8 }, vertexName);
                Expect(translation.stage == Stage::Vertex && translation.readsRecords, vertexName, "a vertex program that reads its record");
            }
        }

        // The two stages of a draw must name different programs for the same bytes to stand for both.
        Translation asPixel;
        Bytes swapped = vertex;
        ProgramParts parts;
        std::string reason;

        if (ReadProgram(vertex, parts, &reason)) {
            // The kind of the program is in the word that starts its code part: 1 for vertex, 0 for pixel.
            const size_t kindAt = static_cast<size_t>(parts.bitcode.data() - vertex.data()) - 24 + 2;
            swapped[kindAt] = std::byte{ 0 };
            SignProgram(swapped);

            for (const RecordForm form : FORMS) {
                reason.clear();
                Expect(ReadProgram(swapped, parts, nullptr) && parts.stage == Stage::Pixel && !Translate(swapped, { form }, asPixel, &reason) && reason.find("another stage") != std::string::npos && asPixel.spirv.empty(),
                    std::string("vertex code in a program that says pixel, ") + FormName(form), "refused for its stage");
            }
        } else {
            Expect(false, "vertex", "the compiled program is read");
        }
    }

    void Places() const {
        Bytes program;
        Translation translation;

        for (const Refused& refused : REFUSED) {
            if (!this->Compile(refused.name, refused.profile, refused.source, program)) {
                continue;
            }

            for (const RecordForm form : FORMS) {
                std::string reason;
                const bool translated = Translate(program, { form }, translation, &reason);
                Expect(!translated && translation.spirv.empty() && reason.find(refused.reason) != std::string::npos, std::string(refused.name) + ", " + FormName(form),
                    translated ? "refused" : ("refused for its own reason, not: " + reason).c_str());
            }
        }

        if (this->Compile("the last registers", "ps_6_0", LAST_REGISTERS, program)) {
            for (const RecordForm form : FORMS) {
                const std::string name = std::string("the last registers, ") + FormName(form);

                if (this->Translated(name, program, form, translation)) {
                    const Seen seen(translation.spirv);
                    CheckRecords(seen, Stage::Pixel, form, { 15 * 8, RECORD_BYTES - RECORD_SAMPLERS * 4 - 4, RECORD_BYTES - 4 }, name);
                    Expect(seen.VariableAt(RECORDS_SET, BUFFERS_FIRST_BINDING + 198, spv::StorageClass::StorageBuffer) != 0, name, "a buffer is bound after the records, at its register");
                    Expect(seen.VariableAt(WRITTEN_SET, 63) != 0, name, "what is written is bound at its register");
                }
            }
        }

        if (this->Compile("a range past the last register", "ps_6_0", LONG_RANGE, program)) {
            for (const RecordForm form : FORMS) {
                const std::string name = std::string("a range past the last register, ") + FormName(form);

                if (this->Translated(name, program, form, translation)) {
                    CheckRecords(Seen(translation.spirv), Stage::Pixel, form, { (RECORD_FIRST_IMAGE_WORD + 17) * 4 + RECORD_BLOCK_ADDRESSES * 8, RECORD_FIRST_SAMPLER_WORD * 4 + RECORD_BLOCK_ADDRESSES * 8 }, name);
                }
            }
        }

        if (this->Compile("a counted buffer", "cs_6_0", COUNTED, program)) {
            for (const RecordForm form : { RecordForm::Single, RecordForm::Numbered }) {
                const std::string name = std::string("a counted buffer, ") + FormName(form);

                if (this->Translated(name, program, form, translation)) {
                    const Seen seen(translation.spirv);
                    Expect(seen.VariableAt(WRITTEN_SET, 2, spv::StorageClass::StorageBuffer) != 0 && seen.VariableAt(WRITTEN_SET, COUNTERS_FIRST_BINDING + 2) != 0, name, "the buffer and its counter are bound at their places");
                    Expect(translation.stage == Stage::Compute && !translation.readsRecords, name, "a compute program that reads no record");
                }
            }
        }

        // A vertex program that reads nothing still gives the pixel program of its draw the record number.
        if (this->Compile("vertex without constants", "vs_6_0", VERTEX_WITHOUT_CONSTANTS, program)) {
            for (const RecordForm form : FORMS) {
                const std::string name = std::string("vertex without constants, ") + FormName(form);

                if (this->Translated(name, program, form, translation)) {
                    const Seen seen(translation.spirv);
                    Expect(translation.stage == Stage::Vertex && !translation.readsRecords, name, "a vertex program that reads no record says so");
                    Expect(seen.VariableAt(RECORDS_SET, VERTEX_RECORDS_BINDING) != 0, name, "a program that reads no record still declares them");

                    if (form == RecordForm::NumberedByDraw) {
                        CheckHandedOn(seen, name);
                    } else {
                        // As with the records: what the form declares stays, read or not.
                        Expect(seen.HasPushConstants() == (form == RecordForm::Numbered), name, "the push constant is declared in the form that has one");
                    }
                }
            }
        }

        if (this->Compile("nothing read", "ps_6_0", NOTHING_READ, program)) {
            for (const RecordForm form : FORMS) {
                const std::string name = std::string("nothing read, ") + FormName(form);

                if (this->Translated(name, program, form, translation)) {
                    Expect(!translation.readsRecords, name, "a program that reads no record says so");
                    Expect(Seen(translation.spirv).VariableAt(RECORDS_SET, RECORDS_BINDING) != 0, name, "a program that reads no record still declares them");
                }
            }
        }
    }

    void Marks() const {
        Bytes program;
        Translation translation;

        if (this->Compile("marked reads", "ps_6_0", MARKED, program) && this->Translated("marked reads, by draw", program, RecordForm::NumberedByDraw, translation)) {
            const Seen seen(translation.spirv);
            uint32_t marked = 0;
            bool once = true;
            bool carried = true;

            for (const auto& [id, times] : seen.timesNonUniform) {
                marked += times != 0;
                once &= times <= 1;
            }

            for (const uint32_t chain : seen.chains) {
                carried &= !seen.Has(seen.Word(chain, 3), spv::Decoration::NonUniform) || seen.Has(chain, spv::Decoration::NonUniform);
            }

            Expect(marked >= 6, "marked reads, by draw", "the reads through arrays of descriptors are marked");
            Expect(once, "marked reads, by draw", "nothing is marked twice");
            Expect(carried, "marked reads, by draw", "a chain that goes on from a marked one is marked");
        }

        if (this->Compile("barycentric coordinates", "ps_6_1", BARYCENTRICS, program)) {
            for (const RecordForm form : FORMS) {
                const std::string name = std::string("barycentric coordinates, ") + FormName(form);

                if (this->Translated(name, program, form, translation)) {
                    const Seen seen(translation.spirv);
                    bool builtIn = false;

                    for (const uint32_t variable : seen.variables) {
                        builtIn |= seen.Has(variable, spv::Decoration::BuiltIn, W(spv::BuiltIn::BaryCoordKHR)) || seen.Has(variable, spv::Decoration::BuiltIn, W(spv::BuiltIn::BaryCoordNoPerspKHR));
                    }

                    Expect(!builtIn && !seen.capabilities.count(W(spv::Capability::FragmentBarycentricKHR)), name, "the coordinates and their capability are gone");
                }
            }
        }
    }
};

} // namespace

uint32_t RunCompiledChecks(const Validator& validator, const Compiler& compiler) {
    const Checks checks = { validator, compiler };
    g_failures = 0;
    checks.Layout();
    checks.Places();
    checks.Marks();
    return g_failures;
}

} // namespace ModernProgramsTest
