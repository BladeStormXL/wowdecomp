#include "engine/graphics/textures/TextureLevels.h"
#include <algorithm>
#include <limits>
#include <vector>
#include "engine/base/Profile.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/platform/PreciseSleep.h"

namespace {

/// The largest side a texture keeps in any case: what it is drawn with until the others are back.
constexpr uint32_t KEPT_SIDE = 64;
constexpr uint32_t NO_LIMIT = std::numeric_limits<uint32_t>::max();
/// Without use for this long, in milliseconds, a texture may leave.
constexpr uint32_t UNUSED_MS = 10000;
/// Back within this time, it left too early.
constexpr uint32_t SOON_MS = 60000;
constexpr uint8_t MOST_PATIENCE = 4;
/// What the changes may take of a frame.
constexpr uint64_t FRAME_NS = 500000;

struct Candidate {
    CTexture* texture = nullptr;
    /// Its largest side with all its levels.
    uint32_t side = 0;
    uint32_t idle = 0;
    bool unused = false;
    uint32_t wanted = 0;
};

/// The largest side the textures in use share.
uint32_t s_limit = NO_LIMIT;
/// When it last went up and down (GxVideoMemory::clock), and how long it then stays down: twice as long each time it had gone up too early.
uint32_t s_raised = 0;
uint32_t s_lowered = 0;
uint32_t s_wait = 0;
uint32_t s_looks = 0;
std::vector<CTexture*> s_changes;

uint32_t SideOf(const CTexture& texture) {
    return std::max<uint32_t>(texture.gxWidth, texture.gxHeight) >> g_theGxDevicePtr->DeviceBaseMipLevel();
}

uint32_t LevelsAbove(uint32_t side, uint32_t limit) {
    uint32_t levels = 0;

    while (side >> levels > limit) {
        levels++;
    }

    return levels;
}

uint64_t BytesWithout(const CTexture& texture, uint32_t levels) {
    return TextureCalcGxTexSize(texture.gxTexFormat, texture.gxWidth >> levels, texture.gxHeight >> levels, GxTex_LinearMipNearest);
}

/**
 * The bytes the textures may fill: nine tenths of the budget, without what is not a texture. A part stays free for the blocks of
 * memory that are never full and the empty one the allocator keeps.
 */
uint64_t Room(const GxVideoMemory& memory, uint64_t others) {
    const uint64_t all = memory.budget / 10 * 9;
    const uint64_t spare = std::min(memory.textureBlockSize * 2, memory.budget / 16);
    const uint64_t taken = memory.used - std::min(memory.used, memory.textureBlocks) + spare + others;
    return all - std::min(all, taken);
}

void SetLimit(uint32_t limit, uint32_t clock) {
    if (limit < s_limit) {
        if (clock - s_raised < SOON_MS) {
            s_wait = std::clamp(s_wait * 2, UNUSED_MS, SOON_MS);
        } else if (clock - s_lowered > SOON_MS) {
            s_wait = 0;
        }

        // It counts once, however many steps follow.
        s_raised = clock - SOON_MS;
        s_lowered = clock;
    } else if (limit > s_limit) {
        s_raised = clock;
    }

    s_limit = limit;
}

/**
 * Chooses the largest side of the textures in use, and which of the unused ones stay whole.
 */
void Choose(std::vector<Candidate>& candidates, uint64_t room, uint32_t clock) {
    // A larger limit has to leave a part of the room free, or it would be lowered again at once.
    const uint64_t easy = room / 10 * 9;
    uint64_t whole = 0;
    uint32_t largest = KEPT_SIDE;

    for (const Candidate& candidate : candidates) {
        whole += BytesWithout(*candidate.texture, 0);
        largest = std::max(largest, candidate.side);
    }

    if (whole <= easy) {
        SetLimit(NO_LIMIT, clock);
        return;
    }

    const auto needed = [&](uint32_t limit) {
        uint64_t bytes = 0;

        for (const Candidate& candidate : candidates) {
            bytes += BytesWithout(*candidate.texture, LevelsAbove(candidate.side, candidate.unused ? KEPT_SIDE : limit));
        }

        return bytes;
    };

    uint32_t limit = clock - s_lowered < s_wait ? std::min(largest, s_limit) : largest;

    while (limit > KEPT_SIDE && needed(limit) > (limit > s_limit ? easy : room)) {
        limit = std::max(limit / 2, KEPT_SIDE);
    }

    SetLimit(limit == largest ? NO_LIMIT : limit, clock);
    uint64_t bytes = needed(limit);
    std::ranges::sort(candidates, {}, &Candidate::idle);

    for (Candidate& candidate : candidates) {
        const CTexture& texture = *candidate.texture;
        candidate.wanted = LevelsAbove(candidate.side, limit);

        if (!candidate.unused) {
            continue;
        }

        // What left stays away until it is used. The rest leaves in the order of its last use.
        const uint32_t kept = LevelsAbove(candidate.side, KEPT_SIDE);
        const uint64_t more = BytesWithout(texture, candidate.wanted) - BytesWithout(texture, kept);

        if (texture.m_gxTex->m_droppedLevels > candidate.wanted || bytes + more > room) {
            candidate.wanted = kept;
        } else {
            bytes += more;
        }
    }
}

/**
 * Puts a texture in the list of the changes when it does not have what it should.
 */
void Want(const Candidate& candidate, uint32_t clock) {
    CTexture* texture = candidate.texture;
    TextureLevels& levels = texture->levels;
    const uint32_t has = texture->m_gxTex->m_droppedLevels;
    levels.wanted = static_cast<uint8_t>(candidate.wanted);

    if (candidate.unused && candidate.wanted > has) {
        levels.left = clock;
    } else if (levels.left && !candidate.unused) {
        if (clock - levels.left < SOON_MS) {
            levels.patience = std::min<uint8_t>(levels.patience + 1, MOST_PATIENCE);
        }

        levels.left = 0;
    }

    if (candidate.wanted != has && !levels.waits && !levels.read) {
        levels.waits = true;
        s_changes.push_back(texture);
    }
}

void ChooseAll(CTexture* first, const GxVideoMemory& memory) {
    std::vector<Candidate> candidates;
    uint64_t filled = 0;
    bool lacks = false;

    for (CTexture* texture = first; texture; texture = texture->link.Next()) {
        if (!TextureHasLevels(*texture) || texture->m_gxTex->m_needsCreation || texture->levels.lost) {
            continue;
        }

        const uint32_t idle = g_theGxDevicePtr->TexIdleTime(texture->m_gxTex);
        candidates.push_back({ texture, SideOf(*texture), idle, idle > UNUSED_MS << texture->levels.patience });
        filled += BytesWithout(*texture, texture->m_gxTex->m_droppedLevels);
        lacks |= texture->m_gxTex->m_droppedLevels != 0;
    }

    if (!memory.isShort && !lacks) {
        SetLimit(NO_LIMIT, memory.clock);
        return;
    }

    Choose(candidates, Room(memory, memory.textures - std::min(memory.textures, filled)), memory.clock);

    for (const Candidate& candidate : candidates) {
        Want(candidate, memory.clock);
    }
}

/**
 * Makes the changes of one kind, until one has to wait.
 *
 * @param leaves  those of the textures that lose levels, or of those that get some back
 * @param change  returns false when the texture has to wait
 * @return whether none is left
 */
template<typename Change>
bool Make(bool leaves, uint64_t end, Change&& change) {
    bool all = true;

    std::erase_if(s_changes, [&](CTexture* texture) {
        const uint32_t has = texture->m_gxTex ? texture->m_gxTex->m_droppedLevels : texture->levels.wanted;

        if (texture->levels.wanted != has) {
            if ((texture->levels.wanted > has) != leaves) {
                return false;
            }

            all = all && OsGetTimeNs() < end && change(texture);

            if (!all) {
                return false;
            }
        }

        texture->levels.waits = false;
        return true;
    });

    return all;
}

} // namespace

bool TextureHasLevels(const CTexture& texture) {
    const CGxTex* image = texture.m_gxTex;
    return image && !texture.atlas && image->m_target == GxTex_2d && image->m_userFunc == UpdateBlpTextureAsync && image->m_userArg == &texture && image->m_flags.m_filter > GxTex_Linear
        && !image->m_flags.m_generateMipMaps && !image->m_flags.m_forceMipTracking;
}

void TextureLevelsUpdate(CTexture* first) {
    PROFILE_ZONE_N("Texture levels");
    const GxVideoMemory& memory = g_theGxDevicePtr->m_videoMemory;

    if (memory.looks != s_looks) {
        s_looks = memory.looks;
        ChooseAll(first, memory);
    }

    if (s_changes.empty()) {
        return;
    }

    // First what gives memory back.
    const uint64_t end = OsGetTimeNs() + FRAME_NS;
    const auto drop = [](CTexture* texture) {
        g_theGxDevicePtr->TexSetDroppedLevels(texture->m_gxTex, texture->levels.wanted);
        return true;
    };

    if (Make(true, end, drop)) {
        Make(false, end, TextureReadLevels);
    }
}

uint32_t TextureLevelsOfNew(const CTexture& texture) {
    return s_limit != NO_LIMIT && TextureHasLevels(texture) ? LevelsAbove(SideOf(texture), s_limit) : 0;
}

void TextureLevelsForget(CTexture* texture) {
    if (texture->levels.waits) {
        std::erase(s_changes, texture);
        texture->levels.waits = false;
    }
}
