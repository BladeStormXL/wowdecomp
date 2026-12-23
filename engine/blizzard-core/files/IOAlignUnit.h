#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_IOUNIT_IOALIGNUNIT_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_IOUNIT_IOALIGNUNIT_H

#include <cstdint>
#include "engine/blizzard-core/files/IOUnit.h"

class IOAlignUnit : public IOUnitWithIdentifier<'alig'> {
    public:
    struct CacheBlock {
        int64_t m_offset;
        bool m_dirty;
        uint8_t unused_0009[3];
        uint8_t* m_data;

        bool operator<(const CacheBlock& other) const;
    };

    int64_t m_base;
    int64_t m_size;
    int64_t m_writtenSize;
    uint32_t m_blockSize;
    bool m_largeTransfers;
    bool m_exactSize;
    uint8_t unused_002E[2];
    uint32_t m_bufferAlign;
    bool m_skipCleanOnWrite;
    uint8_t unused_0035[3];
    uint32_t m_blockCount;
    CacheBlock* m_blocks;
    CacheBlock m_block;
    uint8_t* m_alignedBuffer;
    void* m_buffer;

    virtual bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead);
    virtual bool Write(const void* buffer, int64_t offset, uint32_t count);
    virtual bool Flush();
    virtual bool GetFileSize(int64_t* size);
    virtual bool SetFileSize(int64_t size);
    virtual ~IOAlignUnit();
    virtual bool Close();

    static IOAlignUnit* Create(IOUnitContainer* container, int64_t base, uint32_t blockSize, uint32_t blockCount, bool largeTransfers, bool exactSize, uint32_t bufferAlign, bool skipCleanOnWrite, IOUnit* next);
    static IOAlignUnit* Create(IOUnitContainer* container, int64_t base, uint32_t blockSize, uint32_t blockCount, bool largeTransfers, bool exactSize, uint32_t bufferAlign, IOUnit* next);

    IOAlignUnit(int64_t base, uint32_t blockSize, uint32_t blockCount, bool largeTransfers, bool exactSize, uint32_t bufferAlign, bool skipCleanOnWrite, int64_t size, bool ownsMemory, IOUnit* next);
    void AllocateBuffer();
    bool CleanCache();
    bool CleanCacheEntry(uint32_t index);
    uint8_t* GetCachedBlock(int64_t offset, bool dirty);
    void MoveToBack(uint32_t index);
};

#endif
