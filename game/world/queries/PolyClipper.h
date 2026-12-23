#ifndef WOW_SOURCE_WORLDCLIENT_POLYCLIPPER_H
#define WOW_SOURCE_WORLDCLIENT_POLYCLIPPER_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"

class C4Plane;
class PCResultsIterator;

class PolyClipper {
    private:
    friend class PCResultsIterator;

    class PCDataProxy {
        public:
        mutable void* m_data;
        const PCDataProxy* m_a;
        const PCDataProxy* m_b;
        float m_t;

        void* GetData(void* (*lerp)(const void*, const void*, float)) const;
    };

    class PCVertex {
        public:
        C3Vector m_pos;
        PCDataProxy m_proxy;
        int32_t m_edges[2];
        uint32_t m_stamp;
        float m_dist;
    };

    class PCEdge {
        public:
        int32_t m_verts[2];
        bool m_clipped;
    };

    enum {
        MAX_VTX_BUFFER_SIZE = 32,
        MAX_EDGE_BUFFER_SIZE = 16,
    };

    PCVertex m_verts[MAX_VTX_BUFFER_SIZE];
    PCEdge m_edges[MAX_EDGE_BUFFER_SIZE];
    int32_t m_vtxCnt;
    int32_t m_edgeCnt;
    uint32_t m_stamp;
    int32_t m_firstEdge;

    public:
    PolyClipper();
    ~PolyClipper();
    void AddVertex(const C3Vector& pos, const void* data);
    void Begin();
    int32_t Clip(const C4Plane& plane, int32_t side);
    void End();
    PCResultsIterator GetResults(void* (*lerp)(const void*, const void*, float)) const;
};

class PCResultsIterator {
    private:
    const PolyClipper* m_clipper;
    void* (*m_lerp)(const void*, const void*, float);
    int32_t m_front;
    int32_t m_back;
    uint32_t m_step;
    bool m_finished;

    public:
    PCResultsIterator(const PolyClipper* clipper, void* (*lerp)(const void*, const void*, float));
    ~PCResultsIterator();
    void GetVertex(C3Vector& pos, const void*& data) const;
    bool HasFinished() const;
    void Next();
};

#endif
