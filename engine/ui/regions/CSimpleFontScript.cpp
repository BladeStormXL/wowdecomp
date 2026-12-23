#include <cstddef>
#include <cstdint>
#include "engine/ui/regions/CSimpleFont.h"
#include <cmath>
#include "engine/services/Types.h"
#include "engine/base/Coordinate.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/xml/LoadXML.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

static int32_t CSimpleFont_CopyFontObject(const char* name, CSimpleFont* font, lua_State* L) {
    CSimpleFont* source;

    if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        source = static_cast<CSimpleFont*>(lua_touserdata(L, -1));
        lua_settop(L, -2);

        if (!source) {
            luaL_error(L, "%s:CopyFontObject(): Couldn't find 'this' in font object", name);
            return 0;
        }

        if (!source->IsA(CSimpleFont::GetObjectType())) {
            luaL_error(L, "%s:CopyFontObject(): Wrong object type, expected font", name);
            return 0;
        }
    } else {
        if (lua_type(L, 2) != LUA_TSTRING) {
            luaL_error(L, "Usage: %s:CopyFontObject(font or \"font\")", name);
            return 0;
        }

        source = CSimpleFont::GetFont(lua_tolstring(L, 2, nullptr), 0);

        if (!source) {
            luaL_error(L, "%s:CopyFontObject(): Couldn't find font named %s", name, lua_tolstring(L, 2, nullptr));
            return 0;
        }
    }

    *font = *source;

    return 0;
}

static int32_t CSimpleFont_SetAlpha(const char* name, CSimpleFont* font, lua_State* L) {
    if (!lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: %s:SetAlpha(alpha)", name);
        return 0;
    }

    uint8_t alpha = static_cast<uint8_t>(lua_tonumber(L, 2) * 255.0);

    if (alpha != font->m_color.a || !(font->m_flags & FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_COLOR_PRESENT)) {
        font->m_flags |= FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_COLOR_PRESENT | FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_COLOR_UPDATE;
        font->m_color.a = alpha;
    }

    font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_COLOR_UPDATE;
    font->UpdateObjects();

    return 0;
}

static int32_t CSimpleFont_GetAlpha(const char* name, CSimpleFont* font, lua_State* L) {
    lua_pushnumber(L, font->m_color.a * 0.00392156f);

    return 1;
}

int32_t CSimpleFont_SetFontObject(const char* name, CSimpleFont* font, lua_State* L) {
    CSimpleFont* parent = nullptr;

    if (lua_type(L, 2) == LUA_TTABLE) {
        lua_rawgeti(L, 2, 0);
        parent = static_cast<CSimpleFont*>(lua_touserdata(L, -1));
        lua_settop(L, -2);

        if (!parent) {
            luaL_error(L, "%s:SetFontObject(): Couldn't find 'this' in font object", name);
            return 0;
        }

        if (!parent->IsA(CSimpleFont::GetObjectType())) {
            luaL_error(L, "%s:SetFontObject(): Wrong object type, expected font", name);
            return 0;
        }
    } else if (lua_type(L, 2) == LUA_TSTRING) {
        parent = CSimpleFont::GetFont(lua_tolstring(L, 2, nullptr), 0);

        if (!parent) {
            luaL_error(L, "%s:SetFontObject(): Couldn't find font named %s", name, lua_tolstring(L, 2, nullptr));
            return 0;
        }
    } else if (lua_type(L, 2) != LUA_TNIL) {
        luaL_error(L, "Usage: %s:SetFontObject(font or \"font\" or nil)", name);
        return 0;
    }

    for (CSimpleFont* ancestor = parent; ancestor; ancestor = ancestor->m_fontObject) {
        if (ancestor == font) {
            luaL_error(L, "%s:SetFontObject(): Can't create a font object loop", name);
            return 0;
        }
    }

    font->SetFontObject(parent);

    return 0;
}

int32_t CSimpleFont_GetFontObject(const char* name, CSimpleFont* font, lua_State* L) {
    CSimpleFont* parent = font->m_fontObject;

    if (!parent) {
        lua_pushnil(L);
        return 1;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, parent->GetLuaObjectRef());

    return 1;
}

int32_t CSimpleFont_SetFont(const char* name, CSimpleFont* font, lua_State* L) {
    if (!lua_isstring(L, 2) || !lua_isnumber(L, 3)) {
        luaL_error(L, "Usage: %s:SetFont(\"font\", fontHeight [, flags])", name);
        return 0;
    }

    const char* fontName = lua_tolstring(L, 2, nullptr);
    float height = static_cast<float>(lua_tonumber(L, 3));
    float fontHeight = NDCToDDCWidth(height / (CoordinateGetAspectCompensation() * 1024.0f));
    uint32_t fontFlags = 0;

    if (lua_isstring(L, 4)) {
        fontFlags = StringToFontFlags(lua_tolstring(L, 4, nullptr));
    }

    if (font && font->SetFont(fontName, fontHeight, fontFlags)) {
        font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_FONT_UPDATE;
        font->UpdateObjects();
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

int32_t CSimpleFont_GetFont(const char* name, CSimpleFont* font, lua_State* L) {
    lua_pushstring(L, font->m_font.m_str);
    float fontHeight = font->m_fontHeight;
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * fontHeight));
    lua_pushstring(L, FontFlagsToString(font->m_fontFlags));

    return 3;
}

int32_t CSimpleFont_SetTextColor(const char* name, CSimpleFont* font, lua_State* L) {
    CImVector color;
    FrameScript_GetColor(L, 2, color);

    if (*reinterpret_cast<uint32_t*>(&color) != *reinterpret_cast<uint32_t*>(&font->m_color) || !(font->m_flags & FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_COLOR_PRESENT)) {
        font->m_color = color;
        font->m_flags |= FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_COLOR_PRESENT | FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_COLOR_UPDATE;
    }

    font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_COLOR_UPDATE;
    font->UpdateObjects();

    return 0;
}

int32_t CSimpleFont_GetTextColor(const char* name, CSimpleFont* font, lua_State* L) {
    CImVector color = font->m_color;
    lua_pushnumber(L, color.r * 0.00392156f);
    lua_pushnumber(L, color.g * 0.00392156f);
    lua_pushnumber(L, color.b * 0.00392156f);
    lua_pushnumber(L, color.a * 0.00392156f);

    return 4;
}

int32_t CSimpleFont_SetShadowColor(const char* name, CSimpleFont* font, lua_State* L) {
    CImVector color;
    FrameScript_GetColor(L, 2, color);

    if (*reinterpret_cast<uint32_t*>(&color) != *reinterpret_cast<uint32_t*>(&font->m_shadowColor) || !(font->m_flags & FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_SHADOW_PRESENT)) {
        font->m_shadowColor = color;
        font->m_flags |= FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_SHADOW_PRESENT | FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_SHADOW_UPDATE;
    }

    font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_SHADOW_UPDATE;
    font->UpdateObjects();

    return 0;
}

int32_t CSimpleFont_GetShadowColor(const char* name, CSimpleFont* font, lua_State* L) {
    CImVector color = font->m_shadowColor;
    lua_pushnumber(L, color.r * 0.00392156f);
    lua_pushnumber(L, color.g * 0.00392156f);
    lua_pushnumber(L, color.b * 0.00392156f);
    lua_pushnumber(L, color.a * 0.00392156f);

    return 4;
}

int32_t CSimpleFont_SetShadowOffset(const char* name, CSimpleFont* font, lua_State* L) {
    if (!lua_isnumber(L, 2) || !lua_isnumber(L, 3)) {
        luaL_error(L, "Usage: %s:SetShadowOffset(x, y)", name);
        return 0;
    }

    float x = static_cast<float>(lua_tonumber(L, 2));
    float y = static_cast<float>(lua_tonumber(L, 3));

    C2Vector offset;
    offset.x = NDCToDDCWidth(x / (CoordinateGetAspectCompensation() * 1024.0f));
    offset.y = NDCToDDCWidth(y / (CoordinateGetAspectCompensation() * 1024.0f));
    font->SetShadowOffset(offset);

    font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_SHADOW_UPDATE;
    font->UpdateObjects();

    return 0;
}

int32_t CSimpleFont_GetShadowOffset(const char* name, CSimpleFont* font, lua_State* L) {
    float x = font->m_shadowOffset.x;
    float y = font->m_shadowOffset.y;
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * x));
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * y));

    return 2;
}

int32_t CSimpleFont_SetSpacing(const char* name, CSimpleFont* font, lua_State* L) {
    if (lua_isnumber(L, 2)) {
        float value = static_cast<float>(lua_tonumber(L, 2));
        float spacing = NDCToDDCWidth(value / (CoordinateGetAspectCompensation() * 1024.0f));

        if (!(fabsf(spacing - font->m_spacing) < 0.00000023841858f) || !(font->m_flags & FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_SPACING_PRESENT)) {
            font->m_flags |= FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_SPACING_PRESENT | FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_SPACING_UPDATE;
            font->m_spacing = spacing;
        }

        font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_SPACING_UPDATE;
        font->UpdateObjects();
        return 0;
    }

    luaL_error(L, "Usage: %s:SetSpacing(spacing)", name);
    return 0;
}

int32_t CSimpleFont_GetSpacing(const char* name, CSimpleFont* font, lua_State* L) {
    float spacing = font->m_spacing;
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * spacing));

    return 1;
}

int32_t CSimpleFont_GetJustifyH(const char* name, CSimpleFont* font, lua_State* L) {
    lua_pushstring(L, JustifyToString(font->m_styleFlags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_H_MASK));

    return 1;
}

int32_t CSimpleFont_GetJustifyV(const char* name, CSimpleFont* font, lua_State* L) {
    lua_pushstring(L, JustifyToString(font->m_styleFlags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_V_MASK));

    return 1;
}

int32_t CSimpleFont_GetIndentedWordWrap(const char* name, CSimpleFont* font, lua_State* L) {
    if (font->m_styleFlags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_INDENTED) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

int32_t CSimpleFont_SetJustifyH(const char* name, CSimpleFont* font, lua_State* L) {
    uint32_t justify;

    if (!lua_isstring(L, 2) || !StringToJustify(lua_tolstring(L, 2, nullptr), justify)) {
        luaL_error(L, "Usage: %s:SetJustifyH(\"justify\")", name);
        return 0;
    }

    uint32_t styleFlags = (font->m_styleFlags & ~TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_H_MASK) | (justify & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_H_MASK);

    if (styleFlags != font->m_styleFlags || !(font->m_flags & FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_STYLE_PRESENT)) {
        font->m_flags |= FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_STYLE_PRESENT | FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_STYLE_UPDATE;
        font->m_styleFlags = styleFlags;
    }

    font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_STYLE_UPDATE;
    font->UpdateObjects();

    return 0;
}

int32_t CSimpleFont_SetJustifyV(const char* name, CSimpleFont* font, lua_State* L) {
    uint32_t justify;

    if (!lua_isstring(L, 2) || !StringToJustify(lua_tolstring(L, 2, nullptr), justify)) {
        luaL_error(L, "Usage: %s:SetJustifyV(\"justify\")", name);
        return 0;
    }

    uint32_t styleFlags = (font->m_styleFlags & ~TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_V_MASK) | (justify & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_V_MASK);

    if (styleFlags != font->m_styleFlags || !(font->m_flags & FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_STYLE_PRESENT)) {
        font->m_flags |= FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_STYLE_PRESENT | FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_STYLE_UPDATE;
        font->m_styleFlags = styleFlags;
    }

    font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_STYLE_UPDATE;
    font->UpdateObjects();

    return 0;
}

int32_t CSimpleFont_SetIndentedWordWrap(const char* name, CSimpleFont* font, lua_State* L) {
    int32_t indented = StringToBOOL(L, 2, 1);
    uint32_t styleFlags = indented ? font->m_styleFlags | TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_INDENTED : font->m_styleFlags & ~TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_INDENTED;

    if (styleFlags != font->m_styleFlags || !(font->m_flags & FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_STYLE_PRESENT)) {
        font->m_flags |= FONT_ATTRIBUTE_PRESENT_FLAGS::FLAG_STYLE_PRESENT | FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_STYLE_UPDATE;
        font->m_styleFlags = styleFlags;
    }

    font->m_fontableFlags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_STYLE_UPDATE;
    font->UpdateObjects();

    return 0;
}

void CSimpleFont::CreateScriptMetaTable() {
    CSimpleFont::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleFont::RegisterScriptMethods);
}

void CSimpleFont::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleFont::s_metatable);
    CSimpleFont::s_metatable = LUA_NOREF;
}

static int32_t Script_GetObjectType(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    lua_pushstring(L, font->GetObjectTypeName());

    return 1;
}

static int32_t Script_IsObjectType(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));

    if (!lua_isstring(L, 2)) {
        const char* name = font->GetName();
        luaL_error(L, "Usage: %s:IsObjectType(\"TYPE\")", name ? name : "<unnamed>");
        return 0;
    }

    if (font->IsA(lua_tolstring(L, 2, nullptr))) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetName(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    if (name && *name) {
        lua_pushstring(L, name);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetFontObject(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetFontObject(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_CopyFontObject(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_CopyFontObject(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetFont(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetFont(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetFont(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetFont(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetAlpha(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetAlpha(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetAlpha(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetAlpha(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetTextColor(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetTextColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetTextColor(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetTextColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetShadowColor(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetShadowColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetShadowColor(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetShadowColor(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetShadowOffset(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetShadowOffset(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetShadowOffset(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetShadowOffset(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetSpacing(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetSpacing(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetSpacing(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetSpacing(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetJustifyH(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetJustifyH(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetJustifyH(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetJustifyH(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetJustifyV(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetJustifyV(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetJustifyV(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetJustifyV(name ? name : "<unnamed>", font, L);
}

static int32_t Script_SetIndentedWordWrap(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_SetIndentedWordWrap(name ? name : "<unnamed>", font, L);
}

static int32_t Script_GetIndentedWordWrap(lua_State* L) {
    CSimpleFont* font = reinterpret_cast<CSimpleFont*>(FrameScript_GetObjectThis(L, CSimpleFont::GetObjectType()));
    const char* name = font->GetName();

    return CSimpleFont_GetIndentedWordWrap(name ? name : "<unnamed>", font, L);
}

static FrameScript_Method s_ScriptMethods[] = {
    { "GetObjectType", &Script_GetObjectType },
    { "IsObjectType", &Script_IsObjectType },
    { "GetName", &Script_GetName },
    { "SetFontObject", &Script_SetFontObject },
    { "GetFontObject", &Script_GetFontObject },
    { "CopyFontObject", &Script_CopyFontObject },
    { "SetFont", &Script_SetFont },
    { "GetFont", &Script_GetFont },
    { "SetAlpha", &Script_SetAlpha },
    { "GetAlpha", &Script_GetAlpha },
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
};

void CSimpleFont::RegisterScriptMethods(lua_State* L) {
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
