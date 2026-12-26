#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/formats/tables/Table.h"

/**
 * The rows of the tables of animations and of emotes, each filled from the 3.3.5 file (.dbc) or from the newer one
 * (.db2), from its own fields. A row is as its file has it: a member its file has no column for keeps the value written
 * below, and nothing of a row of the other file is put into it. Animations.h says which row an id means and how the
 * game reads these rows.
 */

/** An animation: what is played in its place by a model that lacks it, and what the game does with it. */
struct AnimationRow {
    static constexpr Formats::TableLayout LAYOUT = { "AnimationData", 0xBBF66A3C };
    static constexpr Formats::StockLayout STOCK = { 8, 0 };

    /// The flags of a 3.3.5 row the client reads, in three words. The words have others, which nothing here reads.
    enum StockWeaponFlags : uint32_t {
        STOCK_WEAPONS_AWAY_AT_ONCE = 0x4,
        STOCK_WEAPONS_AWAY = 0x10,
        STOCK_WEAPONS_DRAWN = 0x20,
    };

    enum StockBodyFlags : uint32_t {
        STOCK_STOPS_MOVEMENT = 0x80,
    };

    enum StockFallbackFlags : uint32_t {
        STOCK_FALLBACK_BACKWARDS = 0x10,
        STOCK_FALLBACK_HOLDS_END = 0x20,
    };

    /**
     * The flags of a newer row, in its first word. Each was found by comparing the rows of the ids both files have
     * (131 in the data at hand), and has one number for each side: the rows where both files say it, those where the
     * 3.3.5 file alone says it, those where the newer file alone does. The first five say what a flag of the 3.3.5 row
     * says. The others say what the 3.3.5 client knows by a list of behaviours written in its code.
     *
     * What the comparison does not show is not named and not read: that an animation stops the movement of its unit
     * (one row of both files has it), the bits 0, 1 and 6, which are the first, second and seventh of the third word of
     * a 3.3.5 row and which nothing reads there either, and the bits 2, 9, 13, 15, 25, 27, 30 and 31. Bit 29 is on every
     * animation of a spell, cast, channelled or held ready, and does not tell which.
     */
    enum Flags : uint32_t {
        WEAPONS_AWAY_AT_ONCE = 1u << 3,   ///< 20, 1, 0
        FALLBACK_BACKWARDS = 1u << 4,     ///< 6, 0, 0
        FALLBACK_HOLDS_END = 1u << 5,     ///< 8, 0, 0
        WEAPONS_AWAY = 1u << 11,          ///< 25, 3, 0
        WEAPONS_DRAWN = 1u << 12,         ///< 14, 0, 1
        /// A stance held ready: with a weapon, with a spell, stunned, knocked down. Read to leave the stance out of the
        /// animations of a bow, of a rifle and of a thrown weapon, whose flags are on it too.
        READY = 1u << 7,
        UPPER_BODY = 1u << 16,            ///< 77, 0, 0
        BOW = 1u << 17,                   ///< 3, 0, 0 without the stance
        RIFLE = 1u << 18,                 ///< 3, 0, 0 without the stance
        DEAD_OR_DYING = 1u << 20,         ///< 4, 0, 0
        MELEE_ATTACK = 1u << 21,          ///< 18, 0, 0
        WEAPON_SPECIAL = 1u << 22,        ///< 3, 0, 0
        WOUND = 1u << 23,                 ///< 6, 0, 0
        UNARMED = 1u << 24,               ///< 6, 0, 0
        THROWN = 1u << 26,                ///< 4, 0, 0 without the stance; the bit 19 is on the same rows
    };

    uint32_t id = 0;
    /// Its name, in a 3.3.5 file; empty in a newer one.
    const char* name = "";
    /// The animation played in its place by a model that lacks it: an AnimationData row. The row itself: none.
    uint32_t fallback = 0;
    /// What the animation is, for the game: the id of the one it is a form of, or its own.
    int32_t behaviorId = 0;
    /// ANIMATION_TIER: the form of the behaviour for a unit on the ground, in water, in the air.
    int32_t behaviorTier = 0;
    /// The three words of a 3.3.5 row.
    uint32_t stockWeaponFlags = 0;
    uint32_t stockBodyFlags = 0;
    uint32_t stockFallbackFlags = 0;
    /// The two words of a newer row. The second is 1 on two rows of the data and is not read.
    uint32_t flags[2] = {};

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(AnimationRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(AnimationRow, fallback), 0, 1, U32, 16 },
            { offsetof(AnimationRow, behaviorTier), 1, 1, I32, 8 },
            { offsetof(AnimationRow, behaviorId), 2, 1, I32, 16 },
            { offsetof(AnimationRow, flags), 3, 2, U32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(AnimationRow, id), 0, 1, U32 },
            { offsetof(AnimationRow, name), 1, 1, Text },
            { offsetof(AnimationRow, stockWeaponFlags), 2, 1, U32 },
            { offsetof(AnimationRow, stockBodyFlags), 3, 1, U32 },
            { offsetof(AnimationRow, stockFallbackFlags), 4, 1, U32 },
            { offsetof(AnimationRow, fallback), 5, 1, U32 },
            { offsetof(AnimationRow, behaviorId), 6, 1, I32 },
            { offsetof(AnimationRow, behaviorTier), 7, 1, I32 },
        };
        return COLUMNS;
    }
};

/**
 * An emote: an animation a unit plays once or holds, with its sound and what is shown with it. The two files give the
 * flags, the procedure and its number the same meaning (EMOTE_FLAGS, EMOTESPECPROCS): on the 175 rows both have, a flag
 * the client reads is where the 3.3.5 file has it, or is gone.
 */
struct EmoteRow {
    static constexpr Formats::TableLayout LAYOUT = { "Emotes", 0x0A598B68 };
    static constexpr Formats::StockLayout STOCK = { 7, 0 };

    uint32_t id = 0;
    const char* slashCommand = "";
    /// An AnimationData row; -1 in a newer file: none.
    int32_t animId = 0;
    uint32_t flags = 0;
    int32_t specProc = 0;
    int32_t specProcParam = 0;
    /// The sound, in a 3.3.5 file: a row of its table of sounds.
    int32_t soundId = 0;
    /// The sound as a newer file names it: a row of its own table of sounds, which keeps the ids of the rows the 3.3.5
    /// table has. 0 in a 3.3.5 file.
    uint32_t newerSoundId = 0;
    /// What is shown on the unit for as long as the emote lasts: a SpellVisualKit row of the newer file. 0: nothing, as
    /// in every 3.3.5 row.
    uint32_t visualKitId = 0;
    /// Which classes and which races the emote is for, a bit for each. The client does not hold an emote back for them:
    /// the server names the emote to play. In the data at hand the first is -1, every class, in every row, and the
    /// second is 0 on emotes made for creatures.
    int32_t classMask = -1;
    uint32_t raceMasks[2] = { 0xFFFFFFFF, 0xFFFFFFFF };

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(EmoteRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(EmoteRow, slashCommand), 0, 1, Text },
            { offsetof(EmoteRow, animId), 1, 1, I32 },
            { offsetof(EmoteRow, flags), 2, 1, U32 },
            { offsetof(EmoteRow, specProc), 3, 1, I32 },
            { offsetof(EmoteRow, specProcParam), 4, 1, I32 },
            { offsetof(EmoteRow, newerSoundId), 5, 1, U32 },
            { offsetof(EmoteRow, visualKitId), 6, 1, U32 },
            { offsetof(EmoteRow, classMask), 7, 1, I32 },
            { offsetof(EmoteRow, raceMasks), 8, 2, U32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(EmoteRow, id), 0, 1, U32 },
            { offsetof(EmoteRow, slashCommand), 1, 1, Text },
            { offsetof(EmoteRow, animId), 2, 1, I32 },
            { offsetof(EmoteRow, flags), 3, 1, U32 },
            { offsetof(EmoteRow, specProc), 4, 1, I32 },
            { offsetof(EmoteRow, specProcParam), 5, 1, I32 },
            { offsetof(EmoteRow, soundId), 6, 1, I32 },
        };
        return COLUMNS;
    }
};
