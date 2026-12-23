#ifndef ENGINE_SOURCE_TEMPEST_CIRECT_H
#define ENGINE_SOURCE_TEMPEST_CIRECT_H

#include <cstddef>
#include <cstdint>

class CiRect {
    public:
    int32_t minY;
    int32_t minX;
    int32_t maxY;
    int32_t maxX;

    CiRect();
    CiRect(int32_t minY, int32_t minX, int32_t maxY, int32_t maxX);
    CiRect operator&=(const CiRect& r);
};

CiRect operator&(const CiRect& l, const CiRect& r);

inline CiRect::CiRect() {
    this->minY = 0;
    this->minX = 0;
    this->maxY = 0;
    this->maxX = 0;
}

inline CiRect::CiRect(int32_t minY, int32_t minX, int32_t maxY, int32_t maxX) {
    this->minY = minY;
    this->minX = minX;
    this->maxY = maxY;
    this->maxX = maxX;
}

#endif
