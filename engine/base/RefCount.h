#pragma once

#include <cstdint>

class TRefCnt {
    public:
    uint32_t m_refcnt;

    TRefCnt();
    virtual void DeleteSelf();
    virtual ~TRefCnt();
};
