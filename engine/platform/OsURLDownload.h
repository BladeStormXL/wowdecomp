#ifndef ENGINE_SOURCE_OS_OSURLDOWNLOAD_H
#define ENGINE_SOURCE_OS_OSURLDOWNLOAD_H

#include <cstdint>

namespace HTTPError {
enum ErrorCode {
    NoError = 0,
    Failed = 1,
    Timeout = 2,
    NotFound = 3,
};
}

typedef bool (*OsURLDownloadCallback)(void* param, const char* data, uint32_t size, bool done, HTTPError::ErrorCode error);

class OsUrlDownload {
    public:
    // m_state; named from the WinINet call made when each value is set
    // (inferred). The status callback only tracks handle creation while
    // CONNECTING.
    enum STATE : int32_t {
        STATE_CONNECTING = 0, // InternetConnectA
        STATE_REQUESTING = 1, // HttpOpenRequestA
        STATE_REQUEST_COMPLETE = 2, // INTERNET_STATUS_REQUEST_COMPLETE
    };

    void* m_internet;
    void* m_connect;
    void* m_request;
    void* m_connectEvent;
    void* m_requestEvent;
    void* m_completeEvent;
    void* m_dataEvent;
    int32_t m_state; // STATE
    bool m_done;
    uint32_t m_statusCode;
    uint32_t m_error;
    HTTPError::ErrorCode m_errorCode;
    OsURLDownloadCallback m_callback;
    void* m_param;

    static bool DownloadString(const char* url, OsURLDownloadCallback callback, void* param, int32_t timeout);

    OsUrlDownload();
};

bool OsURLDownload(const char* url, OsURLDownloadCallback callback, void* param);

/**
 * Ends the downloads under way: each callback is told the end soon after, with an error, as when its server does not
 * answer. For the end of the client, which must not leave before these callbacks.
 */
void OsURLDownloadCancelAll();

#endif
