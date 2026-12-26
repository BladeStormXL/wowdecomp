#include <cstdint>
#include <windows.h>
#include "engine/blizzard-core/files/IOFileUnit.h"
#include "engine/blizzard-core/files/File.h"
#include "engine/blizzard-core/memory/MemoryStorm.h"
#include "engine/blizzard-core/text/String.h"
#include "engine/blizzard-core/text/Unicode.h"
#include "engine/storm/storm.h"

bool IOFileUnit::ReadNative(int64_t offset, const char* path, void* buffer, uint32_t count, uint32_t* bytesRead) {
    const uint32_t head = static_cast<uint32_t>(offset & 0xFFF);
    const uint64_t whole = (static_cast<uint64_t>(head) + count + 0xFFF) & ~static_cast<uint64_t>(0xFFF);

    if (offset < 0 || whole > UINT32_MAX) {
        return false;
    }

    const uint32_t size = static_cast<uint32_t>(whole);
    HANDLE file;

    {
        Blizzard::StringConversion_CodepageToUTF8::ToNative native(path);
        file = CreateFileA(native.m_data, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, nullptr);
    }

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool result = false;
    uint8_t* data = static_cast<uint8_t*>(SMemAlloc(size, __FILE__, __LINE__, 0));
    LARGE_INTEGER position;
    position.QuadPart = offset - head;

    if (SetFilePointerEx(file, position, nullptr, FILE_BEGIN)) {
        DWORD read;

        if (ReadFile(file, data, size, &read, nullptr)) {
            // Past the end of the file less is read than what comes before the offset.
            uint32_t available = read > head ? read - head : 0;
            uint32_t amount = available >= count ? count : available;
            Blizzard::String::MemCopy(buffer, data + head, amount);

            if (bytesRead) {
                *bytesRead = amount;
            }

            // Who does not ask how much was read needs all of it.
            result = bytesRead || amount == count;
        }
    }

    SMemFree(data, __FILE__, __LINE__, 0);
    CloseHandle(file);

    return result;
}

IOUnbufferedFileUnit::IOUnbufferedFileUnit(Blizzard::File::StreamRecord* stream, bool ownsMemory) : IOFileUnit(stream, ownsMemory) {
    Blizzard::File::FileInfo* info = Blizzard::File::GetFileInfo(stream);
    this->m_size = info->m_size;

    char root[1024];
    Blizzard::String::Copy(root, info->m_path, Blizzard::File::GetRootChars(info->m_path) + 1);

    DWORD sectorsPerCluster;
    DWORD bytesPerSector;
    DWORD freeClusters;
    DWORD totalClusters;
    BOOL valid;

    {
        Blizzard::StringConversion_CodepageToUTF8::ToNative native(root);
        valid = GetDiskFreeSpaceA(native.m_data, &sectorsPerCluster, &bytesPerSector, &freeClusters, &totalClusters);
    }

    if (!valid || ((bytesPerSector - 1) & bytesPerSector)) {
        this->m_alignMask = 0xFFFF;
    } else {
        this->m_alignMask = bytesPerSector - 1;
    }

    this->m_buffer = Blizzard::Memory::Allocate(this->m_alignMask + 0x100000);
    this->m_alignedBuffer = reinterpret_cast<void*>(~static_cast<uintptr_t>(this->m_alignMask) & (reinterpret_cast<uintptr_t>(this->m_buffer) + this->m_alignMask));
}
