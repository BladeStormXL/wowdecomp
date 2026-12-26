#include <cstddef>
#include <cstdint>
#include <cstring>
#include "game/sound/SoundInterface2Emotes.h"
#include "engine/storm/stpl.h"
#include "game/data/dbc/DBClient.h"
#include "game/sound/SoundInterface2.h"
#include "game/sound/SoundInterface2Internal.h"

static TSGrowableArray<TEXTEMOTELOOKUP> s_textEmoteLookups;

static int32_t s_numTextEmotes;

static TSGrowableArray<TEXTEMOTELOOKUP*> s_textEmoteLookupById;

TEXTEMOTELOOKUP::TEXTEMOTELOOKUP() {
    this->m_emotesTextId = 0;
    memset(this->m_soundIds, 0, sizeof(this->m_soundIds));
}

int32_t SI2::GetTextEmoteSoundID(uint32_t emotesTextId, uint32_t race, uint32_t sex) {
    TEXTEMOTELOOKUP* lookup;

    if (emotesTextId < s_textEmoteLookupById.Count() && (lookup = s_textEmoteLookupById[emotesTextId]) != nullptr && race < NUM_RACES + 1 && sex < UNITSEX_NONE) {
        return lookup->m_soundIds[race][sex];
    }

    return 0;
}

int32_t SI2::GetTextEmoteSoundIndex(uint32_t emotesTextId, uint32_t race, uint32_t sex) {
    TEXTEMOTELOOKUP* lookup;
    int32_t soundKitId;

    if (emotesTextId < s_textEmoteLookupById.Count() && (lookup = s_textEmoteLookupById[emotesTextId]) != nullptr && race < NUM_RACES + 1 && sex < UNITSEX_NONE) {
        soundKitId = lookup->m_soundIds[race][sex];
    } else {
        soundKitId = 0;
    }

    SOUNDKITDEF* def = SI2::GetSoundKitDef(soundKitId);

    if (!def || !def->m_numFiles) {
        return -1;
    }

    int32_t index = 0;
    def->SelectFile(SE2_FILE_SELECT_WEIGHTED_CYCLE, &index, -1, 5);
    return index;
}

void SI2::InitEmoteSounds() {
    if (!g_emotesTextDB.GetNumRecords() || !g_emotesTextSoundDB.GetNumRecords()) {
        return;
    }

    s_textEmoteLookupById.SetCount(g_emotesTextDB.GetMaxID() + 1);
    memset(s_textEmoteLookupById.Ptr(), 0, sizeof(TEXTEMOTELOOKUP*) * s_textEmoteLookupById.Count());

    int32_t last = -1;
    int32_t count = 0;

    for (int32_t i = 0; i < g_emotesTextSoundDB.GetNumRecords(); i++) {
        EmotesTextSoundRec* rec = g_emotesTextSoundDB.GetRecordByIndex(i);

        if (last == -1 || last != rec->m_emotesTextID) {
            last = rec->m_emotesTextID;
            count++;
        }
    }

    s_numTextEmotes = count;

    for (int32_t i = 0; i < g_emotesTextSoundDB.GetNumRecords(); i++) {
        EmotesTextSoundRec* rec = g_emotesTextSoundDB.GetRecordByIndex(i);
        uint32_t id = rec->m_emotesTextID;

        if (id >= s_textEmoteLookupById.Count()) {
            continue;
        }

        TEXTEMOTELOOKUP** slot = &s_textEmoteLookupById[id];

        if (!*slot) {
            *slot = s_textEmoteLookups.New();
            (*slot)->m_emotesTextId = rec->m_emotesTextID;
        }

        if (static_cast<uint32_t>(rec->m_raceID) < NUM_RACES + 1 && static_cast<uint32_t>(rec->m_sexID) < 2) {
            (*slot)->m_soundIds[rec->m_raceID][rec->m_sexID] = rec->m_soundID;
        }
    }
}

void SI2::FreeEmoteSounds() {
    s_textEmoteLookups.Clear();
    s_textEmoteLookupById.Clear();
}
