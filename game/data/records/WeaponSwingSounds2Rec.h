#ifndef WOW_SOURCE_DB_REC_WEAPONSWINGSOUNDS2REC_H
#define WOW_SOURCE_DB_REC_WEAPONSWINGSOUNDS2REC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;
enum WEAPONSWING_SOUNDTYPES : int32_t;
enum WEAPONSWINGTYPES : int32_t;

class WeaponSwingSounds2Rec {
    public:
    int32_t m_ID;
    WEAPONSWING_SOUNDTYPES m_SwingType;
    WEAPONSWINGTYPES m_Crit;
    int32_t m_SoundID;

    WeaponSwingSounds2Rec();
    ~WeaponSwingSounds2Rec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 4;
    }

    static int32_t GetRowSize() {
        return 16;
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
