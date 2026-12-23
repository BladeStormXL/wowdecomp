#include <cstddef>
#include <cstdint>
#include "engine/ui/widgets/CSimpleCheckbox.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/xml/LoadXML.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

static int32_t Script_SetChecked(lua_State* L) {
    CSimpleCheckbox* checkbox = static_cast<CSimpleCheckbox*>(FrameScript_GetObjectThis(L, CSimpleCheckbox::GetObjectType()));

    checkbox->SetChecked(StringToBOOL(L, 2, 1), 0);
    return 0;
}

static int32_t Script_GetChecked(lua_State* L) {
    CSimpleCheckbox* checkbox = static_cast<CSimpleCheckbox*>(FrameScript_GetObjectThis(L, CSimpleCheckbox::GetObjectType()));

    if (checkbox->m_checked) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetCheckedTexture(lua_State* L) {
    CSimpleCheckbox* checkbox = static_cast<CSimpleCheckbox*>(FrameScript_GetObjectThis(L, CSimpleCheckbox::GetObjectType()));
    CSimpleTexture* texture = checkbox->m_checkedTexture;

    if (!texture) {
        lua_pushnil(L);
        return 1;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, texture->GetLuaObjectRef());
    return 1;
}

static int32_t Script_SetCheckedTexture(lua_State* L) {
    CSimpleCheckbox* checkbox = static_cast<CSimpleCheckbox*>(FrameScript_GetObjectThis(L, CSimpleCheckbox::GetObjectType()));

    if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        CSimpleTexture* texture = static_cast<CSimpleTexture*>(lua_touserdata(L, -1));
        lua_settop(L, -2);

        if (!texture) {
            const char* name = checkbox->GetName();
            luaL_error(L, "%s:SetCheckedTexture(): Couldn't find 'this' in texture", name ? name : "<unnamed>");
            return 0;
        }

        if (!texture->IsA(CSimpleTexture::GetObjectType())) {
            const char* name = checkbox->GetName();
            luaL_error(L, "%s:SetCheckedTexture(): Wrong object type, expected texture", name ? name : "<unnamed>");
            return 0;
        }

        checkbox->SetCheckedTexture(texture);
        return 0;
    }

    if (lua_isstring(L, 2)) {
        checkbox->SetCheckedTexture(lua_tolstring(L, 2, nullptr));
        return 0;
    }

    if (lua_type(L, 2) != LUA_TNIL) {
        const char* name = checkbox->GetName();
        luaL_error(L, "Usage: %s:SetCheckedTexture(texture or \"texture\" or nil)", name ? name : "<unnamed>");
        return 0;
    }

    checkbox->SetCheckedTexture(static_cast<CSimpleTexture*>(nullptr));
    return 0;
}

static int32_t Script_GetDisabledCheckedTexture(lua_State* L) {
    CSimpleCheckbox* checkbox = static_cast<CSimpleCheckbox*>(FrameScript_GetObjectThis(L, CSimpleCheckbox::GetObjectType()));
    CSimpleTexture* texture = checkbox->m_disabledCheckedTexture;

    if (!texture) {
        lua_pushnil(L);
        return 1;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, texture->GetLuaObjectRef());
    return 1;
}

static int32_t Script_SetDisabledCheckedTexture(lua_State* L) {
    CSimpleCheckbox* checkbox = static_cast<CSimpleCheckbox*>(FrameScript_GetObjectThis(L, CSimpleCheckbox::GetObjectType()));

    if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        CSimpleTexture* texture = static_cast<CSimpleTexture*>(lua_touserdata(L, -1));
        lua_settop(L, -2);

        if (!texture) {
            const char* name = checkbox->GetName();
            luaL_error(L, "%s:SetDisabledCheckedTexture(): Couldn't find 'this' in texture", name ? name : "<unnamed>");
            return 0;
        }

        if (!texture->IsA(CSimpleTexture::GetObjectType())) {
            const char* name = checkbox->GetName();
            luaL_error(L, "%s:SetDisabledCheckedTexture(): Wrong object type, expected texture", name ? name : "<unnamed>");
            return 0;
        }

        checkbox->SetDisabledCheckedTexture(texture);
        return 0;
    }

    if (lua_isstring(L, 2)) {
        checkbox->SetDisabledCheckedTexture(lua_tolstring(L, 2, nullptr));
        return 0;
    }

    if (lua_type(L, 2) != LUA_TNIL) {
        const char* name = checkbox->GetName();
        luaL_error(L, "Usage: %s:SetDisabledCheckedTexture(texture or \"texture\" or nil)", name ? name : "<unnamed>");
        return 0;
    }

    checkbox->SetDisabledCheckedTexture(static_cast<CSimpleTexture*>(nullptr));
    return 0;
}

void CSimpleCheckbox::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleCheckbox::s_metatable);
    CSimpleCheckbox::s_metatable = LUA_NOREF;
}

void CSimpleCheckbox::CreateScriptMetaTable() {
    CSimpleCheckbox::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleCheckbox::RegisterScriptMethods);
}

static FrameScript_Method s_ScriptMethods[] = {
    { "SetChecked", &Script_SetChecked },
    { "GetChecked", &Script_GetChecked },
    { "GetCheckedTexture", &Script_GetCheckedTexture },
    { "SetCheckedTexture", &Script_SetCheckedTexture },
    { "GetDisabledCheckedTexture", &Script_GetDisabledCheckedTexture },
    { "SetDisabledCheckedTexture", &Script_SetDisabledCheckedTexture },
};

void CSimpleCheckbox::RegisterScriptMethods(lua_State* L) {
    CSimpleButton::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
