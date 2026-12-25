#include "game/entities/units/Unit.h"
#include "game/entities/units/Unit_C.h"
#include "game/entities/objects/MirrorCheck.h"
#include "game/data/records/EmotesRec.h"
#include "game/entities/objects/Types.h"
#include "game/entities/movement/SplineMove.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object.h"

const uint32_t UnitFields::s_savedFields[UnitFields::NUM_SAVED_FIELDS] = {
    CGUnitData::FIELD_ID::UNIT_FIELD_CHARM,
    CGUnitData::FIELD_ID::UNIT_FIELD_CHARM + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_SUMMON,
    CGUnitData::FIELD_ID::UNIT_FIELD_SUMMON + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_CRITTER,
    CGUnitData::FIELD_ID::UNIT_FIELD_CRITTER + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_CHARMEDBY,
    CGUnitData::FIELD_ID::UNIT_FIELD_CHARMEDBY + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_SUMMONEDBY,
    CGUnitData::FIELD_ID::UNIT_FIELD_SUMMONEDBY + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_TARGET,
    CGUnitData::FIELD_ID::UNIT_FIELD_TARGET + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_CHANNEL_OBJECT,
    CGUnitData::FIELD_ID::UNIT_FIELD_CHANNEL_OBJECT + 1,
    CGUnitData::FIELD_ID::UNIT_CHANNEL_SPELL,
    CGUnitData::FIELD_ID::UNIT_FIELD_BYTES_0,
    CGUnitData::FIELD_ID::UNIT_FIELD_HEALTH,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER1,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER2,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER3,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER4,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER5,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER6,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER7,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXHEALTH,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXPOWER1,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXPOWER2,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXPOWER3,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXPOWER4,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXPOWER5,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXPOWER6,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXPOWER7,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER + 2,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER + 3,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER + 4,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER + 5,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_FLAT_MODIFIER + 6,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER + 2,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER + 3,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER + 4,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER + 5,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER + 6,
    CGUnitData::FIELD_ID::UNIT_FIELD_LEVEL,
    CGUnitData::FIELD_ID::UNIT_FIELD_FACTIONTEMPLATE,
    CGUnitData::FIELD_ID::UNIT_VIRTUAL_ITEM_SLOT_ID,
    CGUnitData::FIELD_ID::UNIT_VIRTUAL_ITEM_SLOT_ID + 1,
    CGUnitData::FIELD_ID::UNIT_VIRTUAL_ITEM_SLOT_ID + 2,
    CGUnitData::FIELD_ID::UNIT_FIELD_FLAGS,
    CGUnitData::FIELD_ID::UNIT_FIELD_FLAGS_2,
    CGUnitData::FIELD_ID::UNIT_FIELD_AURASTATE,
    CGUnitData::FIELD_ID::UNIT_FIELD_BASEATTACKTIME,
    CGUnitData::FIELD_ID::UNIT_FIELD_BASEATTACKTIME + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_RANGEDATTACKTIME,
    CGUnitData::FIELD_ID::UNIT_FIELD_DISPLAYID,
    CGUnitData::FIELD_ID::UNIT_FIELD_MOUNTDISPLAYID,
    CGUnitData::FIELD_ID::UNIT_FIELD_MINDAMAGE,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXDAMAGE,
    CGUnitData::FIELD_ID::UNIT_FIELD_MINOFFHANDDAMAGE,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXOFFHANDDAMAGE,
    CGUnitData::FIELD_ID::UNIT_FIELD_BYTES_1,
    CGUnitData::FIELD_ID::UNIT_FIELD_PETNUMBER,
    CGUnitData::FIELD_ID::UNIT_FIELD_PET_NAME_TIMESTAMP,
    CGUnitData::FIELD_ID::UNIT_FIELD_PETEXPERIENCE,
    CGUnitData::FIELD_ID::UNIT_FIELD_PETNEXTLEVELEXP,
    CGUnitData::FIELD_ID::UNIT_DYNAMIC_FLAGS,
    CGUnitData::FIELD_ID::UNIT_NPC_FLAGS,
    CGUnitData::FIELD_ID::UNIT_NPC_EMOTESTATE,
    CGUnitData::FIELD_ID::UNIT_FIELD_STAT0,
    CGUnitData::FIELD_ID::UNIT_FIELD_STAT1,
    CGUnitData::FIELD_ID::UNIT_FIELD_STAT2,
    CGUnitData::FIELD_ID::UNIT_FIELD_STAT3,
    CGUnitData::FIELD_ID::UNIT_FIELD_STAT4,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCES,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCES + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCES + 2,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCES + 3,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCES + 4,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCES + 5,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCES + 6,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE + 2,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE + 3,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE + 4,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE + 5,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSPOSITIVE + 6,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE + 2,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE + 3,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE + 4,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE + 5,
    CGUnitData::FIELD_ID::UNIT_FIELD_RESISTANCEBUFFMODSNEGATIVE + 6,
    CGUnitData::FIELD_ID::UNIT_FIELD_BYTES_2,
    CGUnitData::FIELD_ID::UNIT_FIELD_ATTACK_POWER,
    CGUnitData::FIELD_ID::UNIT_FIELD_ATTACK_POWER_MODS,
    CGUnitData::FIELD_ID::UNIT_FIELD_ATTACK_POWER_MULTIPLIER,
    CGUnitData::FIELD_ID::UNIT_FIELD_RANGED_ATTACK_POWER,
    CGUnitData::FIELD_ID::UNIT_FIELD_RANGED_ATTACK_POWER_MODS,
    CGUnitData::FIELD_ID::UNIT_FIELD_RANGED_ATTACK_POWER_MULTIPLIER,
    CGUnitData::FIELD_ID::UNIT_FIELD_MINRANGEDDAMAGE,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXRANGEDDAMAGE,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MODIFIER,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MODIFIER + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MODIFIER + 2,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MODIFIER + 3,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MODIFIER + 4,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MODIFIER + 5,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MODIFIER + 6,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MULTIPLIER,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MULTIPLIER + 1,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MULTIPLIER + 2,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MULTIPLIER + 3,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MULTIPLIER + 4,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MULTIPLIER + 5,
    CGUnitData::FIELD_ID::UNIT_FIELD_POWER_COST_MULTIPLIER + 6,
    CGUnitData::FIELD_ID::UNIT_FIELD_MAXHEALTHMODIFIER,
    CGUnitData::FIELD_ID::UNIT_FIELD_HOVERHEIGHT,
    CGUnitData::FIELD_ID::UNIT_END,
};

uint32_t UnitFields::GetSavedIndexFromDataIndex(uint32_t fieldIndex, uint32_t count) {
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only: the unitmirror.h checks, see MirrorCheck.h.
    const CGFieldDescriptor* names = &s_unitDescriptors[sizeof(CGObjectData) / sizeof(uint32_t)];
    const uint32_t numNames = ARRSIZE(s_unitDescriptors) - sizeof(CGObjectData) / sizeof(uint32_t);
#endif

    for (uint32_t i = 0; i < ARRSIZE(UnitFields::s_savedFields); i++) {
        if (UnitFields::s_savedFields[i] == fieldIndex) {
#if defined(WOWDECOMP_ASSERTIONS)
            MirrorCheckSavedRange(UnitFields::s_savedFields, ARRSIZE(UnitFields::s_savedFields), i, fieldIndex, count, "unitmirror.h", names, numNames, __FILE__, __LINE__);
#endif
            return i;
        }
    }

#if defined(WOWDECOMP_ASSERTIONS)
    MirrorReportUnmarked("unitmirror.h", names, numNames, fieldIndex, __FILE__, __LINE__);
#endif
    (void)count;
    return UnitFields::NOT_SAVED;
}

bool CGUnit_C::CanSwim() const {
    uint32_t flags = this->Fields().unitFieldFlags;

    if (flags & UNIT_FLAGS::UNIT_FLAG_CANNOT_SWIM) {
        return false;
    }

    if ((flags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) || (flags & UNIT_FLAGS::UNIT_FLAG_PET_IN_COMBAT) || (flags & UNIT_FLAGS::UNIT_FLAG_EVADING_HOME)) {
        return true;
    }

    return flags & UNIT_FLAGS::UNIT_FLAG_CAN_SWIM;
}

BOOL CGUnit_C::CanPlayEmote(EMOTE_FLAGS emoteFlags, int32_t targeted, int32_t* standUp) const {
    *standUp = 0;

    if (targeted && (emoteFlags & EMOTE_FLAGS::EMOTE_FLAG_DISALLOW_TARGETED)) {
        return 0;
    }

    if ((emoteFlags & EMOTE_FLAGS::EMOTE_FLAG_REQUIRES_STANDING) && (this->Fields().standState != UNIT_STANDING)) {
        return 0;
    }

    if ((emoteFlags & EMOTE_FLAGS::EMOTE_FLAG_DISALLOW_SWIMMING) && (this->State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING)) {
        return 0;
    }

    if (emoteFlags & EMOTE_FLAGS::EMOTE_FLAG_DISALLOW_FLYING) {
        CMoveSpline* spline = this->State().m_movement->m_spline;

        if (spline && !(spline->flags & SPLINEFLAG_NO_SPLINE) && (spline->flags & SPLINEFLAG_FLYING)) {
            return 0;
        }

        if (this->State().m_movement->m_flags & MOVEMENTFLAG_FLYING) {
            return 0;
        }
    }

    if (!(emoteFlags & EMOTE_FLAGS::EMOTE_FLAG_ALLOW_SLEEPING_OR_DEAD)) {
        uint8_t standState = this->Fields().standState;

        if (standState == UNIT_SLEEPING || standState == UNIT_DEAD) {
            return 0;
        }
    }

    if ((emoteFlags & EMOTE_FLAGS::EMOTE_FLAG_STAND_UP_ON_ACTIVE_MOVEMENT) && (this->State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK)) {
        *standUp = 1;
    }

    return 1;
}

void CGUnit_C::GetResistanceAndBuffs(int32_t school, int32_t* baseValue, int32_t* total, int32_t* effective, int32_t* positive, int32_t* negative) const {
    int32_t resistance = this->Fields().unitFieldResistances[school];
    *effective = resistance;
    *total = resistance;
    *positive = this->Fields().unitFieldResistancebuffmodspositive[school];
    *negative = this->Fields().unitFieldResistancebuffmodsnegative[school];
    *baseValue = *total - *positive - *negative;

    if (*total < 0) {
        *effective = 0;
        *total = 0;
    }
}

const WOWGUID* CGUnit_C::GetOwnerGUID() const {
    CGUnitData* unit = &this->Fields();

    if (unit->unitFieldCharmedby) {
        return &unit->unitFieldCharmedby;
    }

    return &unit->unitFieldCreatedby;
}

// Melee range is both combat reaches plus a 4/3 yard bonus, never below 5 yards. Names inferred.
static const float MELEE_RANGE_BONUS = 1.3333334f;
static const float MIN_MELEE_RANGE = 5.0f;

float CGUnit_C::GetMeleeRange(const CGUnit_C* target) const {
    float range = target->Fields().unitFieldCombatreach + this->Fields().unitFieldCombatreach + MELEE_RANGE_BONUS;

    if (range < MIN_MELEE_RANGE) {
        return MIN_MELEE_RANGE;
    }

    return range;
}

int32_t CGUnit_C::GetEffectiveStat(int32_t statNumber) const {
    STORM_ASSERT(static_cast<uint32_t>(statNumber) < ARRSIZE(this->Fields().unitFieldStat));
    return this->Fields().unitFieldStat[statNumber] < 0 ? 0 : this->Fields().unitFieldStat[statNumber];
}

BOOL CGUnit_C::HasAuraState(int32_t state) const {
    return (this->Fields().unitFieldAurastate & (1 << (state - 1))) != 0;
}

BOOL CGUnit_C::IsOnFlyingSpline() const {
    CMoveSpline* spline = this->State().m_movement->m_spline;

    if (spline && !(spline->flags & SPLINEFLAG_NO_SPLINE) && (spline->flags & SPLINEFLAG_FLYING)) {
        return 1;
    }

    return 0;
}

BOOL CGUnit_C::IsOnSpline() const {
    CMoveSpline* spline = this->State().m_movement->m_spline;
    return spline && !(spline->flags & SPLINEFLAG_NO_SPLINE);
}

BOOL CGUnit_C::IsJumping() const {
    return (this->State().m_movement->m_flags & MOVEMENTFLAG_FALLING) && 0.0f != this->State().m_movement->m_fallVelocity;
}

BOOL CGUnit_C::CanMove() const {
    return this->Fields().unitFieldHealth > 0 && !(this->State().m_movement->m_flags & (MOVEMENTFLAG_ONTRANSPORT | MOVEMENTFLAG_ROOT | MOVEMENTFLAG_PENDING_ROOT)) && this->Fields().standState != UNIT_DEAD;
}

uint32_t UnitFields::DescriptorToMirrorOffset(uint32_t offset, uint32_t size, uint32_t base) {
    int32_t objectFields = CGObject::TotalFieldsSaved();
    return (offset & 3) + 4 * (objectFields + GetSavedIndexFromDataIndex((offset - base) >> 2, (size + 3) >> 2));
}

int32_t UnitFields::TotalFieldsSaved() {
    return CGObject::TotalFieldsSaved() + UnitFields::NUM_SAVED_FIELDS;
}

float __stdcall CGUnit_C::GetPowerRegenBase(POWER_TYPE powerType, uint8_t inCombat) {
    static float s_regen[7][2] = {
        { 0.0f, 0.0f },
        { -12.5f, 0.0f },
        { 5.0f, 5.0f },
        { 10.0f, 10.0f },
        { 0.0f, 0.0f },
        { 0.0f, 0.0f },
        { -12.5f, 0.0f }
    };

    return s_regen[powerType][inCombat];
}

float CGUnit_C::GetPowerRegen(POWER_TYPE powerType, bool inCombat) const {
    if (inCombat) {
        return CGUnit_C::GetPowerRegenBase(powerType, 1) + this->Fields().unitFieldPowerRegenInterruptedFlatModifier[powerType];
    }

    return CGUnit_C::GetPowerRegenBase(powerType, 0) + this->Fields().unitFieldPowerRegenFlatModifier[powerType];
}

bool CGUnit_C::IsPossessedBy(const WOWGUID& guid) const {
    return (this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) && *this->GetOwnerGUID() == guid;
}

bool CGUnit_C::HasCreator() const {
    return this->Fields().unitFieldCreatedby.m_guid != 0;
}

bool CGUnit_C::HasSummoner() const {
    return this->Fields().unitFieldSummonedby.m_guid != 0;
}

bool CGUnit_C::IsGuildMaster() const {
    uint32_t npcFlags = this->Fields().unitNpcFlags;
    return (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_PETITIONER) && (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TABARD_DESIGNER);
}

bool CGUnit_C::IsCharmed() const {
    return this->Fields().unitFieldCharmedby != WOWGUID();
}

int32_t CGUnit_C::GetSpellCostModifier(int32_t schoolMask) const {
    int32_t result = 0;
    bool found = false;

    for (uint32_t i = 0; i < sizeof(this->Fields().unitFieldPowerCostModifier) / sizeof(this->Fields().unitFieldPowerCostModifier[0]); i++) {
        if (((1 << i) & schoolMask) && (!found || this->Fields().unitFieldPowerCostModifier[i] < result)) {
            result = this->Fields().unitFieldPowerCostModifier[i];
            found = true;
        }
    }

    return result;
}

float CGUnit_C::GetSpellCostMultiplier(int32_t schoolMask) const {
    float result = 0.0f;
    bool found = false;

    for (uint32_t i = 0; i < sizeof(this->Fields().unitFieldPowerCostMultiplier) / sizeof(this->Fields().unitFieldPowerCostMultiplier[0]); i++) {
        if (((1 << i) & schoolMask) && (!found || result > this->Fields().unitFieldPowerCostMultiplier[i])) {
            result = this->Fields().unitFieldPowerCostMultiplier[i];
            found = true;
        }
    }

    return result + 1.0f;
}

int32_t CGUnit_C::GetQuestGreenRange() const {
    static const int32_t s_questGreenRange[20] = { 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8 };
    uint32_t band = static_cast<int32_t>(this->Fields().unitFieldLevel) / 5;
    return band < 20 ? s_questGreenRange[band] : 8;
}

bool CGUnit_C::IsSitting() const {
    uint8_t standState = this->Fields().standState;
    return standState == UNIT_SITTING || (standState >= UNIT_FIRSTCHAIRSIT && standState <= UNIT_FIRSTCHAIRSIT + UNIT_NUMCHAIRSTATES - 1);
}

C3Vector CGUnit_C::GetVelocity() const {
    float speed = this->State().m_movement->m_currentSpeed;
    return C3Vector(this->State().m_movement->m_moveDir.x * speed, this->State().m_movement->m_moveDir.y * speed, speed * this->State().m_movement->m_moveDir.z);
}

BOOL CGUnit_C::IsSplineMover() const {
    return this->IsOnSpline();
}

bool CGUnit_C::IsStunned() const {
    return (this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) != 0;
}

uint32_t CGUnit_C::GetMaxHealth() const {
    return this->Fields().unitFieldMaxhealth;
}
