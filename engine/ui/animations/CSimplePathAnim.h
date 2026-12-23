#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/ui/animations/CSimpleAnim.h"
#include "engine/ui/animations/CSimpleControlPoint.h"
#include "engine/storm/stpl.h"

class CSimpleAnimGroup;
class CStatus;
class XMLNode;

class CSimplePathAnim : public CSimpleAnim {
    public:
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static int32_t GetObjectType();
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static void RegisterScriptMethods(lua_State* L);

    TSExplicitList<CSimpleControlPoint, offsetof(CSimpleControlPoint, m_link)> m_controlPoints;
    TSGrowableArray<CSimpleControlPoint*> m_sortedPoints;
    int8_t m_curve;

    ~CSimplePathAnim() override;
    int32_t GetScriptMetaTable() override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void LoadXML(XMLNode* node, CStatus* status) override;
    void PostLoadXML(XMLNode* node, CStatus* status) override;
    void Apply(float progress) override;
    void ApplyInverse(float progress) override;

    CSimplePathAnim(CSimpleAnimGroup* group);
    void BuildSpline();
    int32_t FindControlPoint(int32_t order);
    CSimpleControlPoint* GetControlPoint(uint32_t index);
    int32_t GetMaxControlPointOrder();
    void LoadXML_ControlPoint(XMLNode* node, CStatus* status);
    void NotifyControlPointAdded(CSimpleControlPoint* point);
    void NotifyControlPointRemoved(CSimpleControlPoint* point);
    void NotifyOrderChanged(CSimpleControlPoint* point);
    int32_t RegisterSplineControlPoint(CSimpleControlPoint* point);
    void UpdateControlPointPositions();
};
