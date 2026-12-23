#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_STREAMING_STREAMINGMANAGER_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_STREAMING_STREAMINGMANAGER_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/threads/Thread.h"

namespace System_SFile {
class ARCHIVEREC;
}

class StreamingFileEntry {
    public:
    std::string m_name;
    std::vector<std::string> m_files;
    uint32_t m_cursor;
    uint32_t m_next;
    uint32_t unused_0034;
    int64_t m_localAmount;
    bool m_complete;
    int32_t m_priority;
    System_SFile::ARCHIVEREC* m_archive;

    StreamingFileEntry();
    ~StreamingFileEntry();
    void AdvanceCursor();
    float GetLocalFraction();
    bool LoadListfile(const char* archiveName, const char* name, const char* extension);
    const std::string& NextFile();
    void ParseListfile(const char* text, const char* extension);
    void ProcessQueue();
};

class StreamingManager {
    public:
    // Runtime manifest states, separate from m_gameState. State 8 has no proved key role.
    enum STATE : int32_t {
        START_CLIENT = 0,
        START_CHARACTER = 1,
        START_RACE_COMMON = 2,
        START_CURRENT_RACE = 3,
        BACKGROUND_CURRENT_ZONE = 4,
        BACKGROUND_CURRENT_RACE = 5,
        BACKGROUND_ALL_RACES = 6,
        BACKGROUND_ALL_ZONES = 7,
        UNKNOWN_8 = 8,
        LOCALE_ARCHIVES = 9,
        REGION_ARCHIVES = 10,
        IDLE = 11,
        SHUTDOWN = 12,
    };

    std::map<std::string, StreamingFileEntry*> m_entries;
    STATE m_state;
    int32_t m_gameState; // STREAMING_GAME_STATE
    bool m_enabled;
    int32_t m_zone;
    int32_t m_subzone;
    int32_t m_mapId;
    int32_t m_race;
    int32_t m_area;
    int32_t m_areaChunk;
    bool m_dirty;
    bool unused_0031;
    uint8_t unused_0034[260];
    StreamingFileEntry* m_current;
    Blizzard::Lock::Event m_event;
    Blizzard::Thread::ThreadRecord* m_thread;

    StreamingManager();
    ~StreamingManager();
    void AdvanceState(uint32_t& index);
    StreamingFileEntry* CreateEntry(int32_t type, const std::string& key);
    float GetBaseFraction();
    float GetLoadFraction(int32_t race);
    int32_t GetNextState();
    bool IsBaseDataReady();
    bool IsRaceDataReady(int32_t race);
    uint32_t Run();
    void SelectEntry(StreamingFileEntry* previous);
    void Shutdown();
};

std::string BuildManifestKey(int32_t type, int32_t race, int32_t zone, uint32_t index);
const char* GetLocaleArchiveName(uint32_t index);
int32_t GetManifestZone(uint32_t index);
const char* GetRegionArchiveName(uint32_t index);
int32_t GetManifestRace(int32_t index);
bool OpenDataArchive(const char* name, System_SFile::ARCHIVEREC** archive);
std::string RaceIdToName(int32_t race);
uint32_t StreamingThreadProc(void* param);

#endif
