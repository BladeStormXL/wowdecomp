#ifndef WOW_SOURCE_WORLDCLIENT_BARRIER_H
#define WOW_SOURCE_WORLDCLIENT_BARRIER_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/CImVector.h"
#include "engine/storm/stpl.h"
#include "engine/services/Types.h"

class C2Vector;
class C44Matrix;
class CAaBox;
class CM2Model;
class CMapChunk;
class CMapObjDefGroup;

struct CGxVertexPCT0T1 {
    public:
    C3Vector m_pos;
    CImVector m_color;
    float m_t0x;
    float m_t0y;
    float m_t1x;
    float m_t1y;

    CGxVertexPCT0T1();
};

class CBarrier {
    public:
    struct SContact {
        C3Vector m_point;
        float m_strength;
        C4Plane m_plane;
    };

    static void SetViewerPos(const C3Vector& position);
    static CM2Model* s_sparkles[4];
    static HTEXTURE s_mask;
    static HTEXTURE s_pattern;

    static void Destroy();
    static void Initialize();

    int32_t m_mode;
    TSGrowableArray<CGxVertexPCT0T1> m_verts;
    TSGrowableArray<SContact> m_contacts;
    TSGrowableArray<CMapChunk*> m_chunks;
    TSGrowableArray<CMapObjDefGroup*> m_groups;
    C3Vector m_viewerPos;

    void AddAxisAlignedWall(const C2Vector& start, const C2Vector& end, float radius);
    void AddBarrier(const CAaBox& box, float radius);
    void AddBarrierConvexPoly(C3Vector* verts, uint32_t count, float radius, C44Matrix* mat, int32_t flip, int32_t oneSided);
    void AddBarrierMapObjDefGroup(CMapObjDefGroup* mapObjDefGroup, float radius);
    void Render(const C3Vector& viewerPos, float elapsedSec);
};

#endif
