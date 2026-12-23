#include "game/data/records/SpellRadiusRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellRadiusRec::SpellRadiusRec() = default;

SpellRadiusRec::~SpellRadiusRec() = default;

const char* SpellRadiusRec::GetFilename() {
    return "DBFilesClient\\SpellRadius.dbc";
}

bool SpellRadiusRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_radius)
        | !SFileReadTyped(file, &this->m_radiusPerLevel)
        | !SFileReadTyped(file, &this->m_radiusMax)) {
        return false;
    }

    return true;
}
