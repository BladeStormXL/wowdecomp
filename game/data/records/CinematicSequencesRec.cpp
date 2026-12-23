#include "game/data/records/CinematicSequencesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CinematicSequencesRec::CinematicSequencesRec() = default;

CinematicSequencesRec::~CinematicSequencesRec() = default;

const char* CinematicSequencesRec::GetFilename() {
    return "DBFilesClient\\CinematicSequences.dbc";
}

bool CinematicSequencesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_soundID)
        | !SFileReadTyped(file, &this->m_camera)) {
        return false;
    }

    return true;
}
