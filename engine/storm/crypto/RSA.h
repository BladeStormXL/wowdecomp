#ifndef ENGINE_SOURCE_STORM_SOURCE_RSA_H
#define ENGINE_SOURCE_STORM_SOURCE_RSA_H

#include <cstdint>
#include "engine/storm/crypto/BigNum.h"

namespace Crypt {
class RSA {
    public:
    BigNum m_modulus;
    BigNum m_exponent;

    void Prepare(const void* modulus, uint32_t mLength, const void* exponent, uint32_t eLength);
    void Process(uint8_t* data, uint32_t length);
};
}

#endif
