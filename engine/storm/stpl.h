#ifndef ENGINE_SOURCE_STORM_H_STPL_H
#define ENGINE_SOURCE_STORM_H_STPL_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <typeinfo>
#include "engine/storm/storm.h"

// LinkNode modes are relative to the supplied node, including the terminator.
// AFTER the terminator inserts at the head; BEFORE it inserts at the tail.
enum TSLIST_LINK_TYPE : uint32_t {
    TSLIST_LINK_AFTER = 1,
    TSLIST_LINK_BEFORE = 2,
};

// NewNode alone accepts zero to allocate without linking.
constexpr uint32_t TSLIST_NEWNODE_UNLINKED = 0;

template <class T>
class TSLink {
    public:
    TSLink<T>* m_prevLink;
    T* m_next;

    TSLink();
    ~TSLink();
    int32_t IsLinked();
    T* Next() const;
    TSLink<T>* NextLink(ptrdiff_t linkoffset);
    T* Prev();
    T* RawNext();
    void Unlink();
};

template <class T>
class TSGetLink {
    public:
    static TSLink<T>* Link(T* nodeptr, ptrdiff_t linkoffset);
};

template <class T>
class TSGetExplicitLink {
    public:
    static TSLink<T>* Link(T* nodeptr, ptrdiff_t linkoffset);
};

template <class T, class TGetLink = TSGetLink<T> >
class TSList {
    public:
    ptrdiff_t m_linkoffset;
    TSLink<T> m_terminator;

    static int32_t IsEnd(T* ptr);

    TSList();
    TSList(const TSList<T, TGetLink>& source);
    ~TSList();
    void ChangeLinkOffset(ptrdiff_t linkoffset);
    void Clear();
    void Combine(TSList<T, TGetLink>* list, uint32_t linktype, T* existingptr);
    T* DeleteNode(T* ptr);
    T* Head() const;
    void InitializeTerminator();
    int32_t IsEmpty();
    int32_t IsLinked(T* ptr);
    TSLink<T>* Link(T* ptr);
    void LinkNode(T* ptr, uint32_t linktype, T* existingptr);
    void LinkToHead(T* ptr);
    void LinkToTail(T* ptr);
    T* NewNode(uint32_t location, size_t extrabytes, uint32_t flags);
    T* Next(T* ptr) const;
    T* Prev(T* ptr);
    T* RawNext(T* ptr);
    void SetLinkOffset(ptrdiff_t linkoffset);
    T* Tail();
    void UnlinkAll();
    void UnlinkNode(T* ptr);
};

template <class T, int offset = static_cast<int>(0xDDDDDDDD)>
class TSExplicitList : public TSList<T, TSGetExplicitLink<T> > {
    public:
    TSExplicitList();
};

template <class T>
class TSLinkedNode {
    public:
    TSLink<T> m_link;

    T* Next();
    T* RawNext();
};

// 12213 has no TSBaseArray (0.5.3 did): the array members live in TSFixedArray.
// The assert builds (3.0.2 Windows, 12213 Mac) make MemFileName/MemLineNo virtual,
// adding a vptr at +0 (3.0.2: {MemFileName, MemLineNo}); retail 3.3.5 Windows has
// none, so the offsets below are the retail ones.
template <class T>
class TSFixedArray {
    public:
    uint32_t m_alloc;
    uint32_t m_count;
    T* m_data;

    T& operator[](uint32_t index);
    uint32_t Count() const;
    // INLINED (name inferred): 12213 asserts "this->m_alloc >= this->m_count" (stpl.h:1063) before using the gap.
    uint32_t UnusedCount() const {
        STORM_ASSERT(this->m_alloc >= this->m_count);
        return this->m_alloc - this->m_count;
    }
#if defined(WOWDECOMP_ASSERTIONS)
    virtual const char* MemFileName();
    virtual int32_t MemLineNo();
#else
    const char* MemFileName();
    int32_t MemLineNo();
#endif
    T* Ptr();
    T* Top();

    TSFixedArray();
    TSFixedArray(const TSFixedArray<T>& source);
    ~TSFixedArray();
    TSFixedArray<T>& operator=(const TSFixedArray<T>& source);
    void Clear();
    void ReallocAndClearData(uint32_t count);
    void ReallocData(uint32_t count);
    void Set(uint32_t count, const T* data);
    void SetCount(uint32_t count);
};

template <class T>
class TSStackArray {
    public:
    uint32_t m_count;
    T* m_data;

    TSStackArray(T* data, uint32_t count, int32_t construct);
    void SetCount(uint32_t count);
};

template <class T>
class TSGrowableArray : public TSFixedArray<T> {
    public:
    uint32_t m_chunk;

    TSGrowableArray();
    uint32_t Add(uint32_t count, const T* data);
    uint32_t Add(uint32_t count, uint32_t incr, const T* data);
    uint32_t CalcChunkSize(uint32_t count);
    void GrowToFit(uint32_t index, int32_t zero);
    T* New();
    T* New(const T& source);
    void Reserve(uint32_t count, int32_t round);
    void SetCount(uint32_t count);
};

template <class T, uint32_t N>
class TSCGrowableArray {
    public:
    union {
        T m_inline[N];
        TSGrowableArray<T> m_dynamic;
    };
    uint32_t m_count;

    TSCGrowableArray();
    ~TSCGrowableArray();
    T& operator[](uint32_t index);
    uint32_t Count() const {
        return this->m_count == 0xFFFFFFFF ? this->m_dynamic.m_count : this->m_count;
    }

    void BecomeDynamic();
    T* New(const T& source);
    void SetCount(uint32_t count);
};

template <class T, class TKey>
class TSHashObject {
    public:
    uint32_t m_hashval;
    TSLink<T> m_linktoslot;
    TSLink<T> m_linktofull;
    TKey m_key;

    ~TSHashObject();
};

template <class T, class TKey>
class TSHashTable {
    public:
    TSExplicitList<T> m_fulllist;
    uint32_t m_fullnessIndicator;
    TSGrowableArray<TSExplicitList<T> > m_slotlistarray;
    uint32_t m_slotmask;

    virtual void InternalDelete(T* ptr);
    virtual T* InternalNew(TSExplicitList<T>* listptr, size_t extrabytes, uint32_t flags);
    virtual ~TSHashTable();
    virtual void Destroy();

    TSHashTable();
    void Clear();
    void Delete(T* ptr);
    T* DeleteNode(T* ptr);
    void GrowListArray(uint32_t newarraysize);
    T* Head();
    void Initialize();
    void Insert(T* ptr, uint32_t hashval, const TKey& key);
    void Insert(T* ptr, uint32_t hashval, const char* str);
    void Insert(T* ptr, const char* str);
    void InternalClear(int32_t warn);
    void InternalLinkNode(T* ptr, uint32_t hashval);
    T* InternalNewNode(uint32_t hashval, size_t extrabytes, uint32_t flags);
    int32_t MonitorFullness(uint32_t slot);
    T* New(uint32_t hashval, const TKey& key, size_t extrabytes, uint32_t flags);
    T* New(uint32_t hashval, const char* str, size_t extrabytes, uint32_t flags);
    T* New(const char* str, size_t extrabytes, uint32_t flags);
    T* Next(T* ptr);
    T* Ptr(uint32_t hashval, const TKey& key);
    T* Ptr(const char* str);
    void Unlink(T* ptr);
};

struct HASHKEY_CONSTSTR {
    const char* m_str;

    HASHKEY_CONSTSTR& operator=(const char* str);
    bool operator==(const char* str);
};

class HASHKEY_CONSTSTRI : public HASHKEY_CONSTSTR {
    public:
    HASHKEY_CONSTSTRI& operator=(const char* str);
    bool operator==(const char* str);
};

// Name from the 12213 Mac RTTI (TSHashTable<DBCache<...>::REVERSEENTRY, HASHKEY_CONSTUTF8I>).
class HASHKEY_CONSTUTF8I : public HASHKEY_CONSTSTR {
    public:
    HASHKEY_CONSTUTF8I& operator=(const char* str);
    bool operator==(const char* str);
};

class HASHKEY_DWORD {
    public:
    uint32_t m_key;

    bool operator==(const HASHKEY_DWORD& key);
};

// Name from 12213 RTTI (TSHashTable<DESTLOCSPELLCASTINDEXHASHNODE, HASHKEY_LONGLONG>).
class HASHKEY_LONGLONG {
    public:
    uint64_t m_key;

    bool operator==(const HASHKEY_LONGLONG& key);
};

class HASHKEY_NONE {
    public:
    bool operator==(const HASHKEY_NONE& key);
};

class HASHKEY_PTR {
    public:
    void* m_key;

    bool operator==(const HASHKEY_PTR& key);
};

class HASHKEY_STR {
    public:
    char* m_str;

    HASHKEY_STR();
    ~HASHKEY_STR();
    HASHKEY_STR& operator=(const char* str);
    bool operator==(const char* str);
};

class HASHKEY_STRI : public HASHKEY_STR {
    public:
    HASHKEY_STRI& operator=(const char* str);
    bool operator==(const char* str);
};

struct HASHKEY_UTF8I {
    char* m_str;

    HASHKEY_UTF8I();
    ~HASHKEY_UTF8I();
    HASHKEY_UTF8I& operator=(const char* str);
    bool operator==(const char* str);
};

template <class T, class TKey>
class TSHashTableReuse : public TSHashTable<T, TKey> {
    public:
    TSExplicitList<T> m_reuseList;

    virtual void InternalDelete(T* ptr);
    virtual T* InternalNew(TSExplicitList<T>* listptr, size_t extrabytes, uint32_t flags);
    virtual ~TSHashTableReuse();
    virtual void Destroy();

    TSHashTableReuse();
    void Destructor();
};

template <class T, class THandle>
class TSExportTableSimpleReuse : public TSHashTableReuse<T, HASHKEY_NONE> {
    public:
    HASHKEY_NONE m_key;
    uint32_t m_sequence;
    int32_t m_wrapped;

    TSExportTableSimpleReuse();
    void Delete(T* ptr);
    THandle GenerateUniqueHandle();
    T* New(THandle* handle);
    T* Ptr(THandle handle);
};

template <class T, class THandle, class TLockedHandle, class TSync>
class TSExportTableSyncReuse : public TSExportTableSimpleReuse<T, THandle> {
    public:
    TSync m_sync;

    ~TSExportTableSyncReuse();
    void Delete(THandle handle);
    void DeleteUnlock(T* ptr, TLockedHandle lockedhandle);
    int32_t IsForWriting(TLockedHandle lockedhandle);
    T* Lock(THandle handle, TLockedHandle* lockedhandle, int32_t forwriting);
    T* NewLock(THandle* handle, TLockedHandle* lockedhandle);
    void SyncEnterLock(TLockedHandle* lockedhandle, int32_t forwriting);
    void SyncLeaveLock(TLockedHandle lockedhandle);
    void Unlock(TLockedHandle lockedhandle);
};

template <class T>
TSLink<T>::TSLink() {
    this->m_prevLink = nullptr;
    this->m_next = nullptr;
}

template <class T>
TSLink<T>::~TSLink() {
    this->Unlink();
}

template <class T>
int32_t TSLink<T>::IsLinked() {
    return this->m_next != nullptr;
}

template <class T>
T* TSLink<T>::Next() const {
    return (reinterpret_cast<uintptr_t>(this->m_next) & 1) ? nullptr : this->m_next;
}

template <class T>
TSLink<T>* TSLink<T>::NextLink(ptrdiff_t linkoffset) {
    uintptr_t next = reinterpret_cast<uintptr_t>(this->m_next);

    if ((next & 1) || !next) {
        return reinterpret_cast<TSLink<T>*>(next & ~static_cast<uintptr_t>(1));
    }

    if (linkoffset < 0) {
        linkoffset = reinterpret_cast<uint8_t*>(this) - reinterpret_cast<uint8_t*>(this->m_prevLink->m_next);
    }

    return reinterpret_cast<TSLink<T>*>(reinterpret_cast<uint8_t*>(this->m_next) + linkoffset);
}

template <class T>
T* TSLink<T>::Prev() {
    return this->m_prevLink->m_prevLink->Next();
}

template <class T>
T* TSLink<T>::RawNext() {
    return this->m_next;
}

template <class T>
void TSLink<T>::Unlink() {
    if (this->m_prevLink) {
        this->NextLink(-1)->m_prevLink = this->m_prevLink;
        this->m_prevLink->m_next = this->m_next;
        this->m_prevLink = nullptr;
        this->m_next = nullptr;
    }
}

template <class T>
TSLink<T>* TSGetLink<T>::Link(T* nodeptr, ptrdiff_t linkoffset) {
    return &static_cast<TSLinkedNode<T>*>(nodeptr)->m_link;
}

template <class T>
TSLink<T>* TSGetExplicitLink<T>::Link(T* nodeptr, ptrdiff_t linkoffset) {
    return reinterpret_cast<TSLink<T>*>(reinterpret_cast<uint8_t*>(nodeptr) + linkoffset);
}

template <class T, class TGetLink>
int32_t TSList<T, TGetLink>::IsEnd(T* ptr) {
    return (reinterpret_cast<uintptr_t>(ptr) & 1) || !ptr;
}

template <class T, class TGetLink>
TSList<T, TGetLink>::TSList() {
    this->SetLinkOffset(0);
}

template <class T, class TGetLink>
TSList<T, TGetLink>::TSList(const TSList<T, TGetLink>& source) {
    this->SetLinkOffset(source.m_linkoffset);
}

template <class T, class TGetLink>
TSList<T, TGetLink>::~TSList() {
    this->UnlinkAll();
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::ChangeLinkOffset(ptrdiff_t linkoffset) {
    if (linkoffset != this->m_linkoffset) {
        this->UnlinkAll();
        this->SetLinkOffset(linkoffset);
    }
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::Clear() {
    T* node;

    while ((node = this->Head()) != nullptr) {
        this->DeleteNode(node);
    }
}

template <class T, class TGetLink>
T* TSList<T, TGetLink>::DeleteNode(T* ptr) {
    T* next = this->Next(ptr);

    ptr->~T();
    SMemFree(ptr, typeid(T).name(), SLOG_OBJECT, 0);

    return next;
}

template <class T, class TGetLink>
T* TSList<T, TGetLink>::Head() const {
    return this->m_terminator.Next();
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::InitializeTerminator() {
    this->m_terminator.m_prevLink = &this->m_terminator;
    this->m_terminator.m_next = reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(&this->m_terminator) | 1);
}

template <class T, class TGetLink>
int32_t TSList<T, TGetLink>::IsEmpty() {
    return this->Head() == nullptr;
}

template <class T, class TGetLink>
int32_t TSList<T, TGetLink>::IsLinked(T* ptr) {
    return this->Link(ptr)->IsLinked();
}

template <class T, class TGetLink>
TSLink<T>* TSList<T, TGetLink>::Link(T* ptr) {
    return ptr ? TGetLink::Link(ptr, this->m_linkoffset) : &this->m_terminator;
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::LinkNode(T* ptr, uint32_t linktype, T* existingptr) {
    TSLink<T>* link = this->Link(ptr);
    link->Unlink();

    TSLink<T>* existinglink = this->Link(existingptr);

    if (linktype == TSLIST_LINK_AFTER) {
        link->m_prevLink = existinglink;
        link->m_next = existinglink->m_next;
        existinglink->NextLink(this->m_linkoffset)->m_prevLink = link;
        existinglink->m_next = ptr;
    } else {
        link->m_prevLink = existinglink->m_prevLink;
        link->m_next = existinglink->m_prevLink->m_next;
        existinglink->m_prevLink->m_next = ptr;
        existinglink->m_prevLink = link;
    }
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::LinkToHead(T* ptr) {
    this->LinkNode(ptr, TSLIST_LINK_AFTER, nullptr);
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::LinkToTail(T* ptr) {
    this->LinkNode(ptr, TSLIST_LINK_BEFORE, nullptr);
}

template <class T, class TGetLink>
T* TSList<T, TGetLink>::NewNode(uint32_t location, size_t extrabytes, uint32_t flags) {
    T* node = new (SMemAlloc(sizeof(T) + extrabytes, typeid(T).name(), SLOG_OBJECT, flags | SMEM_FLAG_ZEROMEMORY)) T;

    if (location) {
        this->LinkNode(node, location, nullptr);
    }

    return node;
}

template <class T, class TGetLink>
T* TSList<T, TGetLink>::Next(T* ptr) const {
    const TSLink<T>* link = ptr ? TGetLink::Link(ptr, this->m_linkoffset) : &this->m_terminator;
    return link->Next();
}

template <class T, class TGetLink>
T* TSList<T, TGetLink>::Prev(T* ptr) {
    return this->Link(ptr)->Prev();
}

template <class T, class TGetLink>
T* TSList<T, TGetLink>::RawNext(T* ptr) {
    return this->Link(ptr)->RawNext();
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::SetLinkOffset(ptrdiff_t linkoffset) {
    this->m_linkoffset = linkoffset;
    this->InitializeTerminator();
}

template <class T, class TGetLink>
T* TSList<T, TGetLink>::Tail() {
    return this->m_terminator.Prev();
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::UnlinkAll() {
    T* node;

    while ((node = this->Head()) != nullptr) {
        this->UnlinkNode(node);
    }
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::Combine(TSList<T, TGetLink>* list, uint32_t linktype, T* existingptr) {
    if (!list) {
        DebugValidate("list");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (list == this) {
        DebugValidate("list != this");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (list->m_linkoffset != this->m_linkoffset) {
        DebugValidate("list->m_linkoffset == m_linkoffset");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (list->m_terminator.m_prevLink == &list->m_terminator) {
        return;
    }

    TSLink<T>* link = existingptr ? this->Link(existingptr) : &this->m_terminator;

    if (linktype == TSLIST_LINK_AFTER) {
        link = link->NextLink(this->m_linkoffset);
    }

    TSLink<T>* prev = link->m_prevLink;
    T* next = prev->m_next;
    prev->m_next = list->m_terminator.m_next;
    link->m_prevLink = list->m_terminator.m_prevLink;
    list->m_terminator.NextLink(this->m_linkoffset)->m_prevLink = prev;
    list->m_terminator.m_prevLink->m_next = next;
    list->m_terminator.m_prevLink = &list->m_terminator;
    list->m_terminator.m_next = reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(&list->m_terminator) | 1);
}

template <class T, class TGetLink>
void TSList<T, TGetLink>::UnlinkNode(T* ptr) {
    this->Link(ptr)->Unlink();
}

template <class T, int offset>
TSExplicitList<T, offset>::TSExplicitList() {
    this->SetLinkOffset(offset);
}

template <class T>
T* TSLinkedNode<T>::Next() {
    return this->m_link.Next();
}

template <class T>
T* TSLinkedNode<T>::RawNext() {
    return this->m_link.RawNext();
}

template <class T>
void TSSwap(T& a, T& b) {
    T temp = a;
    a = b;
    b = temp;
}

template <class T>
T& TSFixedArray<T>::operator[](uint32_t index) {
    return this->m_data[index];
}

template <class T>
uint32_t TSFixedArray<T>::Count() const {
    return this->m_count;
}

template <class T>
const char* TSFixedArray<T>::MemFileName() {
    return typeid(T).name();
}

template <class T>
int32_t TSFixedArray<T>::MemLineNo() {
    return -2;
}

template <class T>
T* TSFixedArray<T>::Ptr() {
    return this->m_data;
}

template <class T>
T* TSFixedArray<T>::Top() {
    return this->m_count ? &this->m_data[this->m_count - 1] : nullptr;
}

template <class T>
TSFixedArray<T>::TSFixedArray() {
    this->m_alloc = 0;
    this->m_count = 0;
    this->m_data = nullptr;
}

template <class T>
TSFixedArray<T>::TSFixedArray(const TSFixedArray<T>& source) {
    this->m_alloc = 0;
    this->m_count = 0;
    this->m_data = nullptr;
    this->Set(source.m_count, source.m_data);
}

template <class T>
TSFixedArray<T>::~TSFixedArray() {
    for (uint32_t i = 0; i < this->m_count; i++) {
        this->m_data[i].~T();
    }

    if (this->m_data) {
        SMemFree(this->m_data, this->MemFileName(), this->MemLineNo(), 0);
    }
}

template <class T>
void TSFixedArray<T>::Clear() {
    this->~TSFixedArray<T>();
    this->m_alloc = 0;
    this->m_count = 0;
    this->m_data = nullptr;
}

template <class T>
void TSFixedArray<T>::ReallocAndClearData(uint32_t count) {
    for (uint32_t i = 0; i < this->m_count; i++) {
        this->m_data[i].~T();
    }

    if (count != this->m_count) {
        this->m_alloc = count;

        if (this->m_data || count) {
            this->m_data = static_cast<T*>(SMemReAlloc(this->m_data, sizeof(T) * count, this->MemFileName(), this->MemLineNo(), 0));
        }
    }
}

template <class T>
void TSFixedArray<T>::ReallocData(uint32_t count) {
    T* olddata = this->m_data;

    for (uint32_t i = count; i < this->m_count; i++) {
        olddata[i].~T();
    }

    this->m_alloc = count;
    this->m_data = static_cast<T*>(SMemReAlloc(olddata, sizeof(T) * count, this->MemFileName(), this->MemLineNo(), SMEM_FLAG_NOREALLOC));

    if (!this->m_data) {
        this->m_data = static_cast<T*>(SMemAlloc(sizeof(T) * count, this->MemFileName(), this->MemLineNo(), 0));

        if (olddata) {
            uint32_t copycount = count < this->m_count ? count : this->m_count;

            for (uint32_t i = 0; i < copycount; i++) {
                new (&this->m_data[i]) T(olddata[i]);
                olddata[i].~T();
            }

            SMemFree(olddata, this->MemFileName(), this->MemLineNo(), 0);
        }
    }
}

template <class T>
void TSFixedArray<T>::Set(uint32_t count, const T* data) {
    this->ReallocAndClearData(count);

    for (uint32_t i = 0; i < count; i++) {
        new (&this->m_data[i]) T(data[i]);
    }

    this->m_count = count;
}

template <class T>
void TSFixedArray<T>::SetCount(uint32_t count) {
    if (count != this->m_count) {
        if (count) {
            this->ReallocData(count);

            for (uint32_t i = this->m_count; i < count; i++) {
                new (&this->m_data[i]) T;
            }

            this->m_count = count;
        } else {
            this->Clear();
        }
    }
}

template <class T>
TSFixedArray<T>& TSFixedArray<T>::operator=(const TSFixedArray<T>& source) {
    if (this != &source) {
        this->Set(source.m_count, source.m_data);
    }

    return *this;
}

template <class T>
TSGrowableArray<T>::TSGrowableArray() {
    this->m_chunk = 0;
}

template <class T>
uint32_t TSGrowableArray<T>::Add(uint32_t count, const T* data) {
    uint32_t newcount = this->m_count + count;

    if (newcount > this->m_alloc) {
        uint32_t chunk = this->m_chunk ? this->m_chunk : this->CalcChunkSize(newcount);

        if (newcount % chunk && newcount + chunk - newcount % chunk > newcount) {
            newcount += chunk - newcount % chunk;
        }

        this->ReallocData(newcount);
    }

    T* element = &this->m_data[this->m_count];
    T* end = element + count;

    for (; element != end; element++) {
        new (element) T(*data++);
    }

    this->m_count += count;

    return this->m_count - count;
}

template <class T>
uint32_t TSGrowableArray<T>::Add(uint32_t count, uint32_t incr, const T* data) {
    uint32_t newcount = this->m_count + count;

    if (newcount > this->m_alloc) {
        uint32_t chunk = this->m_chunk ? this->m_chunk : this->CalcChunkSize(newcount);

        if (newcount % chunk && newcount + chunk - newcount % chunk > newcount) {
            newcount += chunk - newcount % chunk;
        }

        this->ReallocData(newcount);
    }

    T* element = &this->m_data[this->m_count];
    T* end = element + count;

    for (; element != end; element++) {
        new (element) T(*data);
        data = reinterpret_cast<const T*>(reinterpret_cast<const uint8_t*>(data) + incr);
    }

    this->m_count += count;

    return this->m_count - count;
}

template <class T>
uint32_t TSGrowableArray<T>::CalcChunkSize(uint32_t count) {
    uint32_t maxchunk = 256 / sizeof(T) > 8 ? 256 / sizeof(T) : 8;

    if (count >= maxchunk) {
        this->m_chunk = maxchunk;
        return maxchunk;
    }

    uint32_t result = count;

    for (uint32_t bits = count & (count - 1); bits; bits &= bits - 1) {
        result = bits;
    }

    return result ? result : 1;
}

template <class T>
void TSGrowableArray<T>::GrowToFit(uint32_t index, int32_t zero) {
    if (index >= this->m_count) {
        uint32_t newcount = index + 1;

        if (newcount > this->m_alloc) {
            uint32_t chunk = this->m_chunk ? this->m_chunk : this->CalcChunkSize(newcount);
            uint32_t alloc = newcount;

            // A rounded size that wrapped is smaller than what is asked for: keep the exact one.
            if (newcount % chunk && newcount + chunk - newcount % chunk > newcount) {
                alloc = newcount + chunk - newcount % chunk;
            }

            this->ReallocData(alloc);
        }

        if (zero) {
            memset(&this->m_data[this->m_count], 0, sizeof(T) * (index - this->m_count + 1));
        }

        this->m_count = newcount;
    }
}

template <class T>
T* TSGrowableArray<T>::New() {
    uint32_t newcount = this->m_count + 1;

    if (newcount > this->m_alloc) {
        uint32_t chunk = this->m_chunk ? this->m_chunk : this->CalcChunkSize(newcount);

        if (newcount % chunk && newcount + chunk - newcount % chunk > newcount) {
            newcount += chunk - newcount % chunk;
        }

        this->ReallocData(newcount);
    }

    T* element = &this->m_data[this->m_count++];

    return new (element) T;
}

template <class T>
T* TSGrowableArray<T>::New(const T& source) {
    uint32_t newcount = this->m_count + 1;

    if (newcount > this->m_alloc) {
        uint32_t chunk = this->m_chunk ? this->m_chunk : this->CalcChunkSize(newcount);

        if (newcount % chunk && newcount + chunk - newcount % chunk > newcount) {
            newcount += chunk - newcount % chunk;
        }

        this->ReallocData(newcount);
    }

    T* element = &this->m_data[this->m_count++];

    return new (element) T(source);
}

template <class T>
void TSGrowableArray<T>::Reserve(uint32_t count, int32_t round) {
    uint32_t newcount = this->m_count + count;

    if (newcount <= this->m_alloc) {
        return;
    }

    if (round) {
        uint32_t chunk = this->m_chunk ? this->m_chunk : this->CalcChunkSize(newcount);

        if (newcount % chunk && newcount + chunk - newcount % chunk > newcount) {
            newcount += chunk - newcount % chunk;
        }
    }

    this->ReallocData(newcount);
}

template <class T>
void TSGrowableArray<T>::SetCount(uint32_t count) {
    if (count > this->m_count) {
        if (count > this->m_alloc) {
            uint32_t chunk = this->m_chunk ? this->m_chunk : this->CalcChunkSize(count);
            uint32_t alloc = count;

            // A rounded size that wrapped is smaller than what is asked for: keep the exact one.
            if (count % chunk && count + chunk - count % chunk > count) {
                alloc = count + chunk - count % chunk;
            }

            this->ReallocData(alloc);
        }

        for (uint32_t i = this->m_count; i < count; i++) {
            new (&this->m_data[i]) T;
        }
    } else if (count < this->m_count) {
        for (uint32_t i = count; i < this->m_count; i++) {
            this->m_data[i].~T();
        }
    }

    this->m_count = count;
}

template <class T, class TKey>
TSHashObject<T, TKey>::~TSHashObject() {
}

template <class T, class TKey>
void TSHashTable<T, TKey>::InternalDelete(T* ptr) {
    ptr->~T();
    SMemFree(ptr, typeid(T).name(), SLOG_OBJECT, 0);
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::InternalNew(TSExplicitList<T>* listptr, size_t extrabytes, uint32_t flags) {
    return listptr->NewNode(TSLIST_LINK_AFTER, extrabytes, flags);
}

template <class T, class TKey>
TSHashTable<T, TKey>::~TSHashTable() {
    this->InternalClear(1);
}

template <class T, class TKey>
TSHashTable<T, TKey>::TSHashTable() {
    this->m_fullnessIndicator = 0;
    this->m_fulllist.ChangeLinkOffset(offsetof(T, m_linktofull));
    this->m_slotmask = 0xFFFFFFFF;
}

template <class T, class TKey>
void TSHashTable<T, TKey>::Clear() {
    this->InternalClear(0);
}

template <class T, class TKey>
void TSHashTable<T, TKey>::Destroy() {
    this->InternalClear(1);
    this->m_slotmask = 0xFFFFFFFF;
    this->m_slotlistarray.Clear();
}

template <class T, class TKey>
void TSHashTable<T, TKey>::Delete(T* ptr) {
    this->Unlink(ptr);
    this->InternalDelete(ptr);
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::DeleteNode(T* ptr) {
    T* next = this->m_fulllist.Next(ptr);
    this->Unlink(ptr);
    this->InternalDelete(ptr);

    return next;
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::Next(T* ptr) {
    return this->m_fulllist.Next(ptr);
}

template <class T, class TKey>
void TSHashTable<T, TKey>::GrowListArray(uint32_t newarraysize) {
    uint32_t oldarraysize = this->m_slotmask + 1;

    TSExplicitList<T> templist;
    templist.ChangeLinkOffset(offsetof(T, m_linktoslot));

    for (uint32_t i = 0; i < oldarraysize; i++) {
        T* node;

        while ((node = this->m_slotlistarray[i].Head()) != nullptr) {
            templist.LinkToTail(node);
        }
    }

    this->m_slotlistarray.SetCount(newarraysize);

    for (uint32_t i = 0; i < newarraysize; i++) {
        this->m_slotlistarray[i].ChangeLinkOffset(offsetof(T, m_linktoslot));
    }

    this->m_slotmask = newarraysize - 1;

    T* node;

    while ((node = templist.Head()) != nullptr) {
        this->m_slotlistarray[node->m_hashval & this->m_slotmask].LinkToTail(node);
    }
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::Head() {
    return this->m_fulllist.Head();
}

template <class T, class TKey>
void TSHashTable<T, TKey>::Initialize() {
    this->m_slotmask = 3;
    this->m_slotlistarray.SetCount(4);

    for (uint32_t i = 0; i <= this->m_slotmask; i++) {
        this->m_slotlistarray[i].ChangeLinkOffset(offsetof(T, m_linktoslot));
    }
}

template <class T, class TKey>
void TSHashTable<T, TKey>::Insert(T* ptr, uint32_t hashval, const TKey& key) {
    this->InternalLinkNode(ptr, hashval);
    ptr->m_key = key;
}

template <class T, class TKey>
void TSHashTable<T, TKey>::Insert(T* ptr, uint32_t hashval, const char* str) {
    this->InternalLinkNode(ptr, hashval);
    ptr->m_key = str;
}

template <class T, class TKey>
void TSHashTable<T, TKey>::Insert(T* ptr, const char* str) {
    this->Insert(ptr, SStrHashHT(str), str);
}

template <class T, class TKey>
void TSHashTable<T, TKey>::InternalClear(int32_t warn) {
    this->m_fullnessIndicator = 0;
    this->m_fulllist.UnlinkAll();

    if (warn) {
        for (uint32_t i = 0; i < this->m_slotlistarray.Count(); i++) {
            this->m_slotlistarray[i].UnlinkAll();
        }
    } else {
        for (uint32_t i = 0; i < this->m_slotlistarray.Count(); i++) {
            T* node;

            while ((node = this->m_slotlistarray[i].Head()) != nullptr) {
                this->InternalDelete(node);
            }
        }
    }
}

template <class T, class TKey>
void TSHashTable<T, TKey>::InternalLinkNode(T* ptr, uint32_t hashval) {
    if (this->m_slotmask == 0xFFFFFFFF) {
        this->Initialize();
    }

    uint32_t slot = hashval & this->m_slotmask;

    if (this->MonitorFullness(slot)) {
        slot = hashval & this->m_slotmask;
    }

    this->m_slotlistarray[slot].LinkToTail(ptr);
    this->m_fulllist.LinkToTail(ptr);
    ptr->m_hashval = hashval;
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::InternalNewNode(uint32_t hashval, size_t extrabytes, uint32_t flags) {
    if (this->m_slotmask == 0xFFFFFFFF) {
        this->Initialize();
    }

    uint32_t slot = hashval & this->m_slotmask;

    if (this->MonitorFullness(slot)) {
        slot = hashval & this->m_slotmask;
    }

    T* node = this->InternalNew(&this->m_slotlistarray[slot], extrabytes, flags);
    this->m_fulllist.LinkToTail(node);

    return node;
}

template <class T, class TKey>
int32_t TSHashTable<T, TKey>::MonitorFullness(uint32_t slot) {
    if (this->m_slotmask >= 0x1FFF) {
        return 0;
    }

    this->m_fullnessIndicator = this->m_fullnessIndicator > 3 ? this->m_fullnessIndicator - 3 : 0;

    for (T* node = this->m_slotlistarray[slot].Head(); node; node = this->m_slotlistarray[slot].Next(node)) {
        if (++this->m_fullnessIndicator > 13) {
            this->m_fullnessIndicator = 0;
            this->GrowListArray(2 * this->m_slotmask + 2);
            return 1;
        }
    }

    return 0;
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::New(uint32_t hashval, const TKey& key, size_t extrabytes, uint32_t flags) {
    T* node = this->InternalNewNode(hashval, extrabytes, flags);
    node->m_hashval = hashval;
    node->m_key = key;

    return node;
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::New(uint32_t hashval, const char* str, size_t extrabytes, uint32_t flags) {
    T* node = this->InternalNewNode(hashval, extrabytes, flags);
    node->m_hashval = hashval;
    node->m_key = str;

    return node;
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::New(const char* str, size_t extrabytes, uint32_t flags) {
    return this->New(SStrHashHT(str), str, extrabytes, flags);
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::Ptr(uint32_t hashval, const TKey& key) {
    if (this->m_slotmask == 0xFFFFFFFF) {
        return nullptr;
    }

    TSExplicitList<T>& list = this->m_slotlistarray[hashval & this->m_slotmask];

    for (T* node = list.Head(); node; node = list.Next(node)) {
        if (node->m_hashval == hashval && node->m_key == key) {
            return node;
        }
    }

    return nullptr;
}

template <class T, class TKey>
T* TSHashTable<T, TKey>::Ptr(const char* str) {
    if (this->m_slotmask == 0xFFFFFFFF) {
        return nullptr;
    }

    uint32_t hashval = SStrHashHT(str);
    TSExplicitList<T>& list = this->m_slotlistarray[hashval & this->m_slotmask];

    for (T* node = list.Head(); node; node = list.Next(node)) {
        if (node->m_hashval == hashval && node->m_key == str) {
            return node;
        }
    }

    return nullptr;
}

template <class T, class TKey>
void TSHashTable<T, TKey>::Unlink(T* ptr) {
    if (ptr->m_linktoslot.IsLinked()) {
        ptr->m_linktoslot.Unlink();
        ptr->m_linktofull.Unlink();
    }
}

template <class T, class TKey>
TSHashTableReuse<T, TKey>::TSHashTableReuse() {
    this->m_reuseList.ChangeLinkOffset(offsetof(T, m_linktoslot));
}

template <class T, class TKey>
TSHashTableReuse<T, TKey>::~TSHashTableReuse() {
    this->Destructor();
}

template <class T, class TKey>
void TSHashTableReuse<T, TKey>::Destroy() {
    this->Clear();
    this->Destructor();
}

template <class T, class TKey>
void TSHashTableReuse<T, TKey>::Destructor() {
    T* node;

    while ((node = this->m_reuseList.Head()) != nullptr) {
        this->m_reuseList.UnlinkNode(node);
        SMemFree(node, typeid(T).name(), SLOG_OBJECT, 0);
    }
}

template <class T, class TKey>
void TSHashTableReuse<T, TKey>::InternalDelete(T* ptr) {
    this->m_fulllist.UnlinkNode(ptr);
    ptr->~T();
    new (&ptr->m_linktoslot) TSLink<T>;
    this->m_reuseList.LinkToHead(ptr);
}

template <class T, class TKey>
T* TSHashTableReuse<T, TKey>::InternalNew(TSExplicitList<T>* listptr, size_t extrabytes, uint32_t flags) {
    STORM_ASSERT(!extrabytes);

    T* node = this->m_reuseList.Head();

    if (!node) {
        return listptr->NewNode(TSLIST_LINK_AFTER, 0, 0);
    }

    this->m_reuseList.UnlinkNode(node);
    new (node) T;
    listptr->LinkToHead(node);

    return node;
}

template <class T, class THandle>
TSExportTableSimpleReuse<T, THandle>::TSExportTableSimpleReuse() {
    this->m_sequence = static_cast<uint32_t>(~reinterpret_cast<uintptr_t>(this) & 0xFFFFFFF);
    this->m_wrapped = 0;
}

template <class T, class THandle>
void TSExportTableSimpleReuse<T, THandle>::Delete(T* ptr) {
    TSHashTable<T, HASHKEY_NONE>::Delete(ptr);
}

template <class T, class THandle>
THandle TSExportTableSimpleReuse<T, THandle>::GenerateUniqueHandle() {
    do {
        while (++this->m_sequence == 0) {
            this->m_wrapped = 1;
        }
    } while (this->m_wrapped && this->Ptr(reinterpret_cast<THandle>(static_cast<uintptr_t>(this->m_sequence))));

    return reinterpret_cast<THandle>(static_cast<uintptr_t>(this->m_sequence));
}

template <class T, class THandle>
T* TSExportTableSimpleReuse<T, THandle>::New(THandle* handle) {
    THandle uniquehandle = this->GenerateUniqueHandle();
    *handle = uniquehandle;

    return TSHashTable<T, HASHKEY_NONE>::New(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(uniquehandle)), this->m_key, 0, 0);
}

template <class T, class THandle>
T* TSExportTableSimpleReuse<T, THandle>::Ptr(THandle handle) {
    return TSHashTable<T, HASHKEY_NONE>::Ptr(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(handle)), this->m_key);
}

template <class T, class THandle, class TLockedHandle, class TSync>
TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::~TSExportTableSyncReuse() {
}

template <class T, class THandle, class TLockedHandle, class TSync>
void TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::Delete(THandle handle) {
    TLockedHandle lockedhandle;
    T* ptr = this->Lock(handle, &lockedhandle, 1);
    this->DeleteUnlock(ptr, lockedhandle);
}

template <class T, class THandle, class TLockedHandle, class TSync>
void TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::DeleteUnlock(T* ptr, TLockedHandle lockedhandle) {
    TSExportTableSimpleReuse<T, THandle>::Delete(ptr);
    this->Unlock(lockedhandle);
}

template <class T, class THandle, class TLockedHandle, class TSync>
int32_t TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::IsForWriting(TLockedHandle lockedhandle) {
    return lockedhandle == reinterpret_cast<TLockedHandle>(1);
}

template <class T, class THandle, class TLockedHandle, class TSync>
T* TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::Lock(THandle handle, TLockedHandle* lockedhandle, int32_t forwriting) {
    this->SyncEnterLock(lockedhandle, forwriting);
    T* ptr = this->Ptr(handle);

    if (!ptr) {
        this->SyncLeaveLock(*lockedhandle);
        *lockedhandle = nullptr;
    }

    return ptr;
}

template <class T, class THandle, class TLockedHandle, class TSync>
T* TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::NewLock(THandle* handle, TLockedHandle* lockedhandle) {
    this->SyncEnterLock(lockedhandle, 1);
    return this->New(handle);
}

template <class T, class THandle, class TLockedHandle, class TSync>
void TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::SyncEnterLock(TLockedHandle* lockedhandle, int32_t forwriting) {
    this->m_sync.Enter(forwriting);
    *lockedhandle = reinterpret_cast<TLockedHandle>(static_cast<intptr_t>(2 * (forwriting != 0) - 1));
}

template <class T, class THandle, class TLockedHandle, class TSync>
void TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::SyncLeaveLock(TLockedHandle lockedhandle) {
    if (lockedhandle) {
        this->m_sync.Leave(this->IsForWriting(lockedhandle));
    }
}

template <class T, class THandle, class TLockedHandle, class TSync>
void TSExportTableSyncReuse<T, THandle, TLockedHandle, TSync>::Unlock(TLockedHandle lockedhandle) {
    this->SyncLeaveLock(lockedhandle);
}

inline bool HASHKEY_CONSTSTR::operator==(const char* str) {
    return this->m_str == str || SStrCmp(this->m_str, str, STORM_MAX_STR) == 0;
}

inline HASHKEY_CONSTSTR& HASHKEY_CONSTSTR::operator=(const char* str) {
    this->m_str = str;
    return *this;
}

inline HASHKEY_CONSTSTRI& HASHKEY_CONSTSTRI::operator=(const char* str) {
    this->m_str = str;
    return *this;
}

inline bool HASHKEY_CONSTSTRI::operator==(const char* str) {
    return this->m_str == str || SStrCmpI(this->m_str, str, STORM_MAX_STR) == 0;
}

inline HASHKEY_CONSTUTF8I& HASHKEY_CONSTUTF8I::operator=(const char* str) {
    this->m_str = str;
    return *this;
}

inline bool HASHKEY_CONSTUTF8I::operator==(const char* str) {
    return this->m_str == str || SStrCmpUTF8I(this->m_str, str, STORM_MAX_STR) == 0;
}

inline bool HASHKEY_NONE::operator==(const HASHKEY_NONE& key) {
    return true;
}

inline bool HASHKEY_DWORD::operator==(const HASHKEY_DWORD& key) {
    return this->m_key == key.m_key;
}

inline bool HASHKEY_LONGLONG::operator==(const HASHKEY_LONGLONG& key) {
    return this->m_key == key.m_key;
}

inline bool HASHKEY_PTR::operator==(const HASHKEY_PTR& key) {
    return this->m_key == key.m_key;
}

inline HASHKEY_STR::HASHKEY_STR() {
    this->m_str = nullptr;
}

inline HASHKEY_STR::~HASHKEY_STR() {
    if (this->m_str) {
        SMemFree(this->m_str, __FILE__, __LINE__, 0);
    }
}

inline HASHKEY_STR& HASHKEY_STR::operator=(const char* str) {
    if (this->m_str != str) {
        if (this->m_str) {
            SMemFree(this->m_str, __FILE__, __LINE__, 0);
        }

        this->m_str = SStrDupA(str, __FILE__, __LINE__);
    }

    return *this;
}

inline bool HASHKEY_STR::operator==(const char* str) {
    return SStrCmp(this->m_str, str, STORM_MAX_STR) == 0;
}

inline HASHKEY_STRI& HASHKEY_STRI::operator=(const char* str) {
    HASHKEY_STR::operator=(str);
    return *this;
}

inline bool HASHKEY_STRI::operator==(const char* str) {
    return SStrCmpI(this->m_str, str, STORM_MAX_STR) == 0;
}

inline HASHKEY_UTF8I::HASHKEY_UTF8I() {
    this->m_str = nullptr;
}

inline HASHKEY_UTF8I::~HASHKEY_UTF8I() {
    if (this->m_str) {
        SMemFree(this->m_str, __FILE__, __LINE__, 0);
    }
}

inline HASHKEY_UTF8I& HASHKEY_UTF8I::operator=(const char* str) {
    if (this->m_str != str) {
        if (this->m_str) {
            SMemFree(this->m_str, __FILE__, __LINE__, 0);
        }

        this->m_str = SStrDupA(str, __FILE__, __LINE__);
    }

    return *this;
}

inline bool HASHKEY_UTF8I::operator==(const char* str) {
    return SStrCmpUTF8I(this->m_str, str, STORM_MAX_STR) == 0;
}

template <class T>
TSStackArray<T>::TSStackArray(T* data, uint32_t count, int32_t construct) {
    this->m_data = data;

    if (construct) {
        this->m_count = count;

        for (uint32_t i = 0; i < count; i++) {
            new (&this->m_data[i]) T();
        }
    } else {
        this->m_count = 0;
    }
}

template <class T, uint32_t N>
TSCGrowableArray<T, N>::TSCGrowableArray() {
    this->m_count = 0;
}

template <class T, uint32_t N>
TSCGrowableArray<T, N>::~TSCGrowableArray() {
    if (this->m_count == 0xFFFFFFFF) {
        this->m_dynamic.~TSGrowableArray<T>();
    } else {
        this->m_count = 0;
    }
}

template <class T, uint32_t N>
T& TSCGrowableArray<T, N>::operator[](uint32_t index) {
    if (this->m_count == 0xFFFFFFFF) {
        return this->m_dynamic.m_data[index];
    }

    return this->m_inline[index];
}

template <class T, uint32_t N>
void TSCGrowableArray<T, N>::BecomeDynamic() {
    const uint32_t overlap = (sizeof(TSGrowableArray<T>) + sizeof(T) - 1) / sizeof(T);
    uint32_t count = this->m_count;

    if (count > overlap) {
        count = overlap;
    }

    T saved[overlap];

    if (count) {
        memcpy(saved, this->m_inline, sizeof(T) * count);
    }

    new (&this->m_dynamic) TSGrowableArray<T>();
    this->m_dynamic.Add(count, saved);
    this->m_dynamic.Add(this->m_count - count, &this->m_inline[count]);
    this->m_count = 0xFFFFFFFF;
}

template <class T, uint32_t N>
void TSCGrowableArray<T, N>::SetCount(uint32_t count) {
    if (this->m_count == 0xFFFFFFFF) {
        this->m_dynamic.SetCount(count);
    } else if (count <= N) {
        this->m_count = count;
    } else {
        this->BecomeDynamic();
        this->m_dynamic.SetCount(count);
    }
}

template <class T>
void TSStackArray<T>::SetCount(uint32_t count) {
    if (count == this->m_count) {
        return;
    }

    for (uint32_t i = this->m_count; i < count; i++) {
        new (&this->m_data[i]) T();
    }

    this->m_count = count;
}

#endif
