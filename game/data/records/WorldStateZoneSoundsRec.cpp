#include "game/data/records/WorldStateZoneSoundsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

WorldStateZoneSoundsRec::WorldStateZoneSoundsRec() = default;

WorldStateZoneSoundsRec::~WorldStateZoneSoundsRec() = default;

const char* WorldStateZoneSoundsRec::GetFilename() {
    return "DBFilesClient\\WorldStateZoneSounds.dbc";
}

bool WorldStateZoneSoundsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_worldStateID)
        | !SFileReadTyped(file, &this->m_worldStateValue)
        | !SFileReadTyped(file, &this->m_areaID)
        | !SFileReadTyped(file, &this->m_wmoareaID)
        | !SFileReadTyped(file, &this->m_zoneIntroMusicID)
        | !SFileReadTyped(file, &this->m_zoneMusicID)
        | !SFileReadTyped(file, &this->m_soundAmbienceID)
        | !SFileReadTyped(file, &this->m_soundProviderPreferencesID)) {
        return false;
    }

    return true;
}
