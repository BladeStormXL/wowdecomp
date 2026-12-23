#ifndef WOW_SOURCE_WOWSERVICES_SRP6_CLIENT_H
#define WOW_SOURCE_WOWSERVICES_SRP6_CLIENT_H

#include <cstddef>
#include <cstdint>
#include "engine/blizzard-core/util/SHA1.h"

class SRP6_Random;

class SRP6_Client {
    public:
    uint8_t m_publicKey [32];
    uint8_t m_sessionKey [40];
    uint8_t m_clientProof [20];
    uint8_t m_accountNameHash [20];
    uint8_t m_credentialsHash [20];
    SHA1_CONTEXT m_proofContext;

    int32_t BeginAuthentication(const char* accountName, const char* password);
    int32_t CalculateProof(const uint8_t* largeSafePrime, uint32_t largeSafePrimeLength, const uint8_t* generator, uint32_t generatorLength, const uint8_t* salt, uint32_t saltLength, const uint8_t* serverPublicKey, uint32_t serverPublicKeyLength, SRP6_Random& random);
    int32_t VerifyServerProof(const uint8_t* serverProof, uint32_t serverProofLength);
};

#endif
