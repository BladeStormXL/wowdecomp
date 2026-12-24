#pragma once

#include <array>
#include <cstdint>
#include "engine/graphics/textures/LevelsChoice.h"

class CAsyncObject;
class CTexture;

// While video memory is short, textures go without their largest levels (LevelsChoice). The levels come back from their files when
// they are used again, or when there is room. What holds a texture sees none of it: its CGxTex and its number stay.

/**
 * How many of its largest levels a texture may lack.
 */
struct TextureLevels {
    /// What it should lack now.
    uint8_t wanted = 0;
    /// How many times it came back soon after it had left: each one doubles the time without use before it leaves again.
    uint8_t patience = 0;
    /// How many times in a row its file could not be read, and GxVideoMemory::clock at the last one.
    uint8_t failures = 0;
    uint32_t failed = 0;
    /// The queue of the changes to make it waits in, from 1, or 0, and its place there.
    uint8_t queue = 0;
    uint32_t place = 0;
    /// Its place among those of the look under way.
    uint32_t candidate = 0;
    /// GxVideoMemory::clock when it last left for want of use, or 0.
    uint32_t left = 0;
    /// LevelsCandidate::bytes, as they are with this base mip level; nothing in [0] before they are known.
    uint32_t baseMip = 0;
    std::array<uint32_t, LevelsCandidate::MOST_DROPPED + 1> bytes = {};
    /// The read under way of the levels that come back.
    CAsyncObject* read = nullptr;
};

/**
 * Whether a texture can lack levels: it comes from a file, with levels.
 */
bool TextureHasLevels(const CTexture& texture);
/**
 * Once a frame: chooses what each texture should lack after each look at the memory, and makes some of the changes. Both are spread
 * over as many frames as they need, and nothing is looked at while there is memory and no texture lacks levels.
 *
 * @param first  of the list of all the textures, linked by CTexture::link; new ones are added at its end
 */
void TextureLevelsUpdate(CTexture* first);
/**
 * A texture gets its first image, or another file: forgets what was known of the one before.
 *
 * @return how many levels the new image should lack
 */
uint32_t TextureLevelsOfNew(CTexture& texture);
/**
 * The levels of a texture could not be read. It keeps those it has, and they are asked for again later, a few times.
 */
void TextureLevelsFailed(CTexture& texture);
/**
 * The levels of a texture came back.
 */
void TextureLevelsReturned(CTexture& texture);
/**
 * How many times textures got levels back, those of one second together: what was drawn once with a texture that lacked some, and is
 * kept, has to be drawn again.
 */
uint32_t TextureLevelsReturns();
/**
 * Forgets a texture that is destroyed.
 */
void TextureLevelsForget(CTexture* texture);
