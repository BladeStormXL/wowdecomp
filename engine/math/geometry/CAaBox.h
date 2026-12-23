#ifndef ENGINE_SOURCE_TEMPEST_CAABOX_H
#define ENGINE_SOURCE_TEMPEST_CAABOX_H

#include <cstddef>
#include <cstdint>
#include <xmmintrin.h>
#include "Engine/Source/Tempest/C3Vector.h"

class C44Matrix;

class CAaBox {
    public:
    static CAaBox Bounding(const C3Vector* points, uint32_t count);
    static CAaBox Transform(const CAaBox& box, const C44Matrix& m);

    /* 0000 */ C3Vector b;
    /* 000C */ C3Vector t;

    CAaBox() = default;
    CAaBox(const C3Vector& b, const C3Vector& t);
    explicit CAaBox(const C3Vector& point);
    bool ContainsPoint(const C3Vector& point) const;
    bool ContainsPointExclusive(const C3Vector& point) const;
    bool Intersects(const CAaBox& box) const;
    bool IntersectsXY(const CAaBox& box) const;
    bool IsEmpty() const;
    bool IsInverted() const;
    bool IsValid() const;
    void Expand(float amount);
    void Expand(const C3Vector& amount);
    C3Vector Center() const;
    void Set(float min, float max);
    CAaBox& operator*=(float scale);
    void operator+=(const C3Vector& v);
    CAaBox operator|=(const CAaBox& box);
};

CAaBox operator|(const CAaBox& l, const CAaBox& r);

// OFFSET: 0x0078F370
// The six comparisons at once: which one fails cannot be guessed.
inline bool CAaBox::Intersects(const CAaBox& box) const {
    static_assert(offsetof(CAaBox, t) == 3 * sizeof(float));

    // b.x b.y b.z t.x, then t.x t.y t.z from the four last floats.
    const __m128 bottom = _mm_loadu_ps(&this->b.x);
    const __m128 otherBottom = _mm_loadu_ps(&box.b.x);
    __m128 top = _mm_loadu_ps(&this->b.z);
    __m128 otherTop = _mm_loadu_ps(&box.b.z);
    top = _mm_shuffle_ps(top, top, _MM_SHUFFLE(3, 3, 2, 1));
    otherTop = _mm_shuffle_ps(otherTop, otherTop, _MM_SHUFFLE(3, 3, 2, 1));
    return (_mm_movemask_ps(_mm_and_ps(_mm_cmpge_ps(top, otherBottom), _mm_cmple_ps(bottom, otherTop))) & 7) == 7;
}

#endif
