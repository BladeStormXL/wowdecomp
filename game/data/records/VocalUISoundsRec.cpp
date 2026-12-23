#include "game/data/records/VocalUISoundsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

VocalUISoundsRec::VocalUISoundsRec() = default;

VocalUISoundsRec::~VocalUISoundsRec() = default;

const char* VocalUISoundsRec::GetFilename() {
    return "DBFilesClient\\VocalUISounds.dbc";
}

bool VocalUISoundsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_vocalUIEnum)
        | !SFileReadTyped(file, &this->m_raceID)
        | !SFileReadTyped(file, &this->m_NormalSoundID)
        | !SFileReadTyped(file, &this->m_PissedSoundID)) {
        return false;
    }

    return true;
}
