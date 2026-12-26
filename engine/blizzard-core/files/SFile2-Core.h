#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include "engine/blizzard-core/files/Types.h"
#include "engine/blizzard-core/threads/Lock.h"
#include "engine/blizzard-core/memory/TempBuffer.h"
#include "engine/blizzard-core/threads/ThreadLocalStorage.h"
#include "engine/storm/Types.h"

class IOMopaqUnit;
class SEvent;

// SFile::FileIsLocal result (Blizzard::Streaming::CheckFileRange); names inferred from its body.
enum SFILE_LOCAL_STATUS : int32_t {
    SFILE_LOCAL_UNKNOWN = -1, // No streaming storage entry or range data for the file.
    SFILE_LOCAL_NO = 0, // Some range is not local.
    SFILE_LOCAL_YES = 1,
    SFILE_LOCAL_PARTIAL = 2, // Some range is still being made local (range state 1 or 3).
};

enum SARCHIVE_TYPE : uint32_t {
    SARCHIVE_MPQ = 0,
    SARCHIVE_ZIP = 1,
};

enum SFILE_TYPE : uint32_t {
    SFILE_PLAIN = 0,
    SFILE_COMPRESSED = 1,
    SFILE_PAQ = 2,
    SFILE_OLD_SFILE = 3,
    SFILE_ZIP_FILE = 4,
    SFILE_MEMORY = 5,
};

namespace System_SFile {

class ARCHIVEREC;

}

struct SOVERLAPPED {
    uint32_t Offset;
    SEvent* hEvent;
};

class SArchive {
    public:
    SARCHIVE_TYPE m_type;
    System_SFile::ARCHIVEREC* m_archive;
};

struct SFileLock {
    Blizzard::Lock::Mutex m_mutex;
    uint32_t unused_0018;
    uint8_t unused_001C[16];

    SFileLock();
    ~SFileLock();
};

struct SFileStreamingStatus {
    bool m_enabled;
    bool m_initialized;
    bool m_flag2;
    bool m_flag3;
    uint32_t m_build;
};

class SFileImpl {
    public:
    SFILE_TYPE m_type;
    Blizzard::File::StreamRecord* m_stream;
    SArchive* m_archive;
    char* m_name;
    void* m_actualName;
    uint32_t m_size;
    uint8_t* m_data;
    uint32_t m_position;
    IOMopaqUnit* m_file;
    uint32_t unused_0024;
    uint32_t unused_0028;
    SFileLock* m_lock;

    SFileImpl(SFILE_TYPE type);
    ~SFileImpl();
};

class SFile {
    public:
    static uint32_t s_locale;

    static char m_basePath[260];

    static int32_t STORMAPI CloseArchive(SArchive* archive);
    static void STORMAPI CreateOverlapped(SOVERLAPPED* overlapped);
    static void Destroy();
    static void STORMAPI DestroyOverlapped(SOVERLAPPED* overlapped);
    static void DisableSFileCheckDisk();
    static int32_t STORMAPI EnableDirectAccess(uint32_t access);
    static int32_t STORMAPI FileExists(const char* name);
    static int32_t STORMAPI FileExistsEx(const char* name, uint32_t flags);
    static int32_t STORMAPI FileExistsInArchives(const char* name);
    static bool STORMAPI FileGetIsLocalAmount(const char* name, int64_t& local, int64_t& total);
    static int32_t STORMAPI FileIsLocal(const char* name, int32_t flags); // SFILE_LOCAL_STATUS
    static int32_t STORMAPI FileIsLocal(SFileImpl* file, int32_t flags); // SFILE_LOCAL_STATUS
    static int32_t STORMAPI GetActualFileName(SFileImpl* file, char* buffer, uint32_t size);
    static int32_t STORMAPI GetBasePath(char* buffer, uint32_t bufferchars);
    static const char* GetDataPath();
    static const char* GetErrorDetails();
    static int32_t Initialize();
    static int32_t IsStreamingMode();
    static int32_t STORMAPI InitializeStreaming(const char* mfilPath);
    static int32_t IsTrial();
    static void SetStreamingStatus(bool enabled, bool initialized, bool flag2, bool flag3, uint32_t build);
    static int32_t STORMAPI List(SArchive* archive, int32_t (*callback)(const char* fileName, void* param), void* param);
    static int32_t STORMAPI LoadFile(const char* filename, void** buffer, uint32_t* bytes, uint32_t extraBytes, SOVERLAPPED* overlapped);
    static int32_t STORMAPI MakeFileLocal(const char* name, int32_t priority, bool wait);
    static int32_t STORMAPI MakeFileLocal(SFileImpl* file, int32_t priority, bool wait);
    static int32_t STORMAPI OpenArchive(const char* archivename, int32_t priority, uint32_t flags, SArchive** archive);
    static int32_t STORMAPI OpenEx(SArchive* archive, const char* name, uint32_t flags, SFileImpl** result);
    static int32_t STORMAPI OpenPathAsArchive(SArchive* archive, const char* path, int32_t priority, uint32_t flags, SArchive** result);
    static int32_t STORMAPI ReadFile(SArchive* archive, const char* name, void** data, uint32_t* size, uint32_t extra, uint32_t flags, SOVERLAPPED* overlapped);
    static void RebuildHash();
    static int32_t STORMAPI SetBasePath(const char* path);
    static int32_t STORMAPI SetDataPath(const char* path);
    static int32_t STORMAPI SetDataPathAlternate(const char* path);
    static int32_t STORMAPI SetFilePointer(SFileImpl* file, int32_t distance, int32_t* distanceHigh, uint32_t method);
    static void STORMAPI SetFilePriority(SFileImpl* file, int32_t urgent, int32_t unused);
    static void STORMAPI SetReadFatal(bool fatal);
    static int32_t STORMAPI Unload(void* buffer);

    /**
     * A resolver of names: asked by OpenEx (without an archive), FileExists, FileExistsEx and FileExistsInArchives for
     * the name they are given. It writes another name into `other` (`size` bytes) and answers nonzero for that one to
     * be looked for instead. It is called from any thread and by several at once. A name of the code of the interface
     * is only ever changed into another such name. The bytes of a file are never changed.
     */
    using NAME_RESOLVER = int32_t (*)(const char* name, char* other, uint32_t size);
    enum { NAME_RESOLVER_SIZE = 260 };
    /** Null: none. Returns once no thread is inside the resolver it replaces; never to be called from a resolver. */
    static void SetNameResolver(NAME_RESOLVER resolver);
    /**
     * A provider of files that are in no archive and on no disk: asked by the same four functions after the resolver, with the name
     * the resolver gave, before the disk and the archives. It answers nonzero when the file is its own, after one call of `write`
     * with all of its bytes, or none for an empty file; `write` is null when only its presence is asked. It is called from any thread
     * and by several at once, never for the code of the interface and never for what it, or the resolver, asks itself.
     */
    using FILE_PROVIDER = int32_t (*)(const char* name, void (*write)(void* user, const void* bytes, uint32_t size), void* user);
    /** Null: none. Returns once no thread is inside the provider it replaces; never to be called from a provider or a resolver. */
    static void SetFileProvider(FILE_PROVIDER provider);
    /** The calling thread asks for names as they are, of the disk and the archives only (true), until it says false. Answers what it said before. */
    static bool SetRawNames(bool raw);

    uint8_t unused_0000[1];
};

namespace System_SFile2 {

struct SFileFatalInfo {
    bool m_fatal;

    SFileFatalInfo();
};

struct FileHashEntry {
    std::string m_path;
    SFILE_TYPE m_type;
};

struct FileHashCompare {
    size_t operator()(const std::string& key) const;
    bool operator()(const std::string& key1, const std::string& key2) const;
};

using FileHash = std::map<std::string, FileHashEntry, FileHashCompare>;

using SOUNDCACHECALLBACK = bool (*)(const void* data, uint32_t size, Blizzard::Memory::TempBuffer<uint8_t, 0x400000>* buffer);

struct ScanDirCookie {
    uint32_t unused_0000;
    const char* m_root;
    uint32_t m_rootLength;
    const char* m_prefix;
};

extern char s_dataPath[260];
extern char s_dataPath2[260];
extern bool s_checkDisk;
extern uint32_t s_directAccess;
extern uint32_t s_useOldFindFile;
extern char s_hashedBasePath[260];
extern Blizzard::Lock::Event s_asyncOpenEvent;
extern Blizzard::Lock::Mutex s_soundCacheLock;
extern Blizzard::Lock::Mutex s_asyncOpenLock;
extern System_SFile::ARCHIVEREC* s_soundCacheArchive;
extern bool s_fileHashBuilt;
extern std::deque<std::string> s_asyncOpenQueue;
extern Blizzard::Lock::RMutex s_fileHashLock;
extern FileHash s_fileHash;
extern Blizzard::Thread::LocalObject<SFileFatalInfo> s_fatalInfo;
extern Blizzard::Memory::TempBuffer<uint8_t, 0x400000>* s_soundCacheBuffer;
extern volatile int32_t s_soundCacheStop;
extern volatile int32_t s_soundCacheStopped;
extern SOUNDCACHECALLBACK s_soundCacheCallback;

void BuildFileSystemHash();
bool InitSoundCache(SOUNDCACHECALLBACK callback);
bool ShutdownSoundCache();
uint32_t SoundCacheThread(void* param);
bool VerifyAndCacheFile(const char* name);
bool WriteSoundCacheFile(const char* name, const void* data, uint32_t size);
bool FindFile(const char* name, char* path, uint32_t size, uint32_t flags, SFILE_TYPE* type, System_SFile::ARCHIVEREC** archive);
bool OldFindFile(const char* name, char* path, uint32_t size, uint32_t flags, SFILE_TYPE* type);
bool QueueAsyncOpen(const char* name);
bool ScanDirForFileSystemHash(const char* directory);

}

/** While it lives, a read of this thread that fails says so to its caller, instead of ending the program. It puts back what held before. */
class SFileFailingReads {
    public:
    SFileFailingReads();
    ~SFileFailingReads();
    SFileFailingReads(const SFileFailingReads&) = delete;
    SFileFailingReads& operator=(const SFileFailingReads&) = delete;

    private:
    bool m_before;
};

int32_t STORMAPI SFileCloseFile(SFileImpl* file);
uint32_t STORMAPI SFileGetFileSize(SFileImpl* file, uint32_t* sizeHigh);
int32_t STORMAPI SFileAuthenticateArchiveEx(SArchive* archive, uint32_t* result, const uint8_t* modulus, uint32_t modulusSize, const uint8_t* exponent, uint32_t exponentSize);
int32_t STORMAPI SFileCloseArchive(SArchive* archive);
int32_t STORMAPI SFileLoadFileEx(SArchive* archive, const char* name, void** data, uint32_t* size, uint32_t extra, uint32_t flags, SOVERLAPPED* overlapped);
int32_t STORMAPI SFileOpenArchive(const char* path, int32_t priority, uint32_t flags, SArchive** archive);
int32_t STORMAPI SFileUnloadFile(void* data);
int32_t STORMAPI SFileOpenFile(const char* name, SFileImpl** result);
int32_t STORMAPI SFileReadFile(SFileImpl* file, void* buffer, uint32_t count, uint32_t* bytesRead, SOVERLAPPED* overlapped, uint32_t unused);
