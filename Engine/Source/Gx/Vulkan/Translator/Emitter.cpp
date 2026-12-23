#include "Engine/Source/Gx/Vulkan/Translator/Emitter.h"

namespace GxVk::ShaderModel {

using enum spv::Op;

Emitter::Emitter(const Bytecode& program, Translation& translation, const TranslateOptions& options) : m_program(program), m_out(translation), m_options(options), m_pixel(program.pixel), m_pixelModel1(program.pixel && program.major == 1), m_typedOutputs(!program.pixel && program.major < 3) {
}

bool Emitter::Refuse(const std::string& why) {
    if (this->m_error.empty()) {
        this->m_error = why;
    }

    return false;
}

bool Emitter::Run(std::string* error) {
    this->m_out = Translation();
    this->m_out.pixel = this->m_pixel;
    this->DeclareTypes();
    this->BeginMain();
    bool ok = this->CollectDeclarations() && (!this->m_pixelModel1 || this->DeclarePixelModel1());

    const std::vector<Instruction>& instructions = this->m_program.instructions;

    for (size_t i = 0; ok && i < instructions.size(); i++) {
        // ps_1_x co-issue: the second of a pair reads the registers as they were before the first.
        if (this->m_pixelModel1 && i + 1 < instructions.size() && instructions[i + 1].coissue) {
            this->SnapshotForPair(instructions[i], instructions[i + 1]);
        }

        this->m_useSnapshot = this->m_pixelModel1 && instructions[i].coissue;
        ok = this->EmitInstruction(instructions[i]) && this->m_error.empty();

        if (this->m_useSnapshot) {
            this->m_useSnapshot = false;
            this->m_snapshot.clear();
        }

        if (!ok) {
            this->m_error = "instruction " + std::to_string(i) + " (" + OpcodeName(instructions[i].opcode) + "): " + this->m_error;
        }
    }

    if (ok && !this->m_constructs.empty()) {
        ok = this->Refuse("an if or a loop is not closed");
    }

    if (ok && this->m_pixelModel1) {
        this->PixelModel1Output();
    }

    if (ok) {
        ok = this->DeclareInterface();
    }

    if (ok) {
        this->EndMain();
        this->m_out.spirv = this->m_w.Finish();
        return true;
    }

    if (error) {
        *error = this->m_error;
    }

    this->m_out.spirv.clear();
    return false;
}

void Emitter::DeclareTypes() {
    this->m_w.Capability(spv::Capability::Shader);
    this->m_w.Capability(spv::Capability::PhysicalStorageBufferAddresses);
    this->m_w.MemoryModel(spv::AddressingModel::PhysicalStorageBuffer64, spv::MemoryModel::GLSL450);

    this->m_void = this->m_w.TypeVoid();
    this->m_bool = this->m_w.TypeBool();
    this->m_float = this->m_w.TypeFloat();
    this->m_int = this->m_w.TypeInt(true);
    this->m_uint = this->m_w.TypeInt(false);
    this->m_vec2 = this->m_w.TypeVector(this->m_float, 2);
    this->m_vec3 = this->m_w.TypeVector(this->m_float, 3);
    this->m_vec4 = this->m_w.TypeVector(this->m_float, 4);
    this->m_ivec4 = this->m_w.TypeVector(this->m_int, 4);
    this->m_bvec4 = this->m_w.TypeVector(this->m_bool, 4);
    this->m_ptrFunctionVec4 = this->m_w.TypePointer(spv::StorageClass::Function, this->m_vec4);
    this->m_ptrFunctionInt = this->m_w.TypePointer(spv::StorageClass::Function, this->m_int);
    this->m_ptrFunctionIVec4 = this->m_w.TypePointer(spv::StorageClass::Function, this->m_ivec4);

    // The register file (Interface.h).
    const Id floats = this->m_w.TypeArray(this->m_vec4, GXVK_FLOAT_REGISTERS);
    const Id ints = this->m_w.TypeArray(this->m_ivec4, 16);
    const Id bools = this->m_w.TypeArray(this->m_uint, 16);
    this->m_w.Decorate(floats, spv::Decoration::ArrayStride, { 16 });
    this->m_w.Decorate(ints, spv::Decoration::ArrayStride, { 16 });
    this->m_w.Decorate(bools, spv::Decoration::ArrayStride, { 4 });
    const Id planes = this->m_w.TypeArray(this->m_vec4, GXVK_CLIP_PLANES);
    this->m_w.Decorate(planes, spv::Decoration::ArrayStride, { 16 });
    const Id file = this->m_w.TypeStruct({ floats, ints, bools, planes });
    this->m_w.Decorate(file, spv::Decoration::Block);
    this->m_w.MemberDecorate(file, 0, spv::Decoration::Offset, { 0 });
    this->m_w.MemberDecorate(file, 1, spv::Decoration::Offset, { GXVK_INT_OFFSET });
    this->m_w.MemberDecorate(file, 2, spv::Decoration::Offset, { GXVK_BOOL_OFFSET });
    this->m_w.MemberDecorate(file, 3, spv::Decoration::Offset, { GXVK_REGISTER_BYTES });
    this->m_w.Name(file, "Registers");
    this->m_pushRegisterType = this->m_w.TypePointer(spv::StorageClass::PhysicalStorageBuffer, file);
    this->m_ptrFileVec4 = this->m_w.TypePointer(spv::StorageClass::PhysicalStorageBuffer, this->m_vec4);
    this->m_ptrFileIVec4 = this->m_w.TypePointer(spv::StorageClass::PhysicalStorageBuffer, this->m_ivec4);
    this->m_ptrFileUint = this->m_w.TypePointer(spv::StorageClass::PhysicalStorageBuffer, this->m_uint);

    // The push constants (Push).
    const Id stages = this->m_w.TypeArray(this->m_uint, GXVK_STAGES);
    this->m_w.Decorate(stages, spv::Decoration::ArrayStride, { 4 });
    const Id key = this->m_w.TypeArray(this->m_uint, GXVK_FIXED_WORDS);
    this->m_w.Decorate(key, spv::Decoration::ArrayStride, { 4 });
    const Id push = this->m_w.TypeStruct({ this->m_pushRegisterType, this->m_pushRegisterType, stages, key });
    this->m_w.Decorate(push, spv::Decoration::Block);
    this->m_w.MemberDecorate(push, 0, spv::Decoration::Offset, { 0 });
    this->m_w.MemberDecorate(push, 1, spv::Decoration::Offset, { 8 });
    this->m_w.MemberDecorate(push, 2, spv::Decoration::Offset, { 16 });
    this->m_w.MemberDecorate(push, 3, spv::Decoration::Offset, { 16 + 4 * GXVK_STAGES });
    this->m_w.Name(push, "Push");
    this->m_push = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::PushConstant, push), spv::StorageClass::PushConstant);
    this->m_ptrPushPointer = this->m_w.TypePointer(spv::StorageClass::PushConstant, this->m_pushRegisterType);
    this->m_ptrPushUint = this->m_w.TypePointer(spv::StorageClass::PushConstant, this->m_uint);
    this->m_interface.push_back(this->m_push);
}

void Emitter::BeginMain() {
    this->m_main = this->m_w.BeginFunction(this->m_void, this->m_w.TypeFunction(this->m_void));
    this->m_w.Name(this->m_main, "main");

    // The file's address is loaded once, in the first block, so that it dominates every read.
    const Id field = this->m_w.Op(OpAccessChain, this->m_ptrPushPointer, { this->m_push, this->m_w.ConstInt(this->m_pixel ? 1 : 0) });
    this->m_registerFile = this->m_w.Op(OpLoad, this->m_pushRegisterType, { field });
}

void Emitter::EndMain() {
    this->m_w.OpVoid(OpReturn, {});
    this->m_w.EndFunction();
    this->m_w.EntryPoint(this->m_pixel ? spv::ExecutionModel::Fragment : spv::ExecutionModel::Vertex, this->m_main, "main", this->m_interface);

    if (this->m_pixel) {
        this->m_w.ExecutionMode(this->m_main, spv::ExecutionMode::OriginUpperLeft);

        if (this->m_depthShadow) {
            this->m_w.ExecutionMode(this->m_main, spv::ExecutionMode::DepthReplacing);
        }
    }
}

bool Emitter::EmitInstruction(const Instruction& instruction) {
    switch (instruction.opcode) {
        case OPCODE_NOP:
        case OPCODE_DCL:
        case OPCODE_DEF:
        case OPCODE_DEFI:
        case OPCODE_DEFB:
            return true;
        default:
            break;
    }

    // The registers carry over.
    if (instruction.opcode == OPCODE_PHASE) {
        return this->m_pixelModel1 ? true : this->Refuse("a phase marker outside ps_1_4");
    }

    if (instruction.predicated) {
        return this->Refuse("a predicated instruction");
    }

    if (instruction.coissue && !this->m_pixelModel1) {
        return this->Refuse("a co-issued instruction");
    }

    bool handled = false;
    bool ok = this->EmitArithmetic(instruction, handled);

    if (!handled) {
        ok = this->EmitFlow(instruction, handled);
    }

    if (!handled) {
        ok = this->EmitTexture(instruction, handled);
    }

    return handled ? ok : this->Refuse("an opcode the translator does not write");
}

Emitter::Id Emitter::Splat(Id scalar) {
    return this->m_w.Op(OpCompositeConstruct, this->m_vec4, { scalar, scalar, scalar, scalar });
}

Emitter::Id Emitter::Component(Id vector, uint32_t component) {
    return this->m_w.Op(OpCompositeExtract, this->m_float, { vector, component });
}

Emitter::Id Emitter::Vec4(float x, float y, float z, float w) {
    const Id parts[] = { this->m_w.ConstFloat(x), this->m_w.ConstFloat(y), this->m_w.ConstFloat(z), this->m_w.ConstFloat(w) };
    return this->m_w.ConstComposite(this->m_vec4, parts);
}

} // namespace GxVk::ShaderModel
