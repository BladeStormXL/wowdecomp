#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/base/RCString.h"
#include "engine/ui/script/FrameScript_Object.h"

class CScriptObject : public FrameScript_Object {
    public:
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static int32_t GetObjectType();
    static CScriptObject* GetScriptObjectByName(const char* name, int32_t type);
    static void RegisterScriptMethods(lua_State* L);

    RCString m_name;

    ~CScriptObject() override;
    const char* GetName() override;
    virtual CScriptObject* GetScriptObjectParent() = 0;
    bool IsA(int32_t type) override;
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();

    CScriptObject();
    void CreateName(const char* source, char* dest, uint32_t destSize);
    void SetName(const char* name);
};

CScriptObject* FrameScript_GetObjectThis(lua_State* L, int32_t type);
