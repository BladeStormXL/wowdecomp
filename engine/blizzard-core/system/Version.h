#pragma once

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
