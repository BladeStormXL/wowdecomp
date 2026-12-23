#ifndef WOW_SOURCE_OBJECT_CGPETITION_H
#define WOW_SOURCE_OBJECT_CGPETITION_H

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/WGUID.h"

class CDataStore;

class CGPetition {
    public:
    static const uint32_t s_cacheVersion = 1;
    // Inferred name: length of m_choiceText.
    static const int32_t NUM_CHOICES = 10;

    int32_t m_id;
    uint8_t unknown_0004 [4];
    WOWGUID m_ownerGuid;
    char m_title [256];
    char m_bodyText [4096];
    uint32_t m_minSignatures;
    uint32_t m_maxSignatures;
    uint32_t m_deadline;
    uint32_t m_issueDate;
    uint32_t m_allowedGuildId;
    uint32_t m_allowedClasses;
    uint32_t m_allowedRaces;
    uint16_t m_allowedGenders;
    uint8_t unknown_112E [2];
    uint32_t m_allowedMinLevel;
    uint32_t m_allowedMaxLevel;
    char m_choiceText [NUM_CHOICES][64];
    uint32_t m_numChoices;
    uint32_t m_staticType; // STATIC_TYPE
    uint32_t m_muid;

    // Charter kind; names follow the strings GetPetitionInfo returns ("guild", "arena", otherwise "other").
    enum STATIC_TYPE : uint32_t {
        STATIC_TYPE_GUILD = 0,
        STATIC_TYPE_ARENA = 1,
    };

    CGPetition();
    CGPetition& operator=(const CGPetition& source);
    void Pack(CDataStore* msg);
    void Unpack(CDataStore* msg);
};

#endif
