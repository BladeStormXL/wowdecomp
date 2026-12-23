#include <cstddef>
#include <cstdint>
#include "engine/ui/widgets/CSimpleMessageScrollFrame.h"
#include "engine/ui/regions/CSimpleFont.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

void CSimpleMessageScrollFrame::CreateScriptMetaTable() {
    CSimpleMessageScrollFrame::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleMessageScrollFrame::RegisterScriptMethods);
}

void CSimpleMessageScrollFrame::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleMessageScrollFrame::s_metatable);
    CSimpleMessageScrollFrame::s_metatable = LUA_NOREF;
}

static int32_t Script_SetFontObject(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetFontObject(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetFont(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetFont(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetFont(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetFont(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetTextColor(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetTextColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetTextColor(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetTextColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetShadowColor(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetShadowColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetShadowColor(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetShadowColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetShadowOffset(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetShadowOffset(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetShadowOffset(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetShadowOffset(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetSpacing(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetSpacing(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetSpacing(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetSpacing(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetJustifyH(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetJustifyH(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetJustifyH(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetJustifyH(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetJustifyV(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetJustifyV(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetJustifyV(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetJustifyV(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetIndentedWordWrap(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_SetIndentedWordWrap(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetIndentedWordWrap(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    CSimpleFont* font = frame->m_font;
    const char* name = frame->GetName();
    return CSimpleFont_GetIndentedWordWrap(name ? name : "<unnamed>", font, L);
}

static int32_t Script_AddMessage(lua_State* L) {
    int32_t extraData = 0;
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (!lua_isstring(L, 2)) {
        const char* name = frame->GetName();
        luaL_error(L, "Usage: %s:AddMessage(\"text\", [r, g, b,] typeID, backFill, accessID, extraData)", name ? name : "<unnamed>");
        return 0;
    }

    const char* text = lua_tolstring(L, 2, nullptr);

    if (!text || !*text) {
        return 0;
    }

    int32_t typeID = 0;
    int32_t accessID = 0;
    CImVector color;
    int32_t addToTop = 0;

    if (lua_isnumber(L, 3) && lua_isnumber(L, 4) && lua_isnumber(L, 5)) {
        FrameScript_GetColorNoAlpha(L, 3, color);

        if (lua_isnumber(L, 6)) {
            typeID = static_cast<int32_t>(lua_tonumber(L, 6));
        }

        if (lua_type(L, 7) == LUA_TBOOLEAN) {
            addToTop = lua_toboolean(L, 7);
        }

        if (lua_isnumber(L, 8)) {
            accessID = static_cast<int32_t>(lua_tonumber(L, 8));
        }

        if (lua_isnumber(L, 9)) {
            extraData = static_cast<int32_t>(lua_tonumber(L, 9));
        }
    } else {
        color = frame->m_font->m_color;

        if (lua_isnumber(L, 3)) {
            typeID = static_cast<int32_t>(lua_tonumber(L, 3));
        }

        if (lua_type(L, 4) == LUA_TBOOLEAN) {
            addToTop = lua_toboolean(L, 4);
        }

        if (lua_isnumber(L, 5)) {
            accessID = static_cast<int32_t>(lua_tonumber(L, 5));
        }

        if (lua_isnumber(L, 6)) {
            extraData = static_cast<int32_t>(lua_tonumber(L, 6));
        }
    }

    frame->AddMessage(text, color, typeID, addToTop, accessID, extraData);
    return 0;
}

static int32_t Script_GetMessageInfo(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (!lua_isnumber(L, 2)) {
        const char* name = frame->GetName();
        luaL_error(L, "Usage: %s:GetMessageInfo(index[, accessID])", name ? name : "<unnamed>");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 2)) - 1;
    int32_t accessID = lua_tointeger(L, 3);
    CSimpleMessageScrollFrameLine* line = frame->GetMessageInfoByAccessID(index, accessID);

    if (!line) {
        const char* name = frame->GetName();
        luaL_error(L, "%s:GetMessageInfo - A line with accessID %d and index %d does not exist.", name ? name : "<unnamed>", accessID, index);
    }

    lua_pushstring(L, line->string);
    lua_pushnumber(L, line->accessID);
    lua_pushnumber(L, line->typeID);
    lua_pushnumber(L, line->extraData);
    return 4;
}

static int32_t Script_RemoveMessagesByAccessID(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (!lua_isnumber(L, 2)) {
        const char* name = frame->GetName();
        luaL_error(L, "Usage: %s:RemoveMessagesByAccessID(accessID)", name ? name : "<unnamed>");
        return 0;
    }

    frame->RemoveLinesByAccessID(lua_tointeger(L, 2));
    return 0;
}

static int32_t Script_ScrollUp(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    frame->ScrollUp();
    return 0;
}

static int32_t Script_ScrollDown(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    frame->ScrollDown();
    return 0;
}

static int32_t Script_PageUp(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    frame->PageUp();
    return 0;
}

static int32_t Script_PageDown(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    frame->PageDown();
    return 0;
}

static int32_t Script_ScrollToTop(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    frame->ScrollToTop();
    return 0;
}

static int32_t Script_ScrollToBottom(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    frame->ScrollToBottom();
    return 0;
}

static int32_t Script_SetScrollOffset(lua_State* L) {
    if (lua_isnumber(L, 2)) {
        CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
        frame->SetScrollOffset(static_cast<int32_t>(lua_tonumber(L, 2)));
    }

    return 0;
}

static int32_t Script_AtTop(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (frame->m_atTop) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_AtBottom(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (frame->m_atBottom) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_UpdateColorByID(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (lua_isnumber(L, 2) && lua_isnumber(L, 3) && lua_isnumber(L, 4) && lua_isnumber(L, 5)) {
        int32_t typeID = static_cast<int32_t>(lua_tonumber(L, 2));
        CImVector color;
        FrameScript_GetColorNoAlpha(L, 3, color);
        frame->UpdateColorByID(typeID, color);
    }

    return 0;
}

static int32_t Script_GetNumMessages(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    int32_t accessID = lua_tointeger(L, 2);
    lua_pushnumber(L, frame->GetNumMessages(accessID));
    return 1;
}

static int32_t Script_GetNumLinesDisplayed(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    lua_pushnumber(L, frame->m_numDisplayed);
    return 1;
}

static int32_t Script_GetCurrentScroll(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    lua_pushnumber(L, frame->GetCurrentScroll());
    return 1;
}

static int32_t Script_GetCurrentLine(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    lua_pushnumber(L, frame->m_currentLine);
    return 1;
}

static int32_t Script_GetMaxLines(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    lua_pushnumber(L, frame->m_maxMessages);
    return 1;
}

static int32_t Script_SetMaxLines(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (lua_isnumber(L, 2)) {
        int32_t maxLines = static_cast<int32_t>(lua_tonumber(L, 2));

        if (maxLines > 0) {
            frame->SetMaxLines(maxLines);
            return 0;
        }
    }

    const char* name = frame->GetName();
    luaL_error(L, "Usage: %s:SetMaxLines(maxLines)", name ? name : "<unnamed>");
    return 0;
}

static int32_t Script_SetFading(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    frame->m_fading = StringToBOOL(L, 2, 1);
    return 0;
}

static int32_t Script_GetFading(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (frame->m_fading) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetTimeVisible(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (lua_isnumber(L, 2)) {
        frame->SetTimeVisible(static_cast<float>(lua_tonumber(L, 2)));
        return 0;
    }

    const char* name = frame->GetName();
    luaL_error(L, "Usage: %s:SetTimeVisible(seconds)", name ? name : "<unnamed>");
    return 0;
}

static int32_t Script_GetTimeVisible(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    lua_pushnumber(L, frame->m_timeVisible);
    return 1;
}

static int32_t Script_SetFadeDuration(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (lua_isnumber(L, 2)) {
        frame->SetFadeDuration(static_cast<float>(lua_tonumber(L, 2)));
        return 0;
    }

    const char* name = frame->GetName();
    luaL_error(L, "Usage: %s:SetFadeDuration(seconds)", name ? name : "<unnamed>");
    return 0;
}

static int32_t Script_GetFadeDuration(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    lua_pushnumber(L, frame->m_fadeDuration);
    return 1;
}

static int32_t Script_Clear(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    frame->Clear();
    return 0;
}

static int32_t Script_SetInsertMode(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (lua_isstring(L, 2)) {
        const char* mode = lua_tolstring(L, 2, nullptr);

        if (!SStrCmpI(mode, "TOP", STORM_MAX_STR)) {
            frame->SetInsertMode(INSERT_AT_TOP);
            return 0;
        }

        if (!SStrCmpI(mode, "BOTTOM", STORM_MAX_STR)) {
            frame->SetInsertMode(INSERT_AT_BOTTOM);
            return 0;
        }
    }

    const char* name = frame->GetName();
    luaL_error(L, "Usage: %s:SetInsertMode(\"TOP\" or \"BOTTOM\")", name ? name : "<unnamed>");
    return 0;
}

static int32_t Script_GetInsertMode(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    const char* mode = nullptr;

    switch (frame->m_insertMode) {
        case INSERT_AT_TOP:
            mode = "TOP";
            break;
        case INSERT_AT_BOTTOM:
            lua_pushstring(L, "BOTTOM");
            return 1;

        default:
            STORM_ASSERT(mode);
            break;
    }

    lua_pushstring(L, mode);
    return 1;
}

static int32_t Script_SetHyperlinksEnabled(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));
    bool enabled = StringToBOOL(L, 2, 1) != 0;

    if (enabled != frame->m_hyperlinksEnabled) {
        frame->m_hyperlinksEnabled = enabled;
        frame->RefreshHyperlinks();
    }

    return 0;
}

static int32_t Script_GetHyperlinksEnabled(lua_State* L) {
    CSimpleMessageScrollFrame* frame = static_cast<CSimpleMessageScrollFrame*>(FrameScript_GetObjectThis(L, CSimpleMessageScrollFrame::GetObjectType()));

    if (frame->m_hyperlinksEnabled) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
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
    { "AddMessage", &Script_AddMessage },
    { "GetMessageInfo", &Script_GetMessageInfo },
    { "RemoveMessagesByAccessID", &Script_RemoveMessagesByAccessID },
    { "ScrollUp", &Script_ScrollUp },
    { "ScrollDown", &Script_ScrollDown },
    { "PageUp", &Script_PageUp },
    { "PageDown", &Script_PageDown },
    { "ScrollToTop", &Script_ScrollToTop },
    { "ScrollToBottom", &Script_ScrollToBottom },
    { "SetScrollOffset", &Script_SetScrollOffset },
    { "AtTop", &Script_AtTop },
    { "AtBottom", &Script_AtBottom },
    { "UpdateColorByID", &Script_UpdateColorByID },
    { "GetNumMessages", &Script_GetNumMessages },
    { "GetNumLinesDisplayed", &Script_GetNumLinesDisplayed },
    { "GetCurrentScroll", &Script_GetCurrentScroll },
    { "GetCurrentLine", &Script_GetCurrentLine },
    { "GetMaxLines", &Script_GetMaxLines },
    { "SetMaxLines", &Script_SetMaxLines },
    { "SetFading", &Script_SetFading },
    { "GetFading", &Script_GetFading },
    { "SetTimeVisible", &Script_SetTimeVisible },
    { "GetTimeVisible", &Script_GetTimeVisible },
    { "SetFadeDuration", &Script_SetFadeDuration },
    { "GetFadeDuration", &Script_GetFadeDuration },
    { "Clear", &Script_Clear },
    { "SetInsertMode", &Script_SetInsertMode },
    { "GetInsertMode", &Script_GetInsertMode },
    { "SetIndentedWordWrap", &Script_SetIndentedWordWrap },
    { "GetIndentedWordWrap", &Script_GetIndentedWordWrap },
    { "SetHyperlinksEnabled", &Script_SetHyperlinksEnabled },
    { "GetHyperlinksEnabled", &Script_GetHyperlinksEnabled },
};

void CSimpleMessageScrollFrame::RegisterScriptMethods(lua_State* L) {
    CSimpleFrame::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
