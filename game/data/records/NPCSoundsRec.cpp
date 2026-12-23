#include "game/data/records/NPCSoundsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

NPCSoundsRec::NPCSoundsRec() = default;

NPCSoundsRec::~NPCSoundsRec() = default;

const char* NPCSoundsRec::GetFilename() {
    return "DBFilesClient\\NPCSounds.dbc";
}

bool NPCSoundsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_SoundID)) {
        return false;
    }

    return true;
}
