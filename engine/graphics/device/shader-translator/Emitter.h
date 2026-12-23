#ifndef ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_EMITTER_H
#define ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_EMITTER_H

#include <array>
#include <map>
#include "engine/graphics/device/shader-translator/Bytecode.h"
#include "engine/graphics/device/shader-translator/Fixed.h"
#include "engine/graphics/device/shader-translator/SpirvWriter.h"
#include "engine/graphics/device/shader-translator/Translator.h"

namespace GxVk::ShaderModel {

/**
 * One translation of a decoded program to SPIR-V.
 *
 * The rules that the description of the instructions does not give, or that the hardware these programs were written for
 * decided ("inferred" where it was not confirmed against the client):
 *
 *   - rcp and rsq of 0 give the largest finite float and log of 0 its negative, not infinities: a product with zero stays
 *     zero, as the programs expect. pow(0, 0) is then 1, and pow(0, y > 0) is 0. Inferred.
 *   - mova rounds half away from zero. Inferred for the halfway case; bone indices are whole.
 *   - a register read through a0 or aL is clamped to c0-c255, or to what is below the bone buffer's: the file is raw memory. A row of the bone buffer is not: the
 *     buffer has room after its last model for every bone a vertex can name.
 *   - texkill makes the pixel a helper: it writes nothing, but its neighbours' derivatives stay defined.
 *   - a register read before it is written is 0; an i# or a b# without its def is 0 or false.
 *   - what a vertex program does not write of COLOR0 is 1, and 0 of the other varyings, but for the alpha of COLOR1
 *     before vs_3_0, which is 1. As NVIDIA's Direct3D 9 driver does, component by component.
 *   - the alpha test compares the alpha rounded to 8 bits. Inferred for the rounding.
 *
 * vs_1_1 and vs_2_0 write typed registers without a declaration: oPos, oFog and oPts (their x), oD# (COLOR), oT#
 * (TEXCOORD); the colours are saturated. vs_1_1 writes a0 with mov, which rounds down; its expp gives four different
 * components.
 *
 * ps_1_1 to ps_1_4 declare nothing:
 *   - v0-v1 are COLOR0-1, saturated; t# is texture coordinate set #; tex and texld sample stage # of their destination as
 *     a 2D texture (inferred: the programs do not say; the game's are terrain layers).
 *   - constants are clamped to -1..1. r# and t# keep the full range and precision (inferred).
 *   - ps_1_1 to ps_1_3: tex tN samples stage N at set N into tN, texcoord tN writes the set's xyz clamped to 0..1 with w 1,
 *     texkill tN tests the set. ps_1_4: texld rN samples stage N at its source, texcrd copies it; _dz and _dw divide x and
 *     y, and z and w are kept (inferred).
 *   - texkill tests x, y and z.
 *   - the second of a co-issued pair reads the registers as they were before the first (inferred).
 *   - r0 at the end, saturated, is the colour.
 *   - texbem and the other bump mapping and matrix texture instructions are refused: only ps_1_1 to ps_1_3 have them, and
 *     the client loads the shader model 2 or 3 version of the programs that use them.
 */
class Emitter {
    public:
    using Id = SpirvWriter::Id;

    Emitter(const Bytecode& program, Translation& translation, const TranslateOptions& options);

    bool Run(std::string* error);

    private:
    /// An input or an output: its meaning and the variable that holds it.
    struct Declared {
        uint8_t usage = 0;
        uint8_t usageIndex = 0;
        uint8_t writeMask = 0xF;
        bool centroid = false;
        /// An Input variable; for an output, the Function variable copied to it at the end.
        Id variable = 0;
    };

    struct Sampler {
        spv::Dim dim = spv::Dim::Dim2D;
        bool declared = false;
    };

    /// An open if or loop.
    struct Construct {
        bool loop = false;
        bool hasElse = false;
        Id merge = 0;
        /// An if's else block.
        Id otherwise = 0;
        Id header = 0;
        Id continueBlock = 0;
        /// A loop's iteration, a Function int, and how many it makes.
        Id counter = 0;
        Id count = 0;
        /// A loop's aL, a Function int, and what each iteration adds to it; 0 for a rep.
        Id loopRegister = 0;
        Id step = 0;
    };

    bool Refuse(const std::string& why);

    // Emitter.cpp: the module and its entry point.
    void DeclareTypes();
    void BeginMain();
    void EndMain();
    bool EmitInstruction(const Instruction& instruction);
    Id Splat(Id scalar);
    Id Component(Id vector, uint32_t component);
    Id Vec4(float x, float y, float z, float w);

    // EmitterDeclarations.cpp: the inputs and outputs.
    bool CollectDeclarations();
    bool DeclareInput(std::map<uint32_t, Declared>& table, uint32_t number, Declared declared, const char* kind);
    /// ps_1_x declares nothing: its inputs and stages, from what its instructions use.
    bool DeclarePixelModel1();
    void PixelModel1Output();
    /// ps_1_x: a texture coordinate set, as the varying holds it.
    Id TexcoordInput(uint32_t number);
    /// What a varying, or a component of one, reads as when the vertex program does not write it.
    Id Unwritten(uint32_t usage, uint32_t usageIndex);
    /// Before vs_3_0: the variable of an output register, made at its first write.
    Id TypedOutput(const Register& reg);
    void AlphaTest(Id color);
    /// Keeps a vertex program's point size within the limits of the push constants.
    Id LimitPointSize(Id size);
    /// Writes the distance to each clip plane, from the position before its y is turned.
    void ClipDistances(Id position);
    bool DeclareInterface();

    // EmitterRegisters.cpp
    Id RegisterFile();
    Id FloatRegister(uint32_t number, const Source* relative);
    /// Whether the bone buffer holds this register, not the file.
    bool InBoneBuffer(uint32_t number) const { return this->m_firstBoneRow && number >= GXVK_BONE_REGISTER && number < GXVK_BONE_REGISTERS_END; }
    /// Finds the bones of the instance, for a program that reads the bone buffer.
    void FindBones();
    /// A row of the instance's bones. @p offset is what an address register adds, or 0.
    Id BoneRow(uint32_t number, Id offset);
    Id IntRegister(uint32_t number);
    Id BoolRegister(uint32_t number);
    Id TempVariable(uint32_t number);
    Id AddressVariable();
    /// The innermost loop's aL, 0 outside a loop.
    Id LoopRegister() const;
    /// ps_1_1 to ps_1_3: t#, which the texture instructions write.
    Id TexRegister(uint32_t number);
    /// ps_1_x co-issue: loads the registers @p second reads that @p first is about to write.
    void SnapshotForPair(const Instruction& first, const Instruction& second);

    // EmitterOperands.cpp
    /// A register as a float4, before swizzle and modifier.
    Id LoadRegister(const Register& reg, const Source* relative, uint32_t offset);
    /// A source, swizzled and modified. @p offset counts registers, for the matrix instructions.
    Id Read(const Source& source, uint32_t offset = 0);
    Id ReadScalar(const Source& source);
    Id DestinationVariable(const Register& reg);
    /// Writes a float4 through the destination's shift, saturation and mask.
    bool Write(const Destination& destination, Id value);

    // EmitterArithmetic.cpp
    bool EmitArithmetic(const Instruction& instruction, bool& handled);
    bool WriteAddress(const Destination& destination, Id rounded);
    Id SafeReciprocal(Id x);
    Id SafeInverseSqrt(Id x);
    Id SafeLog2(Id x);
    Id Dot(const Source& a, const Source& b, uint32_t components, uint32_t offset = 0);

    // EmitterFlow.cpp
    bool EmitFlow(const Instruction& instruction, bool& handled);
    Id Compare(uint8_t control, Id a, Id b);
    void OpenIf(Id condition);
    void Break(Id condition);

    // EmitterTexture.cpp
    bool EmitTexture(const Instruction& instruction, bool& handled);
    bool EmitPixelModel1Texture(const Instruction& instruction);
    Id Sample(uint32_t stage, Id coordinate, uint32_t kind, Id extraA, Id extraB);

    const Bytecode& m_program;
    Translation& m_out;
    SpirvWriter m_w;
    std::string m_error;
    TranslateOptions m_options;
    bool m_pixel;
    /// ps_1_1 to ps_1_4.
    bool m_pixelModel1;
    /// vs_1_1 and vs_2_0.
    bool m_typedOutputs;

    Id m_void = 0;
    Id m_bool = 0;
    Id m_float = 0;
    Id m_int = 0;
    Id m_uint = 0;
    Id m_vec2 = 0;
    Id m_vec3 = 0;
    Id m_vec4 = 0;
    Id m_ivec4 = 0;
    Id m_bvec4 = 0;
    Id m_ptrFunctionVec4 = 0;
    Id m_ptrFunctionInt = 0;
    Id m_ptrFunctionIVec4 = 0;
    Id m_ptrPushPointer = 0;
    Id m_ptrPushUint = 0;
    Id m_ptrFileVec4 = 0;
    /// The pointer to a register file.
    Id m_pushRegisterType = 0;

    Id m_main = 0;
    Id m_push = 0;
    /// Loaded once at the head of the function.
    Id m_registerFile = 0;
    /// The pointer to the bone buffer, and the number of the instance's first row in it; 0 when the program does not read it.
    Id m_boneRows = 0;
    Id m_firstBoneRow = 0;
    Id m_address = 0;
    std::vector<Id> m_interface;

    /// def, defi and defb.
    std::map<uint32_t, std::array<uint32_t, 4>> m_floatDefs;
    std::map<uint32_t, std::array<int32_t, 4>> m_intDefs;
    std::map<uint32_t, bool> m_boolDefs;

    std::map<uint32_t, Id> m_temps;
    /// v#.
    std::map<uint32_t, Declared> m_inputs;
    /// A pixel program's t#, before ps_3_0.
    std::map<uint32_t, Declared> m_texInputs;
    /// A vertex program's outputs; a pixel program's colours, by target.
    std::map<uint32_t, Declared> m_outputs;
    Id m_depthShadow = 0;
    Id m_fragCoord = 0;
    Id m_frontFacing = 0;

    std::array<Sampler, GXVK_STAGES> m_samplers{};
    /// The bindless images as 2D, cube and 3D ones.
    Id m_images[3] = {};
    Id m_imageTypes[3] = {};
    Id m_samplerArray = 0;
    /// The same images as 2D depth ones, read with a comparison.
    Id m_depthImages = 0;
    Id m_depthImageType = 0;

    std::vector<Construct> m_constructs;
    /// ps_1_1 to ps_1_3: t#.
    std::map<uint32_t, Id> m_texRegisters;
    /// Co-issue: a register's value before the pair, by RegisterKey.
    std::map<uint32_t, Id> m_snapshot;
    /// The instruction being written is the second of a pair.
    bool m_useSnapshot = false;
};

/// A register in one word: its type, then its number.
inline uint32_t RegisterKey(const Register& reg) {
    return (static_cast<uint32_t>(reg.type) << 16) | reg.number;
}

} // namespace GxVk::ShaderModel

#endif
