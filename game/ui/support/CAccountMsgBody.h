#pragma once

#include <cstddef>
#include <cstdint>
#include "game/ui/support/KnowledgeBase.h"

class CAccountMsgBody : public CKBPage {
    public:
    CKBIterator m_iterator;

    virtual ~CAccountMsgBody();
    virtual void _SendSuccessEvent();
    virtual void _SendFailureEvent();
    int32_t LoadBody(int32_t messageId);
};

extern CAccountMsgBody g_accountMsgBody;
