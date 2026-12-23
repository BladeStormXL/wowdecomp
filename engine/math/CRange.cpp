#include <cstddef>
#include <cstdint>
#include "engine/math/CRange.h"
#include "engine/math/crandom.h"

// VERIFY: 1d48f892 auto
// OFFSET: 0x004C5D40
float CRange::Random(CRndSeed& seed) {
    return CRandom::ufloat_(this->h - this->l, seed) + this->l;
}
