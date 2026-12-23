#ifndef ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_TRANSLATOR_H
#define ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_TRANSLATOR_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace GxVk {

/// Raise it with each change to the SPIR-V the translator gives: the modules kept on disk (ShaderPack.h) are made again.
constexpr uint32_t TRANSLATOR_VERSION = 6;

/**
 * A program of the game's .bls files as a SPIR-V 1.6 module for Vulkan 1.3, against Interface.h. Its entry is "main".
 */
struct Translation {
    std::vector<uint32_t> spirv;
    bool pixel = false;
    /// Vertex: the input locations read, a bit each. Pixel: the varyings.
    uint32_t inputs = 0;
    /// The texture stages sampled, a bit each; of those, the cube maps and the volume textures.
    uint32_t samplers = 0;
    uint32_t cubeSamplers = 0;
    uint32_t volumeSamplers = 0;
    /// The float registers read are c0 to c(floatRows - 1). With TranslateOptions::bones, only what is read below the bones,
    /// the register that holds BonePlaces included; what is read above them is in floatReads.
    uint32_t floatRows = 0;
    /// The ones read by their own number, a bit each; a read through an address register is not here, nor is one of the bone
    /// buffer.
    std::array<uint64_t, 4> floatReads = {};
    bool kills = false;
};

/**
 * What makes several modules of one program, so that a draw does not pay for what it does not use. A new option gets a
 * default that changes nothing and its own bits in Key.
 */
struct TranslateOptions {
    /// A pixel program ends with the alpha test of Push::fixedState[0]. Without it the GPU can test depth before the
    /// program.
    bool alphaTest = false;
    /// A vertex program clips against this many planes, the first ones after its register file, 0 to GXVK_CLIP_PLANES. A
    /// plane of zeros clips nothing.
    uint8_t clipPlanes = 0;
    /// A vertex program reads c31 to c223 from the bone buffer (Interface.h), by number or through an address register, for
    /// a draw whose instances each have a model's bones. Without it these registers are the file's, as any other draw needs:
    /// the same programs also draw with one matrix there.
    bool bones = false;

    bool operator==(const TranslateOptions&) const = default;

    /// All the options in one number, for a cache of modules: 0 when none is set.
    uint32_t Key() const { return (this->alphaTest ? 1u : 0u) | static_cast<uint32_t>(this->clipPlanes) << 1 | (this->bones ? 1u << 4 : 0u); }
};

/**
 * Translates a program from the shader model bytecode of the game's .bls files (vs_1_1 to vs_3_0, ps_1_1 to ps_3_0).
 *
 * Clip space y is turned for Vulkan; z stays in [0, 1]. The half pixel offset belongs to the viewport. Thread-safe.
 *
 * @param options  an option of the other stage is ignored
 * @return false for a program it cannot translate, with the reason in @p error
 */
bool Translate(const uint8_t* code, size_t size, const TranslateOptions& options, Translation& translation, std::string* error);

} // namespace GxVk

#endif
