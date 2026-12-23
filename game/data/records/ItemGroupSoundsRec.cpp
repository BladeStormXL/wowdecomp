#include "game/data/records/ItemGroupSoundsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ItemGroupSoundsRec::ItemGroupSoundsRec() = default;

ItemGroupSoundsRec::~ItemGroupSoundsRec() = default;

const char* ItemGroupSoundsRec::GetFilename() {
    return "DBFilesClient\\ItemGroupSounds.dbc";
}

bool ItemGroupSoundsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_sound)) {
        return false;
    }

    return true;
}
