#include "game/entities/movement/Passenger.h"
#include "engine/storm/storm.h"
#include "engine/math/cmath.h"
#include "engine/math/C44Matrix.h"
#include "game/entities/movement/Movement_C.h"

CPassenger::CPassenger(const WOWGUID& transportGuid, const C3Vector& position, const WOWGUID& ownerGuid) : m_transportGUID(transportGuid), m_position(position) {
    this->m_facing = 0.0f;
    this->m_pitch = 0.0f;
    this->m_ownerGuid = &ownerGuid;
    this->m_passengerFlags = CPassenger::PASSENGER_NONE;
}

void CPassenger::PostInit(const C3Vector& position) {
    if (this->m_transportGUID) {
        if (!MovementAddToTransport(this, this->m_transportGUID, 1)) {
            this->m_transportGUID = WOWGUID();
            this->m_position = position;
        }
    }
}

void CPassenger::Reenable() {
    WOWGUID transport = this->m_transportGUID;

    if (transport) {
        MovementAddToTransport(this, transport, 1);
    }
}

float CPassenger::GetFacing(float facing) const {
    if (!this->m_transportGUID) {
        return facing;
    }

    return CMath::normalizeangle0to2pi_(MovementGetTransportFacing(this->m_transportGUID) + facing);
}

float CPassenger::GetRawFacing(float facing) const {
    if (!this->m_transportGUID) {
        return facing;
    }

    return CMath::normalizeangle0to2pi_(facing - MovementGetTransportFacing(this->m_transportGUID));
}

C3Vector CPassenger::GetPosition(const C3Vector& position) const {
    WOWGUID transport = this->m_transportGUID;

    if (!transport) {
        return position;
    }

    C44Matrix matrix;
    MovementGetTransportMtxX(transport, &matrix, *this->m_ownerGuid, __FILE__, __LINE__);
    return position * matrix;
}

C3Vector CPassenger::GetRawPosition(const C3Vector& position) const {
    WOWGUID transport = this->m_transportGUID;

    if (!transport) {
        return position;
    }

    C44Matrix matrix;
    MovementGetTransportMtxX(transport, &matrix, *this->m_ownerGuid, __FILE__, __LINE__);
    return position * matrix.AffineInverse();
}

C4Quaternion CPassenger::GetRotation() const {
    C4Quaternion rotation(*reinterpret_cast<const C4QuaternionCompressed*>(&this->m_facing));

    if (this->m_transportGUID.m_guid) {
        C4Quaternion transport;
        transport.x = 0.0f;
        transport.y = 0.0f;
        transport.z = 0.0f;
        transport.w = 1.0f;
        MovementGetTransportQuat(this->m_transportGUID, &transport);
        return rotation * transport;
    }

    return rotation;
}

float CPassenger::GetRawFacingFromRotation() const {
    STORM_ASSERT(UsesQuat());

    C4Quaternion rotation = this->GetRotation();
    float x = 1.0f - (rotation.z * rotation.z + rotation.y * rotation.y) * 2.0f;
    float y = (rotation.w * rotation.z + rotation.y * rotation.x) * 2.0f;

    if (2.3841858e-7f <= fabsf(x)) {
        if (fabsf(y) < 2.3841858e-7f) {
            return 0.0f < x ? 0.0f : PI;
        }

        return static_cast<float>(atan2(y, x));
    }

    return 0.0f <= y ? HALF_PI : 1.5f * PI;
}

float CPassenger::RemoveFromTransportFinish(const C44Matrix& matrix) {
    float facing = MovementGetTransportFacing(this->m_transportGUID);
    this->m_position *= matrix;

    if (this->m_passengerFlags & CPassenger::PASSENGER_QUATERNION_FACING) {
        C4Quaternion rotation(*reinterpret_cast<const C4QuaternionCompressed*>(&this->m_facing));
        C4Quaternion transport;
        transport.x = 0.0f;
        transport.y = 0.0f;
        transport.z = 0.0f;
        transport.w = 1.0f;
        MovementGetTransportQuat(this->m_transportGUID, &transport);
        rotation = rotation * transport;
        *reinterpret_cast<C4QuaternionCompressed*>(&this->m_facing) = rotation;
    } else {
        this->m_facing = CMath::normalizeangle0to2pi_(this->m_facing + facing);
    }

    return facing;
}

float CPassenger::RemoveFromTransport(C44Matrix* matrix) {
    MovementGetTransportMtxX(this->m_transportGUID, matrix, *this->m_ownerGuid, __FILE__, __LINE__);
    return this->RemoveFromTransportFinish(*matrix);
}

float CPassenger::AddToTransport(WOWGUID transport, C44Matrix* inverse, C44Matrix* transportMatrix) {
    float facing = -MovementGetTransportFacing(transport);

    if (transportMatrix) {
        MovementGetTransportMtxX(transport, transportMatrix, *this->m_ownerGuid, __FILE__, __LINE__);
        *inverse = transportMatrix->AffineInverse();
    } else {
        MovementGetTransportMtxX(transport, inverse, *this->m_ownerGuid, __FILE__, __LINE__);
        *inverse = inverse->AffineInverse();
    }

    this->m_position *= *inverse;

    if (this->m_passengerFlags & CPassenger::PASSENGER_QUATERNION_FACING) {
        C4Quaternion rotation;
        rotation.x = 0.0f;
        rotation.y = 0.0f;
        rotation.z = 0.0f;
        rotation.w = 0.0f;
        rotation.FromRotationMatrix(*inverse);
        C4Quaternion result = C4Quaternion(*reinterpret_cast<const C4QuaternionCompressed*>(&this->m_facing)) * rotation;
        *reinterpret_cast<C4QuaternionCompressed*>(&this->m_facing) = result;
    } else {
        this->m_facing = CMath::normalizeangle0to2pi_(this->m_facing + facing);
    }

    return facing;
}

void CPassenger::SetTransport(WOWGUID transport) {
    if (transport == this->m_transportGUID || (transport && !MovementObjIsTransport(transport))) {
        return;
    }

    C44Matrix matrix;

    if (this->m_transportGUID) {
        this->RemoveFromTransport(&matrix);
    }

    if (transport) {
        this->AddToTransport(transport, &matrix, nullptr);
    }

    this->m_transportGUID = transport;
}
