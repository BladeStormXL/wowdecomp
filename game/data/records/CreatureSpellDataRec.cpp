#include "game/data/records/CreatureSpellDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CreatureSpellDataRec::CreatureSpellDataRec() = default;

CreatureSpellDataRec::~CreatureSpellDataRec() = default;

const char* CreatureSpellDataRec::GetFilename() {
    return "DBFilesClient\\CreatureSpellData.dbc";
}

bool CreatureSpellDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_spells)
        | !SFileReadTyped(file, &this->m_availability)) {
        return false;
    }

    return true;
}
