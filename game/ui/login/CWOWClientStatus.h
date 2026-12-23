#ifndef WOW_SOURCE_GLUE_CWOWCLIENTSTATUS_H
#define WOW_SOURCE_GLUE_CWOWCLIENTSTATUS_H

#include <cstdint>
#include <windows.h>
#include "engine/base/Status.h"
#include "engine/storm/storm.h"

class CWOWClientStatus : public CStatus {
    public:
    /* 0014 */ HSLOG m_log;

    virtual ~CWOWClientStatus();

    CWOWClientStatus(const char* logFileName);
    CWOWClientStatus(const char* logFileName, BOOL append);
};

#endif
