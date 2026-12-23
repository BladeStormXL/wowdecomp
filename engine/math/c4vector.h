#pragma once

#include <cstddef>
#include <cstdint>

class CImVector;

class C4Vector {
    public:
    float x;
    float y;
    float z;
    float w;

    C4Vector() = default;
    C4Vector(const CImVector& color);
    void NormalizeSafe();
};
