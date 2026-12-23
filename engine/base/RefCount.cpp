#include "engine/base/RefCount.h"

TRefCnt::TRefCnt() {
    this->m_refcnt = 0;
}

void TRefCnt::DeleteSelf() {
    delete this;
}

TRefCnt::~TRefCnt() = default;
