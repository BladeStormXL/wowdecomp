#include "game/data/records/SoundAmbienceRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SoundAmbienceRec::SoundAmbienceRec() = default;

SoundAmbienceRec::~SoundAmbienceRec() = default;

const char* SoundAmbienceRec::GetFilename() {
    return "DBFilesClient\\SoundAmbience.dbc";
}

bool SoundAmbienceRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_ambienceID)) {
        return false;
    }

    return true;
}
