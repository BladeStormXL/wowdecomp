#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "game/entities/objects/Types.h"
#include "game/entities/objects/Object.h"
#include "game/entities/objects/WGUID.h"
#include "engine/math/C3Vector.h"

class CGUnitData;
enum EMOTE_FLAGS : int32_t;
class CMovement_C;

class CGUnit {
    public:
    int32_t GetQuestGreenRange() const;
    static const int32_t NUM_MIRROR_FIELDS = 123;
    static const uint32_t MIRROR_INDEX_NOT_FOUND = 142;
    static const uint32_t s_mirrorFieldIndices[NUM_MIRROR_FIELDS];

    static uint32_t GetSavedIndexFromDataIndex(uint32_t fieldIndex, uint32_t count, uint32_t unused_local);
    static uint32_t DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t local, uint32_t base);
    static int32_t TotalFieldsSaved();
    static uint32_t GetDataSize();
    static uint32_t TotalFields() {
        return GetDataSize() / sizeof(uint32_t);
    }
    static float __stdcall GetPowerRegenBase(POWER_TYPE powerType, uint8_t inCombat);

    CGUnitData* m_unit;
    void* m_unitMirror;
    CMovement_C* m_movement; // Port: how it moves, in a box of its entity, from the constructor to the end of the destructor

    C3Vector GetVelocity() const;

    bool CanSwim() const;
    BOOL CanPlayEmote(EMOTE_FLAGS emoteFlags, int32_t targeted, int32_t* standUp) const;
    void GetResistanceAndBuffs(int32_t school, int32_t* baseValue, int32_t* total, int32_t* effective, int32_t* positive, int32_t* negative) const;
    const WOWGUID* GetOwnerGUID() const;
    uint32_t GetMaxHealth() const;
    bool HasCreator() const;
    bool HasSummoner() const;
    bool IsPossessedBy(const WOWGUID& guid) const;
    bool IsCharmed() const;
    bool IsSitting() const;
    bool IsGuildMaster() const;
    int32_t GetSpellCostModifier(int32_t schoolMask) const;
    float GetSpellCostMultiplier(int32_t schoolMask) const;
    float GetMeleeRange(const CGUnit* target) const;
    int32_t GetEffectiveStat(int32_t statNumber) const;
    BOOL HasAuraState(int32_t state) const;
    BOOL IsOnFlyingSpline() const;
    BOOL IsOnSpline() const;
    BOOL IsSplineMover() const;
    bool IsStunned() const;
    BOOL IsJumping() const;
    BOOL CanMove() const;
    float GetFacing(float facing) const;
    float GetPowerRegen(POWER_TYPE powerType, bool inCombat) const;
};

class CGUnitData {
    public:
    // DWORD indices relative to this data block, not absolute network-field indices.
    enum FIELD_ID : uint32_t {
        UNIT_FIELD_CHARM = 0,
        UNIT_FIELD_SUMMON = 2,
        UNIT_FIELD_CRITTER = 4,
        UNIT_FIELD_CHARMEDBY = 6,
        UNIT_FIELD_SUMMONEDBY = 8,
        UNIT_FIELD_CREATEDBY = 10,
        UNIT_FIELD_TARGET = 12,
        UNIT_FIELD_CHANNEL_OBJECT = 14,
        UNIT_CHANNEL_SPELL = 16,
        UNIT_FIELD_BYTES_0 = 17,
        UNIT_FIELD_HEALTH = 18,
        UNIT_FIELD_POWER1 = 19,
        UNIT_FIELD_POWER2 = 20,
        UNIT_FIELD_POWER3 = 21,
        UNIT_FIELD_POWER4 = 22,
        UNIT_FIELD_POWER5 = 23,
        UNIT_FIELD_POWER6 = 24,
        UNIT_FIELD_POWER7 = 25,
        UNIT_FIELD_MAXHEALTH = 26,
        UNIT_FIELD_MAXPOWER1 = 27,
        UNIT_FIELD_MAXPOWER2 = 28,
        UNIT_FIELD_MAXPOWER3 = 29,
        UNIT_FIELD_MAXPOWER4 = 30,
        UNIT_FIELD_MAXPOWER5 = 31,
        UNIT_FIELD_MAXPOWER6 = 32,
        UNIT_FIELD_MAXPOWER7 = 33,
        UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER = 34,
        UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER = 41,
        UNIT_FIELD_LEVEL = 48,
        UNIT_FIELD_FACTIONTEMPLATE = 49,
        UNIT_VIRTUAL_ITEM_SLOT_ID = 50,
        UNIT_FIELD_FLAGS = 53,
        UNIT_FIELD_FLAGS_2 = 54,
        UNIT_FIELD_AURASTATE = 55,
        UNIT_FIELD_BASEATTACKTIME = 56,
        UNIT_FIELD_RANGEDATTACKTIME = 58,
        UNIT_FIELD_BOUNDINGRADIUS = 59,
        UNIT_FIELD_COMBATREACH = 60,
        UNIT_FIELD_DISPLAYID = 61,
        UNIT_FIELD_NATIVEDISPLAYID = 62,
        UNIT_FIELD_MOUNTDISPLAYID = 63,
        UNIT_FIELD_MINDAMAGE = 64,
        UNIT_FIELD_MAXDAMAGE = 65,
        UNIT_FIELD_MINOFFHANDDAMAGE = 66,
        UNIT_FIELD_MAXOFFHANDDAMAGE = 67,
        UNIT_FIELD_BYTES_1 = 68,
        UNIT_FIELD_PETNUMBER = 69,
        UNIT_FIELD_PET_NAME_TIMESTAMP = 70,
        UNIT_FIELD_PETEXPERIENCE = 71,
        UNIT_FIELD_PETNEXTLEVELEXP = 72,
        UNIT_DYNAMIC_FLAGS = 73,
        UNIT_MOD_CAST_SPEED = 74,
        UNIT_CREATED_BY_SPELL = 75,
        UNIT_NPC_FLAGS = 76,
        UNIT_NPC_EMOTESTATE = 77,
        UNIT_FIELD_STAT0 = 78,
        UNIT_FIELD_STAT1 = 79,
        UNIT_FIELD_STAT2 = 80,
        UNIT_FIELD_STAT3 = 81,
        UNIT_FIELD_STAT4 = 82,
        UNIT_FIELD_POSSTAT0 = 83,
        UNIT_FIELD_POSSTAT1 = 84,
        UNIT_FIELD_POSSTAT2 = 85,
        UNIT_FIELD_POSSTAT3 = 86,
        UNIT_FIELD_POSSTAT4 = 87,
        UNIT_FIELD_NEGSTAT0 = 88,
        UNIT_FIELD_NEGSTAT1 = 89,
        UNIT_FIELD_NEGSTAT2 = 90,
        UNIT_FIELD_NEGSTAT3 = 91,
        UNIT_FIELD_NEGSTAT4 = 92,
        UNIT_FIELD_RESISTANCES = 93,
        UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE = 100,
        UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE = 107,
        UNIT_FIELD_BASE_MANA = 114,
        UNIT_FIELD_BASE_HEALTH = 115,
        UNIT_FIELD_BYTES_2 = 116,
        UNIT_FIELD_ATTACK_POWER = 117,
        UNIT_FIELD_ATTACK_POWER_MODS = 118,
        UNIT_FIELD_ATTACK_POWER_MULTIPLIER = 119,
        UNIT_FIELD_RANGED_ATTACK_POWER = 120,
        UNIT_FIELD_RANGED_ATTACK_POWER_MODS = 121,
        UNIT_FIELD_RANGED_ATTACK_POWER_MULTIPLIER = 122,
        UNIT_FIELD_MINRANGEDDAMAGE = 123,
        UNIT_FIELD_MAXRANGEDDAMAGE = 124,
        UNIT_FIELD_POWER_COST_MODIFIER = 125,
        UNIT_FIELD_POWER_COST_MULTIPLIER = 132,
        UNIT_FIELD_MAXHEALTHMODIFIER = 139,
        UNIT_FIELD_HOVERHEIGHT = 140,
        UNIT_FIELD_PADDING = 141,
        UNIT_END = 142,
    };

    // Descriptor spans are measured in DWORDs.
    enum FIELD_SIZE : uint32_t {
        UNIT_FIELD_CHARM_SIZE = 2,
        UNIT_FIELD_SUMMON_SIZE = 2,
        UNIT_FIELD_CRITTER_SIZE = 2,
        UNIT_FIELD_CHARMEDBY_SIZE = 2,
        UNIT_FIELD_SUMMONEDBY_SIZE = 2,
        UNIT_FIELD_CREATEDBY_SIZE = 2,
        UNIT_FIELD_TARGET_SIZE = 2,
        UNIT_FIELD_CHANNEL_OBJECT_SIZE = 2,
        UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER_SIZE = 7,
        UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER_SIZE = 7,
        UNIT_VIRTUAL_ITEM_SLOT_ID_SIZE = 3,
        UNIT_FIELD_BASEATTACKTIME_SIZE = 2,
        UNIT_FIELD_RESISTANCES_SIZE = 7,
        UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE_SIZE = 7,
        UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE_SIZE = 7,
        UNIT_FIELD_POWER_COST_MODIFIER_SIZE = 7,
        UNIT_FIELD_POWER_COST_MULTIPLIER_SIZE = 7,
    };


    WOWGUID unitFieldCharm;
    WOWGUID unitFieldSummon;
    WOWGUID unitFieldCritter;
    WOWGUID unitFieldCharmedby;
    WOWGUID unitFieldSummonedby;
    WOWGUID unitFieldCreatedby;
    WOWGUID unitFieldTarget;
    WOWGUID unitFieldChannelObject;
    uint32_t unitChannelSpell;
    uint8_t raceID;       // UNIT_FIELD_BYTES_0 byte 0: CHARACTER_RACE / ChrRacesRec ID.
    uint8_t classId;      // UNIT_FIELD_BYTES_0 byte 1: CHARACTER_CLASS / ChrClassesRec ID.
    uint8_t sex;          // UNIT_FIELD_BYTES_0 byte 2: UNIT_SEX.
    uint8_t displayPower; // UNIT_FIELD_BYTES_0 byte 3: POWER_TYPE.
    int32_t unitFieldHealth;
    uint32_t unitFieldPower [POWER_TYPE::NUM_POWER_TYPES];
    uint32_t unitFieldMaxhealth;
    uint32_t unitFieldMaxpower [POWER_TYPE::NUM_POWER_TYPES];
    float unitFieldPowerRegenFlatModifier [POWER_TYPE::NUM_POWER_TYPES];
    float unitFieldPowerRegenInterruptedFlatModifier [POWER_TYPE::NUM_POWER_TYPES];
    uint32_t unitFieldLevel;
    uint32_t unitFieldFactiontemplate;
    uint32_t unitVirtualItemSlotId [NUM_VIRTUAL_MONSTER_SLOTS];
    UNIT_FLAGS unitFieldFlags;
    UNIT_FLAGS2 unitFieldFlags2;
    uint32_t unitFieldAurastate;
    uint32_t unitFieldBaseattacktime [2];
    uint32_t unitFieldRangedattacktime;
    float unitFieldBoundingradius;
    float unitFieldCombatreach;
    uint32_t unitFieldDisplayid;
    uint32_t unitFieldNativedisplayid;
    uint32_t unitFieldMountdisplayid;
    float unitFieldMindamage;
    float unitFieldMaxdamage;
    float unitFieldMinoffhanddamage;
    float unitFieldMaxoffhanddamage;
    uint8_t standState;        // UNIT_FIELD_BYTES_1 byte 0: UNITSTANDSTATE.
    uint8_t unitBytes1Unknown; // UNIT_FIELD_BYTES_1 byte 1: Trinity PET_TALENTS label; no target consumer established.
    uint8_t visFlags;          // UNIT_FIELD_BYTES_1 byte 2: UNIT_VIS_FLAGS.
    uint8_t animTier;          // UNIT_FIELD_BYTES_1 byte 3: ANIMATION_TIER.
    uint32_t unitFieldPetnumber;
    uint32_t unitFieldPetNameTimestamp;
    uint32_t unitFieldPetexperience;
    uint32_t unitFieldPetnextlevelexp;
    uint32_t unitDynamicFlags; // UNIT_DYNAMIC_FLAGS; raw mirror word.
    float unitModCastSpeed;
    uint32_t unitCreatedBySpell;
    uint32_t unitNpcFlags; // UNIT_NPC_FLAGS; raw mirror word.
    uint32_t unitNpcEmotestate;
    int32_t unitFieldStat [UNIT_STAT::NUM_UNIT_STATS];
    int32_t unitFieldPosstat [UNIT_STAT::NUM_UNIT_STATS];
    int32_t unitFieldNegstat [UNIT_STAT::NUM_UNIT_STATS];
    int32_t unitFieldResistances [SPELL_SCHOOL::NUM_SPELL_SCHOOLS];
    int32_t unitFieldResistancebuffmodspositive [SPELL_SCHOOL::NUM_SPELL_SCHOOLS];
    int32_t unitFieldResistancebuffmodsnegative [SPELL_SCHOOL::NUM_SPELL_SCHOOLS];
    uint32_t unitFieldBaseMana;
    uint32_t unitFieldBaseHealth;
    uint8_t sheatheState;   // UNIT_FIELD_BYTES_2 byte 0: WEAPONMODE.
    uint8_t pvpFlags;       // UNIT_FIELD_BYTES_2 byte 1: UNIT_PVP_FLAGS.
    uint8_t petFlags;       // UNIT_FIELD_BYTES_2 byte 2: UNIT_PET_FLAGS.
    uint8_t shapeshiftForm; // UNIT_FIELD_BYTES_2 byte 3: SpellShapeshiftFormRec ID; zero means no form.
    int32_t unitFieldAttackPower;
    int16_t unitFieldAttackPowerMods [2];
    float unitFieldAttackPowerMultiplier;
    int32_t unitFieldRangedAttackPower;
    int16_t unitFieldRangedAttackPowerMods [2];
    float unitFieldRangedAttackPowerMultiplier;
    float unitFieldMinrangeddamage;
    float unitFieldMaxrangeddamage;
    int32_t unitFieldPowerCostModifier [SPELL_SCHOOL::NUM_SPELL_SCHOOLS];
    float unitFieldPowerCostMultiplier [SPELL_SCHOOL::NUM_SPELL_SCHOOLS];
    float unitFieldMaxhealthmodifier;
    float unitFieldHoverheight;
    uint32_t unitFieldPadding;
};

inline uint32_t CGUnit::GetDataSize() {
    return sizeof(CGObjectData) + sizeof(CGUnitData);
}

inline BOOL CGUnit::IsSplineMover() const {
    return this->IsOnSpline();
}

inline bool CGUnit::IsStunned() const {
    return (this->m_unit->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) != 0;
}

inline uint32_t CGUnit::GetMaxHealth() const {
    return this->m_unit->unitFieldMaxhealth;
}
