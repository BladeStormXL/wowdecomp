#ifndef WOW_SOURCE_WORLDCLIENT_BSPQUERY_SEGMENTLINK_H
#define WOW_SOURCE_WORLDCLIENT_BSPQUERY_SEGMENTLINK_H

#include <cstddef>
#include <cstdint>
#include "engine/math/geometry/C3Ray.h"
#include "engine/math/geometry/C3Segment.h"
#include "game/world/buildings/MapObjGroup.h"

class CAaBsp;
class CAaBspNode;

struct BspQuery_SegmentLink : public BspQuery {
    C3Ray m_ray;
    C3Segment m_seg;
    float m_oosegMag; // "oo" = "one over": 1 / segment length, converting ray distances to segment fractions.
    float m_interiorMaxT; // Input interior-hit limit as a segment fraction.
    float m_groundMaxT; // Input ground-hit limit as a segment fraction.
    float m_interiorT; // Interior-hit distance along the normalized ray.
    float m_groundT; // Ground-hit distance along the normalized ray.
    int32_t m_interiorFace;
    int32_t m_groundFace;
    uint32_t m_faceIgnoreFlags;

    BspQuery_SegmentLink(BuildingGroup& group, const C3Segment& seg, float interiorMaxT, float groundMaxT);
    void operator()(uint32_t face);
    bool GetFaceIndicesUsingCache(const CAaBsp& aaBsp, const CAaBspNode* node);
    bool GetHits(float* interiorT, int32_t* interiorFace, float* groundT, int32_t* groundFace);
};

#endif
