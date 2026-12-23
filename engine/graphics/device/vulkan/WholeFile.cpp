#include "engine/graphics/device/vulkan/WholeFile.h"
#include <windows.h>

namespace GxVk {

bool WriteWholeFile(const std::string& file, const void* data, size_t bytes) {
    // Not shared: the second client to write cannot open it.
    const std::string temporary = file + ".tmp";
    const HANDLE handle = CreateFileA(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD written = 0;
    const bool whole = WriteFile(handle, data, static_cast<DWORD>(bytes), &written, nullptr) && written == bytes;
    CloseHandle(handle);

    if (whole && MoveFileExA(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        return true;
    }

    DeleteFileA(temporary.c_str());
    return false;
}

} // namespace GxVk
