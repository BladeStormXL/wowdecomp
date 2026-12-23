#include <cstddef>
#include <cstdint>
#include "engine/ui/animations/CSimpleAlphaAnim.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

static int32_t Script_SetChange(lua_State* L) {
    CSimpleAlphaAnim* anim = static_cast<CSimpleAlphaAnim*>(FrameScript_GetObjectThis(L, CSimpleAlphaAnim::GetObjectType()));

    if (!lua_isnumber(L, 2)) {
        const char* name = anim->GetName();
        luaL_error(L, "Usage: %s:SetChange(change)", name ? name : "<unnamed>");
        return 0;
    }

    anim->SetChange(lua_tonumber(L, 2));
    return 0;
}

static int32_t Script_GetChange(lua_State* L) {
    CSimpleAlphaAnim* anim = static_cast<CSimpleAlphaAnim*>(FrameScript_GetObjectThis(L, CSimpleAlphaAnim::GetObjectType()));
    lua_pushnumber(L, anim->m_change * (1.0f / 255.0f));
    return 1;
}

void CSimpleAlphaAnim::CreateScriptMetaTable() {
    CSimpleAlphaAnim::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleAlphaAnim::RegisterScriptMethods);
}

void CSimpleAlphaAnim::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleAlphaAnim::s_metatable);
    CSimpleAlphaAnim::s_metatable = LUA_NOREF;
}

static FrameScript_Method s_ScriptMethods[] = {
    { "SetChange", &Script_SetChange },
    { "GetChange", &Script_GetChange },
};

void CSimpleAlphaAnim::RegisterScriptMethods(lua_State* L) {
    CSimpleAnim::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
