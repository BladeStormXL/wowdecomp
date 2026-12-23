#include <cstdint>
#include <cctype>
#include <cstring>
#include <string>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/files/File.h"
#include "engine/blizzard-core/memory/MemoryStorm.h"
#include "engine/blizzard-core/text/Path.h"
#include "engine/blizzard-core/streaming/Storage.h"
#include "engine/blizzard-core/streaming/Streaming.h"
#include "engine/blizzard-core/text/String.h"
#include "engine/blizzard-core/system/Time.h"
#include "engine/blizzard-core/system/Using.h"

static Blizzard::Using::Use s_useFile("Blizzard::File");

static uint8_t s_clientInitialized = 1;

Blizzard::Time::Timestamp Blizzard::Streaming::s_elapsedSinceStart;

int64_t Blizzard::Streaming::s_statBytesRead;

int64_t Blizzard::Streaming::s_statBytesDownloaded;

int64_t Blizzard::Streaming::s_statBytesLocal;

int32_t Blizzard::Streaming::s_statRetries;

char Blizzard::Streaming::s_statFrameTimes[260];

bool Blizzard::Streaming::s_streamingReady;

bool Blizzard::Streaming::s_isStreamingTrial;

bool Blizzard::Streaming::ScanDirectoryForManifest(const Blizzard::File::ProcessDirParms& parms) {
    System_SFile2::ScanDirCookie* cookie = static_cast<System_SFile2::ScanDirCookie*>(parms.m_cookie);

    char path[512];
    Blizzard::String::Format(path, sizeof(path), "%s%s%s", cookie->m_root, cookie->m_prefix, parms.m_filename);
    char* relative = &path[cookie->m_rootLength];

    if (parms.m_isDir) {
        if (Blizzard::String::EqualI(parms.m_filename, ".svn")) {
            return true;
        }

        Blizzard::String::ForceTrailingSeparator(path, sizeof(path), '\\');

        if (System_SFile2::s_dataPath[0] && Blizzard::String::Equal(&path[cookie->m_rootLength], System_SFile2::s_dataPath)) {
            return true;
        }

        const char* prefix = cookie->m_prefix;
        cookie->m_prefix = &path[cookie->m_rootLength];
        Blizzard::File::ProcessDirFast(path, cookie, Blizzard::Streaming::ScanDirectoryForManifest, false);
        cookie->m_prefix = prefix;

        return true;
    }

    char* extension = const_cast<char*>(Blizzard::String::FindExtensionWithLeadingDot(path));
    char* fullPath = Blizzard::String::Duplicate(path);

    if (*extension) {
        SFILE_TYPE type = SFILE_PLAIN;

        if (Blizzard::String::EqualI(extension, ".bz")) {
            type = SFILE_COMPRESSED;
        } else if (Blizzard::String::EqualI(extension, ".MPQ")) {
            type = SFILE_PAQ;
        }

        if (type) {
            *extension = 0;

            if (System_SFile2::s_fileHash.find(std::string(relative)) == System_SFile2::s_fileHash.end()) {
                System_SFile2::FileHashEntry entry;
                entry.m_path = fullPath;
                entry.m_type = type;
                System_SFile2::s_fileHash.insert(System_SFile2::FileHash::value_type(std::string(relative), entry));

                Blizzard::Memory::Free(fullPath);

                return true;
            }
        }
    }

    if (System_SFile2::s_fileHash.find(std::string(relative)) == System_SFile2::s_fileHash.end()) {
        System_SFile2::FileHashEntry entry;
        entry.m_path = fullPath;
        entry.m_type = SFILE_PLAIN;
        System_SFile2::s_fileHash.insert(System_SFile2::FileHash::value_type(std::string(relative), entry));
    }

    Blizzard::Memory::Free(fullPath);

    return true;
}

bool Blizzard::Streaming::IsStreamingMode() {
    return Blizzard::Streaming::s_streamingReady;
}

bool CheckIfStreamingAndTrial() {
    return Blizzard::Streaming::s_streamingReady && Blizzard::Streaming::s_isStreamingTrial;
}

void StringToLower(char* str) {
    if (!str) {
        return;
    }

    for (; *str; str++) {
        *str = tolower(*str);
    }
}

void Blizzard::Streaming::MakePartFileName(char* name, uint32_t size) {
    if (!IsStreamedFile(name)) {
        return;
    }

    char part[260];
    Blizzard::Storage::BuildVariantFileName(part, sizeof(part), name, "part");
    Blizzard::String::Copy(name, part, size);
}

void Blizzard::Time::GetElapsedSinceStart(bool start) {
    static Blizzard::Time::Timestamp s_startTime = Blizzard::Time::GetTimestamp();

    if (!start) {
        Blizzard::Streaming::s_elapsedSinceStart = Blizzard::Time::GetTimestamp() - s_startTime;
    }
}

Blizzard::Streaming::DownloadProgress::DownloadProgress() {
    this->ResetTime();
}

Blizzard::Streaming::DownloadProgress::~DownloadProgress() {
    this->m_lastTime = 0;
    this->m_callback = nullptr;
    memset(this->m_samples, 0, sizeof(this->m_samples));
}

void Blizzard::Streaming::DownloadProgress::ResetTime() {
    this->m_lastTime = static_cast<uint32_t>(Blizzard::Time::Milliseconds());
}

void ShutdownStreamingIfTrial() {
    if (CheckIfStreamingAndTrial()) {
        GetStreamingManagerSingleton()->Shutdown();
    }
}

void SetClientInitialized(uint8_t initialized) {
    s_clientInitialized = initialized;
}
