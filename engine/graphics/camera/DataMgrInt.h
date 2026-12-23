#ifndef ENGINE_SOURCE_SERVICES_DATAMGRINT_H
#define ENGINE_SOURCE_SERVICES_DATAMGRINT_H

#include <cstddef>
#include <cstdint>
#include "engine/base/Handle.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"

class CBaseManaged {
    public:
    // Internal managed-value tag; zero is the base constructor's initial value.
    // 0.5.3 named this ManagedTypeIds (__int32): UNKNOWN=0, ALPHACOLOR=1,
    // COLOR=2, COORD=3, C33MATRIX=4, INT=5, FLOAT=6, DATATYPEIDS=7.
    // VECTOR3 below corresponds to the older COORD name. No 3.3.5 camera
    // producers/consumers were located for ALPHACOLOR, COLOR, C33MATRIX or INT;
    // this does not establish that they are unused outside the recovered paths.
    // Keep the current tag byte: the older enum's width is not its storage width.
    enum DATA_TYPE : uint8_t {
        UNKNOWN_0 = 0,
        VECTOR3 = 3,
        FLOAT = 6,
        DATATYPEIDS = 7,
    };

    enum : uint8_t {
        ALWAYSUPDATE = 0x1,
        READONLY = 0x2,
        REQUIRESUPDATE = 0x4,
        UPDATED = 0x8,
    };

    CBaseManaged();
    virtual ~CBaseManaged();
    virtual void Update(float time);
    virtual void Validate(float time);

    DATA_TYPE GetDataTypeId() const { return this->m_dataTypeId; } // (inferred)
    bool HasFlag(uint8_t flag) const { return (this->m_flags & flag) != 0; } // (inferred)
    void ClearUpdate() { // (inferred)
        this->m_updateFcn = nullptr;
        this->m_updateData = nullptr;
        this->m_updatePriority = 0.0f;
    }

    private:
    friend class CDataMgr; // (inferred)
    TSLink<CBaseManaged> m_link;
    DATA_TYPE m_dataTypeId;

    protected:
    uint8_t m_flags;
    void (*m_updateFcn)(float, void*, void*);
    void* m_updateData;

    private:
    float m_updatePriority;
};

template <class T>
class TManaged : public CBaseManaged {
    public:
    T m_data;

    TManaged(const T& value);
    virtual void Update(float time);
    virtual void Validate(float time);
    virtual void Set_(const T& angle);
};

class CDataMgr : public CHandleObject {
    public:
    CDataMgr(uint32_t count);
    virtual ~CDataMgr();
    CBaseManaged* GetManagedField(uint32_t fieldId) const { // (inferred)
        return fieldId < this->m_managedArray.Count() ? this->m_managedArray.m_data[fieldId] : nullptr;
    }

    private:
    void InsertByPriority(CBaseManaged* data);

    TSFixedArray<CBaseManaged*> m_managedArray;
    TSExplicitList<CBaseManaged, offsetof(CBaseManaged, m_link)> m_updateList;

    protected:
    void AddManaged(TManaged<C3Vector>* manage, uint32_t fieldId, uint8_t flags);
    void AddManaged(TManaged<float>* manage, uint32_t fieldId, uint8_t flags);
    void AddManaged(CBaseManaged* manage, uint32_t fieldId, uint8_t flags, CBaseManaged::DATA_TYPE dataTypeId);
};

template <class T>
inline TManaged<T>::TManaged(const T& value) {
    this->m_data = value;
}

template <class T>
inline void TManaged<T>::Set_(const T& value) {
    if (value != this->m_data) {
        this->m_flags |= CBaseManaged::UPDATED;
        this->m_data = value;
    }
}

template <class T>
inline void TManaged<T>::Update(float time) {
    if (this->m_updateFcn) {
        T value = this->m_data;
        this->m_updateFcn(time, this->m_updateData, &value);
        this->Set_(value);
    }

    this->m_flags &= ~CBaseManaged::REQUIRESUPDATE;
}

template <class T>
inline void TManaged<T>::Validate(float time) {
    if (this->m_updateFcn) {
        T data = this->m_data;
        T saved = this->m_data;
        this->m_updateFcn(time, this->m_updateData, &data);

        if (data != saved) {
            DebugValidate("data == saved");
            SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
            return;
        }
    }

    this->m_flags &= ~CBaseManaged::REQUIRESUPDATE;
}

#endif
