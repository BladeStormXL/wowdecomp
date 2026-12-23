#include "engine/blizzard-core/text/URL.h"
#include <cstdint>

Blizzard::URL::DownloadCallback::~DownloadCallback() = default;

const char* Blizzard::URL::DownloadCallback::WantIfModifiedSince() {
    return nullptr;
}

bool Blizzard::URL::DownloadCallback::WantData() {
    return true;
}

void Blizzard::URL::DownloadCallback::GetLastModified(const char* lastModified) {
}

void Blizzard::URL::DownloadCallback::GetContentLength(int64_t length) {
}

void Blizzard::URL::DownloadCallback::ConnectedOK() {
}

void Blizzard::URL::DownloadCallback::GetHTTPStatusCode(int32_t code) {
}

int32_t Blizzard::URL::DownloadCallback::GetTimeout() {
    return 60000;
}

Blizzard::URL::DownloadCallback::ByteRange Blizzard::URL::DownloadCallback::GetByteRange() {
    ByteRange range;
    range.m_start = -1;
    range.m_end = -1;
    return range;
}

bool Blizzard::URL::DownloadCallback::Stop() {
    return false;
}

bool Blizzard::URL::DownloadCallback::ShouldBlock() {
    return false;
}

const char* Blizzard::URL::DownloadCallback::GetPostData() {
    return nullptr;
}

const char* Blizzard::URL::DownloadCallback::GetPostContentType() {
    return nullptr;
}

Blizzard::URL::DownloadCallback::Cookie Blizzard::URL::DownloadCallback::GetCookie() {
    Cookie cookie;
    cookie.m_name = nullptr;
    cookie.m_value = nullptr;
    return cookie;
}
