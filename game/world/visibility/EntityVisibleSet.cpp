#include "WoW/Source/WorldClient/EntityVisibleSet.h"
#include "Engine/Source/Storm/H/storm.h"
#include "WoW/Source/WorldClient/MapEntity.h"

void CEntityVisibleSet::Reset() {
    for (uint32_t slot = 0; slot < this->m_count; slot++) {
        if (this->m_entity[slot]) {
            this->m_entity[slot]->frameSlot = 0;
        }
    }

    this->m_count = 0;
}

uint32_t CEntityVisibleSet::Add(CMapEntity* entity, uint8_t callFlags) {
    if (this->m_count == this->m_capacity) {
        uint32_t capacity = this->m_capacity ? this->m_capacity * 2 : 256;
        this->m_entity = static_cast<CMapEntity**>(SMemReAlloc(this->m_entity, capacity * sizeof(CMapEntity*), __FILE__, __LINE__, 0));
        this->m_callFlags = static_cast<uint8_t*>(SMemReAlloc(this->m_callFlags, capacity, __FILE__, __LINE__, 0));
        this->m_accepted = static_cast<uint8_t*>(SMemReAlloc(this->m_accepted, capacity, __FILE__, __LINE__, 0));
        this->m_capacity = capacity;
    }

    uint32_t slot = this->m_count++;
    this->m_entity[slot] = entity;
    this->m_callFlags[slot] = callFlags;
    this->m_accepted[slot] = 0;
    entity->frameSlot = slot + 1;
    return slot;
}

void CEntityVisibleSet::Forget(CMapEntity* entity) {
    // frameSlot may be left from another set or another frame: the slot must name this entity.
    uint32_t slot = entity->frameSlot - 1;

    if (slot < this->m_count && this->m_entity[slot] == entity) {
        this->m_entity[slot] = nullptr;
        entity->frameSlot = 0;
    }
}
