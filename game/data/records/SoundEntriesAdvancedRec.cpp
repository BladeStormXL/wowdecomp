#include "game/data/records/SoundEntriesAdvancedRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SoundEntriesAdvancedRec::SoundEntriesAdvancedRec() = default;

SoundEntriesAdvancedRec::~SoundEntriesAdvancedRec() = default;

const char* SoundEntriesAdvancedRec::GetFilename() {
    return "DBFilesClient\\SoundEntriesAdvanced.dbc";
}

bool SoundEntriesAdvancedRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempnameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_soundEntryID)
        | !SFileReadTyped(file, &this->m_innerRadius2d)
        | !SFileReadTyped(file, &this->m_timeA)
        | !SFileReadTyped(file, &this->m_timeB)
        | !SFileReadTyped(file, &this->m_timeC)
        | !SFileReadTyped(file, &this->m_timeD)
        | !SFileReadTyped(file, &this->m_randomOffsetRange)
        | !SFileReadTyped(file, &this->m_usage)
        | !SFileReadTyped(file, &this->m_timeIntervalMin)
        | !SFileReadTyped(file, &this->m_timeIntervalMax)
        | !SFileReadTyped(file, &this->m_volumeSliderCategory)
        | !SFileReadTyped(file, &this->m_duckToSfx)
        | !SFileReadTyped(file, &this->m_duckToMusic)
        | !SFileReadTyped(file, &this->m_duckToAmbience)
        | !SFileReadTyped(file, &this->m_innerRadiusOfInfluence)
        | !SFileReadTyped(file, &this->m_outerRadiusOfInfluence)
        | !SFileReadTyped(file, &this->m_timeToDuck)
        | !SFileReadTyped(file, &this->m_timeToUnduck)
        | !SFileReadTyped(file, &this->m_insideAngle)
        | !SFileReadTyped(file, &this->m_outsideAngle)
        | !SFileReadTyped(file, &this->m_outsideVolume)
        | !SFileReadTyped(file, &this->m_outerRadius2d)
        | !SFileReadTyped(file, &tempnameIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_name = &stringBuffer[tempnameIndices[0]];
    } else {
        this->m_name = "";
    }

    return true;
}
