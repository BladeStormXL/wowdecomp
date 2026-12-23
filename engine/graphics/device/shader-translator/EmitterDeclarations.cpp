#include <algorithm>
#include "engine/graphics/device/shader-translator/Emitter.h"

namespace GxVk::ShaderModel {

using enum spv::Op;

namespace {
    // The meanings a dcl gives.
    constexpr uint8_t USAGE_POSITION = 0;
    constexpr uint8_t USAGE_BLENDWEIGHT = 1;
    constexpr uint8_t USAGE_BLENDINDICES = 2;
    constexpr uint8_t USAGE_NORMAL = 3;
    constexpr uint8_t USAGE_POINTSIZE = 4;
    constexpr uint8_t USAGE_TEXCOORD = 5;
    constexpr uint8_t USAGE_TANGENT = 6;
    constexpr uint8_t USAGE_BINORMAL = 7;
    constexpr uint8_t USAGE_COLOR = 10;
    constexpr uint8_t USAGE_FOG = 11;

    // A vertex input's location by its meaning, or -1 for one the interface does not carry.
    int InputLocation(uint8_t usage, uint8_t index) {
        switch (usage) {
            case USAGE_POSITION: return index == 0 ? GXVK_INPUT_POSITION : -1;
            case USAGE_BLENDWEIGHT: return index == 0 ? GXVK_INPUT_BLENDWEIGHT : -1;
            case USAGE_BLENDINDICES: return index == 0 ? GXVK_INPUT_BLENDINDICES : -1;
            case USAGE_NORMAL: return index == 0 ? GXVK_INPUT_NORMAL : -1;
            case USAGE_COLOR: return index < 2 ? GXVK_INPUT_COLOR0 + index : -1;
            case USAGE_TANGENT: return index == 0 ? GXVK_INPUT_TANGENT : -1;
            case USAGE_BINORMAL: return index == 0 ? GXVK_INPUT_BINORMAL : -1;
            case USAGE_TEXCOORD: return index < 8 ? GXVK_INPUT_TEXCOORD0 + index : -1;
            default: return -1;
        }
    }

    // A varying's location by its meaning, or -1.
    int VaryingLocation(uint8_t usage, uint8_t index) {
        switch (usage) {
            case USAGE_COLOR: return index < 2 ? GXVK_VARYING_COLOR0 + index : -1;
            case USAGE_TEXCOORD: return index < 10 ? GXVK_VARYING_TEXCOORD0 + index : -1;
            case USAGE_FOG: return index == 0 ? GXVK_VARYING_FOG : -1;
            default: return -1;
        }
    }

    std::string Describe(const char* what, uint32_t a, uint32_t b) {
        return std::string(what) + " " + std::to_string(a) + "." + std::to_string(b);
    }

    // Where the typed outputs are among the declared ones: above any o#.
    constexpr uint32_t TYPED_OUTPUT_KEY = 0x1000000;
}

bool Emitter::DeclareInput(std::map<uint32_t, Declared>& table, uint32_t number, Declared declared, const char* kind) {
    if (table.count(number)) {
        return this->Refuse("an input register declared twice (packed)");
    }

    const int location = this->m_pixel ? VaryingLocation(declared.usage, declared.usageIndex) : InputLocation(declared.usage, declared.usageIndex);

    if (location < 0) {
        return this->Refuse(Describe(kind, declared.usage, declared.usageIndex));
    }

    declared.variable = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::Input, this->m_vec4), spv::StorageClass::Input);
    this->m_w.Decorate(declared.variable, spv::Decoration::Location, { static_cast<uint32_t>(location) });

    // Direct3D 9 takes every color at the centroid, asked or not. At the centre of a pixel the triangle only touches, the
    // color would be one from outside of the triangle, often far too bright.
    if (this->m_pixel && (declared.centroid || declared.usage == USAGE_COLOR)) {
        this->m_w.Decorate(declared.variable, spv::Decoration::Centroid);
    }

    this->m_out.inputs |= 1u << location;
    this->m_interface.push_back(declared.variable);
    table[number] = declared;
    return true;
}

bool Emitter::CollectDeclarations() {
    for (const Instruction& instruction : this->m_program.instructions) {
        const Register& reg = instruction.destination.reg;

        if (instruction.opcode == OPCODE_DEF) {
            this->m_floatDefs[reg.number] = { instruction.immediate[0], instruction.immediate[1], instruction.immediate[2], instruction.immediate[3] };
        } else if (instruction.opcode == OPCODE_DEFI) {
            this->m_intDefs[reg.number] = { static_cast<int32_t>(instruction.immediate[0]), static_cast<int32_t>(instruction.immediate[1]),
                static_cast<int32_t>(instruction.immediate[2]), static_cast<int32_t>(instruction.immediate[3]) };
        } else if (instruction.opcode == OPCODE_DEFB) {
            this->m_boolDefs[reg.number] = instruction.immediate[0] != 0;
        }

        if (instruction.opcode != OPCODE_DCL) {
            continue;
        }

        const Declaration& declaration = instruction.declaration;
        Declared declared;
        declared.usage = declaration.usage;
        declared.usageIndex = declaration.usageIndex;
        declared.writeMask = instruction.destination.writeMask;
        declared.centroid = (instruction.destination.resultModifier & 4) != 0;

        if (reg.type == RegisterType::Sampler) {
            if (reg.number >= GXVK_STAGES) {
                return this->Refuse("a sampler above s15");
            }

            Sampler& sampler = this->m_samplers[reg.number];
            sampler.declared = true;

            switch (declaration.textureType) {
                case 2: sampler.dim = spv::Dim::Dim2D; break;
                case 3: sampler.dim = spv::Dim::Cube; break;
                case 4: sampler.dim = spv::Dim::Dim3D; break;
                default: return this->Refuse("a sampler of texture type " + std::to_string(declaration.textureType));
            }
        } else if (reg.type == RegisterType::Input) {
            // Before ps_3_0 a dcl of v# gives no meaning: it is a colour.
            if (this->m_pixel && this->m_program.major < 3) {
                declared.usage = USAGE_COLOR;
                declared.usageIndex = static_cast<uint8_t>(reg.number);
            }

            if (!this->DeclareInput(this->m_inputs, reg.number, declared, this->m_pixel ? "a pixel input of usage" : "a vertex input of usage")) {
                return false;
            }
        } else if (reg.type == RegisterType::Address && this->m_pixel && this->m_program.major < 3) {
            declared.usage = USAGE_TEXCOORD;
            declared.usageIndex = static_cast<uint8_t>(reg.number);

            if (!this->DeclareInput(this->m_texInputs, reg.number, declared, "a pixel texcoord input")) {
                return false;
            }
        } else if (reg.type == RegisterType::Output && !this->m_pixel) {
            if (this->m_outputs.count(reg.number)) {
                return this->Refuse("an output register declared twice (packed)");
            }

            if (declared.usage != USAGE_POSITION && declared.usage != USAGE_POINTSIZE && VaryingLocation(declared.usage, declared.usageIndex) < 0) {
                return this->Refuse(Describe("a vertex output of usage", declared.usage, declared.usageIndex));
            }

            if ((declared.usage == USAGE_POSITION || declared.usage == USAGE_POINTSIZE) && declared.usageIndex != 0) {
                return this->Refuse(Describe("a vertex output of usage", declared.usage, declared.usageIndex));
            }

            declared.variable = this->m_w.LocalVariable(this->m_ptrFunctionVec4, this->Unwritten(declared.usage, declared.usageIndex));
            this->m_outputs[reg.number] = declared;
        } else if (reg.type == RegisterType::MiscType && this->m_pixel) {
            if (reg.number > 1) {
                return this->Refuse("a pixel misc register above vFace");
            }
        } else {
            return this->Refuse("a declaration of register type " + std::to_string(static_cast<int>(reg.type)));
        }
    }

    return true;
}

bool Emitter::DeclarePixelModel1() {
    // ps_1_1 to ps_1_3: t# is both a set and a stage.
    const bool texRegisters = this->m_program.minor < 4;
    const uint32_t sets = texRegisters ? 4 : 6;

    auto color = [&](uint32_t number) {
        if (number >= 2) {
            return this->Refuse("a colour register above v1");
        }

        if (this->m_inputs.count(number)) {
            return true;
        }

        Declared declared;
        declared.usage = USAGE_COLOR;
        declared.usageIndex = static_cast<uint8_t>(number);
        return this->DeclareInput(this->m_inputs, number, declared, "a pixel input of usage");
    };

    auto texcoord = [&](uint32_t number) {
        if (number >= sets) {
            return this->Refuse("a texture register above t" + std::to_string(sets - 1));
        }

        if (this->m_texInputs.count(number)) {
            return true;
        }

        Declared declared;
        declared.usage = USAGE_TEXCOORD;
        declared.usageIndex = static_cast<uint8_t>(number);
        return this->DeclareInput(this->m_texInputs, number, declared, "a pixel texcoord input");
    };

    for (const Instruction& instruction : this->m_program.instructions) {
        const Register& destination = instruction.destination.reg;
        const bool texture = instruction.opcode == OPCODE_TEX || instruction.opcode == OPCODE_TEXCOORD || instruction.opcode == OPCODE_TEXKILL;

        // ps_1_1 to ps_1_3: the texture instructions name the set by their destination t#; ps_1_4's texkill may too.
        if ((texRegisters || instruction.opcode == OPCODE_TEXKILL) && texture && instruction.hasDestination &&
                destination.type == RegisterType::Address && !texcoord(destination.number)) {
            return false;
        }

        // tex and texld sample the stage of their destination's number.
        if (instruction.opcode == OPCODE_TEX && instruction.hasDestination) {
            if (destination.number >= sets) {
                return this->Refuse("a texture stage above " + std::to_string(sets - 1));
            }

            this->m_samplers[destination.number].declared = true;
            this->m_samplers[destination.number].dim = spv::Dim::Dim2D;
        }

        for (uint32_t i = 0; i < instruction.sourceCount; i++) {
            const Register& reg = instruction.sources[i].reg;

            if (reg.type == RegisterType::Input && !color(reg.number)) {
                return false;
            }

            if (!texRegisters && reg.type == RegisterType::Address && !texcoord(reg.number)) {
                return false;
            }
        }
    }

    return true;
}

void Emitter::PixelModel1Output() {
    const Id value = this->m_w.Op(OpLoad, this->m_vec4, { this->TempVariable(0) });
    const Id color = this->m_w.LocalVariable(this->m_ptrFunctionVec4, this->Vec4(0, 0, 0, 0));
    this->m_w.OpVoid(OpStore, { color, this->m_w.Glsl(GLSLstd450FClamp, this->m_vec4, { value, this->Vec4(0, 0, 0, 0), this->Vec4(1, 1, 1, 1) }) });
    this->m_outputs[0].variable = color;
}

Emitter::Id Emitter::TexcoordInput(uint32_t number) {
    const auto input = this->m_texInputs.find(number);

    if (input == this->m_texInputs.end()) {
        this->Refuse("a texture coordinate set not collected");
        return this->Vec4(0, 0, 0, 0);
    }

    return this->m_w.Op(OpLoad, this->m_vec4, { input->second.variable });
}

Emitter::Id Emitter::Unwritten(uint32_t usage, uint32_t usageIndex) {
    if (usage == USAGE_COLOR && usageIndex == 0) {
        return this->Vec4(1, 1, 1, 1);
    }

    const bool opaque = usage == USAGE_POSITION || (usage == USAGE_COLOR && this->m_typedOutputs);
    return this->Vec4(0, 0, 0, opaque ? 1.0f : 0.0f);
}

Emitter::Id Emitter::TypedOutput(const Register& reg) {
    Declared declared;

    if (reg.type == RegisterType::RastOut && reg.number <= 2) {
        declared.usage = reg.number == 0 ? USAGE_POSITION : reg.number == 1 ? USAGE_FOG : USAGE_POINTSIZE;
    } else if (reg.type == RegisterType::AttrOut && reg.number < 2) {
        declared.usage = USAGE_COLOR;
        declared.usageIndex = static_cast<uint8_t>(reg.number);
    } else if (reg.type == RegisterType::Output && reg.number < 8) {
        declared.usage = USAGE_TEXCOORD;
        declared.usageIndex = static_cast<uint8_t>(reg.number);
    } else {
        this->Refuse("an output of register type " + std::to_string(static_cast<int>(reg.type)) + " number " + std::to_string(reg.number));
        return 0;
    }

    Declared& output = this->m_outputs[TYPED_OUTPUT_KEY | RegisterKey(reg)];

    if (!output.variable) {
        declared.variable = this->m_w.LocalVariable(this->m_ptrFunctionVec4, this->Unwritten(declared.usage, declared.usageIndex));
        output = declared;
    }

    return output.variable;
}

void Emitter::AlphaTest(Id color) {
    // The function is a mask of the outcomes that pass (GXVK_COMPARE_*).
    const Id field = this->m_w.Op(OpAccessChain, this->m_ptrPushUint, { this->m_push, this->m_w.ConstInt(3), this->m_w.ConstInt(GXVK_FIXED_WORD_PIXEL) });
    const Id word = this->m_w.Op(OpLoad, this->m_uint, { field });
    const Id enabled = this->m_w.Op(OpINotEqual, this->m_bool, { this->m_w.Op(OpBitwiseAnd, this->m_uint, { word, this->m_w.ConstUint(GXVK_FIXED_ALPHA_TEST) }), this->m_w.ConstUint(0) });
    const Id func = this->m_w.Op(OpBitwiseAnd, this->m_uint, { this->m_w.Op(OpShiftRightLogical, this->m_uint, { word, this->m_w.ConstUint(GXVK_FIXED_ALPHA_FUNC_SHIFT) }), this->m_w.ConstUint(7) });
    const Id reference = this->m_w.Op(OpBitwiseAnd, this->m_uint, { this->m_w.Op(OpShiftRightLogical, this->m_uint, { word, this->m_w.ConstUint(GXVK_FIXED_ALPHA_REF_SHIFT) }), this->m_w.ConstUint(0xFF) });

    // The alpha is compared in 8 bits.
    const Id alpha = this->Component(this->m_w.Op(OpLoad, this->m_vec4, { color }), 3);
    const Id clamped = this->m_w.Glsl(GLSLstd450FClamp, this->m_float, { alpha, this->m_w.ConstFloat(0), this->m_w.ConstFloat(1) });
    const Id rounded = this->m_w.Glsl(GLSLstd450Round, this->m_float, { this->m_w.Op(OpFMul, this->m_float, { clamped, this->m_w.ConstFloat(255) }) });
    const Id value = this->m_w.Op(OpConvertFToU, this->m_uint, { rounded });

    const Id less = this->m_w.Op(OpULessThan, this->m_bool, { value, reference });
    const Id equal = this->m_w.Op(OpIEqual, this->m_bool, { value, reference });
    const Id outcome = this->m_w.Op(OpSelect, this->m_uint, { less, this->m_w.ConstUint(1), this->m_w.Op(OpSelect, this->m_uint, { equal, this->m_w.ConstUint(2), this->m_w.ConstUint(4) }) });
    const Id passes = this->m_w.Op(OpINotEqual, this->m_bool, { this->m_w.Op(OpBitwiseAnd, this->m_uint, { func, outcome }), this->m_w.ConstUint(0) });
    const Id fails = this->m_w.Op(OpLogicalAnd, this->m_bool, { enabled, this->m_w.Op(OpLogicalNot, this->m_bool, { passes }) });

    this->m_w.Capability(spv::Capability::DemoteToHelperInvocation);
    const Id kill = this->m_w.NewId();
    const Id merge = this->m_w.NewId();
    this->m_w.OpVoid(OpSelectionMerge, { merge, static_cast<uint32_t>(spv::SelectionControlMask::MaskNone) });
    this->m_w.OpVoid(OpBranchConditional, { fails, kill, merge });
    this->m_w.Label(kill);
    this->m_w.OpVoid(OpDemoteToHelperInvocation, {});
    this->m_w.OpVoid(OpBranch, { merge });
    this->m_w.Label(merge);
}

Emitter::Id Emitter::LimitPointSize(Id size) {
    // Direct3D 9 applies D3DRS_POINTSIZE_MIN and D3DRS_POINTSIZE_MAX to what the program writes too. Without the least
    // size, GPUs whose points may be smaller than a pixel lose the far ones.
    const Id field = this->m_w.Op(OpAccessChain, this->m_ptrPushUint, { this->m_push, this->m_w.ConstInt(3), this->m_w.ConstInt(GXVK_FIXED_WORD_POINT_LIMITS) });
    const Id word = this->m_w.Op(OpLoad, this->m_uint, { field });
    const Id sixteenth = this->m_w.ConstFloat(1.0f / 16.0f);
    const Id least = this->m_w.Op(OpConvertUToF, this->m_float, { this->m_w.Op(OpBitwiseAnd, this->m_uint, { word, this->m_w.ConstUint(0xFFFF) }) });
    const Id greatest = this->m_w.Op(OpConvertUToF, this->m_float, { this->m_w.Op(OpShiftRightLogical, this->m_uint, { word, this->m_w.ConstUint(16) }) });
    return this->m_w.Glsl(GLSLstd450FClamp, this->m_float, { size, this->m_w.Op(OpFMul, this->m_float, { least, sixteenth }), this->m_w.Op(OpFMul, this->m_float, { greatest, sixteenth }) });
}

void Emitter::ClipDistances(Id position) {
    constexpr uint32_t ALIGNED = static_cast<uint32_t>(spv::MemoryAccessMask::Aligned);
    const uint32_t count = std::min<uint32_t>(this->m_options.clipPlanes, GXVK_CLIP_PLANES);

    if (!count) {
        return;
    }

    this->m_w.Capability(spv::Capability::ClipDistance);
    const Id distances = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::Output, this->m_w.TypeArray(this->m_float, count)), spv::StorageClass::Output);
    this->m_w.Decorate(distances, spv::Decoration::BuiltIn, { static_cast<uint32_t>(spv::BuiltIn::ClipDistance) });
    this->m_interface.push_back(distances);
    const Id ptrOutFloat = this->m_w.TypePointer(spv::StorageClass::Output, this->m_float);

    for (uint32_t i = 0; i < count; i++) {
        const Id index = this->m_w.ConstInt(static_cast<int32_t>(i));
        const Id element = this->m_w.Op(OpAccessChain, this->m_ptrFileVec4, { this->RegisterFile(), this->m_w.ConstInt(1), index });
        const Id plane = this->m_w.Op(OpLoad, this->m_vec4, { element, ALIGNED, 16 });
        this->m_w.OpVoid(OpStore, { this->m_w.Op(OpAccessChain, ptrOutFloat, { distances, index }), this->m_w.Op(OpDot, this->m_float, { position, plane }) });
    }
}

bool Emitter::DeclareInterface() {
    if (!this->m_pixel) {
        // Position (y turned to Vulkan's), point size, then every varying.
        const Id ptrOutVec4 = this->m_w.TypePointer(spv::StorageClass::Output, this->m_vec4);
        Id position = 0;
        Id pointSize = 0;
        Id varyings[GXVK_VARYINGS] = {};
        bool clamped[GXVK_VARYINGS] = {};

        for (const auto& [number, declared] : this->m_outputs) {
            if (declared.usage == USAGE_POSITION) {
                position = declared.variable;
            } else if (declared.usage == USAGE_POINTSIZE) {
                pointSize = declared.variable;
            } else {
                const int32_t location = VaryingLocation(declared.usage, declared.usageIndex);
                varyings[location] = declared.variable;
                clamped[location] = declared.usage == USAGE_COLOR && (number & TYPED_OUTPUT_KEY) != 0;
            }
        }

        if (!position) {
            return this->Refuse("a vertex program without a position");
        }

        const Id positionOut = this->m_w.GlobalVariable(ptrOutVec4, spv::StorageClass::Output);
        this->m_w.Decorate(positionOut, spv::Decoration::BuiltIn, { static_cast<uint32_t>(spv::BuiltIn::Position) });
        // The passes of one model draw the same depth, whatever the driver does with each of their programs.
        this->m_w.Decorate(positionOut, spv::Decoration::Invariant);
        this->m_interface.push_back(positionOut);
        const Id value = this->m_w.Op(OpLoad, this->m_vec4, { position });
        this->ClipDistances(value);
        const Id flipped = this->m_w.Op(OpFNegate, this->m_float, { this->Component(value, 1) });
        this->m_w.OpVoid(OpStore, { positionOut, this->m_w.Op(OpCompositeInsert, this->m_vec4, { flipped, value, 1 }) });

        if (pointSize) {
            const Id pointSizeOut = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::Output, this->m_float), spv::StorageClass::Output);
            this->m_w.Decorate(pointSizeOut, spv::Decoration::BuiltIn, { static_cast<uint32_t>(spv::BuiltIn::PointSize) });
            this->m_interface.push_back(pointSizeOut);
            this->m_w.OpVoid(OpStore, { pointSizeOut, this->LimitPointSize(this->Component(this->m_w.Op(OpLoad, this->m_vec4, { pointSize }), 0)) });
        }

        for (uint32_t location = 0; location < GXVK_VARYINGS; location++) {
            const Id out = this->m_w.GlobalVariable(ptrOutVec4, spv::StorageClass::Output);
            this->m_w.Decorate(out, spv::Decoration::Location, { location });
            this->m_interface.push_back(out);
            const bool color = location == GXVK_VARYING_COLOR0 || location == GXVK_VARYING_COLOR0 + 1;
            Id written = varyings[location] ? this->m_w.Op(OpLoad, this->m_vec4, { varyings[location] })
                : this->Unwritten(color ? USAGE_COLOR : USAGE_TEXCOORD, color ? location - GXVK_VARYING_COLOR0 : 0);

            // The colors of models 1 and 2 are clamped before they are interpolated, and some programs count on it: the
            // snow writes the age of a flake as its alpha.
            if (clamped[location]) {
                written = this->m_w.Glsl(GLSLstd450FClamp, this->m_vec4, { written, this->Vec4(0, 0, 0, 0), this->Vec4(1, 1, 1, 1) });
            }

            this->m_w.OpVoid(OpStore, { out, written });
        }

        return true;
    }

    if (const auto color = this->m_outputs.find(0); color != this->m_outputs.end() && this->m_options.alphaTest) {
        this->AlphaTest(color->second.variable);
    }

    const Id ptrOutVec4 = this->m_w.TypePointer(spv::StorageClass::Output, this->m_vec4);

    for (const auto& [number, declared] : this->m_outputs) {
        const Id out = this->m_w.GlobalVariable(ptrOutVec4, spv::StorageClass::Output);
        this->m_w.Decorate(out, spv::Decoration::Location, { number });
        this->m_interface.push_back(out);
        this->m_w.OpVoid(OpStore, { out, this->m_w.Op(OpLoad, this->m_vec4, { declared.variable }) });
    }

    if (this->m_depthShadow) {
        const Id out = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::Output, this->m_float), spv::StorageClass::Output);
        this->m_w.Decorate(out, spv::Decoration::BuiltIn, { static_cast<uint32_t>(spv::BuiltIn::FragDepth) });
        this->m_interface.push_back(out);
        this->m_w.OpVoid(OpStore, { out, this->Component(this->m_w.Op(OpLoad, this->m_vec4, { this->m_depthShadow }), 0) });
    }

    return true;
}

} // namespace GxVk::ShaderModel
