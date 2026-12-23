#ifndef WOW_SOURCE_OBJECTMGRCLIENT_FIELDOBSERVERS_H
#define WOW_SOURCE_OBJECTMGRCLIENT_FIELDOBSERVERS_H

#include <cstdint>
#include "game/entities/objects/WGUID.h"

typedef int32_t (*MIRRORHANDLERFUNC)(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);

enum FIELD_OBSERVER_FLAGS : uint8_t {
    FIELD_OBSERVER_HIGH = 1,   // before the others at the same word, the last one added first
    FIELD_OBSERVER_ALWAYS = 2, // called even when the bytes are the saved ones
};

// A function called when an update packet changes some bytes of an object's fields.
struct FieldObserver {
    MIRRORHANDLERFUNC func;
    void* param;
    uint32_t serial;      // given by the table, never used twice
    uint16_t byteOffset;  // from the start of the object's fields
    uint16_t savedOffset; // of the same bytes in the object's saved fields
    uint16_t byteSize;
    uint16_t typeOffset;  // where the fields of the type it was added for start: the function gets its offset from there
    uint8_t flags;

    uint32_t FirstWord() const { return this->byteOffset >> 2; }
    uint32_t EndWord() const { return (this->byteOffset + this->byteSize + 3u) >> 2; }
};

static_assert(sizeof(FieldObserver) == 32, "FieldObserver grew");

// Observers sorted by their first word, then in the order they were added.
class CFieldObserverTable {
    public:
    CFieldObserverTable() = default;
    ~CFieldObserverTable();
    CFieldObserverTable(const CFieldObserverTable&) = delete;
    CFieldObserverTable& operator=(const CFieldObserverTable&) = delete;

    void Add(FieldObserver observer);
    /** Removes the first one with this function and this parameter at this word. */
    bool Remove(uint32_t word, MIRRORHANDLERFUNC func, void* param);
    void Clear();

    /** Index of the first observer whose first word is not before this one. */
    uint32_t First(uint32_t word) const;
    bool Has(uint32_t word, uint32_t serial) const;
    uint32_t Count() const { return this->m_count; }
    uint32_t Bytes() const { return this->m_capacity * sizeof(FieldObserver); }
    const FieldObserver& operator[](uint32_t index) const { return this->m_entries[index]; }

    private:
    FieldObserver* m_entries = nullptr;
    uint32_t m_count = 0;
    uint32_t m_capacity = 0;
};

// One object, for the time of a walk.
struct FieldObserverTarget {
    static const uint32_t MAX_TYPES = 3; // object, unit, player

    WOWGUID guid;
    const uint8_t* fields;
    uint8_t* saved;
    uint32_t numBlocks;
    const CFieldObserverTable* types[MAX_TYPES]; // from the base type up; null: none
    CFieldObserverTable* const* object;          // where the object keeps its table: a function may free it
};

/** Before the new values are stored: saves the bytes of every observer. */
void FieldObserversSave(const FieldObserverTarget& target);

/**
 * After the new values are stored: calls the observers of the dirty words, or of every word.
 *
 * An observer is considered once, at the first dirty word of its range. A function may add, remove and clear observers,
 * its own included: a removed one is not called any more, an added one is if its first word is still ahead.
 */
void FieldObserversCall(const FieldObserverTarget& target, const uint32_t* dirtyMasks, bool everyWord);

#endif
