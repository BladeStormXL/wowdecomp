#include <cstdint>
#include "engine/storm/storm.h"
#include "engine/base/BitArray.h"

CBitArray::CBitArray() {
    this->m_array = nullptr;
    this->m_size = 0;
    this->m_ownsArray = false;
}

int32_t CBitArray::Get(uint32_t bitIdx) const {
    STORM_ASSERT(m_array);
    STORM_ASSERT(bitIdx<m_size);

    return (this->m_array[bitIdx >> 3] & (1 << (bitIdx & 7))) != 0;
}

void CBitArray::Set(uint32_t bitIdx, bool value) {
    STORM_ASSERT(m_array);
    STORM_ASSERT(bitIdx<m_size);

    char* byte = &this->m_array[bitIdx >> 3];
    char mask = 1 << (bitIdx & 7);

    if (value) {
        *byte |= mask;
    } else {
        *byte &= ~mask;
    }
}

CBitArray::~CBitArray() {
    if (this->m_array && this->m_ownsArray) {
        delete[] this->m_array;
    }
}

void CBitArray::SetRawData(char* data, uint32_t size, bool owned) {
    if (this->m_array && this->m_ownsArray) {
        delete[] this->m_array;
    }

    this->m_array = data;
    this->m_size = size;
    this->m_ownsArray = owned;
}
