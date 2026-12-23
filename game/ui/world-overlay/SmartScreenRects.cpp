#include "game/ui/world-overlay/SmartScreenRect.h"
#include <new>
#include <typeinfo>
#include "engine/math/cmath.h"
#include "engine/base/Coordinate.h"
#include "engine/ui/frames/CLayoutFrame.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CRect.h"
#include <cmath>

enum SCREENRECT_CLAMP_FLAGS : uint32_t {
    SRECTCLAMP_NONE = 0,
    SRECTCLAMP_LEFT = 1,
    SRECTCLAMP_RIGHT = 2,
    SRECTCLAMP_TOP = 4,
    SRECTCLAMP_BOTTOM = 8,
    HORZ_FLAGS = 3,
    VERT_FLAGS = 12,
};

struct BFSNODE : public TSLinkedNode<BFSNODE> {
    CRect m_rect;
    TEST_DIRECTION m_dontTestDirection; // Skip this direction; TEST_INVALID excludes none.

    BFSNODE();
};

static CRect SmartScreenRectMoveUp(SCREENRECTGRIDS grid, CRect rect);
static CRect SmartScreenRectMoveLeft(SCREENRECTGRIDS grid, CRect rect);
static CRect SmartScreenRectMoveRight(SCREENRECTGRIDS grid, CRect rect);
static CRect SmartScreenRectMoveDown(SCREENRECTGRIDS grid, CRect rect);

static const float TOPBORDER = 0.0375f;
static const float BOTTOMBORDER = 0.01875f;

static const float LEFTBORDER = 0.0f;

static const TEST_DIRECTION s_testDirections[9][NUM_TESTDIRECTIONS] = {
    { TEST_UP, TEST_RIGHT, TEST_DOWN, TEST_LEFT },
    { TEST_LEFT, TEST_UP, TEST_RIGHT, TEST_UP },
    { TEST_LEFT, TEST_DOWN, TEST_RIGHT, TEST_DOWN },
    { TEST_UP, TEST_LEFT, TEST_DOWN, TEST_LEFT },
    { TEST_UP, TEST_RIGHT, TEST_DOWN, TEST_RIGHT },
    { TEST_UP, TEST_LEFT, TEST_UP, TEST_LEFT },
    { TEST_UP, TEST_RIGHT, TEST_UP, TEST_RIGHT },
    { TEST_DOWN, TEST_LEFT, TEST_DOWN, TEST_LEFT },
    { TEST_DOWN, TEST_RIGHT, TEST_DOWN, TEST_RIGHT },
};

static CRect (*const s_testFunctions[NUM_TESTDIRECTIONS])(SCREENRECTGRIDS grid, CRect rect) = {
    SmartScreenRectMoveUp,
    SmartScreenRectMoveLeft,
    SmartScreenRectMoveRight,
    SmartScreenRectMoveDown,
};

static TSList<BFSNODE> s_searchQueue;

static TSList<BFSNODE> s_freeNodes;

// 3.3.5 keeps three slots, but bulk clear/shutdown process only two.
static const uint32_t NUM_SRECTGRIDS = 3;
static const uint32_t SCREENRECTGRID_CLEAR_COUNT = 2;

static TSGrowableArray<CRect> s_grids[NUM_SRECTGRIDS];

inline BFSNODE::BFSNODE() {
    this->m_rect.minY = 0.0f;
    this->m_rect.minX = 0.0f;
    this->m_rect.maxY = 0.0f;
    this->m_rect.maxX = 0.0f;
}

static inline bool CheckRect(const CRect& rect, bool checkBounds) {
    if (checkBounds) {
        const float screenWidth = NDCToDDCWidth(1.0f);
        const float screenHeight = NDCToDDCHeight(1.0f);
        if (rect.minX < 0.0f || rect.maxY < 0.0f || rect.maxX > screenWidth || rect.minY > screenHeight) {
            return false;
        }
    }

    return rect.minY >= rect.maxY && rect.maxX >= rect.minX;
}

static uint32_t RectOutsideBorder(CRect* clippedRect, CRect rect, int32_t testOnly) {
    float screenWidth = NDCToDDCWidth(1.0f);
    float top = NDCToDDCHeight(1.0f) - TOPBORDER;

    static float VIEWABLE_WIDTH = screenWidth;
    static float VIEWABLE_HEIGHT = top - BOTTOMBORDER;

    uint32_t hitFlags = SRECTCLAMP_NONE;
    float width = rect.maxX - rect.minX;
    float height = rect.minY - rect.maxY;
    STORM_ASSERT(CheckRect(rect,0));
    STORM_ASSERT(rect.minY >= rect.maxY);
    STORM_ASSERT(rect.maxX >= rect.minX);
    STORM_ASSERT(VIEWABLE_WIDTH > width);
    STORM_ASSERT(VIEWABLE_HEIGHT > height);

    if (rect.minX < LEFTBORDER) {
        hitFlags = SRECTCLAMP_LEFT;
    }

    if (screenWidth < rect.maxX) {
        hitFlags |= SRECTCLAMP_RIGHT;
    }

    if (rect.maxY < BOTTOMBORDER) {
        hitFlags |= SRECTCLAMP_BOTTOM;
    }

    if (rect.minY > top) {
        hitFlags |= SRECTCLAMP_TOP;
    }

    if (testOnly) {
        return hitFlags;
    }

    STORM_ASSERT(clippedRect);

    if (!hitFlags) {
        *clippedRect = rect;
        return 0;
    }

    STORM_ASSERT((hitFlags & VERT_FLAGS) != VERT_FLAGS);
    STORM_ASSERT((hitFlags & HORZ_FLAGS) != HORZ_FLAGS);

    if (hitFlags & VERT_FLAGS) {
        if (hitFlags & SRECTCLAMP_TOP) {
            rect.minY = top;
            rect.maxY = top - height;
        } else if (hitFlags & SRECTCLAMP_BOTTOM) {
            rect.maxY = BOTTOMBORDER;
            rect.minY = height + BOTTOMBORDER;
        }
    }

    if (hitFlags & HORZ_FLAGS) {
        if (hitFlags & SRECTCLAMP_LEFT) {
            rect.minX = LEFTBORDER;
            rect.maxX = width;
        } else if (hitFlags & SRECTCLAMP_RIGHT) {
            rect.maxX = screenWidth;
            rect.minX = screenWidth - width;
        }
    }

    STORM_ASSERT(!RectOutsideBorder(clippedRect, rect, 1));

    *clippedRect = rect;

    return hitFlags;
}

static uint32_t SmartScreenRectGridPos(const CRect& rect) {
    STORM_ASSERT(rect.minY > rect.maxY);
    STORM_ASSERT(rect.maxX > rect.minX);

    float screenWidth = NDCToDDCWidth(1.0f);
    float screenHeight = NDCToDDCHeight(1.0f);

    uint32_t columns = static_cast<uint32_t>(screenWidth / (rect.maxX - rect.minX)) + 1;
    int32_t rows = static_cast<int32_t>(screenHeight / (rect.minY - rect.maxY)) + 1;

    return columns * rows;
}

static void SmartScreenRectClipRect(CRect& rect) {
    float height = rect.minY - rect.maxY;
    float width = rect.maxX - rect.minX;
    STORM_ASSERT(height >= 0);
    STORM_ASSERT(width >= 0);
    float screenWidth = NDCToDDCWidth(1.0f);
    float screenHeight = NDCToDDCHeight(1.0f);

    if (screenHeight <= rect.minY) {
        rect.minY = screenHeight;
        rect.maxY = screenHeight - height;
    }

    if (rect.maxY < 0.0f) {
        rect.maxY = 0.0f;
        rect.minY = height;
    }

    if (rect.minX < LEFTBORDER) {
        rect.minX = LEFTBORDER;
        rect.maxX = width;
    }

    if (screenWidth < rect.maxX) {
        rect.maxX = screenWidth;
        rect.minX = screenWidth - width;
    }
}

static int32_t SmartScreenRectFindOverlap(SCREENRECTGRIDS grid, const CRect& rect, uint32_t direction, float* offset) {
    STORM_ASSERT(offset);
    STORM_ASSERT(grid < NUM_SRECTGRIDS);
    STORM_ASSERT((rect.minY >= rect.maxY) && (rect.maxX >= rect.minX));

    TSGrowableArray<CRect>& rects = s_grids[grid];

    for (uint32_t i = 0; i < rects.Count(); i++) {
        const CRect& ptr = rects.m_data[i];
        STORM_ASSERT((ptr.minY >= ptr.maxY) && (ptr.maxX >= ptr.minX));

        if (!(ptr.minX < rect.maxX && ptr.maxX > rect.minX && ptr.maxY < rect.minY && ptr.minY > rect.maxY)) {
            continue;
        }

        switch (direction) {
            case TEST_UP:
                *offset = ptr.minY - rect.maxY;
                return 1;

            case TEST_LEFT:
                *offset = rect.maxX - ptr.minX;
                return 1;

            case TEST_RIGHT:
                *offset = ptr.maxX - rect.minX;
                return 1;

            case TEST_DOWN:
                *offset = rect.minY - ptr.maxY;
                return 1;
        }
    }

    return 0;
}

static CRect SmartScreenRectMoveUp(SCREENRECTGRIDS grid, CRect rect) {
    float distance;

    if (SmartScreenRectFindOverlap(grid, rect, TEST_UP, &distance)) {
        rect.minY = rect.minY + distance;
        rect.maxY = distance + rect.maxY;
    }

    return rect;
}

static CRect SmartScreenRectMoveLeft(SCREENRECTGRIDS grid, CRect rect) {
    float distance;

    if (SmartScreenRectFindOverlap(grid, rect, TEST_LEFT, &distance)) {
        rect.minX = rect.minX - distance;
        rect.maxX = rect.maxX - distance;
    }

    return rect;
}

static CRect SmartScreenRectMoveRight(SCREENRECTGRIDS grid, CRect rect) {
    float distance;

    if (SmartScreenRectFindOverlap(grid, rect, TEST_RIGHT, &distance)) {
        rect.minX = rect.minX + distance;
        rect.maxX = rect.maxX + distance;
    }

    return rect;
}

static CRect SmartScreenRectMoveDown(SCREENRECTGRIDS grid, CRect rect) {
    float distance;

    if (SmartScreenRectFindOverlap(grid, rect, TEST_DOWN, &distance)) {
        rect.minY = rect.minY - distance;
        rect.maxY = rect.maxY - distance;
    }

    return rect;
}

static void SmartScreenRectRecycleNodes() {
    s_freeNodes.Combine(&s_searchQueue, 2, nullptr);
}

void SmartScreenRectClearAllGrids() {
    for (uint32_t i = 0; i < SCREENRECTGRID_CLEAR_COUNT; i++) {
        s_grids[i].SetCount(0);
    }
}

void SmartScreenRectClearGrid(SCREENRECTGRIDS grid) {
    if (grid <= SRECTGRID_UNKNOWN_2) {
        s_grids[grid].SetCount(0);
    }
}

static BFSNODE* SmartScreenRectAllocNode() {
    BFSNODE* node = s_freeNodes.Head();

    if (node) {
        s_searchQueue.LinkToHead(node);
        node->m_dontTestDirection = TEST_INVALID;
        return node;
    }

    node = s_searchQueue.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    node->m_dontTestDirection = TEST_INVALID;

    return node;
}

static CRect SmartScreenRectFindFreeRect(SCREENRECTGRIDS grid, const CRect& rect) {
    STORM_ASSERT(grid < NUM_SRECTGRIDS);
    STORM_ASSERT(CheckRect(rect,0));
#if defined(WOWDECOMP_ASSERTIONS)
    float width = rect.maxX - rect.minX;
    float height = rect.minY - rect.maxY;
#endif

    CRect result;
    result.minY = 0.0f;
    result.minX = 0.0f;
    result.maxY = 0.0f;
    result.maxX = 0.0f;

    uint32_t hitFlags = RectOutsideBorder(&result, rect, 0);
    STORM_ASSERT((hitFlags & VERT_FLAGS) != VERT_FLAGS);
    STORM_ASSERT((hitFlags & HORZ_FLAGS) != HORZ_FLAGS);
    int32_t currentSearchPattern;

    if (hitFlags & SRECTCLAMP_LEFT) {
        currentSearchPattern = (hitFlags & SRECTCLAMP_TOP) ? 8 : ((hitFlags & SRECTCLAMP_BOTTOM) | 0x10) >> 2;
    } else if (hitFlags & SRECTCLAMP_TOP) {
        currentSearchPattern = (hitFlags & SRECTCLAMP_RIGHT) ? 7 : 2;
    } else if (hitFlags & SRECTCLAMP_RIGHT) {
        currentSearchPattern = (hitFlags & SRECTCLAMP_BOTTOM) ? 5 : 3;
    } else {
        currentSearchPattern = (hitFlags >> 3) & 1;
    }

    BFSNODE* root = SmartScreenRectAllocNode();
    STORM_ASSERT(root);
    root->m_rect = result;

    uint32_t maxSteps = SmartScreenRectGridPos(rect);

    for (uint32_t step = 0; step < maxSteps; step++) {
        BFSNODE* node = s_searchQueue.Head();

        if (!node) {
            break;
        }

        for (uint32_t i = 0; i < NUM_TESTDIRECTIONS; i++) {
            if (node->m_dontTestDirection != TEST_INVALID && node->m_dontTestDirection == s_testDirections[currentSearchPattern][i]) {
                continue;
            }

            if (RectOutsideBorder(nullptr, node->m_rect, 1)) {
                continue;
            }

            TEST_DIRECTION direction = s_testDirections[currentSearchPattern][i];

            if (direction == TEST_INVALID) {
                continue;
            }

            STORM_ASSERT(s_testDirections[currentSearchPattern][i] < NUM_TESTDIRECTIONS);
            STORM_ASSERT(s_testFunctions[s_testDirections[currentSearchPattern][i]]);

            CRect moved = s_testFunctions[direction](grid, node->m_rect);

            if (node->m_rect.minY == moved.minY && node->m_rect.minX == moved.minX && node->m_rect.maxY == moved.maxY && node->m_rect.maxX == moved.maxX) {
                result = moved;
                SmartScreenRectRecycleNodes();
                STORM_ASSERT(CMath::fequalz_(result.maxX - result.minX, width, 0.0001f));
                STORM_ASSERT(CMath::fequalz_(result.minY - result.maxY, height, 0.0001f));
                return result;
            }

            BFSNODE* child = SmartScreenRectAllocNode();
            s_searchQueue.LinkToTail(child);
            child->m_rect = moved;
        }

        s_freeNodes.LinkToTail(node);
    }

    result = rect;
    SmartScreenRectRecycleNodes();
    STORM_ASSERT(CMath::fequalz_(result.maxX - result.minX, width, 0.0001f));
    STORM_ASSERT(CMath::fequalz_(result.minY - result.maxY, height, 0.0001f));

    return result;
}

static C2Vector SmartScreenRectFindPosition(SCREENRECTGRIDS grid, const CRect& rect, int32_t* repositioned) {
    STORM_ASSERT(grid < NUM_SRECTGRIDS);

    STORM_ASSERT(repositioned);

    CRect validRect = SmartScreenRectFindFreeRect(grid, rect);

    *repositioned = validRect.minY != rect.minY || validRect.minX != rect.minX || validRect.maxY != rect.maxY || validRect.maxX != rect.maxX;

    STORM_ASSERT(validRect.maxY <= validRect.minY);
    STORM_ASSERT(validRect.minX <= validRect.maxX);
    C2Vector position;
    position.x = (validRect.maxX + validRect.minX) * 0.5f;
    position.y = validRect.minY;

    return position;
}

static inline void SmartScreenRectAdd(SCREENRECTGRIDS grid, const CRect& rect) { // (inferred)
    STORM_ASSERT(grid < NUM_SRECTGRIDS);
    STORM_ASSERT(CheckRect(rect,1));
    *s_grids[grid].New() = rect;
}

void SmartScreenRectPlace(SCREENRECTGRIDS grid, CRect& rect) {
    float height = fabsf(rect.maxY - rect.minY);
    float halfWidth = fabsf(rect.maxX - rect.minX) * 0.5f;
    float halfHeight = height * 0.5f;
    float screenWidth = NDCToDDCWidth(1.0f);
    float screenHeight = NDCToDDCHeight(1.0f);
    SmartScreenRectClipRect(rect);

    int32_t changed;
    C2Vector point = SmartScreenRectFindPosition(grid, rect, &changed);

    float minX = halfWidth > point.x ? halfWidth : point.x;
    point.x = screenWidth - halfWidth <= minX ? screenWidth - halfWidth : minX;

    float minY = halfHeight > point.y ? halfHeight : point.y;
    point.y = screenHeight - halfHeight <= minY ? screenHeight - halfHeight : minY;

    rect.minY = point.y;
    rect.minX = point.x - halfWidth;
    rect.maxY = point.y - height;
    rect.maxX = point.x + halfWidth;
    SmartScreenRectClipRect(rect);

    SmartScreenRectAdd(grid, rect);
}

void SmartScreenRectPositionFrame(SCREENRECTGRIDS grid, CSimpleFrame* frame, CSimpleFrame* parent, const C3Vector& position, int32_t center) {
    STORM_ASSERT(grid < NUM_SRECTGRIDS);

    float halfWidth = frame->GetWidth();
    float height = frame->GetHeight();
    halfWidth = halfWidth * 0.5f;
    float halfHeight = height * 0.5f;
    float screenWidth = NDCToDDCWidth(1.0f);
    float screenHeight = NDCToDDCHeight(1.0f);

    CRect rect;
    rect.minY = position.y;
    rect.minX = position.x - halfWidth;
    rect.maxY = position.y - height;
    rect.maxX = position.x + halfWidth;
    SmartScreenRectClipRect(rect);

    int32_t changed;
    C2Vector point = SmartScreenRectFindPosition(grid, rect, &changed);

    float minX = halfWidth > point.x ? halfWidth : point.x;
    point.x = screenWidth - halfWidth <= minX ? screenWidth - halfWidth : minX;

    float minY = halfHeight > point.y ? halfHeight : point.y;
    point.y = screenHeight - halfHeight <= minY ? screenHeight - halfHeight : minY;

    rect.minY = point.y;
    rect.minX = point.x - halfWidth;
    rect.maxY = point.y - height;
    rect.maxX = point.x + halfWidth;
    SmartScreenRectClipRect(rect);

    SmartScreenRectAdd(grid, rect);

    frame->MarkFramePointsUnused();
    float depth = position.z - parent->m_layoutDepth;
    frame->SetPoint(center ? FRAMEPOINT_CENTER : FRAMEPOINT_TOP, parent, FRAMEPOINT_BOTTOMLEFT, point.x, point.y, 1);
    frame->SetFrameDepth(depth, true);
}

void SmartScreenRectShutdown() {
    s_searchQueue.Clear();
    s_freeNodes.Clear();

    for (uint32_t i = 0; i < SCREENRECTGRID_CLEAR_COUNT; i++) {
        s_grids[i].Clear();
    }
}
