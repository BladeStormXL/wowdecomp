#include <algorithm>
#include <cstdint>
#include <cstring>
#include <new>
#include "engine/blizzard-core/files/IOUnitContainer.h"
#include "engine/blizzard-core/mpq/IOMopaqUnit.h"
#include "engine/blizzard-core/mpq/MPQEncrypt.h"
#include "engine/blizzard-core/mpq/MPQGlobals.h"
#include "engine/blizzard-core/mpq/SComp.h"
#include "engine/blizzard-core/mpq/SFile.h"
#include "engine/blizzard-core/files/File.h"
#include "engine/base/Processor.h"
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/text/String.h"
#include "third-party/zlib/zlib.h"

IOMopaqUnit::IOMopaqUnit(System_SFile::ARCHIVEREC* archive, const char* name, bool ownsMemory, IOUnit* next) : IOUnitWithIdentifier<'mpq '>(next, ownsMemory), m_position(0), m_archive(archive), m_name((name ? static_cast<uint32_t>(strlen(name)) : 0) + 1) {
    Blizzard::String::Copy(this->m_name.m_data, name, this->m_name.m_count);

    if (this->m_archive) {
        this->m_archive->internalRefs.Increment();
    }
}

IOMopaqUnit::~IOMopaqUnit() = default;

bool IOMopaqUnit::Close() {
    if (this->m_archive) {
        this->m_archive->RemoveInternalArchiveRef();
    }

    return true;
}

System_SFile::ARCHIVEREC* IOMopaqUnit::GetArchive() {
    return this->m_archive;
}

const char* IOMopaqUnit::GetName() {
    return this->m_name.m_data;
}

IOMpqArchiveUnit::IOMpqArchiveUnit(System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, bool ownsMemory, IOUnit* next) : IOMopaqUnit(archive, name, ownsMemory, next) {
    this->m_blockIndex = blockIndex;
    this->m_blockEntry = archive->GetBlockEntry(blockIndex);
}

bool IOMpqArchiveUnit::GetFileSize(int64_t* size) {
    *size = this->m_blockEntry.m_fileSize;
    return true;
}

bool IOMpqArchiveUnit::SetFileSize(int64_t size) {
    return false;
}

IOMpqArchiveUnit::~IOMpqArchiveUnit() = default;

const char* IOMpqArchiveUnit::GetPath() {
    return this->GetName();
}

bool IOMpqArchiveUnit::GetCompressedSize(int64_t* size) {
    *size = this->m_blockEntry.m_compressedSize;
    return true;
}

IOUnit* IOMpqArchiveUnit::GetBaseUnit() {
    return this->m_archive->file;
}

int64_t IOMpqArchiveUnit::GetOffset() {
    return this->m_blockEntry.m_offset;
}

uint64_t IOMpqArchiveUnit::GetFileTime() {
    return this->m_blockEntry.m_fileTime;
}

uint32_t IOMpqArchiveUnit::GetCrc() {
    return this->m_blockEntry.m_crc;
}

uint32_t IOMpqArchiveUnit::GetFlags() {
    return this->m_blockEntry.m_flags;
}

bool IOMpqArchiveUnit::MarkDeleted() {
    this->m_blockEntry.m_flags |= System_SFile::MPQ_FILE_DELETE_MARKER;
    this->m_archive->SetBlockEntry(this->m_blockIndex, this->m_blockEntry);
    return true;
}

bool IOMpqArchiveUnit::IsEncrypted() {
    return (this->m_blockEntry.m_flags & System_SFile::MPQ_FILE_ENCRYPTION_MASK) != 0;
}

IOMpqArchiveReadUnit* IOMpqArchiveReadUnit::Create(IOUnitContainer* container, System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOMpqArchiveReadUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMpqArchiveReadUnit(archive, name, blockIndex, ownsMemory, next);
}

IOMpqArchiveReadUnit::IOMpqArchiveReadUnit(System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, bool ownsMemory, IOUnit* next) : IOMpqArchiveUnit(archive, name, blockIndex, ownsMemory, next) {
}

bool IOMpqArchiveReadUnit::Write(const void* buffer, int64_t offset, uint32_t count) {
    return false;
}

IOMpqDiskUnit* IOMpqDiskUnit::Create(IOUnitContainer* container, System_SFile::ARCHIVEREC* archive, const char* name, const char* path, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOMpqDiskUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMpqDiskUnit(archive, name, path, ownsMemory, next);
}

IOMpqDiskUnit::IOMpqDiskUnit(System_SFile::ARCHIVEREC* archive, const char* name, const char* path, bool ownsMemory, IOUnit* next) : IOMopaqUnit(archive, name, ownsMemory, next), m_path((path ? static_cast<uint32_t>(strlen(path)) : 0) + 1) {
    Blizzard::String::Copy(this->m_path.m_data, path, this->m_path.m_count);
}

IOMpqDiskUnit::~IOMpqDiskUnit() = default;

const char* IOMpqDiskUnit::GetPath() {
    return this->m_path.m_data;
}

bool IOMpqDiskUnit::GetCompressedSize(int64_t* size) {
    return this->m_next->GetFileSize(size);
}

IOUnit* IOMpqDiskUnit::GetBaseUnit() {
    return this->m_next;
}

int64_t IOMpqDiskUnit::GetOffset() {
    return 0;
}

uint64_t IOMpqDiskUnit::GetFileTime() {
    return 0;
}

uint32_t IOMpqDiskUnit::GetCrc() {
    return 0;
}

uint32_t IOMpqDiskUnit::GetFlags() {
    return 0;
}

bool IOMpqDiskUnit::MarkDeleted() {
    return false;
}

bool IOMpqDiskUnit::IsEncrypted() {
    return false;
}

IOUnit* IOMopaqSectorReadUnit::Create(IOUnitContainer* container, uint32_t fileSize, uint32_t compressedSize, uint32_t sectorSize, uint32_t flags, uint32_t key, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    if (!fileSize) {
        return next;
    }

    uint32_t sectorCount = static_cast<uint32_t>((static_cast<uint64_t>(fileSize) + sectorSize - 1) / sectorSize);

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOMopaqSectorReadUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMopaqSectorReadUnit(fileSize, compressedSize, sectorCount, sectorSize, flags, key, ownsMemory, next);
}

IOUnit* IOMopaqSectorReadUnit::CreateSingle(IOUnitContainer* container, uint32_t fileSize, uint32_t compressedSize, uint32_t flags, uint32_t key, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    if (!fileSize) {
        return next;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOMopaqSectorReadUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMopaqSectorReadUnit(fileSize, compressedSize, flags, key, ownsMemory, next);
}

bool IOMopaqSectorReadUnit::DecompressBlocks(IOMopaqSectorReadUnit* unit, uint32_t offset, uint32_t size, uint8_t* source, uint32_t first, uint32_t count, uint8_t* dest) {
    uint32_t sector = first;
    bool hasChecksums = unit->m_checksums.m_count != 0;
    uint32_t end = first + count;

    if (first >= end) {
        return true;
    }

    while (true) {
        uint32_t compressedSize = unit->m_sectorOffsets.m_data[sector + 1] - unit->m_sectorOffsets.m_data[sector];
        uint32_t sectorSize = sector >= unit->m_sectorOffsets.m_count - 3 ? unit->m_lastSectorSize : unit->m_sectorSize;

        if (unit->m_flags & System_SFile::MPQ_FILE_ENCRYPTION_MASK) {
            System_MPQEncrypt::Decrypt(reinterpret_cast<uint32_t*>(source), compressedSize & ~3u, sector + unit->m_key);
        }

        if (hasChecksums) {
            uint32_t checksum = unit->m_checksums.m_data[sector];

            if (checksum) {
                uint32_t adler = adler32(0, source, compressedSize);

                if (!adler) {
                    adler = -1;
                }

                if (adler != checksum) {
                    return false;
                }
            }
        }

        uint32_t outSize = sectorSize;
        uint32_t method = unit->m_flags & System_SFile::MPQ_FILE_COMPRESS_MASK;

        if (method == System_SFile::MPQ_FILE_IMPLODE) {
            if (!System_SComp::PkwareDecompress(dest, &outSize, source, compressedSize)) {
                return false;
            }
        } else if (method != System_SFile::MPQ_FILE_COMPRESS || !System_SComp::Decompress(dest, &outSize, source, compressedSize)) {
            return false;
        }

        if (sectorSize != outSize) {
            return false;
        }

        dest += outSize;
        source += compressedSize;

        if (++sector >= end) {
            return true;
        }
    }
}

void IOMopaqSectorReadUnit::DecompressSectors(void* param) {
    SectorJob* job = static_cast<SectorJob*>(param);
    uint32_t sector = job->m_first;
    uint8_t* scratch = job->m_scratch;
    uint32_t none = 0;

    job->m_success = false;
    job->m_scratchLeft = job->m_scratchSize;
    job->m_destCursor = job->m_dest;

    while (true) {
        uint32_t compressed = job->m_unit->CountCompressed(sector, job->m_end);

        if (compressed) {
            if (!job->m_unit->DecompressRun(sector, compressed, &job->m_destCursor, &scratch, &job->m_scratchLeft)) {
                return;
            }

            sector += compressed;

            if (sector >= job->m_end) {
                break;
            }
        }

        uint32_t uncompressed = job->m_unit->CountUncompressed(sector, job->m_end);

        if (uncompressed) {
            if (!job->m_unit->VerifyRun(sector, uncompressed, &job->m_destCursor, nullptr, &none)) {
                return;
            }

            sector += uncompressed;

            if (sector >= job->m_end) {
                break;
            }
        }
    }

    job->m_success = true;
}

void IOMopaqSectorReadUnit::ReadSectors(SectorJob* job) {
    uint32_t sector = job->m_first;
    uint8_t* scratch = job->m_scratch;
    uint32_t none = 0;

    job->m_success = false;
    job->m_scratchLeft = job->m_scratchSize;
    job->m_destCursor = job->m_dest;

    while (true) {
        uint32_t compressed = job->m_unit->CountCompressed(sector, job->m_end);

        if (compressed) {
            if (!job->m_unit->ReadRun(sector, compressed, &job->m_destCursor, &scratch, &job->m_scratchLeft)) {
                return;
            }

            sector += compressed;

            if (sector >= job->m_end) {
                break;
            }
        }

        uint32_t uncompressed = job->m_unit->CountUncompressed(sector, job->m_end);

        if (uncompressed) {
            if (!job->m_unit->ReadRun(sector, uncompressed, &job->m_destCursor, nullptr, &none)) {
                return;
            }

            sector += uncompressed;

            if (sector >= job->m_end) {
                break;
            }
        }
    }

    job->m_success = true;
}

bool IOMopaqSectorReadUnit::VerifyBlocks(IOMopaqSectorReadUnit* unit, uint32_t offset, uint32_t size, uint8_t* source, uint32_t first, uint32_t count, uint8_t* dest) {
    bool hasChecksums = unit->m_checksums.m_count != 0;

    if (!(unit->m_flags & System_SFile::MPQ_FILE_ENCRYPTION_MASK) && !hasChecksums) {
        return true;
    }

    uint32_t sector = first;

    if (first >= first + count) {
        return true;
    }

    while (true) {
        uint32_t sectorSize = sector >= unit->m_sectorOffsets.m_count - 3 ? unit->m_lastSectorSize : unit->m_sectorSize;

        if (unit->m_flags & System_SFile::MPQ_FILE_ENCRYPTION_MASK) {
            System_MPQEncrypt::Decrypt(reinterpret_cast<uint32_t*>(dest), sectorSize & ~3u, sector + unit->m_key);
        }

        if (hasChecksums) {
            uint32_t checksum = unit->m_checksums.m_data[sector];

            if (checksum) {
                uint32_t adler = adler32(0, dest, sectorSize);

                if (!adler) {
                    adler = -1;
                }

                if (adler != checksum) {
                    return false;
                }
            }
        }

        dest += sectorSize;

        if (++sector >= first + count) {
            return true;
        }
    }
}

IOMopaqSectorReadUnit::IOMopaqSectorReadUnit(uint32_t fileSize, uint32_t compressedSize, uint32_t sectorCount, uint32_t sectorSize, uint32_t flags, uint32_t key, bool ownsMemory, IOUnit* next) : IOUnitWithIdentifier<'mpqR'>(next, ownsMemory), m_sectorOffsets(sectorCount + 2), m_checksums(0) {
    this->m_key = key;
    this->m_flags = flags;
    this->m_fileSize = fileSize;
    this->m_sectorSize = sectorSize;
    this->m_lastSectorSize = fileSize % sectorSize;

    if (!this->m_lastSectorSize) {
        this->m_lastSectorSize = sectorSize;
    }

    this->m_sectorOffsets.m_data[0] = -3;
    this->m_sectorOffsets.m_data[1] = compressedSize;
}

IOMopaqSectorReadUnit::IOMopaqSectorReadUnit(uint32_t fileSize, uint32_t compressedSize, uint32_t flags, uint32_t key, bool ownsMemory, IOUnit* next) : IOUnitWithIdentifier<'mpqR'>(next, ownsMemory), m_sectorOffsets(3), m_checksums(0) {
    this->m_sectorSize = fileSize;
    this->m_lastSectorSize = fileSize;
    this->m_flags = flags;
    this->m_fileSize = fileSize;
    this->m_key = key;
    this->m_sectorOffsets.m_data[0] = 0;
    this->m_sectorOffsets.m_data[1] = compressedSize;
}

bool IOMopaqSectorReadUnit::Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) {
    if (!count) {
        return true;
    }

    uint32_t state = this->m_sectorOffsets.m_data[0];

    if (state >= 0xFFFFFFFD) {
        if (state == 0xFFFFFFFF) {
            return false;
        }

        if (!this->LoadSectorTable()) {
            Blizzard::File::AddToLastErrorStack(0, "LoadSectorTable failed", 4);
            this->m_sectorOffsets.m_data[0] = state + 1;
            return false;
        }
    }

    if (offset < 0 || offset > this->m_fileSize) {
        return false;
    }

    uint32_t start = static_cast<uint32_t>(offset);

    if (count > this->m_fileSize - start) {
        if (!bytesRead) {
            return false;
        }

        count = this->m_fileSize - start;

        if (!count) {
            *bytesRead = 0;
            return true;
        }
    }

    uint32_t first = start / this->m_sectorSize;
    uint32_t sectors = static_cast<uint32_t>((static_cast<uint64_t>(this->m_sectorSize) + start + count - 1) / this->m_sectorSize) - first;
    uint32_t workerCount;

    if (sectors >= 8) {
        workerCount = sectors >> 2;
        workerCount = std::min(std::min(workerCount, Processor::GetBackgroundThreadCount()), 8u) - 1;
    } else {
        workerCount = 0;
    }

    if (System_SFile::s_threadingMode == 1) {
        workerCount >>= 1;
    } else if (System_SFile::s_threadingMode == 2) {
        workerCount = 0;
    }

    System_MPQGlobals::Worker* workers[7];
    System_MPQGlobals::GetWorkerPool()->Acquire(workerCount, workers);

    uint32_t perJob = sectors / (workerCount + 1);
    uint32_t extra = sectors % (workerCount + 1);
    bool dispatched[7] = {};
    Blizzard::Memory::TempBuffer<uint8_t, 0x20000> scratch(0x20000);
    uint8_t* scratchPtr = scratch.m_data;
    uint32_t scratchSize = 0x20000;
    uint8_t* dest = static_cast<uint8_t*>(buffer);
    SectorJob jobs[8];

    for (uint32_t i = 0;; i++) {
        SectorJob* job = &jobs[i];
        job->m_unit = this;
        job->m_first = first;
        job->m_end = first + perJob + (i < extra);
        job->m_scratch = scratchPtr;
        job->m_scratchSize = scratchSize;
        job->m_dest = dest;

        ReadSectors(job);

        first = job->m_end;
        scratchSize = job->m_scratchLeft;
        scratchPtr = scratch.m_buffer + 0x20000 - scratchSize;
        dest = job->m_destCursor;

        if (job->m_success) {
            if (i >= workerCount) {
                DecompressSectors(job);
            } else {
                System_MPQGlobals::Worker* worker = workers[i];

                if (!worker->m_proc) {
                    worker->m_proc = DecompressSectors;
                    worker->param = job;
                    Blizzard::Lock::EventSet(worker->start.m_event);
                }

                dispatched[i] = true;
            }
        }

        if (i + 1 > workerCount) {
            break;
        }
    }

    for (uint32_t i = 0; i < workerCount; i++) {
        if (dispatched[i]) {
            Blizzard::Lock::EventWaitForever(workers[i]->done.m_event);
        }
    }

    System_MPQGlobals::GetWorkerPool()->Release(workerCount, workers);

    for (uint32_t i = 0; jobs[i].m_success;) {
        if (++i > workerCount) {
            if (bytesRead) {
                *bytesRead = count;
            }

            return true;
        }
    }

    Blizzard::File::AddToLastErrorStack(0, "ReadSectors/DecompressData failed", 4);

    return false;
}

bool IOMopaqSectorReadUnit::Write(const void* buffer, int64_t offset, uint32_t count) {
    return false;
}

bool IOMopaqSectorReadUnit::Flush() {
    return true;
}

bool IOMopaqSectorReadUnit::GetFileSize(int64_t* size) {
    *size = this->m_fileSize;
    return true;
}

bool IOMopaqSectorReadUnit::SetFileSize(int64_t size) {
    return false;
}

IOMopaqSectorReadUnit::~IOMopaqSectorReadUnit() = default;

bool IOMopaqSectorReadUnit::Close() {
    return true;
}

uint32_t IOMopaqSectorReadUnit::CountCompressed(uint32_t first, uint32_t end) {
    uint32_t* offsets = this->m_sectorOffsets.m_data;
    uint32_t previous = offsets[first];
    uint32_t sector = first;

    if (first < end) {
        uint32_t last = this->m_sectorOffsets.m_count - 3;

        do {
            uint32_t next = offsets[sector + 1];
            uint32_t sectorSize = sector >= last ? this->m_lastSectorSize : this->m_sectorSize;

            if (next - previous == sectorSize) {
                break;
            }

            sector++;
            previous = next;
        } while (sector < end);
    }

    return sector - first;
}

uint32_t IOMopaqSectorReadUnit::CountUncompressed(uint32_t first, uint32_t end) {
    uint32_t* offsets = this->m_sectorOffsets.m_data;
    uint32_t previous = offsets[first];
    uint32_t sector = first;

    if (first < end) {
        uint32_t last = this->m_sectorOffsets.m_count - 3;

        do {
            uint32_t next = offsets[sector + 1];
            uint32_t sectorSize = sector >= last ? this->m_lastSectorSize : this->m_sectorSize;

            if (next - previous != sectorSize) {
                break;
            }

            sector++;
            previous = next;
        } while (sector < end);
    }

    return sector - first;
}

bool IOMopaqSectorReadUnit::DecompressRun(uint32_t first, uint32_t count, uint8_t** dest, uint8_t** scratch, uint32_t* scratchLeft) {
    uint32_t start = this->m_sectorOffsets.m_data[first];
    uint32_t size = this->m_sectorOffsets.m_data[first + count] - start;
    uint32_t lastSize = first + count - 1 >= this->m_sectorOffsets.m_count - 3 ? this->m_lastSectorSize : this->m_sectorSize;
    uint32_t total = lastSize + this->m_sectorSize * (count - 1);

    if (*scratchLeft < size) {
        if (!DecompressBlocks(this, start, size, *dest + total - size, first, count, *dest)) {
            return false;
        }

        *dest += total;
        return true;
    }

    if (!DecompressBlocks(this, start, size, *scratch, first, count, *dest)) {
        return false;
    }

    *scratch += size;
    *scratchLeft -= size;
    *dest += total;
    return true;
}

bool IOMopaqSectorReadUnit::LoadSectorTable() {
    uint32_t entries = this->m_sectorOffsets.m_count - 1;
    uint32_t tableSize = entries * 4;
    uint32_t compressedSize = this->m_sectorOffsets.m_data[1];
    uint32_t bytesRead = 0;

    if (!this->m_next->Read(this->m_sectorOffsets.m_data, 0, tableSize + 4, &bytesRead) || bytesRead < tableSize) {
        this->m_sectorOffsets.m_data[1] = compressedSize;
        return false;
    }

    bytesRead &= ~3u;

    if (this->m_flags & System_SFile::MPQ_FILE_ENCRYPTION_MASK) {
        System_MPQEncrypt::Decrypt(this->m_sectorOffsets.m_data, bytesRead, this->m_key - 1);
    }

    for (uint32_t i = 1; i < entries; i++) {
        if (this->m_sectorOffsets.m_data[i] <= this->m_sectorOffsets.m_data[i - 1] || this->m_sectorOffsets.m_data[i] > compressedSize) {
            this->m_sectorOffsets.m_data[1] = compressedSize;
            return false;
        }
    }

    uint32_t* offsets = this->m_sectorOffsets.m_data;

    if (offsets[0] - tableSize >= 4) {
        uint32_t checksumOffset = offsets[entries - 1];
        uint32_t checksumSize = offsets[entries] - checksumOffset;
        uint32_t expected = tableSize - 4;

        if (checksumSize) {
            if (checksumSize > expected) {
                this->m_sectorOffsets.m_data[1] = compressedSize;
                return false;
            }

            this->m_checksums.Resize(entries - 1);

            if (!this->m_next->Read(this->m_checksums.m_data, checksumOffset, checksumSize, nullptr)) {
                this->m_sectorOffsets.m_data[1] = compressedSize;
                return false;
            }

            uint32_t outSize = expected;

            if (!System_SComp::Decompress(this->m_checksums.m_data, &outSize, this->m_checksums.m_data, checksumSize) || expected != outSize) {
                this->m_sectorOffsets.m_data[1] = compressedSize;
                return false;
            }
        }
    }

    return true;
}

bool IOMopaqSectorReadUnit::ReadRun(uint32_t first, uint32_t count, uint8_t** dest, uint8_t** scratch, uint32_t* scratchLeft) {
    uint32_t start = this->m_sectorOffsets.m_data[first];
    uint32_t size = this->m_sectorOffsets.m_data[first + count] - start;
    uint32_t lastSize = first + count - 1 >= this->m_sectorOffsets.m_count - 3 ? this->m_lastSectorSize : this->m_sectorSize;
    uint32_t total = lastSize + this->m_sectorSize * (count - 1);

    if (*scratchLeft < size) {
        // The packed data is read at the end of its own room: more of it than there is room would start before it.
        if (size > total) {
            return false;
        }

        if (!this->m_next->Read(*dest + total - size, start, size, nullptr)) {
            return false;
        }

        *dest += total;
        return true;
    }

    if (!this->m_next->Read(*scratch, start, size, nullptr)) {
        return false;
    }

    *scratch += size;
    *scratchLeft -= size;
    *dest += total;
    return true;
}

bool IOMopaqSectorReadUnit::VerifyRun(uint32_t first, uint32_t count, uint8_t** dest, uint8_t** scratch, uint32_t* scratchLeft) {
    uint32_t start = this->m_sectorOffsets.m_data[first];
    uint32_t size = this->m_sectorOffsets.m_data[first + count] - start;
    uint32_t lastSize = first + count - 1 >= this->m_sectorOffsets.m_count - 3 ? this->m_lastSectorSize : this->m_sectorSize;
    uint32_t total = lastSize + this->m_sectorSize * (count - 1);

    if (*scratchLeft < size) {
        if (!VerifyBlocks(this, start, size, *dest + total - size, first, count, *dest)) {
            return false;
        }

        *dest += total;
        return true;
    }

    if (!VerifyBlocks(this, start, size, *scratch, first, count, *dest)) {
        return false;
    }

    *scratch += size;
    *scratchLeft -= size;
    *dest += total;
    return true;
}

IOMpqArchiveWriteUnit* IOMpqArchiveWriteUnit::Create(IOUnitContainer* container, System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOMpqArchiveWriteUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMpqArchiveWriteUnit(archive, name, blockIndex, ownsMemory, next);
}

IOMpqArchiveWriteUnit::IOMpqArchiveWriteUnit(System_SFile::ARCHIVEREC* archive, const char* name, uint32_t blockIndex, bool ownsMemory, IOUnit* next) : IOMpqArchiveUnit(archive, name, blockIndex, ownsMemory, next) {
}

bool IOMpqArchiveWriteUnit::Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) {
    return false;
}

void IOMopaqSectorWriteUnit::SetContext(void* context) {
    this->m_context = context;
}

bool IOMopaqSectorWriteUnit::GetFileSize(int64_t* size) {
    *size = std::min(this->m_sectorSize * this->m_sectorIndex, this->m_fileSize);
    return true;
}

bool IOMopaqSectorWriteUnit::Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) {
    return false;
}

bool IOMopaqSectorWriteUnit::SetFileSize(int64_t size) {
    return false;
}

bool IOMopaqSectorWriteUnit::Close() {
    return true;
}

IOMopaqSectorWriteUnit::IOMopaqSectorWriteUnit(const std::vector<Blizzard::Mopaq::CompressionAlgorithm>& compression, uint32_t fileSize, uint32_t sectorCount, uint32_t sectorSize, Callback callback, IOMopaqSectorWriteUnit** self, bool ownsMemory, IOUnit* next) : IOUnitWithIdentifier<'mpqW'>(next, ownsMemory), m_checksums(sectorCount), m_sectorOffsets(sectorCount + 2), m_compression(compression) {
    this->m_fileSize = fileSize;
    this->m_hasChecksums = false;
    this->m_sectorSize = sectorSize;
    this->m_sectorIndex = 0;
    this->m_callback = callback;
    this->m_context = nullptr;
    *self = this;
    this->m_sectorOffsets.m_data[0] = 4 * (sectorCount + 2);
    memset(this->m_sectorOffsets.m_data + 1, 0, 4 * sectorCount + 4);
    memset(this->m_checksums.m_data, 0, 4 * sectorCount);
}

IOMopaqSectorWriteUnit::~IOMopaqSectorWriteUnit() = default;

IOMopaqSectorWriteUnit::IOMopaqSectorWriteUnit(const std::vector<Blizzard::Mopaq::CompressionAlgorithm>& compression, uint32_t fileSize, Callback callback, IOMopaqSectorWriteUnit** self, bool ownsMemory, IOUnit* next) : IOUnitWithIdentifier<'mpqW'>(next, ownsMemory), m_checksums(0), m_sectorOffsets(0), m_compression(compression) {
    this->m_fileSize = fileSize;
    this->m_hasChecksums = false;
    this->m_sectorSize = fileSize;
    this->m_sectorIndex = 0;
    this->m_callback = callback;
    this->m_context = nullptr;
    *self = this;
}

IOUnit* IOMopaqSectorWriteUnit::Create(IOUnitContainer* container, const std::vector<Blizzard::Mopaq::CompressionAlgorithm>& compression, uint32_t fileSize, uint32_t sectorSize, Callback callback, IOMopaqSectorWriteUnit** self, IOUnit* next) {
    if (!next || !fileSize) {
        return next;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOMopaqSectorWriteUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMopaqSectorWriteUnit(compression, fileSize, (fileSize + sectorSize - 1) / sectorSize, sectorSize, callback, self, ownsMemory, next);
}

IOUnit* IOMopaqSectorWriteUnit::CreateSingle(IOUnitContainer* container, const std::vector<Blizzard::Mopaq::CompressionAlgorithm>& compression, uint32_t fileSize, Callback callback, IOMopaqSectorWriteUnit** self, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    if (!fileSize || compression.empty()) {
        return next;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOMopaqSectorWriteUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMopaqSectorWriteUnit(compression, fileSize, callback, self, ownsMemory, next);
}

void IOMopaqSectorWriteUnit::CompressBlock(void* param) {
    CompressJob* job = static_cast<CompressJob*>(param);
    IOMopaqSectorWriteUnit* unit = job->m_unit;
    uint32_t sectorSize = job->m_sectorSize;
    uint8_t* dst = job->m_dst;
    uint32_t remaining = job->m_size;
    const uint8_t* src = job->m_src;
    uint32_t* sizes = job->m_sizes;
    uint32_t* checksums = job->m_checksums;

    job->m_success = false;

    while (remaining) {
        uint32_t chunk = std::min(sectorSize, remaining);
        uint32_t size = chunk;
        bool checksum = false;
        bool compressed;

        if (!unit->m_compression.empty()) {
            compressed = System_SComp::Compress(dst, &size, &checksum, src, chunk, unit->m_compression.size(), &unit->m_compression[0]);
        } else {
            compressed = System_SComp::Compress(dst, &size, &checksum, src, chunk, 0, nullptr);
        }

        if (!compressed) {
            return;
        }

        if (checksum && unit->m_sectorOffsets.m_count) {
            uint32_t adler = adler32(0, dst, size);

            if (!adler) {
                adler = 0xFFFFFFFF;
            }

            *checksums = adler;
            unit->m_hasChecksums = true;
        }

        checksums++;
        src += chunk;
        dst += size;
        *sizes++ = size;
        remaining -= chunk;
    }

    job->m_success = true;
}

bool IOMopaqSectorWriteUnit::Write(const void* buffer, int64_t offset, uint32_t count) {
    if (!count) {
        return true;
    }

    if (count + static_cast<uint32_t>(offset) > this->m_fileSize) {
        return false;
    }

    if (static_cast<uint32_t>(offset) / this->m_sectorSize != this->m_sectorIndex) {
        return false;
    }

    bool single = !this->m_sectorOffsets.m_count;
    uint32_t* offsets;
    uint32_t offsetCount;
    uint32_t singleOffsets[3];

    if (!single) {
        offsets = this->m_sectorOffsets.m_data;
        offsetCount = this->m_sectorOffsets.m_count;
    } else {
        singleOffsets[1] = 0;
        singleOffsets[0] = 0;
        offsets = singleOffsets;
        offsetCount = 3;
    }

    uint32_t sectors = (count + this->m_sectorSize - 1) / this->m_sectorSize;
    uint32_t workerCount = 0;

    if (sectors >= 8) {
        workerCount = sectors >> 2;
        workerCount = std::min(std::min(workerCount, Processor::GetBackgroundThreadCount()), 8u) - 1;
    }

    System_MPQGlobals::Worker* workers[7];
    System_MPQGlobals::GetWorkerPool()->Acquire(workerCount, workers);

    uint32_t extra = sectors % (workerCount + 1);
    uint32_t perJob = sectors / (workerCount + 1);
    Blizzard::Memory::TempBuffer<uint8_t, 0x1000> output(count);
    CompressJob jobs[8];
    uint32_t consumed = 0;
    uint32_t sectorsDone = 0;
    bool result = true;

    for (uint32_t i = 0;;) {
        CompressJob* job = &jobs[i];
        uint32_t jobSectors = perJob + (i < extra);
        job->m_src = static_cast<const uint8_t*>(buffer) + consumed;
        job->m_dst = output.m_data + consumed;
        job->m_sectorSize = this->m_sectorSize;
        job->m_unit = this;

        uint32_t bytes = std::min(jobSectors * this->m_sectorSize, count);
        consumed += bytes;
        count -= bytes;

        uint32_t index = sectorsDone + this->m_sectorIndex;
        sectorsDone += jobSectors;
        job->m_sizes = offsets + index + 1;
        job->m_checksums = this->m_checksums.m_data + index;
        job->m_size = bytes;

        if (i) {
            System_MPQGlobals::Worker* worker = workers[i - 1];

            if (!worker->m_proc) {
                worker->param = job;
                worker->m_proc = CompressBlock;
                Blizzard::Lock::EventSet(worker->start.m_event);
            }
        }

        if (++i > workerCount) {
            break;
        }
    }

    CompressBlock(&jobs[0]);

    for (uint32_t i = 0; i <= workerCount; i++) {
        CompressJob* job = &jobs[i];

        if (i) {
            Blizzard::Lock::EventWaitForever(workers[i - 1]->done.m_event);
        }

        if (!job->m_success) {
            result = false;
        }

        uint32_t* last = job->m_sizes + (perJob + (i < extra)) - 1;

        for (uint32_t* size = job->m_sizes; size <= last; size++) {
            *size += size[-1];
        }

        if (!this->m_next->Write(job->m_dst, job->m_sizes[-1], *last - job->m_sizes[-1])) {
            result = false;
        }
    }

    System_MPQGlobals::GetWorkerPool()->Release(workerCount, workers);

    if (!result) {
        return false;
    }

    this->m_sectorIndex += sectorsDone;

    if (this->m_sectorIndex == offsetCount - 2) {
        uint32_t end = offsets[this->m_sectorIndex];

        if (!single) {
            if (this->m_hasChecksums) {
                uint32_t size = 4 * this->m_checksums.m_count;
                Blizzard::Mopaq::CompressionAlgorithm algorithm;
                algorithm.m_type = Blizzard::Mopaq::COMPRESSION_RLE;
                algorithm.m_level = 0;
                bool checksum;

                if (!System_SComp::Compress(this->m_checksums.m_data, &size, &checksum, this->m_checksums.m_data, size, 1, &algorithm)) {
                    return false;
                }

                if (!this->m_next->Write(this->m_checksums.m_data, offsets[this->m_sectorIndex], size)) {
                    return false;
                }

                end += size;
            }

            offsets[this->m_sectorIndex + 1] = end;
            this->m_sectorIndex++;

            if (!this->m_next->Write(offsets, 0, 4 * offsetCount)) {
                return false;
            }
        }

        this->m_callback(this->m_context, end);
    }

    return true;
}
