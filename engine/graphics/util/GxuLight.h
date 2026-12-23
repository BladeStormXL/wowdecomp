#ifndef ENGINE_SOURCE_GXU_GXULIGHT_H
#define ENGINE_SOURCE_GXU_GXULIGHT_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/CGxLight.h"
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "engine/math/cpriorityq.h"

struct CGxuLight;
struct CLightList;

class CGxuLightLink {
    public:
    CGxuLight* m_light;
    CLightList* m_list;
    float m_fitness;
    TSLink<CGxuLightLink> m_lightLink;
    TSLink<CGxuLightLink> m_listLink;

    ~CGxuLightLink();
};

struct CGxuLight : public TSLinkedNode<CGxuLight> {
    CGxLight m_light;
    uint32_t m_index;
    uint32_t m_frame;
    int32_t m_lockCount;
    TSExplicitList<CGxuLightLink, offsetof(CGxuLightLink, m_lightLink)> m_links;

    CGxuLight();
    ~CGxuLight();
    float CalcIntensity(const C3Vector& point, float linearAttenuation, float quadraticAttenuation);
    void ClearLinks();
    CGxuLightLink* NewLink();
};

struct CLightList : public TSHashObject<CLightList, HASHKEY_DWORD> {
    TSExplicitList<CGxuLightLink, offsetof(CGxuLightLink, m_listLink)> m_links;

    ~CLightList();
};

class CGxuLightQueue : public CPriorityQ<CGxuLight*, CGxuLight> {
    public:
    CGxuLightQueue(const uint32_t (&params)[2]);
};

extern void (*GxuLightInitialize)();
extern void (*GxuLightShutdown)();
extern CGxuLight* (*GxuLightCreate)();
extern void (*GxuLightDestroy)(CGxuLight* light);
extern CGxLight* (*GxuLightLock)(CGxuLight* light);
extern void (*GxuLightUnlock)(CGxuLight* light);
extern void (*GxuLightApply)(float x, float y, int32_t unused, const C3Vector& viewPos, uint32_t maxLights);
extern int32_t (*GxuLightGetEnabled)(CGxuLight* light);
extern void (*GxuLightSetEnabled)(CGxuLight* light, bool enabled);
extern void (*GxuLightSetMaxLights)(uint32_t maxLights);
extern float (*GxuLightGetGridSize)();
extern void (*GxuLightSetGridSize)(float gridSize);
extern void (*GxuLightInvalidate)();

#endif
