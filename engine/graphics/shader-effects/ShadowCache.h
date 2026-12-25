#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/graphics/shader-effects/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CFrustum.h"
#include "engine/math/geometry/CRect.h"
#include "engine/services/Types.h"

class CGxTex;
struct CShadowCacheQueryData;

using ShadowMatrixCallback = void (*)(C3Vector& center, float radius, C44Matrix& matrix, C3Vector& direction, int32_t band);
using ShadowFrustumCallback = void (*)(CFrustum& frustum, C44Matrix& matrix, const C3Vector& direction, CShadowCacheQueryData& data, int32_t band);
using ShadowQueryCallback = int32_t (*)(CShadowCacheQueryData& data, uint32_t frame);
using ShadowUpdateCallback = void (*)(const C3Vector& pos, BOOL useCullFrustum);
using ShadowRenderCallback = int32_t (*)(CShadowCacheQueryData& data, int32_t band, CGxTex* target, CGxTex* colorTarget, C3Vector& direction);

struct CShadowBand {
    HTEXTURE m_textures[2];
    float m_radius;
    float m_updateDistance;
    C3Vector m_lastPos;
    C3Vector m_pos;
    C3Vector m_dir;
    uint32_t m_updateCount;
    uint32_t m_current;
    /// TextureLevelsReturns when it was last drawn: it is kept while the camera stays.
    uint32_t m_returns;
    /// The light the map was drawn with: a map kept from an earlier frame is read with the light of its own time.
    C3Vector m_sunDir;

    CShadowBand();
};

struct CShadowCacheQueryData {
    // Caster classes CShadowQuery gathers for a band; names describe the 3.3.5 readers.
    enum QUERY_FLAGS : int32_t {
        QUERY_NONE = 0x0,
        QUERY_UNITS = 0x1, // Unit entities (CMapBaseObj::Type_Entity models).
        QUERY_INTERIOR = 0x2, // Interior pass: unit entities not flagged MAPOBJ_FLAG_EXTERIOR, below the cutoff height.
        QUERY_BILLBOARDED = 0x4, // Doodads with billboard bones; also required for MAPOBJ_FLAG_NO_DEPTH_SORT map object definitions.
        QUERY_STATIC = 0x8, // Other doodads and entities, and exterior WMO groups.
        QUERY_WORLD_MASK = QUERY_BILLBOARDED | QUERY_STATIC,
    };

    int32_t m_queryFlags[3]; // QUERY_FLAGS
    int32_t m_active[3];
    int32_t m_useCullFrustum[3];
    CAaBox m_extents[3];
    CFrustum m_frustums[3];
    CFrustum m_cullFrustums[3];
    CFrustum m_bandFrustums[3];
    CRect m_cullRects[3]; // Normalized scissor bounds, native minY/minX/maxY/maxX order.
    C3Vector m_pos[3];
    uint8_t m_textureIndex[3];
    float m_radius[3];
    float m_bounds[3][4];
    float m_texBounds[3][4];
    C44Matrix m_matrices[3];
    int32_t m_lastBand;
    BOOL m_useFrustum;

    CShadowCacheQueryData();
};

/**
 * Maps fitted to what the camera sees, in place of squares around the player: each is read up to a distance along the
 * view, and holds all that casts on its part of the view.
 */
struct ShadowFit {
    bool on = false;
    /// 1 to CShadowCache::NUM_MAPS.
    uint32_t maps = 0;
    /// Texels on a side of each map.
    uint32_t size = 0;
    /// The readers take many points around a place, for a soft edge, and mix two maps where they meet.
    bool soft = false;
    bool blend = false;
    /// How wide a soft edge is across the light, in yards, from a tenth of the shadow to nine tenths: the same whatever the map,
    /// its size and the distance.
    float softEdge = 0.0f;
    /// That of a straight edge read in a disc of radius 1.
    static constexpr float DISC_EDGE = 1.374f;
    /// The distance along the view at which the last map ends, in yards.
    float reach = 0.0f;

    bool operator==(const ShadowFit&) const = default;
};

class CShadowCache {
    public:
    static const float s_bandRadius[3];
    static const float s_bandUpdateDistance[3];
    static C4Vector s_cutoffPlane;
    static C4Vector s_cutoffPlaneDefault;
    static float s_debugAspect;
    static int32_t s_debugLevel;
    static CShadowBand s_extDynShadow;
    static CRect s_extDynShadowCullRect;
    static CShadowBand s_extShadowBands[3];
    static uint8_t s_frameCounter;
    static ShadowFrustumCallback s_frustumCallback;
    static HTEXTURE s_intDynShadow;
    static ShadowMatrixCallback s_matrixCallback;
    static BOOL s_needsRebuild;
    static C4Vector s_pcfOffsets[8];
    static ShadowQueryCallback s_queryCallback;
    static int32_t s_recreateTextures;
    static ShadowRenderCallback s_renderCallback;
    static EShadowMode s_shadowMode;
    static C4Vector s_shadowMatrices[12];
    /// Fitted to the view: the square of the map of the interiors, around the player, and what it is read with. Otherwise it
    /// is that of the detail map.
    static CShadowBand s_intSquare;
    static C4Vector s_intShadowMatrix[3];
    /// The number of that square for the matrix callback.
    static constexpr int32_t INTERIOR_BAND = -2;
    /// The number of shadow maps an exterior has: the detail map (s_extDynShadow), then the bands.
    static const uint32_t NUM_MAPS = 4;
    /// The last of them, drawn over several frames: each has a spare static map, to be drawn while the other is in use.
    static const uint32_t NUM_FAR_MAPS = 2;
    /// The casters that do not move, one map for each shadow map, larger than it by s_staticMargin texels on each side.
    /// The spares of the far maps come after them. Null when they are not kept apart.
    static HTEXTURE s_staticShadows[NUM_MAPS + NUM_FAR_MAPS];
    static uint32_t s_staticMargin;
    /// Whether to keep them apart, for the modes that draw every caster each frame.
    static BOOL s_useStaticShadows;
    /// How many maps fitted to the view, from the nearest on, have no static map and are drawn whole each frame.
    static uint32_t s_wholeEachFrame;
    /// Draws the maps in place of Update when there are static ones.
    static ShadowUpdateCallback s_updateCallback;
    /// Grows each time the content of the maps is lost.
    static uint32_t s_generation;
    /// What is asked of the maps fitted to the view, and whether they are in use: only for the modes with maps of the
    /// world, with depth maps and an update callback.
    static ShadowFit s_fit;
    static bool IsFitted();
    /// The depth texture of a map of the outside, the one that is whole. One that is not in use is where the last one is, and has
    /// none: it is that of the last one.
    static HTEXTURE GetOutsideMap(uint32_t map);
    /// The update callback draws the maps: they are fitted to the view, or they have static ones.
    static bool UsesUpdateCallback();
    /// The maps in use, the smallest part of the world first. NUM_MAPS unless they are fitted to the view.
    static uint32_t s_mapCount;
    /// The first of the maps of many casters, drawn over several frames, each with a spare static map: the last
    /// NUM_FAR_MAPS, but never the first map. s_mapCount when there is none.
    static uint32_t FirstFarMap();
    /// Fitted to the view: up to which distance along the view each map is read.
    static float s_splits[NUM_MAPS];
    /// Fitted to the view: what a reader takes off its depth in each map, in the units of the world.
    static float s_depthOffsets[NUM_MAPS];
    static float s_shadowScale;
    static uint32_t s_shadowSize;
    static const char* s_shadowModeDescs[NUM_SHADOW_MODES + 1];
    static const uint32_t s_shadowValues[NUM_SHADOW_MODES + 1];
    static C3Vector s_sunDir;
    static C4Vector s_sunDirViewSpace;
    static float s_textureSize[2];

    static void ClearBandTextures();
    static void Destroy();
    static void GatherBands(CShadowCacheQueryData& data, const C3Vector& pos, CFrustum& frustum, BOOL useCullFrustum);
    static uint32_t GetMaxShadowMode();
    static EShadowMode GetShadowMode();
    static const char* GetShadowModeDesc(uint32_t mode);
    static uint32_t GetShadowValue();
    static void Init();
    static int32_t Initialize();
    static void InitPcfOffsets();
    static void __fastcall NotifyTexturesRecreate();
    static void PostUpdate();
    static void PreUpdate(const C3Vector& sunDir);
    static void RenderBands(CShadowCacheQueryData& data);
    static void SetDebugParams(float aspect, int32_t level);
    static void SetFrustumCallback(ShadowFrustumCallback callback);
    static void SetMatrixCallback(ShadowMatrixCallback callback);
    static void SetUpdateCallback(ShadowUpdateCallback callback);
    /// @param wholeEachFrame  see s_wholeEachFrame
    static void SetUseStaticShadows(BOOL use, uint32_t wholeEachFrame);
    /// The maps are made again when it changes what they are.
    static void SetFit(const ShadowFit& fit);
    static void SetQueryCallback(ShadowQueryCallback callback);
    static void SetRenderCallback(ShadowRenderCallback callback);
    static void SetShadowMapDetailDoodad();
    static void SetShadowMapGenericGlobal();
    static void SetShadowMapGenericInterior(int32_t interior);
    static void SetShadowMapTerrain();
    static int32_t SetShadowMode(EShadowMode mode);
    static void SetShadowScale(float scale);
    static int32_t Update(const C3Vector& pos, BOOL useCullFrustum);
    static int32_t ValidateShadowMode(EShadowMode mode);
};
