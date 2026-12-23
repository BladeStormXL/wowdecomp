#include "game/data/records/EnvironmentalDamageRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

EnvironmentalDamageRec::EnvironmentalDamageRec() {
}

EnvironmentalDamageRec::~EnvironmentalDamageRec() {
}

// VERIFY: ef32af3c auto
// OFFSET: 0x008AEEC0
const char* EnvironmentalDamageRec::GetFilename() {
    return "DBFilesClient\\EnvironmentalDamage.dbc";
}

// VERIFY: d43168b5 manual
// OFFSET: 0x008B2AA0
bool EnvironmentalDamageRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_enumID)
        | !SFileReadTyped(file, &this->m_visualkitID)) {
        return false;
    }

    return true;
}
