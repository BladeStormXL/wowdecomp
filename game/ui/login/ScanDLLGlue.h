#pragma once

#include <cstdint>

struct ScanDLLThreadParams {
    const char* m_dllName;
    volatile long* m_status;
    const char** m_result;
    char* m_hackName;
    uint32_t m_hackNameSize;
    uint8_t* m_okayToLogIn;
    uint8_t* m_shouldBlockPlaying;
};
