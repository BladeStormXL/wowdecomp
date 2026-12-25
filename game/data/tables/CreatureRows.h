#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/formats/tables/Table.h"

/**
 * The rows of the tables of creatures, each filled from the 3.3.5 file (.dbc) or from the newer one (.db2), from its
 * own fields. Where both files have an id the newer row is the row, and takes from the 3.3.5 row the members its own
 * file has no column for. The 3.3.5 client reads its creatures as CreatureModelDataRec and CreatureDisplayInfoRec;
 * CreatureTables.h says how these rows reach them.
 *
 * Two members can say one thing in two ways: a file by its path in the 3.3.5 row, by its number in the newer one. A
 * row of the newer file that an id of the 3.3.5 file filled holds both, and the number is the one that counts.
 *
 * A column of the newer file that names a row of a table the client reads from its 3.3.5 file alone is not read: the
 * blood, the footprints and the camera shakes of a model, the blood and the particle colours of a display. Their ids
 * are those of the newer tables, and mean something else in the 3.3.5 ones; the members here are those of the 3.3.5
 * file. The sounds are read apart (newerSoundId): their table keeps its ids, so one the 3.3.5 table has is the same
 * row.
 */

/** A model of creature: its file, its size and what it collides with. */
struct CreatureModelRow {
    static constexpr Formats::TableLayout LAYOUT = { "CreatureModelData", 0x0F5449F8 };
    static constexpr Formats::StockLayout STOCK = { 28, 0 };

    uint32_t id = 0;
    /// The box of the model: the least x, y and z, then the greatest.
    float geoBox[6] = {};
    uint32_t flags = 0;
    /// The model, by FileDataID, in a newer file; 0 in a 3.3.5 one, which names it by `modelName`.
    uint32_t file = 0;
    /// The path of the model in a 3.3.5 file; empty in a newer one.
    const char* modelName = "";
    float footprintTextureLength = 0.0f;
    float footprintTextureWidth = 0.0f;
    float footprintParticleScale = 0.0f;
    int32_t sizeClass = 0;
    float collisionWidth = 0.0f;
    float collisionHeight = 0.0f;
    float worldEffectScale = 0.0f;
    float attachedEffectScale = 0.0f;
    float modelScale = 0.0f;
    float missileCollisionRadius = 0.0f;
    float missileCollisionPush = 0.0f;
    float missileCollisionRaise = 0.0f;
    float mountHeight = 0.0f;
    /// Rows of the 3.3.5 tables, which the 3.3.5 file alone gives.
    int32_t bloodId = 0;
    int32_t footprintTextureId = 0;
    int32_t foleyMaterialId = 0;
    int32_t footstepShakeSize = 0;
    int32_t deathThudShakeSize = 0;
    int32_t soundId = 0;
    /// The sounds of the model as a newer file names them: a row of its own table of sounds, which keeps the ids of
    /// the rows the 3.3.5 table has. 0 in a 3.3.5 file.
    uint32_t newerSoundId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureModelRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CreatureModelRow, geoBox), 0, 6, F32 },
            { offsetof(CreatureModelRow, flags), 1, 1, U32 },
            { offsetof(CreatureModelRow, file), 2, 1, U32 },
            { offsetof(CreatureModelRow, footprintTextureLength), 7, 1, F32 },
            { offsetof(CreatureModelRow, footprintTextureWidth), 8, 1, F32 },
            { offsetof(CreatureModelRow, footprintParticleScale), 9, 1, F32 },
            { offsetof(CreatureModelRow, newerSoundId), 13, 1, U32 },
            { offsetof(CreatureModelRow, sizeClass), 14, 1, I32, 8 },
            { offsetof(CreatureModelRow, collisionWidth), 15, 1, F32 },
            { offsetof(CreatureModelRow, collisionHeight), 16, 1, F32 },
            { offsetof(CreatureModelRow, worldEffectScale), 17, 1, F32 },
            { offsetof(CreatureModelRow, attachedEffectScale), 20, 1, F32 },
            { offsetof(CreatureModelRow, modelScale), 21, 1, F32 },
            { offsetof(CreatureModelRow, missileCollisionRadius), 22, 1, F32 },
            { offsetof(CreatureModelRow, missileCollisionPush), 23, 1, F32 },
            { offsetof(CreatureModelRow, missileCollisionRaise), 24, 1, F32 },
            { offsetof(CreatureModelRow, mountHeight), 25, 1, F32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureModelRow, id), 0, 1, U32 },
            { offsetof(CreatureModelRow, flags), 1, 1, U32 },
            { offsetof(CreatureModelRow, modelName), 2, 1, Text },
            { offsetof(CreatureModelRow, sizeClass), 3, 1, I32 },
            { offsetof(CreatureModelRow, modelScale), 4, 1, F32 },
            { offsetof(CreatureModelRow, bloodId), 5, 1, I32 },
            { offsetof(CreatureModelRow, footprintTextureId), 6, 1, I32 },
            { offsetof(CreatureModelRow, footprintTextureLength), 7, 1, F32 },
            { offsetof(CreatureModelRow, footprintTextureWidth), 8, 1, F32 },
            { offsetof(CreatureModelRow, footprintParticleScale), 9, 1, F32 },
            { offsetof(CreatureModelRow, foleyMaterialId), 10, 1, I32 },
            { offsetof(CreatureModelRow, footstepShakeSize), 11, 1, I32 },
            { offsetof(CreatureModelRow, deathThudShakeSize), 12, 1, I32 },
            { offsetof(CreatureModelRow, soundId), 13, 1, I32 },
            { offsetof(CreatureModelRow, collisionWidth), 14, 1, F32 },
            { offsetof(CreatureModelRow, collisionHeight), 15, 1, F32 },
            { offsetof(CreatureModelRow, mountHeight), 16, 1, F32 },
            { offsetof(CreatureModelRow, geoBox), 17, 6, F32 },
            { offsetof(CreatureModelRow, worldEffectScale), 23, 1, F32 },
            { offsetof(CreatureModelRow, attachedEffectScale), 24, 1, F32 },
            { offsetof(CreatureModelRow, missileCollisionRadius), 25, 1, F32 },
            { offsetof(CreatureModelRow, missileCollisionPush), 26, 1, F32 },
            { offsetof(CreatureModelRow, missileCollisionRaise), 27, 1, F32 },
        };
        return COLUMNS;
    }
};

/** A look of creature: a model, its textures, its size. */
struct CreatureDisplayRow {
    static constexpr Formats::TableLayout LAYOUT = { "CreatureDisplayInfo", 0x7275F5F6 };
    static constexpr Formats::StockLayout STOCK = { 16, 0 };
    static constexpr uint32_t TEXTURES = 4;
    static constexpr uint32_t STOCK_TEXTURES = 3;

    uint32_t id = 0;
    /// A CreatureModelData row.
    uint32_t modelId = 0;
    int32_t sizeClass = 0;
    float modelScale = 0.0f;
    uint32_t modelAlpha = 0;
    /// A CreatureDisplayInfoExtra row, of the tables of the file the row comes from: a creature made like the character
    /// of a player.
    int32_t extendedDisplayInfoId = 0;
    /// The picture of the portrait, by FileDataID, in a newer file; 0: none.
    uint32_t portraitTextureFile = 0;
    /// The textures the model leaves to its display, by FileDataID, in a newer file; 0: none.
    uint32_t textureFile[TEXTURES] = {};
    /// The same textures in a 3.3.5 file: the name of a file in the folder of the model, without its extension.
    const char* textureVariation[STOCK_TEXTURES] = { "", "", "" };
    /// The portrait in a 3.3.5 file: the name of a picture of the folder of the icons, without its extension.
    const char* portraitTextureName = "";
    /// The groups of meshes shown, four bits for each of the first eight, in a 3.3.5 file. The newer file has a table
    /// for it (CreatureDisplayGeosetRow).
    int32_t creatureGeosetData = 0;
    /// Rows of the 3.3.5 tables, which the 3.3.5 file alone gives.
    int32_t soundId = 0;
    int32_t bloodId = 0;
    int32_t npcSoundId = 0;
    int32_t particleColorId = 0;
    int32_t objectEffectPackageId = 0;
    /// The sounds of the look as a newer file names them, as CreatureModelRow::newerSoundId. 0: those of the model.
    uint32_t newerSoundId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureDisplayRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CreatureDisplayRow, modelId), 1, 1, U32, 16 },
            { offsetof(CreatureDisplayRow, newerSoundId), 2, 1, U32 },
            { offsetof(CreatureDisplayRow, sizeClass), 3, 1, I32, 8 },
            { offsetof(CreatureDisplayRow, modelScale), 4, 1, F32 },
            { offsetof(CreatureDisplayRow, modelAlpha), 5, 1, U32, 8 },
            { offsetof(CreatureDisplayRow, extendedDisplayInfoId), 7, 1, I32 },
            { offsetof(CreatureDisplayRow, portraitTextureFile), 11, 1, U32 },
            { offsetof(CreatureDisplayRow, textureFile), 27, TEXTURES, U32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureDisplayRow, id), 0, 1, U32 },
            { offsetof(CreatureDisplayRow, modelId), 1, 1, U32 },
            { offsetof(CreatureDisplayRow, soundId), 2, 1, I32 },
            { offsetof(CreatureDisplayRow, extendedDisplayInfoId), 3, 1, I32 },
            { offsetof(CreatureDisplayRow, modelScale), 4, 1, F32 },
            { offsetof(CreatureDisplayRow, modelAlpha), 5, 1, U32 },
            { offsetof(CreatureDisplayRow, textureVariation), 6, STOCK_TEXTURES, Text },
            { offsetof(CreatureDisplayRow, portraitTextureName), 9, 1, Text },
            { offsetof(CreatureDisplayRow, sizeClass), 10, 1, I32 },
            { offsetof(CreatureDisplayRow, bloodId), 11, 1, I32 },
            { offsetof(CreatureDisplayRow, npcSoundId), 12, 1, I32 },
            { offsetof(CreatureDisplayRow, particleColorId), 13, 1, I32 },
            { offsetof(CreatureDisplayRow, creatureGeosetData), 14, 1, I32 },
            { offsetof(CreatureDisplayRow, objectEffectPackageId), 15, 1, I32 },
        };
        return COLUMNS;
    }
};

/** One group of meshes a display shows of its model: the group (index + 1) * 100, and which mesh of it. */
struct CreatureDisplayGeosetRow {
    static constexpr Formats::TableLayout LAYOUT = { "CreatureDisplayInfoGeosetData", 0x5E539080 };

    uint32_t id = 0;
    /// The CreatureDisplayInfo row it belongs to.
    uint32_t displayId = 0;
    uint32_t index = 0;
    uint32_t value = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureDisplayGeosetRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CreatureDisplayGeosetRow, displayId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(CreatureDisplayGeosetRow, index), 0, 1, U32, 8 },
            { offsetof(CreatureDisplayGeosetRow, value), 1, 1, U32, 8 },
        };
        return COLUMNS;
    }
};
