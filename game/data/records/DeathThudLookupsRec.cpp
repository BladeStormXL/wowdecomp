#include "game/data/records/DeathThudLookupsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

DeathThudLookupsRec::DeathThudLookupsRec() = default;

DeathThudLookupsRec::~DeathThudLookupsRec() = default;

const char* DeathThudLookupsRec::GetFilename() {
    return "DBFilesClient\\DeathThudLookups.dbc";
}

bool DeathThudLookupsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_SizeClass)
        | !SFileReadTyped(file, &this->m_TerrainTypeSoundID)
        | !SFileReadTyped(file, &this->m_SoundEntryID)
        | !SFileReadTyped(file, &this->m_SoundEntryIDWater)) {
        return false;
    }

    return true;
}
