#ifndef WOW_SOURCE_DB_DBCLIENT_DBCACHE_H
#define WOW_SOURCE_DB_DBCLIENT_DBCACHE_H

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include "game/entities/objects/WGUID.h"
#include "engine/base/CDataStore.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/system/Using.h"
#include "engine/console/IConsole.h"
#include "engine/platform/OsFile.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "game/network/client-services/ClientServices.h"
#include "GameVersion.h"

class CHashKeyGUID;
class CWardenKey;

class HASHKEY_INT {
    public:
    HASHKEY_INT();
    HASHKEY_INT(int32_t key);
    bool operator==(const HASHKEY_INT& key);
};

struct DBCACHECALLBACK : public TSLinkedNode<DBCACHECALLBACK> {
    void (*m_callback)(int32_t id, const WOWGUID& guid, void* param, bool success);
    uint32_t unused_000C;
    WOWGUID m_guid;
    void* m_param;
};

// 12213 RTTI: DBCache<T, K, H> : Blizzard::Using::GlobalObject (+4), DBCache_Base (+0,
// the polymorphic base; its vtable has the one InvalidateIntKey slot).
class DBCache_Base {
    public:
    virtual void InvalidateIntKey(int32_t key) = 0;
};

template <class T, class TKey, class THashKey>
class DBCache : public Blizzard::Using::GlobalObject, public DBCache_Base {
    private:
    struct DBCACHEHASH : public TSHashObject<DBCACHEHASH, THashKey> {
        T m_record;
        TKey m_id;
        bool m_loaded;
        TSList<DBCACHECALLBACK> m_callbacks;
        bool m_noSave;
        bool m_cbInUse;
        bool m_invalidatePending;
        TSLink<DBCACHEHASH> m_pendingLink;

        ~DBCACHEHASH();
    };

    public:
    struct REVERSEENTRY : public TSHashObject<REVERSEENTRY, HASHKEY_CONSTUTF8I> {
        T* m_record;
    };

    private:
    TSHashTable<DBCACHEHASH, THashKey> m_entries;
    uint32_t m_signature;
    const char* m_fileName;
    uint32_t m_version;
    uint32_t m_queryOpcode;
    uint32_t m_multipleQueryOpcode;
    bool m_sendRequester;
    bool m_enabled;
    bool m_created;
    uint32_t m_maxQueriesPerPump;
    uint32_t m_queriesSent;
    uint32_t m_nextQueryTime;
    TSExplicitList<DBCACHEHASH, offsetof(DBCACHEHASH, m_pendingLink)> m_pending;
    TSHashTable<REVERSEENTRY, HASHKEY_CONSTUTF8I> m_reverse;

    public:
    void InvalidateIntKey(int32_t key) override;

    DBCache(uint32_t signature, const char* fileName, uint32_t queryOpcode, uint32_t multipleQueryOpcode, bool sendRequester, bool enabled, uint32_t queriesPerMinute);
    ~DBCache();
    void AddItem(T* item, TKey key);
    void AddItems(CDataStore* msg, bool single);
    void CancelCallback(TKey key, void (*callback)(int32_t id, const WOWGUID& guid, void* param, bool success), void* param);
    void Clear();
    void ClearPending();
    bool IsEnabled() const { return this->m_enabled; } // (inferred)
    void DenyItem(TKey key);
    T* GetRecord(TKey key, const WOWGUID& guid, void (*callback)(int32_t id, const WOWGUID& guid, void* param, bool success), void* param, bool unique);
    void Destroy();
    void Invalidate(TKey key);
    REVERSEENTRY* FindReverseEntry(const char* name);
    T* GetRecordByName(const char* name);
    void Idle();
    void RemoveReverseEntry(const char* name);
    void ItemAdded(T* item);
    void Load();
    bool QueryLimitReached();
    void RetryItem(TKey key);
    void Save();
    void SetTemporary(TKey key);
    void VerifyAndUpdateVersion(uint32_t version);

    private:
    void SendSingleQuery(DBCACHEHASH* hash);
};

void DBCacheReadKey(CDataStore& msg, int32_t& key);
void DBCacheReadKey(CDataStore& msg, uint64_t& key);
void DBCacheReadKey(CDataStore& msg, CWardenKey& key);
void DBCacheWriteKey(CDataStore& msg, int32_t key);
void DBCacheWriteKey(CDataStore& msg, uint64_t key);
void DBCacheWriteKey(CDataStore& msg, const CWardenKey& key);
bool DBCacheIsNullKey(int32_t key);
bool DBCacheIsNullKey(uint64_t key);
bool DBCacheIsNullKey(const CWardenKey& key);
uint32_t DBCacheHashKey(const CWardenKey& key);
void GetCacheDirectory(char* path);

inline uint32_t DBCacheHashKey(int32_t key) {
    return key;
}

inline uint32_t DBCacheHashKey(uint64_t key) {
    return static_cast<uint32_t>(key);
}

template <class T, class TKey, class THashKey>
DBCache<T, TKey, THashKey>::DBCache(uint32_t signature, const char* fileName, uint32_t queryOpcode, uint32_t multipleQueryOpcode, bool sendRequester, bool enabled, uint32_t queriesPerMinute) : m_signature(signature), m_fileName(fileName), m_version(0), m_queryOpcode(queryOpcode), m_multipleQueryOpcode(multipleQueryOpcode), m_sendRequester(sendRequester), m_enabled(enabled), m_created(false), m_maxQueriesPerPump(30000 * queriesPerMinute / 60000), m_queriesSent(0), m_nextQueryTime(0) {
}

template <class T, class TKey, class THashKey>
DBCache<T, TKey, THashKey>::~DBCache() {
    this->m_entries.InternalClear(0);
    this->m_reverse.InternalClear(0);
}

template <class T, class TKey, class THashKey>
DBCache<T, TKey, THashKey>::DBCACHEHASH::~DBCACHEHASH() {
    this->m_callbacks.Clear();
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::ItemAdded(T* item) {
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::Load() {
    this->m_created = true;

    if (!this->m_enabled) {
        return;
    }

    char cacheDirectory[260];
    GetCacheDirectory(cacheDirectory);

    char path[260];
    SStrPrintf(path, sizeof(path), "%s/%s", cacheDirectory, this->m_fileName);

    HOSFILE file = OsCreateFile(path, OS_GENERIC_READ, 1, OS_OPEN_EXISTING, OS_FILE_ATTRIBUTE_NORMAL, OS_FILE_TYPE_ANY);

    if (file == HOSFILE_INVALID) {
        return;
    }

    uint8_t localBuffer[0x4000];
    uint8_t* buffer = localBuffer;
    uint32_t bufferSize = sizeof(localBuffer);
    uint32_t bytesRead;

    OsReadFile(file, buffer, 6 * sizeof(uint32_t), &bytesRead);

    if (bytesRead != 6 * sizeof(uint32_t)) {
        OsCloseFile(file);
        return;
    }

    CDataStore header(buffer, 6 * sizeof(uint32_t));

    uint32_t signature;
    header.Get(signature);

    if (signature != this->m_signature) {
        OsCloseFile(file);
        return;
    }

    uint32_t build;
    header.Get(build);

    if (build != GAME_BUILD) {
        OsCloseFile(file);
        return;
    }

    uint32_t locale;
    header.Get(locale);

    if (locale != SFile::s_locale) {
        OsCloseFile(file);
        return;
    }

    uint32_t recordSize;
    header.Get(recordSize);

    if (recordSize != sizeof(T)) {
        OsCloseFile(file);
        return;
    }

    uint32_t cacheVersion;
    header.Get(cacheVersion);

    if (cacheVersion != T::s_cacheVersion) {
        OsCloseFile(file);
        return;
    }

    uint32_t version;
    header.Get(version);
    this->m_version = version;

    bool corrupt = false;
    OsReadFile(file, buffer, sizeof(TKey) + sizeof(uint32_t), &bytesRead);

    if (bytesRead == sizeof(TKey) + sizeof(uint32_t)) {
        while (true) {
            CDataStore entryHeader(buffer, sizeof(TKey) + sizeof(uint32_t));

            TKey key;
            DBCacheReadKey(entryHeader, key);

            uint32_t size;
            entryHeader.Get(size);

            if (DBCacheIsNullKey(key)) {
                break;
            }

            // A record of the game is small: a larger size is a damaged file, not a reason to reserve that much.
            static constexpr uint32_t MAX_CACHED_RECORD_BYTES = 0x100000;

            if (size > MAX_CACHED_RECORD_BYTES) {
                corrupt = true;
                break;
            }

            if (size > bufferSize) {
                if (bufferSize > sizeof(localBuffer)) {
                    SMemFree(buffer, __FILE__, __LINE__, 0);
                }

                bufferSize = size;
                buffer = static_cast<uint8_t*>(SMemAlloc(size, __FILE__, __LINE__, 0));
            }

            OsReadFile(file, buffer, size, &bytesRead);

            if (bytesRead != size) {
                corrupt = true;
                break;
            }

            CDataStore data(buffer, size);

            DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

            if (!hash) {
                hash = this->m_entries.New(DBCacheHashKey(key), key, 0, 0);
            }

            hash->m_record.Unpack(&data);
            hash->m_loaded = true;
            hash->m_id = key;
            this->ItemAdded(&hash->m_record);

            OsReadFile(file, buffer, sizeof(TKey) + sizeof(uint32_t), &bytesRead);

            if (bytesRead != sizeof(TKey) + sizeof(uint32_t)) {
                corrupt = true;
                break;
            }
        }
    } else {
        corrupt = true;
    }

    if (bufferSize > sizeof(localBuffer)) {
        SMemFree(buffer, __FILE__, __LINE__, 0);
    }

    OsCloseFile(file);

    if (corrupt) {
        this->Clear();
    }
}

template <class T, class TKey, class THashKey>
T* DBCache<T, TKey, THashKey>::GetRecord(TKey key, const WOWGUID& guid, void (*callback)(int32_t id, const WOWGUID& guid, void* param, bool success), void* param, bool unique) {
    STORM_ASSERT(this->m_created);

    if (DBCacheIsNullKey(key)) {
        return nullptr;
    }

    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (!hash) {
        if (callback) {
            hash = this->m_entries.New(DBCacheHashKey(key), key, 0, 0);
            hash->m_id = key;

            DBCACHECALLBACK* node = hash->m_callbacks.NewNode(TSLIST_LINK_BEFORE, 0, 0);
            node->m_callback = callback;
            node->m_guid = guid;
            node->m_param = param;

            if (this->m_maxQueriesPerPump && this->m_queriesSent >= this->m_maxQueriesPerPump) {
                this->m_pending.LinkToTail(hash);
            } else {
                this->SendSingleQuery(hash);
            }
        }

        return nullptr;
    }

    if (hash->m_loaded) {
        return &hash->m_record;
    }

    if (callback) {
        if (unique) {
            for (DBCACHECALLBACK* node = hash->m_callbacks.Head(); node; node = hash->m_callbacks.Next(node)) {
                if (node->m_callback == callback && node->m_param == param) {
                    return nullptr;
                }
            }
        }

        DBCACHECALLBACK* node = hash->m_callbacks.NewNode(TSLIST_LINK_BEFORE, 0, 0);
        node->m_callback = callback;
        node->m_guid = guid;
        node->m_param = param;
    }

    return nullptr;
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::CancelCallback(TKey key, void (*callback)(int32_t id, const WOWGUID& guid, void* param, bool success), void* param) {
    STORM_ASSERT(this->m_created);

    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (!hash) {
        return;
    }

    if (hash->m_cbInUse) {
        ConsolePrintf("DBCache::CancelCallback ignored for id %016I64X.", static_cast<int64_t>(key));
        return;
    }

    DBCACHECALLBACK* node = hash->m_callbacks.Head();

    while (node) {
        DBCACHECALLBACK* next = hash->m_callbacks.Next(node);

        if (node->m_callback == callback && node->m_param == param) {
            hash->m_callbacks.DeleteNode(node);
        }

        node = next;
    }
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::SendSingleQuery(DBCACHEHASH* hash) {
    STORM_ASSERT(this->m_created);

    CDataStore msg;
    msg.Put(this->m_queryOpcode);
    DBCacheWriteKey(msg, hash->m_id);

    if (this->m_sendRequester) {
        DBCACHECALLBACK* node = hash->m_callbacks.Head();
        msg.Put(node ? node->m_guid.m_guid : 0);
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
    this->m_queriesSent++;
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::Clear() {
    this->m_entries.InternalClear(0);
    this->m_reverse.InternalClear(0);
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::ClearPending() {
    STORM_ASSERT(this->m_created);

    DBCACHEHASH* obj = this->m_entries.m_fulllist.Head();

    while (obj) {
        STORM_ASSERT(!obj->m_cbInUse);

        if (obj->m_loaded) {
            obj = this->m_entries.Next(obj);
        } else {
            DBCACHEHASH* next = this->m_entries.Next(obj);
            this->m_entries.Delete(obj);
            obj = next;
        }
    }
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::Save() {
    if (!this->m_enabled || !this->m_created) {
        return;
    }

    char cacheDirectory[260];
    GetCacheDirectory(cacheDirectory);

    char path[260];
    SStrPrintf(path, sizeof(path), "%s/%s", cacheDirectory, this->m_fileName);

    HOSFILE file = OsCreateFile(path, OS_GENERIC_WRITE, 1, OS_CREATE_ALWAYS, OS_FILE_ATTRIBUTE_NORMAL, OS_FILE_TYPE_ANY);

    if (file == HOSFILE_INVALID) {
        DebugLog("OsCreateFile failed for cache file: %s\n", path);
        return;
    }

    void* data;
    uint32_t bytesWritten;

    CDataStore store;
    store.Put(this->m_signature);
    store.Put(static_cast<uint32_t>(GAME_BUILD));
    store.Put(SFile::s_locale);
    store.Put(static_cast<uint32_t>(sizeof(T)));
    store.Put(T::s_cacheVersion);
    store.Put(this->m_version);
    store.Finalize();
    store.GetDataInSitu(data, store.Size());
    OsWriteFile(file, data, store.Size(), &bytesWritten);
    STORM_ASSERT(bytesWritten == store.Size());

    CDataStore r;

    for (DBCACHEHASH* hash = this->m_entries.m_fulllist.Head(); hash; hash = this->m_entries.Next(hash)) {
        if (!hash->m_loaded || hash->m_noSave) {
            continue;
        }

        r.Reset();
        DBCacheWriteKey(r, hash->m_id);
        uint32_t sizePos = r.Size();
        r.Put(static_cast<uint32_t>(0));
        hash->m_record.Pack(&r);
        r.Set(sizePos, static_cast<uint32_t>(r.Size() - sizeof(TKey) - sizeof(uint32_t)));
        r.Finalize();
        r.GetDataInSitu(data, r.Size());
        OsWriteFile(file, data, r.Size(), &bytesWritten);
        STORM_ASSERT(bytesWritten == r.Size());
    }

    TKey endMarkerKey = TKey();
    uint32_t endMarker = 0;
    OsWriteFile(file, &endMarkerKey, sizeof(endMarkerKey), &bytesWritten);
    STORM_ASSERT(bytesWritten == sizeof(endMarkerKey));
    OsWriteFile(file, &endMarker, sizeof(endMarker), &bytesWritten);
    STORM_ASSERT(bytesWritten == sizeof(endMarker));
    OsCloseFile(file);
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::Destroy() {
    this->Save();
    this->ClearPending();
    this->m_entries.Clear();
    this->m_reverse.Clear();
    this->m_created = false;
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::VerifyAndUpdateVersion(uint32_t version) {
    STORM_ASSERT(this->m_created);

    if (!this->m_enabled || this->m_version == version) {
        return;
    }

    this->ClearPending();
    this->m_entries.InternalClear(0);
    this->m_reverse.InternalClear(0);
    this->m_version = version;
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::AddItems(CDataStore* msg, bool single) {
    STORM_ASSERT(this->m_created);

    uint8_t count;

    if (single) {
        count = 1;
    } else {
        msg->Get(count);

        if (!count) {
            return;
        }
    }

    do {
        bool denied = false;
        uint32_t id;
        msg->Get(id);

        if (static_cast<int32_t>(id) < 0) {
            id &= 0x7FFFFFFF;
            denied = true;
        }

        TKey key = id;

        DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

        if (denied) {
            if (hash) {
                hash->m_cbInUse = true;

                for (DBCACHECALLBACK* node = hash->m_callbacks.Head(); node;) {
                    DBCACHECALLBACK* next = hash->m_callbacks.Next(node);
                    node->m_callback(key, node->m_guid, node->m_param, false);
                    node = next;
                }

                hash->m_cbInUse = false;

                // A record that is loaded is in use by what asked for it: the refusal of a record ends the wait for
                // one that is not there, it does not take away one that is.
                if (!hash->m_loaded) {
                    this->m_entries.Delete(hash);
                }
            }
        } else {
            if (!hash) {
                hash = this->m_entries.New(DBCacheHashKey(key), key, 0, 0);
            }

            hash->m_cbInUse = true;
            hash->m_record.Unpack(msg);
            hash->m_loaded = true;
            hash->m_id = key;

            for (DBCACHECALLBACK* node = hash->m_callbacks.Head(); node;) {
                DBCACHECALLBACK* next = hash->m_callbacks.Next(node);
                node->m_callback(key, node->m_guid, node->m_param, true);
                node = next;
            }

            hash->m_callbacks.Clear();
            bool invalidate = hash->m_invalidatePending;
            hash->m_cbInUse = false;

            if (invalidate) {
                this->Invalidate(key);
            }
        }
    } while (--count);
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::AddItem(T* item, TKey key) {
    STORM_ASSERT(this->m_created);

    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (!hash) {
        hash = this->m_entries.New(DBCacheHashKey(key), key, 0, 0);
    }

    hash->m_cbInUse = true;
    hash->m_record = *item;
    hash->m_loaded = true;
    hash->m_id = key;

    for (DBCACHECALLBACK* node = hash->m_callbacks.Head(); node;) {
        DBCACHECALLBACK* next = hash->m_callbacks.Next(node);
        node->m_callback(static_cast<int32_t>(DBCacheHashKey(key)), node->m_guid, node->m_param, true);
        node = next;
    }

    hash->m_callbacks.Clear();
    bool invalidate = hash->m_invalidatePending;
    hash->m_cbInUse = false;

    if (invalidate) {
        this->Invalidate(key);
    }
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::DenyItem(TKey key) {
    STORM_ASSERT(this->m_created);

    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (!hash) {
        return;
    }

    hash->m_cbInUse = true;

    for (DBCACHECALLBACK* node = hash->m_callbacks.Head(); node;) {
        DBCACHECALLBACK* next = hash->m_callbacks.Next(node);
        node->m_callback(static_cast<int32_t>(DBCacheHashKey(key)), node->m_guid, node->m_param, false);
        node = next;
    }

    hash->m_cbInUse = false;
    this->m_entries.Delete(hash);
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::Invalidate(TKey key) {
    STORM_ASSERT(this->m_created);

    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (!hash) {
        return;
    }

    if (!hash->m_loaded) {
        this->DenyItem(key);
    } else if (hash->m_cbInUse) {
        hash->m_invalidatePending = true;
    } else {
        this->m_entries.Delete(hash);
    }
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::InvalidateIntKey(int32_t key) {
    if constexpr (std::is_same<TKey, CWardenKey>::value) {
        this->Invalidate(TKey());
    } else {
        this->Invalidate(static_cast<TKey>(key));
    }
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::RetryItem(TKey key) {
    STORM_ASSERT(this->m_created);

    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (hash) {
        this->m_pending.LinkToTail(hash);
    }
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::SetTemporary(TKey key) {
    STORM_ASSERT(this->m_created);

    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (hash) {
        hash->m_noSave = true;
    }
}

template <class T, class TKey, class THashKey>
bool DBCache<T, TKey, THashKey>::QueryLimitReached() {
    return this->m_maxQueriesPerPump && this->m_queriesSent >= this->m_maxQueriesPerPump;
}

template <class T, class TKey, class THashKey>
void DBCache<T, TKey, THashKey>::Idle() {
    if (!this->m_maxQueriesPerPump || !this->m_created) {
        return;
    }

    if (this->m_nextQueryTime && static_cast<int32_t>(OsGetAsyncTimeMs() - this->m_nextQueryTime) < 0) {
        return;
    }

    this->m_queriesSent = 0;
    this->m_nextQueryTime = OsGetAsyncTimeMs() + 30000;

    DBCACHEHASH* next;

    for (DBCACHEHASH* hash = this->m_pending.Head(); !this->m_pending.IsEnd(hash); hash = next) {
        next = this->m_pending.RawNext(hash);
        this->m_pending.UnlinkNode(hash);
        this->SendSingleQuery(hash);

        if (this->QueryLimitReached()) {
            break;
        }
    }
}

#endif
