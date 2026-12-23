#include <cstddef>
#include <cstdint>
#include "engine/ui/animations/CSimpleTranslationAnim.h"
#include "engine/base/Coordinate.h"
#include "engine/math/C2Vector.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

static int32_t Script_SetOffset(lua_State* L) {
    CSimpleTranslationAnim* anim = static_cast<CSimpleTranslationAnim*>(FrameScript_GetObjectThis(L, CSimpleTranslationAnim::GetObjectType()));

    if (!lua_isnumber(L, 2) || !lua_isnumber(L, 3)) {
        const char* name = anim->GetName();
        luaL_error(L, "Usage: %s:SetOffset(x, y)", name ? name : "<unnamed>");
        return 0;
    }

    C2Vector offset;
    float x = lua_tonumber(L, 2);
    offset.x = NDCToDDCWidth(x / (CoordinateGetAspectCompensation() * 1024.0f));
    float y = lua_tonumber(L, 3);
    offset.y = NDCToDDCWidth(y / (CoordinateGetAspectCompensation() * 1024.0f));
    anim->SetOffset(offset);

    return 0;
}

static int32_t Script_GetOffset(lua_State* L) {
    CSimpleTranslationAnim* anim = static_cast<CSimpleTranslationAnim*>(FrameScript_GetObjectThis(L, CSimpleTranslationAnim::GetObjectType()));

    float x = anim->m_offset.x;
    float y = anim->m_offset.y;
    x = DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * x);
    y = DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * y);

    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}


void CSimpleTranslationAnim::CreateScriptMetaTable() {
    CSimpleTranslationAnim::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleTranslationAnim::RegisterScriptMethods);
}

void CSimpleTranslationAnim::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleTranslationAnim::s_metatable);
    CSimpleTranslationAnim::s_metatable = LUA_NOREF;
}

static FrameScript_Method s_ScriptMethods[] = {
    { "SetOffset", &Script_SetOffset },
    { "GetOffset", &Script_GetOffset },
};

void CSimpleTranslationAnim::RegisterScriptMethods(lua_State* L) {
    CSimpleAnim::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
