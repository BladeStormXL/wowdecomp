#include "engine/models/M2Data.h"

ubyte4::operator uint32_t() const {
    return *reinterpret_cast<const uint32_t*>(this->b);
}

uint8_t ubyte4::operator[](uint32_t index) const {
    return this->b[index];
}

fixed16::fixed16(float value) {
    if (value < 1.0f) {
        if (value > -1.0f) {
            this->m_value = static_cast<int16_t>(value * 32767.0f + 0.5f);
        } else {
            this->m_value = -32767;
        }
    } else {
        this->m_value = 0x7FFF;
    }
}
