#pragma once

#include <cstdint>
#include "engine/blizzard-core/files/IOUnit.h"
#include "engine/blizzard-core/files/Types.h"

class IOFileUnit : public IOUnitWithIdentifier<'file'> {
    public:
    static IOFileUnit* Create(IOUnitContainer* container, const char* path, int32_t flags);

    Blizzard::File::StreamRecord* m_stream;

    bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) override;
    bool Write(const void* buffer, int64_t offset, uint32_t count) override;
    bool Flush() override;
    bool GetFileSize(int64_t* size) override;
    bool SetFileSize(int64_t size) override;
    void* Win32Handle() override;
    bool Close() override;

    IOFileUnit(Blizzard::File::StreamRecord* stream, bool ownsMemory);
    bool ReadNative(uint32_t offset, const char* path, void* buffer, uint32_t count, uint32_t* bytesRead);
};

class IOUnbufferedFileUnit : public IOFileUnit {
    public:
    void* m_buffer;
    void* m_alignedBuffer;
    uint32_t m_alignMask;
    int64_t m_size;

    bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) override;
    bool Write(const void* buffer, int64_t offset, uint32_t count) override;
    bool GetFileSize(int64_t* size) override;
    bool SetFileSize(int64_t size) override;
    bool Close() override;

    IOUnbufferedFileUnit(Blizzard::File::StreamRecord* stream, bool ownsMemory);
};

namespace System_Mopaq {

IOUnbufferedFileUnit* OpenDiskFile(IOUnitContainer* container, const char* path, int32_t flags);

}
