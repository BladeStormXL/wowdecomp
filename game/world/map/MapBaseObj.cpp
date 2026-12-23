#include "game/world/map/MapBaseObj.h"

CMapBaseObj::~CMapBaseObj() {
    STORM_ASSERT(this->m_parentLinkList.Head() == nullptr);
}

CMapBaseObj::CMapBaseObj() {
    this->type = CMapBaseObj::Type_BaseObj;
    this->m_refCount = 0;
    this->flags = MAPOBJ_FLAG_NONE;
}

void CMapBaseObj::SelectLights(CM2Lighting* lighting) {
}

void CMapBaseObj::SelectUnderwater(CM2Lighting* lighting) {
}
