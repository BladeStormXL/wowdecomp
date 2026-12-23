#ifndef WOW_SOURCE_DB_REC_SPELLREC_H
#define WOW_SOURCE_DB_REC_SPELLREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"
#include <windows.h>
#include "game/spells/SpellEnums.h"

class SFileImpl;

// Inferred names: array lengths of SpellRec::m_spellVisualID and m_requiredTotemCategoryID.
constexpr int32_t NUM_SPELL_VISUALS = 2;
constexpr int32_t NUM_SPELL_REQUIRED_TOTEM_CATEGORIES = 2;

class SpellRec {
    public:
    // Separate 3.3.5 DBC words: all data-observed bits, plus native client-only bits.
    // Added reference names follow the user-supplied later-version EnumeratedString labels;
    // they do not establish identical 3.3.5 semantics. Channel DELAY is a guessed TC 3.3.5 name.
    // Existing client-verified names/values and raw signed32 fields remain unchanged.
    // m_procTypeMask; the only bit the client tests. Name inferred from the fixed period the
    // tooltip and math parsers show for it.
    enum ProcTypeFlags : int32_t {
        PROC_HEARTBEAT = 0x00000001,
    };

    // Period the tooltip and math parsers show for PROC_HEARTBEAT spells (inferred name).
    static const int32_t HEARTBEAT_PROC_PERIOD_MS = 5000;

    enum InterruptFlags : int32_t {
        INTERRUPT_ON_MOVEMENT = 0x00000001,
        INTERRUPT_DMG_PUSHBACK_PLAYER = 0x00000002, // Unused by client; later-version label.
        INTERRUPT_STUN = 0x00000004, // Unused by client; later-version label.
        INTERRUPT_ON_COMBAT = 0x00000008,
        INTERRUPT_DMG_CANCELS_PLAYER = 0x00000010, // Unused by client; later-version label.
        INTERRUPT_MELEE_COMBAT = 0x00000020, // Unused by client; later-version label.
    };

    enum AuraInterruptFlags : int32_t {
        AURA_HOSTILE_ACTION_RECEIVED_CANCELS = 0x00000001, // Unused by client; later-version label.
        AURA_DAMAGE_CANCELS = 0x00000002, // Unused by client; later-version label.
        AURA_ACTION_CANCELS = 0x00000004, // Unused by client; later-version label.
        AURA_MOVING_CANCELS = 0x00000008, // Client uses this bit only through AURA_MOVEMENT_GATE_MASK; later-version label.
        AURA_TURNING_CANCELS = 0x00000010, // Client uses this bit only through AURA_MOVEMENT_GATE_MASK; later-version label.
        AURA_ANIM_CANCELS = 0x00000020, // Unused by client; later-version label.
        AURA_REQUIRE_MOUNTED = 0x00000040,
        AURA_REQUIRE_NOT_SWIMMING = 0x00000080,
        AURA_REQUIRE_SWIMMING = 0x00000100,
        AURA_REQUIRE_UNSHEATHED = 0x00000200,
        AURA_INTERACTING_CANCELS = 0x00000400, // Unused by client; later-version label.
        AURA_LOOTING_CANCELS = 0x00000800, // Unused by client; later-version label.
        AURA_ATTACKING_CANCELS = 0x00001000, // Unused by client; later-version label.
        AURA_ITEM_USE_CANCELS = 0x00002000, // Unused by client; later-version label.
        AURA_DAMAGE_CHANNEL_DURATION = 0x00004000, // Unused by client; later-version label.
        AURA_SHAPESHIFTING_CANCELS = 0x00008000, // Unused by client; later-version label.
        AURA_ACTION_CANCELS_LATE = 0x00010000, // Unused by client; later-version label.
        AURA_MOUNT_CANCELS = 0x00020000, // Unused by client; later-version label.
        AURA_STANDING_CANCELS = 0x00040000, // Unused by client; later-version label.
        AURA_LEAVE_WORLD_CANCELS = 0x00080000, // Unused by client; later-version label.
        AURA_STEALTH_OR_INVIS_CANCELS = 0x00100000, // Unused by client; later-version label.
        AURA_INVULNERABILITY_BUFF_CANCELS = 0x00200000, // Unused by client; later-version label.
        AURA_ENTER_WORLD_CANCELS = 0x00400000, // Unused by client; later-version label.
        AURA_PVP_ACTIVE_CANCELS = 0x00800000, // Unused by client; later-version label.
        AURA_NON_PERIODIC_DAMAGE_CANCELS = 0x01000000, // Unused by client; later-version label.
        AURA_LANDING_CANCELS = 0x02000000, // Unused by client; later-version label.
        AURA_RELEASE_CANCELS = 0x04000000, // Unused by client; later-version label.
        AURA_ENTERING_COMBAT_CANCELS = 0x10000000, // Unused by client; later-version label.
        AURA_LOGIN_CANCELS = 0x20000000, // Unused by client; later-version label.
        AURA_SUMMON_CANCELS = 0x40000000, // Unused by client; later-version label.
        AURA_LEAVING_COMBAT_CANCELS = -2147483648, // 0x80000000; unused by client; later-version label.
        AURA_MOVEMENT_GATE_MASK = 0x00000018,
    };

    enum ChannelInterruptFlags : int32_t {
        CHANNEL_HOSTILE_ACTION_RECEIVED_CANCELS = 0x00000001, // Unused by client; later-version label.
        CHANNEL_DAMAGE_CANCELS = 0x00000002, // Unused by client; later-version label.
        CHANNEL_ACTION_CANCELS = 0x00000004, // Unused by client; later-version label.
        CHANNEL_INTERRUPT_ON_MOVEMENT = 0x00000008,
        CHANNEL_INTERRUPT_ON_TURN = 0x00000010,
        CHANNEL_ANIM_CANCELS = 0x00000020, // Unused by client; later-version label.
        CHANNEL_REQUIRE_MOUNTED = 0x00000040,
        CHANNEL_REQUIRE_NOT_SWIMMING = 0x00000080,
        CHANNEL_REQUIRE_SWIMMING = 0x00000100,
        CHANNEL_REQUIRE_UNSHEATHED = 0x00000200,
        CHANNEL_INTERACTING_CANCELS = 0x00000400, // Unused by client; later-version label.
        CHANNEL_LOOTING_CANCELS = 0x00000800, // Unused by client; later-version label.
        CHANNEL_INTERRUPT_ON_COMBAT = 0x00001000,
        CHANNEL_ITEM_USE_CANCELS = 0x00002000, // Unused by client; later-version label.
        CHANNEL_DELAY = 0x00004000, // Unused by client; guessed TC 3.3.5 name.
        CHANNEL_SHAPESHIFTING_CANCELS = 0x00008000, // Unused by client; later-version label.
        CHANNEL_ACTION_CANCELS_LATE = 0x00010000, // Unused by client; later-version label.
        CHANNEL_MOUNT_CANCELS = 0x00020000, // Unused by client; later-version label.
        CHANNEL_STANDING_CANCELS = 0x00040000, // Unused by client; later-version label.
        CHANNEL_LEAVE_WORLD_CANCELS = 0x00080000, // Unused by client; later-version label.
        CHANNEL_STEALTH_OR_INVIS_CANCELS = 0x00100000, // Unused by client; later-version label.
        CHANNEL_INVULNERABILITY_BUFF_CANCELS = 0x00200000, // Unused by client; later-version label.
        CHANNEL_ENTER_WORLD_CANCELS = 0x00400000, // Unused by client; later-version label.
        CHANNEL_NON_PERIODIC_DAMAGE_CANCELS = 0x01000000, // Unused by client; later-version label.
        CHANNEL_ENTERING_COMBAT_CANCELS = 0x10000000, // Unused by client; later-version label.
        CHANNEL_LOGIN_CANCELS = 0x20000000, // Unused by client; later-version label.
        CHANNEL_LEAVING_COMBAT_CANCELS = -2147483648, // 0x80000000; unused by client; later-version label.
        CHANNEL_MOVEMENT_OR_TURN_MASK = 0x00000018,
    };

    int32_t m_ID;
    int32_t m_category;
    int32_t m_dispelType;
    int32_t m_mechanic;
    SPELL_ATTR0 m_attributes;
    SPELL_ATTR1 m_attributesEx;
    SPELL_ATTR2 m_attributesExB;
    SPELL_ATTR3 m_attributesExC;
    SPELL_ATTR4 m_attributesExD;
    SPELL_ATTR5 m_attributesExE;
    SPELL_ATTR6 m_attributesExF;
    SPELL_ATTR7 m_attributesExG;
    int32_t m_shapeshiftMask [NUM_SPELL_SHAPESHIFT_MASK_WORDS];
    int32_t m_shapeshiftExclude [NUM_SPELL_SHAPESHIFT_MASK_WORDS];
    int32_t m_targets; // SPELL_TARGET_TYPE
    int32_t m_targetCreatureType;
    int32_t m_requiresSpellFocus;
    int32_t m_facingCasterFlags;
    int32_t m_casterAuraState;
    int32_t m_targetAuraState;
    int32_t m_excludeCasterAuraState;
    int32_t m_excludeTargetAuraState;
    int32_t m_casterAuraSpell;
    int32_t m_targetAuraSpell;
    int32_t m_excludeCasterAuraSpell;
    int32_t m_excludeTargetAuraSpell;
    int32_t m_castingTimeIndex;
    int32_t m_recoveryTime;
    int32_t m_categoryRecoveryTime;
    int32_t m_interruptFlags;
    int32_t m_auraInterruptFlags;
    int32_t m_channelInterruptFlags;
    int32_t m_procTypeMask; // ProcTypeFlags
    int32_t m_procChance;
    int32_t m_procCharges;
    int32_t m_maxLevel;
    int32_t m_baseLevel;
    int32_t m_spellLevel;
    int32_t m_durationIndex;
    int32_t m_powerType;
    int32_t m_manaCost;
    int32_t m_manaCostPerLevel;
    int32_t m_manaPerSecond;
    int32_t m_manaPerSecondPerLevel;
    int32_t m_rangeIndex;
    float m_speed;
    int32_t m_modalNextSpell;
    int32_t m_cumulativeAura;
    int32_t m_totem [2];
    int32_t m_reagent [NUM_SPELL_REAGENTS];
    int32_t m_reagentCount [NUM_SPELL_REAGENTS];
    int32_t m_equippedItemClass;
    int32_t m_equippedItemSubclass;
    int32_t m_equippedItemInvTypes;
    int32_t m_effect [NUM_SPELL_EFFECTS];
    int32_t m_effectDieSides [NUM_SPELL_EFFECTS];
    float m_effectRealPointsPerLevel [NUM_SPELL_EFFECTS];
    int32_t m_effectBasePoints [NUM_SPELL_EFFECTS];
    int32_t m_effectMechanic [NUM_SPELL_EFFECTS];
    SPELL_IMPLICIT_TARGET m_implicitTargetA [NUM_SPELL_EFFECTS];
    SPELL_IMPLICIT_TARGET m_implicitTargetB [NUM_SPELL_EFFECTS];
    int32_t m_effectRadiusIndex [NUM_SPELL_EFFECTS];
    int32_t m_effectAura [NUM_SPELL_EFFECTS];
    int32_t m_effectAuraPeriod [NUM_SPELL_EFFECTS];
    float m_effectAmplitude [NUM_SPELL_EFFECTS];
    int32_t m_effectChainTargets [NUM_SPELL_EFFECTS];
    int32_t m_effectItemType [NUM_SPELL_EFFECTS];
    int32_t m_effectMiscValue [NUM_SPELL_EFFECTS];
    int32_t m_effectMiscValueB [NUM_SPELL_EFFECTS];
    int32_t m_effectTriggerSpell [NUM_SPELL_EFFECTS];
    float m_effectPointsPerCombo [NUM_SPELL_EFFECTS];
    int32_t m_effectSpellClassMaskA [NUM_SPELL_EFFECTS];
    int32_t m_effectSpellClassMaskB [NUM_SPELL_EFFECTS];
    int32_t m_effectSpellClassMaskC [NUM_SPELL_EFFECTS];
    int32_t m_spellVisualID [NUM_SPELL_VISUALS];
    int32_t m_spellIconID;
    int32_t m_activeIconID;
    int32_t m_spellPriority;
    const char* m_name_lang;
    const char* m_nameSubtext_lang;
    const char* m_description_lang;
    const char* m_auraDescription;
    int32_t m_manaCostPct;
    int32_t m_startRecoveryCategory; // SPELL_RECOVERY_CATEGORY / SpellCategory.dbc ID.
    int32_t m_startRecoveryTime;
    int32_t m_maxTargetLevel;
    int32_t m_spellClassSet;
    int32_t m_spellClassMask [NUM_SPELL_CLASSES_MASK];
    int32_t m_maxTargets;
    SPELL_DAMAGE_CLASS m_defenseType;
    int32_t m_preventionType; // SPELL_PREVENTION_TYPE
    int32_t m_stanceBarOrder;
    float m_effectChainAmplitude [NUM_SPELL_EFFECTS];
    int32_t m_minFactionID;
    int32_t m_minReputation;
    int32_t m_requiredAuraVision;
    int32_t m_requiredTotemCategoryID [NUM_SPELL_REQUIRED_TOTEM_CATEGORIES];
    int32_t m_requiredAreasID;
    int32_t m_schoolMask;
    int32_t m_runeCostID;
    int32_t m_spellMissileID;
    int32_t m_powerDisplayID;
    float m_effectBonusCoefficient [NUM_SPELL_EFFECTS];
    int32_t m_descriptionVariablesID;
    int32_t m_difficulty;

    SpellRec();
    ~SpellRec();
    static const char* GetFilename();
    static bool HasAura(const SpellRec* spell, int32_t aura);
    static int32_t IsHelpfulOrHarmful(const SpellRec* srec);
    static bool WillSummonCritter(const SpellRec* spell);
    static const int32_t* GetClassMask(const SpellRec* spell, int32_t effectIndex);
    static bool IsAffectedBy(const SpellRec* spell, const SpellRec* modifier, int32_t effect);
    static bool UsableInShapeshift(const SpellRec* spell, int32_t form);
    static bool NotUsableInShapeshiftForm(const SpellRec* spell, int32_t form);
    static int32_t GetCastTime(const SpellRec* spell, BOOL isPet, BOOL isUnit, BOOL allowNegative);
    static bool IsMeleeRange(const SpellRec* spell);
    static bool IsMinimumRange(const SpellRec* spell);
    static void GetMinRange(const SpellRec* spell, float* range);
    static bool HasModifier(const SpellRec* spell, SPELL_MOD_OP modifier);
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 234;
    }

    static int32_t GetRowSize() {
        return 936;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
