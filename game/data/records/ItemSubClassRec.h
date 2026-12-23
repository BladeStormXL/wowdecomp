#ifndef WOW_SOURCE_DB_REC_ITEMSUBCLASSREC_H
#define WOW_SOURCE_DB_REC_ITEMSUBCLASSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;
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

    ItemSubClassRec();
    ~ItemSubClassRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 44;
    }

    static int32_t GetRowSize() {
        return 176;
    }

    static bool NeedIDAssigned() {
        return true;
    }

    int32_t GetID() const {
        return this->m_generatedID;
    }

    void SetID(int32_t id) {
        this->m_generatedID = id;
    }
};

#endif
