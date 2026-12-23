#include "engine/graphics/device/shader-translator/Emitter.h"

namespace GxVk::ShaderModel {

using enum spv::Op;

namespace {
    // How a texture is read.
    enum SampleKind : uint32_t {
        SAMPLE_IMPLICIT = 0,  ///< texld
        SAMPLE_PROJECTED = 1, ///< texldp: the coordinate over its w
        SAMPLE_BIAS = 2,      ///< texldb: w is a level of detail bias
        SAMPLE_LOD = 3,       ///< texldl: w is the level of detail
        SAMPLE_GRAD = 4,      ///< texldd: two more sources, the derivatives
    };

    uint32_t DimIndex(spv::Dim dim) {
        return dim == spv::Dim::Cube ? 1 : dim == spv::Dim::Dim3D ? 2 : 0;
    }

    // The modifiers of ps_1_4's texld and texcrd sources.
    constexpr uint8_t MODIFIER_NONE = 0;
    constexpr uint8_t MODIFIER_DIVIDEZ = 9;
    constexpr uint8_t MODIFIER_DIVIDEW = 10;

    // GXVK_STAGE_COMPARE in the sampler's half of a stage's word.
    constexpr uint32_t SAMPLER_COMPARE = GXVK_STAGE_COMPARE >> GXVK_STAGE_SAMPLER_SHIFT;
}

bool Emitter::EmitPixelModel1Texture(const Instruction& instruction) {
    const Destination& d = instruction.destination;
    const uint32_t number = d.reg.number;
    const bool sample = instruction.opcode == OPCODE_TEX;

    if (this->m_program.minor < 4) {
        // tex tN: stage N at set N; texcoord tN: set N's (x, y, z) clamped to 0..1, w 1.
        if (d.reg.type != RegisterType::Address || number >= 4 || instruction.sourceCount != 0) {
            return this->Refuse("a ps_1_x texture instruction that does not name t0-t3");
        }

        const Id coordinate = this->TexcoordInput(number);

        if (sample) {
            return this->Write(d, this->Sample(number, coordinate, SAMPLE_IMPLICIT, 0, 0));
        }

        const Id clamped = this->m_w.Glsl(GLSLstd450FClamp, this->m_vec4, { coordinate, this->Vec4(0, 0, 0, 0), this->Vec4(1, 1, 1, 1) });
        return this->Write(d, this->m_w.Op(OpCompositeInsert, this->m_vec4, { this->m_w.ConstFloat(1), clamped, 3 }));
    }

    // texld rN, src: stage N at src (t# or r#); texcrd rN, src: src as data.
    if (d.reg.type != RegisterType::Temp || number >= 6 || instruction.sourceCount != 1) {
        return this->Refuse("a ps_1_4 texld or texcrd that does not write r0-r5 from one source");
    }

    Source source = instruction.sources[0];
    const uint8_t modifier = source.modifier;

    if (modifier != MODIFIER_NONE && modifier != MODIFIER_DIVIDEZ && modifier != MODIFIER_DIVIDEW) {
        return this->Refuse("a texld or texcrd source modifier " + std::to_string(modifier));
    }

    source.modifier = MODIFIER_NONE;
    Id coordinate = this->Read(source);

    if (modifier != MODIFIER_NONE) {
        // x and y over z (_dz) or w (_dw) of the swizzled source; z and w are kept.
        const Id divisor = this->Component(coordinate, modifier == MODIFIER_DIVIDEZ ? 2 : 3);
        const Id inverse = this->m_w.Op(OpFDiv, this->m_float, { this->m_w.ConstFloat(1), divisor });
        const Id x = this->m_w.Op(OpFMul, this->m_float, { this->Component(coordinate, 0), inverse });
        const Id y = this->m_w.Op(OpFMul, this->m_float, { this->Component(coordinate, 1), inverse });
        coordinate = this->m_w.Op(OpCompositeConstruct, this->m_vec4, { x, y, this->Component(coordinate, 2), this->Component(coordinate, 3) });
    }

    return this->Write(d, sample ? this->Sample(number, coordinate, SAMPLE_IMPLICIT, 0, 0) : coordinate);
}

Emitter::Id Emitter::Sample(uint32_t stage, Id coordinate, uint32_t kind, Id extraA, Id extraB) {
    const spv::Dim dim = this->m_samplers[stage].dim;
    const uint32_t which = DimIndex(dim);
    this->m_out.samplers |= 1u << stage;
    this->m_out.cubeSamplers |= dim == spv::Dim::Cube ? 1u << stage : 0;
    this->m_out.volumeSamplers |= dim == spv::Dim::Dim3D ? 1u << stage : 0;

    // The bindless arrays, declared on first use: set 0, binding 0 the images, binding 1 the samplers.
    if (!this->m_images[which]) {
        this->m_w.Capability(spv::Capability::RuntimeDescriptorArray);
        this->m_imageTypes[which] = this->m_w.TypeImage(dim);
        const Id array = this->m_w.TypeRuntimeArray(this->m_imageTypes[which]);
        this->m_images[which] = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::UniformConstant, array), spv::StorageClass::UniformConstant);
        this->m_w.Decorate(this->m_images[which], spv::Decoration::DescriptorSet, { 0 });
        this->m_w.Decorate(this->m_images[which], spv::Decoration::Binding, { 0 });
        this->m_interface.push_back(this->m_images[which]);
    }

    if (!this->m_samplerArray) {
        const Id array = this->m_w.TypeRuntimeArray(this->m_w.TypeSampler());
        this->m_samplerArray = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::UniformConstant, array), spv::StorageClass::UniformConstant);
        this->m_w.Decorate(this->m_samplerArray, spv::Decoration::DescriptorSet, { 0 });
        this->m_w.Decorate(this->m_samplerArray, spv::Decoration::Binding, { 1 });
        this->m_interface.push_back(this->m_samplerArray);
    }

    const Id wordPointer = this->m_w.Op(OpAccessChain, this->m_ptrPushUint, { this->m_push, this->m_w.ConstInt(2), this->m_w.ConstInt(static_cast<int32_t>(stage)) });
    const Id word = this->m_w.Op(OpLoad, this->m_uint, { wordPointer });
    const Id imageSlot = this->m_w.Op(OpBitwiseAnd, this->m_uint, { word, this->m_w.ConstUint(0xFFFF) });
    const Id samplerField = this->m_w.Op(OpShiftRightLogical, this->m_uint, { word, this->m_w.ConstUint(GXVK_STAGE_SAMPLER_SHIFT) });
    const Id samplerSlot = this->m_w.Op(OpBitwiseAnd, this->m_uint, { samplerField, this->m_w.ConstUint(SAMPLER_COMPARE - 1) });
    const Id samplerPointer = this->m_w.Op(OpAccessChain, this->m_w.TypePointer(spv::StorageClass::UniformConstant, this->m_w.TypeSampler()), { this->m_samplerArray, samplerSlot });

    const uint32_t components = dim == spv::Dim::Dim2D ? 2 : 3;

    auto narrow = [&](Id value) {
        return components == 2 ? this->m_w.Op(OpVectorShuffle, this->m_vec2, { value, value, 0, 1 }) : this->m_w.Op(OpVectorShuffle, this->m_vec3, { value, value, 0, 1, 2 });
    };

    if (kind == SAMPLE_PROJECTED) {
        const Id w = this->Component(coordinate, 3);
        coordinate = this->m_w.Op(OpVectorTimesScalar, this->m_vec4, { coordinate, this->m_w.Op(OpFDiv, this->m_float, { this->m_w.ConstFloat(1), w }) });
    }

    const Id at = narrow(coordinate);

    // The read of a color texture: the stage's image as the declared dimension, its sampler.
    auto colorRead = [&]() {
        const Id imagePointer = this->m_w.Op(OpAccessChain, this->m_w.TypePointer(spv::StorageClass::UniformConstant, this->m_imageTypes[which]), { this->m_images[which], imageSlot });
        const Id image = this->m_w.Op(OpLoad, this->m_imageTypes[which], { imagePointer });
        const Id sampler = this->m_w.Op(OpLoad, this->m_w.TypeSampler(), { samplerPointer });
        const Id sampled = this->m_w.Op(OpSampledImage, this->m_w.TypeSampledImage(this->m_imageTypes[which]), { image, sampler });
        switch (kind) {
            case SAMPLE_BIAS:
                return this->m_w.Op(OpImageSampleImplicitLod, this->m_vec4, { sampled, at, static_cast<uint32_t>(spv::ImageOperandsMask::Bias), this->Component(coordinate, 3) });
            case SAMPLE_LOD:
                return this->m_w.Op(OpImageSampleExplicitLod, this->m_vec4, { sampled, at, static_cast<uint32_t>(spv::ImageOperandsMask::Lod), this->Component(coordinate, 3) });
            case SAMPLE_GRAD:
                return this->m_w.Op(OpImageSampleExplicitLod, this->m_vec4, { sampled, at, static_cast<uint32_t>(spv::ImageOperandsMask::Grad), narrow(extraA), narrow(extraB) });
            default:
                return this->m_w.Op(OpImageSampleImplicitLod, this->m_vec4, { sampled, at });
        }
    };

    if (dim != spv::Dim::Dim2D) {
        return colorRead();
    }

    // A 2D stage may hold a depth texture (GXVK_STAGE_COMPARE, the same for the whole draw). It is read as the shadow maps are:
    // the coordinate's z, over its w when projected, is compared with the stored depth, filtered over 2x2 texels.
    if (!this->m_depthImages) {
        this->m_depthImageType = this->m_w.TypeDepthImage(spv::Dim::Dim2D);
        const Id array = this->m_w.TypeRuntimeArray(this->m_depthImageType);
        this->m_depthImages = this->m_w.GlobalVariable(this->m_w.TypePointer(spv::StorageClass::UniformConstant, array), spv::StorageClass::UniformConstant);
        this->m_w.Decorate(this->m_depthImages, spv::Decoration::DescriptorSet, { 0 });
        this->m_w.Decorate(this->m_depthImages, spv::Decoration::Binding, { 0 });
        this->m_interface.push_back(this->m_depthImages);
    }
    const Id compareBit = this->m_w.Op(OpBitwiseAnd, this->m_uint, { samplerField, this->m_w.ConstUint(SAMPLER_COMPARE) });
    const Id compare = this->m_w.Op(OpINotEqual, this->m_bool, { compareBit, this->m_w.ConstUint(0) });
    const Id compareLabel = this->m_w.NewId();
    const Id colorLabel = this->m_w.NewId();
    const Id merge = this->m_w.NewId();
    this->m_w.OpVoid(OpSelectionMerge, { merge, static_cast<uint32_t>(spv::SelectionControlMask::MaskNone) });
    this->m_w.OpVoid(OpBranchConditional, { compare, compareLabel, colorLabel });

    this->m_w.Label(compareLabel);
    Id compared = 0;
    {
        const Id imagePointer = this->m_w.Op(OpAccessChain, this->m_w.TypePointer(spv::StorageClass::UniformConstant, this->m_depthImageType), { this->m_depthImages, imageSlot });
        const Id image = this->m_w.Op(OpLoad, this->m_depthImageType, { imagePointer });
        const Id sampler = this->m_w.Op(OpLoad, this->m_w.TypeSampler(), { samplerPointer });
        const Id sampled = this->m_w.Op(OpSampledImage, this->m_w.TypeSampledImage(this->m_depthImageType), { image, sampler });
        const Id reference = this->Component(coordinate, 2);
        Id value = 0;
        switch (kind) {
            case SAMPLE_BIAS:
                value = this->m_w.Op(OpImageSampleDrefImplicitLod, this->m_float, { sampled, at, reference, static_cast<uint32_t>(spv::ImageOperandsMask::Bias), this->Component(coordinate, 3) });
                break;
            case SAMPLE_LOD:
                value = this->m_w.Op(OpImageSampleDrefExplicitLod, this->m_float, { sampled, at, reference, static_cast<uint32_t>(spv::ImageOperandsMask::Lod), this->Component(coordinate, 3) });
                break;
            case SAMPLE_GRAD:
                value = this->m_w.Op(OpImageSampleDrefExplicitLod, this->m_float, { sampled, at, reference, static_cast<uint32_t>(spv::ImageOperandsMask::Grad), narrow(extraA), narrow(extraB) });
                break;
            default:
                value = this->m_w.Op(OpImageSampleDrefImplicitLod, this->m_float, { sampled, at, reference });
                break;
        }
        compared = this->m_w.Op(OpCompositeConstruct, this->m_vec4, { value, value, value, value });
    }
    this->m_w.OpVoid(OpBranch, { merge });

    this->m_w.Label(colorLabel);
    const Id color = colorRead();
    this->m_w.OpVoid(OpBranch, { merge });

    this->m_w.Label(merge);
    return this->m_w.Op(OpPhi, this->m_vec4, { compared, compareLabel, color, colorLabel });
}

bool Emitter::EmitTexture(const Instruction& instruction, bool& handled) {
    handled = true;
    const Source* s = instruction.sources;

    if (this->m_pixelModel1 && (instruction.opcode == OPCODE_TEX || instruction.opcode == OPCODE_TEXCOORD)) {
        return this->EmitPixelModel1Texture(instruction);
    }

    switch (instruction.opcode) {
        case OPCODE_TEX:
        case OPCODE_TEXLDL:
        case OPCODE_TEXLDD: {
            const uint32_t needed = instruction.opcode == OPCODE_TEXLDD ? 4u : 2u;

            if (instruction.sourceCount != needed || s[1].reg.type != RegisterType::Sampler || s[1].reg.number >= GXVK_STAGES) {
                return this->Refuse("a texture read without its sampler");
            }

            if (!this->m_samplers[s[1].reg.number].declared) {
                return this->Refuse("a texture read from an undeclared sampler");
            }

            uint32_t kind = SAMPLE_IMPLICIT;

            if (instruction.opcode == OPCODE_TEXLDL) {
                kind = SAMPLE_LOD;
            } else if (instruction.opcode == OPCODE_TEXLDD) {
                kind = SAMPLE_GRAD;
            } else if (instruction.control == 1) {
                kind = SAMPLE_PROJECTED;
            } else if (instruction.control == 2) {
                kind = SAMPLE_BIAS;
            } else if (instruction.control != 0) {
                return this->Refuse("a texld of control " + std::to_string(instruction.control));
            }

            if (!this->m_pixel && kind != SAMPLE_LOD && kind != SAMPLE_GRAD) {
                return this->Refuse("an implicit level of detail in a vertex program");
            }

            const Id coordinate = this->Read(s[0]);
            const Id ddx = kind == SAMPLE_GRAD ? this->Read(s[2]) : 0;
            const Id ddy = kind == SAMPLE_GRAD ? this->Read(s[3]) : 0;
            Id result = this->Sample(s[1].reg.number, coordinate, kind, ddx, ddy);
            const uint8_t swizzle = s[1].swizzle;

            if (swizzle != 0xE4) {
                result = this->m_w.Op(OpVectorShuffle, this->m_vec4, { result, result, swizzle & 3u, (swizzle >> 2) & 3u, (swizzle >> 4) & 3u, (swizzle >> 6) & 3u });
            }

            return this->Write(instruction.destination, result);
        }

        case OPCODE_TEXKILL: {
            // The pixel is dropped when any component of the register's mask is below zero.
            if (!this->m_pixel) {
                return this->Refuse("texkill in a vertex program");
            }

            const Destination& d = instruction.destination;
            // ps_1_x tests x, y and z; ps_1_1 to ps_1_3 name a texture coordinate set by tN.
            const bool setRegister = this->m_pixelModel1 && this->m_program.minor < 4 && d.reg.type == RegisterType::Address;
            const Id value = setRegister ? this->TexcoordInput(d.reg.number) : this->LoadRegister(d.reg, nullptr, 0);
            const uint32_t mask = this->m_pixelModel1 ? 0x7u : d.writeMask;
            const Id below = this->m_w.Op(OpFOrdLessThan, this->m_bvec4, { value, this->Vec4(0, 0, 0, 0) });
            Id any = 0;

            for (uint32_t component = 0; component < 4; component++) {
                if (!(mask & (1u << component))) {
                    continue;
                }

                const Id one = this->m_w.Op(OpCompositeExtract, this->m_bool, { below, component });
                any = any ? this->m_w.Op(OpLogicalOr, this->m_bool, { any, one }) : one;
            }

            if (!any) {
                return true;
            }

            this->m_w.Capability(spv::Capability::DemoteToHelperInvocation);
            const Id kill = this->m_w.NewId();
            const Id merge = this->m_w.NewId();
            this->m_w.OpVoid(OpSelectionMerge, { merge, static_cast<uint32_t>(spv::SelectionControlMask::MaskNone) });
            this->m_w.OpVoid(OpBranchConditional, { any, kill, merge });
            this->m_w.Label(kill);
            this->m_w.OpVoid(OpDemoteToHelperInvocation, {});
            this->m_w.OpVoid(OpBranch, { merge });
            this->m_w.Label(merge);
            this->m_out.kills = true;
            return this->m_error.empty();
        }

        default:
            handled = false;
            return false;
    }
}

} // namespace GxVk::ShaderModel
