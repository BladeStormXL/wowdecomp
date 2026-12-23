#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_UNITMISSILETRAJECTORY_C_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_UNITMISSILETRAJECTORY_C_H

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/WGUID.h"

#include "engine/math/C2Vector.h"

class C3Vector;
class CAaSphere;
class CGUnit_C;
class SpellMissileRec;
class CMissileCollision;

class CMissileCollisionHeap {
    public:
    uint32_t m_heapId;

    CMissileCollision* New();
};

class CMissileCollision {
    public:
    static CMissileCollisionHeap* s_pool;
    static CMissileCollision* s_head;
    static CMissileCollision* s_tail;

    static void InitSystem();
    static CMissileCollision* Alloc();
    static void RemoveUnitFromSystem(CGUnit_C* unit);
    static void MaybeAddUnitToSystem(CGUnit_C* unit);
    static int32_t MaybeAddUnitToWorkingList(WOWGUID guid, void* param);

    uint32_t m_memHandle;
    CGUnit_C* m_units [16];
    C2Vector m_start;
    C2Vector m_end;
    C2Vector m_dir;
    C2Vector m_perp;
    float m_length;
    float m_duration;
    float m_speed;
    const SpellMissileRec* m_missile;
    CMissileCollision* m_prev;
    CMissileCollision* m_next;

    CMissileCollision();
    void Free();
    int32_t Init(const C3Vector* start, const C3Vector* end, float pitch, float speed, const SpellMissileRec* missile, CGUnit_C* caster);
    float ComputeSegmentImpactTime(const C3Vector* start, const C3Vector* end);
    float ComputeUnitRank(CGUnit_C* unit);
    void ComputeHitSpheres(CAaSphere* spheres);
};

#endif
