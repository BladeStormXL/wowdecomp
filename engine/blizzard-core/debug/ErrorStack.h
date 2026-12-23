#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_DEBUG_ERRORSTACK_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_DEBUG_ERRORSTACK_H

#include <cstddef>
#include <cstdint>

namespace Blizzard {
namespace Debug {

struct ErrorStackRecord {
    ErrorStackRecord* m_prev;
    int32_t m_level;
    char* m_flattened;
    char* m_str;
    int32_t m_code;
    int32_t m_category;

    bool FindCategory(int32_t category);
    bool FindCategoryCode(int32_t category, int32_t code);
};

extern bool g_ErrorStackEnabled;

ErrorStackRecord* AddErrorToStack(ErrorStackRecord* stack, int32_t errCode, const char* errStr, int32_t category);
const char* ErrorStackAsText(ErrorStackRecord* stack);
void FreeErrorStack(ErrorStackRecord* stack);

}
}

#endif
