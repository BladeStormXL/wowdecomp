#include "engine/graphics/textures/TextureLevels.h"
#include <algorithm>
#include <vector>
#include "engine/base/Profile.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/platform/PreciseSleep.h"

namespace {

/// What a look may take of a frame, and what the look and the changes may take together.
constexpr uint64_t LOOK_NS = 250000;
constexpr uint64_t FRAME_NS = 500000;
/// The clock is read once for so many textures.
constexpr uint32_t STRIDE = 16;
/// After its file could not be read, a texture waits this long, in milliseconds, and it is left alone after so many times.
constexpr uint32_t RETRY_MS = 60000;
constexpr uint8_t MOST_FAILURES = 4;
constexpr uint64_t RETURNS_NS = 1000000000;

/// In the order they are made: what gives memory back comes first, and the textures in use before the others.
enum QueueName : uint8_t {
    QUEUE_NONE = 0,
    QUEUE_DROPS,
    QUEUE_RETURNS,
    QUEUE_UNUSED_RETURNS,
    QUEUE_COUNT,
};

/// Textures that wait for a change. One that is destroyed or goes to another queue leaves a null.
struct Queue {
    std::vector<CTexture*> textures;
    size_t next = 0;
};

/// A texture of the look under way, null once it is destroyed, with what its CTexture held when it was looked at.
struct Seen {
    CTexture* texture = nullptr;
    uint8_t wanted = 0;
    bool left = false;
};

enum class Step { NONE, LOOK, ASK };

LevelsChoice s_choice;
Step s_step = Step::NONE;
uint32_t s_looks = 0;
/// The next texture to look at, and the bytes of those looked at.
CTexture* s_next = nullptr;
uint64_t s_filled = 0;
/// Those of LevelsChoice::Candidates, and the next one to ask for its change.
std::vector<Seen> s_seen;
size_t s_asked = 0;
Queue s_queues[QUEUE_COUNT];
uint32_t s_returns = 0;
uint64_t s_returnsNs = 0;
bool s_returned = false;

uint32_t SideOf(const CTexture& texture) {
    return std::max<uint32_t>(texture.gxWidth, texture.gxHeight) >> g_theGxDevicePtr->DeviceBaseMipLevel();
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

void Leave(CTexture& texture) {
    TextureLevels& levels = texture.levels;

    if (levels.queue != QUEUE_NONE) {
        s_queues[levels.queue].textures[levels.place] = nullptr;
        levels.queue = QUEUE_NONE;
    }
}

void Enter(CTexture& texture, QueueName name) {
    TextureLevels& levels = texture.levels;

    if (levels.queue == name) {
        return;
    }

    Leave(texture);
    levels.queue = name;
    levels.place = static_cast<uint32_t>(s_queues[name].textures.size());
    s_queues[name].textures.push_back(&texture);
}

bool CanChange(const CTexture& texture) {
    const TextureLevels& levels = texture.levels;

    if (levels.failures && (levels.failures > MOST_FAILURES || g_theGxDevicePtr->m_videoMemory.clock - levels.failed < RETRY_MS)) {
        return false;
    }

    return TextureHasLevels(texture) && !texture.m_gxTex->m_needsCreation;
}

void See(CTexture& texture) {
    const GxVideoMemory& memory = g_theGxDevicePtr->m_videoMemory;
    TextureLevels& levels = texture.levels;
    LevelsCandidate candidate;
    candidate.side = SideOf(texture);

    if (const uint32_t baseMip = g_theGxDevicePtr->DeviceBaseMipLevel(); !levels.bytes[0] || levels.baseMip != baseMip) {
        for (uint32_t dropped = 0; dropped < levels.bytes.size(); dropped++) {
            levels.bytes[dropped] = TextureCalcGxTexSize(texture.gxTexFormat, texture.gxWidth >> dropped, texture.gxHeight >> dropped, GxTex_LinearMipNearest);
        }

        levels.baseMip = baseMip;
    }

    candidate.bytes = levels.bytes;
    candidate.idle = g_theGxDevicePtr->TexIdleTime(texture.m_gxTex);
    candidate.unused = LevelsChoice::IsUnused(candidate.idle, levels.patience, memory.used > memory.budget);
    candidate.lacks = texture.m_gxTex->m_droppedLevels;
    s_filled += candidate.bytes[std::min<size_t>(candidate.lacks, candidate.bytes.size() - 1)];
    levels.candidate = static_cast<uint32_t>(s_seen.size());
    s_seen.push_back({ &texture, levels.wanted, levels.left != 0 });
    s_choice.Add(candidate);
}

/**
 * Tells a texture what it should lack, and has it wait for the change.
 */
void Ask(CTexture& texture, const LevelsCandidate& candidate, uint32_t clock) {
    if (!CanChange(texture)) {
        return;
    }

    TextureLevels& levels = texture.levels;
    const uint32_t has = texture.m_gxTex->m_droppedLevels;
    levels.wanted = candidate.wanted;

    if (candidate.unused && candidate.wanted > has) {
        levels.left = clock;
    } else if (levels.left && !candidate.unused) {
        if (clock - levels.left < LevelsChoice::SOON_MS) {
            levels.patience = std::min<uint8_t>(levels.patience + 1, LevelsChoice::MOST_PATIENCE);
        }

        levels.left = 0;
    }

    if (candidate.wanted == has || levels.read) {
        Leave(texture);
    } else {
        Enter(texture, candidate.wanted > has ? QUEUE_DROPS : candidate.unused ? QUEUE_UNUSED_RETURNS : QUEUE_RETURNS);
    }
}

/**
 * Goes on with the look under way, until a moment of OsGetTimeNs.
 */
void Look(uint64_t end) {
    const GxVideoMemory& memory = g_theGxDevicePtr->m_videoMemory;
    uint32_t count = 0;

    while (s_step == Step::LOOK) {
        if (++count % STRIDE == 0 && OsGetTimeNs() >= end) {
            return;
        }

        if (CTexture* texture = s_next) {
            s_next = texture->link.Next();

            if (CanChange(*texture)) {
                See(*texture);
            }

            continue;
        }

        s_choice.Choose(Room(memory, memory.textures - std::min(memory.textures, s_filled)), memory.clock, memory.hasFocus);
        s_step = Step::ASK;
        s_asked = 0;
    }

    for (const auto candidates = s_choice.Candidates(); s_asked < s_seen.size(); s_asked++) {
        const Seen& seen = s_seen[s_asked];
        const LevelsCandidate& candidate = candidates[s_asked];

        // Those that stay as they are do not have their memory read again.
        if (!seen.texture || (candidate.wanted == candidate.lacks && candidate.wanted == seen.wanted && (!seen.left || candidate.unused))) {
            continue;
        }

        if (++count % STRIDE == 0 && OsGetTimeNs() >= end) {
            return;
        }

        Ask(*seen.texture, candidate, memory.clock);
    }

    s_step = Step::NONE;
}

/**
 * There is room for everything, and nothing lacks levels: ends the look under way and the changes that wait.
 */
void Rest(uint32_t clock) {
    s_step = Step::NONE;
    s_choice.Begin();
    s_choice.ChooseAll(clock);

    for (Queue& queue : s_queues) {
        for (; queue.next < queue.textures.size(); queue.next++) {
            if (CTexture* texture = queue.textures[queue.next]) {
                texture->levels.wanted = 0;
                texture->levels.queue = QUEUE_NONE;
            }
        }

        queue = Queue();
    }
}

/**
 * Makes the changes of a queue, until one has to wait.
 *
 * @param change  returns false when the texture has to wait
 * @return whether none is left
 */
template<typename Change>
bool Make(QueueName name, uint64_t end, Change&& change) {
    Queue& queue = s_queues[name];

    for (; queue.next < queue.textures.size(); queue.next++) {
        CTexture* texture = queue.textures[queue.next];

        if (!texture) {
            continue;
        }

        const uint32_t has = texture->m_gxTex ? texture->m_gxTex->m_droppedLevels : texture->levels.wanted;

        // One that changed since is looked at again.
        if (texture->levels.wanted != has && (texture->levels.wanted > has) == (name == QUEUE_DROPS) && (OsGetTimeNs() >= end || !change(texture))) {
            return false;
        }

        texture->levels.queue = QUEUE_NONE;
    }

    queue.textures.clear();
    queue.next = 0;
    return true;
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
    const uint64_t start = OsGetTimeNs();

    if (s_returned && start - s_returnsNs >= RETURNS_NS) {
        s_returned = false;
        s_returnsNs = start;
        s_returns++;
    }

    if (memory.looks != s_looks && s_step == Step::NONE) {
        s_looks = memory.looks;

        if (!memory.isShort && !memory.lacking) {
            Rest(memory.clock);
            return;
        }

        s_step = Step::LOOK;
        s_next = first;
        s_filled = 0;
        s_seen.clear();
        s_choice.Begin();
    }

    if (s_step != Step::NONE) {
        Look(start + LOOK_NS);
    }

    const auto drop = [](CTexture* texture) {
        g_theGxDevicePtr->TexSetDroppedLevels(texture->m_gxTex, texture->levels.wanted);
        return true;
    };

    const uint64_t end = start + FRAME_NS;

    if (Make(QUEUE_DROPS, end, drop) && Make(QUEUE_RETURNS, end, TextureReadLevels)) {
        Make(QUEUE_UNUSED_RETURNS, end, TextureReadLevels);
    }
}

uint32_t TextureLevelsOfNew(CTexture& texture) {
    texture.levels.failures = 0;
    texture.levels.bytes = {};
    texture.levels.wanted = static_cast<uint8_t>(TextureHasLevels(texture) ? s_choice.LevelsOf(SideOf(texture)) : 0);
    return texture.levels.wanted;
}

void TextureLevelsFailed(CTexture& texture) {
    texture.levels.failures = std::min<uint8_t>(texture.levels.failures + 1, MOST_FAILURES + 1);
    texture.levels.failed = g_theGxDevicePtr->m_videoMemory.clock;
}

void TextureLevelsReturned(CTexture& texture) {
    texture.levels.failures = 0;
    s_returned = true;
}

uint32_t TextureLevelsReturns() {
    return s_returns;
}

void TextureLevelsForget(CTexture* texture) {
    Leave(*texture);

    if (s_next == texture) {
        s_next = texture->link.Next();
    }

    if (texture->levels.candidate < s_seen.size() && s_seen[texture->levels.candidate].texture == texture) {
        s_seen[texture->levels.candidate].texture = nullptr;
    }
}
