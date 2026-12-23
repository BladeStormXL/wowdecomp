#pragma once

#include <cstddef>
#include <cstdint>
#include "game/ui/support/KnowledgeBase.h"

class CAccountMsgBody : public CKBPage {
    public:
    CKBIterator m_iterator;

    ~CAccountMsgBody() override;
    void _SendSuccessEvent() override;
    void _SendFailureEvent() override;
    int32_t LoadBody(int32_t messageId);
};

extern CAccountMsgBody g_accountMsgBody;
