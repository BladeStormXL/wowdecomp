#ifndef ENGINE_SOURCE_TEMPEST_C34MATRIX_H
#define ENGINE_SOURCE_TEMPEST_C34MATRIX_H

#include <cstddef>
#include <cstdint>

class C34Matrix {
    public:
    float a0;
    float a1;
    float a2;
    float b0;
    float b1;
    float b2;
    float c0;
    float c1;
    float c2;
    float d0;
    float d1;
    float d2;

    void RotateAroundZ(float angle);
};

C34Matrix operator*(const C34Matrix& l, const C34Matrix& r);

#endif
