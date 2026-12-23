#include "engine/services/SysMessage.h"
#include "game/ui/login/CWOWClientStatus.h"

CWOWClientStatus::CWOWClientStatus(const char* logFileName) {
    this->m_log = nullptr;

    if (!SLogCreate(logFileName, 0, &this->m_log)) {
        SysMsgPrintf(SYSMSG_WARNING, "Cannot create WOWClient log file \"%s\"!", logFileName);
    }
}

CWOWClientStatus::CWOWClientStatus(const char* logFileName, BOOL append) {
    this->m_log = nullptr;

    if (logFileName && *logFileName && !SLogCreate(logFileName, append ? 4 : 0, &this->m_log)) {
        SysMsgPrintf(SYSMSG_WARNING, "Cannot create WOWClient log file \"%s\"!", logFileName);
    }
}

CWOWClientStatus::~CWOWClientStatus() {
    if (!this->m_log) {
        return;
    }

    for (STATUSENTRY* entry = this->m_statusList.Head(); entry; entry = this->m_statusList.Next(entry)) {
        SLogWrite(this->m_log, entry->text);
    }

    SLogClose(this->m_log);
}
