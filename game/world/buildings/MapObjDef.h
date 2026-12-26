#pragma once

#include "engine/models/M2Model.h"
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "game/entities/objects/WGUID.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/geometry/CWFrustum.h"
#include "engine/storm/stpl.h"
#include "game/world/map/MapBaseObj.h"

class CM2Lighting;

class CMapObj;
class CMapLight;
class CMapObjDefGroup;
namespace Liquid { class CInstance; }
class CRect;
class CMapObjDefMapObjDefGroupLink;

class CMapObjDefGroup : public CMapBaseObj {
    public:
    void Update(const C44Matrix& newMat);
    void SetSequence(uint32_t sequence, int32_t unknown3, uint16_t doodadSet);
    CAaBox aaBox;
    CAaSphere sphere;
    float distanceToCamera;
    uint32_t groupNum;
    uint32_t unkFlags;
    int32_t unused_0058;
    const char* subzoneName;
    int32_t unused_0064;
    Liquid::CInstance* liquidInstance;
    TSExplicitList<CWFrustum, offsetof(CWFrustum, link)> frustumList;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > doodadDefLinkList;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > entityLinkList;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > lightLinkList;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > unkLinkList;
    TSLink<CMapObjDefGroup> tableLink;
    TSLink<CMapObjDefGroup> visLink;
    TSLink<CMapObjDefGroup> liquidLink;
    /// The level of detail the main view draws it at, 0 for the whole group: CMapObj::GetGroupLevel. No other view writes it.
    uint32_t detailLevel = 0;

    void SelectLights(CM2Lighting* lighting) override;

    CMapObjDefGroup();
    ~CMapObjDefGroup() override;
    void UpdateLights();
    void SetSequenceFinishedCallback(M2SequenceCallback callback, uint64_t param, uint16_t doodadSet);
    bool IsAllLoaded();
    void SetEventCallback(M2EventCallback callback, uint64_t param, uint16_t doodadSet);
};

class CMapObjDef : public CMapBaseObj, public TSHashObject<CMapObjDef, HASHKEY_NONE> {
    public:
    static void UpdateMatrix(CMapObjDef* mapObjDef, const C44Matrix& matrix);
    void SetSequenceFinishedCallback(M2SequenceCallback callback, uint64_t param, uint16_t doodadSet);
    static void UpdateMoved(CMapObjDef* mapObjDef);
    static void UpdatePos(CMapObjDef* mapObjDef, const C3Vector* position, float facing, float pitch, float roll);
    static void LinkDoodadDef(CMapDoodadDef* doodadDef, CMapObjDef* mapObjDef, int32_t testBounds);
    static int32_t MoveDoodadDefs(CMapObjDef* source, uint16_t doodadSet, CMapObjDef* target, uint16_t targetDoodadSet);
    static void SetDoodadEmittersIgnoresDistance(CMapObjDef* mapObjDef, BOOL ignore, uint16_t doodadSet);
    static void SetDoodadsEnabled(CMapObjDef* mapObjDef, BOOL enable, uint16_t doodadSet);
    void SetEventCallback(M2EventCallback callback, uint64_t param, uint16_t doodadSet);
    C3Vector position;
    CAaBox bbox;
    CAaSphere sphere;
    C44Matrix mat;
    C44Matrix invMat;
    int32_t nameId;
    CMapObj* mapObj;
    int32_t unused_00F8;
    uint32_t unkFlags;
    int32_t doodadSet;
    int32_t nameSet;
    int32_t unused_0108;
    private:
    friend class CWorldScene; // (inferred)
    friend class CSortTable; // (inferred)
    TSLink<CMapObjDef> m_visLink;

    public:
    TSExplicitList<CMapBaseObjLink, offsetof(CMapBaseObjLink, refLink)> groupLinkList;
    TSCGrowableArray<CMapObjDefGroup*, 4> defGroups;
    TSGrowableArray<CMapLight*> lightsArray;
    WOWGUID objectGuid;
    uint16_t doodadSetOverrides[3];
    uint8_t unused_0156[2];

    ~CMapObjDef() override;

    CMapObjDef();
    bool TestAABox(C3Vector& start, C3Vector& end);
    bool IsAllDrawable();
    bool IsAllLoaded();
    int32_t GetGroundType(uint32_t groupNum, uint32_t faceIndex);
    void RenderWithCallback(const TSGrowableArray<uint32_t>& inGroups);
    void CullMapObjDefGroupFromExterior(CMapObjDefGroup* mapObjDefGroup, CRect* rect, uint32_t skipOcclusion);
    void SetSequence(uint32_t sequence, int32_t unknown3, uint16_t doodadSet);
};
