// The pixel half of the fixed function pipeline: the texture stages, specular add, fog and alpha test.

// The point's own coordinate (Vulkan's PointCoord, (0, 0) at the top left):
// DXC names no attribute for it, so it is declared through SPIR-V's own numbers.
[[vk::ext_builtin_input(16 /* PointCoord */)]] static const float2 g_pointCoord;

struct FixedPsInput {
    // Colors are taken at the centroid, as in the translated programs.
    [[vk::location(GXVK_VARYING_COLOR0)]] centroid float4 color0 : COLOR0;
    [[vk::location(GXVK_VARYING_COLOR0 + 1)]] centroid float4 color1 : COLOR1;
    [[vk::location(GXVK_VARYING_TEXCOORD0)]] float4 texcoord[GXVK_FIXED_STAGES] : TEXCOORD0;
    [[vk::location(GXVK_VARYING_FOG)]] float4 fog : FOG;
};

// What an argument can name, for one stage.
struct StageInputs {
    float4 diffuse;
    float4 specular;
    float4 current;
    float4 temp;
    float4 sampled;
    float4 factor;
    float4 constant;
};

// Whether an operation word reads @p source through one of the arguments its operation uses. A stage
// samples its texture, and reads the pixel block, only when it must: an unread stage may name no texture.
bool OperationReads(uint word, uint source) {
    const uint op = word & GXVK_FIXED_OP_MASK;

    if (op <= GXVK_OP_DISABLE) {
        return false;
    }

    const bool arg1 = Field(word, GXVK_FIXED_ARG1_SHIFT, 7) == source;
    const bool arg2 = op != GXVK_OP_SELECTARG1 && Field(word, GXVK_FIXED_ARG2_SHIFT, 7) == source;
    const bool arg0 = (op == GXVK_OP_MULTIPLYADD || op == GXVK_OP_LERP) && Field(word, GXVK_FIXED_ARG0_SHIFT, 7) == source;
    return arg1 || arg2 || arg0;
}

bool StageReadsTexture(uint word) {
    const uint op = word & GXVK_FIXED_OP_MASK;
    return OperationReads(word, GXVK_ARG_TEXTURE) || op == GXVK_OP_BLENDTEXTUREALPHA || op == GXVK_OP_BLENDTEXTUREALPHAPM;
}

bool StageReadsFactor(uint word) {
    return OperationReads(word, GXVK_ARG_TFACTOR) || (word & GXVK_FIXED_OP_MASK) == GXVK_OP_BLENDFACTORALPHA;
}

float4 SampleStage(uint s, float4 coordinate, uint colorWord, uint alphaWord) {
    const uint count = Field(alphaWord, GXVK_FIXED_TRANSFORM_COUNT_SHIFT, 7);

    // A projected coordinate is divided by the last of the count components.
    if (Has(alphaWord, GXVK_FIXED_PROJECTED) && count >= 2) {
        coordinate /= count == 2 ? coordinate.y : count == 3 ? coordinate.z : coordinate.w;
    }

    const uint slots = g_push.stages[s];
    const uint image = slots & 0xFFFF;
    const SamplerState state = g_samplers[(slots & ~GXVK_STAGE_COMPARE) >> GXVK_STAGE_SAMPLER_SHIFT];
    const uint type = Field(colorWord, GXVK_FIXED_TEXTURE_TYPE_SHIFT, 3);

    if (type == GXVK_FIXED_TEXTURE_CUBE) {
        return g_imagesCube[image].Sample(state, coordinate.xyz);
    }

    if (type == GXVK_FIXED_TEXTURE_3D) {
        return g_images3d[image].Sample(state, coordinate.xyz);
    }

    return g_images2d[image].Sample(state, coordinate.xy);
}

float4 Argument(uint arg, StageInputs inputs) {
    // In the order of GXVK_ARG_*.
    const float4 sources[7] = { inputs.diffuse, inputs.current, inputs.sampled, inputs.factor, inputs.specular, inputs.temp, inputs.constant };
    float4 value = sources[min(arg & 7, 6)];
    value = Has(arg, GXVK_ARG_ALPHAREPLICATE) ? value.aaaa : value;
    return Has(arg, GXVK_ARG_COMPLEMENT) ? 1.0 - value : value;
}

// One operation on the word's three arguments. A switch, one line per operation as the description
// lists them: a table of coefficients would hide the blends by alpha and the dot product.
float4 Operate(uint word, StageInputs inputs) {
    const float4 a1 = Argument(Field(word, GXVK_FIXED_ARG1_SHIFT, GXVK_FIXED_ARG_MASK), inputs);
    const float4 a2 = Argument(Field(word, GXVK_FIXED_ARG2_SHIFT, GXVK_FIXED_ARG_MASK), inputs);
    const float4 a0 = Argument(Field(word, GXVK_FIXED_ARG0_SHIFT, GXVK_FIXED_ARG_MASK), inputs);

    switch (word & GXVK_FIXED_OP_MASK) {
        case GXVK_OP_SELECTARG2: return a2;
        case GXVK_OP_MODULATE: return a1 * a2;
        case GXVK_OP_MODULATE2X: return 2.0 * a1 * a2;
        case GXVK_OP_MODULATE4X: return 4.0 * a1 * a2;
        case GXVK_OP_ADD: return a1 + a2;
        case GXVK_OP_ADDSIGNED: return a1 + a2 - 0.5;
        case GXVK_OP_ADDSIGNED2X: return 2.0 * (a1 + a2 - 0.5);
        case GXVK_OP_SUBTRACT: return a1 - a2;
        case GXVK_OP_ADDSMOOTH: return a1 + a2 - a1 * a2;
        case GXVK_OP_BLENDDIFFUSEALPHA: return lerp(a2, a1, inputs.diffuse.a);
        case GXVK_OP_BLENDTEXTUREALPHA: return lerp(a2, a1, inputs.sampled.a);
        case GXVK_OP_BLENDFACTORALPHA: return lerp(a2, a1, inputs.factor.a);
        case GXVK_OP_BLENDTEXTUREALPHAPM: return a1 + a2 * (1.0 - inputs.sampled.a);
        case GXVK_OP_BLENDCURRENTALPHA: return lerp(a2, a1, inputs.current.a);
        case GXVK_OP_MODULATEALPHA_ADDCOLOR: return a1 + a1.a * a2;
        case GXVK_OP_MODULATECOLOR_ADDALPHA: return a1 * a2 + a1.a;
        case GXVK_OP_MODULATEINVALPHA_ADDCOLOR: return (1.0 - a1.a) * a2 + a1;
        case GXVK_OP_MODULATEINVCOLOR_ADDALPHA: return (1.0 - a1) * a2 + a1.a;
        case GXVK_OP_DOTPRODUCT3: return (4.0 * dot(a1.rgb - 0.5, a2.rgb - 0.5)).xxxx;
        case GXVK_OP_MULTIPLYADD: return a0 + a1 * a2;
        case GXVK_OP_LERP: return lerp(a2, a1, a0);
        default: return a1; // GXVK_OP_SELECTARG1
    }
}

// Stage s: fetch what its arguments read, then its colour and alpha operations, into CURRENT or TEMP.
void RunStage(uint s, FixedPsInput input, bool sprite, uint64_t block, inout StageInputs inputs) {
    const uint colorWord = StageColorWord(s);
    const uint alphaWord = StageAlphaWord(s);
    const bool alphaOn = (alphaWord & GXVK_FIXED_OP_MASK) > GXVK_OP_DISABLE;

    if (StageReadsTexture(colorWord) || (alphaOn && StageReadsTexture(alphaWord))) {
        inputs.sampled = SampleStage(s, sprite ? float4(g_pointCoord, 0.0, 1.0) : input.texcoord[s], colorWord, alphaWord);
    }

    if (StageReadsFactor(colorWord) || (alphaOn && StageReadsFactor(alphaWord))) {
        inputs.factor = Load4(block, GXVK_FP_TFACTOR);
    }

    if (OperationReads(colorWord, GXVK_ARG_CONSTANT) || (alphaOn && OperationReads(alphaWord, GXVK_ARG_CONSTANT))) {
        inputs.constant = Load4(block, GXVK_FP_CONSTANT + 16 * s);
    }

    float4 result = Operate(colorWord, inputs);

    // GXVK_OP_DOTPRODUCT3 writes its sum to alpha too, whatever the alpha operation.
    if ((colorWord & GXVK_FIXED_OP_MASK) != GXVK_OP_DOTPRODUCT3) {
        result.a = alphaOn ? Operate(alphaWord, inputs).a : inputs.current.a;
    }

    // Each stage's result is clamped, as the fixed hardware's registers were.
    result = saturate(result);

    if (Has(colorWord, GXVK_FIXED_RESULT_TEMP)) {
        inputs.temp = result;
    } else {
        inputs.current = result;
    }
}

// The function is a mask of the outcomes that pass (GXVK_COMPARE_*).
bool AlphaPasses(uint pixelWord, float alpha) {
    const uint func = Field(pixelWord, GXVK_FIXED_ALPHA_FUNC_SHIFT, 7);
    const uint reference = Field(pixelWord, GXVK_FIXED_ALPHA_REF_SHIFT, 0xFF);
    const uint value = (uint)round(saturate(alpha) * 255.0);
    const uint outcome = value < reference ? 1u : value == reference ? 2u : 4u;
    return Has(func, outcome);
}

float4 FixedPs(FixedPsInput input) : SV_Target0 {
    const uint pixelWord = KeyWord(GXVK_FIXED_WORD_PIXEL);
    const uint64_t block = g_push.pixelRegisters;

    StageInputs inputs;
    inputs.diffuse = input.color0;
    inputs.specular = input.color1;
    inputs.current = input.color0;
    inputs.temp = float4(0.0, 0.0, 0.0, 0.0);
    inputs.sampled = float4(0.0, 0.0, 0.0, 0.0);
    inputs.factor = float4(0.0, 0.0, 0.0, 0.0);
    inputs.constant = float4(0.0, 0.0, 0.0, 0.0);

    // A disabled colour operation ends the chain: the stages after it are not run.
    [unroll]
    for (uint s = 0; s < GXVK_FIXED_STAGES; s++) {
        if ((StageColorWord(s) & GXVK_FIXED_OP_MASK) <= GXVK_OP_DISABLE) {
            break;
        }

        RunStage(s, input, Has(pixelWord, GXVK_FIXED_POINT_SPRITE), block, inputs);
    }

    float4 color = inputs.current;

    if (Has(pixelWord, GXVK_FIXED_SPECULAR_ADD)) {
        color.rgb = saturate(color.rgb + input.color1.rgb);
    }

    if (Has(pixelWord, GXVK_FIXED_FOG)) {
        color.rgb = lerp(Load4(block, GXVK_FP_FOG_COLOR).rgb, color.rgb, saturate(input.fog.x));
    }

    if (Has(pixelWord, GXVK_FIXED_ALPHA_TEST) && !AlphaPasses(pixelWord, color.a)) {
        discard;
    }

    return color;
}
