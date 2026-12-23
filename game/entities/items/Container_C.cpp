#include "game/entities/items/Container_C.h"
#include "game/entities/manager/ObjectMgrClient.h"

CGContainer_C::CGContainer_C(uint32_t time, const CClientObjCreate& create) : CGItem_C(time, create) {
    this->m_bag.m_numSlots = this->m_container->m_numSlots;
    this->m_bag.m_slots = reinterpret_cast<WOWGUID*>(this->m_container->m_slots);
    this->m_bag.m_guid = this->m_obj->m_guid;
    this->m_bag.m_hasBank = 0;
}

CGContainer_C::~CGContainer_C() = default;

const CGBag_C* CGContainer_C::GetBag() const {
    return &this->m_bag;
}

CGBag_C* CGContainer_C::GetBag() {
    return &this->m_bag;
}

int32_t CGContainer_C::GetFreeSlots() const {
    if (!this->m_container) {
        return 0;
    }

    int32_t freeSlots = this->m_bag.m_numSlots;

    for (int32_t i = 0; i < this->m_bag.m_numSlots; i++) {
        if (this->m_container->m_slots[i]) {
            freeSlots--;
        }
    }

    return freeSlots;
}

void CGContainer_C::SetStorage(uint32_t* storage, uint32_t* saved) {
    this->CGItem_C::SetStorage(storage, saved);
    this->m_container = reinterpret_cast<CGContainerData*>(reinterpret_cast<uint8_t*>(storage) + sizeof(CGObjectData) + sizeof(CGItemData));
    this->m_containerMirror = saved + CGItem::TotalFieldsSaved();
}

void CGContainer_C::Initialize() {
}

void CGContainer_C::Reenable() {
    CGObject_C::Reenable();

    for (uint32_t i = 0; i < static_cast<uint32_t>(this->m_bag.m_numSlots); i++) {
        if (this->m_bag.m_slots[i]) {
            ClntObjMgrReenableObject(this->m_bag.m_slots[i]);
        }
    }
}
