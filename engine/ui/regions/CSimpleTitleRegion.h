#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/ui/frames/CScriptRegion.h"

class CSimpleTitleRegion : public CScriptRegion {
    public:
    static int32_t s_metatable;

    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static void RegisterScriptMethods(lua_State* L);

    int32_t GetScriptMetaTable() override;
};
