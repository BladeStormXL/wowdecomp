#include <cstddef>
#include <cstdint>
#include "engine/ui/widgets/CSimpleMovieFrame.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/xml/LoadXML.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

void CSimpleMovieFrame::CreateScriptMetaTable() {
    CSimpleMovieFrame::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleMovieFrame::RegisterScriptMethods);
}

void CSimpleMovieFrame::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleMovieFrame::s_metatable);
    CSimpleMovieFrame::s_metatable = LUA_NOREF;
}

static int32_t Script_StartMovie(lua_State* L) {
    CSimpleMovieFrame* movieFrame = static_cast<CSimpleMovieFrame*>(FrameScript_GetObjectThis(L, CSimpleMovieFrame::GetObjectType()));

    if (!lua_isstring(L, 2) || !lua_isnumber(L, 3)) {
        const char* name = movieFrame->GetName();
        luaL_error(L, "Usage: %s:StartMovie(\"filename\", volume_0_to_255)", name ? name : "<unnamed>");
        return 0;
    }

    if (movieFrame->StartMovie(lua_tolstring(L, 2, nullptr), lua_tointeger(L, 3))) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_StopMovie(lua_State* L) {
    CSimpleMovieFrame* movieFrame = static_cast<CSimpleMovieFrame*>(FrameScript_GetObjectThis(L, CSimpleMovieFrame::GetObjectType()));

    movieFrame->StopMovie();
    return 0;
}

static int32_t Script_EnableSubtitles(lua_State* L) {
    CSimpleMovieFrame* movieFrame = static_cast<CSimpleMovieFrame*>(FrameScript_GetObjectThis(L, CSimpleMovieFrame::GetObjectType()));

    movieFrame->m_subtitlesEnabled = StringToBOOL(L, 2, 1);
    return 0;
}

static FrameScript_Method s_ScriptMethods[] = {
    { "StartMovie", &Script_StartMovie },
    { "StopMovie", &Script_StopMovie },
    { "EnableSubtitles", &Script_EnableSubtitles },
};

void CSimpleMovieFrame::RegisterScriptMethods(lua_State* L) {
    CSimpleFrame::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
