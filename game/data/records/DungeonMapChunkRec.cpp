#include "game/data/records/DungeonMapChunkRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

DungeonMapChunkRec::DungeonMapChunkRec() = default;

DungeonMapChunkRec::~DungeonMapChunkRec() = default;

const char* DungeonMapChunkRec::GetFilename() {
    return "DBFilesClient\\DungeonMapChunk.dbc";
}

bool DungeonMapChunkRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_mapID)
        | !SFileReadTyped(file, &this->m_wmogroupID)
        | !SFileReadTyped(file, &this->m_dungeonMapID)
        | !SFileReadTyped(file, &this->m_minZ)) {
        return false;
    }

    return true;
}
