#include "game/data/cache/PageTextCache.h"
#include "engine/base/CDataStore.h"
#include "engine/storm/storm.h"

PageTextCache::~PageTextCache() {
    if (this->m_text) {
        SMemFree(this->m_text, __FILE__, __LINE__, 0);
    }
}

void PageTextCache::Pack(CDataStore* msg) {
    if (this->m_text) {
        msg->PutString(this->m_text);
    } else {
        msg->PutString("");
    }

    msg->Put(this->m_nextPage);
}

void PageTextCache_C::Unpack(CDataStore* msg) {
    char buffer[4000];

    msg->GetString(buffer, sizeof(buffer));
    this->m_text = SStrDupA(buffer, __FILE__, __LINE__);
    msg->Get(this->m_nextPage);
}
