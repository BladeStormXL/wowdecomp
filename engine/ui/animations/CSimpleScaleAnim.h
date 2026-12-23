#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/ui/animations/CSimpleAnim.h"
#include "engine/ui/frames/Types.h"
#include "engine/math/C2Vector.h"

class CSimpleAnimGroup;
class CStatus;
class XMLNode;

class CSimpleScaleAnim : public CSimpleAnim {
    public:
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static int32_t GetObjectType();
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static void RegisterScriptMethods(lua_State* L);

    FRAMEPOINT m_origin;
    C2Vector m_originOffset;
    C2Vector m_scaleChange;

    ~CSimpleScaleAnim() override;
    int32_t GetScriptMetaTable() override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void LoadXML(XMLNode* node, CStatus* status) override;
    void Apply(float progress) override;
    void ApplyInverse(float progress) override;

    CSimpleScaleAnim(CSimpleAnimGroup* group);
    void GetScale(C2Vector& scale);
    void SetScale(const C2Vector& s);
};
