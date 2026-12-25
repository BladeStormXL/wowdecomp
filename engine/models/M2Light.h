#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/models/Types.h"

class CM2Light;
class CM2Scene;

class CM2Light {
    public:
    CM2Scene* m_scene;
    uint32_t m_stamp;
    M2LIGHTTYPE m_type;
    C3Vector m_pos;
    C3Vector m_viewPos;
    C3Vector m_dir;
    C3Vector m_ambColor;
    C3Vector m_dirColor;
    C3Vector m_specColor;
    float m_constantAttenuation;
    float m_linearAttenuation;
    float m_quadraticAttenuation;
    uint32_t m_visible;
    CM2Light** m_lightPrev;
    CM2Light* m_lightNext;

    CM2Light();
    ~CM2Light();
    void GxLightSet(uint32_t index);
    void Initialize(CM2Scene* scene);
    void Link();
    void SetDirection(const C3Vector& dir);
    void SetLightType(M2LIGHTTYPE type);
    void SetPosition(const C3Vector& pos);
    void SetVisible(BOOL visible);
    void Unlink();
};

class CM2Lighting {
    public:
    // Partial native flag domain; m_flags also preserves unrepresented bits.
    enum FLAGS : uint32_t {
        CAMERA_SPACE_READY = 0x1,
        SUNLIGHT_READY = 0x2,
        INTERIOR = 0x8,
        SHADOW_MAP_ALLOWED = 0x10,
        ABOVE_LIQUID = 0x20,
        BELOW_LIQUID = 0x40,
        LIQUID_SIDES_MASK = 0x60,
    };

    CM2Scene* m_scene;
    CAaSphere m_sphere4;
    uint32_t m_flags;
    C3Vector m_redDirectionSum; // Direction sums weighted by R/G/B; view space when a scene is present.
    C3Vector m_greenDirectionSum;
    C3Vector m_blueDirectionSum;
    C3Vector m_luminanceDirectionSum; // Direction weighted by 0.212671 R + 0.71516 G + 0.072169 B.
    C3Vector m_diffuseColorSum; // Sum of the input diffuse colors before directional reduction.
    C3Vector m_sunAmbient;
    C3Vector m_sunDiffuse;
    C3Vector m_sunSpecular;
    C3Vector m_sunDir;
    CM2Light* m_lights [4];
    float m_lightDist [4];
    uint32_t m_lightCount;
    float m_fogStart;
    float m_fogEnd;
    float m_fogScale;
    float m_fogDensity;
    C3Vector m_fogColor;
    C4Plane m_liquidPlane; // CameraSpace transforms this split plane when both liquid-side bits are set.
    /// Of ModelGroups: the last pass it was in, and its place there.
    uint32_t m_groupPass = 0;
    uint32_t m_groupNumber = 0;
    /// The fog is that of the rooms, not that of the view.
    bool m_hasRoomFog = false;

    CM2Lighting();
    CM2Lighting(const CAaSphere& sphere);
    CM2Lighting(const C3Vector& position);
    void Reset();
    void AddAmbient(const C3Vector& color);
    void AddDiffuse(const C3Vector& color, const C3Vector& dir);
    void AddLight(CM2Light* light);
    void CameraSpace();
    int32_t GetPointLight(uint32_t index, C3Vector& pos, C3Vector& color, C3Vector& attenuation);
    int32_t GetSunLight(C3Vector& dir, C3Vector& ambient, C3Vector& diffuse, C3Vector& specular);
    void Initialize(CM2Scene* scene, const CAaSphere& sphere);
    void SetFog(const C3Vector& color, float start, float end);
    void SetFog(const C3Vector& color, float start, float end, float density);
    void SetupGxFog();
    void SetupGxLights(const C3Vector* origin);
    void SetupSunlight();
};
