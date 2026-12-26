#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <windows.h>
#include "engine/base/Handle.h"
#include "engine/graphics/device/Types.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/cmath.h"
#include "engine/math/CRange.h"
#include "engine/math/CImVector.h"
#include "engine/math/cpriorityq.h"
#include "engine/storm/stpl.h"
#include "engine/services/Types.h"
#include "game/world/lighting/LightState.h"

class LightFloatBandRec;
struct LightParamsRow;

class C2Vector;
class C3Vector;
class CImVector;
class CM2Model;
class CM2Scene;
class CGxQuery;
class C44Matrix;
class CPortalView;
namespace DayNight { class DNPlanet; }
struct LightRow;
struct LightSkyboxRow;

// 3.3.5 typeid name: g_areaLights is a TSGrowableArray<LightRef> of 4-byte
// elements (member name inferred).
struct LightRef {
    const LightRow* m_rec;
};

struct DNKeyframe {
    float m_time;
    float m_value;
};

namespace DayNight {
struct CurrentLight {
    // Interpolated color slot counts (inferred names).
    static const uint32_t NUM_SKY_COLORS = 6;
    static const uint32_t NUM_SUN_CLOUD_COLORS = 5;
    static const uint32_t NUM_WATER_COLORS = 4;

    struct SkyboxBlend {
        uint32_t m_id;
        float m_weight;
        /// The row of the id. The 3.3.5 file and the newer one may both have a row of one id: the id alone does not say which.
        const LightSkyboxRow* m_row = nullptr;
    };

    CImVector ambient;
    CImVector diffuse;
    CImVector ShadowOpacity;
    CImVector skyColors [NUM_SKY_COLORS];
    CImVector sunCloudColors [NUM_SUN_CLOUD_COLORS];
    CImVector waterColors [NUM_WATER_COLORS];
    float FogEnd;
    float fogStartMul;
    float fogRate;
    float highlightSky;
    float glow;
    float floatBand2;
    float cloudDensity;
    float floatBand4;
    float floatBand5;
    float waterShallowAlpha;
    float waterDeepAlpha;
    float oceanShallowAlpha;
    float oceanDeepAlpha;
    SkyboxBlend skyboxes [3];
    uint32_t cloudTypeId;
    float cloudWeight;
    /// The ambient light from the horizon and from the ground. The 3.3.5 bands have one ambient: both are then that one.
    CImVector horizonAmbient;
    CImVector groundAmbient;
    /// The colour of the sun as the tables have it, black where a place wants none: a black hour is mixed as black, not left out as elsewhere.
    /// sunCloudColors[0] has another there, for the sky that draws a sun all the same.
    CImVector givenSun;
    /// The Light row and the LightParams row with the most weight in what was blended; 0 for none.
    uint32_t lightId = 0;
    uint32_t paramsId = 0;
    /// The row of `paramsId`: the 3.3.5 file and the newer one may both have a row of one id.
    const LightParamsRow* params = nullptr;
    /// The fog before CalcColors gave FogEnd, fogStartMul and fogRate the shape that is drawn. Nothing draws from it.
    GivenFog givenFog;

    CurrentLight();
    CurrentLight& operator=(const CurrentLight& source);
};
}

namespace DayNight {
struct DNOverrideSky : public TSHashObject<DNOverrideSky, HASHKEY_STRI> {
    CM2Model* m_model;
    uint32_t m_animLengthMs;
    uint32_t m_lastTimeOfDay;
    uint32_t m_flags; // LIGHT_SKYBOX_FLAGS

    DNOverrideSky();
};
}

namespace DayNight {
struct DNClouds {
    float m_sharpness;
    float m_densityOverride;
    uint8_t m_density;
    uint8_t m_lod;
    uint8_t m_fullUpdate;
    uint8_t m_texIndex;
    float m_animSpeed;
    uint32_t m_rowsPerUpdate;
    uint32_t m_row;
    EGxTexFormat m_texFormat;
    uint32_t m_size;
    uint32_t m_shift;
    uint32_t m_mask;
    uint32_t m_octaves;
    uint32_t m_enabled;
    TSFixedArray<CImVector> m_texels;
    TSFixedArray<uint8_t> m_densities;
    TSFixedArray<float> m_prevRow;
    TSFixedArray<C3Vector> m_verts;
    TSFixedArray<C2Vector> m_texCoords;
    TSFixedArray<CImVector> m_colors;
    TSFixedArray<uint16_t> m_indices;
    uint16_t m_nIndices;
    uint16_t m_nVerts;
    uint16_t m_animFrame;
    uint16_t unused_008A;
    float m_animTime;
    HTEXTURE m_textures [2];

    static void __stdcall Collide(const C3Vector& origin, const C3Vector* dir, C3Vector* out);
    static void Update();

    DNClouds();
    void GenSphere(float radius);
    void Render();
    void SetLOD(uint32_t lod, uint32_t rowsPerUpdate);
    void SetSharpness(float sharpness);
    void SetupBumpMap(C3Vector* shadeColor, C3Vector* sunColor, C3Vector* baseColor, C3Vector* sunPos, float* intensity);
    void UpdateTextureAnimation();
    float GetDensity(const C3Vector* position, float scale);

    private:
    static void Callback_GxTex(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);
    void WorldToTexture(const C3Vector* world, C2Vector* uv);
};
}

namespace DayNight {
// 12213 RTTI: DNGlare : GlareBase. 0.5.3 puts the vtable and the common glare
// state in GlareBase (Update, Render, IsVisible) and the fade curve and ranges in
// DNGlare; GetOcclusionFade takes the IsVisible slot here.
class GlareBase {
    public:
    static int32_t m_masterEnable;

    CGxQuery* m_occlusionQuery;
    uint32_t m_enable;
    C3Vector m_position;
    CImVector m_color;
    HTEXTURE m_texture;
    float m_baseScale;
    float m_scale;
    float m_fadeInRate;
    float m_fadeOutRate;
    float m_fade;
    float m_fadeTarget;
    uint32_t m_skipOcclusionOnce;
    float unused_003C[8];
    uint32_t unused_005C[4];
    uint32_t m_occlusionPixels;

    virtual void Update(float deltaSec) = 0;
    virtual void Render() = 0;
    virtual float GetOcclusionFade() = 0;
};

struct DNGlare : public GlareBase {
    DNKeyframe m_alphaCurve [4];
    CRange m_scaleRange;
    float m_minDot;
    CRange m_alphaRange;
    float m_screenGlow;
    DayNight::DNPlanet* m_planet;

    void Update(float deltaSec) override;
    void Render() override;
    float GetOcclusionFade() override;
    virtual float GetCloudDensityFade() = 0;
    virtual float GetLiquidDepthFade();

    DNGlare();
    void Destroy();
    void Initialize(const char* fileName);
    float GetQueryOcclusion();
    float GetPointOcclusion();
};

class DNSunGlare : public DNGlare {
    protected:
    float GetCloudDensityFade() override;
};

class DNMoonGlare : public DNGlare {
    public:
    float GetCloudDensityFade() override;
};

void Billboard(C44Matrix& matrix, const C3Vector& direction);
}

namespace DayNight {
class DNPlanet {
    public:
    C3Vector m_pos;
    CImVector m_color;
    HTEXTURE m_texid;
    float m_scale;
    float m_baseScale;
    float m_period;

    void Destroy();
    void GenGeometry(C3Vector* verts, C2Vector* texCoords, CImVector* colors, uint16_t* indices, uint32_t* vertCount, uint32_t* indexCount);
    void ClipGeometry(C3Vector* verts, C2Vector* texCoords, CImVector* colors, uint16_t* indices, uint32_t* vertCount, uint32_t* indexCount);
    void Initialize(const char* fileName);
    void Render();
};
}

namespace DayNight {
struct DNPlanets {
    DayNight::DNPlanet m_sun;
    DayNight::DNPlanet m_moon;
    DayNight::DNPlanet m_moon2;
    uint32_t unused_0060;
    uint32_t unused_0064;
    uint32_t unused_0068;
    uint32_t unused_006C;
};
}

namespace DayNight {
struct DNSky {
    TSFixedArray<C3Vector> m_geoVerts;
    TSFixedArray<CImVector> m_clrVerts;
    TSFixedArray<uint16_t> m_indices;
    uint32_t m_sphThetaTess;
    uint16_t m_nVerts;
    uint16_t m_nIndices;
    float m_sphRadius;

    void Render();
    void GenSphere(float sphRadius);
    void SetColors();
};
}

namespace DayNight {
class DNStars {
    public:
    CM2Scene* m_scene;
    CM2Model* m_model;
    CImVector m_color;
    C3Vector m_position;
    uint32_t m_lastTimeMs;

    void Destroy();
    void Initialize();
    void Render();
    void Update();
    /// How much of them is seen at this hour, from 0 to 1.
    float Shown() const { return this->m_color.a < 2 ? 0.0f : this->m_color.a / 255.0f; }
};
}

namespace DayNight {
    float InterpFloatBand(const LightFloatBandRec* rec, int32_t now, int32_t bandIndex);
    float CalcIndividualColorFromDBRec(int32_t time, const LightParamsRow* params, int32_t band);
    /// True when the light comes from LightData rows: its fog then has the shape of the fog mode already.
    bool LoadLightingBands(int32_t time, CurrentLight* light, const LightParamsRow* params);
    float CalcFogRate(float fogStart, float fogEnd);
    void CalcColors(int32_t time, CurrentLight* light, const LightParamsRow* params);
    void BlendColors(CurrentLight* dst, const CurrentLight* src, float t);
    const LightParamsRow* GetLightParams(const LightRow* light, int32_t param);
    void SetLightColors();
    DNOverrideSky* GetOverrideSky(const char* path, uint32_t flags);
    void LoadMap(int32_t mapId);
    void LightLoad(TSGrowableArray<LightRef>& lights, int32_t mapId);
    void ColorLerpBytes(CImVector* out, const CImVector* a, const CImVector* b, float t);
    void BlendOutputs(CurrentLight* dst, const CurrentLight* src, float t);
    /// The colours of one light at the time of day, with its storm. False when the light is left out: it has no set
    /// of clear weather the tables have, and `dst` is as it was.
    bool BlendAreaLightColors(CurrentLight* dst, const LightRow* light, int32_t underwater);
    void BlendAreaLight(CurrentLight* dst, const LightRow* light, int32_t underwater, float maxFade);
    void BlendZoneLight(CurrentLight* dst, const LightRow* light, int32_t underwater, float maxFade, float distPct);
    void DoAreaLights(CurrentLight* light, int32_t underwater);
    void UpdateFog();
    /// The part the light of the place has in the fog of the last UpdateFog, DNInfo::fog, from 0 to 1: State tells that light too.
    /// The rest is that of the room the camera is in, DNInfo::fogGroup, which grows with the way from the door. It is 0 where a
    /// script gives the fog, in a liquid that makes it denser or has it from the room, and under an effect that changes its colour.
    float FogPartOfPlace();
    /// The way the light of the sun travels at a time of the day, from 0 at midnight to 1 at the next, in the axes of
    /// the world. Its length is near 1, not 1: it is made with the quick sine and cosine of the 3.3.5 client. It is
    /// worked out here and nowhere else, for every map: the lights of the world and the state both take it from
    /// SetDirection.
    C3Vector SunDirection(float dayProgression);
    void SetDirection();
    void UpdateLighting();
    /// The light of the frame for a camera in the liquid named, 0 for none, that deep in it. UpdateLighting asks the
    /// world for the two.
    void UpdateLightingIn(int32_t liquidStatus, float liquidDepth);
    /// Writes the state the rest of the world reads, from the colours and the direction of this frame.
    void PublishLightState();
    void Update(int32_t reset, const C3Vector* cameraPos);
    void SetColors(int32_t liquidStatus, float liquidDepth);
    void SetPlanets();
    CImVector DarkenColor(CImVector color, float scale);
    float InterpTable(const C2Vector* table, uint32_t count, float t);
    void SetOverrideFog(float startScalar, float end, CImVector color, BOOL showSky);
    void ClearOverrideFog();
    void SetOverrideLightParamsID(uint32_t id);
    void ClearOverrideLightParamsID();
    void SetFogMode(int32_t mode);
    /// 0 for a fog that is a straight line, 1 for one that is a curve to the far clip: see FogCurve.
    int32_t GetFogMode();
    void UnloadMap();
    void ClearLightFlag(int32_t bit); // LIGHT_FLAG_BIT
    void ResetFogAccumulators(bool updateClouds);
    void InitSunGlare();
    void InitMoonGlare();
    void FindAndAddZoneLight(const C3Vector* position);
    void SyncSkyAnimWithTime(DNOverrideSky* sky, int32_t minutes);
    /// Whether DrawSky would draw all of it now. A model that is loading, or whose programs are, leaves the sky behind it to be seen.
    bool CanDrawSky(const DNOverrideSky* sky);
    void DrawSky(DNOverrideSky* sky, float weight);
    int32_t GetFogOverride();
    void RenderGlares();
    void SetBlendSky(uint32_t index, const char* sky, int32_t flags, float alpha);
    void UpdateStars();
    void AddLightOverride(int32_t lightId, int32_t overrideId, uint32_t duration);
    void RemoveLightOverride(int32_t lightId, uint32_t duration);
    void RenderSky(CPortalView* view);
    /// The heights of the rings of the sky and of those of the clouds, in half turns from the top down to the bottom at 1, the top
    /// first, and how much of the clouds is seen at each of theirs, from 0 to 1. The horizon is at a quarter.
    std::span<const float> DomeHeights();
    /// The rings between the top of the sky and the horizon.
    constexpr uint32_t DOME_LIT_RINGS = 4;
    /// The colours of their vertices this frame, ring after ring from the highest, each from the second axis toward the first: with the
    /// light of dawn and dusk, which is stronger on one side than on the other, and with the flash of a lightning.
    std::span<const CImVector> DomeColours();
    std::span<const float> CloudHeights();
    std::span<const float> CloudAlphas();
}

struct SMOFog {
    // 0.5.3 symbol names; the two-entry layout and blend flag match 3.3.5.
    enum EFogs : int32_t {
        FOG = 0,
        UWFOG = 1, // underwater fog
        NUM_FOGS = 2,
    };

    enum EFlags : int32_t {
        F_IEBLEND = 0x1,
        // The next two are 3.3.5 additions, named after the LiquidType flags they answer.
        F_ALLOW_SLIME_FOG = 0x10, // Required for LIQUID_TYPE_FLAG_WMO_FOG_CONTROL_SLIME liquids to apply fog.
        F_ALLOW_UNDERWATER_FOG = 0x100, // Required for LIQUID_TYPE_FLAG_WMO_FOG_CONTROL liquids to use UWFOG.
    };

    struct Fog {
        float end;
        float startScalar;
        CImVector color;
    };

    class Fogs {
        public:
        Fog fog[NUM_FOGS];

        void Blend(const Fogs& fogs, float t);
    };

    uint32_t flags;
    C3Vector pos;
    float start;
    float end;
    Fogs fogs;
};

namespace DayNight {
    void ApplyFogSettings(const SMOFog::Fog* fog);
}

namespace DayNight {
struct AreaLightOverride {
    enum STATE : int32_t {
        FADE_IN = 1,
        FADE_OUT = 2,
    };

    uint32_t m_id;
    LightRow* m_light;
    float m_fade;
    STATE m_state;
    uint32_t m_lastTime;
    uint32_t m_duration;
};

class LightQE {
    public:
    static int32_t s_localSort;

    static bool HasHigherPriority(const LightQE& a, const LightQE& b);

    float dist;
    LightRef* subscript;
};

class LightQueue : public CPriorityQ<LightQE, LightQE> {
    public:
    LightQueue(const uint32_t* params);
    LightQE Pop();
    void Push(LightQE entry);
};

extern int32_t s_mapId;
extern int32_t g_forceFullUpdate;
// s_lightFlags bits; names inferred from the effect each bit drives.
enum LIGHT_FLAG_BIT : int32_t {
    LIGHT_FLAG_BIT_GLOW = 0, // Blends sky and fog toward the glow color by s_glowBlend.
    LIGHT_FLAG_BIT_ECLIPSE = 1, // Applies ApplyFogEclipse to both fogs.
};

enum LIGHT_FLAGS : int32_t {
    LIGHT_FLAG_GLOW = 1 << LIGHT_FLAG_BIT_GLOW,
    LIGHT_FLAG_ECLIPSE = 1 << LIGHT_FLAG_BIT_ECLIPSE,
};

extern int32_t s_lightFlags; // LIGHT_FLAGS
extern float s_glowBlend;
extern DNStars g_stars;
extern DNSky g_sky;
extern DNClouds g_clouds;
extern DNPlanets g_planets;
extern DNSunGlare g_sunGlare;
extern DNMoonGlare g_moonGlare;
extern TSGrowableArray<LightRef> g_areaLights;
extern TSHashTable<DNOverrideSky, HASHKEY_STRI> g_overrideSky;
}

namespace DayNight {
inline CImVector InterpColor(const CImVector& a, const CImVector& b, float t) {
    CImVector color = a;
    uint8_t fraction = CMath::ftol_round_0_255_(t * 255.0f);

    if (fraction) {
        color.InterpColor(fraction, &b);
    }

    return color;
}
}

// Sky depth range, shared by DayNight.cpp and DayNightRender.cpp (inferred).
extern float s_skyMinZ;
extern float s_skyMaxZ;
