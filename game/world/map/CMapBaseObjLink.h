#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

class CMapBaseObj;
class CMapBaseObjLink;

class CMapBaseObjLink {
    public:
    uint32_t objectIndex;
    CMapBaseObj* owner;
    CMapBaseObj* ref;
    TSLink<CMapBaseObjLink> refLink;
    TSLink<CMapBaseObjLink> ownerLink;
};
