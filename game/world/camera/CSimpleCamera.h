#ifndef WOW_SOURCE_UIUTIL_CSIMPLECAMERA_H
#define WOW_SOURCE_UIUTIL_CSIMPLECAMERA_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/CRange.h"
#include "engine/math/C33Matrix.h"

class CM2Scene;
class CRect;

class CSimpleCamera {
    public:
    void SetFacing(const C3Vector& forward);
    void SetFacing(const C3Vector& forward, const C3Vector& up);
    CM2Scene* m_scene;
    C3Vector m_position;
    C33Matrix m_facing;
    CRange m_clipRange;
    float m_fov;
    float m_aspect;

    virtual float FOV() const;
    virtual C3Vector Forward() const;
    virtual C3Vector Right() const;
    virtual C3Vector Up() const;

    CSimpleCamera(float nearZ, float farZ, float fov);
    ~CSimpleCamera();
    CM2Scene* GetScene();
    void SetFacing(float yaw, float pitch, float roll);
    void SetScreenAspect(const CRect& rect);
    void SetGxProjectionAndView(const CRect& projectionRect);
};

#endif
