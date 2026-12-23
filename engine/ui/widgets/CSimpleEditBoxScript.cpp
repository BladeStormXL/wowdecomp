#include <cstddef>
#include <cstdint>
#include "engine/ui/widgets/CSimpleEditBox.h"
#include "engine/base/Coordinate.h"
#include "engine/ui/regions/CSimpleFont.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

static int32_t Script_SetFontObject(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetFontObject(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetFont(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetFont(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetFont(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetFont(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetTextColor(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetTextColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetTextColor(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetTextColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetShadowColor(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetShadowColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetShadowColor(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetShadowColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetShadowOffset(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetShadowOffset(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetShadowOffset(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetShadowOffset(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetSpacing(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetSpacing(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetSpacing(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetSpacing(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetJustifyH(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetJustifyH(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetJustifyH(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetJustifyH(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetJustifyV(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetJustifyV(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetJustifyV(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetJustifyV(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetIndentedWordWrap(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_SetIndentedWordWrap(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetIndentedWordWrap(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleFont* font = editBox->m_font;
    const char* name = editBox->GetName();
    return CSimpleFont_GetIndentedWordWrap(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetAutoFocus(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    editBox->SetAutoFocus(StringToBOOL(L, 2, 1));
    return 0;
}

static int32_t Script_IsAutoFocus(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->HasEditBoxFlag(EDITBOX_FLAGS::EDITBOX_AUTO_FOCUS)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetCountInvisibleLetters(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    editBox->SetCountInvisibleLetters(StringToBOOL(L, 2, 1));
    return 0;
}

static int32_t Script_IsCountInvisibleLetters(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->HasEditBoxFlag(EDITBOX_FLAGS::EDITBOX_COUNT_INVISIBLE_LETTERS)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetMultiLine(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    editBox->SetMultiLine(StringToBOOL(L, 2, 1));
    return 0;
}

static int32_t Script_IsMultiLine(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->IsMultiLine()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetNumeric(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    editBox->SetNumeric(StringToBOOL(L, 2, 1));
    return 0;
}

static int32_t Script_IsNumeric(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->HasEditBoxFlag(EDITBOX_FLAGS::EDITBOX_NUMERIC)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetPassword(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    editBox->SetPassword(StringToBOOL(L, 2, 1));
    return 0;
}

static int32_t Script_IsPassword(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->IsPassword()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetBlinkSpeed(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (!lua_isnumber(L, 2)) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:SetBlinkSpeed(speed)", name ? name : "<unnamed>");
        return 0;
    }

    editBox->m_cursorBlinkSpeed = lua_tonumber(L, 2);
    return 0;
}

static int32_t Script_GetBlinkSpeed(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    lua_pushnumber(L, editBox->m_cursorBlinkSpeed);
    return 1;
}

static int32_t Script_Insert(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (lua_isstring(L, 2)) {
        const char* taint = lua_tainted;
        editBox->Insert(lua_tolstring(L, 2, nullptr), taint, 1, 0, 0);
    }

    return 0;
}

static int32_t Script_SetText(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (!lua_isstring(L, 2)) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:SetText(\"text\")", name ? name : "<unnamed>");
        return 0;
    }

    const char* taint = lua_tainted;
    editBox->SetText(lua_tolstring(L, 2, nullptr), taint);
    return 0;
}

static int32_t Script_GetText(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->m_textTaint && lua_taintexpected && !lua_taintedclosure) {
        lua_tainted = editBox->m_textTaint;
    }

    lua_pushstring(L, editBox->m_text);
    return 1;
}

static int32_t Script_SetNumber(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (!lua_isstring(L, 2)) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:SetNumber(number)", name ? name : "<unnamed>");
        return 0;
    }

    const char* taint = lua_tainted;
    editBox->SetText(lua_tolstring(L, 2, nullptr), taint);
    return 0;
}

static int32_t Script_GetNumber(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->m_textTaint && lua_taintexpected && !lua_taintedclosure) {
        lua_tainted = editBox->m_textTaint;
    }

    lua_pushnumber(L, SStrToFloat(editBox->m_text));
    return 1;
}

static int32_t Script_HighlightText(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    int32_t start = 0;

    if (lua_isnumber(L, 2)) {
        start = static_cast<int32_t>(lua_tonumber(L, 2));
    }

    int32_t end = -1;

    if (lua_isnumber(L, 3)) {
        end = static_cast<int32_t>(lua_tonumber(L, 3));
    }

    editBox->HighlightText(start, end);
    return 0;
}

static int32_t Script_AddHistoryLine(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (lua_gettop(L) != 2) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:AddHistoryLine(\"text\")", name ? name : "<unnamed>");
        return 0;
    }

    const char* taint = lua_tainted;
    editBox->AddHistoryLine(lua_tolstring(L, 2, nullptr), taint);
    return 0;
}

static int32_t Script_ClearHistory(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    editBox->ClearHistory();
    return 0;
}

static int32_t Script_SetTextInsets(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (!lua_isnumber(L, 2) || !lua_isnumber(L, 3) || !lua_isnumber(L, 4) || !lua_isnumber(L, 5)) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:SetTextInsets(l, r, t, b)", name ? name : "<unnamed>");
        return 0;
    }

    float bottom = lua_tonumber(L, 5);
    float top = lua_tonumber(L, 4);
    float right = lua_tonumber(L, 3);
    float left = lua_tonumber(L, 2);
    float ddcBottom = NDCToDDCWidth(bottom / (CoordinateGetAspectCompensation() * 1024.0f));
    float ddcTop = NDCToDDCWidth(top / (CoordinateGetAspectCompensation() * 1024.0f));
    float ddcRight = NDCToDDCWidth(right / (CoordinateGetAspectCompensation() * 1024.0f));
    float ddcLeft = NDCToDDCWidth(left / (CoordinateGetAspectCompensation() * 1024.0f));
    editBox->SetEditTextInsets(ddcLeft, ddcRight, ddcTop, ddcBottom);
    return 0;
}

static int32_t Script_GetTextInsets(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    float left;
    float right;
    float top;
    float bottom;
    editBox->GetEditTextInsets(left, right, top, bottom);
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * left));
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * right));
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * top));
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * bottom));
    return 4;
}

static int32_t Script_SetFocus(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleEditBox::SetKeyboardFocus(editBox);
    return 0;
}

static int32_t Script_ClearFocus(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    CSimpleEditBox::ClearKeyboardFocus(editBox, true);
    return 0;
}

static int32_t Script_HasFocus(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    lua_pushboolean(L, editBox == CSimpleEditBox::GetCurrentFocus());
    return 1;
}

static int32_t Script_SetMaxBytes(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (lua_gettop(L) != 2) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:SetMaxBytes(max)", name ? name : "<unnamed>");
        return 0;
    }

    int32_t maxBytes = static_cast<int32_t>(lua_tonumber(L, 2));
    editBox->m_textLengthMax = maxBytes <= 0 ? -1 : maxBytes - 1;
    return 0;
}

static int32_t Script_GetMaxBytes(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    lua_pushnumber(L, editBox->m_textLengthMax + 1);
    return 1;
}

static int32_t Script_SetMaxLetters(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (lua_gettop(L) != 2) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:SetMaxLetters(max)", name ? name : "<unnamed>");
        return 0;
    }

    editBox->m_textLettersMax = static_cast<int32_t>(lua_tonumber(L, 2));
    return 0;
}

static int32_t Script_GetMaxLetters(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    lua_pushnumber(L, editBox->m_textLettersMax);
    return 1;
}

static int32_t Script_GetNumLetters(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    int32_t letters = editBox->HasEditBoxFlag(EDITBOX_FLAGS::EDITBOX_COUNT_INVISIBLE_LETTERS) ? SStrLenUTF8(editBox->m_text) : editBox->GetLenToNum(0, editBox->m_textLength);
    lua_pushnumber(L, letters);
    return 1;
}

static int32_t Script_GetHistoryLines(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    lua_pushnumber(L, editBox->m_historyLines);
    return 1;
}

static int32_t Script_SetHistoryLines(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    int32_t lines;

    if (!lua_isnumber(L, 2) || (lines = static_cast<int32_t>(lua_tonumber(L, 2))) <= 0) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:SetHistoryLines(numLines)", name ? name : "<unnamed>");
        return 0;
    }

    editBox->SetHistoryLines(lines);
    return 0;
}

static int32_t Script_GetInputLanguage(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    lua_pushstring(L, editBox->GetInputLanguageString());
    return 1;
}

static int32_t Script_ToggleInputLanguage(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    editBox->ToggleInputLanguage();
    return 0;
}

static int32_t Script_SetAltArrowKeyMode(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    editBox->SetAltArrowKeyMode(StringToBOOL(L, 2, 1));
    return 0;
}

static int32_t Script_GetAltArrowKeyMode(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->HasEditBoxFlag(EDITBOX_FLAGS::EDITBOX_ALT_ARROW_KEY_MODE)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_IsInIMECompositionMode(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (editBox->m_imeComposition) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetCursorPosition(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    if (!lua_isnumber(L, 2)) {
        const char* name = editBox->GetName();
        luaL_error(L, "Usage: %s:SetCursorPosition(position)", name ? name : "<unnamed>");
        return 0;
    }

    editBox->SetCursorPosition(static_cast<int32_t>(lua_tonumber(L, 2)));
    return 0;
}

static int32_t Script_GetCursorPosition(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    lua_pushnumber(L, editBox->GetCursorPosition());
    return 1;
}

static int32_t Script_GetUTF8CursorPosition(lua_State* L) {
    CSimpleEditBox* editBox = static_cast<CSimpleEditBox*>(FrameScript_GetObjectThis(L, CSimpleEditBox::GetObjectType()));
    lua_pushnumber(L, SStrLenUTF8(editBox->m_text, editBox->GetCursorPosition()));
    return 1;
}

void CSimpleEditBox::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleEditBox::s_metatable);
    CSimpleEditBox::s_metatable = LUA_NOREF;
}

void CSimpleEditBox::CreateScriptMetaTable() {
    CSimpleEditBox::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleEditBox::RegisterScriptMethods);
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
    { "SetAutoFocus", &Script_SetAutoFocus },
    { "IsAutoFocus", &Script_IsAutoFocus },
    { "SetCountInvisibleLetters", &Script_SetCountInvisibleLetters },
    { "IsCountInvisibleLetters", &Script_IsCountInvisibleLetters },
    { "SetMultiLine", &Script_SetMultiLine },
    { "IsMultiLine", &Script_IsMultiLine },
    { "SetNumeric", &Script_SetNumeric },
    { "IsNumeric", &Script_IsNumeric },
    { "SetPassword", &Script_SetPassword },
    { "IsPassword", &Script_IsPassword },
    { "SetBlinkSpeed", &Script_SetBlinkSpeed },
    { "GetBlinkSpeed", &Script_GetBlinkSpeed },
    { "Insert", &Script_Insert },
    { "SetText", &Script_SetText },
    { "GetText", &Script_GetText },
    { "SetNumber", &Script_SetNumber },
    { "GetNumber", &Script_GetNumber },
    { "HighlightText", &Script_HighlightText },
    { "AddHistoryLine", &Script_AddHistoryLine },
    { "ClearHistory", &Script_ClearHistory },
    { "SetTextInsets", &Script_SetTextInsets },
    { "GetTextInsets", &Script_GetTextInsets },
    { "SetFocus", &Script_SetFocus },
    { "ClearFocus", &Script_ClearFocus },
    { "HasFocus", &Script_HasFocus },
    { "SetMaxBytes", &Script_SetMaxBytes },
    { "GetMaxBytes", &Script_GetMaxBytes },
    { "SetMaxLetters", &Script_SetMaxLetters },
    { "GetMaxLetters", &Script_GetMaxLetters },
    { "GetNumLetters", &Script_GetNumLetters },
    { "GetHistoryLines", &Script_GetHistoryLines },
    { "SetHistoryLines", &Script_SetHistoryLines },
    { "GetInputLanguage", &Script_GetInputLanguage },
    { "ToggleInputLanguage", &Script_ToggleInputLanguage },
    { "SetAltArrowKeyMode", &Script_SetAltArrowKeyMode },
    { "GetAltArrowKeyMode", &Script_GetAltArrowKeyMode },
    { "IsInIMECompositionMode", &Script_IsInIMECompositionMode },
    { "SetCursorPosition", &Script_SetCursorPosition },
    { "GetCursorPosition", &Script_GetCursorPosition },
    { "GetUTF8CursorPosition", &Script_GetUTF8CursorPosition },
};

void CSimpleEditBox::RegisterScriptMethods(lua_State* L) {
    CSimpleFrame::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
