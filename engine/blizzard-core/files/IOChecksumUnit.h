#pragma once

#include <cstdint>
#include "engine/blizzard-core/util/MD5.h"
#include "engine/blizzard-core/files/IOUnit.h"

class IOChecksumUnit : public IOUnitWithIdentifier<'crc '> {
    public:
    struct Job {
        IOChecksumUnit* m_unit;
        const uint8_t* m_data;
        uint32_t m_count;
    };

    static void ChecksumJob(void* param);

    int64_t m_position;
    int64_t m_size;
    void* m_context;
    bool m_readToEnd;
    uint8_t unused_0025[3];

    bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) override;
    bool Write(const void* buffer, int64_t offset, uint32_t count) override;
    bool SetFileSize(int64_t size) override;
    ~IOChecksumUnit() override;
    bool Close() override;
    virtual void SetContext(void* context);
    virtual void Checksum(const uint8_t* data, uint32_t count) = 0;
    virtual bool Finish() = 0;

    IOChecksumUnit(int64_t size, bool readToEnd, IOChecksumUnit** self, bool ownsMemory, IOUnit* next);
    bool Clamp(int64_t offset, uint32_t* count, uint32_t* bytesRead);
    bool GetRange(const uint8_t* data, int64_t offset, uint32_t count, const uint8_t** rangeData, uint32_t* rangeCount);
    bool Update(const uint8_t* data, int64_t offset, uint32_t count);
};

class IOCrcUnit : public IOChecksumUnit {
    public:
    using Callback = bool (*)(void* context, uint32_t crc);

    static IOUnit* Create(IOUnitContainer* container, int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, IOUnit* next);

    Callback m_callback;
    uint32_t m_crc;

    void Checksum(const uint8_t* data, uint32_t count) override;
    bool Finish() override;

    IOCrcUnit(int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, bool ownsMemory, IOUnit* next);
};

class IOMd5Unit : public IOChecksumUnit {
    public:
    using Callback = bool (*)(void* context, const uint8_t* md5);

    static IOUnit* Create(int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, IOUnit* next);
    static IOUnit* Create(IOUnitContainer* container, int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, IOUnit* next);

    Callback m_callback;
    Blizzard::Util::MD5 m_md5;

    void Checksum(const uint8_t* data, uint32_t count) override;
    bool Finish() override;

    IOMd5Unit(int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, bool ownsMemory, IOUnit* next);
};
