#include "game/world/terrain/FarGround.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/math/C3Vector.h"
#include "game/world/World.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/visibility/PlaceFogDraw.h"

namespace {

using Block = FVBBList::Block;

constexpr float CELL = 33.333332f;
/// One step of a colour on the screen.
constexpr float STEP = 1.0f / 255.0f;
/// From here on a change is made up for: about one step once it is rounded.
constexpr float SHOWS = 0.75f * STEP;
/// From here on it is made up for in the same frame.
constexpr float SHOWS_WELL = 3.0f * STEP;
/// The most areas made again in a frame, without those of SHOWS_WELL.
constexpr size_t MOST_WAITING = 8;
/// The corners, the middles of the sides and the middle.
constexpr uint32_t LOOKS_PER_AXIS = 3;
constexpr uint32_t LOOKS = LOOKS_PER_AXIS * LOOKS_PER_AXIS;
static_assert(std::tuple_size_v<decltype(Block::m_looks)> == LOOKS + 2);
constexpr uint32_t AREAS_PER_JOB = 8;

struct Look {
    CMapAreaLow* area;
    float change;
    /// The change is there and may not wait.
    bool isJump;
    decltype(Block::m_looks) colours;
};

std::vector<Look> s_looks;
std::vector<Look*> s_redone;
std::vector<FarGround::Colours> s_colours;

C3Vector PlaceOf(const CMapAreaLow& area, uint32_t vertex) {
    // The corners of the cells come first, then their middles.
    const bool isMiddle = vertex >= LOW_DETAIL_OUTER_VERTEX_COUNT;
    const uint32_t perRow = isMiddle ? LOW_DETAIL_CELLS_PER_AXIS : LOW_DETAIL_OUTER_VERTICES_PER_AXIS;
    const uint32_t number = isMiddle ? vertex - LOW_DETAIL_OUTER_VERTEX_COUNT : vertex;
    const float from = isMiddle ? 0.5f : 0.0f;
    return C3Vector(area.topLeft.x - (static_cast<float>(number / perRow) + from) * CELL, area.topLeft.y - (static_cast<float>(number % perRow) + from) * CELL, area.heights[vertex]);
}

float Change(const C3Vector& a, const C3Vector& b) {
    return std::max({ std::fabs(a.x - b.x), std::fabs(a.y - b.y), std::fabs(a.z - b.z) });
}

/// @param block  has the lowest and the highest vertex
void FindLooks(const CMapAreaLow& area, const Block& block, decltype(Block::m_looks)& colours) {
    constexpr uint32_t BETWEEN = LOW_DETAIL_CELLS_PER_AXIS / (LOOKS_PER_AXIS - 1);

    for (uint32_t i = 0; i < LOOKS; i++) {
        colours[i] = PlaceFogDraw::FarTone(PlaceOf(area, (i / LOOKS_PER_AXIS * LOW_DETAIL_OUTER_VERTICES_PER_AXIS + i % LOOKS_PER_AXIS) * BETWEEN));
    }

    colours[LOOKS] = PlaceFogDraw::FarTone(PlaceOf(area, block.m_lowest));
    colours[LOOKS + 1] = PlaceFogDraw::FarTone(PlaceOf(area, block.m_highest));
}

void LookAt(Look& look) {
    Block& block = *look.area->block;
    const bool isMade = block.m_isFogged && block.m_buf->m_hasData && block.m_buf->m_valid;

    if (!isMade) {
        const int16_t* const heights = look.area->heights;
        const auto [lowest, highest] = std::minmax_element(heights, heights + LOW_DETAIL_VERTEX_COUNT);
        block.m_lowest = static_cast<uint32_t>(lowest - heights);
        block.m_highest = static_cast<uint32_t>(highest - heights);
    }

    FindLooks(*look.area, block, look.colours);
    look.change = isMade ? 0.0f : std::numeric_limits<float>::max();

    for (size_t i = 0; isMade && i < look.colours.size(); i++) {
        look.change = std::max(look.change, Change(look.colours[i], block.m_looks[i]));
    }

    look.isJump = look.change >= SHOWS_WELL;

    if (isMade) {
        look.change = std::max(look.change, HeightChange(block.m_heights, PlaceFogDraw::Heights(), look.area->heights[block.m_lowest], look.area->heights[block.m_highest]));
    }
}

} // namespace

void FarGround::FindColours(const CMapAreaLow& area, Colours& colours) {
    for (uint32_t i = 0; i < colours.size(); i++) {
        colours[i] = PlaceFogDraw::FarColour(PlaceOf(area, i));
    }
}

void FarGround::Update(std::span<CMapAreaLow* const> areas) {
    s_looks.clear();
    s_redone.clear();

    for (CMapAreaLow* const area : areas) {
        if (static_cast<int32_t>(area->indexCount) <= 0) {
            continue;
        }

        if (!area->block) {
            CMap::s_vbbList.AcquireBlock(&area->block);
        }

        // One without a block is made for each draw.
        if (area->block) {
            // Said now, or the next area could take it.
            area->block->m_lastUsedFrame = CWorld::frameCnt;
            s_looks.push_back({ area });
        }
    }

    Jobs::For(static_cast<uint32_t>(s_looks.size()), AREAS_PER_JOB, [](uint32_t begin, uint32_t end) { std::ranges::for_each(std::span(s_looks).subspan(begin, end - begin), LookAt); });

    for (Look& look : s_looks) {
        if (look.change >= SHOWS) {
            s_redone.push_back(&look);
        }
    }

    std::ranges::sort(s_redone, [](const Look* a, const Look* b) { return a->isJump != b->isJump ? a->isJump : a->change > b->change; });
    const size_t atOnce = std::ranges::count_if(s_redone, &Look::isJump);
    s_redone.resize(std::min(s_redone.size(), std::max(atOnce, MOST_WAITING)));
    s_colours.resize(std::max(s_colours.size(), s_redone.size()));
    Jobs::For(static_cast<uint32_t>(s_redone.size()), 1, [](uint32_t begin, uint32_t end) {
        for (uint32_t i = begin; i < end; i++) {
            FarGround::FindColours(*s_redone[i]->area, s_colours[i]);
        }
    });

    for (size_t i = 0; i < s_redone.size(); i++) {
        Look& look = *s_redone[i];
        Block& block = *look.area->block;
        CMap::BuildLowDetailGridVertices(look.area, block.m_buf, &s_colours[i]);
        block.m_isFogged = true;
        block.m_looks = look.colours;
        block.m_heights = PlaceFogDraw::Heights();
    }
}
