#include "game/data/cache/ArenaTeamCache.h"
#include "engine/storm/storm.h"
#include "engine/base/CDataStore.h"

void ArenaTeamCache::Pack(CDataStore* msg) {
    STORM_ASSERT(msg);

    msg->Put(static_cast<uint32_t>(this->m_id));
    msg->PutString(this->m_name);
    msg->Put(this->m_type);
    msg->Put(this->m_backgroundColor);
    msg->Put(this->m_emblemStyle);
    msg->Put(this->m_emblemColor);
    msg->Put(this->m_borderStyle);
    msg->Put(this->m_borderColor);
}

void ArenaTeamCache::Unpack(CDataStore* msg) {
    STORM_ASSERT(msg);

    msg->Get(reinterpret_cast<uint32_t&>(this->m_id));
    msg->GetString(this->m_name, sizeof(this->m_name));
    msg->Get(this->m_type);
    msg->Get(this->m_backgroundColor);
    msg->Get(this->m_emblemStyle);
    msg->Get(this->m_emblemColor);
    msg->Get(this->m_borderStyle);
    msg->Get(this->m_borderColor);
}
