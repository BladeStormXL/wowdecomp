#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include <cstring>
#include <new>
#include <vector>
#include "engine/formats/tables/StockRows.h"
#include "engine/storm/storm.h"
#include "engine/base/RLECompress.h"

extern int32_t g_clientDbPerformCompress;

// Reads the file of a table whole. The client ends with a message when there is no such file.
std::vector<std::byte> ReadStockFile(const char* name);
// Ends the client: the file of a table is damaged or is not one of this client.
void RefuseStockFile(const Formats::ReadReport& fault);
// The column of the language of the client in a localised text.
uint32_t StockLanguage();

// Hierarchy and names confirmed by the 12213 Mac RTTI: WowClientDB<T> : WowClientDB_Common<T>, IDatabase<T> (at +0x18);
// WowClientDB_RLE<T> : WowClientDB_Common<T>; WowClientDB_Common<T> : WowClientDB_Base.
class WowClientDB_Base {
    public:
    BOOL m_loaded;

    protected:
    // Accessed directly by the derived templates (12213 assert "m_nNumRecords > 0").
    int32_t m_nNumRecords;
    int32_t m_maxID;
    int32_t m_minID;

    public:
    std::vector<char> m_texts; // the rows point into it

    virtual ~WowClientDB_Base();
    virtual void Load(const char* file, int32_t line) = 0;
    virtual void Dump(int32_t unknown1) = 0; // DBC dumping (name inferred from the 12213 assertion)

    int32_t GetNumRecords() const {
        return this->m_nNumRecords;
    }

    int32_t GetMaxID() const {
        return this->m_maxID;
    }

    WowClientDB_Base();
};

// T is a record class: its file and its columns (see engine/formats/tables/StockRows.h).
template <class T>
class IDatabase {
    public:
    virtual ~IDatabase();
    virtual T* GetRecord(int32_t id) const = 0;
};

template <class T>
class WowClientDB_Common : public WowClientDB_Base {
    public:
    void Load(const char* file, int32_t line) override;
    void Dump(int32_t unknown1) override;
    virtual void LoadRecords(std::vector<T> rows, const char* file, int32_t line) = 0;
    virtual int32_t GetRecordByIndex(int32_t index, void* rec) const = 0;
    virtual void Free() = 0;
    virtual void Reset() = 0;
    virtual void* GetRecordIndex() = 0;
};

template <class T>
class WowClientDB : public WowClientDB_Common<T>, public IDatabase<T> {
    public:
    std::vector<T> m_rows;
    T* m_records; // the first of m_rows
    T** m_recordsById;

    ~WowClientDB() override;
    void LoadRecords(std::vector<T> rows, const char* file, int32_t line) override;
    int32_t GetRecordByIndex(int32_t index, void* rec) const override;
    void Free() override;
    void Reset() override;
    void* GetRecordIndex() override;
    T* GetRecord(int32_t id) const override;

    WowClientDB();
    T* GetRecordByIndex(int32_t index) const;
};

template <class T>
class WowClientDB_RLE : public WowClientDB_Common<T> {
    public:
    T* m_data;
    T** m_records;
    T** m_papRLErecordsByID;

    ~WowClientDB_RLE() override;
    void LoadRecords(std::vector<T> rows, const char* file, int32_t line) override;
    int32_t GetRecordByIndex(int32_t index, void* rec) const override;
    void Free() override;
    void Reset() override;
    void* GetRecordIndex() override;

    WowClientDB_RLE();
    int32_t GetRecordByIndex(int32_t index, T* rec) const;
    int32_t GetRecord(int32_t id, T* rec) const;
    int32_t RecordExists(int32_t id) const;
};

template <class T>
IDatabase<T>::~IDatabase() = default;

template <class T>
void WowClientDB_Common<T>::Load(const char* file, int32_t line) {
    if (this->m_loaded) {
        DebugLog("%s already loaded! Aborting to prevent memory leak!", T::STOCK_FILE);
        return;
    }

    Formats::StockRows<T> read;
    Formats::ReadReport fault;

    if (!Formats::ReadStockRows(ReadStockFile(T::STOCK_FILE), StockLanguage(), read, fault)) {
        RefuseStockFile(fault);
    }

    if (read.rows.empty()) {
        return;
    }

    this->m_nNumRecords = static_cast<int32_t>(read.rows.size());
    this->m_texts = std::move(read.texts);
    this->m_maxID = 0;
    this->m_minID = 0xFFFFFFF;

    this->LoadRecords(std::move(read.rows), file, line);
    this->m_loaded = 1;
}

template <class T>
void WowClientDB_Common<T>::Dump(int32_t unknown1) {
    STORM_ASSERT(!"The DBClient active update system must be enabled for DBC dumping to work. Try running WowGM.");
}

template <class T>
WowClientDB<T>::WowClientDB() {
    this->m_records = nullptr;
    this->m_recordsById = nullptr;
}

template <class T>
WowClientDB<T>::~WowClientDB() {
    if (this->m_loaded) {
        this->Free();
    }
}

template <class T>
void WowClientDB<T>::LoadRecords(std::vector<T> rows, const char* file, int32_t line) {
    this->m_rows = std::move(rows);
    this->m_records = this->m_rows.data();

    for (int32_t i = 0; i < this->m_nNumRecords; i++) {
        int32_t id = Formats::StockIdOf(this->m_records[i]);
        if (id > this->m_maxID) {
            this->m_maxID = id;
        }

        if (id < this->m_minID) {
            this->m_minID = id;
        }
    }

    this->m_recordsById = new (__FILE__, __LINE__) T*[this->m_maxID - this->m_minID + 1];
    memset(this->m_recordsById, 0, sizeof(T*) * (this->m_maxID - this->m_minID + 1));

    for (int32_t i = 0; i < this->m_nNumRecords; i++) {
        this->m_recordsById[Formats::StockIdOf(this->m_records[i]) - this->m_minID] = &this->m_records[i];
    }
}

template <class T>
int32_t WowClientDB<T>::GetRecordByIndex(int32_t index, void* rec) const {
    if (index < 0 || index >= this->m_nNumRecords) {
        return 0;
    }

    memcpy(rec, &this->m_records[index], sizeof(T));

    return 1;
}

template <class T>
void WowClientDB<T>::Free() {
    this->m_rows.clear();
    this->m_records = nullptr;

    if (this->m_recordsById) {
        delete[] this->m_recordsById;
    }

    this->m_recordsById = nullptr;

    this->m_texts.clear();
}

template <class T>
void WowClientDB<T>::Reset() {
    this->m_records = nullptr;
    this->m_recordsById = nullptr;
    this->m_texts.clear();
    this->m_loaded = 0;
    this->m_nNumRecords = 0;
    this->m_maxID = -1;
    this->m_minID = 0xFFFFFFF;
}

template <class T>
void* WowClientDB<T>::GetRecordIndex() {
    return &this->m_recordsById;
}

template <class T>
T* WowClientDB<T>::GetRecord(int32_t id) const {
    if (id < this->m_minID || id > this->m_maxID) {
        return nullptr;
    }

    return this->m_recordsById[id - this->m_minID];
}

template <class T>
WowClientDB_RLE<T>::WowClientDB_RLE() {
    this->m_data = nullptr;
    this->m_records = nullptr;
    this->m_papRLErecordsByID = nullptr;
}

template <class T>
WowClientDB_RLE<T>::~WowClientDB_RLE() {
    if (this->m_loaded) {
        this->Free();
    }
}

template <class T>
void WowClientDB_RLE<T>::LoadRecords(std::vector<T> rows, const char* file, int32_t line) {
    uint32_t compressedSize = 0;

    for (const T& row : rows) {
        if (g_clientDbPerformCompress) {
            compressedSize += CompressRow(reinterpret_cast<const uint8_t*>(&row), sizeof(T), nullptr);
        }

        const int32_t id = Formats::StockIdOf(row);

        if (id > this->m_maxID) {
            this->m_maxID = id;
        }

        if (id < this->m_minID) {
            this->m_minID = id;
        }
    }

    STORM_ASSERT(this->m_nNumRecords > 0);

    T** index = static_cast<T**>(SMemAlloc(sizeof(T*) * this->m_nNumRecords + sizeof(T*) * (this->m_maxID - this->m_minID) + sizeof(T*), file, line, 0));
    this->m_records = index;
    this->m_papRLErecordsByID = &index[this->m_nNumRecords];
    memset(this->m_papRLErecordsByID, 0, sizeof(T*) * (this->m_maxID - this->m_minID) + sizeof(T*));

    if (g_clientDbPerformCompress) {
        this->m_data = static_cast<T*>(SMemAlloc(compressedSize, file, line, 0));

        uint8_t* dst = reinterpret_cast<uint8_t*>(this->m_data);

        for (int32_t i = 0; i < this->m_nNumRecords; i++) {
            const T& row = rows[i];
            this->m_records[i] = reinterpret_cast<T*>(dst);
            this->m_papRLErecordsByID[Formats::StockIdOf(row) - this->m_minID] = reinterpret_cast<T*>(dst);
            dst += CompressRow(reinterpret_cast<const uint8_t*>(&row), sizeof(T), dst);
        }
    } else {
        this->m_data = static_cast<T*>(SMemAlloc(sizeof(T) * this->m_nNumRecords, file, line, 0));
        memcpy(this->m_data, rows.data(), sizeof(T) * this->m_nNumRecords);

        for (int32_t i = 0; i < this->m_nNumRecords; i++) {
            this->m_records[i] = &this->m_data[i];
            this->m_papRLErecordsByID[Formats::StockIdOf(rows[i]) - this->m_minID] = &this->m_data[i];
        }
    }
}

template <class T>
int32_t WowClientDB_RLE<T>::GetRecordByIndex(int32_t index, void* rec) const {
    return this->GetRecordByIndex(index, static_cast<T*>(rec));
}

template <class T>
void WowClientDB_RLE<T>::Free() {
    if (this->m_records) {
        SMemFree(this->m_records, __FILE__, __LINE__, 0);
        this->m_records = nullptr;
    }

    if (this->m_data) {
        SMemFree(this->m_data, __FILE__, __LINE__, 0);
        this->m_data = nullptr;
    }

    this->m_texts.clear();
}

template <class T>
void WowClientDB_RLE<T>::Reset() {
    this->m_data = nullptr;
    this->m_records = nullptr;
    this->m_papRLErecordsByID = nullptr;
    this->m_texts.clear();
    this->m_loaded = 0;
    this->m_nNumRecords = 0;
    this->m_maxID = -1;
    this->m_minID = 0xFFFFFFF;
}

template <class T>
void* WowClientDB_RLE<T>::GetRecordIndex() {
    return &this->m_papRLErecordsByID;
}

template <class T>
int32_t WowClientDB_RLE<T>::GetRecordByIndex(int32_t index, T* rec) const {
    if (index < 0 || index >= this->m_nNumRecords) {
        return 0;
    }

    if (g_clientDbPerformCompress) {
        DecompressRow(reinterpret_cast<const uint8_t*>(this->m_records[index]), sizeof(T), reinterpret_cast<uint8_t*>(rec));
    } else {
        memcpy(rec, this->m_records[index], sizeof(T));
    }

    return 1;
}

template <class T>
int32_t WowClientDB_RLE<T>::GetRecord(int32_t id, T* rec) const {
    if (id < this->m_minID || id > this->m_maxID) {
        return 0;
    }

    T** slot = &this->m_papRLErecordsByID[id - this->m_minID];

    if (!*slot) {
        return 0;
    }

    if (g_clientDbPerformCompress) {
        DecompressRow(reinterpret_cast<const uint8_t*>(*slot), sizeof(T), reinterpret_cast<uint8_t*>(rec));
    } else {
        memcpy(rec, *slot, sizeof(T));
    }

    return 1;
}

template <class T>
int32_t WowClientDB_RLE<T>::RecordExists(int32_t id) const {
    if (id < this->m_minID || id > this->m_maxID) {
        return 0;
    }

    STORM_ASSERT(this->m_papRLErecordsByID);
    return this->m_papRLErecordsByID[id - this->m_minID] != nullptr;
}

template <class T>
T* WowClientDB<T>::GetRecordByIndex(int32_t index) const {
    if (index < 0 || index >= this->m_nNumRecords) {
        return nullptr;
    }

    return &this->m_records[index];
}
