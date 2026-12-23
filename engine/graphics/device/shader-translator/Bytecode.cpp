#include <cstring>
#include "engine/graphics/device/shader-translator/Bytecode.h"

namespace GxVk::ShaderModel {

namespace {
    constexpr uint32_t COMMENT = 0xFFFE;
    constexpr uint32_t END = 0x0000FFFF;
    constexpr uint32_t OPERAND = 0x80000000u;

    struct Reader {
        const uint8_t* code;
        size_t count;

        uint32_t operator[](size_t index) const {
            uint32_t value;
            std::memcpy(&value, code + index * 4, sizeof(value));
            return value;
        }
    };

    Register ReadRegister(uint32_t token) {
        Register reg;
        reg.type = static_cast<RegisterType>(((token >> 28) & 0x7) | ((token >> 8) & 0x18));
        reg.number = static_cast<uint16_t>(token & 0x7FF);
        return reg;
    }

    bool HasDestination(uint16_t opcode) {
        switch (opcode) {
            case OPCODE_NOP:
            case OPCODE_CALL:
            case OPCODE_CALLNZ:
            case OPCODE_LOOP:
            case OPCODE_RET:
            case OPCODE_ENDLOOP:
            case OPCODE_LABEL:
            case OPCODE_REP:
            case OPCODE_ENDREP:
            case OPCODE_IF:
            case OPCODE_IFC:
            case OPCODE_ELSE:
            case OPCODE_ENDIF:
            case OPCODE_BREAK:
            case OPCODE_BREAKC:
            case OPCODE_BREAKP:
                return false;
            default:
                return true;
        }
    }

    bool Fail(std::string* error, const char* why) {
        if (error) {
            *error = why;
        }

        return false;
    }

    // The operand tokens of an instruction of shader model 1, whose length field is 0; -1 for an opcode it does not have.
    int PixelModel1Operands(uint16_t opcode, uint8_t minor) {
        switch (opcode) {
            case OPCODE_NOP: return 0;
            case OPCODE_MOV: return 2;
            case OPCODE_ADD: case OPCODE_SUB: case OPCODE_MUL: case OPCODE_DP3: case OPCODE_DP4: return 3;
            case OPCODE_MAD: case OPCODE_LRP: case OPCODE_CND: case OPCODE_CMP: return 4;
            case OPCODE_DEF: return 5;
            case OPCODE_TEXCOORD: case OPCODE_TEX: return minor >= 4 ? 2 : 1; // texcrd and texld take a source in ps_1_4
            case OPCODE_TEXKILL: case OPCODE_TEXDEPTH: return 1;
            case OPCODE_TEXBEM: case OPCODE_TEXBEML: case OPCODE_TEXREG2AR: case OPCODE_TEXREG2GB: case OPCODE_TEXREG2RGB: case OPCODE_TEXM3X2PAD:
            case OPCODE_TEXM3X2TEX: case OPCODE_TEXM3X3PAD: case OPCODE_TEXM3X3TEX: case OPCODE_TEXM3X3VSPEC: case OPCODE_TEXDP3TEX:
            case OPCODE_TEXM3X2DEPTH: case OPCODE_TEXDP3: case OPCODE_TEXM3X3: return 2;
            case OPCODE_TEXM3X3SPEC: case OPCODE_BEM: return 3;
            default: return -1;
        }
    }

    int VertexModel1Operands(uint16_t opcode) {
        switch (opcode) {
            case OPCODE_NOP: return 0;
            case OPCODE_MOV: case OPCODE_RCP: case OPCODE_RSQ: case OPCODE_EXP: case OPCODE_LOG: case OPCODE_LIT: case OPCODE_FRC:
            case OPCODE_EXPP: case OPCODE_LOGP: case OPCODE_DCL: return 2;
            case OPCODE_ADD: case OPCODE_SUB: case OPCODE_MUL: case OPCODE_DP3: case OPCODE_DP4: case OPCODE_MIN: case OPCODE_MAX:
            case OPCODE_SLT: case OPCODE_SGE: case OPCODE_DST: case OPCODE_M4X4: case OPCODE_M4X3: case OPCODE_M3X4: case OPCODE_M3X3:
            case OPCODE_M3X2: return 3;
            case OPCODE_MAD: return 4;
            case OPCODE_DEF: return 5;
            default: return -1;
        }
    }

    // The sources each instruction must have; -1 for one the translator refuses by its opcode.
    int Sources(uint16_t opcode, bool pixel, uint8_t major, uint8_t minor) {
        switch (opcode) {
            case OPCODE_NOP: case OPCODE_DCL: case OPCODE_DEF: case OPCODE_DEFI: case OPCODE_DEFB: case OPCODE_TEXKILL: case OPCODE_ELSE:
            case OPCODE_ENDIF: case OPCODE_ENDLOOP: case OPCODE_ENDREP: case OPCODE_BREAK: return 0;
            case OPCODE_MOV: case OPCODE_RCP: case OPCODE_RSQ: case OPCODE_EXP: case OPCODE_LOG: case OPCODE_LIT: case OPCODE_FRC:
            case OPCODE_ABS: case OPCODE_NRM: case OPCODE_REP: case OPCODE_IF: case OPCODE_MOVA: case OPCODE_EXPP: case OPCODE_LOGP:
            case OPCODE_DSX: case OPCODE_DSY: return 1;
            case OPCODE_ADD: case OPCODE_SUB: case OPCODE_MUL: case OPCODE_DP3: case OPCODE_DP4: case OPCODE_MIN: case OPCODE_MAX:
            case OPCODE_SLT: case OPCODE_SGE: case OPCODE_DST: case OPCODE_M4X4: case OPCODE_M4X3: case OPCODE_M3X4: case OPCODE_M3X3:
            case OPCODE_M3X2: case OPCODE_LOOP: case OPCODE_POW: case OPCODE_CRS: case OPCODE_IFC: case OPCODE_BREAKC:
            case OPCODE_TEXLDL: return 2;
            case OPCODE_MAD: case OPCODE_LRP: case OPCODE_CND: case OPCODE_CMP: case OPCODE_DP2ADD: case OPCODE_SGN: return 3;
            case OPCODE_TEXLDD: return 4;
            case OPCODE_SINCOS: return major == 2 ? 3 : 1;
            case OPCODE_TEXCOORD: return pixel && major == 1 ? (minor >= 4 ? 1 : 0) : -1;
            case OPCODE_TEX: return pixel && major == 1 ? (minor >= 4 ? 1 : 0) : 2;
            default: return -1;
        }
    }

    // From shader model 2 on, a relative operand is followed by the token of its address register; vs_1_1 has only a0.x.
    // @return false for one without its token.
    bool Relative(const Reader& tokens, bool model1, size_t& at, size_t end, bool& relative, Register& reg, uint8_t& component, uint32_t token) {
        relative = (token >> 13) & 1;

        if (relative && model1) {
            reg.type = RegisterType::Address;
        } else if (relative) {
            if (at == end || !(tokens[at] & OPERAND)) {
                return false;
            }

            const uint32_t address = tokens[at++];
            reg = ReadRegister(address);
            component = static_cast<uint8_t>((address >> 16) & 0x3); // the swizzle's x selects the component
        }

        return true;
    }
}

const char* OpcodeName(uint16_t opcode) {
    static const char* const names[OPCODE_COUNT] = {
        "nop", "mov", "add", "sub", "mad", "mul", "rcp", "rsq", "dp3", "dp4", "min", "max", "slt", "sge", "exp", "log", "lit", "dst", "lrp",
        "frc", "m4x4", "m4x3", "m3x4", "m3x3", "m3x2", "call", "callnz", "loop", "ret", "endloop", "label", "dcl", "pow", "crs", "sgn", "abs",
        "nrm", "sincos", "rep", "endrep", "if", "ifc", "else", "endif", "break", "breakc", "mova", "defb", "defi", nullptr, nullptr, nullptr,
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, "texcoord",
        "texkill", "texld", "texbem", "texbeml", "texreg2ar", "texreg2gb", "texm3x2pad", "texm3x2tex", "texm3x3pad", "texm3x3tex", nullptr,
        "texm3x3spec", "texm3x3vspec", "expp", "logp", "cnd", "def", "texreg2rgb", "texdp3tex", "texm3x2depth", "texdp3", "texm3x3",
        "texdepth", "cmp", "bem", "dp2add", "dsx", "dsy", "texldd", "setp", "texldl", "breakp",
    };
    if (opcode == OPCODE_PHASE) {
        return "phase";
    }

    return opcode < OPCODE_COUNT && names[opcode] ? names[opcode] : "op?";
}

bool DecodeBytecode(const uint8_t* code, size_t size, Bytecode& program, std::string* error) {
    program = Bytecode();

    if (!code || size < 8 || size % 4) {
        return Fail(error, "the bytecode is not a whole number of tokens");
    }

    const Reader tokens = { code, size / 4 };
    const uint32_t version = tokens[0];
    const uint32_t kind = version >> 16;
    program.major = static_cast<uint8_t>((version >> 8) & 0xFF);
    program.minor = static_cast<uint8_t>(version & 0xFF);

    const bool pixel = kind == 0xFFFF;
    const bool model1 = program.major == 1 && program.minor >= 1 && program.minor <= (pixel ? 4 : 1);
    const bool known = model1 || ((program.major == 2 || program.major == 3) && program.minor == 0);

    if ((kind != 0xFFFE && kind != 0xFFFF) || !known) {
        return Fail(error, "not a vs_1_1, vs_2_0, vs_3_0, ps_1_1 to ps_1_4, ps_2_0 or ps_3_0 program");
    }

    program.pixel = pixel;
    size_t at = 1;

    while (at < tokens.count) {
        const uint32_t token = tokens[at];
        const uint16_t opcode = static_cast<uint16_t>(token & 0xFFFF);

        if (token == END) {
            return at + 1 == tokens.count ? true : Fail(error, "tokens follow the end token");
        }

        if (opcode == COMMENT) {
            at += 1 + ((token >> 16) & 0x7FFF);
            continue;
        }

        if (opcode == OPCODE_PHASE && pixel && model1 && program.minor == 4) {
            Instruction phase;
            phase.opcode = OPCODE_PHASE;
            program.instructions.push_back(phase);
            at++;
            continue;
        }

        if ((token & OPERAND) || opcode == OPCODE_PHASE) {
            return Fail(error, "an unexpected token where an instruction was expected");
        }

        size_t length = (token >> 24) & 0x0F;

        if (model1) {
            const int operands = pixel ? PixelModel1Operands(opcode, program.minor) : VertexModel1Operands(opcode);

            if (operands < 0) {
                return Fail(error, "an opcode shader model 1 does not have");
            }

            length = static_cast<size_t>(operands);
        }

        const size_t end = at + 1 + length;

        if (end > tokens.count) {
            return Fail(error, "an instruction runs past the end of the bytecode");
        }

        Instruction instruction;
        instruction.opcode = opcode;
        instruction.control = static_cast<uint8_t>((token >> 16) & 0xFF);
        instruction.predicated = (token >> 28) & 1;
        instruction.coissue = (token >> 30) & 1;
        size_t p = at + 1;

        if (opcode == OPCODE_DCL) {
            if (p == end || !(tokens[p] & OPERAND)) {
                return Fail(error, "a dcl without its meaning");
            }

            const uint32_t declaration = tokens[p++];
            instruction.declaration.usage = static_cast<uint8_t>(declaration & 0x1F);
            instruction.declaration.usageIndex = static_cast<uint8_t>((declaration >> 16) & 0xF);
            instruction.declaration.textureType = static_cast<uint8_t>((declaration >> 27) & 0xF);
        }

        if (HasDestination(opcode)) {
            if (p == end || !(tokens[p] & OPERAND)) {
                return Fail(error, "an instruction without its destination");
            }

            const uint32_t dst = tokens[p++];
            instruction.hasDestination = true;
            Destination& d = instruction.destination;
            d.reg = ReadRegister(dst);
            d.writeMask = static_cast<uint8_t>((dst >> 16) & 0xF);
            d.resultModifier = static_cast<uint8_t>((dst >> 20) & 0xF);
            const int8_t shift = static_cast<int8_t>((dst >> 24) & 0xF);
            d.shift = shift > 7 ? static_cast<int8_t>(shift - 16) : shift;

            if (!Relative(tokens, model1, p, end, d.relative, d.relativeReg, d.relativeComponent, dst)) {
                return Fail(error, "a relative destination without its address register");
            }
        }

        if (opcode == OPCODE_DEF || opcode == OPCODE_DEFI || opcode == OPCODE_DEFB) {
            const uint32_t values = opcode == OPCODE_DEFB ? 1 : 4;

            if (end - p != values) {
                return Fail(error, "a def without its values");
            }

            for (uint32_t i = 0; i < values; i++) {
                instruction.immediate[i] = tokens[p++];
            }
        } else if (opcode != OPCODE_DCL) {
            if (instruction.predicated && p < end) {
                const uint32_t predicate = tokens[p++];
                instruction.predicate.reg = ReadRegister(predicate);
                instruction.predicate.swizzle = static_cast<uint8_t>((predicate >> 16) & 0xFF);
                instruction.predicate.modifier = static_cast<uint8_t>((predicate >> 24) & 0xF);
            }

            while (p < end) {
                if (instruction.sourceCount == 4) {
                    return Fail(error, "an instruction with more than four sources");
                }

                const uint32_t src = tokens[p++];

                if (!(src & OPERAND)) {
                    return Fail(error, "an instruction token where a source was expected");
                }

                Source& s = instruction.sources[instruction.sourceCount++];
                s.reg = ReadRegister(src);
                s.swizzle = static_cast<uint8_t>((src >> 16) & 0xFF);
                s.modifier = static_cast<uint8_t>((src >> 24) & 0xF);

                if (!Relative(tokens, model1, p, end, s.relative, s.relativeReg, s.relativeComponent, src)) {
                    return Fail(error, "a relative source without its address register");
                }
            }

            const int sources = Sources(opcode, pixel, program.major, program.minor);

            // sgn lost its two scratch registers in model 3; documents disagree, so both forms pass.
            const bool shortSign = opcode == OPCODE_SGN && program.major == 3 && instruction.sourceCount == 1;

            if (sources >= 0 && instruction.sourceCount != sources && !shortSign) {
                return Fail(error, "an instruction with the wrong number of sources");
            }
        }

        if (p != end) {
            return Fail(error, "an instruction's operands do not fill its length");
        }

        program.instructions.push_back(instruction);
        at = end;
    }

    return Fail(error, "no end token");
}

} // namespace GxVk::ShaderModel
