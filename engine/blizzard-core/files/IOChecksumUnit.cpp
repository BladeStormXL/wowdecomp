#include <cstdint>
#include <new>
#include "engine/blizzard-core/files/IOChecksumUnit.h"
#include "engine/blizzard-core/files/IOUnitContainer.h"
#include "engine/blizzard-core/mpq/MPQGlobals.h"
#include "engine/blizzard-core/files/File.h"
#include "engine/blizzard-core/threads/Lock.h"
#include "third-party/zlib/zlib.h"

void IOChecksumUnit::ChecksumJob(void* param) {
    Job* job = static_cast<Job*>(param);
    job->m_unit->Checksum(job->m_data, job->m_count);
    job->m_unit->m_position += job->m_count;
}

IOChecksumUnit::IOChecksumUnit(int64_t size, bool readToEnd, IOChecksumUnit** self, bool ownsMemory, IOUnit* next) : IOUnitWithIdentifier<'crc '>(next, ownsMemory) {
    this->m_position = 0;
    this->m_size = size;
    this->m_context = nullptr;
    this->m_readToEnd = readToEnd;

    if (self) {
        *self = this;
    }
}

bool IOChecksumUnit::Read(void* buffer, int64_t offset, uint32_t count, uint32_t* bytesRead) {
    if (!this->Clamp(offset, &count, bytesRead) || !this->m_next->Read(buffer, offset, count, bytesRead)) {
        return false;
    }

    return this->Update(static_cast<const uint8_t*>(buffer), offset, bytesRead ? *bytesRead : count);
}

bool IOChecksumUnit::Write(const void* buffer, int64_t offset, uint32_t count) {
    if (!this->Clamp(offset, &count, nullptr)) {
        return false;
    }

    bool result;
    Job job;
    job.m_unit = this;

    if (this->GetRange(static_cast<const uint8_t*>(buffer), offset, count, &job.m_data, &job.m_count)) {
        System_MPQGlobals::Worker* worker;
        System_MPQGlobals::GetWorkerPool()->Acquire(1, &worker);

        if (!worker->m_proc) {
            worker->m_proc = ChecksumJob;
            worker->param = &job;
            Blizzard::Lock::EventSet(worker->start.m_event);
        }

        result = this->m_next->Write(buffer, offset, count);
        Blizzard::Lock::EventWaitForever(worker->done.m_event);
        System_MPQGlobals::GetWorkerPool()->Release(1, &worker);
    } else {
        result = this->m_next->Write(buffer, offset, count);
    }

    if (!result) {
        return false;
    }

    if (this->m_position == this->m_size) {
        return this->Finish();
    }

    return true;
}

bool IOChecksumUnit::SetFileSize(int64_t size) {
    if (size <= this->m_size) {
        return this->m_next->SetFileSize(size);
    }

    return false;
}

IOChecksumUnit::~IOChecksumUnit() = default;

bool IOChecksumUnit::Close() {
    if (!this->m_readToEnd) {
        return true;
    }

    if (this->m_position >= this->m_size) {
        return true;
    }

    uint32_t count = static_cast<uint32_t>(this->m_size - this->m_position);
    uint8_t* buffer = count ? new uint8_t[count] : nullptr;
    bool result = this->Read(buffer, this->m_position, count, nullptr);

    if (buffer) {
        delete[] buffer;
    }

    return result;
}

void IOChecksumUnit::SetContext(void* context) {
    this->m_context = context;
}

bool IOChecksumUnit::Clamp(int64_t offset, uint32_t* count, uint32_t* bytesRead) {
    if (offset + *count > this->m_size) {
        if (offset >= this->m_size) {
            Blizzard::File::SetLastError(10);
            Blizzard::File::AddToLastErrorStack(10, "IOChecksumUnit::Clamp - Range Error", 1);
            return false;
        }

        if (!bytesRead) {
            return false;
        }

        *count = static_cast<uint32_t>(this->m_size - offset);
    }

    return true;
}

bool IOChecksumUnit::GetRange(const uint8_t* data, int64_t offset, uint32_t count, const uint8_t** rangeData, uint32_t* rangeCount) {
    if (offset > this->m_position) {
        return false;
    }

    if (offset + count <= this->m_position) {
        return false;
    }

    if (offset < this->m_position) {
        uint32_t skip = static_cast<uint32_t>(this->m_position - offset);
        data += skip;
        count -= skip;
    }

    *rangeData = data;
    *rangeCount = count;

    return true;
}

bool IOChecksumUnit::Update(const uint8_t* data, int64_t offset, uint32_t count) {
    if (this->GetRange(data, offset, count, &data, &count)) {
        this->Checksum(data, count);
        this->m_position += count;

        if (this->m_position == this->m_size) {
            return this->Finish();
        }
    }

    return true;
}

IOUnit* IOCrcUnit::Create(IOUnitContainer* container, int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    if (!callback) {
        return next;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOCrcUnit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOCrcUnit(size, callback, readToEnd, self, ownsMemory, next);
}

IOCrcUnit::IOCrcUnit(int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, bool ownsMemory, IOUnit* next) : IOChecksumUnit(size, readToEnd, self, ownsMemory, next) {
    this->m_callback = callback;
    this->m_crc = 0;
}

void IOCrcUnit::Checksum(const uint8_t* data, uint32_t count) {
    this->m_crc = crc32(this->m_crc, data, count);
}

bool IOCrcUnit::Finish() {
    return this->m_callback(this->m_context, this->m_crc);
}

IOUnit* IOMd5Unit::Create(int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    if (!callback) {
        return next;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(nullptr, sizeof(IOMd5Unit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMd5Unit(size, callback, readToEnd, self, ownsMemory, next);
}

IOUnit* IOMd5Unit::Create(IOUnitContainer* container, int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, IOUnit* next) {
    if (!next) {
        return nullptr;
    }

    if (!callback) {
        return next;
    }

    bool ownsMemory;
    void* memory = IOUnitContainer::Alloc(container, sizeof(IOMd5Unit), &ownsMemory);

    if (!memory) {
        return nullptr;
    }

    return new (memory) IOMd5Unit(size, callback, readToEnd, self, ownsMemory, next);
}

IOMd5Unit::IOMd5Unit(int64_t size, Callback callback, bool readToEnd, IOChecksumUnit** self, bool ownsMemory, IOUnit* next) : IOChecksumUnit(size, readToEnd, self, ownsMemory, next) {
    this->m_callback = callback;
}

void IOMd5Unit::Checksum(const uint8_t* data, uint32_t count) {
    this->m_md5.Process(data, count);
}

bool IOMd5Unit::Finish() {
    uint8_t digest[16];
    this->m_md5.Finish(digest);

    return this->m_callback(this->m_context, digest);
}
