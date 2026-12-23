#include <cstddef>
#include <cstdint>
#include "engine/ui/widgets/CSimpleButton.h"
#include "engine/base/Coordinate.h"
#include "engine/ui/regions/CSimpleFont.h"
#include "engine/ui/frames/CSimpleRender.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

static int32_t StringToButtonState(const char* string, CSimpleButtonState& state) {
    XMLENUMVALUE states[] = {
        { BUTTONSTATE_DISABLED, "DISABLED" },
        { BUTTONSTATE_NORMAL, "NORMAL" },
        { BUTTONSTATE_PUSHED, "PUSHED" },
    };

    for (uint32_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        if (!SStrCmpI(states[i].m_name, string, STORM_MAX_STR)) {
            state = static_cast<CSimpleButtonState>(states[i].m_value);
            return 1;
        }
    }

    return 0;
}

static int32_t SetStateTexture(lua_State* L, CSimpleButtonState state, const char* method) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        CSimpleTexture* texture = static_cast<CSimpleTexture*>(lua_touserdata(L, -1));
        lua_settop(L, -2);

        if (!texture) {
            const char* name = button->GetName();
            luaL_error(L, "%s:%s(): Couldn't find 'this' in texture", name ? name : "<unnamed>", method);
            return 0;
        }

        if (!texture->IsA(CSimpleTexture::GetObjectType())) {
            const char* name = button->GetName();
            luaL_error(L, "%s:%s(): Wrong object type, expected texture", name ? name : "<unnamed>", method);
            return 0;
        }

        button->SetStateTexture(state, texture);
        return 0;
    }

    if (lua_isstring(L, 2)) {
        button->SetStateTexture(state, lua_tolstring(L, 2, nullptr));
        return 0;
    }

    if (lua_type(L, 2) != LUA_TNIL) {
        const char* name = button->GetName();
        luaL_error(L, "Usage: %s:%s(texture or \"texture\" or nil)", name ? name : "<unnamed>", method);
        return 0;
    }

    button->SetStateTexture(state, static_cast<CSimpleTexture*>(nullptr));
    return 0;
}

static int32_t GetStateTexture(lua_State* L, CSimpleButtonState state) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    CSimpleTexture* texture = button->m_stateTextures[state];

    if (!texture) {
        lua_pushnil(L);
        return 1;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, texture->GetLuaObjectRef());
    return 1;
}

static int32_t Script_Enable(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    if (!button->ProtectedFunctionsAllowed()) {
        CSimpleTop::s_instance->NotifyActionBlocked(button);

        return 0;
    }

    button->Enable(1);
    return 0;
}

static int32_t Script_Disable(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    if (!button->ProtectedFunctionsAllowed()) {
        CSimpleTop::s_instance->NotifyActionBlocked(button);

        return 0;
    }

    button->Enable(0);
    return 0;
}

static int32_t Script_IsEnabled(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    lua_pushnumber(L, button->m_state != BUTTONSTATE_DISABLED);
    return 1;
}

static int32_t Script_GetButtonState(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    switch (button->m_state) {
        case BUTTONSTATE_DISABLED:
            lua_pushstring(L, "DISABLED");
            return 1;
        case BUTTONSTATE_NORMAL:
            lua_pushstring(L, "NORMAL");
            return 1;
        case BUTTONSTATE_PUSHED:
            lua_pushstring(L, "PUSHED");
            return 1;
        default:
            lua_pushstring(L, "UNKNOWN");
            return 1;
    }
}

static int32_t Script_SetButtonState(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    CSimpleButtonState state = BUTTONSTATE_DISABLED;

    if (!lua_isstring(L, 2) || !StringToButtonState(lua_tolstring(L, 2, nullptr), state)) {
        const char* name = button->GetName();
        luaL_error(L, "Usage: %s:SetButtonState(\"state\", lock)", name ? name : "<unnamed>");
        return 0;
    }

    button->SetButtonState(state, StringToBOOL(L, 3, 0));
    return 0;
}

static int32_t Script_SetNormalFontObject(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    CSimpleFont* font = nullptr;

    if (lua_type(L, 2) == LUA_TSTRING) {
        font = CSimpleFont::GetFont(lua_tolstring(L, 2, nullptr), 0);
    } else if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        font = static_cast<CSimpleFont*>(lua_touserdata(L, -1));
        lua_settop(L, -2);
    }

    if (!button || !font || !font->IsA(CSimpleFont::GetObjectType())) {
        const char* name = button->GetName();
        luaL_error(L, "Usage: %s:SetNormalFontObject(\"fontname\" or fontObject)", name ? name : "<unnamed>");
        return 0;
    }

    button->m_normalFont = font;
    button->UpdateTextState(button->m_state);
    return 0;
}

static int32_t Script_GetNormalFontObject(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    if (!button || !button->m_normalFont) {
        return 0;
    }

    const char* name = button->GetName();
    return CSimpleFont_GetFontObject(name ? name : "<unnamed>", button->m_normalFont, L);
}

static int32_t Script_SetDisabledFontObject(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    CSimpleFont* font = nullptr;

    if (lua_type(L, 2) == LUA_TSTRING) {
        font = CSimpleFont::GetFont(lua_tolstring(L, 2, nullptr), 0);
    } else if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        font = static_cast<CSimpleFont*>(lua_touserdata(L, -1));
        lua_settop(L, -2);
    }

    if (!button || !font || !font->IsA(CSimpleFont::GetObjectType())) {
        const char* name = button->GetName();
        luaL_error(L, "Usage: %s:SetDisabledFontObject(\"fontname\")", name ? name : "<unnamed>");
        return 0;
    }

    button->m_disabledFont = font;
    button->UpdateTextState(button->m_state);
    return 0;
}

static int32_t Script_GetDisabledFontObject(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    if (!button || !button->m_disabledFont) {
        return 0;
    }

    const char* name = button->GetName();
    return CSimpleFont_GetFontObject(name ? name : "<unnamed>", button->m_disabledFont, L);
}

static int32_t Script_SetHighlightFontObject(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    CSimpleFont* font = nullptr;

    if (lua_type(L, 2) == LUA_TSTRING) {
        font = CSimpleFont::GetFont(lua_tolstring(L, 2, nullptr), 0);
    } else if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        font = static_cast<CSimpleFont*>(lua_touserdata(L, -1));
        lua_settop(L, -2);
    }

    if (!button || !font || !font->IsA(CSimpleFont::GetObjectType())) {
        const char* name = button->GetName();
        luaL_error(L, "Usage: %s:SetHighlightFontObject(\"fontname\")", name ? name : "<unnamed>");
        return 0;
    }

    button->m_highlightFont = font;
    button->UpdateTextState(button->m_state);
    return 0;
}

static int32_t Script_GetHighlightFontObject(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    if (!button || !button->m_highlightFont) {
        return 0;
    }

    const char* name = button->GetName();
    return CSimpleFont_GetFontObject(name ? name : "<unnamed>", button->m_highlightFont, L);
}

static int32_t Script_SetFontString(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        CSimpleFontString* fontString = static_cast<CSimpleFontString*>(lua_touserdata(L, -1));
        lua_settop(L, -2);

        if (!fontString) {
            const char* name = button->GetName();
            luaL_error(L, "%s:SetFontString(): Couldn't find 'this' in fontstring", name ? name : "<unnamed>");
            return 0;
        }

        if (!fontString->IsA(CSimpleFontString::GetObjectType())) {
            const char* name = button->GetName();
            luaL_error(L, "%s:SetFontString(): Wrong object type, expected fontstring", name ? name : "<unnamed>");
            return 0;
        }

        button->SetFontString(fontString);
        return 0;
    }

    const char* name = button->GetName();
    luaL_error(L, "Usage: %s:SetFontString(fontstring)", name ? name : "<unnamed>");
    return 0;
}

static int32_t Script_GetFontString(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    CSimpleFontString* fontString = button->m_fontString;

    if (!fontString) {
        lua_pushnil(L);
        return 1;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, fontString->GetLuaObjectRef());
    return 1;
}

static int32_t Script_SetText(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    button->SetText(lua_tolstring(L, 2, nullptr));
    return 0;
}

static int32_t Script_SetFormattedText(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    char buffer[4096];

    button->SetText(FrameScript_Sprintf(L, 2, buffer, sizeof(buffer)));
    return 0;
}

static int32_t Script_GetText(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    const char* text = nullptr;

    if (button->m_fontString && button->m_fontString->m_text && *button->m_fontString->m_text) {
        text = button->m_fontString->m_text;
    }

    lua_pushstring(L, text);
    return 1;
}

static int32_t Script_SetNormalTexture(lua_State* L) {
    return SetStateTexture(L, BUTTONSTATE_NORMAL, "SetNormalTexture");
}

static int32_t Script_GetNormalTexture(lua_State* L) {
    return GetStateTexture(L, BUTTONSTATE_NORMAL);
}

static int32_t Script_SetPushedTexture(lua_State* L) {
    return SetStateTexture(L, BUTTONSTATE_PUSHED, "SetPushedTexture");
}

static int32_t Script_GetPushedTexture(lua_State* L) {
    return GetStateTexture(L, BUTTONSTATE_PUSHED);
}

static int32_t Script_SetDisabledTexture(lua_State* L) {
    return SetStateTexture(L, BUTTONSTATE_DISABLED, "SetDisabledTexture");
}

static int32_t Script_GetDisabledTexture(lua_State* L) {
    return GetStateTexture(L, BUTTONSTATE_DISABLED);
}

static int32_t Script_SetHighlightTexture(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    EGxBlend blend = GxBlend_Add;

    if (lua_isstring(L, 3)) {
        StringToBlendMode(lua_tolstring(L, 3, nullptr), blend);
    }

    if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        CSimpleTexture* texture = static_cast<CSimpleTexture*>(lua_touserdata(L, -1));
        lua_settop(L, -2);

        if (!texture) {
            const char* name = button->GetName();
            luaL_error(L, "%s:SetHighlightTexture(): Couldn't find 'this' in texture", name ? name : "<unnamed>");
            return 0;
        }

        if (!texture->IsA(CSimpleTexture::GetObjectType())) {
            const char* name = button->GetName();
            luaL_error(L, "%s:SetHighlightTexture(): Wrong object type, expected texture", name ? name : "<unnamed>");
            return 0;
        }

        button->SetHighlight(texture, blend);
        return 0;
    }

    if (lua_isstring(L, 2)) {
        button->SetHighlight(lua_tolstring(L, 2, nullptr), blend);
        return 0;
    }

    if (lua_type(L, 2) != LUA_TNIL) {
        const char* name = button->GetName();
        luaL_error(L, "Usage: %s:SetHighlightTexture(texture or \"texture\" or nil [, \"blendmode\")", name ? name : "<unnamed>");
        return 0;
    }

    button->SetHighlight(static_cast<CSimpleTexture*>(nullptr), GxBlend_Add);
    return 0;
}

static int32_t Script_GetHighlightTexture(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    CSimpleTexture* texture = button->m_highlightTexture;

    if (!texture) {
        lua_pushnil(L);
        return 1;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, texture->GetLuaObjectRef());
    return 1;
}

static int32_t Script_SetPushedTextOffset(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    if (!lua_isnumber(L, 2) || !lua_isnumber(L, 3)) {
        const char* name = button->GetName();
        luaL_error(L, "Usage: %s:SetPushedTextOffset(x, y)", name ? name : "<unnamed>");
        return 0;
    }

    float x = lua_tonumber(L, 2);
    x = NDCToDDCWidth(x / (CoordinateGetAspectCompensation() * 1024.0f));
    float y = lua_tonumber(L, 3);
    y = NDCToDDCWidth(y / (CoordinateGetAspectCompensation() * 1024.0f));

    button->m_pushedTextOffset.x = x;
    button->m_pushedTextOffset.y = y;
    return 0;
}

static int32_t Script_GetPushedTextOffset(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    float x = button->m_pushedTextOffset.x;
    float y = button->m_pushedTextOffset.y;

    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * x));
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * y));
    return 2;
}

static int32_t Script_GetTextWidth(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    float width = button->m_fontString ? button->m_fontString->GetWidth() : 0.0f;

    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * width));
    return 1;
}

static int32_t Script_GetTextHeight(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    float height = button->m_fontString ? button->m_fontString->GetHeight() : 0.0f;

    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * height));
    return 1;
}

static int32_t Script_RegisterForClicks(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    uint64_t action = 0;

    for (int32_t i = 2; lua_isstring(L, i); i++) {
        action |= MouseButtonStringToBitmask(lua_tolstring(L, i, nullptr));
    }

    button->SetClickAction(action);
    return 0;
}

static int32_t Script_Click(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));
    const char* btn = "LeftButton";

    if (lua_isstring(L, 2)) {
        btn = lua_tolstring(L, 2, nullptr);
    }

    button->OnClick(btn, StringToBOOL(L, 3, 0));
    return 0;
}

static int32_t Script_LockHighlight(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    button->LockHighlight(1);
    return 0;
}

static int32_t Script_UnlockHighlight(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    button->LockHighlight(0);
    return 0;
}

static int32_t Script_GetMotionScriptsWhileDisabled(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    lua_pushboolean(L, button->GetMotionScriptsWhileDisabled());
    return 1;
}

static int32_t Script_SetMotionScriptsWhileDisabled(lua_State* L) {
    CSimpleButton* button = static_cast<CSimpleButton*>(FrameScript_GetObjectThis(L, CSimpleButton::GetObjectType()));

    button->SetMotionScriptsWhileDisabled(StringToBOOL(L, 2, 0));
    return 0;
}

void CSimpleButton::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleButton::s_metatable);
    CSimpleButton::s_metatable = LUA_NOREF;
}

void CSimpleButton::CreateScriptMetaTable() {
    CSimpleButton::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleButton::RegisterScriptMethods);
}

static FrameScript_Method s_ScriptMethods[] = {
    { "Enable", &Script_Enable },
    { "Disable", &Script_Disable },
    { "IsEnabled", &Script_IsEnabled },
    { "GetButtonState", &Script_GetButtonState },
    { "SetButtonState", &Script_SetButtonState },
    { "SetNormalFontObject", &Script_SetNormalFontObject },
    { "GetNormalFontObject", &Script_GetNormalFontObject },
    { "SetDisabledFontObject", &Script_SetDisabledFontObject },
    { "GetDisabledFontObject", &Script_GetDisabledFontObject },
    { "SetHighlightFontObject", &Script_SetHighlightFontObject },
    { "GetHighlightFontObject", &Script_GetHighlightFontObject },
    { "SetFontString", &Script_SetFontString },
    { "GetFontString", &Script_GetFontString },
    { "SetText", &Script_SetText },
    { "SetFormattedText", &Script_SetFormattedText },
    { "GetText", &Script_GetText },
    { "SetNormalTexture", &Script_SetNormalTexture },
    { "GetNormalTexture", &Script_GetNormalTexture },
    { "SetPushedTexture", &Script_SetPushedTexture },
    { "GetPushedTexture", &Script_GetPushedTexture },
    { "SetDisabledTexture", &Script_SetDisabledTexture },
    { "GetDisabledTexture", &Script_GetDisabledTexture },
    { "SetHighlightTexture", &Script_SetHighlightTexture },
    { "GetHighlightTexture", &Script_GetHighlightTexture },
    { "SetPushedTextOffset", &Script_SetPushedTextOffset },
    { "GetPushedTextOffset", &Script_GetPushedTextOffset },
    { "GetTextWidth", &Script_GetTextWidth },
    { "GetTextHeight", &Script_GetTextHeight },
    { "RegisterForClicks", &Script_RegisterForClicks },
    { "Click", &Script_Click },
    { "LockHighlight", &Script_LockHighlight },
    { "UnlockHighlight", &Script_UnlockHighlight },
    { "GetMotionScriptsWhileDisabled", &Script_GetMotionScriptsWhileDisabled },
    { "SetMotionScriptsWhileDisabled", &Script_SetMotionScriptsWhileDisabled },
};

void CSimpleButton::RegisterScriptMethods(lua_State* L) {
    CSimpleFrame::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
