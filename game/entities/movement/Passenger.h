#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/C4Quaternion.h"
#include "engine/storm/stpl.h"
#include "game/entities/objects/WGUID.h"

class C44Matrix;

#pragma pack(push, 4)
class CPassenger {
    public:
    // Runtime passenger kind and facing representation; raw storage remains a byte.
    enum : uint8_t {
        PASSENGER_NONE = 0,
        PASSENGER_MOVEMENT = 0x1,
        PASSENGER_QUATERNION_FACING = 0x2,
    };

    int32_t UsesQuat() const {
        return this->m_passengerFlags & PASSENGER_QUATERNION_FACING;
    }

    TSLink<void> m_link;
    protected:
    WOWGUID m_transportGUID;

    public:
    const WOWGUID& GetTransportGUID() const { return this->m_transportGUID; } // (inferred)
    C3Vector m_position;
    uint32_t unknown_001C;
    float m_facing;
    float m_pitch;
    const WOWGUID* m_ownerGuid;
    uint8_t m_passengerFlags;

    CPassenger(const WOWGUID& transportGuid, const C3Vector& position, const WOWGUID& ownerGuid);
    void PostInit(const C3Vector& position);
    void Reenable();
    void SetRawFacing(float facing) { // (inferred)
        STORM_ASSERT(!UsesQuat());
        this->m_facing = facing;
    }

    float GetFacing() const { // (inferred)
        STORM_ASSERT(!UsesQuat());
        return this->GetFacing(this->m_facing);
    }

    float GetRawFacing() const { // (inferred)
        STORM_ASSERT(!UsesQuat());
        return this->m_facing;
    }

    /** Only of a passenger whose facing is a rotation. */
    C4QuaternionCompressed GetPackedRotation() const {
        return std::bit_cast<C4QuaternionCompressed>(std::array<float, 2>{ this->m_facing, this->m_pitch });
    }

    /** Its facing is a rotation from now on, which takes the place of the facing and of the pitch. */
    void SetRotation(const C4QuaternionCompressed& rotation) {
        std::array<float, 2> packed = std::bit_cast<std::array<float, 2>>(rotation);
        this->m_facing = packed[0];
        this->m_pitch = packed[1];
        this->m_passengerFlags |= PASSENGER_QUATERNION_FACING;
    }

    void SetRotation(const C4Quaternion& rotation) {
        C4QuaternionCompressed packed;
        packed = rotation;
        this->SetRotation(packed);
    }

    float GetPitch() const { // (inferred)
        STORM_ASSERT(!UsesQuat());
        return this->m_pitch;
    }

    float GetFacing(float facing) const;
    float GetRawFacing(float facing) const;
    C3Vector GetPosition(const C3Vector& position) const;
    C3Vector GetRawPosition(const C3Vector& position) const;
    C4Quaternion GetRotation() const;
    float GetRawFacingFromRotation() const;
    float RemoveFromTransportFinish(const C44Matrix& matrix);
    float AddToTransport(WOWGUID transport, C44Matrix* inverse, C44Matrix* transportMatrix);
    void SetTransport(WOWGUID transport);
    float RemoveFromTransport(C44Matrix* matrix);
};
#pragma pack(pop)
