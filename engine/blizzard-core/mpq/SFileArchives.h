#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_MOPAQ_SFILEARCHIVES_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_MOPAQ_SFILEARCHIVES_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "engine/blizzard-core/util/Digest.h"
#include "engine/blizzard-core/files/IOUnit.h"
#include "engine/blizzard-core/mpq/Types.h"
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/memory/TempBuffer.h"

namespace Blizzard {
namespace Mopaq {
struct ArchiveOptions;
}
}

namespace System_SFile {

// Attribute groups in the (attributes) file; also selects file checksum callbacks.
enum ATTRIBUTE_FLAGS : uint32_t {
    ATTRIBUTE_FLAG_CRC32 = 1,
    ATTRIBUTE_FLAG_FILETIME = 2,
    ATTRIBUTE_FLAG_MD5 = 4,
    ATTRIBUTE_FLAG_ALL = 7,
};

// BLOCKENTRY::m_flags. Spelling follows the common MPQ_FILE_* names (inferred); each meaning comes
// from the client code that tests it.
enum MPQ_FILE_FLAGS : uint32_t {
    MPQ_FILE_IMPLODE = 0x100, // Sectors decompressed with PKWARE blast.
    MPQ_FILE_COMPRESS = 0x200, // Sectors decompressed with SComp.
    MPQ_FILE_COMPRESS_MASK = 0xFF00,
    MPQ_FILE_ENCRYPTED = 0x10000, // inferred: only tested through MPQ_FILE_ENCRYPTION_MASK.
    MPQ_FILE_FIX_KEY = 0x20000, // The decryption key is adjusted by the block offset and file size.
    MPQ_FILE_ENCRYPTION_MASK = 0xF0000,
    MPQ_FILE_TRANSFORM_MASK = MPQ_FILE_COMPRESS_MASK | MPQ_FILE_ENCRYPTION_MASK,
    MPQ_FILE_SINGLE_UNIT = 0x1000000, // Stored as one unit instead of sectors.
    MPQ_FILE_DELETE_MARKER = 0x2000000, // Reported through the lookup functions' deleted output.
    MPQ_FILE_SECTOR_CRC = 0x4000000, // Per-sector checksums replace the whole-file CRC check.
    MPQ_FILE_EXISTS = 0x80000000,
};

#pragma pack(push, 1)
struct BLOCKENTRY {
    int64_t m_offset;
    uint32_t m_compressedSize;
    uint32_t m_fileSize;
    uint32_t m_flags;
    uint64_t m_fileTime;
    uint32_t m_crc;
    Blizzard::Util::Digest<16> m_md5;
    bool m_md5Check;
};
#pragma pack(pop)

class BitPacked {
    public:
    uint8_t* m_data;
    uint32_t m_bitCount;

    BitPacked(uint32_t bitCount, uint8_t fill);
    ~BitPacked();
    void ReadBits(uint32_t start, uint32_t bits, uint8_t* out, uint32_t outSize) const;
    bool WriteBits(uint32_t start, uint32_t bits, const uint8_t* in, uint32_t inSize);
};

class BlockEntryTable {
    public:
    std::vector<uint32_t> m_flagTable;
    uint32_t m_entryBits;
    uint32_t m_offsetBit;
    uint32_t m_fileSizeBit;
    uint32_t m_compressedSizeBit;
    uint32_t m_flagIndexBit;
    uint32_t m_md5Bit;
    uint32_t m_offsetBits;
    uint32_t m_fileSizeBits;
    uint32_t m_compressedSizeBits;
    uint32_t m_flagIndexBits;
    uint32_t m_md5Bits;
    uint32_t m_hashEntryBits;
    uint32_t m_hashExtraBits;
    int32_t m_hashBits;
    BitPacked* m_hashes;
    BitPacked* m_entries;
    uint32_t m_count;
    std::vector<uint64_t> m_fileTimes;
    std::vector<uint32_t> m_crcs;
    std::vector<Blizzard::Util::Digest<16>> m_md5s;
    uint32_t m_tableFlags;

    BlockEntryTable(uint32_t count, uint32_t flags);
    ~BlockEntryTable();
    void AddFlags(uint32_t flags);
    BLOCKENTRY* GetMaxima(BLOCKENTRY* maxima, const std::vector<BLOCKENTRY>& entries);
    void InitializeHashCheckTable(int32_t bits);
    bool PackEntry(uint32_t index, const BLOCKENTRY* entry);
    void SetLayout(BLOCKENTRY& maxima);
    bool UnpackEntry(uint32_t index, BLOCKENTRY* entry);
    void UpdateLayout();
};

class HashEntryTable {
    public:
    static uint64_t CalculateHash(const char* name);

    uint32_t unk_0000;
    uint32_t unused_0004;
    uint32_t m_indexBits;
    uint8_t* m_tags;
    BitPacked* m_indices;
    uint32_t m_slotCount;
    int32_t m_hashBits;
    uint8_t unused_001C[4];
    uint64_t m_hashMask;
    uint64_t m_hashTopBit;
    uint32_t m_entryBits;

    HashEntryTable(uint32_t count, int32_t hashBits);
    ~HashEntryTable();
    bool AddEntry(const char* name, uint32_t blockIndex, BlockEntryTable* blocks);
    uint32_t GetEntry(const uint64_t& hash, BlockEntryTable* blocks);
    void SetHashBits(int32_t bits);
};

struct HASHENTRY {
    uint32_t m_hashA;
    uint32_t m_hashB;
    uint16_t m_locale;
    uint8_t m_platform;
    uint8_t m_reserved;
    uint32_t m_blockIndex;
};

// Archive block signatures, "MPQ" and "MPQ" read as little-endian
// uint32. The 0x1B block carries the user data size and the archive offset.
static const uint32_t MPQ_HEADER_SIGNATURE = 0x1A51504D;
static const uint32_t MPQ_USER_DATA_SIGNATURE = 0x1B51504D;

#pragma pack(push, 4)
struct MPQHEADER {
    uint32_t m_magic;
    uint32_t m_headerSize;
    uint32_t m_archiveSize;
    uint16_t m_formatVersion;
    uint16_t m_sectorSizeShift;
    uint32_t m_hashTablePos;
    uint32_t m_blockTablePos;
    uint32_t m_hashTableSize;
    uint32_t m_blockTableSize;
    uint64_t m_hiBlockTablePos;
    uint16_t m_hashTablePosHi;
    uint16_t m_blockTablePosHi;
};
#pragma pack(pop)

struct ArchiveBuffers {
    Blizzard::Memory::TempBuffer<uint8_t, 4> unused_0000;
    Blizzard::Memory::TempBuffer<uint8_t, 256> unused_000C;
    Blizzard::Memory::TempBuffer<uint8_t, 256> unused_0114;
    std::string unused_021C;

    ~ArchiveBuffers();
};

class DirectPathIndex;

class ARCHIVEREC {
    public:
    static bool WriteArchiveChanges(ARCHIVEREC* archive);

    Blizzard::Lock::RMutex mutex;
    IOUnit* file;
    int32_t priority;
    int32_t id;
    ARCHIVEREC* parent;
    MPQHEADER header;
    uint32_t unused_0054;
    int64_t archiveOffset;
    int64_t archiveEnd;
    int64_t userDataOffset;
    uint32_t userDataSize;
    uint32_t flags;
    uint32_t sectorsize;
    uint32_t unk_007C;
    bool compressedTables;
    uint8_t unused_0081[3];
    char name[260];
    std::string directPath;
    BlockEntryTable* blockEntryTable;
    HashEntryTable* hashEntryTable;
    std::vector<BLOCKENTRY> blocktable;
    std::vector<HASHENTRY> hashtable;
    std::map<Blizzard::Util::Digest<16>, uint32_t> blockKeys;
    bool blockKeysBuilt;
    bool tablesInitialized;
    uint16_t locale;
    uint8_t platform;
    uint8_t unused_01DD[3];
    uint32_t attributeFlags;
    std::vector<Blizzard::Mopaq::CompressionAlgorithm> compression;
    uint32_t unused_01F4;
    ArchiveBuffers* buffers;
    bool (*m_closeCallback)(ARCHIVEREC* archive);
    uint32_t unk_0200;
    std::map<std::string, bool> listfile;
    bool listfileLoaded;
    uint8_t unused_0211[3];
    int32_t listfileRefcount;
    int64_t dataEnd;
    Blizzard::Lock::Atomic internalRefs;
    Blizzard::Lock::Atomic externalRefs;
    // Not in the stock client: the files of the folder opened as this archive.
    DirectPathIndex* directIndex;

    ARCHIVEREC();
    ~ARCHIVEREC();
    bool AcquireListfileUncompressedBlockHash();
    void BuildBlockKeys();
    void BuildBlockTable();
    void ConvertToNewHashTableFormat();
    bool FillNewHashTable(int32_t hashBits);
    BLOCKENTRY GetBlockEntry(uint32_t index);
    bool IncreaseHashBits(int32_t* hashBits);
    void InitializeTables();
    void PackBlockTable();
    bool ReadAdditionalAttributes();
    void ReleaseListfile();
    bool RemoveInternalArchiveRef();
    void SetBlockCrc(uint32_t index, uint32_t crc);
    void SetBlockEntry(uint32_t index, const BLOCKENTRY& entry);
    void SetBlockFileTime(uint32_t index, uint64_t fileTime);
    void SetBlockMd5(uint32_t index, const Blizzard::Util::Digest<16>& md5);
    void SetMD5Check(uint32_t index, bool enabled);
};

struct FileLookup {
    bool m_checkedDisk;
    uint8_t unused_0001[3];
    ARCHIVEREC* m_archive;
    uint32_t m_hashIndex;
    uint32_t m_blockIndex;
    char* m_path;
};

class ArchivePtr {
    public:
    ARCHIVEREC* archive;
    bool locked;
    uint8_t unused_0005[3];

    ArchivePtr(ARCHIVEREC* archive);
    ~ArchivePtr();
    void Reset(ARCHIVEREC* handle);
};

template <class T>
class HeapArray {
    public:
    uint32_t m_count;
    T* m_data;

    HeapArray(uint32_t count);
    ~HeapArray();
};

extern Blizzard::Util::Digest<16> s_emptyMd5;
extern Blizzard::Lock::Atomic s_nextArchiveId;
extern uint32_t s_lastError;

char* BackslashPath(const char* path, char* buffer, uint32_t size);
bool CheckFileExistsOnDisk(const char* name, uint32_t flags, char* result);
bool IsInterfaceCodeName(const char* name);
void ConvertRelativePathName(const char* path, char* result);
bool CreateArchiveView(IOUnit* file, const char* name, int32_t priority, uint32_t userDataSize, ARCHIVEREC** result, const Blizzard::Mopaq::ArchiveOptions* options);
uint32_t FindBlockEntry(ARCHIVEREC* archive, const Blizzard::Util::Digest<16>& md5, bool* deleted);
void FinishFileWrite(void* context, uint32_t size);
ARCHIVEREC* GetArchivePtr(ARCHIVEREC* handle, bool addRef);
int64_t GetDataEnd(ARCHIVEREC* archive);
bool InitEmptyTables(ARCHIVEREC* archive, uint32_t hashCount);
bool OpenDirectPathAsArchive(const char* path, int32_t priority, uint32_t flags, ARCHIVEREC** result);
bool PrepareArchiveForWriting(ARCHIVEREC* archive);
bool RebuildHashTable(ARCHIVEREC* archive, uint32_t hashSize);
bool s_OpenArchive(ARCHIVEREC* archive, uint32_t flags, ARCHIVEREC** result);
uint32_t SearchHashTable(ARCHIVEREC* archive, const char* name, bool matchNeutral, bool* deleted);
bool SetFileCrc(void* context, uint32_t crc);
bool SetFileMd5(void* context, const uint8_t* md5);

}

int32_t FindFileInOneArchive(System_SFile::ARCHIVEREC* archive, const char* name, const uint64_t& hash, const Blizzard::Util::Digest<16>& md5, uint32_t flags, System_SFile::FileLookup* lookup);
int32_t GetFileBlockEntry(System_SFile::ARCHIVEREC* handle, const char* name, const Blizzard::Util::Digest<16>& md5, uint32_t flags, System_SFile::ARCHIVEREC** archiveOut, System_SFile::ARCHIVEREC** recordOut, uint32_t* blockIndex, uint32_t* hashIndex, char* path);

namespace Blizzard {
namespace Mopaq {

bool SFileAuthenticateArchiveEx(System_SFile::ARCHIVEREC* handle, AuthResult* result, const uint8_t* modulus, uint32_t modulusSize, const uint8_t* exponent, uint32_t exponentSize, const char* salt);
struct ArchiveOptions {
    uint32_t m_sectorSize;
    uint32_t unk_0004;
    bool m_compressedTables;
    uint8_t unused_0009[3];
};

bool SFileCloseArchive(System_SFile::ARCHIVEREC* handle);
bool SFileCreateArchive(const char* path, int32_t priority, uint32_t userDataSize, System_SFile::ARCHIVEREC** result, const ArchiveOptions* options);
bool SFileEnableDirectAccess(uint32_t enable);
int32_t SFileFileExists(System_SFile::ARCHIVEREC* handle, const char* name, uint32_t flags, System_SFile::ARCHIVEREC** archiveOut);
bool SFileGetFileDetails(System_SFile::ARCHIVEREC* handle, const char* name, System_SFile::ARCHIVEREC** archiveOut, int64_t* offset, uint32_t* size);
int32_t SFileFileIsLocal(const char* name, int32_t flags);
bool SFileGetIsLocalAmount(const char* name, int64_t& local, int64_t& total);
bool SFileMakeFileLocal(const char* name, int32_t priority, bool wait);
uint32_t SFileGetLastError();
bool SFileOpenArchive(const char* path, int32_t priority, uint32_t flags, System_SFile::ARCHIVEREC** result);
bool SFileOpenArchive(IOUnit* file, const char* name, int32_t priority, uint32_t flags, System_SFile::ARCHIVEREC** result);
bool SFileOpenArchiveView(System_SFile::ARCHIVEREC* handle, const char* name, int32_t priority, System_SFile::ARCHIVEREC** result);
bool SFileSetBasePath(const char* path);

}
}

template <class T>
System_SFile::HeapArray<T>::HeapArray(uint32_t count) {
    this->m_count = count;
    this->m_data = count ? new T[count] : nullptr;
}

template <class T>
System_SFile::HeapArray<T>::~HeapArray() {
    delete[] this->m_data;
}

#endif
