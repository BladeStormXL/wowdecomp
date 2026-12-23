#include "game/data/records/DungeonMapRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

DungeonMapRec::DungeonMapRec() = default;

DungeonMapRec::~DungeonMapRec() = default;

const char* DungeonMapRec::GetFilename() {
    return "DBFilesClient\\DungeonMap.dbc";
}

bool DungeonMapRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_mapID)
        | !SFileReadTyped(file, &this->m_floorIndex)
        | !SFileReadTyped(file, &this->m_boundsX.l)
        | !SFileReadTyped(file, &this->m_boundsX.h)
        | !SFileReadTyped(file, &this->m_boundsY.l)
        | !SFileReadTyped(file, &this->m_boundsY.h)
        | !SFileReadTyped(file, &this->m_parentWorldMapID)) {
        return false;
    }

    return true;
}
