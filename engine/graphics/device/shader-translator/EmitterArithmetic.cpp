#include <cfloat>
#include "engine/graphics/device/shader-translator/Emitter.h"

namespace GxVk::ShaderModel {

using enum spv::Op;

// 1 / x, with 1 / 0 the largest finite float.
Emitter::Id Emitter::SafeReciprocal(Id x) {
    const Id quotient = this->m_w.Op(OpFDiv, this->m_float, { this->m_w.ConstFloat(1), x });
    const Id clamped = this->m_w.Glsl(GLSLstd450FClamp, this->m_float, { quotient, this->m_w.ConstFloat(-FLT_MAX), this->m_w.ConstFloat(FLT_MAX) });
    const Id zero = this->m_w.Op(OpFOrdEqual, this->m_bool, { x, this->m_w.ConstFloat(0) });
    return this->m_w.Op(OpSelect, this->m_float, { zero, this->m_w.ConstFloat(FLT_MAX), clamped });
}

// 1 / sqrt(x) for x >= 0, with 0 giving the largest finite float.
Emitter::Id Emitter::SafeInverseSqrt(Id x) {
    const Id positive = this->m_w.Op(OpFOrdGreaterThan, this->m_bool, { x, this->m_w.ConstFloat(0) });
    const Id root = this->m_w.Glsl(GLSLstd450InverseSqrt, this->m_float, { this->m_w.Op(OpSelect, this->m_float, { positive, x, this->m_w.ConstFloat(1) }) });
    return this->m_w.Op(OpSelect, this->m_float, { positive, root, this->m_w.ConstFloat(FLT_MAX) });
}

// log2(x) for x >= 0, with 0 giving the most negative finite float.
Emitter::Id Emitter::SafeLog2(Id x) {
    const Id positive = this->m_w.Op(OpFOrdGreaterThan, this->m_bool, { x, this->m_w.ConstFloat(0) });
    const Id log = this->m_w.Glsl(GLSLstd450Log2, this->m_float, { this->m_w.Op(OpSelect, this->m_float, { positive, x, this->m_w.ConstFloat(1) }) });
    return this->m_w.Op(OpSelect, this->m_float, { positive, log, this->m_w.ConstFloat(-FLT_MAX) });
}

Emitter::Id Emitter::Dot(const Source& a, const Source& b, uint32_t components, uint32_t offset) {
    Id va = this->Read(a);
    Id vb = this->Read(b, offset);

    if (components == 3) {
        va = this->m_w.Op(OpVectorShuffle, this->m_vec3, { va, va, 0, 1, 2 });
        vb = this->m_w.Op(OpVectorShuffle, this->m_vec3, { vb, vb, 0, 1, 2 });
    } else if (components == 2) {
        va = this->m_w.Op(OpVectorShuffle, this->m_vec2, { va, va, 0, 1 });
        vb = this->m_w.Op(OpVectorShuffle, this->m_vec2, { vb, vb, 0, 1 });
    }

    return this->m_w.Op(OpDot, this->m_float, { va, vb });
}

bool Emitter::WriteAddress(const Destination& destination, Id rounded) {
    if (destination.reg.type != RegisterType::Address || destination.reg.number != 0) {
        return this->Refuse("mova to a register other than a0");
    }

    Id integer = this->m_w.Op(OpConvertFToS, this->m_ivec4, { rounded });
    const uint32_t mask = destination.writeMask;

    if (mask != 0xF) {
        const Id old = this->m_w.Op(OpLoad, this->m_ivec4, { this->AddressVariable() });
        integer = this->m_w.Op(OpVectorShuffle, this->m_ivec4, { old, integer, (mask & 1) ? 4u : 0u, (mask & 2) ? 5u : 1u, (mask & 4) ? 6u : 2u, (mask & 8) ? 7u : 3u });
    }

    this->m_w.OpVoid(OpStore, { this->AddressVariable(), integer });
    return this->m_error.empty();
}

bool Emitter::EmitArithmetic(const Instruction& instruction, bool& handled) {
    handled = true;
    const Source* s = instruction.sources;
    const Destination& d = instruction.destination;
    const Id zero4 = this->Vec4(0, 0, 0, 0);
    const Id one4 = this->Vec4(1, 1, 1, 1);

    auto binary = [&](spv::Op op) {
        return this->Write(d, this->m_w.Op(op, this->m_vec4, { this->Read(s[0]), this->Read(s[1]) }));
    };

    auto ext = [&](GLSLstd450 op, uint32_t operands) {
        return operands == 1 ? this->Write(d, this->m_w.Glsl(op, this->m_vec4, { this->Read(s[0]) })) : this->Write(d, this->m_w.Glsl(op, this->m_vec4, { this->Read(s[0]), this->Read(s[1]) }));
    };

    auto select = [&](spv::Op compare, Id against) {
        const Id condition = this->m_w.Op(compare, this->m_bvec4, { this->Read(s[0]), against });
        return this->Write(d, this->m_w.Op(OpSelect, this->m_vec4, { condition, this->Read(s[1]), this->Read(s[2]) }));
    };

    // The matrix instructions: one dot product per row, from consecutive registers.
    auto matrix = [&](uint32_t components, uint32_t rows) {
        Id parts[4] = { this->m_w.ConstFloat(0), this->m_w.ConstFloat(0), this->m_w.ConstFloat(0), this->m_w.ConstFloat(0) };

        for (uint32_t row = 0; row < rows; row++) {
            parts[row] = this->Dot(s[0], s[1], components, row);
        }

        return this->Write(d, this->m_w.Op(OpCompositeConstruct, this->m_vec4, { parts[0], parts[1], parts[2], parts[3] }));
    };

    switch (instruction.opcode) {
        case OPCODE_MOV:
            // vs_1_1 writes a0 with mov, rounded down.
            if (this->m_typedOutputs && d.reg.type == RegisterType::Address) {
                return this->WriteAddress(d, this->m_w.Glsl(GLSLstd450Floor, this->m_vec4, { this->Read(s[0]) }));
            }

            return this->Write(d, this->Read(s[0]));
        case OPCODE_ADD:
            return binary(OpFAdd);
        case OPCODE_SUB:
            return binary(OpFSub);
        case OPCODE_MUL:
            return binary(OpFMul);
        case OPCODE_MAD: {
            const Id product = this->m_w.Op(OpFMul, this->m_vec4, { this->Read(s[0]), this->Read(s[1]) });
            return this->Write(d, this->m_w.Op(OpFAdd, this->m_vec4, { product, this->Read(s[2]) }));
        }
        case OPCODE_MIN:
            return ext(GLSLstd450FMin, 2);
        case OPCODE_MAX:
            return ext(GLSLstd450FMax, 2);
        case OPCODE_ABS:
            return ext(GLSLstd450FAbs, 1);
        case OPCODE_FRC:
            return ext(GLSLstd450Fract, 1);
        case OPCODE_SGN:
            // sgn's second and third sources are scratch registers of shader model 2.
            return ext(GLSLstd450FSign, 1);
        case OPCODE_SLT: {
            const Id condition = this->m_w.Op(OpFOrdLessThan, this->m_bvec4, { this->Read(s[0]), this->Read(s[1]) });
            return this->Write(d, this->m_w.Op(OpSelect, this->m_vec4, { condition, one4, zero4 }));
        }
        case OPCODE_SGE: {
            const Id condition = this->m_w.Op(OpFOrdGreaterThanEqual, this->m_bvec4, { this->Read(s[0]), this->Read(s[1]) });
            return this->Write(d, this->m_w.Op(OpSelect, this->m_vec4, { condition, one4, zero4 }));
        }
        case OPCODE_CMP:
            // src0 >= 0 ? src1 : src2, per component.
            return select(OpFOrdGreaterThanEqual, zero4);
        case OPCODE_CND:
            // src0 > 0.5 ? src1 : src2, per component.
            return select(OpFOrdGreaterThan, this->Vec4(0.5f, 0.5f, 0.5f, 0.5f));
        case OPCODE_LRP: {
            // src0 * (src1 - src2) + src2.
            const Id difference = this->m_w.Op(OpFSub, this->m_vec4, { this->Read(s[1]), this->Read(s[2]) });
            const Id product = this->m_w.Op(OpFMul, this->m_vec4, { this->Read(s[0]), difference });
            return this->Write(d, this->m_w.Op(OpFAdd, this->m_vec4, { product, this->Read(s[2]) }));
        }
        case OPCODE_DP3:
            return this->Write(d, this->Splat(this->Dot(s[0], s[1], 3)));
        case OPCODE_DP4:
            return this->Write(d, this->Splat(this->Dot(s[0], s[1], 4)));
        case OPCODE_DP2ADD:
            // src0.x * src1.x + src0.y * src1.y + src2 (a replicated component).
            return this->Write(d, this->Splat(this->m_w.Op(OpFAdd, this->m_float, { this->Dot(s[0], s[1], 2), this->ReadScalar(s[2]) })));
        case OPCODE_RCP:
            return this->Write(d, this->Splat(this->SafeReciprocal(this->ReadScalar(s[0]))));
        case OPCODE_RSQ:
            return this->Write(d, this->Splat(this->SafeInverseSqrt(this->m_w.Glsl(GLSLstd450FAbs, this->m_float, { this->ReadScalar(s[0]) }))));
        case OPCODE_EXPP:
            if (!this->m_pixel && this->m_program.major == 1) {
                // (2 ^ floor(x), x - floor(x), 2 ^ x, 1).
                const Id x = this->ReadScalar(s[0]);
                const Id whole = this->m_w.Glsl(GLSLstd450Exp2, this->m_float, { this->m_w.Glsl(GLSLstd450Floor, this->m_float, { x }) });
                const Id fraction = this->m_w.Glsl(GLSLstd450Fract, this->m_float, { x });
                const Id full = this->m_w.Glsl(GLSLstd450Exp2, this->m_float, { x });
                return this->Write(d, this->m_w.Op(OpCompositeConstruct, this->m_vec4, { whole, fraction, full, this->m_w.ConstFloat(1) }));
            }

            [[fallthrough]];
        case OPCODE_EXP:
            return this->Write(d, this->Splat(this->m_w.Glsl(GLSLstd450Exp2, this->m_float, { this->ReadScalar(s[0]) })));
        case OPCODE_LOG:
        case OPCODE_LOGP:
            return this->Write(d, this->Splat(this->SafeLog2(this->m_w.Glsl(GLSLstd450FAbs, this->m_float, { this->ReadScalar(s[0]) }))));
        case OPCODE_POW: {
            // pow(|src0|, src1) as exp2(src1 * log2(|src0|)).
            const Id log = this->SafeLog2(this->m_w.Glsl(GLSLstd450FAbs, this->m_float, { this->ReadScalar(s[0]) }));
            return this->Write(d, this->Splat(this->m_w.Glsl(GLSLstd450Exp2, this->m_float, { this->m_w.Op(OpFMul, this->m_float, { this->ReadScalar(s[1]), log }) })));
        }
        case OPCODE_NRM: {
            // All four components over the length of x, y, z.
            const Id value = this->Read(s[0]);
            const Id xyz = this->m_w.Op(OpVectorShuffle, this->m_vec3, { value, value, 0, 1, 2 });
            const Id scale = this->SafeInverseSqrt(this->m_w.Op(OpDot, this->m_float, { xyz, xyz }));
            return this->Write(d, this->m_w.Op(OpVectorTimesScalar, this->m_vec4, { value, scale }));
        }
        case OPCODE_CRS: {
            const Id a = this->Read(s[0]);
            const Id b = this->Read(s[1]);
            const Id cross = this->m_w.Glsl(GLSLstd450Cross, this->m_vec3, { this->m_w.Op(OpVectorShuffle, this->m_vec3, { a, a, 0, 1, 2 }),
                this->m_w.Op(OpVectorShuffle, this->m_vec3, { b, b, 0, 1, 2 }) });
            return this->Write(d, this->m_w.Op(OpCompositeConstruct, this->m_vec4, { cross, this->m_w.ConstFloat(0) }));
        }
        case OPCODE_SINCOS: {
            // x the cosine, y the sine; shader model 2's two constant sources are not read.
            const Id angle = this->ReadScalar(s[0]);
            return this->Write(d, this->m_w.Op(OpCompositeConstruct, this->m_vec4, { this->m_w.Glsl(GLSLstd450Cos, this->m_float, { angle }),
                this->m_w.Glsl(GLSLstd450Sin, this->m_float, { angle }), this->m_w.ConstFloat(0), this->m_w.ConstFloat(0) }));
        }
        case OPCODE_LIT: {
            // (1, max(x, 0), x > 0 && y > 0 ? pow(y, w) : 0, 1), w clamped to +-127.9961.
            const Id value = this->Read(s[0]);
            const Id x = this->Component(value, 0);
            const Id y = this->Component(value, 1);
            const Id power = this->m_w.Glsl(GLSLstd450FClamp, this->m_float, { this->Component(value, 3), this->m_w.ConstFloat(-127.9961f), this->m_w.ConstFloat(127.9961f) });
            const Id lit = this->m_w.Op(OpFOrdGreaterThan, this->m_bool, { x, this->m_w.ConstFloat(0) });
            const Id shiny = this->m_w.Op(OpLogicalAnd, this->m_bool, { lit, this->m_w.Op(OpFOrdGreaterThan, this->m_bool, { y, this->m_w.ConstFloat(0) }) });
            const Id specular = this->m_w.Glsl(GLSLstd450Exp2, this->m_float, { this->m_w.Op(OpFMul, this->m_float, { power, this->SafeLog2(y) }) });
            const Id outY = this->m_w.Op(OpSelect, this->m_float, { lit, x, this->m_w.ConstFloat(0) });
            const Id outZ = this->m_w.Op(OpSelect, this->m_float, { shiny, specular, this->m_w.ConstFloat(0) });
            return this->Write(d, this->m_w.Op(OpCompositeConstruct, this->m_vec4, { this->m_w.ConstFloat(1), outY, outZ, this->m_w.ConstFloat(1) }));
        }
        case OPCODE_DST: {
            // (1, src0.y * src1.y, src0.z, src1.w).
            const Id a = this->Read(s[0]);
            const Id b = this->Read(s[1]);
            const Id y = this->m_w.Op(OpFMul, this->m_float, { this->Component(a, 1), this->Component(b, 1) });
            return this->Write(d, this->m_w.Op(OpCompositeConstruct, this->m_vec4, { this->m_w.ConstFloat(1), y, this->Component(a, 2), this->Component(b, 3) }));
        }
        case OPCODE_M4X4:
            return matrix(4, 4);
        case OPCODE_M4X3:
            return matrix(4, 3);
        case OPCODE_M3X4:
            return matrix(3, 4);
        case OPCODE_M3X3:
            return matrix(3, 3);
        case OPCODE_M3X2:
            return matrix(3, 2);
        case OPCODE_DSX:
        case OPCODE_DSY:
            if (!this->m_pixel) {
                return this->Refuse("a derivative in a vertex program");
            }

            return this->Write(d, this->m_w.Op(instruction.opcode == OPCODE_DSX ? OpDPdx : OpDPdy, this->m_vec4, { this->Read(s[0]) }));
        case OPCODE_MOVA: {
            // Rounded half away from zero: sign(x) * floor(|x| + 0.5).
            const Id value = this->Read(s[0]);
            const Id magnitude = this->m_w.Op(OpFAdd, this->m_vec4, { this->m_w.Glsl(GLSLstd450FAbs, this->m_vec4, { value }), this->Vec4(0.5f, 0.5f, 0.5f, 0.5f) });
            const Id rounded = this->m_w.Op(OpFMul, this->m_vec4, { this->m_w.Glsl(GLSLstd450FSign, this->m_vec4, { value }), this->m_w.Glsl(GLSLstd450Floor, this->m_vec4, { magnitude }) });
            return this->WriteAddress(d, rounded);
        }
        default:
            handled = false;
            return false;
    }
}

} // namespace GxVk::ShaderModel
