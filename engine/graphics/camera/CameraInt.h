#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/graphics/camera/DataMgrInt.h"
#include "engine/math/C3Vector.h"

class CRect;

class CAngle : public TManaged<float> {
    public:
    float m_cos;
    float m_sin;

    CAngle(float angle);
    void Set_(const float& angle) override;

    private:
    float ClampTo2Pi(float angle);
};

class CCamera : public CDataMgr {
    public:
    TManaged<C3Vector> m_position;
    TManaged<C3Vector> m_target;
    TManaged<float> m_distance;
    TManaged<float> m_zFar;
    TManaged<float> m_zNear;
    CAngle m_aoa;
    CAngle m_fov;
    CAngle m_roll;
    CAngle m_rotation;

    CCamera();
    ~CCamera() override;
    void SetupWorldProjection(const CRect& projectionRect, uint32_t flags);
};
