#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_UTIL_SBIG_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_UTIL_SBIG_H

#include <cstdint>
#include <vector>
#include "engine/blizzard-core/util/SHA1.h"

namespace Blizzard {

class BigBuffer {
    public:
    mutable std::vector<uint32_t> m_data;
    uint32_t m_offset;

    BigBuffer();
    uint32_t& operator[](uint32_t index);
    uint32_t operator[](uint32_t index) const;
    void Clear();
    uint32_t Count() const;
    int32_t IsUsed(uint32_t index) const;
    void SetCount(uint32_t count);
    void SetOffset(uint32_t offset);
    void Trim() const;

    private:
    void GrowToFit(uint32_t index);
};

class BigStack {
    public:
    BigBuffer m_buffer[16];
    uint32_t m_used;

    BigStack();
    ~BigStack();
    BigBuffer& Alloc(uint32_t* count);
    void Free(uint32_t count);
    BigBuffer& MakeDistinct(BigBuffer& orig, int32_t required);
    void UnmakeDistinct(BigBuffer& orig, BigBuffer& distinct);
};

class BigData {
    public:
    BigBuffer m_primary;
    mutable BigStack m_stack;
    mutable std::vector<uint8_t> m_output;

    std::vector<uint8_t>& Output() const;
    BigBuffer& Primary();
    const BigBuffer& Primary() const;
    BigStack& Stack() const;
};

class BigNum {
    public:
    BigData* m_data;

    BigNum();
    ~BigNum();
    void FromBinary(const void* data, uint32_t bytes);
    BigNum& PowMod(const BigNum& b, const BigNum& c, const BigNum& d);
    void* ToBinaryBuffer(void* data, uint32_t bytes) const;
};

namespace Crypt {
class RSA {
    public:
    BigNum m_modulus;
    BigNum m_exponent;

    void Prepare(const void* modulus, uint32_t mLength, const void* exponent, uint32_t eLength);
    void Process(uint8_t* data, uint32_t length);
};
}

namespace Util {
template <class T>
class Array {
    public:
    uint32_t m_count;
    T* m_data;

    Array();
    void SetCount(uint32_t count);
};
}

struct SSignatureData {
    uint32_t modulusSize;
    uint32_t pubExponentSize;
    uint32_t magicBufferUsed;
    uint32_t magicBufferSize;
    Util::Array<uint8_t> magicBuffer;
    SHA1 sha;
};

void SBigDel(BigData* num);
void SBigFromBinary(BigData* num, const void* data, uint32_t bytes);
void SBigNew(BigData** num);
void SBigPowMod(BigData* a, const BigData* b, const BigData* c, const BigData* d);
void SBigToBinaryBuffer(const BigData* num, void* data, uint32_t maxBytes, uint32_t* bytes);

void SSignatureVerifyStream_Begin(SSignatureData** token, uint32_t modulusSize, uint32_t pubExponentSize);
bool SSignatureVerifyStream_Finish(SSignatureData* token, const uint8_t* modulus, const uint8_t* pubExponent);
void SSignatureVerifyStream_ProvideData(SSignatureData* token, const uint8_t* data, uint32_t size);

}

template <class T>
Blizzard::Util::Array<T>::Array() {
    this->m_data = nullptr;
    this->m_count = 0;
}

template <class T>
void Blizzard::Util::Array<T>::SetCount(uint32_t count) {
    if (count) {
        if (count != this->m_count) {
            T* data = new T[count];
            uint32_t keep = this->m_count < count ? this->m_count : count;

            for (uint32_t i = 0; i < keep; i++) {
                data[i] = this->m_data[i];
            }

            if (this->m_data) {
                delete[] this->m_data;
            }

            this->m_data = data;
        }
    } else if (this->m_data) {
        delete[] this->m_data;
        this->m_data = nullptr;
    }

    this->m_count = count;
}

#endif
