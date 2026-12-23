#include <cstddef>
#include <cstdint>
#include "engine/ui/animations/CSimpleRotationAnim.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/math/C2Vector.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"
#include "engine/math/cmath.h"

static int32_t Script_SetOrigin(lua_State* L) {
    CSimpleRotationAnim* anim = static_cast<CSimpleRotationAnim*>(FrameScript_GetObjectThis(L, CSimpleRotationAnim::GetObjectType()));

    if (!lua_isstring(L, 2) || !lua_isnumber(L, 3) || !lua_isnumber(L, 4)) {
        const char* name = anim->GetName();
        luaL_error(L, "Usage: %s:SetOrigin(point, offsetX, offsetY)", name ? name : "<unnamed>");
        return 0;
    }

    FRAMEPOINT point;
    C2Vector offset;
    ReadOrigin(L, 2, point, offset);

    anim->m_origin = point;
    anim->m_originOffset = offset;

    return 0;
}

static int32_t Script_GetOrigin(lua_State* L) {
    CSimpleRotationAnim* anim = static_cast<CSimpleRotationAnim*>(FrameScript_GetObjectThis(L, CSimpleRotationAnim::GetObjectType()));

    float x = anim->m_originOffset.x;
    float y = anim->m_originOffset.y;

    lua_pushstring(L, FramePointToString(anim->m_origin));
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 3;
}

static int32_t Script_SetDegrees(lua_State* L) {
    CSimpleRotationAnim* anim = static_cast<CSimpleRotationAnim*>(FrameScript_GetObjectThis(L, CSimpleRotationAnim::GetObjectType()));

    if (!lua_isnumber(L, 2)) {
        const char* name = anim->GetName();
        luaL_error(L, "Usage: %s:SetDegrees(degrees)", name ? name : "<unnamed>");
        return 0;
    }

    anim->m_radians = lua_tonumber(L, 2) * DEG_TO_RAD;
    return 0;
}

static int32_t Script_GetDegrees(lua_State* L) {
    CSimpleRotationAnim* anim = static_cast<CSimpleRotationAnim*>(FrameScript_GetObjectThis(L, CSimpleRotationAnim::GetObjectType()));
    lua_pushnumber(L, anim->m_radians * RAD_TO_DEG);
    return 1;
}

static int32_t Script_SetRadians(lua_State* L) {
    CSimpleRotationAnim* anim = static_cast<CSimpleRotationAnim*>(FrameScript_GetObjectThis(L, CSimpleRotationAnim::GetObjectType()));

    if (!lua_isnumber(L, 2)) {
        const char* name = anim->GetName();
        luaL_error(L, "Usage: %s:SetRadians(radians)", name ? name : "<unnamed>");
        return 0;
    }

    anim->m_radians = lua_tonumber(L, 2);
    return 0;
}

static int32_t Script_GetRadians(lua_State* L) {
    CSimpleRotationAnim* anim = static_cast<CSimpleRotationAnim*>(FrameScript_GetObjectThis(L, CSimpleRotationAnim::GetObjectType()));
    lua_pushnumber(L, anim->m_radians);
    return 1;
}

void CSimpleRotationAnim::CreateScriptMetaTable() {
    CSimpleRotationAnim::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleRotationAnim::RegisterScriptMethods);
}

void CSimpleRotationAnim::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleRotationAnim::s_metatable);
    CSimpleRotationAnim::s_metatable = LUA_NOREF;
}

static FrameScript_Method s_ScriptMethods[] = {
    { "SetOrigin", &Script_SetOrigin },
    { "GetOrigin", &Script_GetOrigin },
    { "SetDegrees", &Script_SetDegrees },
    { "GetDegrees", &Script_GetDegrees },
    { "SetRadians", &Script_SetRadians },
    { "GetRadians", &Script_GetRadians },
};

void CSimpleRotationAnim::RegisterScriptMethods(lua_State* L) {
    CSimpleAnim::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
