#include "game/data/records/EnvironmentalDamageRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

EnvironmentalDamageRec::EnvironmentalDamageRec() = default;

EnvironmentalDamageRec::~EnvironmentalDamageRec() = default;

const char* EnvironmentalDamageRec::GetFilename() {
    return "DBFilesClient\\EnvironmentalDamage.dbc";
}

bool EnvironmentalDamageRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_enumID)
        | !SFileReadTyped(file, &this->m_visualkitID)) {
        return false;
    }

    return true;
}
