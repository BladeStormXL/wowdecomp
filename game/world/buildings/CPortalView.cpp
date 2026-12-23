#include "game/world/buildings/CPortalView.h"
#include "engine/math/geometry/CRect.h"

CPortalView::CPortalView(const CRect& rect, float maxViewDepth) {
    this->m_rect = rect;
    this->m_maxViewDepth = maxViewDepth;
    this->m_verts = nullptr;
    this->m_numVertices = 0;
}

void CPortalView::Merge(const CPortalView& other) {
    this->m_rect = this->m_rect | other.m_rect;
    this->m_maxViewDepth = other.m_maxViewDepth >= this->m_maxViewDepth ? other.m_maxViewDepth : this->m_maxViewDepth;
    this->m_numVertices = 0;
}
