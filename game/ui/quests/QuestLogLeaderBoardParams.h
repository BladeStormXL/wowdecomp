#ifndef WOW_SOURCE_UI_QUESTLOGLEADERBOARDPARAMS_H
#define WOW_SOURCE_UI_QUESTLOGLEADERBOARDPARAMS_H

#include <cstddef>
#include <cstdint>
#include <windows.h>

struct WOWGUID;

class QuestLogLeaderBoardParams {
    public:
    QuestLogLeaderBoardParams();

    int32_t m_index;
    int32_t m_requireLogEntry;
    int32_t m_countEmpty;
    BOOL m_showProgress;
    void (*m_questCallback)(int32_t id, const WOWGUID& guid, void* param, bool success);
    void (*m_objectCallback)(int32_t id, const WOWGUID& guid, void* param, bool success);
    void (*m_creatureCallback)(int32_t id, const WOWGUID& guid, void* param, bool success);
    void (*m_itemCallback)(int32_t id, const WOWGUID& guid, void* param, bool success);
    void* m_param;
    char m_text[4096];
    char m_type[64];
    int32_t m_complete;
};

#endif
