#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_URL_URL_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_URL_URL_H

#include <cstdint>

namespace Blizzard {
namespace URL {

class DownloadCallback {
    public:
    enum Status {
        DOWNLOAD_SUCCESS = 0,
        DOWNLOAD_FAILED = 1,
        DOWNLOAD_TIMEOUT = 2,
        DOWNLOAD_NOT_FOUND = 3,
        DOWNLOAD_NOT_MODIFIED = 4,
        DOWNLOAD_ABORTED = 5,
        DOWNLOAD_FORBIDDEN = 6,
        DOWNLOAD_NAME_NOT_RESOLVED = 7,
        DOWNLOAD_CANNOT_CONNECT = 8,
        DOWNLOAD_STOPPED = 9,
        DOWNLOAD_BAD_REQUEST = 10,
        DOWNLOAD_UNKNOWN_ERROR = 11,
    };

    struct ByteRange {
        int64_t m_start;
        int64_t m_end;
    };

    struct Cookie {
        const char* m_name;
        const char* m_value;
    };

    virtual ~DownloadCallback();
    virtual const char* WantIfModifiedSince();
    virtual bool WantData();
    virtual void GetLastModified(const char* lastModified);
    virtual void GetContentLength(int64_t length);
    virtual void ConnectedOK();
    virtual void GetHTTPStatusCode(int32_t code);
    virtual int32_t GetTimeout();
    virtual ByteRange GetByteRange();
    virtual bool Stop();
    virtual bool ShouldBlock();
    virtual const char* GetPostData();
    virtual const char* GetPostContentType();
    virtual Cookie GetCookie();
    virtual bool ReceivedData(const void* data, int32_t size) = 0;
    virtual void Completed(Status status) = 0;
};

class HttpRequest {
    public:
    // m_state; named from the WinINet call made when each value is set
    // (inferred). The status callback only tracks handle creation while
    // CONNECTING.
    enum STATE : int32_t {
        STATE_CONNECTING = 0, // InternetConnectA
        STATE_REQUESTING = 1, // HttpOpenRequestA
        STATE_REQUEST_COMPLETE = 2, // INTERNET_STATUS_REQUEST_COMPLETE
    };

    void* m_session;
    void* m_connect;
    void* m_request;
    void* m_connectEvent;
    void* m_requestEvent;
    void* m_completeEvent;
    void* m_dataEvent;
    int32_t m_state; // STATE
    bool m_done;
    bool m_connected;
    uint32_t m_error;
    DownloadCallback::Status m_status;
    DownloadCallback* m_callback;

    HttpRequest();
    ~HttpRequest();
};

bool DownloadURL(const char* url, DownloadCallback* callback);

}
}

#endif
