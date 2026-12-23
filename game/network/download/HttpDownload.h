#ifndef WOW_SOURCE_WOWSVCS_WOWSVCSCLIENT_HTTPDOWNLOAD_H
#define WOW_SOURCE_WOWSVCS_WOWSVCSCLIENT_HTTPDOWNLOAD_H

#include <cstdint>
#include <string>
#include "engine/blizzard-core/text/URL.h"

struct HttpDownloadState {
    volatile bool m_receiving;
    std::string m_targetName;
    std::string m_url;
    bool m_done;
    int64_t m_size;
    uint8_t* m_data;
    int32_t m_capacity;
    int32_t m_received;
};

class DownloadFileCallback : public Blizzard::URL::DownloadCallback {
    public:
    bool m_stop;
    HttpDownloadState* m_state;

    bool WantData() override;
    void GetContentLength(int64_t length) override;
    bool Stop() override;
    bool ShouldBlock() override;
    bool ReceivedData(const void* data, int32_t size) override;
    void Completed(Blizzard::URL::DownloadCallback::Status status) override;

    DownloadFileCallback();
};

class HttpDownload {
    public:
    DownloadFileCallback* m_callback;
    HttpDownloadState* m_state;
    bool m_requested;

    HttpDownload(const char* url, const char* targetName);
    ~HttpDownload();
    bool Cancel();
    bool Done();
    uint8_t* GetBytes();
    int64_t Progress();
    int64_t Size();
    const char* TargetName();
};

#endif
