#ifndef ENGINE_SOURCE_BLIZZARDCORE_INCLUDE_BLIZZARD_UTIL_BUFFER_H
#define ENGINE_SOURCE_BLIZZARDCORE_INCLUDE_BLIZZARD_UTIL_BUFFER_H

#include <cstddef>
#include <cstdint>

namespace Blizzard {
namespace Util {
template <class T, int N>
struct BufferData {
    uint32_t m_elements;
    T* m_data;
    T m_local [N];
};
}
}

namespace Blizzard {
namespace Util {
template <int N, class T>
struct Buffer {
    Blizzard::Util::BufferData<T, N> unused_0000;
};
}
}

#endif
