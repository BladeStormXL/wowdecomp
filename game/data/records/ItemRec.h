#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "game/entities/items/ItemTypes.h"

enum INVENTORY_TYPES : int32_t;

// Item IDs the client tests directly. Item.dbc has no names; HEARTHSTONE is named
// from the TUTORIAL_HEARTHSTONES trigger in CGGameUI.
enum ITEM_ID : int32_t {
    ITEM_ID_HEARTHSTONE = 6948,
};

class ItemRec {
    public:
    int32_t m_id;
    ITEM_CLASS m_classID;
    int32_t m_subclassID;
    int32_t m_soundOverrideSubclassID;
    int32_t m_material;
    int32_t m_displayInfoID;
    INVENTORY_TYPES m_inventoryType;
    int32_t m_sheatheType;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Item.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemRec::m_id),
            &ItemRec::m_classID,
            &ItemRec::m_subclassID,
            &ItemRec::m_soundOverrideSubclassID,
            &ItemRec::m_material,
            &ItemRec::m_displayInfoID,
            &ItemRec::m_inventoryType,
            &ItemRec::m_sheatheType);
    }
};
