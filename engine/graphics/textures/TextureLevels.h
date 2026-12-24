#pragma once

#include <cstdint>

class CAsyncObject;
class CTexture;

// While video memory is short, textures go without their largest levels: first those no draw has used for a while, down to their
// smallest levels, then those in use, down to a size they all share. The levels come back from their files when they are used again, or
// when there is room. What holds a texture sees none of it: its CGxTex and its number stay.

/**
 * How many of its largest levels a texture may lack.
 */
struct TextureLevels {
    /// What it should lack now.
    uint8_t wanted = 0;
    /// How many times it came back soon after it had left: each one doubles the time without use before it leaves again.
    uint8_t patience = 0;
    /// Its file cannot be read any more.
    bool lost = false;
    /// It waits in the list of the changes to make.
    bool waits = false;
    /// GxVideoMemory::clock when it last left for want of use, or 0.
    uint32_t left = 0;
    /// The read under way of the levels that come back.
    CAsyncObject* read = nullptr;
};

/**
 * Whether a texture can lack levels: it comes from a file, with levels.
 */
bool TextureHasLevels(const CTexture& texture);
/**
 * Once a frame: chooses what each texture should lack after each look at the memory, and makes some of the changes.
 *
 * @param first  of the list of all the textures, linked by CTexture::link
 */
void TextureLevelsUpdate(CTexture* first);
/**
 * What a texture that gets its first image now should lack.
 */
uint32_t TextureLevelsOfNew(const CTexture& texture);
/**
 * Forgets a texture that is destroyed.
 */
void TextureLevelsForget(CTexture* texture);
