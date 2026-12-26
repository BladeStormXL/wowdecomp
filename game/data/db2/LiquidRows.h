#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/formats/tables/Table.h"

/**
 * The rows of the tables of liquids, as the client holds them: one type a table, with the columns of the newer file.
 * A row is filled from the 3.3.5 file (.dbc) or from the newer one (.db2), each from its own fields. When both
 * have its id each row stays as its file has it; ClientTables.h says which one the id finds.
 * A member neither gives keeps the value given here.
 */

/** A kind of liquid: its look, its sound and what it does to the light of who is in it. */
struct LiquidTypeRow {
    static constexpr Formats::TableLayout LAYOUT = { "LiquidType", 0xD1ECEEC9 };
    static constexpr Formats::StockLayout STOCK = { 45, 0 };

    uint32_t id = 0;
    const char* name = "";
    const char* texture[6] = { "", "", "", "", "", "" };
    uint32_t flags = 0;
    /// Water, ocean, magma or slime, 0 to 3.
    uint32_t soundBank = 0;
    uint32_t soundId = 0;
    uint32_t spellId = 0;
    float maxDarkenDepth = 0.0f;
    float fogDarkenIntensity = 0.0f;
    float ambDarkenIntensity = 0.0f;
    float dirDarkenIntensity = 0.0f;
    /// The LightParams row of who is under its surface; 0: the light of the place.
    uint32_t lightId = 0;
    float particleScale = 0.0f;
    uint32_t particleMovement = 0;
    uint32_t particleTexSlots = 0;
    uint32_t materialId = 0;
    uint32_t minimapColor = 0;
    uint32_t frameCount[6] = {};
    /// The 3.3.5 file has the first two.
    uint32_t color[3] = {};
    /// The 3.3.5 file has the first eighteen.
    float floats[38] = {};
    uint32_t ints[4] = {};
    float coefficients[4] = {};

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(LiquidTypeRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(LiquidTypeRow, name), 0, 1, Text },
            { offsetof(LiquidTypeRow, texture), 1, 6, Text },
            { offsetof(LiquidTypeRow, flags), 2, 1, U32 },
            { offsetof(LiquidTypeRow, soundBank), 3, 1, U32 },
            { offsetof(LiquidTypeRow, soundId), 4, 1, U32 },
            { offsetof(LiquidTypeRow, spellId), 5, 1, U32 },
            { offsetof(LiquidTypeRow, maxDarkenDepth), 6, 1, F32 },
            { offsetof(LiquidTypeRow, fogDarkenIntensity), 7, 1, F32 },
            { offsetof(LiquidTypeRow, ambDarkenIntensity), 8, 1, F32 },
            { offsetof(LiquidTypeRow, dirDarkenIntensity), 9, 1, F32 },
            { offsetof(LiquidTypeRow, lightId), 10, 1, U32 },
            { offsetof(LiquidTypeRow, particleScale), 11, 1, F32 },
            { offsetof(LiquidTypeRow, particleMovement), 12, 1, U32 },
            { offsetof(LiquidTypeRow, particleTexSlots), 13, 1, U32 },
            { offsetof(LiquidTypeRow, materialId), 14, 1, U32 },
            { offsetof(LiquidTypeRow, minimapColor), 15, 1, U32 },
            { offsetof(LiquidTypeRow, frameCount), 16, 6, U32 },
            { offsetof(LiquidTypeRow, color), 17, 3, U32 },
            { offsetof(LiquidTypeRow, floats), 18, 38, F32 },
            { offsetof(LiquidTypeRow, ints), 19, 4, U32 },
            { offsetof(LiquidTypeRow, coefficients), 20, 4, F32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(LiquidTypeRow, id), 0, 1, U32 },
            { offsetof(LiquidTypeRow, name), 1, 1, Text },
            { offsetof(LiquidTypeRow, flags), 2, 1, U32 },
            { offsetof(LiquidTypeRow, soundBank), 3, 1, U32 },
            { offsetof(LiquidTypeRow, soundId), 4, 1, U32 },
            { offsetof(LiquidTypeRow, spellId), 5, 1, U32 },
            { offsetof(LiquidTypeRow, maxDarkenDepth), 6, 1, F32 },
            { offsetof(LiquidTypeRow, fogDarkenIntensity), 7, 1, F32 },
            { offsetof(LiquidTypeRow, ambDarkenIntensity), 8, 1, F32 },
            { offsetof(LiquidTypeRow, dirDarkenIntensity), 9, 1, F32 },
            { offsetof(LiquidTypeRow, lightId), 10, 1, U32 },
            { offsetof(LiquidTypeRow, particleScale), 11, 1, F32 },
            { offsetof(LiquidTypeRow, particleMovement), 12, 1, U32 },
            { offsetof(LiquidTypeRow, particleTexSlots), 13, 1, U32 },
            { offsetof(LiquidTypeRow, materialId), 14, 1, U32 },
            { offsetof(LiquidTypeRow, texture), 15, 6, Text },
            { offsetof(LiquidTypeRow, color), 21, 2, U32 },
            { offsetof(LiquidTypeRow, floats), 23, 18, F32 },
            { offsetof(LiquidTypeRow, ints), 41, 4, U32 },
        };
        return COLUMNS;
    }
};

/** A liquid as a tile of the newer maps names it: a kind of liquid and how it flows. The 3.3.5 client has no such table. */
struct LiquidObjectRow {
    static constexpr Formats::TableLayout LAYOUT = { "LiquidObject", 0xCB0D39E8 };

    uint32_t id = 0;
    float flowDirection = 0.0f;
    float flowSpeed = 0.0f;
    uint32_t liquidTypeId = 0;
    uint32_t fishable = 0;
    uint32_t reflection = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(LiquidObjectRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(LiquidObjectRow, flowDirection), 0, 1, F32 },
            { offsetof(LiquidObjectRow, flowSpeed), 1, 1, F32 },
            { offsetof(LiquidObjectRow, liquidTypeId), 2, 1, U32 },
            { offsetof(LiquidObjectRow, fishable), 3, 1, U32 },
            { offsetof(LiquidObjectRow, reflection), 4, 1, U32 },
        };
        return COLUMNS;
    }
};

/** How the surface of a kind of liquid is drawn: what its vertices hold. */
struct LiquidMaterialRow {
    static constexpr Formats::TableLayout LAYOUT = { "LiquidMaterial", 0x98E5D7AA };
    static constexpr Formats::StockLayout STOCK = { 3, 0 };

    /// Of flags: the liquid is there for the eye alone, as a fog is. No row of the 3.3.5 file has it.
    static constexpr uint32_t FLAG_SEEN_ONLY = 0x2;

    uint32_t id = 0;
    uint32_t flags = 0;
    int32_t vertexFormat = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(LiquidMaterialRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(LiquidMaterialRow, flags), 0, 1, U32 },
            { offsetof(LiquidMaterialRow, vertexFormat), 1, 1, I32, 8 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(LiquidMaterialRow, id), 0, 1, U32 },
            { offsetof(LiquidMaterialRow, vertexFormat), 1, 1, I32 },
            { offsetof(LiquidMaterialRow, flags), 2, 1, U32 },
        };
        return COLUMNS;
    }
};
