#include <cmath>
#include "engine/math/C3Vector.h"
#include "engine/math/C2Vector.h"
#include "engine/math/c4vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"

C3Vector operator+(const C3Vector& l, const C3Vector& r) {
    C3Vector result;
    result.x = l.x + r.x;
    result.y = l.y + r.y;
    result.z = l.z + r.z;
    return result;
}

void C3Vector::Zero() {
    this->x = 0.0f;
    this->y = 0.0f;
    this->z = 0.0f;
}

C3Vector& C3Vector::operator+=(const C3Vector& v) {
    this->x = v.x + this->x;
    this->y = v.y + this->y;
    this->z = v.z + this->z;
    return *this;
}

C3Vector operator-(const C3Vector& l, const C3Vector& r) {
    C3Vector result;
    result.x = l.x - r.x;
    result.y = l.y - r.y;
    result.z = l.z - r.z;
    return result;
}

bool operator==(const C3Vector& l, const C3Vector& r) {
    return r.x == l.x && r.y == l.y && r.z == l.z;
}

bool operator!=(const C3Vector& l, const C3Vector& r) {
    return r.x != l.x || r.y != l.y || r.z != l.z;
}

C3Vector C3Vector::operator-() const {
    C3Vector result;
    result.x = -this->x;
    result.y = -this->y;
    result.z = -this->z;
    return result;
}

void C3Vector::Normalize() {
    float scale = 1.0f / CMath::sqrt_(this->z * this->z + this->y * this->y + this->x * this->x);
    this->x = this->x * scale;
    this->y = this->y * scale;
    this->z = scale * this->z;
}

C3Vector& C3Vector::operator*=(float s) {
    this->x = this->x * s;
    this->y = this->y * s;
    this->z = s * this->z;
    return *this;
}

C3Vector& C3Vector::operator/=(float s) {
    float scale = 1.0f / s;
    this->x = this->x * scale;
    this->y = scale * this->y;
    this->z = scale * this->z;
    return *this;
}

void C3Vector::NormalizeSafe() {
    float length = this->z * this->z + this->y * this->y + this->x * this->x;

    if (length > 0.00000023841858f) {
        float scale = CMath::sqrtinv_(length);
        this->x = this->x * scale;
        this->y = scale * this->y;
        this->z = scale * this->z;
    }
}

C3Vector C3Vector::Cross(const C3Vector& a, const C3Vector& b) {
    C3Vector result;
    result.x = b.z * a.y - a.z * b.y;
    result.y = a.z * b.x - b.z * a.x;
    result.z = b.y * a.x - b.x * a.y;
    return result;
}

C3Vector C3Vector::Min(const C3Vector& a, const C3Vector& b) {
    C3Vector result;
    float z = b.z <= a.z ? b.z : a.z;
    float y = b.y <= a.y ? b.y : a.y;
    result.x = b.x <= a.x ? b.x : a.x;
    result.y = y;
    result.z = z;
    return result;
}

C3Vector C3Vector::Max(const C3Vector& a, const C3Vector& b) {
    C3Vector result;
    float z = b.z >= a.z ? b.z : a.z;
    float y = b.y >= a.y ? b.y : a.y;
    result.x = b.x >= a.x ? b.x : a.x;
    result.y = y;
    result.z = z;
    return result;
}

C3Vector::C3Vector(const C4Vector& v) {
    this->x = v.x;
    this->y = v.y;
    this->z = v.z;
}

C3Vector::C3Vector(const CImVector& color) {
    this->x = color.r * ONE_OVER_255;
    this->y = color.g * ONE_OVER_255;
    this->z = ONE_OVER_255 * color.b;
}

C3Vector::EAxis C3Vector::MajorAxis() const {
    float y = fabs(this->y);
    float x = fabs(this->x);
    float z = fabs(this->z);

    if (x <= y) {
        if (y > z) {
            return C3AXIS_Y;
        }
    } else if (x > z) {
        return C3AXIS_X;
    }

    return C3AXIS_Z;
}

float C3Vector::Mag() const {
    return CMath::sqrt_(this->SquaredMag());
}

C3Vector::EAxis C3Vector::MinorAxis() const {
    float y = fabs(this->y);
    float x = fabs(this->x);
    float z = fabs(this->z);

    if (x >= y) {
        if (y <= z) {
            return C3AXIS_Y;
        }

        return C3AXIS_Z;
    }

    if (x >= z) {
        return C3AXIS_Z;
    }

    return C3AXIS_X;
}

float C3Vector::SquaredMag() const {
    return this->y * this->y + this->x * this->x + this->z * this->z;
}

C3Vector operator%(const C3Vector& l, const C2Vector& r) {
    C3Vector result;
    result.x = -(r.y * l.z);
    result.y = r.x * l.z;
    result.z = r.y * l.x - l.y * r.x;
    return result;
}

float C3Vector::Distance(const C3Vector& a, const C3Vector& b) {
    float dy = a.y - b.y;
    float dz = a.z - b.z;
    float dx = a.x - b.x;
    return CMath::sqrt_(dx * dx + dz * dz + dy * dy);
}

C3Vector operator*(const C3Vector& l, float r) {
    C3Vector result;
    result.x = l.x * r;
    result.y = l.y * r;
    result.z = r * l.z;
    return result;
}

void C3Vector::Minimize(const C3Vector& v) {
    *this = C3Vector::Min(*this, v);
}

void C3Vector::Maximize(const C3Vector& v) {
    *this = C3Vector::Max(*this, v);
}

C3Vector& C3Vector::operator-=(const C3Vector& v) {
    this->x = this->x - v.x;
    this->y = this->y - v.y;
    this->z = this->z - v.z;
    return *this;
}

void C3Vector::FlushDenormals() {
    if (0.0f != this->x && fabs(this->x) < 0.0000000099999999f) {
        this->x = 0.0f;
    }

    if (0.0f != this->y && fabs(this->y) < 0.0000000099999999f) {
        this->y = 0.0f;
    }

    if (0.0f != this->z && fabs(this->z) < 0.0000000099999999f) {
        this->z = 0.0f;
    }
}
