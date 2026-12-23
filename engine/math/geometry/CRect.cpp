#include "engine/math/C2Vector.h"
#include "engine/math/geometry/CRect.h"

bool CRect::ContainsPoint(const C2Vector& point) const {
    return this->minX < point.x && this->maxX > point.x && this->minY < point.y && this->maxY > point.y;
}

bool CRect::IsPointInside(const C2Vector& point) const {
    return this->minX <= point.x && this->maxX >= point.x && this->minY <= point.y && this->maxY >= point.y;
}

CRect CRect::operator&=(const CRect& r) {
    *this = *this & r;
    return *this;
}

CRect operator&(const CRect& l, const CRect& r) {
    float maxX = r.maxX <= l.maxX ? r.maxX : l.maxX;
    float maxY = r.maxY <= l.maxY ? r.maxY : l.maxY;
    float minX = r.minX >= l.minX ? r.minX : l.minX;

    CRect result;
    result.minY = r.minY >= l.minY ? r.minY : l.minY;
    result.minX = minX;
    result.maxY = maxY;
    result.maxX = maxX;
    return result;
}

CRect operator|(const CRect& l, const CRect& r) {
    float maxX = r.maxX >= l.maxX ? r.maxX : l.maxX;
    float maxY = r.maxY >= l.maxY ? r.maxY : l.maxY;
    float minX = r.minX <= l.minX ? r.minX : l.minX;

    CRect result;
    result.minY = r.minY <= l.minY ? r.minY : l.minY;
    result.minX = minX;
    result.maxY = maxY;
    result.maxX = maxX;
    return result;
}

CRect operator+(const CRect& l, const CRect& r) {
    CRect result;
    result.minY = l.minY + r.minY;
    result.minX = l.minX + r.minX;
    result.maxY = l.maxY + r.maxY;
    result.maxX = l.maxX + r.maxX;
    return result;
}

CRect operator/(const CRect& l, const CRect& r) {
    CRect result;
    result.minY = l.minY / r.minY;
    result.minX = l.minX / r.minX;
    result.maxY = l.maxY / r.maxY;
    result.maxX = l.maxX / r.maxX;
    return result;
}

bool operator!=(const CRect& l, const CRect& r) {
    return r.minY != l.minY || r.minX != l.minX || r.maxY != l.maxY || r.maxX != l.maxX;
}

