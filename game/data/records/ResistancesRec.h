#ifndef WOW_SOURCE_DB_REC_RESISTANCESREC_H
#define WOW_SOURCE_DB_REC_RESISTANCESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Resistances.dbc flags tested by the client.
enum RESISTANCE_FLAGS : int32_t {
    RESISTANCE_FLAG_NONE     = 0x00000000,
    RESISTANCE_FLAG_PHYSICAL = 0x00000001,
};

class ResistancesRec {
    public:
    int32_t m_ID;
    RESISTANCE_FLAGS m_flags;
    int32_t m_FizzleSoundID;
    const char* m_name_lang;

    ResistancesRec();
    ~ResistancesRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 20;
    }

    static int32_t GetRowSize() {
        return 80;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
