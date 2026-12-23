#include "game/data/records/SpellRuneCostRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellRuneCostRec::SpellRuneCostRec() = default;

SpellRuneCostRec::~SpellRuneCostRec() = default;

const char* SpellRuneCostRec::GetFilename() {
    return "DBFilesClient\\SpellRuneCost.dbc";
}

bool SpellRuneCostRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_blood)
        | !SFileReadTyped(file, &this->m_unholy)
        | !SFileReadTyped(file, &this->m_frost)
        | !SFileReadTyped(file, &this->m_runicPower)) {
        return false;
    }

    return true;
}
