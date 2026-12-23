#include "game/data/records/TaxiPathRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

TaxiPathRec::TaxiPathRec() = default;

TaxiPathRec::~TaxiPathRec() = default;

const char* TaxiPathRec::GetFilename() {
    return "DBFilesClient\\TaxiPath.dbc";
}

bool TaxiPathRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_FromTaxiNode)
        | !SFileReadTyped(file, &this->m_ToTaxiNode)
        | !SFileReadTyped(file, &this->m_Cost)) {
        return false;
    }

    return true;
}
