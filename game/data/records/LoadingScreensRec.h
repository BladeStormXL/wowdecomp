#ifndef WOW_SOURCE_DB_REC_LOADINGSCREENSREC_H
#define WOW_SOURCE_DB_REC_LOADINGSCREENSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"
#include <windows.h>

class SFileImpl;

class LoadingScreensRec {
    public:
    int32_t m_id;
    const char* m_name;
    const char* m_fileName;
    BOOL m_hasWideScreen;

    LoadingScreensRec();
    ~LoadingScreensRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 4;
    }

    static int32_t GetRowSize() {
        return 16;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
