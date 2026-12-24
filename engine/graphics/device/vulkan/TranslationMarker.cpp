#include "engine/graphics/device/vulkan/TranslationMarker.h"
#include <windows.h>

namespace GxVk {

namespace {

constexpr uint32_t MAGIC = 0x4B52414D;

struct Content {
    uint32_t magic = MAGIC;
    uint32_t version = 0;
    /// Another client may open the file before it is gone, and it may not go at all.
    uint32_t ended = 0;
};

/// The system has it from here on, whatever becomes of the client.
void Write(HANDLE file, const Content& content) {
    OVERLAPPED start = {};
    DWORD bytes = 0;
    WriteFile(file, &content, sizeof(content), &bytes, &start);
}

} // namespace

TranslationMarker::TranslationMarker(const std::string& file, uint32_t version) : m_fileName(file) {
    // Nobody else may open it: what a client that runs has is not what a former one left.
    const HANDLE handle = CreateFileA(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        return;
    }

    Content found;
    DWORD bytes = 0;
    this->m_left = ReadFile(handle, &found, sizeof(found), &bytes, nullptr) && bytes == sizeof(found) && found.magic == MAGIC && found.version == version && !found.ended;

    if (this->m_left) {
        CloseHandle(handle);
        return;
    }

    this->m_file = handle;
    Write(handle, { MAGIC, version, 0 });
}

TranslationMarker::~TranslationMarker() {
    if (this->m_file) {
        Write(this->m_file, { MAGIC, 0, 1 });
        CloseHandle(this->m_file);
        DeleteFileA(this->m_fileName.c_str());
    }
}

} // namespace GxVk
