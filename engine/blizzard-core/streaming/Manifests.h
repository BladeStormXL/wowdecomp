#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_STREAMING_MANIFESTS_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_STREAMING_MANIFESTS_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "engine/blizzard-core/system/Types.h"
#include "engine/blizzard-core/text/URL.h"
#include "engine/storm/Types.h"

namespace Blizzard {
namespace Streaming {
namespace Manifests {

class ManifestItem {
    public:
    std::string m_name;

    virtual bool HandleTag(const char* tag, const char* value);
    virtual ~ManifestItem();
};

class TransportItem : public ManifestItem {
    public:
    int32_t m_md5Size;
    int32_t m_splitSize;

    bool HandleTag(const char* tag, const char* value) override;
};

class TimeslotItem : public ManifestItem {
    public:
    static Blizzard::Time::Timestamp ParseTimestamp(const char* time);

    Blizzard::Time::Timestamp m_startTime;
    Blizzard::Time::Timestamp m_endTime;
    int32_t m_usage;

    bool HandleTag(const char* tag, const char* value) override;
};

class ServerPathItem : public ManifestItem {
    public:
    std::string m_path;

    bool HandleTag(const char* tag, const char* value) override;
};

class ParameterItem : public ManifestItem {
    public:
    std::string m_value;

    bool HandleTag(const char* tag, const char* value) override;
    ~ParameterItem() override;

    ParameterItem();
};

class ServerItem : public ManifestItem {
    public:
    struct UsageSlot {
        Blizzard::Time::Timestamp m_time;
        int32_t m_usage;
    };

    std::string m_location;
    std::vector<std::string> m_timeslotIds;
    std::vector<UsageSlot> m_usageSlots;
    int32_t m_uses;
    int32_t m_canDeactivate;
    int32_t m_maxRetry;
    bool m_active;

    bool HandleTag(const char* tag, const char* value) override;
    ~ServerItem() override;

    ServerItem();
    int32_t GetUsage(Blizzard::Time::Timestamp time);
    void InsertTimeslot(TimeslotItem* timeslot);
    void InsertUsageSlot(UsageSlot& slot, Blizzard::Time::Timestamp end);
};

class FileItem : public ManifestItem {
    public:
    std::string m_fileName;
    std::string m_path;
    std::string m_localPath;
    std::string m_transportItem;
    int64_t m_size;
    TransportItem* m_transport;
    int32_t m_flags;
    std::string m_fileVersion;
    std::vector<std::string> m_validServers;

    bool HandleTag(const char* tag, const char* value) override;
    ~FileItem() override;

    FileItem();
    std::string GetRemotePath();
};

}

class ManifestInfo {
    public:
    static ManifestInfo* s_instance;

    static ManifestInfo* Get();
    static bool STORMAPI GetItemTag(char* line, char** value, char** tag, int32_t* length);
    static void DeactivateServer(std::string url, const std::string& name);
    static Manifests::FileItem* GetFileItem(const std::string& name);
    static std::string GetParameter(std::string name);
    static std::string GetRemotePath(const std::string& name);
    static int32_t GetServerItemMaxRetry(std::string url, const std::string& name);
    static Manifests::TransportItem* GetTransportItem(const std::string& name);
    static std::vector<std::string> GetFileList(const char* path);
    static bool Initialize(const char* path);
    static void SetFileItem(std::string name, const Manifests::FileItem& item);
    static void SetParameter(std::string name, int32_t value);
    static void SetParameter(std::string name, std::string value);
    static void SetServerItem(std::string name, const Manifests::ServerItem& item);
    static void SetServerPathItem(std::string name, std::string path);
    static void SetTransportItem(std::string name, const Manifests::TransportItem& item);

    int32_t m_version;
    std::map<std::string, Manifests::ServerItem> m_servers;
    std::map<std::string, Manifests::TimeslotItem> m_timeslots;
    std::map<std::string, Manifests::ServerPathItem> m_serverPaths;
    std::map<std::string, Manifests::ParameterItem> m_parameters;
    std::map<std::string, Manifests::TransportItem> m_transports;
    std::map<std::string, Manifests::FileItem> m_files;
    uint32_t unused_004C;

    ManifestInfo();
    ~ManifestInfo();
    bool FinalizeManifestItems();
    std::string GetRandomServerLocation(const std::vector<std::string>& validServers);
    Manifests::ManifestItem* HandleBaseTag(const char* tag, const char* value);
    bool ReadDirectFile(const char* path);
    bool ReadDirectFileFromBuffer(char* buffer, int32_t size);
    bool ReadIndirectFile(const char* url);
};

class FileManifest {
    public:
    struct MANIFEST_ITEM {
        std::string m_path;
        std::string m_absolutePath;
        std::string m_fileVersion;
        int64_t m_size;
        int32_t m_flags;
    };

    static int32_t GetBGPreloadSleep();
    static std::vector<std::string> GetFileList(const char* path);
    static bool GetIsStreamingTrial();
    static bool ReadDirectFile(const char* path);
    static bool ReadDirectFileFromBuffer(char* buffer, int32_t size);
    static bool ReadIndirectFile(const char* url);
    static void SetDefaultBgPreloadSleep(int32_t sleep);
    static bool SetSpeedTest(int32_t speedTest);
    static bool SplitItem(char* line, MANIFEST_ITEM* item);
    static bool SplitServerItem(char* line, std::string& base, std::string& path);
};

class SourceManifest {
    public:
    struct MANIFEST_ITEM {
        std::string m_name;
        std::string m_path;
    };

    static bool Initialize(const char* path);
    static bool ReadDirectFile(const char* path);
    static bool ReadDirectFileFromBuffer(char* buffer, int32_t size);
    static bool ReadIndirectFile(const char* url);
    static bool SplitItem(char* line, MANIFEST_ITEM* item);
};

struct URL_INFO {
    std::string m_url;
    int64_t m_start;
    int64_t m_end;
    int32_t m_size;

    URL_INFO(std::string url, int64_t start, int64_t end, int32_t size);
};

class TransportHttpCallback : public Blizzard::URL::DownloadCallback {
    public:
    std::string m_cookieName;
    std::string m_cookieValue;
    std::string m_data;
    int64_t m_received;
    int64_t m_rangeStart;
    int64_t m_rangeEnd;
    uint32_t m_timeout;
    void* m_event;
    bool m_stop;
    Blizzard::URL::DownloadCallback::Status m_status;
    bool m_success;

    ~TransportHttpCallback() override;
    int32_t GetTimeout() override;
    Blizzard::URL::DownloadCallback::ByteRange GetByteRange() override;
    bool Stop() override;
    bool ShouldBlock() override;
    Blizzard::URL::DownloadCallback::Cookie GetCookie() override;
    bool ReceivedData(const void* data, int32_t size) override;
    void Completed(Blizzard::URL::DownloadCallback::Status status) override;
    virtual void SetByteRange(int64_t start, int64_t end);
    virtual void SetCookie(const char* name, const char* value);
    virtual void SetTimeOutValue(uint32_t timeout);

    TransportHttpCallback(uint32_t size);
};

class Transport {
    public:
    struct THROTTLE {
        Blizzard::Time::Timestamp m_start;
        int64_t m_bytes;

        void Wait();
    };

    struct TRANSPORT_ITEM {
        std::string m_name;
        int32_t m_md5Size;
        int32_t m_splitSize;
        std::vector<std::string> m_servers;
    };

    static int32_t AdjustRange(int64_t* start, int64_t* end, int32_t md5Size, int64_t fileSize);
    static void GetSplitFileURL(const std::string& url, int64_t start, int64_t end, int32_t skip, int32_t splitSize, int32_t md5Size, int32_t size, std::vector<URL_INFO>* urls);
    static bool MD5_Data(std::string* out, std::string* data, int32_t md5Size, int64_t start, int64_t end);
    static bool Read(Manifests::TransportItem* transport, std::string url, int32_t maxRetry, void* data, int64_t fileSize, int64_t offset, int32_t size);
    static bool ReadDirectFile(const char* path);
    static bool ReadDirectFileFromBuffer(char* buffer, int32_t size);
    static bool ReadFile(Manifests::TransportItem* transport, std::string url, int32_t maxRetry, void* data, int64_t fileSize, int64_t offset, int32_t size);
    static bool ReadHttp(Manifests::TransportItem* transport, std::string url, int32_t maxRetry, void* data, int64_t fileSize, int64_t offset, int32_t size);
    static bool ReadIndirectFile(const char* url);
    static bool SplitItem(char* line, TRANSPORT_ITEM* item);
};

extern const char* s_httpPrefix;
extern const char* s_filePrefix;

bool SplitLine(char* line, char** value, char** tag, int32_t* length);
char* STORMAPI TrimLine(char* line);

}
}

namespace System_Streaming {

class HttpCallback : public Blizzard::URL::DownloadCallback {
    public:
    std::string m_data;
    uint32_t m_received;
    Blizzard::URL::DownloadCallback::Status m_status;
    uint32_t m_timeout;
    void* m_event;

    ~HttpCallback() override;
    int32_t GetTimeout() override;
    bool ShouldBlock() override;
    bool ReceivedData(const void* data, int32_t size) override;
    void Completed(Blizzard::URL::DownloadCallback::Status status) override;
    virtual void SetTimeOutValue(uint32_t timeout);

    HttpCallback();
};

}

#endif
