#ifndef ENGINE_SOURCE_STORM_SOURCE_BIGNUM_H
#define ENGINE_SOURCE_STORM_SOURCE_BIGNUM_H

#include <cstdint>
#include <cstring>
#include "engine/storm/storm.h"

class BigNum {
    public:
    BigData* m_data;

    BigNum();
    ~BigNum();
    void FromBinary(const void* data, uint32_t bytes);
    BigNum& PowMod(const BigNum& b, const BigNum& c, const BigNum& d);
    void* ToBinaryBuffer(void* data, uint32_t bytes) const;
};

inline BigNum::BigNum() {
    SBigNew(&this->m_data);
}

inline BigNum::~BigNum() {
    SBigDel(this->m_data);
}

inline void BigNum::FromBinary(const void* data, uint32_t bytes) {
    SBigFromBinary(this->m_data, data, bytes);
}

inline BigNum& BigNum::PowMod(const BigNum& b, const BigNum& c, const BigNum& d) {
    SBigPowMod(this->m_data, b.m_data, c.m_data, d.m_data);
    return *this;
}

inline void* BigNum::ToBinaryBuffer(void* data, uint32_t bytes) const {
    uint32_t written;
    SBigToBinaryBuffer(this->m_data, data, bytes, &written);

    if (written < bytes) {
        memset(static_cast<uint8_t*>(data) + written, 0, bytes - written);
    }

    return data;
}

#endif
