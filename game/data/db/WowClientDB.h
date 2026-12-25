#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include <cstring>
#include <new>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/storm.h"
#include "engine/base/RLECompress.h"

extern int32_t g_clientDbPerformCompress;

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
    const char* m_strings;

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

// T is a generated record class (<Name>Rec.h): GetFilename, GetNumColumns, GetRowSize, NeedIDAssigned, GetID,
// SetID and Read. Names from the 0.9.1 Mac symbols; tables without an ID column use m_generatedID.
// Read checks every column with '|' rather than '||', so all columns are read even after a failure; it relies on
// MSVC evaluating the operands left to right to keep the file order.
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
    virtual void LoadRecords(SFileImpl* f, const char* file, int32_t line) = 0;
    virtual int32_t GetRecordByIndex(int32_t index, void* rec) const = 0;
    virtual void Free() = 0;
    virtual void Reset() = 0;
    virtual void* GetRecordIndex() = 0;
};

template <class T>
class WowClientDB : public WowClientDB_Common<T>, public IDatabase<T> {
    public:
    T* m_records;
    T** m_recordsById;

    ~WowClientDB() override;
    void LoadRecords(SFileImpl* f, const char* file, int32_t line) override;
    int32_t GetRecordByIndex(int32_t index, void* rec) const override;
    void Free() override;
    void Reset() override;
    void* GetRecordIndex() override;
    T* GetRecord(int32_t id) const override;

    WowClientDB();
    T* GetRecordByIndex(int32_t index) const;

    /**
     * Lets GetRecord find rows that are held elsewhere, for the ids the table lacks. The rows stay where they are, and
     * must live as long as the table is read. They are not among the rows that GetNumRecords counts and that
     * GetRecordByIndex gives: those stay the rows of the 3.3.5 file. A table that was not loaded takes none.
     *
     * @return     how many of the rows GetRecord now finds
     */
    int32_t AddRecords(T* const* rows, int32_t count);
};

template <class T>
class WowClientDB_RLE : public WowClientDB_Common<T> {
    public:
    T* m_data;
    T** m_records;
    T** m_papRLErecordsByID;

    ~WowClientDB_RLE() override;
    void LoadRecords(SFileImpl* f, const char* file, int32_t line) override;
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
        DebugLog("%s already loaded! Aborting to prevent memory leak!", T::GetFilename());
        return;
    }

    SFileImpl* f;

    if (!SFile::OpenEx(nullptr, T::GetFilename(), 0x20000, &f)) {
        SErrDisplayAppFatalCustom(0x85100079, "Unable to open %s", T::GetFilename());
    }

    uint32_t signature;

    if (!SFileReadTyped(f, &signature)) {
        SErrDisplayAppFatalCustom(0x85100079, "Unable to read signature from %s", T::GetFilename());
    }

    if (signature != 'CBDW') {
        SErrDisplayAppFatalCustom(0x85100079, "Invalid signature 0x%x from %s", signature, T::GetFilename());
    }

    if (!SFileReadTyped(f, &this->m_nNumRecords)) {
        SErrDisplayAppFatalCustom(0x85100079, "Unable to read record count from %s", T::GetFilename());
    }

    if (!this->m_nNumRecords) {
        SFileCloseFile(f);
        return;
    }

    int32_t numColumns;

    if (!SFileReadTyped(f, &numColumns)) {
        SErrDisplayAppFatalCustom(0x85100079, "Unable to read column count from %s", T::GetFilename());
    }

    if (numColumns != T::GetNumColumns()) {
        SErrDisplayAppFatalCustom(0x85100079, "%s has wrong number of columns (found %i, expected %i)", T::GetFilename(), numColumns, T::GetNumColumns());
    }

    int32_t rowSize;

    if (!SFileReadTyped(f, &rowSize)) {
        SErrDisplayAppFatalCustom(0x85100079, "Unable to read row size from %s", T::GetFilename());
    }

    if (rowSize != T::GetRowSize()) {
        SErrDisplayAppFatalCustom(0x85100079, "%s has wrong row size (found %i, expected %i)", T::GetFilename(), rowSize, T::GetRowSize());
    }

    uint32_t stringSize;

    if (!SFileReadTyped(f, &stringSize)) {
        SErrDisplayAppFatalCustom(0x85100079, "Unable to read string size from %s", T::GetFilename());
    }

    char* strings = static_cast<char*>(SMemAlloc(stringSize, file, line, 0));
    this->m_strings = strings;
    this->m_maxID = 0;
    this->m_minID = 0xFFFFFFF;

    this->LoadRecords(f, file, line);

    if (!SFileReadFile(f, strings, stringSize, nullptr, nullptr, 0)) {
        SErrDisplayAppFatal("%s: Cannot read string table", T::GetFilename());
    }

    SFileCloseFile(f);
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
void WowClientDB<T>::LoadRecords(SFileImpl* f, const char* file, int32_t line) {
    this->m_records = static_cast<T*>(SMemAlloc(sizeof(T) * this->m_nNumRecords, file, line, 0));

    for (int32_t i = 0; i < this->m_nNumRecords; i++) {
        new (&this->m_records[i]) T();
        this->m_records[i].Read(f, this->m_strings);

        if (T::NeedIDAssigned()) {
            this->m_records[i].SetID(i);
        }

        int32_t id = this->m_records[i].GetID();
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
        this->m_recordsById[this->m_records[i].GetID() - this->m_minID] = &this->m_records[i];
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
    for (int32_t i = 0; i < this->m_nNumRecords; i++) {
        this->m_records[i].~T();
    }

    SMemFree(this->m_records, __FILE__, __LINE__, 0);
    this->m_records = nullptr;

    if (this->m_recordsById) {
        delete[] this->m_recordsById;
    }

    this->m_recordsById = nullptr;

    if (this->m_strings) {
        SMemFree(const_cast<char*>(this->m_strings), nullptr, 0, 0);
        this->m_strings = nullptr;
    }
}

template <class T>
void WowClientDB<T>::Reset() {
    this->m_records = nullptr;
    this->m_recordsById = nullptr;
    this->m_strings = nullptr;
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
int32_t WowClientDB<T>::AddRecords(T* const* rows, int32_t count) {
    if (!this->m_loaded || !this->m_recordsById) {
        return 0;
    }

    int32_t minID = this->m_minID;
    int32_t maxID = this->m_maxID;

    for (int32_t i = 0; i < count; i++) {
        minID = rows[i]->GetID() < minID ? rows[i]->GetID() : minID;
        maxID = rows[i]->GetID() > maxID ? rows[i]->GetID() : maxID;
    }

    if (minID != this->m_minID || maxID != this->m_maxID) {
        T** wider = new (__FILE__, __LINE__) T*[maxID - minID + 1];
        memset(wider, 0, sizeof(T*) * (maxID - minID + 1));
        memcpy(&wider[this->m_minID - minID], this->m_recordsById, sizeof(T*) * (this->m_maxID - this->m_minID + 1));
        delete[] this->m_recordsById;
        this->m_recordsById = wider;
        this->m_minID = minID;
        this->m_maxID = maxID;
    }

    int32_t added = 0;

    for (int32_t i = 0; i < count; i++) {
        T*& place = this->m_recordsById[rows[i]->GetID() - this->m_minID];

        if (!place) {
            place = rows[i];
            added++;
        }
    }

    return added;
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
void WowClientDB_RLE<T>::LoadRecords(SFileImpl* f, const char* file, int32_t line) {
    T rec;
    uint32_t compressedSize = 0;

    if (!g_clientDbPerformCompress) {
        this->m_data = static_cast<T*>(SMemAlloc(sizeof(T) * this->m_nNumRecords, file, line, 0));
    }

    for (int32_t i = 0; i < this->m_nNumRecords; i++) {
        if (g_clientDbPerformCompress) {
            rec.Read(f, this->m_strings);
            compressedSize += CompressRow(reinterpret_cast<const uint8_t*>(&rec), sizeof(T), nullptr);

            if (rec.GetID() > this->m_maxID) {
                this->m_maxID = rec.GetID();
            }

            if (rec.GetID() < this->m_minID) {
                this->m_minID = rec.GetID();
            }
        } else {
            this->m_data[i].Read(f, this->m_strings);

            if (this->m_data[i].GetID() > this->m_maxID) {
                this->m_maxID = this->m_data[i].GetID();
            }

            if (this->m_data[i].GetID() < this->m_minID) {
                this->m_minID = this->m_data[i].GetID();
            }
        }
    }

    STORM_ASSERT(this->m_nNumRecords > 0);

    T** index = static_cast<T**>(SMemAlloc(sizeof(T*) * this->m_nNumRecords + sizeof(T*) * (this->m_maxID - this->m_minID) + sizeof(T*), file, line, 0));
    this->m_records = index;
    this->m_papRLErecordsByID = &index[this->m_nNumRecords];
    memset(this->m_papRLErecordsByID, 0, sizeof(T*) * (this->m_maxID - this->m_minID) + sizeof(T*));

    if (g_clientDbPerformCompress) {
        this->m_data = static_cast<T*>(SMemAlloc(compressedSize, file, line, 0));
        SFile::SetFilePointer(f, 20, nullptr, 0);

        uint8_t* dst = reinterpret_cast<uint8_t*>(this->m_data);

        for (int32_t i = 0; i < this->m_nNumRecords; i++) {
            rec.Read(f, this->m_strings);
            this->m_records[i] = reinterpret_cast<T*>(dst);
            this->m_papRLErecordsByID[rec.GetID() - this->m_minID] = reinterpret_cast<T*>(dst);
            dst += CompressRow(reinterpret_cast<const uint8_t*>(&rec), sizeof(T), dst);
        }
    } else {
        for (int32_t i = 0; i < this->m_nNumRecords; i++) {
            this->m_records[i] = &this->m_data[i];
            this->m_papRLErecordsByID[this->m_data[i].GetID() - this->m_minID] = &this->m_data[i];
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

    if (this->m_strings) {
        SMemFree(const_cast<char*>(this->m_strings), nullptr, 0, 0);
        this->m_strings = nullptr;
    }
}

template <class T>
void WowClientDB_RLE<T>::Reset() {
    this->m_data = nullptr;
    this->m_records = nullptr;
    this->m_papRLErecordsByID = nullptr;
    this->m_strings = nullptr;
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
