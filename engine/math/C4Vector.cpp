#include <cmath>
#include "engine/math/c4vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"

void C4Vector::NormalizeSafe() {
    float length = this->w * this->w + this->z * this->z + this->y * this->y + this->x * this->x;

    if (length > 0.00000023841858f) {
        float scale = 1.0f / CMath::sqrt_(length);
        this->x = this->x * scale;
        this->y = this->y * scale;
        this->z = scale * this->z;
        this->w = scale * this->w;
    }
}

C4Vector::C4Vector(const CImVector& color) {
    this->x = color.r * ONE_OVER_255;
    this->y = color.g * ONE_OVER_255;
    this->z = color.b * ONE_OVER_255;
    this->w = ONE_OVER_255 * color.a;
}
