#include <cstddef>
#include <cstdint>
#include "engine/ui/regions/CSimpleTitleRegion.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

// VERIFY: 4bf7234b auto
// OFFSET: 0x0049E500
void CSimpleTitleRegion::RegisterScriptMethods(lua_State* L) {
    CScriptRegion::RegisterScriptMethods(L);
}

// VERIFY: d444bd47 auto
// OFFSET: 0x0049E590
void CSimpleTitleRegion::CreateScriptMetaTable() {
    CSimpleTitleRegion::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CSimpleTitleRegion::RegisterScriptMethods);
}

// VERIFY: 85597986 auto
// OFFSET: 0x0049E510
void CSimpleTitleRegion::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CSimpleTitleRegion::s_metatable);
    CSimpleTitleRegion::s_metatable = LUA_NOREF;
}
