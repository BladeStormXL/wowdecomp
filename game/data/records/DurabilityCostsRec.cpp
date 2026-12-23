#include "game/data/records/DurabilityCostsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

DurabilityCostsRec::DurabilityCostsRec() = default;

DurabilityCostsRec::~DurabilityCostsRec() = default;

const char* DurabilityCostsRec::GetFilename() {
    return "DBFilesClient\\DurabilityCosts.dbc";
}

bool DurabilityCostsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_weaponSubClassCost)
        | !SFileReadTyped(file, &this->m_armorSubClassCost)) {
        return false;
    }

    return true;
}
