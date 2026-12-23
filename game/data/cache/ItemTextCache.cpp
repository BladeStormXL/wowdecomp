#include "game/data/cache/ItemTextCache.h"
#include "engine/base/CDataStore.h"

ItemTextCache_C::ItemTextCache_C() {
    this->m_text[0] = '\0';
}

void ItemTextCache_C::Unpack(CDataStore* msg) {
    msg->GetString(this->m_text, sizeof(this->m_text));
}

void ItemTextCache_C::Pack(CDataStore* msg) {
    msg->PutString(this->m_text);
}
