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
};

extern CAccountMsgBody g_accountMsgBody;
