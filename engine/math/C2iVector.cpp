#include <cstdlib>
#include "engine/math/C2iVector.h"

uint32_t C2iVector::MajorAxis() const {
    return abs(this->x) <= abs(this->y);
}

bool operator<(const C2iVector& l, const C2iVector& r) {
    return l.x < r.x && l.y < r.y;
}
