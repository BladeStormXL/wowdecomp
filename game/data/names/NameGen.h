#ifndef WOW_SOURCE_GAME_NAMEGEN_H
#define WOW_SOURCE_GAME_NAMEGEN_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

struct DictionaryRecord {
    char m_str [4];
    int32_t m_count;
};

class CNameGen {
    public:
    TSFixedArray<const char*> m_names;
    TSGrowableArray<DictionaryRecord> m_dictionary;
    int32_t m_dictionaryCount;

    void ClearDictionary();
    void CreateDictionary();
    void GenerateName(char* buffer, uint32_t size);
    void LoadNames(int32_t raceID, int32_t sexID);
};

#endif
