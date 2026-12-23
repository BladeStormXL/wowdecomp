#ifndef ENGINE_SOURCE_TEMPEST_CIMVECTOR_H
#define ENGINE_SOURCE_TEMPEST_CIMVECTOR_H

#include <cstddef>
#include <cstdint>

class C3Vector;

class CImVector {
    public:
    uint8_t b;
    uint8_t g;
    uint8_t r;
    uint8_t a;

    CImVector();
    CImVector(uint8_t b, uint8_t g, uint8_t r, uint8_t a);
    void InterpColor(int32_t t, const CImVector* src);
    void InterpColorRGB(uint32_t t, const CImVector* src);
    void Set(float a, float r, float g, float b);
    CImVector& operator=(const C3Vector& color);
};

inline CImVector::CImVector() {
    this->b = 0;
    this->g = 0;
    this->r = 0;
    this->a = 0;
}

inline CImVector::CImVector(uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
    this->b = b;
    this->g = g;
    this->r = r;
    this->a = a;
}

#endif
