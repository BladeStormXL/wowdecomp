#include "game/data/records/SheatheSoundLookupsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SheatheSoundLookupsRec::SheatheSoundLookupsRec() = default;

SheatheSoundLookupsRec::~SheatheSoundLookupsRec() = default;

const char* SheatheSoundLookupsRec::GetFilename() {
    return "DBFilesClient\\SheatheSoundLookups.dbc";
}

bool SheatheSoundLookupsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_classID)
        | !SFileReadTyped(file, &this->m_subclassID)
        | !SFileReadTyped(file, &this->m_material)
        | !SFileReadTyped(file, &this->m_checkMaterial)
        | !SFileReadTyped(file, &this->m_sheatheSound)
        | !SFileReadTyped(file, &this->m_unsheatheSound)) {
        return false;
    }

    return true;
}
