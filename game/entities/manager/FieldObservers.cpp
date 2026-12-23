#include <cstring>
#include "game/entities/manager/FieldObservers.h"

static uint32_t s_nextSerial;

// Counts every change of every table: a walk only looks its copies up again after one.
static uint32_t s_changes;

CFieldObserverTable::~CFieldObserverTable() {
    this->Clear();
}

void CFieldObserverTable::Add(FieldObserver observer) {
    if (this->m_count == this->m_capacity) {
        uint32_t capacity = this->m_capacity ? this->m_capacity * 2 : 4;
        FieldObserver* entries = new FieldObserver[capacity];

        if (this->m_count) {
            memcpy(entries, this->m_entries, this->m_count * sizeof(FieldObserver));
        }

        delete[] this->m_entries;
        this->m_entries = entries;
        this->m_capacity = capacity;
    }

    uint32_t index = this->First(observer.FirstWord() + 1);
    memmove(&this->m_entries[index + 1], &this->m_entries[index], (this->m_count - index) * sizeof(FieldObserver));
    observer.serial = ++s_nextSerial;
    this->m_entries[index] = observer;
    this->m_count++;
    s_changes++;
}

bool CFieldObserverTable::Remove(uint32_t word, MIRRORHANDLERFUNC func, void* param) {
    for (uint32_t i = this->First(word); i < this->m_count && this->m_entries[i].FirstWord() == word; i++) {
        if (this->m_entries[i].func == func && this->m_entries[i].param == param) {
            this->m_count--;
            memmove(&this->m_entries[i], &this->m_entries[i + 1], (this->m_count - i) * sizeof(FieldObserver));
            s_changes++;
            return true;
        }
    }

    return false;
}

void CFieldObserverTable::Clear() {
    delete[] this->m_entries;
    this->m_entries = nullptr;
    this->m_count = 0;
    this->m_capacity = 0;
    s_changes++;
}

uint32_t CFieldObserverTable::First(uint32_t word) const {
    uint32_t low = 0;
    uint32_t high = this->m_count;

    while (low < high) {
        uint32_t middle = (low + high) / 2;

        if (this->m_entries[middle].FirstWord() < word) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }

    return low;
}

bool CFieldObserverTable::Has(uint32_t word, uint32_t serial) const {
    for (uint32_t i = this->First(word); i < this->m_count && this->m_entries[i].FirstWord() == word; i++) {
        if (this->m_entries[i].serial == serial) {
            return true;
        }
    }

    return false;
}

static void SaveTable(const FieldObserverTarget& target, const CFieldObserverTable* table) {
    if (!table) {
        return;
    }

    for (uint32_t i = 0; i < table->Count(); i++) {
        const FieldObserver& observer = (*table)[i];

        if (observer.FirstWord() >= target.numBlocks) {
            break;
        }

        memcpy(target.saved + observer.savedOffset, target.fields + observer.byteOffset, observer.byteSize);
    }
}

void FieldObserversSave(const FieldObserverTarget& target) {
    for (const CFieldObserverTable* table : target.types) {
        SaveTable(target, table);
    }

    SaveTable(target, *target.object);
}

// The copies a walk calls: a function may change the tables.
struct FieldObserverBatch {
    FieldObserver m_local[32];
    FieldObserver* m_entries = m_local;
    uint32_t m_count = 0;
    uint32_t m_capacity = 32;

    ~FieldObserverBatch() {
        if (this->m_entries != this->m_local) {
            delete[] this->m_entries;
        }
    }

    void Add(const FieldObserver& observer) {
        if (this->m_count == this->m_capacity) {
            FieldObserver* entries = new FieldObserver[this->m_capacity * 2];
            memcpy(entries, this->m_entries, this->m_count * sizeof(FieldObserver));

            if (this->m_entries != this->m_local) {
                delete[] this->m_entries;
            }

            this->m_entries = entries;
            this->m_capacity *= 2;
        }

        this->m_entries[this->m_count++] = observer;
    }
};

// The observers whose first word is after `previous` and not after `word`, and whose range covers `word`: by first word,
// types before the object, then in the order they were added.
static void Collect(const FieldObserverTarget& target, int32_t previous, uint32_t word, FieldObserverBatch& batch) {
    const uint32_t numTables = FieldObserverTarget::MAX_TYPES + 1;
    const CFieldObserverTable* tables[numTables];
    uint32_t next[numTables];

    for (uint32_t i = 0; i < numTables; i++) {
        tables[i] = i < FieldObserverTarget::MAX_TYPES ? target.types[i] : *target.object;
        next[i] = tables[i] ? tables[i]->First(previous + 1) : 0;
    }

    batch.m_count = 0;

    while (true) {
        const FieldObserver* best = nullptr;
        uint32_t bestTable = 0;

        for (uint32_t i = 0; i < numTables; i++) {
            if (!tables[i] || next[i] >= tables[i]->Count()) {
                continue;
            }

            const FieldObserver& observer = (*tables[i])[next[i]];

            if (observer.FirstWord() <= word && (!best || observer.FirstWord() < best->FirstWord())) {
                best = &observer;
                bestTable = i;
            }
        }

        if (!best) {
            return;
        }

        next[bestTable]++;

        if (best->EndWord() > word) {
            batch.Add(*best);
        }
    }
}

static bool IsStillThere(const FieldObserverTarget& target, const FieldObserver& observer) {
    for (const CFieldObserverTable* table : target.types) {
        if (table && table->Has(observer.FirstWord(), observer.serial)) {
            return true;
        }
    }

    return *target.object && (*target.object)->Has(observer.FirstWord(), observer.serial);
}

static void CallObserver(const FieldObserverTarget& target, const FieldObserver& observer, uint32_t changes) {
    if (changes != s_changes && !IsStillThere(target, observer)) {
        return;
    }

    const uint8_t* oldValue = target.saved + observer.savedOffset;

    if ((observer.flags & FIELD_OBSERVER_ALWAYS) || memcmp(target.fields + observer.byteOffset, oldValue, observer.byteSize)) {
        observer.func(target.guid, observer.byteOffset - observer.typeOffset, observer.byteSize, oldValue, observer.param);
    }
}

void FieldObserversCall(const FieldObserverTarget& target, const uint32_t* dirtyMasks, bool everyWord) {
    FieldObserverBatch batch;
    int32_t previous = -1;

    for (uint32_t word = 0; word < target.numBlocks; word++) {
        if (!everyWord && !(dirtyMasks[word >> 5] & (1u << (word & 31)))) {
            continue;
        }

        Collect(target, previous, word, batch);
        previous = static_cast<int32_t>(word);

        uint32_t changes = s_changes;

        for (uint32_t i = batch.m_count; i; i--) {
            if (batch.m_entries[i - 1].flags & FIELD_OBSERVER_HIGH) {
                CallObserver(target, batch.m_entries[i - 1], changes);
            }
        }

        for (uint32_t i = 0; i < batch.m_count; i++) {
            if (!(batch.m_entries[i].flags & FIELD_OBSERVER_HIGH)) {
                CallObserver(target, batch.m_entries[i], changes);
            }
        }
    }
}
