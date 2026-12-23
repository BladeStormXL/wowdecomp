#include "game/data/records/VehicleUIIndSeatRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

VehicleUIIndSeatRec::VehicleUIIndSeatRec() = default;

VehicleUIIndSeatRec::~VehicleUIIndSeatRec() = default;

const char* VehicleUIIndSeatRec::GetFilename() {
    return "DBFilesClient\\VehicleUIIndSeat.dbc";
}

bool VehicleUIIndSeatRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_vehicleUiindicatorID)
        | !SFileReadTyped(file, &this->m_virtualSeatIndex)
        | !SFileReadTyped(file, &this->m_xpos)
        | !SFileReadTyped(file, &this->m_ypos)) {
        return false;
    }

    return true;
}
