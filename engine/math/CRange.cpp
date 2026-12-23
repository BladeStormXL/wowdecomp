#include <cstddef>
#include <cstdint>
#include "engine/math/CRange.h"
#include "engine/math/crandom.h"

float CRange::Random(CRndSeed& seed) {
    return CRandom::ufloat_(this->h - this->l, seed) + this->l;
}
