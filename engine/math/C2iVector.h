#pragma once

#include <cstddef>
#include <cstdint>

class C2iVector {
    public:
    int32_t x;
    int32_t y;

    uint32_t MajorAxis() const;
};

bool operator<(const C2iVector& l, const C2iVector& r);
