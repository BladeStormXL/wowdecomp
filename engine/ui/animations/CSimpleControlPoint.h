#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/ui/frames/CScriptObject.h"
#include "engine/math/C2Vector.h"
#include "engine/storm/stpl.h"

class CSimplePathAnim;
class CStatus;
class XMLNode;

class CSimpleControlPoint : public CScriptObject {
    public:
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static int32_t GetObjectType();
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static void RegisterScriptMethods(lua_State* L);

    TSLink<CSimpleControlPoint> m_link;
    CSimplePathAnim* m_parent;
    C2Vector m_offset;
    float m_position;
    int8_t m_order;

    ~CSimpleControlPoint() override;
    int32_t GetScriptMetaTable() override;
    bool IsA(int32_t type) override;
    CScriptObject* GetScriptObjectParent() override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    virtual void LoadXML(XMLNode* node, CStatus* status);

    CSimpleControlPoint(CSimplePathAnim* parent);
    bool ChangeParent(CSimplePathAnim* parent);
    void SetOffset(const C2Vector& offset);
    void SetOrder(int32_t order, bool notify, bool wrap);
};
