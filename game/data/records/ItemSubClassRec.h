#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum WEAPONSWING_SOUNDTYPES : int32_t;
enum ITEM_CLASS : int32_t;

// Descriptive ItemSubClass.dbc flags from native ammunition and auction checks.
enum ITEM_SUBCLASS_FLAGS : int32_t {
    ITEM_SUBCLASS_FLAG_UNARMED = 0x4,
    ITEM_SUBCLASS_FLAG_SKIP_AMMO_CHECK = 0x10,
    ITEM_SUBCLASS_FLAG_AUCTION_INVENTORY_FILTER = 0x200,
};

enum ITEM_SUBCLASS_DISPLAY_FLAGS : int32_t {
    ITEM_SUBCLASS_DISPLAY_FLAG_HIDE_IN_TOOLTIP = 0x1,
    ITEM_SUBCLASS_DISPLAY_FLAG_HIDE_IN_AUCTION = 0x2,
    // Native PaperDoll count reads the container's contents, not its stack count.
    ITEM_SUBCLASS_DISPLAY_FLAG_SHOW_CONTENTS_COUNT = 0x4,
};

class ItemSubClassRec {
    public:
    ITEM_CLASS m_classID;
    int32_t m_subClassID;
    int32_t m_prerequisiteProficiency;
    int32_t m_postrequisiteProficiency;
    ITEM_SUBCLASS_FLAGS m_flags;
    ITEM_SUBCLASS_DISPLAY_FLAGS m_displayFlags;
    int32_t m_weaponParrySeq;
    int32_t m_weaponReadySeq;
    int32_t m_weaponAttackSeq;
    WEAPONSWING_SOUNDTYPES m_WeaponSwingSize;
    const char* m_displayName_lang;
    const char* m_verboseName_lang;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemSubClass.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&ItemSubClassRec::m_generatedID),
            &ItemSubClassRec::m_classID,
            &ItemSubClassRec::m_subClassID,
            &ItemSubClassRec::m_prerequisiteProficiency,
            &ItemSubClassRec::m_postrequisiteProficiency,
            &ItemSubClassRec::m_flags,
            &ItemSubClassRec::m_displayFlags,
            &ItemSubClassRec::m_weaponParrySeq,
            &ItemSubClassRec::m_weaponReadySeq,
            &ItemSubClassRec::m_weaponAttackSeq,
            &ItemSubClassRec::m_WeaponSwingSize,
            Formats::Localised(&ItemSubClassRec::m_displayName_lang),
            Formats::Localised(&ItemSubClassRec::m_verboseName_lang));
    }
};
