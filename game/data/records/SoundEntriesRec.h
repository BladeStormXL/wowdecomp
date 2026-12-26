#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Files of a SoundEntries.dbc record.
constexpr int32_t NUM_SOUND_ENTRY_FILES = 10;

// SoundEntries.dbc flags tested by the client (copied into SOUNDKITDEF).
enum SOUND_ENTRY_FLAGS : uint32_t {
    SOUND_ENTRY_FLAG_NONE          = 0x00000000,
    // Playback is limited by the active suppressor list; SE2_SUPPRESSOR_MODE can force it on or off.
    SOUND_ENTRY_FLAG_SUPPRESSIBLE  = 0x00000020,
    SOUND_ENTRY_FLAG_LOOPING       = 0x00000200,
    // Pitch is randomized in [0.85, 1.15].
    SOUND_ENTRY_FLAG_RANDOM_PITCH  = 0x00000400,
    // Volume is offset randomly by up to 0.15.
    SOUND_ENTRY_FLAG_RANDOM_VOLUME = 0x00000800,
};

// SoundEntries.dbc record IDs the client plays directly, named from their m_name.
enum SOUND_ENTRY_ID : int32_t {
    SOUND_ENTRY_ID_DEATHBIND = 1141, // "Deathbind Sound"
    SOUND_ENTRY_ID_CLAP = 6576, // "ClapSounds"
    SOUND_ENTRY_ID_PVP_ENTER_QUEUE = 8462, // "PVPENTERQUEUE"
    SOUND_ENTRY_ID_DRUID_MORPH_IMPACT_BASE = 10063, // "DruidMorph_Impact_Base"
    SOUND_ENTRY_ID_AGGRO_ENTER_WARNING_STATE = 15262, // "Aggro_Enter_Warning_State"
    SOUND_ENTRY_ID_AGGRO_PULLED_AGGRO = 15263, // "Aggro_Pulled_Aggro"
    SOUND_ENTRY_ID_LFG_DUNGEON_READY = 17318, // "LFG_DungeonReady"
    SOUND_ENTRY_ID_LFG_DENIED = 17341, // "LFG_Denied"
};

class SoundEntriesRec {
    public:
    int32_t m_ID;
    int32_t m_soundType;
    const char* m_name;
    const char* m_file [NUM_SOUND_ENTRY_FILES];
    int32_t m_Freq [NUM_SOUND_ENTRY_FILES];
    const char* m_DirectoryBase;
    float m_volumeFloat;
    int32_t m_flags; // SOUND_ENTRY_FLAGS
    float m_minDistance;
    float m_distanceCutoff;
    int32_t m_EAXDef;
    int32_t m_soundEntriesAdvancedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundEntries.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundEntriesRec::m_ID),
            &SoundEntriesRec::m_soundType,
            &SoundEntriesRec::m_name,
            &SoundEntriesRec::m_file,
            &SoundEntriesRec::m_Freq,
            &SoundEntriesRec::m_DirectoryBase,
            &SoundEntriesRec::m_volumeFloat,
            &SoundEntriesRec::m_flags,
            &SoundEntriesRec::m_minDistance,
            &SoundEntriesRec::m_distanceCutoff,
            &SoundEntriesRec::m_EAXDef,
            &SoundEntriesRec::m_soundEntriesAdvancedID);
    }
};
