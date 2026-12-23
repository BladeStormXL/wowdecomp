#ifndef WOW_SOURCE_WORLDCLIENT_ENTITYVISIBLESET_H
#define WOW_SOURCE_WORLDCLIENT_ENTITYVISIBLESET_H

#include <cstdint>

struct CMapEntity;

// The entities one cull pass of CWorldScene hands to the entity callbacks, in the order the cull met them. The cull
// only adds; the callbacks run over the set afterwards. Empty between frames.
class CEntityVisibleSet {
    public:
    void Reset();
    uint32_t Add(CMapEntity* entity, uint8_t callFlags); // returns the slot
    void Forget(CMapEntity* entity); // the entity is being freed

    // Parallel arrays, m_count used, capacity kept from frame to frame.
    CMapEntity** m_entity = nullptr; // nullptr: freed since it was added
    uint8_t* m_callFlags = nullptr; // MAP_OBJECT_FUNC_FLAGS
    uint8_t* m_accepted = nullptr; // written when the callback ran: 1 if it accepted the entity and the entity lives
    uint32_t m_count = 0;
    uint32_t m_capacity = 0;
};

#endif
