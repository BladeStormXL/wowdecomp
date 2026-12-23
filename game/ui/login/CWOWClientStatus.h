#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/base/Status.h"
#include "engine/storm/storm.h"

class CWOWClientStatus : public CStatus {
    public:
    HSLOG m_log;

    ~CWOWClientStatus() override;

    CWOWClientStatus(const char* logFileName);
    CWOWClientStatus(const char* logFileName, BOOL append);
};
