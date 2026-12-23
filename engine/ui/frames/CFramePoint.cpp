#include <cstddef>
#include <cstdint>
#include <limits>
#include <typeinfo>
#include "engine/ui/frames/CFramePoint.h"
#include "engine/ui/frames/CLayoutFrame.h"
#include "engine/storm/storm.h"
#include "engine/math/geometry/CRect.h"

float CFramePoint::UNDEFINED = std::numeric_limits<float>::infinity();

CDataAllocator CFramePoint::s_framePointHeap(sizeof(CFramePoint), 0x1000);

void* CFramePoint::operator new(size_t bytes) noexcept {
    STORM_ASSERT(bytes <= CFramePoint::s_framePointHeap.BytesPerData());
    return CFramePoint::s_framePointHeap.GetData(0, typeid(CFramePoint).name(), SLOG_OBJECT);
}

void CFramePoint::operator delete(void* ptr) {
    if (ptr) {
        CFramePoint::s_framePointHeap.PutData(ptr, nullptr, 0);
    }
}

void CFramePoint::SetRelative(CLayoutFrame* relative, FRAMEPOINT framePoint, float x, float y) {
    this->m_x = x;
    this->m_framePoint = framePoint;
    this->m_y = y;
    this->m_relative = relative;

    uint32_t busy = this->m_flags & POINT_FLAGS::FLAG_READING_RELATIVE_RECT;
    this->m_flags = POINT_FLAGS::FLAG_NONE;

    if (busy) {
        this->m_flags |= POINT_FLAGS::FLAG_BUSY_CHANGED_MASK;
    }
}

void CFramePoint::MarkUnused() {
    this->m_framePoint = FRAMEPOINT_NUMPOINTS;
    this->m_x = 0.0f;
    this->m_y = 0.0f;
    this->m_relative = nullptr;

    uint32_t busy = this->m_flags & POINT_FLAGS::FLAG_READING_RELATIVE_RECT;
    this->m_flags = POINT_FLAGS::FLAG_UNUSED;

    if (busy) {
        this->m_flags |= POINT_FLAGS::FLAG_BUSY_CHANGED_MASK;
    }
}

int32_t CFramePoint::GetRelativeRect(CRect& rect) {
    uint32_t busy = this->m_flags & POINT_FLAGS::FLAG_READING_RELATIVE_RECT;
    int32_t result = 0;

    if (!busy) {
        this->m_flags |= POINT_FLAGS::FLAG_READING_RELATIVE_RECT;
    }

    this->m_flags &= ~POINT_FLAGS::FLAG_CHANGED_DURING_READ;

    STORM_ASSERT(m_relative);
    if (!this->m_relative->IsResizePending() || (this->m_relative->Resize(1), !(this->m_flags & POINT_FLAGS::FLAG_CHANGED_DURING_READ))) {
        STORM_ASSERT(m_relative);
        if (!(this->m_relative->m_layoutFlags & CLayoutFrame::LayoutFlags::LAYOUT_DEFERRED_RESIZE) || (this->m_relative->SetDeferredResize(0), !(this->m_flags & POINT_FLAGS::FLAG_CHANGED_DURING_READ))) {
            STORM_ASSERT(m_relative);
            if (this->m_relative->GetRect(&rect)) {
                if (this->m_relative->IsAttachmentOrigin()) {
                    float offsetX = -rect.minX;
                    float offsetY = -rect.minY;
                    rect.minY += offsetY;
                    rect.minX += offsetX;
                    rect.maxY += offsetY;
                    rect.maxX += offsetX;
                }

                result = 1;
            }
        }
    }

    if (!busy) {
        this->m_flags &= ~POINT_FLAGS::FLAG_READING_RELATIVE_RECT;
    }

    return result;
}

float CFramePoint::X(float scale) {
    CRect rect = { 0.0f, 0.0f, 0.0f, 0.0f };

    if (!this->GetRelativeRect(rect)) {
        return CFramePoint::UNDEFINED;
    }

    switch (this->m_framePoint) {
        case FRAMEPOINT_TOPLEFT:
        case FRAMEPOINT_LEFT:
        case FRAMEPOINT_BOTTOMLEFT:
            return this->m_x * scale + rect.minX;

        case FRAMEPOINT_TOP:
        case FRAMEPOINT_CENTER:
        case FRAMEPOINT_BOTTOM:
            return (rect.maxX + rect.minX) * 0.5f + this->m_x * scale;

        case FRAMEPOINT_TOPRIGHT:
        case FRAMEPOINT_RIGHT:
        case FRAMEPOINT_BOTTOMRIGHT:
            return this->m_x * scale + rect.maxX;

        default:
            return CFramePoint::UNDEFINED;
    }
}

float CFramePoint::Y(float scale) {
    CRect rect = { 0.0f, 0.0f, 0.0f, 0.0f };

    if (!this->GetRelativeRect(rect)) {
        return CFramePoint::UNDEFINED;
    }

    switch (this->m_framePoint) {
        case FRAMEPOINT_TOPLEFT:
        case FRAMEPOINT_TOP:
        case FRAMEPOINT_TOPRIGHT:
            return this->m_y * scale + rect.maxY;

        case FRAMEPOINT_LEFT:
        case FRAMEPOINT_CENTER:
        case FRAMEPOINT_RIGHT:
            return (rect.minY + rect.maxY) * 0.5f + this->m_y * scale;

        case FRAMEPOINT_BOTTOMLEFT:
        case FRAMEPOINT_BOTTOM:
        case FRAMEPOINT_BOTTOMRIGHT:
            return this->m_y * scale + rect.minY;

        default:
            return CFramePoint::UNDEFINED;
    }
}

CFramePoint::CFramePoint(CLayoutFrame* relative, FRAMEPOINT framePoint, float x, float y) {
    STORM_ASSERT((relative != nullptr) && (framePoint != FRAMEPOINT_NUMPOINTS));

    this->m_x = x;
    this->m_framePoint = framePoint;
    this->m_y = y;
    this->m_relative = relative;

    uint32_t busy = this->m_flags & POINT_FLAGS::FLAG_READING_RELATIVE_RECT;
    this->m_flags = POINT_FLAGS::FLAG_NONE;

    if (busy) {
        this->m_flags |= POINT_FLAGS::FLAG_BUSY_CHANGED_MASK;
    }
}
