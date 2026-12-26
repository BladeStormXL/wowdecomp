#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum ITEM_CLASS : int32_t;

// ItemClass.dbc flags tested by the client.
enum ITEM_CLASS_FLAGS : int32_t {
    ITEM_CLASS_FLAG_NONE   = 0x00000000,
    ITEM_CLASS_FLAG_WEAPON = 0x00000001,
};

class ItemClassRec {
    public:
    ITEM_CLASS m_classID;
    int32_t m_subclassMapID;
    ITEM_CLASS_FLAGS m_flags;
    const char* m_className_lang;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemClass.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&ItemClassRec::m_generatedID),
            &ItemClassRec::m_classID,
            &ItemClassRec::m_subclassMapID,
            &ItemClassRec::m_flags,
            Formats::Localised(&ItemClassRec::m_className_lang));
    }
};
