#ifndef WOW_SOURCE_OBJECT_SPLINEMOVE_H
#define WOW_SOURCE_OBJECT_SPLINEMOVE_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/math/geometry/C3Spline_CatmullRom.h"
#include "engine/math/C3Vector.h"
#include "game/entities/objects/WGUID.h"
#include "engine/base/CDataStore.h"
#include "engine/platform/TimeManager.h"
#include "game/entities/objects/Types.h"
#include "engine/storm/storm.h"

#pragma pack(push, 4)
union CMoveSplineFaceData {
    float m_point[3];
    WOWGUID m_target;
    float m_angle;
};
#pragma pack(pop)

class CMoveSpline {
    public:
    TSLink<void> unknown_0000;
    uint32_t unknown_0008;
    uint32_t unknown_000C;
    CMoveSplineFaceData face;
    uint32_t unknown_001C;
    uint32_t flags; // SplineFlags
    uint32_t timePassed;
    uint32_t start;
    uint32_t duration;
    uint32_t id;
    C3Spline_CatmullRom spline;
    C3Vector finalDestination;
    float durationMod;
    float durationModNext;
    float verticalAcceleration;
    uint32_t effectStartTime;
    TSLink<void> unknown_0214;
    uint32_t unknown_021C;

    static void Skip(CDataStore* msg);

    CMoveSpline();
    ~CMoveSpline();
    CMoveSpline& CopyFrom(const CMoveSpline& source);
};

inline constexpr uint32_t MIN_SPLINE_POINTS = 3;

// 12213 asserts from this header in CMoveSpline::Skip (line 110) and in the
// spline read (line 135), so these are inline; 3.3.5 keeps out-of-line copies
// wherever they were emitted.
inline void CMoveSpline::Skip(CDataStore* msg) {
    uint32_t flags = SPLINEFLAG_NONE;
    msg->Get(flags);

    uint32_t faceSize = 0;

    if (flags & SPLINEFLAG_FINAL_ANGLE) {
        faceSize = 4;
    } else if (flags & SPLINEFLAG_FINAL_TARGET) {
        faceSize = 8;
    } else if (flags & SPLINEFLAG_FINAL_POINT) {
        faceSize = 12;
    }

    void* data;
    msg->GetDataInSitu(data, faceSize + 28);

    uint32_t count = 0;
    msg->Get(count);

    // 12 bytes a point: a count the packet cannot hold must not wrap to a small size.
    if (count > msg->clampCount(count, 12)) {
        msg->fail();
        return;
    }

    msg->GetDataInSitu(data, 12 * count + 13);
}

inline CMoveSpline::CMoveSpline() {
    this->finalDestination.x = 0.0f;
    this->finalDestination.y = 0.0f;
    this->finalDestination.z = 0.0f;
}

inline CMoveSpline::~CMoveSpline() {
}

inline CDataStore& operator>>(CDataStore& msg, C3Vector& vector) {
    msg.Get(vector.x);
    msg.Get(vector.y);
    msg.Get(vector.z);
    return msg;
}

inline CDataStore& operator>>(CDataStore& msg, C3Spline_CatmullRom& spline) {
    uint32_t numPoints = 0;
    msg.Get(numPoints);

    // 12 bytes a point: a count the packet cannot hold must not wrap to a small size.
    if (numPoints > msg.clampCount(numPoints, sizeof(C3Vector))) {
        msg.fail();
        numPoints = 0;
    }

    void* points;
    msg.GetDataInSitu(points, sizeof(C3Vector) * numPoints);

    uint8_t mode;
    msg.Get(mode);
    spline.splineMode = static_cast<SPLINE_MODE>(mode);

    if (numPoints) {
        bool splinePointsFitInPacket = msg.IsValid();
        STORM_ASSERT(splinePointsFitInPacket); // 12213 (SplineMove.h:135) also prints numPoints

        // A path needs three points; with fewer the spline stays empty and the caller leaves it out.
        if (splinePointsFitInPacket && points && numPoints >= MIN_SPLINE_POINTS) {
            spline.SetPoints(static_cast<const C3Vector*>(points), numPoints);
        }
    }

    return msg;
}

inline CDataStore& operator>>(CDataStore& msg, CMoveSpline& spline) {
    msg.Get(spline.flags);

    if (spline.flags & SPLINEFLAG_FINAL_ANGLE) {
        msg.Get(spline.face.m_angle);
    } else if (spline.flags & SPLINEFLAG_FINAL_TARGET) {
        msg.Get(*reinterpret_cast<uint64_t*>(&spline.face.m_target));
    } else if (spline.flags & SPLINEFLAG_FINAL_POINT) {
        msg >> *reinterpret_cast<C3Vector*>(spline.face.m_point);
    }

    uint32_t now = OsGetAsyncTimeMs();
    uint32_t timePassed;
    msg.Get(timePassed);
    spline.timePassed = now - timePassed;

    msg.Get(spline.duration);
    msg.Get(spline.id);
    msg.Get(spline.durationMod);
    msg.Get(spline.durationModNext);
    msg.Get(spline.verticalAcceleration);
    msg.Get(spline.effectStartTime);
    msg >> spline.spline;
    msg.Get(spline.finalDestination.x);
    msg.Get(spline.finalDestination.y);
    msg.Get(spline.finalDestination.z);
    return msg;
}

inline CMoveSpline& CMoveSpline::CopyFrom(const CMoveSpline& source) {
    this->unknown_0008 = source.unknown_0008;
    this->face = source.face;
    this->unknown_001C = source.unknown_001C;
    this->flags = source.flags;
    this->timePassed = source.timePassed;
    this->start = source.start;
    this->duration = source.duration;
    this->id = source.id;
    this->spline = source.spline;
    this->finalDestination = source.finalDestination;
    this->durationMod = source.durationMod;
    this->durationModNext = source.durationModNext;
    this->verticalAcceleration = source.verticalAcceleration;
    this->effectStartTime = source.effectStartTime;
    return *this;
}

#endif
