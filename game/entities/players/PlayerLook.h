#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/models/M2Model.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"

class CDataStore;
struct CreatureModelRow;

struct InspectItem {
    // The packet says it with a negative item ID.
    enum FLAGS : uint16_t {
        NONE = 0x0,
        // The inspected player can use the item (counts for equipped gems).
        USABLE = 0x1,
    };

    WOWGUID m_creator;
    int32_t m_itemId;
    int32_t m_enchants [12];
    int16_t m_randomPropertiesId;
    uint16_t m_flags; // FLAGS
    uint32_t m_propertySeed;
    uint32_t unknown_0044;
};

struct InspectData {
    WOWGUID m_guid;
    InspectItem m_items [19];
};

uint32_t GetDisplayIdFromRaceAndGender(uint32_t race, uint32_t sex);
const CreatureModelRow* GetModelDataRec(uint32_t race, uint32_t sex);
int32_t Packet_SMSG_INSPECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_INSPECT_TALENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** How a player looks: what it wears and holds, its helm and cloak, its tabard, its size, whom one inspects. */
namespace Players {
    const char* GetFacialHairCustomizationName();
    const char* GetHairCustomizationName();
    void ShowHelm(Player player);
    void HideHelm(Player player);
    void ShowCloak(Player player);
    void HideCloak(Player player);
    void EquipVisibleItem(Player player, const VisibleItem_C* item, int32_t slot);
    InspectItem* GetInspectedItem(Player player, int32_t slot);
    int32_t UpdateUnitCollisionBox(Player player, int32_t skipFitCheck, BOOL force);
    int32_t UpdateMountedCollisionBox(Player player, float mountHeight, BOOL force);
    int32_t RefreshVisibleItems(Player player);
    void UpdateInventoryComponent(Player player, INVENTORY_SLOTS slot, const VisibleItem_C* oldItem);
    uint32_t GetEquippedItemDisplayId(Player player);
    void UpdateHandItemVisual(Player player, MODEL_ATTACHMENT_ID link, int32_t hand);
    void UpdateObjComponentVisuals(Player player, const VisibleItem_C* item, MODEL_ATTACHMENT_ID link);
    void UpdateObjComponentVisualsSlot(Player player, const VisibleItem_C* item, int32_t slot);
    extern InspectData* s_inspectData;
}
