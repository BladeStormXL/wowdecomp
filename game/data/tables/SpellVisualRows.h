#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/formats/tables/Table.h"

/**
 * The rows of the tables of spell visuals, each filled from the 3.3.5 file (.dbc) or from the newer one (.db2), from
 * its own fields. Four tables have both files: the visual, the kit, the model of an effect and the place of a model
 * on a kit. Where both files have an id the newer row is the row, and takes from the 3.3.5 row the members its own
 * file has no column for. The other tables have a newer file alone.
 *
 * The two files do not say a visual the same way. A 3.3.5 visual names one kit for each moment of a spell and one
 * missile, and a 3.3.5 kit names one model for each of a few places of the body, one sound and one animation. A newer
 * visual is a list of events (SpellVisualEventRow), each of which starts a kit at a moment and ends it at another;
 * its missiles are the rows of a set (SpellVisualMissileRow); and a newer kit is a list of effects
 * (SpellVisualKitEffectRow), each of one type. The members of the 3.3.5 file are held as that file has them and are
 * played by the code written for it; the lists are played as lists (game/spells/NewerVisuals.h). Neither is turned
 * into the other.
 *
 * A member that means one thing in one file and another in the other is two members here. Where one member holds
 * both, its comment says how the kind of the file of the row tells them apart.
 */

/** A visual of spell. */
struct SpellVisualRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellVisual", 0x4B85C90F };
    static constexpr Formats::StockLayout STOCK = { 32, 0 };

    uint32_t id = 0;
    /// Where a missile starts and ends, from its attachment.
    float missileCastOffset[3] = {};
    float missileImpactOffset[3] = {};
    /// A SpellVisualKit row. In a newer file it repeats the kit of the event that starts with the aura.
    int32_t stateKit = 0;
    uint32_t animEventSoundId = 0;
    uint32_t flags = 0;
    /// Where a missile leaves the caster and where it reaches the target. A 3.3.5 file holds a place of a list of
    /// attachments the client keeps, unless the flag 0x200 is set; a newer file holds the attachment itself. -1: none.
    int32_t missileAttachment = 0;
    int32_t missileDestinationAttachment = 0;
    /// A SpellVisualKit row. In a newer file it repeats the kit of the event that starts when the missile leaves.
    uint32_t missileTargetingKit = 0;
    /// The kits of the moments, the missile and the areas: the 3.3.5 file alone has them.
    int32_t precastKit = 0;
    int32_t castKit = 0;
    int32_t impactKit = 0;
    int32_t stateDoneKit = 0;
    int32_t channelKit = 0;
    int32_t hasMissile = 0;
    int32_t missileModel = 0;
    int32_t missilePathType = 0;
    int32_t missileSound = 0;
    int32_t casterImpactKit = 0;
    int32_t targetImpactKit = 0;
    int32_t missileFollowGroundHeight = 0;
    int32_t missileFollowGroundDropSpeed = 0;
    int32_t missileFollowGroundApproach = 0;
    int32_t missileFollowGroundFlags = 0;
    int32_t missileMotion = 0;
    int32_t instantAreaKit = 0;
    int32_t impactAreaKit = 0;
    int32_t persistentAreaKit = 0;
    /// What the newer file alone has.
    uint32_t missileCastPositionerId = 0;
    uint32_t missileImpactPositionerId = 0;
    /// Other visuals to play in place of this one: against an enemy, for the caster's own eyes, with less blood, with
    /// less movement of the camera.
    uint32_t hostileSpellVisualId = 0;
    uint32_t casterSpellVisualId = 0;
    uint32_t lowViolenceSpellVisualId = 0;
    uint32_t reducedCameraMovementSpellVisualId = 0;
    /// The missiles: the rows of SpellVisualMissile that have this set.
    uint32_t missileSetId = 0;
    uint32_t raidMissileSetId = 0;
    uint32_t damageNumberDelay = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellVisualRow, missileCastOffset), 0, 3, F32 },
            { offsetof(SpellVisualRow, missileImpactOffset), 1, 3, F32 },
            { offsetof(SpellVisualRow, stateKit), 2, 1, I32 },
            { offsetof(SpellVisualRow, animEventSoundId), 3, 1, U32 },
            { offsetof(SpellVisualRow, flags), 4, 1, U32 },
            { offsetof(SpellVisualRow, missileAttachment), 5, 1, I32 },
            { offsetof(SpellVisualRow, missileDestinationAttachment), 6, 1, I32 },
            { offsetof(SpellVisualRow, missileCastPositionerId), 7, 1, U32 },
            { offsetof(SpellVisualRow, missileImpactPositionerId), 8, 1, U32 },
            { offsetof(SpellVisualRow, missileTargetingKit), 9, 1, U32 },
            { offsetof(SpellVisualRow, hostileSpellVisualId), 10, 1, U32 },
            { offsetof(SpellVisualRow, casterSpellVisualId), 11, 1, U32 },
            { offsetof(SpellVisualRow, missileSetId), 12, 1, U32 },
            { offsetof(SpellVisualRow, damageNumberDelay), 13, 1, U32 },
            { offsetof(SpellVisualRow, lowViolenceSpellVisualId), 14, 1, U32 },
            { offsetof(SpellVisualRow, raidMissileSetId), 15, 1, U32 },
            { offsetof(SpellVisualRow, reducedCameraMovementSpellVisualId), 16, 1, U32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualRow, id), 0, 1, U32 },
            { offsetof(SpellVisualRow, precastKit), 1, 1, I32 },
            { offsetof(SpellVisualRow, castKit), 2, 1, I32 },
            { offsetof(SpellVisualRow, impactKit), 3, 1, I32 },
            { offsetof(SpellVisualRow, stateKit), 4, 1, I32 },
            { offsetof(SpellVisualRow, stateDoneKit), 5, 1, I32 },
            { offsetof(SpellVisualRow, channelKit), 6, 1, I32 },
            { offsetof(SpellVisualRow, hasMissile), 7, 1, I32 },
            { offsetof(SpellVisualRow, missileModel), 8, 1, I32 },
            { offsetof(SpellVisualRow, missilePathType), 9, 1, I32 },
            { offsetof(SpellVisualRow, missileDestinationAttachment), 10, 1, I32 },
            { offsetof(SpellVisualRow, missileSound), 11, 1, I32 },
            { offsetof(SpellVisualRow, animEventSoundId), 12, 1, U32 },
            { offsetof(SpellVisualRow, flags), 13, 1, U32 },
            { offsetof(SpellVisualRow, casterImpactKit), 14, 1, I32 },
            { offsetof(SpellVisualRow, targetImpactKit), 15, 1, I32 },
            { offsetof(SpellVisualRow, missileAttachment), 16, 1, I32 },
            { offsetof(SpellVisualRow, missileFollowGroundHeight), 17, 1, I32 },
            { offsetof(SpellVisualRow, missileFollowGroundDropSpeed), 18, 1, I32 },
            { offsetof(SpellVisualRow, missileFollowGroundApproach), 19, 1, I32 },
            { offsetof(SpellVisualRow, missileFollowGroundFlags), 20, 1, I32 },
            { offsetof(SpellVisualRow, missileMotion), 21, 1, I32 },
            { offsetof(SpellVisualRow, missileTargetingKit), 22, 1, U32 },
            { offsetof(SpellVisualRow, instantAreaKit), 23, 1, I32 },
            { offsetof(SpellVisualRow, impactAreaKit), 24, 1, I32 },
            { offsetof(SpellVisualRow, persistentAreaKit), 25, 1, I32 },
            { offsetof(SpellVisualRow, missileCastOffset), 26, 3, F32 },
            { offsetof(SpellVisualRow, missileImpactOffset), 29, 3, F32 },
        };
        return COLUMNS;
    }
};

/** A kit starts at one moment of a spell and ends at another, on the caster, the target or a place. */
struct SpellVisualEventRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellVisualEvent", 0x865F512E };

    /// The moments, for startEvent and endEvent.
    enum Event : uint32_t {
        EVENT_NONE = 0,
        EVENT_PRECAST_START = 1,
        EVENT_PRECAST_END = 2,
        EVENT_CAST = 3,
        EVENT_TRAVEL_START = 4,
        EVENT_TRAVEL_END = 5,
        EVENT_IMPACT = 6,
        EVENT_AURA_START = 7,
        EVENT_AURA_END = 8,
        EVENT_AREA_START = 9,
        EVENT_AREA_END = 10,
        EVENT_CHANNEL_START = 11,
        EVENT_CHANNEL_END = 12,
        /// As an end: the kit plays once and ends by itself.
        EVENT_ONE_SHOT = 13,
        NUM_EVENTS = 14,
    };

    /// On whom or where the kit plays.
    enum Target : int32_t {
        TARGET_NONE = 0,
        TARGET_CASTER = 1,
        TARGET_TARGET = 2,
        TARGET_AREA = 3,
        TARGET_TARGET_NOT_CASTER = 4,
        TARGET_MISSILE_DESTINATION = 5,
        NUM_TARGETS = 6,
    };

    uint32_t id = 0;
    /// The SpellVisual row it belongs to.
    uint32_t visualId = 0;
    uint32_t startEvent = 0;
    uint32_t endEvent = 0;
    /// How long after its moment the kit starts and ends, in milliseconds: a time between the least and the most.
    int32_t startMinOffsetMs = 0;
    int32_t startMaxOffsetMs = 0;
    int32_t endMinOffsetMs = 0;
    int32_t endMaxOffsetMs = 0;
    int32_t targetType = 0;
    /// A SpellVisualKit row.
    int32_t kitId = 0;
    /// The stages of a spell held to grow stronger, between which the event counts. 0 and 0: always.
    int32_t startEmpowerStage = 0;
    int32_t endEmpowerStage = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualEventRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellVisualEventRow, visualId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(SpellVisualEventRow, startEvent), 0, 1, U32 },
            { offsetof(SpellVisualEventRow, endEvent), 1, 1, U32 },
            { offsetof(SpellVisualEventRow, startMinOffsetMs), 2, 1, I32 },
            { offsetof(SpellVisualEventRow, startMaxOffsetMs), 3, 1, I32 },
            { offsetof(SpellVisualEventRow, endMinOffsetMs), 4, 1, I32 },
            { offsetof(SpellVisualEventRow, endMaxOffsetMs), 5, 1, I32 },
            { offsetof(SpellVisualEventRow, targetType), 6, 1, I32 },
            { offsetof(SpellVisualEventRow, kitId), 7, 1, I32 },
            { offsetof(SpellVisualEventRow, startEmpowerStage), 8, 1, I32 },
            { offsetof(SpellVisualEventRow, endEmpowerStage), 9, 1, I32 },
        };
        return COLUMNS;
    }
};

/** A kit: what is seen and heard at one moment of a spell. */
struct SpellVisualKitRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellVisualKit", 0xC069D9C4 };
    static constexpr Formats::StockLayout STOCK = { 38, 0 };
    static constexpr uint32_t SPECIALS = 3;
    static constexpr uint32_t PROCEDURES = 4;

    uint32_t id = 0;
    /// What a 3.3.5 file says of a kit: one animation, one model for each of its places, one sound, one shake of the
    /// camera and up to four procedures. A kit of a newer file says all of these as SpellVisualKitEffect rows.
    int32_t startAnimId = 0;
    int32_t animId = 0;
    int32_t headEffect = 0;
    int32_t chestEffect = 0;
    int32_t baseEffect = 0;
    int32_t leftHandEffect = 0;
    int32_t rightHandEffect = 0;
    int32_t breathEffect = 0;
    int32_t leftWeaponEffect = 0;
    int32_t rightWeaponEffect = 0;
    int32_t specialEffect[SPECIALS] = {};
    int32_t worldEffect = 0;
    int32_t soundId = 0;
    int32_t shakeId = 0;
    int32_t charProc[PROCEDURES] = {};
    float charParamZero[PROCEDURES] = {};
    float charParamOne[PROCEDURES] = {};
    float charParamTwo[PROCEDURES] = {};
    float charParamThree[PROCEDURES] = {};
    /// The flags of the 3.3.5 file.
    int32_t flags = 0;
    /// What the newer file alone has. Its two words of flags are not those of the 3.3.5 file.
    uint32_t newerFlags[2] = {};
    uint32_t clutterLevel = 0;
    /// A SpellVisualKit row.
    uint32_t fallbackKitId = 0;
    /// The kit waits a time between the two before it plays.
    uint32_t delayMin = 0;
    uint32_t delayMax = 0;
    /// What to play in place of the kit when the player asks for fewer effects, and for the fewest.
    uint32_t minimumDensityFilterType = 0;
    uint32_t minimumDensityFilterParam = 0;
    uint32_t reducedDensityFilterType = 0;
    uint32_t reducedDensityFilterParam = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualKitRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellVisualKitRow, clutterLevel), 0, 1, U32 },
            { offsetof(SpellVisualKitRow, fallbackKitId), 1, 1, U32 },
            { offsetof(SpellVisualKitRow, delayMin), 2, 1, U32, 16 },
            { offsetof(SpellVisualKitRow, delayMax), 3, 1, U32, 16 },
            { offsetof(SpellVisualKitRow, minimumDensityFilterType), 4, 1, U32 },
            { offsetof(SpellVisualKitRow, minimumDensityFilterParam), 5, 1, U32 },
            { offsetof(SpellVisualKitRow, reducedDensityFilterType), 6, 1, U32 },
            { offsetof(SpellVisualKitRow, reducedDensityFilterParam), 7, 1, U32 },
            { offsetof(SpellVisualKitRow, newerFlags), 8, 2, U32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualKitRow, id), 0, 1, U32 },
            { offsetof(SpellVisualKitRow, startAnimId), 1, 1, I32 },
            { offsetof(SpellVisualKitRow, animId), 2, 1, I32 },
            { offsetof(SpellVisualKitRow, headEffect), 3, 1, I32 },
            { offsetof(SpellVisualKitRow, chestEffect), 4, 1, I32 },
            { offsetof(SpellVisualKitRow, baseEffect), 5, 1, I32 },
            { offsetof(SpellVisualKitRow, leftHandEffect), 6, 1, I32 },
            { offsetof(SpellVisualKitRow, rightHandEffect), 7, 1, I32 },
            { offsetof(SpellVisualKitRow, breathEffect), 8, 1, I32 },
            { offsetof(SpellVisualKitRow, leftWeaponEffect), 9, 1, I32 },
            { offsetof(SpellVisualKitRow, rightWeaponEffect), 10, 1, I32 },
            { offsetof(SpellVisualKitRow, specialEffect), 11, SPECIALS, I32 },
            { offsetof(SpellVisualKitRow, worldEffect), 14, 1, I32 },
            { offsetof(SpellVisualKitRow, soundId), 15, 1, I32 },
            { offsetof(SpellVisualKitRow, shakeId), 16, 1, I32 },
            { offsetof(SpellVisualKitRow, charProc), 17, PROCEDURES, I32 },
            { offsetof(SpellVisualKitRow, charParamZero), 21, PROCEDURES, F32 },
            { offsetof(SpellVisualKitRow, charParamOne), 25, PROCEDURES, F32 },
            { offsetof(SpellVisualKitRow, charParamTwo), 29, PROCEDURES, F32 },
            { offsetof(SpellVisualKitRow, charParamThree), 33, PROCEDURES, F32 },
            { offsetof(SpellVisualKitRow, flags), 37, 1, I32 },
        };
        return COLUMNS;
    }
};

/** One thing a newer kit does: a model put on the body, a sound, an animation, a procedure. */
struct SpellVisualKitEffectRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellVisualKitEffect", 0xE3206CA2 };

    /// What `effect` names, by `effectType`.
    enum Type : uint32_t {
        TYPE_PROCEDURE = 1,     ///< a SpellProceduralEffect row
        TYPE_MODEL_ATTACH = 2,  ///< a SpellVisualKitModelAttach row
        TYPE_CAMERA = 3,        ///< a row of a table of camera effects
        TYPE_CAMERA_2 = 4,
        TYPE_SOUND = 5,         ///< a row of the table of sounds
        TYPE_ANIMATION = 6,     ///< a SpellVisualAnim row
        TYPE_SHADOWY = 7,
        TYPE_EMISSION = 8,
        TYPE_OUTLINE = 9,
        TYPE_UNIT_SOUND = 10,   ///< a kind of sound of the unit, not a row
        TYPE_DISSOLVE = 11,
        TYPE_EDGE_GLOW = 12,
        TYPE_BEAM = 13,
        TYPE_CLIENT_SCENE = 14,
        TYPE_CLONE = 15,
        TYPE_GRADIENT = 16,
        TYPE_BARRAGE = 17,
        TYPE_ROPE = 18,
        TYPE_SCREEN = 19,
        NUM_TYPES = 32,
    };

    uint32_t id = 0;
    /// The SpellVisualKit row it belongs to.
    uint32_t kitId = 0;
    uint32_t effectType = 0;
    uint32_t effect = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualKitEffectRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellVisualKitEffectRow, kitId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(SpellVisualKitEffectRow, effectType), 0, 1, U32 },
            { offsetof(SpellVisualKitEffectRow, effect), 1, 1, U32 },
        };
        return COLUMNS;
    }
};

/** A model put on a kit: which one, where on the body, turned and sized how. */
struct SpellVisualKitModelAttachRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellVisualKitModelAttach", 0x02CF8554 };
    static constexpr Formats::StockLayout STOCK = { 10, 0 };

    uint32_t id = 0;
    /// The kit the row belongs to. A newer kit names its models by its SpellVisualKitEffect rows, and one model row
    /// can serve several kits: there this member is one of them.
    uint32_t parentKitId = 0;
    /// A SpellVisualEffectName row.
    uint32_t effectNameId = 0;
    /// The attachment of the model of the unit; -1: none, the model stands where the unit is.
    int32_t attachmentId = 0;
    float offset[3] = {};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;
    /// What the newer file alone has.
    float offsetVariation[3] = {};
    float yawVariation = 0.0f;
    float pitchVariation = 0.0f;
    float rollVariation = 0.0f;
    /// The size of the model, times that of its SpellVisualEffectName row. A 3.3.5 file has no such column: 0.
    float scale = 0.0f;
    float scaleVariation = 0.0f;
    uint32_t positionerId = 0;
    /// Animations of the model itself; -1: none.
    int32_t startAnimId = 0;
    int32_t animId = 0;
    int32_t endAnimId = 0;
    uint32_t animKitId = 0;
    uint32_t newerFlags = 0;
    uint32_t lowDefModelAttachId = 0;
    /// Seconds before the model shows.
    float startDelay = 0.0f;
    /// The two last fields of the newer file, as it stores them: no meaning known.
    uint32_t later20 = 0;
    uint32_t later21 = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualKitModelAttachRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, parentKitId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, offset), 0, 3, F32 },
            { offsetof(SpellVisualKitModelAttachRow, offsetVariation), 1, 3, F32 },
            { offsetof(SpellVisualKitModelAttachRow, effectNameId), 2, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, attachmentId), 3, 1, I32, 8 },
            { offsetof(SpellVisualKitModelAttachRow, positionerId), 4, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, yaw), 5, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, pitch), 6, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, roll), 7, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, yawVariation), 8, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, pitchVariation), 9, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, rollVariation), 10, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, scale), 11, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, scaleVariation), 12, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, startAnimId), 13, 1, I32, 16 },
            { offsetof(SpellVisualKitModelAttachRow, animId), 14, 1, I32, 16 },
            { offsetof(SpellVisualKitModelAttachRow, endAnimId), 15, 1, I32, 16 },
            { offsetof(SpellVisualKitModelAttachRow, animKitId), 16, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, newerFlags), 17, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, lowDefModelAttachId), 18, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, startDelay), 19, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, later20), 20, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, later21), 21, 1, U32, 16 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualKitModelAttachRow, id), 0, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, parentKitId), 1, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, effectNameId), 2, 1, U32 },
            { offsetof(SpellVisualKitModelAttachRow, attachmentId), 3, 1, I32 },
            { offsetof(SpellVisualKitModelAttachRow, offset), 4, 3, F32 },
            { offsetof(SpellVisualKitModelAttachRow, yaw), 7, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, pitch), 8, 1, F32 },
            { offsetof(SpellVisualKitModelAttachRow, roll), 9, 1, F32 },
        };
        return COLUMNS;
    }
};

/** The model of an effect. */
struct SpellVisualEffectNameRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellVisualEffectName", 0x2245CEE6 };
    static constexpr Formats::StockLayout STOCK = { 7, 0 };

    /// What `genericId` names, by `type`.
    enum Type : uint32_t {
        TYPE_FILE = 0,    ///< nothing: the model is `modelFile`
        TYPE_ITEM = 1,    ///< an item
        TYPE_DISPLAY = 2, ///< a look of creature
    };

    uint32_t id = 0;
    /// The model, by FileDataID, in a newer file; 0 in a 3.3.5 one, which names it by `fileName`.
    uint32_t modelFile = 0;
    /// The name of the row and the path of the model in a 3.3.5 file; empty in a newer one.
    const char* name = "";
    const char* fileName = "";
    float areaEffectSize = 0.0f;
    float scale = 0.0f;
    float minAllowedScale = 0.0f;
    float maxAllowedScale = 0.0f;
    /// What the newer file alone has.
    float baseMissileSpeed = 0.0f;
    float alpha = 0.0f;
    uint32_t newerFlags = 0;
    /// A texture to put on the model, by FileDataID; 0: its own.
    uint32_t textureFile = 0;
    float effectRadius = 0.0f;
    uint32_t type = 0;
    uint32_t genericId = 0;
    uint32_t ribbonQualityId = 0;
    uint32_t dissolveEffectId = 0;
    int32_t modelPosition = 0;
    /// The two last fields of the newer file, as it stores them: no meaning known.
    uint32_t later14 = 0;
    uint32_t later15 = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualEffectNameRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, modelFile), 0, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, baseMissileSpeed), 1, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, scale), 2, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, minAllowedScale), 3, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, maxAllowedScale), 4, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, alpha), 5, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, newerFlags), 6, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, textureFile), 7, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, effectRadius), 8, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, type), 9, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, genericId), 10, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, ribbonQualityId), 11, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, dissolveEffectId), 12, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, modelPosition), 13, 1, I32 },
            { offsetof(SpellVisualEffectNameRow, later14), 14, 1, U32, 8 },
            { offsetof(SpellVisualEffectNameRow, later15), 15, 1, U32, 16 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualEffectNameRow, id), 0, 1, U32 },
            { offsetof(SpellVisualEffectNameRow, name), 1, 1, Text },
            { offsetof(SpellVisualEffectNameRow, fileName), 2, 1, Text },
            { offsetof(SpellVisualEffectNameRow, areaEffectSize), 3, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, scale), 4, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, minAllowedScale), 5, 1, F32 },
            { offsetof(SpellVisualEffectNameRow, maxAllowedScale), 6, 1, F32 },
        };
        return COLUMNS;
    }
};

/** One missile of a set: its model, where it leaves and lands, how it flies. */
struct SpellVisualMissileRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellVisualMissile", 0xEC765EB2 };

    uint32_t id = 0;
    /// The set: SpellVisualRow::missileSetId.
    uint32_t setId = 0;
    float castOffset[3] = {};
    float impactOffset[3] = {};
    /// A SpellVisualEffectName row.
    uint32_t effectNameId = 0;
    /// A row of the table of sounds.
    uint32_t soundId = 0;
    /// Attachments of the caster and of the target; -1: none.
    int32_t attachment = 0;
    int32_t destinationAttachment = 0;
    uint32_t castPositionerId = 0;
    uint32_t impactPositionerId = 0;
    /// A missile that follows the ground: how high, how fast it drops, how it comes near, in thousandths.
    int32_t followGroundHeight = 0;
    int32_t followGroundDropSpeed = 0;
    int32_t followGroundApproach = 0;
    uint32_t flags = 0;
    /// A SpellMissileMotion row.
    uint32_t missileMotionId = 0;
    uint32_t animKitId = 0;
    uint32_t clutterLevel = 0;
    /// How long a missile stuck in its target stays, in milliseconds; 0: 5000.
    uint32_t decayTimeAfterImpact = 0;
    /// Field 17 of the file, as it stores it: no meaning known.
    uint32_t later17 = 0;
    uint32_t minimumDensityFilterType = 0;
    uint32_t minimumDensityFilterParam = 0;
    uint32_t reducedDensityFilterType = 0;
    uint32_t reducedDensityFilterParam = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualMissileRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellVisualMissileRow, setId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(SpellVisualMissileRow, castOffset), 0, 3, F32 },
            { offsetof(SpellVisualMissileRow, impactOffset), 1, 3, F32 },
            { offsetof(SpellVisualMissileRow, effectNameId), 3, 1, U32 },
            { offsetof(SpellVisualMissileRow, soundId), 4, 1, U32 },
            { offsetof(SpellVisualMissileRow, attachment), 5, 1, I32, 8 },
            { offsetof(SpellVisualMissileRow, destinationAttachment), 6, 1, I32, 8 },
            { offsetof(SpellVisualMissileRow, castPositionerId), 7, 1, U32 },
            { offsetof(SpellVisualMissileRow, impactPositionerId), 8, 1, U32 },
            { offsetof(SpellVisualMissileRow, followGroundHeight), 9, 1, I32 },
            { offsetof(SpellVisualMissileRow, followGroundDropSpeed), 10, 1, I32 },
            { offsetof(SpellVisualMissileRow, followGroundApproach), 11, 1, I32 },
            { offsetof(SpellVisualMissileRow, flags), 12, 1, U32 },
            { offsetof(SpellVisualMissileRow, missileMotionId), 13, 1, U32 },
            { offsetof(SpellVisualMissileRow, animKitId), 14, 1, U32 },
            { offsetof(SpellVisualMissileRow, clutterLevel), 15, 1, U32 },
            { offsetof(SpellVisualMissileRow, decayTimeAfterImpact), 16, 1, U32 },
            { offsetof(SpellVisualMissileRow, later17), 17, 1, U32 },
            { offsetof(SpellVisualMissileRow, minimumDensityFilterType), 18, 1, U32 },
            { offsetof(SpellVisualMissileRow, minimumDensityFilterParam), 19, 1, U32 },
            { offsetof(SpellVisualMissileRow, reducedDensityFilterType), 20, 1, U32 },
            { offsetof(SpellVisualMissileRow, reducedDensityFilterParam), 21, 1, U32 },
        };
        return COLUMNS;
    }
};

/** The animation a kit asks of the unit; -1: none. */
struct SpellVisualAnimRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellVisualAnim", 0xF233613A };

    uint32_t id = 0;
    int32_t initialAnimId = 0;
    int32_t loopAnimId = 0;
    uint32_t animKitId = 0;
    /// The last field of the file, as it stores it: no meaning known.
    int32_t later3 = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellVisualAnimRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellVisualAnimRow, initialAnimId), 0, 1, I32, 16 },
            { offsetof(SpellVisualAnimRow, loopAnimId), 1, 1, I32, 16 },
            { offsetof(SpellVisualAnimRow, animKitId), 2, 1, U32, 16 },
            { offsetof(SpellVisualAnimRow, later3), 3, 1, I32 },
        };
        return COLUMNS;
    }
};

/** A procedure of a kit: a kind, and four numbers whose meaning the kind gives. */
struct SpellProceduralEffectRow {
    static constexpr Formats::TableLayout LAYOUT = { "SpellProceduralEffect", 0xB442AB81 };
    static constexpr uint32_t VALUES = 4;

    uint32_t id = 0;
    uint32_t type = 0;
    float value[VALUES] = {};

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SpellProceduralEffectRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SpellProceduralEffectRow, type), 0, 1, U32, 8 },
            { offsetof(SpellProceduralEffectRow, value), 1, VALUES, F32 },
        };
        return COLUMNS;
    }
};

/** A sound of the newer table of sounds: how loud, how far, how it varies. Its files are SoundKitEntry rows. */
struct SoundKitRow {
    static constexpr Formats::TableLayout LAYOUT = { "SoundKit", 0xA7FB0451 };

    /// Flags the public descriptions of the table name.
    enum Flags : uint32_t {
        FLAG_NO_DUPLICATES = 0x20,
        FLAG_LOOPING = 0x200,
        FLAG_VARY_PITCH = 0x400,
        FLAG_VARY_VOLUME = 0x800,
    };

    uint32_t id = 0;
    uint32_t soundType = 0;
    float volume = 0.0f;
    uint32_t flags = 0;
    float minDistance = 0.0f;
    float distanceCutoff = 0.0f;
    uint32_t eaxDef = 0;
    uint32_t soundKitAdvancedId = 0;
    float volumeVariationPlus = 0.0f;
    float volumeVariationMinus = 0.0f;
    float pitchVariationPlus = 0.0f;
    float pitchVariationMinus = 0.0f;
    uint32_t dialogType = 0;
    float pitchAdjust = 0.0f;
    uint32_t busOverwriteId = 0;
    uint32_t maxInstances = 0;
    uint32_t soundMixGroupId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SoundKitRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SoundKitRow, soundType), 0, 1, U32 },
            { offsetof(SoundKitRow, volume), 1, 1, F32 },
            { offsetof(SoundKitRow, flags), 2, 1, U32 },
            { offsetof(SoundKitRow, minDistance), 3, 1, F32 },
            { offsetof(SoundKitRow, distanceCutoff), 4, 1, F32 },
            { offsetof(SoundKitRow, eaxDef), 5, 1, U32, 8 },
            { offsetof(SoundKitRow, soundKitAdvancedId), 6, 1, U32 },
            { offsetof(SoundKitRow, volumeVariationPlus), 7, 1, F32 },
            { offsetof(SoundKitRow, volumeVariationMinus), 8, 1, F32 },
            { offsetof(SoundKitRow, pitchVariationPlus), 9, 1, F32 },
            { offsetof(SoundKitRow, pitchVariationMinus), 10, 1, F32 },
            { offsetof(SoundKitRow, dialogType), 11, 1, U32, 8 },
            { offsetof(SoundKitRow, pitchAdjust), 12, 1, F32 },
            { offsetof(SoundKitRow, busOverwriteId), 13, 1, U32, 16 },
            { offsetof(SoundKitRow, maxInstances), 14, 1, U32, 8 },
            { offsetof(SoundKitRow, soundMixGroupId), 15, 1, U32 },
        };
        return COLUMNS;
    }
};

/** One file of a sound: one is drawn each time the sound plays, by its weight. */
struct SoundKitEntryRow {
    static constexpr Formats::TableLayout LAYOUT = { "SoundKitEntry", 0x8F82FF7D };

    uint32_t id = 0;
    /// The SoundKit row it belongs to.
    uint32_t soundKitId = 0;
    /// The file, by FileDataID.
    uint32_t file = 0;
    uint32_t frequency = 0;
    float volume = 0.0f;
    uint32_t playerConditionId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(SoundKitEntryRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(SoundKitEntryRow, soundKitId), 0, 1, U32 },
            { offsetof(SoundKitEntryRow, file), 1, 1, U32 },
            { offsetof(SoundKitEntryRow, frequency), 2, 1, U32, 8 },
            { offsetof(SoundKitEntryRow, volume), 3, 1, F32 },
            { offsetof(SoundKitEntryRow, playerConditionId), 4, 1, U32 },
        };
        return COLUMNS;
    }
};
