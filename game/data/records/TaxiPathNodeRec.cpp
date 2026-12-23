#include "game/data/records/TaxiPathNodeRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

TaxiPathNodeRec::TaxiPathNodeRec() = default;

TaxiPathNodeRec::~TaxiPathNodeRec() = default;

const char* TaxiPathNodeRec::GetFilename() {
    return "DBFilesClient\\TaxiPathNode.dbc";
}

bool TaxiPathNodeRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_PathID)
        | !SFileReadTyped(file, &this->m_NodeIndex)
        | !SFileReadTyped(file, &this->m_ContinentID)
        | !SFileReadTyped(file, &this->m_loc[0])
        | !SFileReadTyped(file, &this->m_loc[1])
        | !SFileReadTyped(file, &this->m_loc[2])
        | !SFileReadTyped(file, &this->m_flags)
        | !SFileReadTyped(file, &this->m_delay)
        | !SFileReadTyped(file, &this->m_arrivalEventID)
        | !SFileReadTyped(file, &this->m_departureEventID)) {
        return false;
    }

    return true;
}
