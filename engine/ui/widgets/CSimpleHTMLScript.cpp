#include <cstddef>
#include <cstdint>
#include "engine/ui/widgets/CSimpleHTML.h"
#include "engine/ui/regions/CSimpleFont.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

static HTML_TEXT_TYPE ReadHtmlTextType(lua_State* L) {
    if (lua_type(L, 2) != LUA_TSTRING) {
        return HTML_TEXT_NORMAL;
    }

    const char* style = lua_tolstring(L, 2, nullptr);

    if (!SStrCmpI(style, "P", STORM_MAX_STR)) {
        lua_remove(L, 2);
        return HTML_TEXT_NORMAL;
    }

    if (!SStrCmpI(style, "H1", STORM_MAX_STR)) {
        lua_remove(L, 2);
        return HTML_TEXT_HEADER1;
    }

    if (!SStrCmpI(style, "H2", STORM_MAX_STR)) {
        lua_remove(L, 2);
        return HTML_TEXT_HEADER2;
    }

    if (!SStrCmpI(style, "H3", STORM_MAX_STR)) {
        lua_remove(L, 2);
        return HTML_TEXT_HEADER3;
    }

    return HTML_TEXT_NORMAL;
}

static int32_t Script_SetFontObject(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetFontObject(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetFont(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetFont(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetFont(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetFont(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetTextColor(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetTextColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetTextColor(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetTextColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetShadowColor(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetShadowColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetShadowColor(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetShadowColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetShadowOffset(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetShadowOffset(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetShadowOffset(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetShadowOffset(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetSpacing(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetSpacing(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetSpacing(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetSpacing(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetJustifyH(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetJustifyH(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetJustifyH(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetJustifyH(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetJustifyV(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetJustifyV(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetJustifyV(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetJustifyV(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetIndentedWordWrap(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_SetIndentedWordWrap(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetIndentedWordWrap(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    CSimpleFont* font = html->m_fonts[ReadHtmlTextType(L)];
    const char* name = html->GetName();
    return CSimpleFont_GetIndentedWordWrap(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetText(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));

    html->SetText(lua_tolstring(L, 2, nullptr), nullptr);
    return 0;
}

static int32_t Script_SetHyperlinkFormat(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));

    if (lua_isstring(L, 2)) {
        html->SetHyperlinkFormat(lua_tolstring(L, 2, nullptr));
        return 0;
    }

    const char* name = html->GetName();
    luaL_error(L, "Usage: %s:SetHyperlinkFormat(\"format\")", name ? name : "<unnamed>");
    return 0;
}

static int32_t Script_GetHyperlinkFormat(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));

    lua_pushstring(L, html->m_hyperlinkFormat);
    return 1;
}

static int32_t Script_SetHyperlinksEnabled(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));
    bool enabled = StringToBOOL(L, 2, 1) != 0;

    if (enabled != html->m_hyperlinksEnabled) {
        html->m_hyperlinksEnabled = enabled;
        html->RefreshHyperlinks();
    }

    return 0;
}

static int32_t Script_GetHyperlinksEnabled(lua_State* L) {
    CSimpleHTML* html = static_cast<CSimpleHTML*>(FrameScript_GetObjectThis(L, CSimpleHTML::GetObjectType()));

    if (html->m_hyperlinksEnabled) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

void CSimpleHTML::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleHTML::s_metatable);
    CSimpleHTML::s_metatable = LUA_NOREF;
}

void CSimpleHTML::CreateScriptMetaTable() {
    CSimpleHTML::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleHTML::RegisterScriptMethods);
}

static FrameScript_Method s_ScriptMethods[] = {
    { "SetFontObject", &Script_SetFontObject },
    { "GetFontObject", &Script_GetFontObject },
    { "SetFont", &Script_SetFont },
    { "GetFont", &Script_GetFont },
    { "SetTextColor", &Script_SetTextColor },
    { "GetTextColor", &Script_GetTextColor },
    { "SetShadowColor", &Script_SetShadowColor },
    { "GetShadowColor", &Script_GetShadowColor },
    { "SetShadowOffset", &Script_SetShadowOffset },
    { "GetShadowOffset", &Script_GetShadowOffset },
    { "SetSpacing", &Script_SetSpacing },
    { "GetSpacing", &Script_GetSpacing },
    { "SetJustifyH", &Script_SetJustifyH },
    { "GetJustifyH", &Script_GetJustifyH },
    { "SetJustifyV", &Script_SetJustifyV },
    { "GetJustifyV", &Script_GetJustifyV },
    { "SetIndentedWordWrap", &Script_SetIndentedWordWrap },
    { "GetIndentedWordWrap", &Script_GetIndentedWordWrap },
    { "SetText", &Script_SetText },
    { "SetHyperlinkFormat", &Script_SetHyperlinkFormat },
    { "GetHyperlinkFormat", &Script_GetHyperlinkFormat },
    { "SetHyperlinksEnabled", &Script_SetHyperlinksEnabled },
    { "GetHyperlinksEnabled", &Script_GetHyperlinksEnabled },
};

void CSimpleHTML::RegisterScriptMethods(lua_State* L) {
    CSimpleFrame::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
