#ifndef WOW_SOURCE_GAME_SHIPPATH_H
#define WOW_SOURCE_GAME_SHIPPATH_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/math/geometry/C3Spline_CatmullRom.h"

class C3Vector;
class TransportPhysicsRec;

struct ShipPathPause {
    uint32_t m_point;
    uint32_t m_delay;
};

struct ShipPathEvent {
    uint32_t m_point;
    int32_t m_arrivalEvent;
    int32_t m_departureEvent;
};

template <class T>
class ShipPathArray {
    public:
    uint32_t m_count;
    T* m_data;

    uint32_t Count() const { return this->m_count; }
    void SetCount(uint32_t count);
};

class ShipPath {
    public:
    struct Segment {
        uint32_t m_time;
        float m_distance;
        uint32_t m_delay;
    };

    struct TimeEvent {
        uint32_t m_time;
        int32_t m_eventId;
    };

    struct Leg {
        int32_t m_mapId;
        C3Spline_CatmullRom m_spline;
        uint32_t m_startTime;
        uint32_t m_splineTime;
        uint32_t m_endTime;
        TSGrowableArray<Segment> m_segments;
    };

    ShipPath();
    void SetTimeOffsetToPoint(uint32_t time, uint32_t point);
    void WaitAtNextPausePoint(uint32_t time, bool pause);
    void Init(uint32_t taxiPathId, float moveSpeed, float accelRate, const TransportPhysicsRec* physics);
    void SetTotalPathTime(uint32_t time);
    void SetTimeOffset(uint32_t time, float progress);
    void WaitAtCurrentLocation(uint32_t time);
    uint32_t GetPathTime(uint32_t time) const;
    void GetPosition(uint32_t time, uint32_t elapsed, int32_t* mapId, uint32_t* sequence, C3Vector* position, float* facing, uint32_t* leg, float* roll, float* pitch, int32_t absolute);

    // Debug visualization accessors (inferred).
    uint32_t GetLegCount() const { return this->m_leg.Count(); }
    Leg& GetLeg(uint32_t index) { return this->m_leg.m_data[index]; }

    private:
    const TransportPhysicsRec* m_physics;
    uint32_t m_taxiPathId;
    TSGrowableArray<Leg> m_leg;
    TSGrowableArray<TimeEvent> m_events;
    float m_shipSpeed;
    uint32_t m_totalPathTime;
    float m_accelRate;
    uint32_t m_waitTime;
    uint32_t m_timeOffset;
    uint8_t m_waiting;
    uint8_t m_waitReached;
    uint8_t unused_003E;

    void FindLegAndSegment(uint32_t pathTime, uint32_t* leg, uint32_t* segment);
    void BuildLegs();
    uint32_t LegTimeAccel(float distance);
    void AddLeg(ShipPathArray<C3Vector>& pathPoints, const ShipPathArray<ShipPathPause>& pauses, const ShipPathArray<ShipPathEvent>& events, int32_t leg);
    bool TimeInRange(uint32_t start, uint32_t end, uint32_t time);
    uint32_t UpdatePathTime(uint32_t time, uint32_t elapsed, int32_t absolute);
    float GetDecelDistance(float t, float segTime, uint32_t* sequence, float* speed);
    float GetAccelDecelDistance(float t, float segTime, uint32_t* sequence, float* speed);
    void GetRollAndPitch(uint32_t time, float speed, float turn, C3Vector* position, float* roll, float* pitch);
    void ComputeRollAndPitch(float speed, float facing, float distance, uint32_t leg, float turn, uint32_t time, C3Vector* position, float* roll, float* pitch);
};

#endif
