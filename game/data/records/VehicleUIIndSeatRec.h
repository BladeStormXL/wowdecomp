#ifndef WOW_SOURCE_DB_REC_VEHICLEUIINDSEATREC_H
#define WOW_SOURCE_DB_REC_VEHICLEUIINDSEATREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class VehicleUIIndSeatRec {
    public:
    int32_t m_id;
    int32_t m_vehicleUiindicatorID;
    int32_t m_virtualSeatIndex;
    float m_xpos;
    float m_ypos;

    VehicleUIIndSeatRec();
    ~VehicleUIIndSeatRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 5;
    }

    static int32_t GetRowSize() {
        return 20;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
