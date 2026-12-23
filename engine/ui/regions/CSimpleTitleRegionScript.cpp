#include <cstddef>
#include <cstdint>
#include "engine/ui/regions/CSimpleTitleRegion.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

void CSimpleTitleRegion::RegisterScriptMethods(lua_State* L) {
    CScriptRegion::RegisterScriptMethods(L);
}

void CSimpleTitleRegion::CreateScriptMetaTable() {
    CSimpleTitleRegion::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleTitleRegion::RegisterScriptMethods);
}

void CSimpleTitleRegion::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleTitleRegion::s_metatable);
    CSimpleTitleRegion::s_metatable = LUA_NOREF;
}
