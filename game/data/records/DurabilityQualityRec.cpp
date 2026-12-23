#include "game/data/records/DurabilityQualityRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

DurabilityQualityRec::DurabilityQualityRec() = default;

DurabilityQualityRec::~DurabilityQualityRec() = default;

const char* DurabilityQualityRec::GetFilename() {
    return "DBFilesClient\\DurabilityQuality.dbc";
}

bool DurabilityQualityRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
