#include "engine/math/cmath.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <new>
#include "engine/graphics/camera/Camera.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/graphics/camera/CameraInt.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CRect.h"

inline void CDataMgr::AddManaged(CBaseManaged* manage, uint32_t fieldId, uint8_t flags, CBaseManaged::DATA_TYPE dataTypeId) {
    STORM_ASSERT(manage);
    STORM_ASSERT(fieldId < m_managedArray.Count());
    STORM_ASSERT(dataTypeId < CBaseManaged::DATATYPEIDS);

    manage->m_flags = flags;
    manage->m_dataTypeId = dataTypeId;
    this->m_managedArray[fieldId] = manage;

    if (flags & CBaseManaged::ALWAYSUPDATE) {
        this->InsertByPriority(manage);
    }
}

static void GetManagedValue(HDATAMGR mgr, uint32_t fieldId, float* value, CBaseManaged::DATA_TYPE dataTypeId) {
    STORM_ASSERT(mgr);
    CDataMgr* mgrPtr = reinterpret_cast<CDataMgr*>(mgr);
    CBaseManaged* data = value && mgrPtr ? mgrPtr->GetManagedField(fieldId) : nullptr;
    if (!data || data->GetDataTypeId() != dataTypeId) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (data->HasFlag(CBaseManaged::REQUIRESUPDATE)) {
        if (data->HasFlag(CBaseManaged::READONLY)) {
            data->Validate(0.0f);
        } else {
            data->Update(0.0f);
        }
    }

    *value = static_cast<TManaged<float>*>(data)->m_data;
}

float DataMgrGetFloat(HDATAMGR mgr, uint32_t fieldId) {
    float value = 0.0f;
    GetManagedValue(mgr, fieldId, &value, CBaseManaged::DATA_TYPE::FLOAT);

    return value;
}

static void GetManagedValue(HDATAMGR mgr, uint32_t fieldId, C3Vector* value, CBaseManaged::DATA_TYPE dataTypeId) {
    STORM_ASSERT(mgr);
    CDataMgr* mgrPtr = reinterpret_cast<CDataMgr*>(mgr);
    CBaseManaged* data = value && mgrPtr ? mgrPtr->GetManagedField(fieldId) : nullptr;
    if (!data || data->GetDataTypeId() != dataTypeId) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (data->HasFlag(CBaseManaged::REQUIRESUPDATE)) {
        if (data->HasFlag(CBaseManaged::READONLY)) {
            data->Validate(0.0f);
        } else {
            data->Update(0.0f);
        }
    }

    *value = static_cast<TManaged<C3Vector>*>(data)->m_data;
}

void DataMgrGetCoord(HDATAMGR mgr, uint32_t fieldId, C3Vector* value) {
    GetManagedValue(mgr, fieldId, value, CBaseManaged::DATA_TYPE::VECTOR3);
}

void DataMgrSetCoord(HDATAMGR mgr, uint32_t fieldId, const C3Vector& value, uint32_t keepMask) {
    C3Vector current(0.0f, 0.0f, 0.0f);
    GetManagedValue(mgr, fieldId, &current, CBaseManaged::DATA_TYPE::VECTOR3);

    C3Vector newValue((keepMask & 0x1) ? current.x : value.x, (keepMask & 0x2) ? current.y : value.y, (keepMask & 0x4) ? current.z : value.z);

    STORM_ASSERT(mgr);
    CDataMgr* mgrPtr = reinterpret_cast<CDataMgr*>(mgr);
    CBaseManaged* manage = mgrPtr ? mgrPtr->GetManagedField(fieldId) : nullptr;
    if (!manage || manage->GetDataTypeId() != CBaseManaged::DATA_TYPE::VECTOR3 || manage->HasFlag(CBaseManaged::READONLY)) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    TManaged<C3Vector>* data = static_cast<TManaged<C3Vector>*>(manage);
    data->ClearUpdate();
    data->Set_(newValue);
}

void DataMgrSetFloat(HDATAMGR mgr, uint32_t fieldId, float val) {
    STORM_ASSERT_FLOAT(CMath::finite_(val), val); // 12213 DataMgr.cpp:258; parameter name from it.
    STORM_ASSERT(mgr);
    CDataMgr* mgrPtr = reinterpret_cast<CDataMgr*>(mgr);
    CBaseManaged* manage = mgrPtr ? mgrPtr->GetManagedField(fieldId) : nullptr;
    if (!manage || manage->GetDataTypeId() != CBaseManaged::DATA_TYPE::FLOAT || manage->HasFlag(CBaseManaged::READONLY)) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    TManaged<float>* data = static_cast<TManaged<float>*>(manage);
    data->ClearUpdate();
    data->Set_(val);
}

void CDataMgr::InsertByPriority(CBaseManaged* data) {
    for (CBaseManaged* node = this->m_updateList.Head(); node; node = this->m_updateList.Next(node)) {
        if (node->m_updatePriority <= data->m_updatePriority) {
            this->m_updateList.LinkNode(data, TSLIST_LINK_BEFORE, node);
            return;
        }
    }

    this->m_updateList.LinkToTail(data);
}

void CDataMgr::AddManaged(TManaged<C3Vector>* manage, uint32_t fieldId, uint8_t flags) {
    this->AddManaged(manage, fieldId, flags, CBaseManaged::DATA_TYPE::VECTOR3);
}

void CDataMgr::AddManaged(TManaged<float>* manage, uint32_t fieldId, uint8_t flags) {
    this->AddManaged(manage, fieldId, flags, CBaseManaged::DATA_TYPE::FLOAT);
}
