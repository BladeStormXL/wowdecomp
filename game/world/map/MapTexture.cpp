#include "game/world/map/CMap.h"
#include "engine/base/Status.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "game/world/map/MapLoad.h"

// VERIFY: 6db55b9e manual
// OFFSET: 0x007D9990
HTEXTURE CMap::LoadTexture(const char* fileName) {
    CStatus status;
    HTEXTURE texture = TextureCreate(fileName, CGxTexFlags(GxTex_LinearMipLinear, 1, 1, 0, 0, 0, 1), &status, 0);
    SysMsgAdd(&status);

    if (!texture) {
        DebugLog("Failed to load texture: %s\n", fileName);
    }

    return texture;
}
