#pragma once

#include <cstdint>
#include "engine/storm/crypto/Sha1.h"

struct SSignatureData {
    uint32_t modulusSize;
    uint32_t pubExponentSize;
    uint32_t magicBufferUsed;
    uint32_t magicBufferSize;
    uint8_t* magicBuffer;
    Sha1 sha;
};
