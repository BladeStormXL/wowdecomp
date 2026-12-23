#pragma once

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/widgets/CSimpleButton.h"

class CSimpleFrame;
class CSimpleRegion;
class CSimpleTexture;
class CStatus;
class XMLNode;
struct lua_State;

class CSimpleCheckbox : public CSimpleButton {
    public:
    static CDataAllocator s_simpleCheckboxHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleCheckboxHeap.BytesPerData());
        return s_simpleCheckboxHeap.GetData(0, typeid(CSimpleCheckbox).name(), SLOG_OBJECT);
    }
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    int32_t m_checked;
    CSimpleTexture* m_checkedTexture;
    CSimpleTexture* m_disabledCheckedTexture;

    ~CSimpleCheckbox() override;
    int32_t GetScriptMetaTable() override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void UnregisterRegion(CSimpleRegion* region) override;
    void LoadXML(XMLNode* node, CStatus* status) override;
    void Enable(BOOL enabled) override;
    void OnClick(const char* btn, int32_t down) override;

    CSimpleCheckbox(CSimpleFrame* parent);
    void SetChecked(int32_t state, BOOL force);
    int32_t SetCheckedTexture(const char* texFile);
    void SetCheckedTexture(CSimpleTexture* texture);
    int32_t SetDisabledCheckedTexture(const char* texFile);
    void SetDisabledCheckedTexture(CSimpleTexture* texture);
};
