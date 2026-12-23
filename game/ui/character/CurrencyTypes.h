#ifndef WOW_SOURCE_UI_CURRENCYTYPES_H
#define WOW_SOURCE_UI_CURRENCYTYPES_H

#include <cstdint>
#include <windows.h>

struct lua_State;

struct CurrencyCategoryInfo {
    int32_t m_id;
    int32_t m_expanded;
    const char* m_name;
    int32_t m_flags; // CURRENCY_CATEGORY_FLAGS
};

struct CurrencyListEntry {
    const char* m_name;
    int32_t m_itemID;
    int32_t m_categoryID;
    BOOL m_isHeader;
    BOOL m_isExpanded;
    BOOL m_isWatched;
};

class CurrencyTypesRec;

class CGCurrencyTypes {
    public:
    static constexpr int32_t MAX_TYPES = 63;
    static constexpr int32_t MAX_CATEGORIES = 32;

    static void LeaveWorld();
    static CurrencyTypesRec* GetCurrencyRec(int32_t index);
    static BOOL IsCurrencyShown(int32_t index);
    static CurrencyListEntry* GetDisplayListInfo(int32_t index);
    static int32_t m_listSize;
    static CurrencyListEntry m_list[95];
    static CurrencyCategoryInfo m_categories[MAX_CATEGORIES];
    static int32_t m_numCategories;
    static void BuildDisplayList();
    static void SetCategoryExpand(int32_t index, int32_t expand);
    static void SetUnused(int32_t index, int32_t unused);
    static void SetBackpack(int32_t index, int32_t backpack);
    static CurrencyTypesRec* GetBackpackCurrencyInfo(int32_t index);
    static int32_t CategoryHasKnownTypes(int32_t index, uint32_t known1, uint32_t known2, uint32_t unused1, uint32_t unused2);
    static int32_t CurrencyCategorySortCallback(const void* a, const void* b);
    static int32_t DisplayListSortCallback(const void* a, const void* b);
    static void InitializeGame();
    static void ShutdownGame();
    static void EnterWorld();
};

int32_t Script_GetCurrencyListInfo(lua_State* L);
void CurrencyTypesRegisterScriptFunctions();
void CurrencyTypesUnregisterScriptFunctions();

#endif
