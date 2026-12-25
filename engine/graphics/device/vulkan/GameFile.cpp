#include "engine/graphics/device/vulkan/GameFile.h"
#include <algorithm>
#include "engine/blizzard-core/files/SFile2-Core.h"

namespace GxVk {

namespace {

/** While it lives, a read of this thread that fails says so and no more. */
class FailingReads {
    public:
    FailingReads() { SFile::SetReadFatal(false); }
    ~FailingReads() { SFile::SetReadFatal(true); }
    FailingReads(const FailingReads&) = delete;
    FailingReads& operator=(const FailingReads&) = delete;
};

struct OpenedFile {
    SFileImpl* file = nullptr;

    OpenedFile() = default;
    OpenedFile(const OpenedFile&) = delete;
    OpenedFile& operator=(const OpenedFile&) = delete;

    ~OpenedFile() {
        if (this->file) {
            SFileCloseFile(this->file);
        }
    }
};

/// SFile::OpenEx: the files loose in the folder of the game too, which the client leaves out for who does not ask.
constexpr uint32_t LOOSE_TOO = 1;

} // namespace

bool ReadGameFile(const std::string& name, size_t most, std::vector<std::byte>& bytes) {
    bytes.clear();
    const FailingReads failing;
    OpenedFile opened;

    if (!SFile::OpenEx(nullptr, name.c_str(), LOOSE_TOO, &opened.file)) {
        return false;
    }

    uint32_t high = 0;
    const uint32_t size = SFileGetFileSize(opened.file, &high);

    if (!size || high || size > most) {
        return false;
    }

    bytes.resize(size);
    uint32_t read = 0;

    if (!SFileReadFile(opened.file, bytes.data(), size, &read, nullptr, 0) || read != size) {
        bytes.clear();
        return false;
    }

    return true;
}

bool ReadGameFileStart(const std::string& name, size_t most, std::vector<std::byte>& bytes, uint64_t& fileBytes) {
    bytes.clear();
    fileBytes = 0;
    const FailingReads failing;
    OpenedFile opened;

    if (!SFile::OpenEx(nullptr, name.c_str(), LOOSE_TOO, &opened.file)) {
        return false;
    }

    uint32_t high = 0;
    const uint32_t size = SFileGetFileSize(opened.file, &high);

    if (!size || high) {
        return false;
    }

    const uint32_t wanted = static_cast<uint32_t>(std::min<size_t>(size, most));
    bytes.resize(wanted);
    uint32_t read = 0;

    if (!SFileReadFile(opened.file, bytes.data(), wanted, &read, nullptr, 0) || read != wanted) {
        bytes.clear();
        return false;
    }

    fileBytes = size;
    return true;
}

} // namespace GxVk
