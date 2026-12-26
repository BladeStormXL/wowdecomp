#include "game/ui/model-frames/TabardModelFrame.h"
#include <new>
#include <typeinfo>
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/models/M2Model.h"
#include "engine/graphics/camera/Camera.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"
#include <cstdlib>
#include "engine/platform/TimeManager.h"
#include "engine/math/crandom.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/GuildStats.h"
#include "engine/math/C3Vector.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/PlayerGuild.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/players/Player.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/ui/framework/GameUI.h"
#include <cstdint>
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/graphics/images/blp.h"
#include "engine/base/Handle.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/graphics/textures/Texture.h"
#include "game/entities/appearance/Types.h"

const char* CGTabardModelFrame::s_objectTypeName = "TabardModel";

int32_t CGTabardModelFrame::s_metatable = LUA_NOREF;

int32_t CGTabardModelFrame::s_objectType;

CDataAllocator CGTabardModelFrame::s_TabardModelHeap(sizeof(CGTabardModelFrame), 1);

void CGTabardModelFrame::operator delete(void* ptr) {
    if (ptr) {
        CGTabardModelFrame::s_TabardModelHeap.PutData(ptr, nullptr, 0);
    }
}

int32_t CGTabardModelFrame::GetObjectType() {
    if (!CGTabardModelFrame::s_objectType) {
        CGTabardModelFrame::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CGTabardModelFrame::s_objectType;
}

CSimpleFrame* CGTabardModelFrame::Create(CSimpleFrame* parent) {
    STORM_ASSERT_FATAL(sizeof(CGTabardModelFrame) <= CGTabardModelFrame::s_TabardModelHeap.m_bytesPerData);

    void* data = CGTabardModelFrame::s_TabardModelHeap.GetData(0, typeid(CGTabardModelFrame).name(), SLOG_OBJECT);
    return data ? new (data) CGTabardModelFrame(parent) : nullptr;
}

CGTabardModelFrame::CGTabardModelFrame(CSimpleFrame* parent) : CGCharacterModelBase(parent) {
}

const char* CGTabardModelFrame::GetObjectTypeName() {
    return CGTabardModelFrame::s_objectTypeName;
}

int32_t CGTabardModelFrame::GetScriptMetaTable() {
    return CGTabardModelFrame::s_metatable;
}

CGTabardModelFrame::~CGTabardModelFrame() = default;

bool CGTabardModelFrame::IsA(int32_t type) {
    return type == CGTabardModelFrame::s_objectType || type == CGCharacterModelBase::s_objectType || type == CSimpleModel::s_objectType || type == CSimpleFrame::s_objectType || type == CScriptRegion::s_objectType || type == CScriptObject::s_objectType;
}

bool CGTabardModelFrame::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CGTabardModelFrame::s_objectTypeName, STORM_MAX_STR) || CGCharacterModelBase::IsA(typeName);
}

void EmblemTextureUpdate(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    if (command == GxTex_Latch) {
        texelStrideInBytes = 4 * width;
        texels = static_cast<TSGrowableArray<CImVector>*>(userArg)->m_data;
    }
}

void CGTabardModelFrame::ApplyGuildColorFromPlayer() {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && player.State().m_appearance->m_characterComponent) {
        player.State().m_appearance->m_characterComponent->ApplyGuildColor(this->m_variations[0], this->m_variations[1], this->m_variations[2], this->m_variations[3], this->m_variations[4]);
    }
}

void CGTabardModelFrame::Save() {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::SaveTabard(player, this->m_variations[0], this->m_variations[1], this->m_variations[2], this->m_variations[3], this->m_variations[4], CGGameUI::m_interactTarget);
    }
}

static const int32_t s_tabardVariationCounts[5] = { 170, 17, 6, 17, 51 };

void CGTabardModelFrame::CycleVariation(uint32_t index, int32_t delta) {
    int32_t count = s_tabardVariationCounts[index];

    if (abs(delta) < count) {
        this->m_variations[index] += delta + count;
        this->m_variations[index] %= s_tabardVariationCounts[index];
        this->ApplyGuildColorFromPlayer();
    }
}

void CGTabardModelFrame::OnModelLoaded(CM2Model* model) {
    CGCharacterModelBase::OnModelLoaded(model);

    HCAMERA camera = this->m_camera;

    if (!camera) {
        return;
    }

    M2SequenceInfo info;
    info.m_radius = 0.0f;
    model->GetSequenceInfo(ANIM_STAND, 0, info);

    C3Vector coord(0.0f, (info.m_bounds.t.y - info.m_bounds.b.y) * 0.33f, (info.m_bounds.t.z - info.m_bounds.b.z) * 0.5f);
    DataMgrSetCoord(reinterpret_cast<HDATAMGR>(camera), 8, coord, 0);
}

void CGTabardModelFrame::InitializeTabardColors(Player player) {
    CRndSeed seed;
    WOWGUID none = WOWGUID();
    GuildStats_C* stats = g_guildInfoCache.GetRecord(player.PlayerData().playerGuildid, none, nullptr, nullptr, false);

    if (!stats || stats->m_emblemStyle == -1 || stats->m_emblemColor == -1 || stats->m_borderStyle == -1 || stats->m_borderColor == -1 || stats->m_background == -1) {
        seed.SetSeed(0);
        seed.SetSeed(OsGetAsyncTimeMs());

        for (uint32_t i = 0; i < 5; i++) {
            this->m_variations[i] = static_cast<int32_t>(CRandom::dice_(s_tabardVariationCounts[i], seed));
        }
    } else {
        this->m_variations[0] = stats->m_emblemStyle;
        this->m_variations[1] = stats->m_emblemColor;
        this->m_variations[2] = stats->m_borderStyle;
        this->m_variations[3] = stats->m_borderColor;
        this->m_variations[4] = stats->m_background;
    }

    Player activePlayer = ClntObjMgrGetActivePlayerObj();

    if (activePlayer && activePlayer.State().m_appearance->m_characterComponent) {
        activePlayer.State().m_appearance->m_characterComponent->ApplyGuildColor(this->m_variations[0], this->m_variations[1], this->m_variations[2], this->m_variations[3], this->m_variations[4]);
    }
}

void CGTabardModelFrame::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CGTabardModelFrame::s_metatable);
    CGTabardModelFrame::s_metatable = LUA_NOREF;
}

void CGTabardModelFrame::CreateScriptMetaTable() {
    CGTabardModelFrame::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CGTabardModelFrame::RegisterScriptMethods);
}

static int32_t Script_CanSaveTabardNow(lua_State* L) {
    if (Players::CanSaveTabardNow()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetUpperBackgroundFileName(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));
    char fileName[260];
    CCharacterComponent::GetTabardBackgroundFileName(SECTION_TORSO_UPPER, frame->GetVariation(4), fileName, sizeof(fileName));
    lua_pushstring(L, fileName);
    return 1;
}

static int32_t Script_GetLowerBackgroundFileName(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));
    char fileName[260];
    CCharacterComponent::GetTabardBackgroundFileName(SECTION_TORSO_LOWER, frame->GetVariation(4), fileName, sizeof(fileName));
    lua_pushstring(L, fileName);
    return 1;
}

static int32_t Script_GetUpperEmblemFileName(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));
    char fileName[260];
    CCharacterComponent::GetTabardEmblemFileName(SECTION_TORSO_UPPER, frame->GetVariation(0), frame->GetVariation(1), fileName, sizeof(fileName));
    lua_pushstring(L, fileName);
    return 1;
}

static int32_t Script_GetLowerEmblemFileName(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));
    char fileName[260];
    CCharacterComponent::GetTabardEmblemFileName(SECTION_TORSO_LOWER, frame->GetVariation(0), frame->GetVariation(1), fileName, sizeof(fileName));
    lua_pushstring(L, fileName);
    return 1;
}

static int32_t Script_Save(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));
    frame->Save();
    return 0;
}

static int32_t Script_CycleVariation(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));

    if (!lua_isnumber(L, 2) || !lua_isnumber(L, 3)) {
        luaL_error(L, "Usage: CycleVariation(variationIndex, delta)");
        return 0;
    }

    uint32_t variation = static_cast<int32_t>(lua_tonumber(L, 2)) - 1;

    if (variation >= 5) {
        luaL_error(L, "Invalid variationIndex in CycleVariation");
        return 0;
    }

    frame->CycleVariation(variation, static_cast<int32_t>(lua_tonumber(L, 3)));
    return 0;
}

static int32_t Script_InitializeTabardColors(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        frame->InitializeTabardColors(player);
    }

    return 0;
}

static constexpr uint32_t UPPER_EMBLEM_TEXTURE_WIDTH = 128;
static constexpr uint32_t UPPER_EMBLEM_TEXTURE_HEIGHT = 64;
static constexpr uint32_t LOWER_EMBLEM_TEXTURE_WIDTH = 128;
static constexpr uint32_t LOWER_EMBLEM_TEXTURE_HEIGHT = 32;

static int32_t Script_GetUpperEmblemTexture(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));

    if (lua_type(L, 2) != LUA_TTABLE) {
        const char* name = frame->GetName();
        luaL_error(L, "Usage: %s:GetUpperEmblemTexture(texture)", name ? name : "<unnamed>");
    }

    lua_rawgeti(L, 2, 0);
    CSimpleTexture* texture = static_cast<CSimpleTexture*>(lua_touserdata(L, -1));
    lua_settop(L, -2);

    if (!texture) {
        const char* name = frame->GetName();
        luaL_error(L, "%s:GetUpperEmblemTexture(): Couldn't find 'this' in texture object", name ? name : "<unnamed>");
    }

    if (!texture->IsA(CSimpleTexture::GetObjectType())) {
        const char* name = frame->GetName();
        luaL_error(L, "%s:GetUpperEmblemTexture(): Wrong object type, expected texture", name ? name : "<unnamed>");
    }

    static TSGrowableArray<CImVector> s_texels;

    if (!s_texels.m_count) {
        s_texels.SetCount(UPPER_EMBLEM_TEXTURE_WIDTH * UPPER_EMBLEM_TEXTURE_HEIGHT);
    }

    char fileName[260];
    CCharacterComponent::GetTabardEmblemFileName(SECTION_TORSO_UPPER, frame->GetVariation(0), frame->GetVariation(1), fileName, sizeof(fileName));
    SStrPack(fileName, ".BLP", sizeof(fileName));
    CBLPFile image;

    if (image.Open(fileName, 0)) {
        STORM_ASSERT(image.Width(0) == UPPER_EMBLEM_TEXTURE_WIDTH);
        STORM_ASSERT(image.Height(0) == UPPER_EMBLEM_TEXTURE_HEIGHT);

        uint8_t* data;
        uint32_t stride;

        if (image.Lock(PIXEL_ARGB8888, 0, data, stride)) {
            for (uint32_t i = 0; i < s_texels.m_count; i++) {
                CImVector& texel = s_texels.m_data[i];
                texel.a = data[4 * i + 3];
                texel.r = 0xFF;
                texel.g = 0xFF;
                texel.b = 0xFF;
            }
        }

        image.Unlock(0);
        image.Close();
    }

    HTEXTURE emblem = TextureCreate(UPPER_EMBLEM_TEXTURE_WIDTH, UPPER_EMBLEM_TEXTURE_HEIGHT, GxTex_Argb8888, GxTex_Argb8888, CGxTexFlags(GxTex_Linear, 0, 0, 0, 0, 0, 1), &s_texels, EmblemTextureUpdate, "TabardModelFrameUpper", 0);
    texture->SetTexture(emblem);
    HandleClose(reinterpret_cast<HOBJECT>(emblem));
    image.Close();
    return 0;
}

static int32_t Script_GetLowerEmblemTexture(lua_State* L) {
    CGTabardModelFrame* frame = static_cast<CGTabardModelFrame*>(FrameScript_GetObjectThis(L, CGTabardModelFrame::GetObjectType()));

    if (lua_type(L, 2) != LUA_TTABLE) {
        const char* name = frame->GetName();
        luaL_error(L, "Usage: %s:GetLowerEmblemTexture(texture)", name ? name : "<unnamed>");
    }

    lua_rawgeti(L, 2, 0);
    CSimpleTexture* texture = static_cast<CSimpleTexture*>(lua_touserdata(L, -1));
    lua_settop(L, -2);

    if (!texture) {
        const char* name = frame->GetName();
        luaL_error(L, "%s:GetLowerEmblemTexture(): Couldn't find 'this' in texture object", name ? name : "<unnamed>");
    }

    if (!texture->IsA(CSimpleTexture::GetObjectType())) {
        const char* name = frame->GetName();
        luaL_error(L, "%s:GetLowerEmblemTexture(): Wrong object type, expected texture", name ? name : "<unnamed>");
    }

    static TSGrowableArray<CImVector> s_texels;

    if (!s_texels.m_count) {
        s_texels.SetCount(LOWER_EMBLEM_TEXTURE_WIDTH * LOWER_EMBLEM_TEXTURE_HEIGHT);
    }

    char fileName[260];
    CCharacterComponent::GetTabardEmblemFileName(SECTION_TORSO_LOWER, frame->GetVariation(0), frame->GetVariation(1), fileName, sizeof(fileName));
    SStrPack(fileName, ".BLP", sizeof(fileName));
    CBLPFile image;

    if (image.Open(fileName, 0)) {
        STORM_ASSERT(image.Width(0) == LOWER_EMBLEM_TEXTURE_WIDTH);
        STORM_ASSERT(image.Height(0) == LOWER_EMBLEM_TEXTURE_HEIGHT);

        uint8_t* data;
        uint32_t stride;

        if (image.Lock(PIXEL_ARGB8888, 0, data, stride)) {
            for (uint32_t i = 0; i < s_texels.m_count; i++) {
                CImVector& texel = s_texels.m_data[i];
                texel.a = data[4 * i + 3];
                texel.r = 0xFF;
                texel.g = 0xFF;
                texel.b = 0xFF;
            }
        }

        image.Unlock(0);
        image.Close();
    }

    HTEXTURE emblem = TextureCreate(LOWER_EMBLEM_TEXTURE_WIDTH, LOWER_EMBLEM_TEXTURE_HEIGHT, GxTex_Argb8888, GxTex_Argb8888, CGxTexFlags(GxTex_Linear, 0, 0, 0, 0, 0, 1), &s_texels, EmblemTextureUpdate, "TabardModelFrameLower", 0);
    texture->SetTexture(emblem);
    HandleClose(reinterpret_cast<HOBJECT>(emblem));
    image.Close();
    return 0;
}

static FrameScript_Method s_ScriptMethods[] = {
    { "InitializeTabardColors", &Script_InitializeTabardColors },
    { "Save", &Script_Save },
    { "CycleVariation", &Script_CycleVariation },
    { "GetUpperBackgroundFileName", &Script_GetUpperBackgroundFileName },
    { "GetLowerBackgroundFileName", &Script_GetLowerBackgroundFileName },
    { "GetUpperEmblemFileName", &Script_GetUpperEmblemFileName },
    { "GetLowerEmblemFileName", &Script_GetLowerEmblemFileName },
    { "GetUpperEmblemTexture", &Script_GetUpperEmblemTexture },
    { "GetLowerEmblemTexture", &Script_GetLowerEmblemTexture },
    { "CanSaveTabardNow", &Script_CanSaveTabardNow },
};

void CGTabardModelFrame::RegisterScriptMethods(lua_State* L) {
    CGCharacterModelBase::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
