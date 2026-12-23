#ifndef WOW_SOURCE_UI_MINIMAPFRAME_H
#define WOW_SOURCE_UI_MINIMAPFRAME_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C2iVector.h"
#include "engine/storm/stpl.h"
#include "game/entities/objects/WGUID.h"
#include "engine/math/geometry/CRect.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CImVector.h"
#include "engine/math/C44Matrix.h"
#include "engine/services/Types.h"

class CRenderBatch;
class CScriptRegion;
class CSimpleTexture;
class CStatus;
class XMLNode;
struct lua_State;

class AreaPOIRec;
class CGMinimapFrame;
class CGPlayer_C;
struct CMapEntity;
class C44Matrix;

struct MINIMAPQUAD {
    CRect m_rect;
    C2Vector m_origin;
};

struct MINIMAPTILE {
    // Runtime tile state; reconstructed names.
    enum FLAGS : uint32_t {
        NONE = 0x0,
        // UpdateQuad built the vertices; required to render.
        QUAD_BUILT = 0x1,
        // Claimed by the current tile/quad layout.
        IN_USE = 0x2,
        // The texture was created and its GX texture is not ready yet.
        TEXTURE_PENDING = 0x4,
    };

    C3Vector m_vertices[4];
    C2Vector m_texCoords[4];
    C2Vector m_maskCoords[4];
    CAaBox m_bounds;
    MINIMAPTILE* m_nextSorted;
    float m_depth;
    HTEXTURE m_texture;
    uint32_t m_flags; // FLAGS
    C2iVector m_tileCoords; // Signed texture tile/quad indices; LeaveWorld resets both to -1.
    int32_t m_groupId;

    void BuildQuad(const CRect& rect, uint32_t index, const C2Vector* centerPoint, float radius, const CRect& maskBox, float layoutScale, float width);
    void Render(uint32_t index, const CImVector* color);
    void UpdateQuad(uint32_t index, C2Vector center, float scale, float layoutScale, float width);
};

struct MINIMAPINDOOR {
    uint8_t m_active;
    uint8_t m_pad1[3];
    HTEXTURE m_texture;
    uint8_t m_dirty;
    uint8_t m_pad2[3];
    float m_radius;
    C3Vector m_center;
    C3Vector m_position;
    C44Matrix m_matrix;
    C44Matrix m_invMatrix;
};

struct MINIMAPQUADINFO {
    int32_t m_groupId;
    C2iVector m_quad; // Integer x/y indices of the WMO group's minimap texture quad.
    CAaBox m_bounds;
};

struct OBJINFO {
    WOWGUID guid;
    C2Vector position;
    C2Vector rotated;
    uint8_t otherFloor;
    uint8_t tracked;
    uint8_t questGiver;
    uint8_t pad;
    int32_t icon;
    float facing;
    uint32_t unused_0024;
};

struct MEMBERINFO {
    WOWGUID m_guid;
    char m_name[48];
    int32_t m_offMap;
    int32_t m_onMap;
    C2Vector m_position;
    float m_facing;
    int32_t m_class;
};

struct MINIMAPENUMPARAM {
    CGPlayer_C* m_player;
    int32_t m_wmoId;
    int32_t m_wmoHash;
    C3Vector m_position;
    float m_radius;
    float m_scale;
    CGMinimapFrame* m_frame;
};

// Slots of the client-placed POIs appended after the AreaPOI records. Names inferred from the
// function that fills each slot (DisplayQuestPoint, MinimapGetGossipPoi, MinimapSetCorpsePOI,
// MinimapSetSpiritHealerPOI).
enum DYNAMIC_POI : int32_t {
    DYNAMIC_POI_NONE = -2, // POIDIRECTIONDATA::m_dynamicIndex of an AreaPOI record
    DYNAMIC_POI_QUEST = 0,
    DYNAMIC_POI_GOSSIP = 1,
    DYNAMIC_POI_CORPSE = 2,
    DYNAMIC_POI_SPIRIT_HEALER = 3,
    NUM_DYNAMIC_POIS = 4,
};

struct POIDIRECTIONDATA {
    char name[64];
    float facing;
    int32_t alwaysShow;
    int32_t dynamicIndex; // DYNAMIC_POI
};

struct POIINFO {
    int32_t icon;
    uint8_t unused_0004[48];
    C2Vector position;
    const char* name;
};

struct MINIMAPMD5NAME : public TSHashObject<MINIMAPMD5NAME, HASHKEY_STRI> {
    char md5Name[40];
};

enum TRACKING_TYPE : int32_t {
    // m_npcFlags is a UNIT_NPC_FLAGS mask.
    TRACKING_TYPE_NPC_FLAGS = 1,
    // m_npcFlags is a gameobject type ID.
    TRACKING_TYPE_GAMEOBJECT = 2,
    TRACKING_TYPE_TRIVIAL_QUESTS = 3,
};

struct TrackingTypeInfo {
    TRACKING_TYPE m_type;
    uint32_t m_npcFlags;
    const char* m_name;
    const char* m_texture;
    uint32_t m_classMask;
};

void DisplayQuestPoint(float x, float y, int32_t importance, const char* name);

class CGMinimapFrame : public CSimpleFrame {
    public:
    static void EnterWorld();
    static void ShutdownGame();
    static void LeaveWorld();
    static CDataAllocator s_simpleMinimapHeap;
    static void SetPingPosition(const WOWGUID& guid, const C2Vector& position);
    static void SetTrackingSpell(int32_t spellId);
    static void LoadTrackingInfo(const TrackingTypeInfo* info);
    static int32_t s_metatable;
    static int32_t s_objectType;

    static bool IsTrackingTrivialQuests();
    static const char* s_objectTypeName;
    static CGMinimapFrame* s_minimapFrame;
    static int32_t s_rotateMinimap;
    static float s_facing;
    static C2Vector s_pingPosition;
    static int32_t s_scaleChanged;
    static float s_blipSize1;
    static float s_blipHalfSize1;
    static float s_blipSize2;
    static float s_blipHalfSize2;
    static float s_blipSize3;
    static float s_blipHalfSize3;
    static float s_blipSize4;
    static C3Vector s_blipQuads[3][4];
    static const TrackingTypeInfo* s_trackingInfo;
    static const TrackingTypeInfo s_trackingTypes[15];
    static int32_t CountAvailableTrackingTypes();
    static const TrackingTypeInfo* GetTrackingTypeByIndex(int32_t index);
    static int32_t s_trackingSpell;

    static void operator delete(void* ptr);
    static void* Alloc(size_t bytes); // (inferred)
    static CSimpleFrame* Create(CSimpleFrame* parent);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void InitializeGame();
    static void RegisterScriptMethods(lua_State* L);
    static void RenderCallback(void* param);

    int32_t m_blipFrameLevel;
    CSimpleTexture* m_playerTexture;
    float m_facing;
    CScriptRegion* m_compassTexture;
    uint32_t m_lastUpdateTime;

    ~CGMinimapFrame() override;
    int32_t GetScriptMetaTable() override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void PostLoadXML(XMLNode* node, CStatus* status) override;
    void OnLayerUpdate(float elapsedSec) override;
    int32_t OnLayerTrackUpdate(const CMouseEvent& evt) override;
    void OnFrameRender(CRenderBatch* batch, uint32_t layer) override;
    void OnLayerCursorExit(int32_t motion, BOOL releaseMouse) override;
    bool UpdateScale(bool force) override;

    CGMinimapFrame(CSimpleFrame* parent);
    void Render();
    void SetCompassRotation(float rotation);
    void UpdateQuads(const C2Vector& center, float scale);
    void RenderGroupBlips(const C44Matrix& rotation);
    void RenderVehicleBlips(const C44Matrix& rotation);
    void RenderOverlay(const C44Matrix& rotation);
    void RenderPartyBlips(const C44Matrix& rotation);
    void RenderRaidArrows(const C44Matrix& rotation);
    void UpdateRotation(float facing);

    private:
    static void MinimapTextureCallback(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t d, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);
    void RenderInside(float scale, const C2Vector* center, const CImVector* color);
    static void RenderInsideTexture(const CImVector* color);
    static void RenderInsideSortQuads(MINIMAPTILE** head);
    static void RenderInsideQuad(MINIMAPTILE* tile, const CImVector* color);
    static C2Vector WorldPosToMinimapFrameCoords(C3Vector center, float radius, float x, float y, float scale, float width);
    void RenderObjectBlips(const C44Matrix& rotation, bool tracked);
    static int32_t ObjectEnumProc(WOWGUID guid, void* param);
};

void MinimapRegisterScriptFunctions();
void MinimapUnregisterScriptFunctions();

void MinimapInitialize(int32_t mapId);
int32_t MinimapUpdate(CMapEntity* entity, int32_t mapId, const C3Vector* position, C2Vector* center, float* scale, MINIMAPTILE* tiles, MINIMAPINDOOR* indoor, BOOL force);
TSGrowableArray<AreaPOIRec*>* MinimapGetPOI(int32_t* changed);
float MinimapGetViewRadius();
AreaPOIRec* MinimapGetGossipPoi();
void UpdatePointsOfInterest();
void RefreshWorldStatePOIs(uint32_t state);
void MinimapShutdown();
void MinimapSetDynamicPOI(int32_t index, int32_t flags, float x, float y, int32_t icon, int32_t importance, const char* name);
void MinimapSetCorpsePOI(float x, float y);
void MinimapSetSpiritHealerPOI(float x, float y);

int32_t MinimapGetZoom();
int32_t MinimapGetZoomLevels();

extern HTEXTURE s_arrowStaticTexture;
extern HTEXTURE s_arrowCorpseTexture;
extern HTEXTURE s_arrowPOITexture;
extern HTEXTURE s_minimapMaskTexture;
extern HTEXTURE s_classBlipTexture;
extern HTEXTURE s_objectBlipTexture;
extern HTEXTURE s_iconTexture;

void MinimapSetZoom(uint32_t zoom);

#endif
