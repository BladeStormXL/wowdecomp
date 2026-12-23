#include <cstddef>
#include <cstdint>
#include "engine/ui/regions/CSimpleTitleRegion.h"
#include "third-party/lua-5.1/src/lauxlib.h"

int32_t CSimpleTitleRegion::s_metatable = LUA_NOREF;

int32_t CSimpleTitleRegion::GetScriptMetaTable() {
    return CSimpleTitleRegion::s_metatable;
}
