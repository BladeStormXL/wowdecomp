#ifndef WOW_SOURCE_DB_REC_WORLDCHUNKSOUNDSREC_H
#define WOW_SOURCE_DB_REC_WORLDCHUNKSOUNDSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class WorldChunkSoundsRec {
    public:
    int32_t m_id;
    int32_t m_chunkX;
    int32_t m_chunkY;
    int32_t m_subchunkX;
    int32_t m_subchunkY;
    int32_t m_zoneIntroMusicID;
    int32_t m_zoneMusicID;
    int32_t m_soundAmbienceID;
    int32_t m_soundProviderPreferencesID;
    int32_t m_generatedID;

    WorldChunkSoundsRec();
    ~WorldChunkSoundsRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 9;
    }

    static int32_t GetRowSize() {
        return 36;
    }

    static bool NeedIDAssigned() {
        return true;
    }

    int32_t GetID() const {
        return this->m_generatedID;
    }

    void SetID(int32_t id) {
        this->m_generatedID = id;
    }
};

#endif
