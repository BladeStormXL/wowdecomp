#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_VERSION_VERSION_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_VERSION_VERSION_H

#include <cstdint>

namespace Blizzard {
namespace Version {

struct FileVersion {
    uint32_t m_major;
    uint32_t m_minor;
    uint32_t m_build;
    uint32_t m_revision;
};

bool GetFileVersion(const char* path, FileVersion& version);

}
}

#endif
