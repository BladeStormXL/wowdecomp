#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/formats/tables/Table.h"

/**
 * The rows of the tables of the small plants of the ground, as the client holds them: one type a table, with the
 * columns of the newer file. A row is filled from the 3.3.5 file (.dbc) or from the newer one (.db2), each from its own fields. When both
 * have its id the row is the newer one, with the members only the 3.3.5 file has taken from the row of that file.
 * A member neither gives keeps the value given here.
 */

/** What grows on a ground texture: up to four models, how often each, and how many in all. */
struct GroundEffectTextureRow {
    static constexpr Formats::TableLayout LAYOUT = { "GroundEffectTexture", 0xD93D5678 };
    static constexpr Formats::StockLayout STOCK = { 11, 0 };
    static constexpr uint32_t DOODADS = 4;

    uint32_t id = 0;
    uint32_t density = 0;
    /// The kind of ground, for the sound of steps.
    uint32_t sound = 0;
    /// GroundEffectDoodad rows. A place that is not used holds all its bits set, in the width of its file.
    uint32_t doodadId[DOODADS] = {};
    int32_t doodadWeight[DOODADS] = {};
    /// The last field of the newer file, as the file stores it: nothing reads it yet.
    uint32_t later[DOODADS] = {};

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(GroundEffectTextureRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(GroundEffectTextureRow, density), 0, 1, U32 },
            { offsetof(GroundEffectTextureRow, sound), 1, 1, U32, 8 },
            { offsetof(GroundEffectTextureRow, doodadId), 2, DOODADS, U32, 16 },
            { offsetof(GroundEffectTextureRow, doodadWeight), 3, DOODADS, I32, 8 },
            { offsetof(GroundEffectTextureRow, later), 4, DOODADS, U32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(GroundEffectTextureRow, id), 0, 1, U32 },
            { offsetof(GroundEffectTextureRow, doodadId), 1, DOODADS, U32 },
            { offsetof(GroundEffectTextureRow, doodadWeight), 5, DOODADS, I32 },
            { offsetof(GroundEffectTextureRow, density), 9, 1, U32 },
            { offsetof(GroundEffectTextureRow, sound), 10, 1, U32 },
        };
        return COLUMNS;
    }
};

/** One small model of the ground. */
struct GroundEffectDoodadRow {
    static constexpr Formats::TableLayout LAYOUT = { "GroundEffectDoodad", 0xCFD94A21 };
    static constexpr Formats::StockLayout STOCK = { 3, 0 };

    uint32_t id = 0;
    /// FileDataID of the model, in a newer file; 0 in a 3.3.5 one, which names it by `path`.
    uint32_t model = 0;
    /// The file of the model inside the folder of the small models, in a 3.3.5 file; empty in a newer one.
    const char* path = "";
    uint32_t flags = 0;
    float animScale = 0.0f;
    float pushScale = 0.0f;
    /// The fields after these, as the file stores them: nothing reads them yet.
    uint32_t later[5] = {};

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(GroundEffectDoodadRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(GroundEffectDoodadRow, model), 0, 1, U32 },
            { offsetof(GroundEffectDoodadRow, flags), 1, 1, U32 },
            { offsetof(GroundEffectDoodadRow, animScale), 2, 1, F32 },
            { offsetof(GroundEffectDoodadRow, pushScale), 3, 1, F32 },
            { offsetof(GroundEffectDoodadRow, later) + 0 * sizeof(uint32_t), 4, 1, U32 },
            { offsetof(GroundEffectDoodadRow, later) + 1 * sizeof(uint32_t), 5, 1, U32 },
            { offsetof(GroundEffectDoodadRow, later) + 2 * sizeof(uint32_t), 6, 1, U32 },
            { offsetof(GroundEffectDoodadRow, later) + 3 * sizeof(uint32_t), 7, 1, U32 },
            { offsetof(GroundEffectDoodadRow, later) + 4 * sizeof(uint32_t), 8, 1, U32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(GroundEffectDoodadRow, id), 0, 1, U32 },
            { offsetof(GroundEffectDoodadRow, path), 1, 1, Text },
            { offsetof(GroundEffectDoodadRow, flags), 2, 1, U32 },
        };
        return COLUMNS;
    }
};
