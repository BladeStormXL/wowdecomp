#ifndef ENGINE_SOURCE_TEMPEST_CRANGE_H
#define ENGINE_SOURCE_TEMPEST_CRANGE_H

#include <cstddef>
#include <cstdint>

class CRndSeed;

class CRange {
    public:
    float l;
    float h;

    float Random(CRndSeed& seed);
};

class CiRange {
    public:
    int32_t l;
    int32_t h;
};

#endif
