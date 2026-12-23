#ifndef ENGINE_SOURCE_BASE_CDATASTORE_H
#define ENGINE_SOURCE_BASE_CDATASTORE_H

#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <type_traits>
#include "engine/storm/storm.h"

class CDataStore {
    public:
    static void* Alloc(uint32_t bytes, const char* fileName, int32_t lineNumber);
    static void* ReAlloc(void* ptr, uint32_t bytes, const char* fileName, int32_t lineNumber);

    /* 0004 */ uint8_t* m_data;
    /* 0008 */ uint32_t m_base;
    /* 000C */ uint32_t m_alloc;
    /* 0010 */ uint32_t m_size;
    /* 0014 */ uint32_t m_read;

    protected:
    virtual void InternalInitialize(uint8_t*& data, uint32_t& base, uint32_t& alloc);
    virtual void InternalDestroy(uint8_t*& data, uint32_t& base, uint32_t& alloc);
    virtual int32_t InternalFetchRead(uint32_t pos, uint32_t bytes, uint8_t*& data, uint32_t& base, uint32_t& alloc);
    virtual int32_t InternalFetchWrite(uint32_t pos, uint32_t bytes, uint8_t*& data, uint32_t& base, uint32_t& alloc, const char* fileName, int32_t lineNumber);
    public:
    virtual ~CDataStore();
    virtual int32_t IsRead();
    virtual void Reset();
    virtual void Finalize();
    virtual void GetBufferParams(const void** data, uint32_t* size, uint32_t* alloc);
    virtual void DetachBuffer(void** data, uint32_t* size, uint32_t* alloc);
    virtual uint8_t* GetHeaderSpace(uint32_t bytes);

    CDataStore();
    CDataStore(uint8_t* data, uint32_t size);
    int32_t IsFinal() const;
    bool IsValid() const;
    int32_t IsReadOnly() const;
    uint32_t Size() const;
    uint32_t Tell() const;
    int32_t FetchRead(uint32_t pos, uint32_t bytes);
    CDataStore& Get(uint8_t& val);
    CDataStore& Get(uint16_t& val);
    CDataStore& Get(uint32_t& val);
    CDataStore& Get(int32_t& val);
    CDataStore& Get(uint64_t& val);
    CDataStore& Get(float& val);
    uint8_t GetByte();
    CDataStore& GetInt8(uint32_t& val);
    CDataStore& GetArray(uint8_t* pval, uint32_t count);
    CDataStore& GetArray(uint32_t* pval, uint32_t count);
    CDataStore& GetData(void* pval, uint32_t bytes);
    CDataStore& GetDataInSitu(void*& pval, uint32_t bytes);
    CDataStore& GetString(char* pval, uint32_t maxChars);
    CDataStore& Put(uint8_t val);
    CDataStore& Put(uint16_t val);
    CDataStore& Put(uint32_t val);
    CDataStore& Put(uint64_t val);
    CDataStore& Put(float val);
    CDataStore& PutArray(const uint8_t* pval, uint32_t count);
    CDataStore& PutData(const void* pval, uint32_t bytes);
    CDataStore& PutString(const char* pval);
    CDataStore& Set(uint32_t pos, uint8_t val);
    CDataStore& Set(uint32_t pos, uint16_t val);
    CDataStore& Set(uint32_t pos, uint32_t val);

    // Checked reads. Each one gives zero or an empty value, and marks the store failed, when the store does not hold
    // what is asked for; once failed, a store stays failed and every later read gives zero.
    bool failed() const;
    void fail();
    uint32_t remaining() const;
    template <class T>
    T read();
    template <class Wire>
    uint32_t index(uint32_t limit);
    template <class Wire>
    uint32_t count(uint32_t entryBytes);
    template <class Wire>
    Wire heldCount(uint32_t entryBytes);
    uint32_t clampCount(uint32_t count, uint32_t entryBytes) const;
    std::span<const uint8_t> bytes(uint32_t count);
    std::string_view string();
    void string(std::span<char> buffer);
    const char* sizedString(uint32_t length);

    protected:
    bool ReadScalar(void* val, uint32_t bytes);
    int32_t FetchWrite(uint32_t pos, uint32_t bytes, const char* fileName, int32_t lineNumber);
    void AssertFetchWrite(uint32_t pos, uint32_t bytes);
};

// INLINED: named by its 12213 message (CDataStore.h:398), used by Put, Set and PutArray's copy loop. Assertion builds
// stop when the write cannot be fetched; the release just fetches.
inline void CDataStore::AssertFetchWrite(uint32_t pos, uint32_t bytes) {
#if defined(WOWDECOMP_ASSERTIONS)
    if (!this->FetchWrite(pos, bytes, nullptr, 0)) {
        SErrPrepareAppFatal(__FILE__, __LINE__);
        SErrDisplayAppFatal("CDataStore::AssertFetchWrite(%u, %u) failed", pos, bytes);
    }
#else
    this->FetchWrite(pos, bytes, nullptr, 0);
#endif
}

// INLINED
// A finalized store is being read (m_read is valid); an unfinalized one is being written.
inline int32_t CDataStore::IsFinal() const {
    return this->m_read != static_cast<uint32_t>(-1);
}

// INLINED
inline bool CDataStore::IsValid() const {
    return this->m_read <= this->m_size;
}

// INLINED
// A store wrapping caller memory (CDataStore(data, size)) can't grow.
inline int32_t CDataStore::IsReadOnly() const {
    return this->m_alloc == static_cast<uint32_t>(-1);
}

// INLINED
inline uint32_t CDataStore::Size() const {
    return this->m_size;
}

// INLINED
inline uint32_t CDataStore::Tell() const {
    STORM_ASSERT(IsFinal());
    return this->m_read;
}

// A store that is being read and whose last read went past its end.
inline bool CDataStore::failed() const {
    return this->IsFinal() && this->m_read > this->m_size;
}

inline void CDataStore::fail() {
    if (this->IsFinal()) {
        this->m_read = this->m_size + 1;
    }
}

// Bytes not read yet; none in a failed store or in one that is still being written.
inline uint32_t CDataStore::remaining() const {
    return this->IsFinal() && this->m_read <= this->m_size ? this->m_size - this->m_read : 0;
}

template <class T>
T CDataStore::read() {
    static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>);
    T val {};
    this->ReadScalar(&val, sizeof(T));
    return val;
}

// An index read as Wire that must be below limit: fails the store and gives 0 otherwise.
template <class Wire>
uint32_t CDataStore::index(uint32_t limit) {
    static_assert(std::is_unsigned_v<Wire> && sizeof(Wire) <= sizeof(uint32_t));
    Wire val = this->read<Wire>();

    if (val >= limit) {
        this->fail();
        return 0;
    }

    return static_cast<uint32_t>(val);
}

// A number of entries read as Wire, each of at least entryBytes: fails the store and gives 0 when what is left of the
// store cannot hold that many.
template <class Wire>
uint32_t CDataStore::count(uint32_t entryBytes) {
    static_assert(std::is_unsigned_v<Wire> && sizeof(Wire) <= sizeof(uint32_t));
    uint32_t val = this->read<Wire>();

    if (val > this->clampCount(val, entryBytes)) {
        this->fail();
        return 0;
    }

    return val;
}

// A number of entries read as Wire, each of at least entryBytes, held to what is left of the store: a number the
// store cannot hold stops at what it holds, and the store does not fail for it.
template <class Wire>
Wire CDataStore::heldCount(uint32_t entryBytes) {
    static_assert(std::is_unsigned_v<Wire> && sizeof(Wire) <= sizeof(uint32_t));
    return static_cast<Wire>(this->clampCount(this->read<Wire>(), entryBytes));
}

// The largest number of entries of at least entryBytes that what is left of the store can hold, count at most.
inline uint32_t CDataStore::clampCount(uint32_t count, uint32_t entryBytes) const {
    uint32_t most = this->remaining() / (entryBytes ? entryBytes : 1);
    return count < most ? count : most;
}

template <uint32_t size>
class CDataStoreCache : public CDataStore {
    public:
    /* 0018 */ uint8_t m_cache[size];

    void InternalInitialize(uint8_t*& data, uint32_t& base, uint32_t& alloc) override;
    void InternalDestroy(uint8_t*& data, uint32_t& base, uint32_t& alloc) override;
    int32_t InternalFetchWrite(uint32_t pos, uint32_t bytes, uint8_t*& data, uint32_t& base, uint32_t& alloc, const char* fileName, int32_t lineNumber) override;
    ~CDataStoreCache() override;
    void DetachBuffer(void** data, uint32_t* size_, uint32_t* alloc) override;

    CDataStoreCache();
};

// VERIFY: 94af1ab9 manual
// OFFSET: [0x008CCEE0<1024>]
template <uint32_t size>
CDataStoreCache<size>::CDataStoreCache() {
    this->InternalInitialize(this->m_data, this->m_base, this->m_alloc);
}

// VERIFY: 929e0c1c manual
// OFFSET: [0x008CD040, 0x008CD160, 0x008CD1C0]
template <uint32_t size>
CDataStoreCache<size>::~CDataStoreCache() {
    if (this->m_alloc != -1) {
        this->InternalDestroy(this->m_data, this->m_base, this->m_alloc);
    }
}

// VERIFY: 3368e2bb auto
// OFFSET: [0x008CCF30, 0x008CD090]
template <uint32_t size>
void CDataStoreCache<size>::InternalInitialize(uint8_t*& data, uint32_t& base, uint32_t& alloc) {
    data = this->m_cache;
    alloc = size;
}

// VERIFY: 91276e33 manual
// OFFSET: 0x008CCF50
template <uint32_t size>
void CDataStoreCache<size>::InternalDestroy(uint8_t*& data, uint32_t& base, uint32_t& alloc) {
    if (data == this->m_cache) {
        data = nullptr;
        alloc = 0;
    } else {
        if (data) {
            SMemFree(data, __FILE__, __LINE__, 0);
        }

        data = nullptr;
        alloc = 0;
    }
}

// VERIFY: a0ace69c auto
// OFFSET: 0x008CD0B0
template <uint32_t size>
int32_t CDataStoreCache<size>::InternalFetchWrite(uint32_t pos, uint32_t bytes, uint8_t*& data, uint32_t& base, uint32_t& alloc, const char* fileName, int32_t lineNumber) {
    uint32_t newAlloc = pos + bytes;

    if (newAlloc <= alloc) {
        return 1;
    }

    if (data != this->m_cache) {
        data = static_cast<uint8_t*>(CDataStore::ReAlloc(data, newAlloc, fileName, lineNumber));
        alloc = newAlloc;
        return 1;
    }

    uint8_t* newData;

    if (newAlloc) {
        newData = static_cast<uint8_t*>(fileName ? SMemAlloc(newAlloc, fileName, lineNumber, 0) : SMemAlloc(newAlloc, __FILE__, __LINE__, 0));
    } else {
        newData = nullptr;
    }

    data = newData;
    memcpy(newData, this->m_cache, pos < alloc ? pos : alloc);
    alloc = newAlloc;

    return 1;
}

// VERIFY: 1f74376a auto
// OFFSET: 0x008CCFC0
template <uint32_t size>
void CDataStoreCache<size>::DetachBuffer(void** data, uint32_t* size_, uint32_t* alloc) {
    void* detachedData;
    uint32_t detachedSize;

    CDataStore::DetachBuffer(&detachedData, &detachedSize, alloc);

    if (detachedData == this->m_cache && detachedSize) {
        detachedData = SMemAlloc(detachedSize, __FILE__, __LINE__, 0);
        memcpy(detachedData, this->m_cache, detachedSize);

        if (alloc) {
            *alloc = detachedSize;
        }
    }

    if (data) {
        *data = detachedData;
    }

    if (size_) {
        *size_ = detachedSize;
    }
}

#endif
