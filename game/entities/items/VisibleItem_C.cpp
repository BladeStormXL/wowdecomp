#include "game/entities/appearance/Types.h"
#include "game/entities/items/VisibleItem_C.h"
#include <cstdlib>
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ItemRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/SpellItemEnchantmentRec.h"
#include "game/data/cache/ItemStats.h"

static void VisibleItemCacheCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
}

uint32_t VisibleItem_C::GetClassID() {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(abs(this->m_itemId), guid, &VisibleItemCacheCallback, nullptr, true);

    return stats ? stats->m_class : 0;
}

uint32_t VisibleItem_C::GetSubtypeID() {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(abs(this->m_itemId), guid, &VisibleItemCacheCallback, nullptr, true);

    return stats ? stats->m_subClass : 0;
}

INVENTORY_TYPES VisibleItem_C::GetInventoryType() {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(abs(this->m_itemId), guid, &VisibleItemCacheCallback, nullptr, true);

    if (stats) {
        return static_cast<INVENTORY_TYPES>(stats->m_inventoryType);
    }

    ItemRec* rec = g_itemDB.GetRecord(abs(this->m_itemId));
    return rec ? rec->m_inventoryType : INVTYPE_NON_EQUIP;
}

uint32_t VisibleItem_C::GetDisplayID() {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(abs(this->m_itemId), guid, &VisibleItemCacheCallback, nullptr, true);

    if (stats) {
        return stats->m_displayId;
    }

    ItemRec* rec = g_itemDB.GetRecord(abs(this->m_itemId));
    return rec ? rec->m_displayInfoID : 0;
}

uint32_t VisibleItem_C::GetMaterial() {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(abs(this->m_itemId), guid, &VisibleItemCacheCallback, nullptr, true);

    if (stats) {
        return stats->m_material;
    }

    ItemRec* rec = g_itemDB.GetRecord(abs(this->m_itemId));
    return rec ? rec->m_material : 0;
}

SHEATHE_TYPE VisibleItem_C::GetSheatheType() {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(abs(this->m_itemId), guid, &VisibleItemCacheCallback, nullptr, true);

    if (stats) {
        return static_cast<SHEATHE_TYPE>(stats->m_sheatheType);
    }

    ItemRec* rec = g_itemDB.GetRecord(abs(this->m_itemId));
    return rec ? static_cast<SHEATHE_TYPE>(rec->m_sheatheType) : SHEATHE_NONE;
}

uint32_t VisibleItem_C::GetSoundOverrideSubclassID() {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(abs(this->m_itemId), guid, &VisibleItemCacheCallback, nullptr, true);

    if (stats) {
        return stats->m_soundOverrideSubclass;
    }

    ItemRec* rec = g_itemDB.GetRecord(abs(this->m_itemId));
    return rec ? rec->m_soundOverrideSubclassID : 0;
}

int32_t VisibleItem_C::GetItemEnchantmentVisualID() {
    ItemDisplayInfoRec displayRec;

    if (!g_itemDisplayInfoDB.GetRecord(this->GetDisplayID(), &displayRec)) {
        return 0;
    }

    if (g_itemVisualsDB.GetRecord(displayRec.m_itemVisual)) {
        return -1;
    }

    SpellItemEnchantmentRec* enchantment = g_spellItemEnchantmentDB.GetRecord(this->m_enchantment[0]);
    int32_t visual;

    if (enchantment && (visual = enchantment->m_itemVisual) != 0) {
        return visual;
    }

    enchantment = g_spellItemEnchantmentDB.GetRecord(this->m_enchantment[1]);

    if (enchantment && (visual = enchantment->m_itemVisual) != 0) {
        return visual;
    }

    return 0;
}
