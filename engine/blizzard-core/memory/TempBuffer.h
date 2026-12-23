#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_MEMORY_TEMPBUFFER_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_MEMORY_TEMPBUFFER_H

#include <cstdint>

namespace Blizzard {
namespace Memory {

template <class T, uint32_t N>
class TempBuffer {
    public:
    uint32_t m_count;
    T* m_data;
    T m_buffer[N];

    TempBuffer(uint32_t count);
    ~TempBuffer();
    void Resize(uint32_t count);
};

}
}

template <class T, uint32_t N>
Blizzard::Memory::TempBuffer<T, N>::TempBuffer(uint32_t count) {
    this->m_count = count;
    this->m_data = count > N ? new T[count] : this->m_buffer;
}

template <class T, uint32_t N>
Blizzard::Memory::TempBuffer<T, N>::~TempBuffer() {
    if (this->m_data != this->m_buffer) {
        delete[] this->m_data;
    }
}

template <class T, uint32_t N>
void Blizzard::Memory::TempBuffer<T, N>::Resize(uint32_t count) {
    if (count > N) {
        if (count != this->m_count) {
            T* data = new T[count];
            uint32_t copy = this->m_count >= count ? count : this->m_count;

            for (uint32_t i = 0; i < copy; i++) {
                data[i] = this->m_data[i];
            }

            if (this->m_data != this->m_buffer) {
                delete[] this->m_data;
            }

            this->m_data = data;
        }
    } else if (this->m_data != this->m_buffer) {
        uint32_t copy = this->m_count >= count ? count : this->m_count;

        for (uint32_t i = 0; i < copy; i++) {
            this->m_buffer[i] = this->m_data[i];
        }

        delete[] this->m_data;
        this->m_data = this->m_buffer;
    }

    this->m_count = count;
}

#endif
