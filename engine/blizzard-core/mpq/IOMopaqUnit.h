#pragma once

#include <cstdint>
#include <vector>
#include "engine/blizzard-core/util/Digest.h"
#include "engine/blizzard-core/files/IOUnit.h"
#include "engine/blizzard-core/mpq/SFileArchives.h"
#include "engine/blizzard-core/mpq/Types.h"
#include "engine/blizzard-core/memory/TempBuffer.h"

class IOMopaqUnit : public IOUnitWithIdentifier<'mpq '> {
    public:
    uint32_t m_position;
    System_SFile::ARCHIVEREC* m_archive;
    Blizzard::Memory::TempBuffer<char, 260> m_name;

    ~IOMopaqUnit() override;
    bool Close() override;
    virtual System_SFile::ARCHIVEREC* GetArchive();
    virtual const char* GetName();
    virtual const char* GetPath() = 0;
    virtual bool GetCompressedSize(int64_t* size) = 0;
    virtual IOUnit* GetBaseUnit() = 0;
    virtual int64_t GetOffset() = 0;
    virtual uint64_t GetFileTime() = 0;
    virtual uint32_t GetCrc() = 0;
    virtual uint32_t GetFlags() = 0;
    virtual bool MarkDeleted() = 0;
    virtual bool IsEncrypted() = 0;

    IOMopaqUnit(System_SFile::ARCHIVEREC* archive, const char* name, bool ownsMemory, IOUnit* next);
};

class IOMpqArchiveUnit : public IOMopaqUnit {
    public:
    uint32_t m_blockIndex;
    System_SFile::BLOCKENTRY m_blockEntry;

    bool GetFileSize(int64_t* size) override;
    bool SetFileSize(int64_t size) override;
    ~IOMpqArchiveUnit() override;
    const char* GetPath() override;
    bool GetCompressedSize(int64_t* size) override;
    IOUnit* GetBaseUnit() override;
    int64_t GetOffset() override;
    uint64_t GetFileTime() override;
    uint32_t GetCrc() override;
    uint32_t GetFlags() override;
    bool MarkDeleted() override;
    bool IsEncrypted() override;

    IOMpqArchiveUnit(System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, bool ownsMemory, IOUnit* next);
};

class IOMpqArchiveReadUnit : public IOMpqArchiveUnit {
    public:
    static IOMpqArchiveReadUnit* Create(IOUnitContainer* container, System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, IOUnit* next);

    bool Write(const void* buffer, int64_t offset, uint32_t count) override;

    IOMpqArchiveReadUnit(System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, bool ownsMemory, IOUnit* next);
};

class IOMpqArchiveWriteUnit : public IOMpqArchiveUnit {
    public:
    static IOMpqArchiveWriteUnit* Create(IOUnitContainer* container, System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, IOUnit* next);

    bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) override;

    IOMpqArchiveWriteUnit(System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, bool ownsMemory, IOUnit* next);
};

class IOMpqDiskUnit : public IOMopaqUnit {
    public:
    static IOMpqDiskUnit* Create(IOUnitContainer* container, System_SFile::ARCHIVEREC* archive, const char* name, const char* path, IOUnit* next);

    Blizzard::Memory::TempBuffer<char, 260> m_path;

    ~IOMpqDiskUnit() override;
    const char* GetPath() override;
    bool GetCompressedSize(int64_t* size) override;
    IOUnit* GetBaseUnit() override;
    int64_t GetOffset() override;
    uint64_t GetFileTime() override;
    uint32_t GetCrc() override;
    uint32_t GetFlags() override;
    bool MarkDeleted() override;
    bool IsEncrypted() override;

    IOMpqDiskUnit(System_SFile::ARCHIVEREC* archive, const char* name, const char* path, bool ownsMemory, IOUnit* next);
};

class IOMopaqSectorReadUnit : public IOUnitWithIdentifier<'mpqR'> {
    public:
    struct SectorJob {
        IOMopaqSectorReadUnit* m_unit;
        uint32_t m_first;
        uint32_t m_end;
        uint8_t* m_scratch;
        uint32_t m_scratchSize;
        uint8_t* m_dest;
        uint32_t m_scratchLeft;
        uint8_t* m_destCursor;
        bool m_success;
        uint8_t unused_0021[3];
    };

    static IOUnit* Create(IOUnitContainer* container, uint32_t fileSize, uint32_t compressedSize, uint32_t sectorSize, uint32_t flags, uint32_t key, IOUnit* next);
    static IOUnit* CreateSingle(IOUnitContainer* container, uint32_t fileSize, uint32_t compressedSize, uint32_t flags, uint32_t key, IOUnit* next);
    static bool DecompressBlocks(IOMopaqSectorReadUnit* unit, uint32_t offset, uint32_t size, uint8_t* source, uint32_t first, uint32_t count, uint8_t* dest);
    static void DecompressSectors(void* param);
    static void ReadSectors(SectorJob* job);
    static bool VerifyBlocks(IOMopaqSectorReadUnit* unit, uint32_t offset, uint32_t size, uint8_t* source, uint32_t first, uint32_t count, uint8_t* dest);

    Blizzard::Memory::TempBuffer<uint32_t, 10> m_sectorOffsets;
    Blizzard::Memory::TempBuffer<uint32_t, 8> m_checksums;
    uint32_t m_sectorSize;
    uint32_t m_lastSectorSize;
    uint32_t m_flags;
    uint32_t m_key;
    uint32_t m_fileSize;

    bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) override;
    bool Write(const void* buffer, int64_t offset, uint32_t count) override;
    bool Flush() override;
    bool GetFileSize(int64_t* size) override;
    bool SetFileSize(int64_t size) override;
    ~IOMopaqSectorReadUnit() override;
    bool Close() override;

    IOMopaqSectorReadUnit(uint32_t fileSize, uint32_t compressedSize, uint32_t sectorCount, uint32_t sectorSize, uint32_t flags, uint32_t key, bool ownsMemory, IOUnit* next);
    IOMopaqSectorReadUnit(uint32_t fileSize, uint32_t compressedSize, uint32_t flags, uint32_t key, bool ownsMemory, IOUnit* next);
    uint32_t CountCompressed(uint32_t first, uint32_t end);
    uint32_t CountUncompressed(uint32_t first, uint32_t end);
    bool DecompressRun(uint32_t first, uint32_t count, uint8_t** dest, uint8_t** scratch, uint32_t* scratchLeft);
    bool LoadSectorTable();
    bool ReadRun(uint32_t first, uint32_t count, uint8_t** dest, uint8_t** scratch, uint32_t* scratchLeft);
    bool VerifyRun(uint32_t first, uint32_t count, uint8_t** dest, uint8_t** scratch, uint32_t* scratchLeft);
};

class IOMopaqSectorWriteUnit : public IOUnitWithIdentifier<'mpqW'> {
    public:
    using Callback = void (*)(void* context, uint32_t size);

    struct CompressJob {
        IOMopaqSectorWriteUnit* m_unit;
        const uint8_t* m_src;
        uint8_t* m_dst;
        uint32_t m_sectorSize;
        uint32_t m_size;
        uint32_t* m_sizes;
        uint32_t* m_checksums;
        bool m_success;
        uint8_t unused_001D[3];
    };

    static void CompressBlock(void* param);
    static IOUnit* Create(IOUnitContainer* container, const std::vector<Blizzard::Mopaq::CompressionAlgorithm>& compression, uint32_t fileSize, uint32_t sectorSize, Callback callback, IOMopaqSectorWriteUnit** self, IOUnit* next);
    static IOUnit* CreateSingle(IOUnitContainer* container, const std::vector<Blizzard::Mopaq::CompressionAlgorithm>& compression, uint32_t fileSize, Callback callback, IOMopaqSectorWriteUnit** self, IOUnit* next);

    uint32_t m_fileSize;
    Blizzard::Memory::TempBuffer<uint32_t, 8> m_checksums;
    bool m_hasChecksums;
    uint8_t unused_003D[3];
    Blizzard::Memory::TempBuffer<uint32_t, 10> m_sectorOffsets;
    uint32_t m_sectorSize;
    uint32_t m_sectorIndex;
    std::vector<Blizzard::Mopaq::CompressionAlgorithm> m_compression;
    Callback m_callback;
    void* m_context;

    bool Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) override;
    bool Write(const void* buffer, int64_t offset, uint32_t count) override;
    bool GetFileSize(int64_t* size) override;
    bool SetFileSize(int64_t size) override;
    ~IOMopaqSectorWriteUnit() override;
    bool Close() override;
    virtual void SetContext(void* context);

    IOMopaqSectorWriteUnit(const std::vector<Blizzard::Mopaq::CompressionAlgorithm>& compression, uint32_t fileSize, uint32_t sectorCount, uint32_t sectorSize, Callback callback, IOMopaqSectorWriteUnit** self, bool ownsMemory, IOUnit* next);
    IOMopaqSectorWriteUnit(const std::vector<Blizzard::Mopaq::CompressionAlgorithm>& compression, uint32_t fileSize, Callback callback, IOMopaqSectorWriteUnit** self, bool ownsMemory, IOUnit* next);
};
