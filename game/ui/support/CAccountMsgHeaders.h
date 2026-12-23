#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/ui/support/KnowledgeBase.h"

class CAccountMsgHeaders : public CKBPage {
    public:
    int32_t m_count;
    CKBIterator m_iterator;
    TSGrowableArray<int32_t> m_opened;

    ~CAccountMsgHeaders() override;
    void _SendSuccessEvent() override;
    void _SendFailureEvent() override;
    int32_t LoadHeaders();
    const char* GetHeaderSubject(int32_t index);
    int32_t GetHeaderPriority(int32_t index);
    int32_t GetMessageId(int32_t index);
    int32_t GetNumUnreadUrgentMsgs();
    int32_t GetIndexHighestPriorityUnreadMsg();
    int32_t GetIndexNextUnreadMsg(int32_t index);
    int32_t SetMsgRead(int32_t index);
};

extern CAccountMsgHeaders g_accountMsgHeaders;

void AccountMsg_RegisterScriptFunctions();
void AccountMsg_UnregisterScriptFunctions();
