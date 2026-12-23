#include "game/data/records/ItemVisualsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ItemVisualsRec::ItemVisualsRec() = default;

ItemVisualsRec::~ItemVisualsRec() = default;

const char* ItemVisualsRec::GetFilename() {
    return "DBFilesClient\\ItemVisuals.dbc";
}

bool ItemVisualsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_Slot)) {
        return false;
    }

    return true;
}
