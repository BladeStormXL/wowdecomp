#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>
#include "engine/formats/tables/IdIndex.h"
#include "engine/formats/tables/StockRows.h"

/** What a table of the 3.3.5 client needs of the client to be read. */
namespace StockFiles {
    /** Reads a file of the game whole. False, with the reason, when the client has no such file. */
    bool Read(const char* name, std::vector<std::byte>& bytes, Formats::ReadReport& fault);
    /** The column of the language of the client in a localised text. */
    uint32_t Language();
    /** Ends the client: the file of a table is absent, damaged or not one of this client. */
    void Refuse(const Formats::ReadReport& fault);
}

/**
 * A table of the 3.3.5 client in memory: the rows of its file, in the order of the file, each found by its number. Two
 * rows of one number: the last one is found. T says its file and its columns (engine/formats/tables/StockRows.h).
 *
 * A row stays where it is from the reading of the table on. The number of a row and of its place are of 32 bits, as the
 * file has them.
 */
template <class T>
class RecordTable {
    public:
    RecordTable() = default;
    RecordTable(const RecordTable&) = delete;
    RecordTable& operator=(const RecordTable&) = delete;

    /** Reads the table, or leaves it as it is when it holds rows. Two tables may be read at the same time. */
    bool Read(Formats::ReadReport& fault);
    /** Read, for a table the client does not go on without. */
    void Load();

    /** How many texts of the rows the file does not have: they are empty. */
    uint32_t GetStrayTexts() const {
        return this->m_read.strayTexts;
    }

    std::span<T> Rows() {
        return this->m_read.rows;
    }

    std::span<const T> Rows() const {
        return this->m_read.rows;
    }

    int32_t GetNumRecords() const {
        return static_cast<int32_t>(this->m_read.rows.size());
    }

    /** The highest number of a row, 0 when all are below; -1 without rows. */
    int32_t GetMaxID() const {
        return this->m_maxID;
    }

    /** The row at a place of the table; null outside of it. */
    T* GetRecordByIndex(int32_t index) {
        return this->Holds(index) ? &this->m_read.rows[static_cast<size_t>(index)] : nullptr;
    }

    const T* GetRecordByIndex(int32_t index) const {
        return this->Holds(index) ? &this->m_read.rows[static_cast<size_t>(index)] : nullptr;
    }

    /** The row of a number; null when there is none. */
    T* GetRecord(int32_t id) {
        const uint32_t row = this->m_index.Find(static_cast<uint32_t>(id));
        return row == Formats::IdIndex::NONE ? nullptr : &this->m_read.rows[row];
    }

    const T* GetRecord(int32_t id) const {
        const uint32_t row = this->m_index.Find(static_cast<uint32_t>(id));
        return row == Formats::IdIndex::NONE ? nullptr : &this->m_read.rows[row];
    }

    bool RecordExists(int32_t id) const {
        return this->GetRecord(id) != nullptr;
    }

    /** The same rows, copied. False, with `copy` left as it is, when there is no such row. */
    bool GetRecordByIndex(int32_t index, T* copy) const {
        return Copy(this->GetRecordByIndex(index), copy);
    }

    bool GetRecord(int32_t id, T* copy) const {
        return Copy(this->GetRecord(id), copy);
    }

    private:
    bool Holds(int32_t index) const {
        return index >= 0 && static_cast<size_t>(index) < this->m_read.rows.size();
    }

    static bool Copy(const T* row, T* copy) {
        if (row) {
            *copy = *row;
        }

        return row != nullptr;
    }

    Formats::StockRows<T> m_read;
    Formats::IdIndex m_index;
    int32_t m_maxID = -1;
};

template <class T>
bool RecordTable<T>::Read(Formats::ReadReport& fault) {
    if (!this->m_read.rows.empty()) {
        return true;
    }

    std::vector<std::byte> bytes;

    if (!StockFiles::Read(T::STOCK_FILE, bytes, fault) || !Formats::ReadStockRows(bytes, StockFiles::Language(), this->m_read, fault)) {
        return false;
    }

    if (this->m_read.rows.empty()) {
        return true;
    }

    std::vector<uint32_t> ids;
    ids.reserve(this->m_read.rows.size());
    this->m_maxID = 0;

    for (const T& row : this->m_read.rows) {
        const int32_t id = Formats::StockIdOf(row);
        ids.push_back(static_cast<uint32_t>(id));
        this->m_maxID = std::max(this->m_maxID, id);
    }

    this->m_index.Build(ids);

    // The index answers with the first row of a number, and the client with the last one.
    for (size_t row = 0; row < ids.size(); row++) {
        this->m_index.Set(ids[row], static_cast<uint32_t>(row));
    }

    return true;
}

template <class T>
void RecordTable<T>::Load() {
    Formats::ReadReport fault;

    if (!this->Read(fault)) {
        StockFiles::Refuse(fault);
    }
}
