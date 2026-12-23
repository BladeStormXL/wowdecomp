#include "game/data/records/ItemVisualEffectsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ItemVisualEffectsRec::ItemVisualEffectsRec() = default;

ItemVisualEffectsRec::~ItemVisualEffectsRec() = default;

const char* ItemVisualEffectsRec::GetFilename() {
    return "DBFilesClient\\ItemVisualEffects.dbc";
}

bool ItemVisualEffectsRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempModelIndices[1];

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &tempModelIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_Model = &stringBuffer[tempModelIndices[0]];
    } else {
        this->m_Model = "";
    }

    return true;
}
