#include "game/ui/unit-frames/PortraitButton.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CiRect.h"
#include "game/ui/framework/ScriptEvents.h"
#include "engine/base/Status.h"
#include "engine/graphics/textures/Texture.h"
#include <cstdint>
#include <windows.h>
#include "engine/base/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "engine/models/M2Model.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "engine/graphics/camera/Camera.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Light.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/graphics/images/blp.h"
#include "engine/graphics/images/tga.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CRect.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/ui/group/PartyFrame.h"
#include <cstring>
#include "engine/base/Coordinate.h"
#include "engine/graphics/shader-effects/Types.h"
#include "game/app/DebugFeatures.h"

static HTEXTURE s_alphaTex;

static constexpr uint32_t PORTRAIT_SIZE_SMALL = 64;

static CGxTex* s_gxAlphaTex;

static int32_t s_rtAlphaSupported;

static PORTRAITCACHE* s_playerPortraitCache;

static PORTRAITCACHE* s_unitPortraitCache;

static TSHashTable<PLAYERPORTRAIT, CHashKeyGUID> s_playerPortraits;

static TSHashTable<UNITPORTRAIT, HASHKEY_NONE> s_unitPortraits;

static TSHashTable<ITEMPORTRAIT, HASHKEY_STR> s_itemPortraits;

static TSGrowableArray<HTEXTURE> s_freePortraitTextures;

static TSList<DIRTYFACE, TSGetLink<DIRTYFACE>> s_pendingPortraits;

static TSList<DIRTYFACE, TSGetLink<DIRTYFACE>> s_freePortraits;

int32_t RTAlphaSupported() {
    int32_t supported = 0;
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CImVector());

    CiRect rect;
    rect.minY = 0;
    rect.minX = 0;
    rect.maxY = 64;
    rect.maxX = 64;

    TSGrowableArray<CImVector> pixels;
    g_theGxDevicePtr->DeviceReadPixels(rect, pixels);

    for (uint32_t i = 0; i < pixels.Count(); i++) {
        if (pixels[i].a != 0xFF) {
            supported = 1;
            break;
        }
    }

    return supported;
}

void __fastcall UpdateAllPortraits() {
    s_rtAlphaSupported = RTAlphaSupported();

    for (PLAYERPORTRAIT* portrait = s_playerPortraits.m_fulllist.Head(); portrait; portrait = s_playerPortraits.Next(portrait)) {
        portrait->cache.m_dirty = 1;
    }

    for (UNITPORTRAIT* portrait = s_unitPortraits.m_fulllist.Head(); portrait; portrait = s_unitPortraits.Next(portrait)) {
        portrait->cache.m_dirty = 1;
    }

    Script_SendUniqueSignalToAllUnits(SCRIPT_EVENT_UNIT_PORTRAIT_UPDATE);
}

void PortraitInitialize() {
    STORM_ASSERT(s_alphaTex == nullptr);

    CStatus status;

    s_alphaTex = TextureCreate("Interface\\CharacterFrame\\TempPortraitAlphaMaskSmall.blp", CGxTexFlags(GxTex_Linear, 0, 0, 0, 0, 0, 1), &status, 0);

    if (s_alphaTex) {
        s_gxAlphaTex = TextureGetGxTex(s_alphaTex, 1, nullptr);
    } else {
        s_gxAlphaTex = nullptr;
    }

    s_rtAlphaSupported = RTAlphaSupported();

    s_playerPortraitCache = nullptr;
    s_unitPortraitCache = nullptr;
#ifdef WOWDECOMP_DEBUG_FEATURES
    PortraitDebugRegisterConsoleCommands();
#endif
}

static BOOL IsPortraitDrawable(Unit unit) {
    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING) {
        return 0;
    }

    if (unit.State().m_appearance->m_characterComponent && (!unit.State().m_appearance->m_characterComponent->RenderPrep(0) || (unit.State().m_appearance->m_characterComponent->m_flags & CCharacterComponent::FLAGS::GEOSETS_DIRTY))) {
        return 0;
    }

    if (!unit->m_worldModel) {
        return 0;
    }

    return unit->m_worldModel->IsDrawable(0, 1);
}

/// Whether some of the portraits kept were drawn while their textures lacked levels.
static bool PortraitsLackLevels() {
    for (const PORTRAITCACHE* cache : { s_playerPortraitCache, s_unitPortraitCache }) {
        for (; cache; cache = cache->m_next) {
            if (cache->m_lacked) {
                return true;
            }
        }
    }

    return false;
}

/// Whether a portrait kept shows the unit as it is. One drawn while textures of the unit lacked levels is drawn again when some of
/// them have come back.
static bool PortraitIsCurrent(const PORTRAITCACHE& cache, Unit unit) {
    if (cache.m_dirty) {
        return false;
    }

    return !cache.m_lacked || cache.m_returns == TextureLevelsReturns() || !unit->m_worldModel || unit->m_worldModel->LackedLevels() >= cache.m_lacked;
}

void UpdatePendingPortraits() {
    static uint32_t s_returns = 0;

    if (!g_theGxDevicePtr || !g_theGxDevicePtr->CapsIsWindowVisible(-1) || !g_theGxDevicePtr || !g_theGxDevicePtr->CapsHasContext(-1)) {
        return;
    }

    // Once a second at most: see TextureLevelsReturns.
    if (const uint32_t returns = TextureLevelsReturns(); returns != s_returns) {
        s_returns = returns;

        if (PortraitsLackLevels()) {
            Script_SendUniqueSignalToAllUnits(SCRIPT_EVENT_UNIT_PORTRAIT_UPDATE);
        }
    }

    DIRTYFACE* next;

    for (DIRTYFACE* request = s_pendingPortraits.Head(); !s_pendingPortraits.IsEnd(request); request = next) {
        next = s_pendingPortraits.RawNext(request);
        WOWGUID guid = request->m_guid;
        Unit unit = Unit::Find(guid);

        if (!unit) {
            s_freePortraits.LinkToTail(request);
            continue;
        }

        if ((unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING) && !Units::InitializeComponent(unit)) {
            continue;
        }

        if (!IsPortraitDrawable(unit)) {
            continue;
        }

        uint32_t flags = request->m_flags;
        s_freePortraits.LinkToTail(request);

        if (flags & UI_MODEL_UPDATE_PORTRAIT) {
            Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_PORTRAIT_UPDATE);
        }

        if (flags & UI_MODEL_UPDATE_MODEL) {
            Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_MODEL_CHANGED);
        }
    }
}

void UpdateModelForUI(const WOWGUID& guid, uint32_t flags) {
    if (flags & UI_MODEL_UPDATE_PORTRAIT) {
        PLAYERPORTRAIT* portrait = s_playerPortraits.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

        if (portrait) {
            portrait->cache.m_dirty = 1;
        }
    }

    if (flags & UI_MODEL_UPDATE_PORTRAIT) {
        Script_SendUniqueSignal(guid, SCRIPT_EVENT_UNIT_PORTRAIT_UPDATE);
    }

    if (flags & UI_MODEL_UPDATE_MODEL) {
        Script_SendUniqueSignal(guid, SCRIPT_EVENT_UNIT_MODEL_CHANGED);
    }
}

const char* s_sexNames[3] = { "Male", "Female", "NOSEX" };

PORTRAITCACHE::PORTRAITCACHE() : m_dirty(1), m_lacked(0), m_returns(0), m_texture(nullptr), m_prev(nullptr), m_next(nullptr) {
}

PORTRAITCACHE::~PORTRAITCACHE() {
    if (this->m_texture) {
        HandleClose(reinterpret_cast<HOBJECT>(this->m_texture));
    }
}

ITEMPORTRAIT::~ITEMPORTRAIT() {
    if (this->texture) {
        HandleClose(reinterpret_cast<HOBJECT>(this->texture));
    }
}

static void PortraitCacheTouch(PORTRAITCACHE** head, PORTRAITCACHE* entry) {
    if (entry == *head) {
        return;
    }

    if (entry->m_prev) {
        entry->m_prev->m_next = entry->m_next;
    }

    if (entry->m_next) {
        entry->m_next->m_prev = entry->m_prev;
    }

    entry->m_prev = nullptr;
    entry->m_next = *head;

    if (*head) {
        (*head)->m_prev = entry;
    }

    *head = entry;
}

static void TextureUpdate(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    if (command != GxTex_Latch || !userArg) {
        return;
    }

    texelStrideInBytes = 4 * width;
    texels = static_cast<TSGrowableArray<CImVector>*>(userArg)->m_data;
}

static void PortraitLightingCallback(CM2Model* model, CM2Lighting* lighting, void* arg) {
    C3Vector ambient(0.45f, 0.45f, 0.45f);
    lighting->AddAmbient(ambient);
    C3Vector direction(-1.0f, 0.0f, -1.0f);
    C3Vector diffuse(1.0f, 1.0f, 1.0f);
    lighting->AddDiffuse(diffuse, direction);
}

static void PortraitCachePurge(PORTRAITCACHE** head, uint32_t maxEntries, BOOL force) {
    uint32_t index = 1;
    PORTRAITCACHE* next;

    for (PORTRAITCACHE* entry = *head; entry; entry = next) {
        next = entry->m_next;

        if (index > maxEntries && (TextureGetRefCnt(entry->m_texture) == 1 || force)) {
            CGxTexFlags flags(GxTex_Linear, 0, 0, 0, 0, 0, 1);
            TextureGetGxTexFlags(entry->m_texture, &flags);

            if (flags.m_renderTarget) {
                s_freePortraitTextures.New(entry->m_texture);
            } else {
                HandleClose(reinterpret_cast<HOBJECT>(entry->m_texture));
            }

            entry->m_texture = nullptr;
            entry->m_dirty = 1;

            if (entry->m_next) {
                entry->m_next->m_prev = entry->m_prev;
            }

            if (entry->m_prev) {
                entry->m_prev->m_next = entry->m_next;
            }

            if (*head == entry) {
                *head = entry->m_next;
            }

            entry->m_prev = nullptr;
            entry->m_next = nullptr;
        }

        index++;
    }
}

static int32_t QueuePortraitUpdate(Unit unit, uint32_t flags) {
    if (g_theGxDevicePtr && g_theGxDevicePtr->CapsIsWindowVisible(-1) && g_theGxDevicePtr && g_theGxDevicePtr->CapsHasContext(-1) && IsPortraitDrawable(unit)) {
        return 0;
    }

    DIRTYFACE* request = s_freePortraits.Head();

    if (!request) {
        void* memory = SMemAlloc(sizeof(DIRTYFACE), __FILE__, __LINE__, 0);
        request = memory ? new (memory) DIRTYFACE() : nullptr;
    }

    s_pendingPortraits.LinkToTail(request);
    request->m_guid = unit->m_obj->m_guid;
    request->m_flags = flags;
    return 1;
}

static TSFixedArray<uint8_t>* GetAlphaMask(uint32_t size) {
    static TSFixedArray<uint8_t> s_alphaMasks[2];
    TSFixedArray<uint8_t>* mask = &s_alphaMasks[size == 64];

    if (mask->m_count) {
        return mask;
    }

    mask->SetCount(size * size);
    BOOL loaded = 0;
    CTgaFile alpha;
    const char* tgaName = nullptr;

    if (size == 128) {
        tgaName = "Interface\\CharacterFrame\\TempPortraitAlphaMask.tga";
    } else if (size == 64) {
        tgaName = "Interface\\CharacterFrame\\TempPortraitAlphaMaskSmall.tga";
    } else {
        STORM_ASSERT(!"Unknown portrait size");
    }

    if (alpha.Open(tgaName, 1)) {
        STORM_ASSERT(alpha.Width() == size);
        STORM_ASSERT(alpha.Height() == size);

        if (alpha.LoadImageData(0)) {
            memcpy(mask->m_data, alpha.Image(), mask->m_count);
            alpha.Close();
            return mask;
        }
    }

    CBLPFile image;
    const char* blpName = nullptr;

    if (size == 128) {
        blpName = "Interface\\CharacterFrame\\TempPortraitAlphaMask.blp";
    } else if (size == 64) {
        blpName = "Interface\\CharacterFrame\\TempPortraitAlphaMaskSmall.blp";
    } else {
        STORM_ASSERT(!"Unknown portrait size");
    }

    if (image.Open(blpName, 1)) {
        STORM_ASSERT(image.Width(0) == size);
        STORM_ASSERT(image.Height(0) == size);

        uint8_t* pixels;
        uint32_t stride;

        if (image.Lock(PIXEL_ARGB8888, 0, pixels, stride)) {
            for (uint32_t i = 0; i < mask->m_count; i++) {
                mask->m_data[i] = pixels[4 * i];
            }

            loaded = 1;
        }

        image.Unlock(0);
        image.Close();
    }

    image.Close();

    if (!loaded) {
        memset(mask->m_data, 0xFF, mask->m_count);
    }

    alpha.Close();
    return mask;
}

static int32_t AddPendingPortraitFlags(Unit unit, uint32_t flags) {
    for (DIRTYFACE* request = s_pendingPortraits.Head(); request; request = s_pendingPortraits.Next(request)) {
        if (request->m_guid == unit->m_obj->m_guid) {
            request->m_flags |= flags;
            return 1;
        }
    }

    return 0;
}

void SetPortraitTexture(CSimpleTexture* texture, uint32_t race, uint32_t sex, WOWGUID guid) {
    if (guid) {
        PLAYERPORTRAIT* portrait = s_playerPortraits.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

        if (portrait && portrait->cache.m_texture && !portrait->cache.m_dirty) {
            texture->SetTexture(portrait->cache.m_texture);
            return;
        }
    }

    STORM_ASSERT(race != 0);
    STORM_ASSERT(race <= static_cast<uint32_t>(g_chrRacesDB.GetMaxID()));
    STORM_ASSERT(sex < UNITSEX_LAST);

    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(race);
    char fileName[64];
    SStrPrintf(fileName, sizeof(fileName), "Interface\\CharacterFrame\\TemporaryPortrait-%s-%s", s_sexNames[sex], raceRec->m_clientFileString);
    texture->SetTexture(fileName, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
}

void SetPortraitTexture(CSimpleTexture* texture, uint32_t displayId, CGPartyPetState* petState) {
    UNITPORTRAIT* portrait = s_unitPortraits.Ptr(displayId, HASHKEY_NONE());

    if (portrait && !portrait->cache.m_dirty) {
        texture->SetTexture(portrait->cache.m_texture);
        return;
    }

    if (petState->m_guid) {
        CGPartyMemberState* state = CGGameUI::GetPartyMemberStateFromPet(petState->m_guid);
        uint32_t seatId = state->m_vehicleSeatId;

        if (seatId) {
            VehicleSeatRec* seat = g_vehicleSeatDB.GetRecord(seatId);

            if (seat->m_uiSkin == 0) {
                texture->SetTexture("Interface\\CharacterFrame\\TemporaryPortrait-Vehicle-Organic", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
                return;
            }

            if (seat->m_uiSkin == 1) {
                texture->SetTexture("Interface\\CharacterFrame\\TemporaryPortrait-Vehicle-Mechanical", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
                return;
            }
        }
    }

    texture->SetTexture("Interface\\CharacterFrame\\TemporaryPortrait-Pet", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
}

void SetPortraitTexture(CSimpleTexture* texture, const char* fileName) {
    if (!fileName || !*fileName) {
        return;
    }

    ITEMPORTRAIT* hash = s_itemPortraits.Ptr(fileName);

    if (hash) {
        texture->SetTexture(hash->texture);
        return;
    }

    hash = s_itemPortraits.New(fileName, 0, 0);
    CBLPFile texFile;
    char blpName[260];
    SStrPrintf(blpName, sizeof(blpName), "%s.blp", fileName);

    if (texFile.Open(blpName, 1)) {
        STORM_ASSERT(texFile.Width(0) == PORTRAIT_SIZE_SMALL);
        STORM_ASSERT(texFile.Height(0) == PORTRAIT_SIZE_SMALL);

        if (!hash->texels.Count()) {
            hash->texels.SetCount(4096);
        }

        uint8_t* texels;
        uint32_t stride;

        if (texFile.Lock(PIXEL_ARGB8888, 0, texels, stride)) {
            for (uint32_t i = 0; i < hash->texels.Count(); i++) {
                hash->texels.m_data[i] = *reinterpret_cast<CImVector*>(&texels[4 * i]);
            }
        }

        texFile.Unlock(0);
        texFile.Close();
        auto& pixels = hash->texels;
        TSFixedArray<uint8_t>& alphaMask = *GetAlphaMask(PORTRAIT_SIZE_SMALL);
        STORM_ASSERT(pixels.Count() == alphaMask.Count());

        for (uint32_t i = 0; i < pixels.Count(); i++) {
            pixels.m_data[i].a = alphaMask.m_data[i];
        }

        CGxTexFlags flags(GxTex_Linear, 0, 0, 0, 0, 0, 1);
        HTEXTURE portraitTexture = TextureCreate(64, 64, GxTex_Argb8888, GxTex_Argb8888, flags, &hash->texels, TextureUpdate, "Portrait2", 0);
        texture->SetTexture(portraitTexture);
        hash->texture = portraitTexture;
    }

    texFile.Close();
}

void RenderPortraitTexture(CSimpleTexture* texture, Unit unit) {
    if (!texture || !unit || AddPendingPortraitFlags(unit, UI_MODEL_UPDATE_PORTRAIT)) {
        return;
    }

    if (Units::GetPortraitTextureName(unit) && *Units::GetPortraitTextureName(unit)) {
        char fileName[260];
        SStrPrintf(fileName, sizeof(fileName), "interface\\icons\\%s", Units::GetPortraitTextureName(unit));
        SetPortraitTexture(texture, fileName);
        return;
    }

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        WOWGUID guid = unit->m_obj->m_guid;
        PLAYERPORTRAIT* portrait = s_playerPortraits.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

        if (portrait && PortraitIsCurrent(portrait->cache, unit)) {
            texture->SetTexture(portrait->cache.m_texture);
            PortraitCacheTouch(&s_playerPortraitCache, &portrait->cache);
            return;
        }
    } else {
        uint32_t displayId = Units::GetPortraitDisplayId(unit);
        UNITPORTRAIT* portrait = s_unitPortraits.Ptr(displayId, HASHKEY_NONE());

        if (portrait && PortraitIsCurrent(portrait->cache, unit)) {
            texture->SetTexture(portrait->cache.m_texture);
            PortraitCacheTouch(&s_unitPortraitCache, &portrait->cache);
            return;
        }
    }

    if (QueuePortraitUpdate(unit, UI_MODEL_UPDATE_PORTRAIT)) {
        return;
    }

    CM2Scene* scene = M2CreateScene();

    if (!scene) {
        return;
    }

    CM2Model* model = scene->DuplicateModel(unit->m_worldModel, 0);

    if (!model) {
        scene->Release();
        return;
    }

    HCAMERA createdCamera = nullptr;
    HCAMERA camera;

    if (model->HasCamera(CAMERA_PORTRAIT)) {
        camera = model->GetCameraById(CAMERA_PORTRAIT);
    } else {
        camera = CameraCreate();
        createdCamera = camera;

        if (!camera) {
            model->Release();
            scene->Release();
            return;
        }

        C3Vector target(0.0f, 0.0f, 0.0f);
        M2SequenceInfo info;
        info.Clear();
        model->GetSequenceInfo(ANIM_STAND, 0, info);
        C3Vector position;
        position.x = info.m_radius * 1.7f + info.m_center.x;
        target = info.m_center;
        position.y = info.m_center.y;
        position.z = info.m_center.z;
        DataMgrSetFloat(reinterpret_cast<HDATAMGR>(camera), 4, 1.57f);
        DataMgrSetCoord(reinterpret_cast<HDATAMGR>(camera), 8, target, 0);
        DataMgrSetCoord(reinterpret_cast<HDATAMGR>(camera), 7, position, 0);
        DataMgrSetFloat(reinterpret_cast<HDATAMGR>(camera), 3, 0.027777778f);
    }

    CCharacterComponent::RemoveVisuals(model);
    model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND, 0, 0, 0.0f, 0, 1);

    float viewportMinX;
    float viewportMaxX;
    float viewportMinY;
    float viewportMaxY;
    float viewportMinZ;
    float viewportMaxZ;
    GxXformViewport(viewportMinX, viewportMaxX, viewportMinY, viewportMaxY, viewportMinZ, viewportMaxZ);
    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);

    C44Matrix savedProjection;
    C44Matrix savedView;
    GxXformProjection(savedProjection);
    GxXformView(savedView);
    int32_t fogEnabled = GxMasterEnable(GxMasterEnable_Fog);
    GxMasterEnableSet(GxMasterEnable_Fog, Gx_Disable);

    static C44Matrix s_identity;

    C3Vector cameraPosition(0.0f, 0.0f, 0.0f);
    C3Vector cameraTarget(0.0f, 0.0f, 0.0f);
    model->IsLoaded(1, 1);
    model->SetAnimating(1);
    C3Vector origin(0.0f, 0.0f, 0.0f);
    scene->Animate(origin);
    DataMgrGetCoord(reinterpret_cast<HDATAMGR>(camera), 7, &cameraPosition);
    DataMgrGetCoord(reinterpret_cast<HDATAMGR>(camera), 8, &cameraTarget);

    CRect window;
    window.minY = 0.0f;
    window.minX = 0.0f;
    window.maxY = 0.0f;
    window.maxX = 0.0f;
    GxCapsWindowSizeInScreenCoords(window);
    float width = window.maxX - window.minX;
    float height = window.maxY - window.minY;
    float ddcHeight = NDCToDDCHeight(1.0f);
    float top = ddcHeight - NDCToDDCHeight(1.0f) / height * 64.0f;
    ddcHeight = NDCToDDCHeight(1.0f);
    float right = NDCToDDCWidth(1.0f) / width * 64.0f;

    CRect viewport;
    viewport.minY = top;
    viewport.minX = 0.0f;
    viewport.maxY = ddcHeight;
    viewport.maxX = right;

    CRect projection;
    projection.minY = 0.0f;
    projection.minX = 0.0f;
    projection.maxY = 1.0f;
    projection.maxX = right / (ddcHeight - top);
    CameraSetupWorldProjection(camera, projection, 0);

    PORTRAITCACHE* cache;

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        WOWGUID guid = unit->m_obj->m_guid;
        PLAYERPORTRAIT* portrait = s_playerPortraits.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

        if (!portrait) {
            portrait = s_playerPortraits.New(guid.GetLow(), CHashKeyGUID(guid.m_guid), 0, 0);
        }

        cache = &portrait->cache;
        PortraitCacheTouch(&s_playerPortraitCache, cache);
    } else {
        uint32_t displayId = Units::GetPortraitDisplayId(unit);
        UNITPORTRAIT* portrait = s_unitPortraits.Ptr(displayId, HASHKEY_NONE());

        if (!portrait) {
            portrait = s_unitPortraits.New(displayId, HASHKEY_NONE(), 0, 0);
        }

        cache = &portrait->cache;
        PortraitCacheTouch(&s_unitPortraitCache, cache);
    }

    if (!cache->m_texture) {
        if (s_freePortraitTextures.Count()) {
            uint32_t count = s_freePortraitTextures.Count() - 1;
            cache->m_texture = s_freePortraitTextures.m_data[count];
            s_freePortraitTextures.SetCount(count);
        }

        if (!cache->m_texture) {
            CGxTexFlags flags(GxTex_Linear, 0, 0, 0, 0, 0, 1);
            flags.m_filter = GxTex_Linear;

            if (s_rtAlphaSupported) {
                flags.m_renderTarget = 1;
            }

            cache->m_texture = TextureCreate(64, 64, GxTex_Argb8888, GxTex_Argb8888, flags, s_rtAlphaSupported ? nullptr : &cache->m_texels, TextureUpdate, "Portrait1", 0);
        }
    }

    texture->SetTexture(cache->m_texture);
    CGxTex* gxTex = cache->m_texture ? TextureGetGxTex(cache->m_texture, 1, nullptr) : nullptr;
    CGxTex* savedColorTarget = nullptr;

    if (!gxTex) {
        model->Release();
        scene->Release();

        if (s_rtAlphaSupported) {
            s_rtAlphaSupported = 0;
            RenderPortraitTexture(texture, unit);
        }

        return;
    }

    uint32_t renderTarget = gxTex->m_flags.m_renderTarget;

    if (renderTarget) {
        g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Color, savedColorTarget);
        GxRenderTargetSet(GxBuffers_Color, gxTex, 0);
    } else {
        DDCToNDC(viewport.minX, viewport.minY, &viewport.minX, &viewport.minY);
        DDCToNDC(viewport.maxX, viewport.maxY, &viewport.maxX, &viewport.maxY);
        GxXformSetViewport(viewport.minX, viewport.maxX, viewport.minY, viewport.maxY, 0.0f, 1.0f);
    }

    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CImVector());
    model->IsDrawable(1, 1);
    model->SetAnimating(1);

    if (model->m_attachParent) {
        model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
    } else {
        model->m_runtimeFlags |= M2_FLAGS::M2_DRAW_ENABLED;
    }

    if (model->m_attachParent) {
        model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
    } else {
        model->m_runtimeFlags |= M2_FLAGS::M2_PARTICLES_ENABLED;
    }

    model->m_lightingCallback = PortraitLightingCallback;
    model->m_lightingArg = nullptr;
    scene->Animate(cameraPosition);
    scene->Draw(M2PASS_0);
    scene->Draw(M2PASS_1);

    if (renderTarget) {
        C44Matrix view;
        GxXformSetView(view);
        C44Matrix ortho;
        GxuXformCreateOrtho(-1.0f, 1.0f, -1.0f, 1.0f, 0.0f, 500.0f, ortho);
        GxXformSetProjection(ortho);
        g_theGxDevicePtr->RsPush();
        STORM_ASSERT(s_gxAlphaTex);
        GxRsSet(GxRs_Texture0, s_gxAlphaTex);
        GxRsSet(GxRs_ColorOp0, GxTexOp_Mod);
        GxRsSet(GxRs_AlphaOp0, GxTexOp_Mod);
        GxRsSet(GxRs_ColorWrite, GxColorWrite_Alpha);
        GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
        GxRsSet(GxRs_Lighting, 0);
        GxRsSet(GxRs_Culling, 0);
        GxRsSet(GxRs_DepthTest, 0);
        GxRsSet(GxRs_AlphaRef, 0);
        GxRsSet(GxRs_Multisample, 0);
        g_theGxDevicePtr->XformPushAndSet(GxXform_World, view);

        static C3Vector s_positions[] = { C3Vector(-1.0f, 1.0f, 0.0f), C3Vector(-1.0f, -1.0f, 0.0f), C3Vector(1.0f, 1.0f, 0.0f), C3Vector(1.0f, -1.0f, 0.0f) };
        static C2Vector s_texCoords[] = { C2Vector(0.0f, 0.0f), C2Vector(0.0f, 1.0f), C2Vector(1.0f, 0.0f), C2Vector(1.0f, 1.0f) };
        static uint16_t s_indices[] = { 0, 1, 2, 3 };

        GxPrimLockVertexPtrs(4, s_positions, sizeof(C3Vector), nullptr, 0, nullptr, 0, nullptr, 0, s_texCoords, sizeof(C2Vector), nullptr, 0);
        GxDrawLockedElements(GxPrim_TriangleStrip, 4, s_indices);
        GxPrimUnlockVertexPtrs();
        GxXformPop(GxXform_World);
        g_theGxDevicePtr->RsPop();
        GxRenderTargetSet(GxBuffers_Color, savedColorTarget, 0);

        CImVector black;
        black.b = 0;
        black.g = 0;
        black.r = 0;
        black.a = 0xFF;
        GxSceneClear(GxBufferBit_Depth, black);
    } else {
        CiRect rect;
        rect.minY = 0;
        rect.minX = 0;
        rect.maxY = 64;
        rect.maxX = 64;
        auto& pixels = cache->m_texels;
        GxReadPixels(rect, pixels);

        TSFixedArray<uint8_t>& alphaMask = *GetAlphaMask(PORTRAIT_SIZE_SMALL);
        STORM_ASSERT(pixels.Count() == alphaMask.Count());

        for (uint32_t i = 0; i < pixels.Count(); i++) {
            pixels.m_data[i].a = alphaMask.m_data[i];
        }

        GxTexUpdate(gxTex, rect, 1);
        GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CImVector());
    }

    GxXformSetProjection(savedProjection);
    GxXformSetView(savedView);
    GxMasterEnableSet(GxMasterEnable_Fog, fogEnabled);
    GxXformSetViewport(viewportMinX, viewportMaxX, viewportMinY, viewportMaxY, viewportMinZ, viewportMaxZ);

    if (createdCamera) {
        HandleClose(reinterpret_cast<HOBJECT>(createdCamera));
    }

    model->Release();
    scene->Release();

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        PortraitCachePurge(&s_playerPortraitCache, 40, 0);
    } else {
        PortraitCachePurge(&s_unitPortraitCache, 8, 0);
    }

    if (cache) {
        cache->m_dirty = 0;
        cache->m_lacked = unit->m_worldModel->LackedLevels();
        cache->m_returns = TextureLevelsReturns();
    }
}

int32_t ReadyModelForUI(Unit unit, uint32_t flags) {
    if (!unit || AddPendingPortraitFlags(unit, flags)) {
        return 0;
    }

    return QueuePortraitUpdate(unit, flags) == 0;
}

void PortraitShutdown() {
    s_gxAlphaTex = nullptr;
    HandleClose(reinterpret_cast<HOBJECT>(s_alphaTex));
    s_alphaTex = nullptr;

    PortraitCachePurge(&s_playerPortraitCache, 0, 1);
    PortraitCachePurge(&s_unitPortraitCache, 0, 1);

    for (uint32_t i = 0; i < s_freePortraitTextures.m_count; i++) {
        HandleClose(reinterpret_cast<HOBJECT>(s_freePortraitTextures.m_data[i]));
    }

    s_freePortraitTextures.Clear();
    s_playerPortraits.Clear();
    s_unitPortraits.Clear();
    s_itemPortraits.Clear();
    s_pendingPortraits.Clear();
    s_freePortraits.Clear();
}
