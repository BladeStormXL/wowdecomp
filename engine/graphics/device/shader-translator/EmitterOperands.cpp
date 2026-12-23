#include "engine/graphics/device/shader-translator/Emitter.h"

namespace GxVk::ShaderModel {

using enum spv::Op;

namespace {
    enum SourceModifier : uint8_t {
        MODIFIER_NONE = 0, MODIFIER_NEGATE, MODIFIER_BIAS, MODIFIER_BIASNEGATE, MODIFIER_SIGN, MODIFIER_SIGNNEGATE, MODIFIER_COMPLEMENT, MODIFIER_X2, MODIFIER_X2NEGATE,
        MODIFIER_DIVIDEZ, MODIFIER_DIVIDEW, MODIFIER_ABS, MODIFIER_ABSNEGATE, MODIFIER_NOT,
    };
}

Emitter::Id Emitter::LoadRegister(const Register& reg, const Source* relative, uint32_t offset) {
    if (relative && reg.type != RegisterType::Const) {
        this->Refuse("a relative address on a register other than c#");
        return this->Vec4(0, 0, 0, 0);
    }

    if (this->m_useSnapshot && offset == 0) {
        const auto before = this->m_snapshot.find(RegisterKey(reg));

        if (before != this->m_snapshot.end()) {
            return before->second;
        }
    }

    switch (reg.type) {
        case RegisterType::Temp:
            return this->m_w.Op(OpLoad, this->m_vec4, { this->TempVariable(reg.number + offset) });

        case RegisterType::Const: {
            const Id value = this->FloatRegister(reg.number + offset, relative);

            // ps_1_x: constants range from -1 to +1.
            return this->m_pixelModel1 ? this->m_w.Glsl(GLSLstd450FClamp, this->m_vec4, { value, this->Vec4(-1, -1, -1, -1), this->Vec4(1, 1, 1, 1) }) : value;
        }

        case RegisterType::Input: {
            const auto input = this->m_inputs.find(reg.number + offset);

            if (input == this->m_inputs.end()) {
                this->Refuse("an input read without a declaration");
                return this->Vec4(0, 0, 0, 0);
            }

            const Id value = this->m_w.Op(OpLoad, this->m_vec4, { input->second.variable });

            // ps_1_x: colour registers range from 0 to 1.
            return this->m_pixelModel1 ? this->m_w.Glsl(GLSLstd450FClamp, this->m_vec4, { value, this->Vec4(0, 0, 0, 0), this->Vec4(1, 1, 1, 1) }) : value;
        }

        case RegisterType::Address: {
            if (!this->m_pixel || this->m_program.major >= 3) {
                break;
            }

            // ps_1_1 to ps_1_3: t# is a register the texture instructions write.
            if (this->m_pixelModel1 && this->m_program.minor < 4) {
                return this->m_w.Op(OpLoad, this->m_vec4, { this->TexRegister(reg.number + offset) });
            }

            const auto input = this->m_texInputs.find(reg.number + offset);

            if (input == this->m_texInputs.end()) {
                this->Refuse("a pixel texcoord read without a declaration");
                return this->Vec4(0, 0, 0, 0);
            }

            return this->m_w.Op(OpLoad, this->m_vec4, { input->second.variable });
        }

        case RegisterType::MiscType: {
            if (!this->m_pixel || reg.number > 1) {
                break;
            }

            if (reg.number == 0) {
                // vPos: the pixel's position, its centre on whole numbers.
                if (!this->m_fragCoord) {
                    this->m_fragCoord = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::Input, this->m_vec4), spv::StorageClass::Input);
                    this->m_w.Decorate(this->m_fragCoord, spv::Decoration::BuiltIn, { static_cast<uint32_t>(spv::BuiltIn::FragCoord) });
                    this->m_interface.push_back(this->m_fragCoord);
                }

                const Id coord = this->m_w.Op(OpLoad, this->m_vec4, { this->m_fragCoord });
                const Id x = this->m_w.Op(OpFSub, this->m_float, { this->Component(coord, 0), this->m_w.ConstFloat(0.5f) });
                const Id y = this->m_w.Op(OpFSub, this->m_float, { this->Component(coord, 1), this->m_w.ConstFloat(0.5f) });
                return this->m_w.Op(OpCompositeConstruct, this->m_vec4, { x, y, this->m_w.ConstFloat(0), this->m_w.ConstFloat(1) });
            }

            // vFace: positive for a front face, negative for a back face.
            if (!this->m_frontFacing) {
                this->m_frontFacing = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::Input, this->m_bool), spv::StorageClass::Input);
                this->m_w.Decorate(this->m_frontFacing, spv::Decoration::BuiltIn, { static_cast<uint32_t>(spv::BuiltIn::FrontFacing) });
                this->m_interface.push_back(this->m_frontFacing);
            }

            const Id front = this->m_w.Op(OpLoad, this->m_bool, { this->m_frontFacing });
            return this->Splat(this->m_w.Op(OpSelect, this->m_float, { front, this->m_w.ConstFloat(1), this->m_w.ConstFloat(-1) }));
        }

        default:
            break;
    }

    this->Refuse("a source of register type " + std::to_string(static_cast<int>(reg.type)));
    return this->Vec4(0, 0, 0, 0);
}

Emitter::Id Emitter::Read(const Source& source, uint32_t offset) {
    Id value = this->LoadRegister(source.reg, source.relative ? &source : nullptr, offset);

    if (source.swizzle != 0xE4) {
        value = this->m_w.Op(OpVectorShuffle, this->m_vec4, { value, value, source.swizzle & 3u, (source.swizzle >> 2) & 3u,
            (source.swizzle >> 4) & 3u, (source.swizzle >> 6) & 3u });
    }

    const Id one = this->Vec4(1, 1, 1, 1);

    switch (source.modifier) {
        case MODIFIER_NONE:
            return value;
        case MODIFIER_NEGATE:
            return this->m_w.Op(OpFNegate, this->m_vec4, { value });
        case MODIFIER_BIAS:
        case MODIFIER_BIASNEGATE: {
            const Id biased = this->m_w.Op(OpFSub, this->m_vec4, { value, this->Vec4(0.5f, 0.5f, 0.5f, 0.5f) });
            return source.modifier == MODIFIER_BIAS ? biased : this->m_w.Op(OpFNegate, this->m_vec4, { biased });
        }
        case MODIFIER_SIGN:
        case MODIFIER_SIGNNEGATE: {
            const Id doubled = this->m_w.Op(OpVectorTimesScalar, this->m_vec4, { value, this->m_w.ConstFloat(2) });
            const Id signedValue = this->m_w.Op(OpFSub, this->m_vec4, { doubled, one });
            return source.modifier == MODIFIER_SIGN ? signedValue : this->m_w.Op(OpFNegate, this->m_vec4, { signedValue });
        }
        case MODIFIER_COMPLEMENT:
            return this->m_w.Op(OpFSub, this->m_vec4, { one, value });
        case MODIFIER_X2:
        case MODIFIER_X2NEGATE: {
            const Id doubled = this->m_w.Op(OpVectorTimesScalar, this->m_vec4, { value, this->m_w.ConstFloat(2) });
            return source.modifier == MODIFIER_X2 ? doubled : this->m_w.Op(OpFNegate, this->m_vec4, { doubled });
        }
        case MODIFIER_ABS:
            return this->m_w.Glsl(GLSLstd450FAbs, this->m_vec4, { value });
        case MODIFIER_ABSNEGATE:
            return this->m_w.Op(OpFNegate, this->m_vec4, { this->m_w.Glsl(GLSLstd450FAbs, this->m_vec4, { value }) });
        default:
            this->Refuse("source modifier " + std::to_string(source.modifier));
            return value;
    }
}

Emitter::Id Emitter::ReadScalar(const Source& source) {
    return this->Component(this->Read(source), 0);
}

Emitter::Id Emitter::DestinationVariable(const Register& reg) {
    if (this->m_typedOutputs && (reg.type == RegisterType::RastOut || reg.type == RegisterType::AttrOut || reg.type == RegisterType::Output)) {
        return this->TypedOutput(reg);
    }

    switch (reg.type) {
        case RegisterType::Temp:
            return this->TempVariable(reg.number);

        case RegisterType::Address:
            if (this->m_pixelModel1 && this->m_program.minor < 4) {
                return this->TexRegister(reg.number);
            }

            break;

        case RegisterType::Output: {
            const auto output = this->m_outputs.find(reg.number);

            if (this->m_pixel || output == this->m_outputs.end()) {
                this->Refuse("an output written without a declaration");
                return 0;
            }

            return output->second.variable;
        }

        case RegisterType::ColorOut: {
            if (!this->m_pixel || reg.number > 3) {
                break;
            }

            Declared& target = this->m_outputs[reg.number];

            if (!target.variable) {
                target.variable = this->m_w.LocalVariable(this->m_ptrFunctionVec4, this->Vec4(0, 0, 0, 0));
            }

            return target.variable;
        }

        case RegisterType::DepthOut: {
            if (!this->m_pixel) {
                break;
            }

            if (!this->m_depthShadow) {
                this->m_depthShadow = this->m_w.LocalVariable(this->m_ptrFunctionVec4, this->Vec4(0, 0, 0, 0));
            }

            return this->m_depthShadow;
        }

        default:
            break;
    }

    this->Refuse("a destination of register type " + std::to_string(static_cast<int>(reg.type)));
    return 0;
}

bool Emitter::Write(const Destination& destination, Id value) {
    if (destination.relative) {
        return this->Refuse("a destination with a relative address");
    }

    if (destination.shift) {
        const float scale = destination.shift > 0 ? static_cast<float>(1 << destination.shift) : 1.0f / static_cast<float>(1 << -destination.shift);
        value = this->m_w.Op(OpVectorTimesScalar, this->m_vec4, { value, this->m_w.ConstFloat(scale) });
    }

    if (destination.resultModifier & 1) {
        value = this->m_w.Glsl(GLSLstd450FClamp, this->m_vec4, { value, this->Vec4(0, 0, 0, 0), this->Vec4(1, 1, 1, 1) });
    }

    const Id variable = this->DestinationVariable(destination.reg);

    if (!variable) {
        return false;
    }

    uint32_t mask = destination.writeMask;

    // oFog and oPts are scalars: their x.
    if (this->m_typedOutputs && destination.reg.type == RegisterType::RastOut && destination.reg.number != 0) {
        mask = 1;
    }

    if (mask != 0xF) {
        // The components outside the mask keep their value: 0-3 pick the old one, 4-7 the new.
        const Id old = this->m_w.Op(OpLoad, this->m_vec4, { variable });
        value = this->m_w.Op(OpVectorShuffle, this->m_vec4, { old, value, (mask & 1) ? 4u : 0u, (mask & 2) ? 5u : 1u, (mask & 4) ? 6u : 2u, (mask & 8) ? 7u : 3u });
    }

    this->m_w.OpVoid(OpStore, { variable, value });
    return this->m_error.empty();
}

} // namespace GxVk::ShaderModel
