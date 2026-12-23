#ifndef ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_BYTECODE_H
#define ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_BYTECODE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Shader model 1 to 3 bytecode, decoded into instructions and operands.
//
// A program is a version token, then instructions. An instruction's token has its opcode in bits 0-15, controls in 16-23,
// its length in 24-27 (from shader model 2 on), predication in 28 and co-issue in 30; its operands' tokens have bit 31 set.

namespace GxVk::ShaderModel {

enum class RegisterType : uint8_t {
    Temp = 0,
    Input = 1,
    Const = 2,
    /// Vertex programs: a0. Pixel programs: t#, the texture coordinates.
    Address = 3,
    /// oPos, oFog, oPts.
    RastOut = 4,
    /// oD#.
    AttrOut = 5,
    /// vs_3_0: o#; before it: oT#.
    Output = 6,
    ConstInt = 7,
    ColorOut = 8,
    DepthOut = 9,
    Sampler = 10,
    ConstBool = 14,
    /// aL.
    Loop = 15,
    /// vPos and vFace.
    MiscType = 17,
};

enum Opcode : uint16_t {
    OPCODE_NOP = 0,
    OPCODE_MOV = 1,
    OPCODE_ADD = 2,
    OPCODE_SUB = 3,
    OPCODE_MAD = 4,
    OPCODE_MUL = 5,
    OPCODE_RCP = 6,
    OPCODE_RSQ = 7,
    OPCODE_DP3 = 8,
    OPCODE_DP4 = 9,
    OPCODE_MIN = 10,
    OPCODE_MAX = 11,
    OPCODE_SLT = 12,
    OPCODE_SGE = 13,
    OPCODE_EXP = 14,
    OPCODE_LOG = 15,
    OPCODE_LIT = 16,
    OPCODE_DST = 17,
    OPCODE_LRP = 18,
    OPCODE_FRC = 19,
    OPCODE_M4X4 = 20,
    OPCODE_M4X3 = 21,
    OPCODE_M3X4 = 22,
    OPCODE_M3X3 = 23,
    OPCODE_M3X2 = 24,
    OPCODE_CALL = 25,
    OPCODE_CALLNZ = 26,
    OPCODE_LOOP = 27,
    OPCODE_RET = 28,
    OPCODE_ENDLOOP = 29,
    OPCODE_LABEL = 30,
    OPCODE_DCL = 31,
    OPCODE_POW = 32,
    OPCODE_CRS = 33,
    OPCODE_SGN = 34,
    OPCODE_ABS = 35,
    OPCODE_NRM = 36,
    OPCODE_SINCOS = 37,
    OPCODE_REP = 38,
    OPCODE_ENDREP = 39,
    OPCODE_IF = 40,
    OPCODE_IFC = 41,
    OPCODE_ELSE = 42,
    OPCODE_ENDIF = 43,
    OPCODE_BREAK = 44,
    OPCODE_BREAKC = 45,
    OPCODE_MOVA = 46,
    OPCODE_DEFB = 47,
    OPCODE_DEFI = 48,
    OPCODE_TEXCOORD = 64,
    OPCODE_TEXKILL = 65,
    OPCODE_TEX = 66,
    OPCODE_TEXBEM = 67,
    OPCODE_TEXBEML = 68,
    OPCODE_TEXREG2AR = 69,
    OPCODE_TEXREG2GB = 70,
    OPCODE_TEXM3X2PAD = 71,
    OPCODE_TEXM3X2TEX = 72,
    OPCODE_TEXM3X3PAD = 73,
    OPCODE_TEXM3X3TEX = 74,
    OPCODE_TEXM3X3SPEC = 76,
    OPCODE_TEXM3X3VSPEC = 77,
    OPCODE_EXPP = 78,
    OPCODE_LOGP = 79,
    OPCODE_CND = 80,
    OPCODE_DEF = 81,
    OPCODE_TEXREG2RGB = 82,
    OPCODE_TEXDP3TEX = 83,
    OPCODE_TEXM3X2DEPTH = 84,
    OPCODE_TEXDP3 = 85,
    OPCODE_TEXM3X3 = 86,
    OPCODE_TEXDEPTH = 87,
    OPCODE_CMP = 88,
    OPCODE_BEM = 89,
    OPCODE_DP2ADD = 90,
    OPCODE_DSX = 91,
    OPCODE_DSY = 92,
    OPCODE_TEXLDD = 93,
    OPCODE_SETP = 94,
    OPCODE_TEXLDL = 95,
    OPCODE_BREAKP = 96,
    OPCODE_COUNT = 97,
    /// ps_1_4: the end of the first phase.
    OPCODE_PHASE = 0xFFFD,
};

struct Register {
    RegisterType type = RegisterType::Temp;
    uint16_t number = 0;
};

struct Source {
    Register reg;
    /// Four component indices of 2 bits, x in the low ones; 0xE4 is .xyzw.
    uint8_t swizzle = 0xE4;
    uint8_t modifier = 0;
    /// The register is reached through a0 or aL.
    bool relative = false;
    Register relativeReg;
    uint8_t relativeComponent = 0;
};

struct Destination {
    Register reg;
    /// x in bit 0.
    uint8_t writeMask = 0xF;
    /// Saturate 1, partial precision 2, centroid 4.
    uint8_t resultModifier = 0;
    int8_t shift = 0;
    bool relative = false;
    Register relativeReg;
    uint8_t relativeComponent = 0;
};

struct Declaration {
    uint8_t usage = 0;
    uint8_t usageIndex = 0;
    /// Of a sampler: 2 for 2D, 3 for a cube map, 4 for a volume.
    uint8_t textureType = 0;
};

struct Instruction {
    uint16_t opcode = OPCODE_NOP;
    /// The comparison of ifc and breakc; the form of texld.
    uint8_t control = 0;
    bool predicated = false;
    bool coissue = false;
    bool hasDestination = false;
    Destination destination;
    Source predicate;
    uint8_t sourceCount = 0;
    Source sources[4];
    Declaration declaration;
    /// The values of def (floats), defi (integers) and defb (a boolean in the first).
    uint32_t immediate[4] = {};
};

struct Bytecode {
    bool pixel = false;
    uint8_t major = 0;
    uint8_t minor = 0;
    std::vector<Instruction> instructions;
};

/**
 * @return false, with the reason in @p error, for bytecode of another shader model or that does not decode to its end
 */
bool DecodeBytecode(const uint8_t* code, size_t size, Bytecode& program, std::string* error);

/**
 * "mad", "texld"... or "op?" for an opcode without a name.
 */
const char* OpcodeName(uint16_t opcode);

} // namespace GxVk::ShaderModel

#endif
