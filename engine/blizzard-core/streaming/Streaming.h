#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_STREAMING_STREAMING_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_STREAMING_STREAMING_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "engine/blizzard-core/util/Digest.h"
#include "engine/blizzard-core/files/Types.h"
#include "engine/blizzard-core/streaming/Manifests.h"
#include "engine/blizzard-core/streaming/Storage.h"
#include "engine/blizzard-core/streaming/StreamingManager.h"
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/system/Time.h"
#include "engine/blizzard-core/text/URL.h"

namespace Blizzard {
namespace Streaming {

struct Completion {
    Blizzard::Lock::Event* m_event;
    int32_t m_result;
    bool m_done;
    bool m_success;
};

#pragma pack(push, 4)
struct StorageBlock {
    int32_t m_state;
    int64_t m_offset;
    int64_t m_storeOffset;
    int64_t m_partOffset;
    int32_t m_size;
};
#pragma pack(pop)

struct StorageEntry {
    std::string m_path;
    std::string m_version;
    bool m_closed;
    bool m_headerWritten;
    bool m_parsed;
    int32_t m_flags;
    int64_t m_size;
    int64_t m_storeSize;
    int32_t m_blockSize;
    std::vector<uint8_t> m_locality;
    std::vector<StorageBlock> m_blocks;
    int64_t m_headerOffset;
    Blizzard::File::StreamRecord* m_file;
    int32_t m_openCount;
    Blizzard::Lock::Mutex m_lock;
    int32_t m_released;
    int32_t m_refCount;
};

#pragma pack(push, 1)
struct StorageHeader {
    char m_path[260];
    char m_version[32];
    int32_t m_flags;
    uint8_t m_closed;
    int64_t m_size;
    int64_t m_storeSize;
    int32_t m_blockSize;
    int32_t m_blockCount;
};

struct StorageBlockRecord {
    int32_t m_state;
    int64_t m_offset;
    int64_t m_storeOffset;
    int32_t m_size;
};
#pragma pack(pop)

#pragma pack(push, 4)
struct PartFileHeader {
    // The only m_magic RebuildHeader writes; ParseFile rebuilds any other.
    static const int32_t MAGIC = 2;

    int32_t m_magic;
    char m_version[32];
    int32_t m_flags;
    int64_t m_size;
    int32_t m_blockSize;
};

struct PartBlockRecord {
    int32_t m_state;
    int64_t m_storeOffset;
    int64_t m_partOffset;
};
#pragma pack(pop)

struct LoadRange {
    int64_t m_offset;
    int32_t m_size;
    int64_t m_blockOffset;
    int32_t m_blockSize;
    int32_t m_state;
};

struct WriteRequest {
    Blizzard::File::Filesystem* m_fs;
    int32_t m_pending;
    Blizzard::File::StreamRecord* m_file;
    StorageEntry* m_entry;
    uint8_t* m_data;
    int64_t m_offset;
    int32_t m_size;
};

// FILE_THREAD_CMD::m_type; named from the Streaming function that queues
// each value (inferred). A cancelled command is reset to NONE.
enum FILE_THREAD_CMD_TYPE : int32_t {
    FILE_THREAD_CMD_NONE = 0,
    FILE_THREAD_CMD_LOAD = 1, // QueueLoad
    FILE_THREAD_CMD_COMPLETION = 2, // QueueCompletion
};

struct FILE_THREAD_CMD {
    Blizzard::File::Filesystem* m_fs;
    int32_t m_type; // FILE_THREAD_CMD_TYPE
    Blizzard::File::StreamRecord* m_file;
    LoadRange* m_range;
    Completion* m_completion;
};

struct DigestState {
    int32_t m_state; // SFILE_LOCAL_*, as stored by CheckFileRange
    int32_t m_priority;
};

struct ProgressSample {
    int64_t m_bytes;
    uint32_t m_time;
};

typedef void (*PROGRESSCALLBACK)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, int32_t);

class DownloadProgress {
    public:
    int64_t m_total;
    int64_t m_downloaded;
    int64_t m_streamed;
    uint32_t m_lastTime;
    ProgressSample m_samples[51];
    uint32_t m_index;
    PROGRESSCALLBACK m_callback;
    bool m_enabled;

    DownloadProgress();
    ~DownloadProgress();
    void FireCallback();
    int32_t GetRate();
    void ResetTime();
    void Sample(uint32_t time);
};

typedef std::map<Blizzard::Util::Digest<16>, DigestState> DigestStateMap;
typedef std::map<std::string, std::string> PathMap;
typedef std::map<std::string, StorageEntry> StorageEntryMap;

extern Blizzard::Time::Timestamp s_elapsedSinceStart;
extern int64_t s_statBytesRead;
extern int64_t s_statBytesDownloaded;
extern int64_t s_statBytesLocal;
extern int32_t s_statRetries;
extern char s_statFrameTimes[260];
extern bool s_streamingReady;
extern bool s_isStreamingTrial;

extern DownloadProgress s_progress;

void AddDownloaded(int32_t size);
void AddStreamed(int32_t size);
bool CancelQueue(int32_t priority);
uint32_t DownloadThread(void* param);
int32_t GetIdleThread();
int32_t GetNextCommand(FILE_THREAD_CMD** command, int32_t thread);
void HashFileName(Blizzard::Util::Digest<16>* digest, const char* name);
bool InitializeStreaming(const char* manifest, const char* storagePath, const char* variant, const char* dataPath, bool required);
bool LoadFile(Blizzard::File::Filesystem* fs, Blizzard::File::StreamRecord* file, LoadRange* range);
bool MakeLocalAsync(Blizzard::File::StreamRecord* file, int64_t offset, int32_t size, int32_t priority, const char* name);
bool MakeLocalBlocking(Blizzard::File::StreamRecord* file, int64_t offset, int32_t size, int32_t priority, const char* name);
bool PopCommand(FILE_THREAD_CMD* command, int32_t queue);
bool QueueLoad(Blizzard::File::StreamRecord* file, int32_t priority, LoadRange* range, Completion* completion);
bool RequestRanges(Blizzard::File::StreamRecord* file, LoadRange* ranges, int32_t count);
bool SelectQueue(FILE_THREAD_CMD* command, int32_t group, int32_t* queue);
void WaitForLoads();
bool QueueCompletion(Completion* completion, int32_t priority);
bool RemoveCompletion(Completion* completion, int32_t priority);
int32_t CheckFileRange(const char* path, int64_t offset, int32_t size, const char* name, int32_t flags);
int32_t GetIsLocalAmount(const char* path, int64_t offset, int32_t size, const char* name);
bool IsStreamedFile(const char* path);
std::string ResolveFilePath(const std::string& path);
bool IsStreamingMode();
void SetZone(int32_t areaId, int32_t subzoneId);
bool ScanDirectoryForManifest(const Blizzard::File::ProcessDirParms& parms);
void MakePartFileName(char* name, uint32_t size);

}
}

namespace Blizzard {
namespace Storage {

extern Blizzard::Lock::Mutex s_storageLock;
extern void* s_storageEvent;

}
}

// StreamingSetState / StreamingManager::m_gameState; named from the function
// that sets each value (inferred).
enum STREAMING_GAME_STATE : int32_t {
    STREAMING_GAME_STATE_NONE = 0, // CGGameUI::Shutdown, constructor
    STREAMING_GAME_STATE_CHARACTER_SELECT = 1, // CGGameUI::LeaveWorld
    STREAMING_GAME_STATE_ENTERING_WORLD = 2, // CGlueMgr::EnterWorld
    STREAMING_GAME_STATE_IN_WORLD = 3, // CGGameUI::InitializeGame
    STREAMING_GAME_STATE_SHUTDOWN = 4, // StreamingManager::Shutdown
};

bool CheckIfStreamingAndTrial();
void StringToLower(char* str);
StreamingManager* GetStreamingManagerSingleton();
void SetClientInitialized(uint8_t initialized);
void ShutdownStreamingIfTrial();
void StopStreaming();
int32_t StreamingGetRace();
bool StreamingIsRaceDataReady(int32_t raceID);
void StreamingSetAreaOfInterest(int32_t chunkY, int32_t chunkX);
void StreamingSetMapId(int32_t mapId);
void StreamingSetRace(int32_t raceID);
void StreamingSetState(int32_t state);
char* GetComponentVersionData(uint32_t* size);

void SetActiveDataSource(bool restore);
void StartDataPreloadThread();
void StreamingSetEnabled(bool enabled);
float StreamingGetLoadFraction(int32_t raceID);

#endif
