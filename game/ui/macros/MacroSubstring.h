#pragma once

#include <cstddef>
#include <cstdint>

class MacroSubstring {
    public:
    const char* m_start;
    const char* m_end;

    void SetText(const char* start, const char* end, char delimiter, const char** next);
    bool operator==(const char* str);
    void GetText(char* buffer, uint32_t size);
    int32_t ToNumber();
};
