#include "game/data/records/SoundSamplePreferencesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SoundSamplePreferencesRec::SoundSamplePreferencesRec() = default;

SoundSamplePreferencesRec::~SoundSamplePreferencesRec() = default;

const char* SoundSamplePreferencesRec::GetFilename() {
    return "DBFilesClient\\SoundSamplePreferences.dbc";
}

bool SoundSamplePreferencesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_field0603592001)
        | !SFileReadTyped(file, &this->m_field0603592002)
        | !SFileReadTyped(file, &this->m_EAX2SampleRoom)
        | !SFileReadTyped(file, &this->m_field0603592004)
        | !SFileReadTyped(file, &this->m_field0603592005)
        | !SFileReadTyped(file, &this->m_field0603592006)
        | !SFileReadTyped(file, &this->m_field0603592007)
        | !SFileReadTyped(file, &this->m_EAX2SampleOcclusionLFRatio)
        | !SFileReadTyped(file, &this->m_EAX2SampleOcclusionRoomRatio)
        | !SFileReadTyped(file, &this->m_field0603592010)
        | !SFileReadTyped(file, &this->m_EAX1EffectLevel)
        | !SFileReadTyped(file, &this->m_field0603592012)
        | !SFileReadTyped(file, &this->m_field0603592013)
        | !SFileReadTyped(file, &this->m_EAX3SampleExclusion)
        | !SFileReadTyped(file, &this->m_field0603592015)
        | !SFileReadTyped(file, &this->m_field0603592016)) {
        return false;
    }

    return true;
}
