#include <cmath>
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/cmath.h"

C2Vector::C2Vector() {
    this->x = 0.0f;
    this->y = 0.0f;
}

C2Vector::C2Vector(float x, float y) {
    this->x = x;
    this->y = y;
}

void C2Vector::NormalizeSafe() {
    float length = this->y * this->y + this->x * this->x;

    if (length > 0.00000023841858f) {
        float scale = 1.0f / CMath::sqrt_(length);
        this->x = this->x * scale;
        this->y = scale * this->y;
    }
}

C2Vector::C2Vector(const C3Vector& v) {
    this->x = v.x;
    this->y = v.y;
}

void C2Vector::Normalize() {
    float scale = 1.0f / CMath::sqrt_(this->x * this->x + this->y * this->y);
    this->x = this->x * scale;
    this->y = scale * this->y;
}
