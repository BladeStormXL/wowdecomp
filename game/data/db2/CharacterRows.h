#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/formats/tables/Table.h"

/**
 * The rows of the tables that say how a character looks, each as its newer file (.db2) has it. The 3.3.5 client has no
 * file for them: what CharSections, CharHairGeosets and CharacterFacialHairStyles say of a character in 3.3.5 is said
 * here by choices. A model of character has options (skin colour, hair style), an option has choices, and a choice has
 * elements: the meshes it shows, the textures it lays on the character. CharacterLooks.h follows the rows from one table to the
 * other.
 *
 * CreatureExtraRow alone is filled from both files, each row from its own file, as the rows of CreatureRows.h.
 *
 * A column that no reader follows is not read.
 */

/** Which model a race has for a sex. */
struct CharacterRaceModelRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrRaceXChrModel", 0xA203BC29 };

    uint32_t id = 0;
    uint32_t raceId = 0;
    /// A ChrModel row.
    uint32_t modelId = 0;
    uint32_t sexId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterRaceModelRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterRaceModelRow, raceId), 0, 1, U32, 8 },
            { offsetof(CharacterRaceModelRow, modelId), 1, 1, U32 },
            { offsetof(CharacterRaceModelRow, sexId), 2, 1, U32, 8 },
        };
        return COLUMNS;
    }
};

/** A model of character. */
struct CharacterModelRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrModel", 0x03FAB755 };

    enum FLAGS : uint32_t {
        /// The race has feet no boot covers: its feet keep their skin.
        BARE_FEET = 0x1,
    };

    uint32_t id = 0;
    uint32_t sexId = 0;
    /// The CreatureDisplayInfo row of the model, of the newer file.
    uint32_t displayId = 0;
    /// The CharComponentTextureLayouts row of its textures.
    uint32_t layoutId = 0;
    uint32_t flags = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterModelRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterModelRow, sexId), 3, 1, U32, 8 },
            { offsetof(CharacterModelRow, displayId), 4, 1, U32 },
            { offsetof(CharacterModelRow, layoutId), 5, 1, U32 },
            { offsetof(CharacterModelRow, flags), 6, 1, U32 },
        };
        return COLUMNS;
    }
};

/** One layer of a texture that is put together for a model, laid in the order of `layer`. */
struct CharacterLayerRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrModelTextureLayer", 0xD0583FB4 };

    /// The targets that depend on what the character wears.
    enum TARGETS : uint32_t {
        UNDERWEAR_LEGS = 13,
        UNDERWEAR_TORSO = 14,
    };

    uint32_t id = 0;
    /// The layout it belongs to.
    uint32_t layoutId = 0;
    /// The kind of texture of the model it is laid on: the numbers of M2TEXTURETYPE, and those the newer models add.
    uint32_t textureType = 0;
    uint32_t layer = 0;
    /// CharacterBlend.
    uint32_t blendMode = 0;
    /// The rectangles of the layout it covers, one bit for each CharacterRectangleRow::section; -1: the whole texture.
    int32_t sections = 0;
    /// What a choice names to lay its texture here: CharacterMaterialRow::target. The second one is 0 everywhere.
    uint32_t targets[2] = {};

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterLayerRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterLayerRow, layoutId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(CharacterLayerRow, textureType), 0, 1, U32 },
            { offsetof(CharacterLayerRow, layer), 1, 1, U32 },
            { offsetof(CharacterLayerRow, blendMode), 3, 1, U32 },
            { offsetof(CharacterLayerRow, sections), 4, 1, I32 },
            { offsetof(CharacterLayerRow, targets), 7, 2, U32 },
        };
        return COLUMNS;
    }
};

/** The size of the skin of a model. */
struct CharacterLayoutRow {
    static constexpr Formats::TableLayout LAYOUT = { "CharComponentTextureLayouts", 0x0B9AF134 };

    uint32_t id = 0;
    uint32_t width = 0;
    uint32_t height = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterLayoutRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterLayoutRow, width), 0, 1, U32 },
            { offsetof(CharacterLayoutRow, height), 1, 1, U32 },
        };
        return COLUMNS;
    }
};

/** One rectangle of the skin of a model. */
struct CharacterRectangleRow {
    static constexpr Formats::TableLayout LAYOUT = { "CharComponentTextureSections", 0x2173BA71 };

    uint32_t id = 0;
    uint32_t layoutId = 0;
    /// The part of the body: 0 to 7 are those of COMPONENT_SECTIONS, 9 and above the face and what is beside it.
    uint32_t section = 0;
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterRectangleRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterRectangleRow, layoutId), 0, 1, U32 },
            { offsetof(CharacterRectangleRow, section), 1, 1, U32 },
            { offsetof(CharacterRectangleRow, x), 2, 1, I32 },
            { offsetof(CharacterRectangleRow, y), 3, 1, I32 },
            { offsetof(CharacterRectangleRow, width), 4, 1, I32 },
            { offsetof(CharacterRectangleRow, height), 5, 1, I32 },
        };
        return COLUMNS;
    }
};

/** Something that can be chosen for a model: its skin, its hair, its beard. */
struct CharacterOptionRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationOption", 0xDCC2A86E };

    uint32_t id = 0;
    uint32_t modelId = 0;
    uint32_t order = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterOptionRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterOptionRow, modelId), 4, 1, U32 },
            { offsetof(CharacterOptionRow, order), 5, 1, U32 },
        };
        return COLUMNS;
    }
};

/** One value of an option. */
struct CharacterChoiceRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationChoice", 0x9559C358 };

    uint32_t id = 0;
    uint32_t optionId = 0;
    /// What it asks for: a CharacterRequirementRow; 0: nothing.
    uint32_t requirementId = 0;
    uint32_t order = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterChoiceRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterChoiceRow, optionId), 2, 1, U32 },
            { offsetof(CharacterChoiceRow, requirementId), 3, 1, U32 },
            { offsetof(CharacterChoiceRow, order), 5, 1, U32, 16 },
        };
        return COLUMNS;
    }
};

/** One thing a choice does to the character. Each member but the first two names a row of a table, 0 for none. */
struct CharacterElementRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationElement", 0x6483C37E };

    uint32_t id = 0;
    uint32_t choiceId = 0;
    /// It is done only beside this other choice; 0: always.
    uint32_t relatedChoiceId = 0;
    uint32_t geosetId = 0;
    uint32_t skinnedModelId = 0;
    uint32_t materialId = 0;
    uint32_t boneSetId = 0;
    /// Another body in place of the one of the model: CharacterBodyRow.
    uint32_t bodyId = 0;
    /// A change of the meshes of what the character wears.
    uint32_t itemGeosetId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterElementRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterElementRow, choiceId), 0, 1, U32 },
            { offsetof(CharacterElementRow, relatedChoiceId), 1, 1, U32 },
            { offsetof(CharacterElementRow, geosetId), 2, 1, U32 },
            { offsetof(CharacterElementRow, skinnedModelId), 3, 1, U32 },
            { offsetof(CharacterElementRow, materialId), 4, 1, U32 },
            { offsetof(CharacterElementRow, boneSetId), 5, 1, U32 },
            { offsetof(CharacterElementRow, bodyId), 6, 1, U32 },
            { offsetof(CharacterElementRow, itemGeosetId), 8, 1, U32 },
        };
        return COLUMNS;
    }
};

/** A mesh a choice shows: the mesh group * 100 + mesh, alone of its group. */
struct CharacterGeosetRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationGeoset", 0xBF55F2FB };

    uint32_t id = 0;
    uint32_t group = 0;
    uint32_t mesh = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterGeosetRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterGeosetRow, group), 0, 1, U32, 8 },
            { offsetof(CharacterGeosetRow, mesh), 1, 1, U32 },
        };
        return COLUMNS;
    }
};

/** A texture a choice lays on the character. */
struct CharacterMaterialRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationMaterial", 0xBE9767E9 };

    uint32_t id = 0;
    /// Where it is laid: the layers of the layout that have this target.
    uint32_t target = 0;
    /// What it is: the files TextureFileRow gives this number.
    uint32_t material = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterMaterialRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterMaterialRow, target), 0, 1, U32 },
            { offsetof(CharacterMaterialRow, material), 1, 1, U32 },
        };
        return COLUMNS;
    }
};

/** What a choice asks of the character that takes it. */
struct CharacterRequirementRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationReq", 0xCA154412 };

    enum TYPE : uint32_t {
        /// A player may take it. Without this bit it is for creatures.
        PLAYER = 0x1,
    };

    uint32_t id = 0;
    uint32_t type = 0;
    /// The classes that may have it, one bit for each from the first; 0 and -1: all.
    int32_t classMask = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterRequirementRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterRequirementRow, type), 1, 1, U32 },
            { offsetof(CharacterRequirementRow, classMask), 2, 1, I32 },
        };
        return COLUMNS;
    }
};

/** A choice that satisfies a requirement: one of those of the requirement is enough. */
struct CharacterRequiredChoiceRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationReqChoice", 0xF925BC6F };

    uint32_t id = 0;
    uint32_t requirementId = 0;
    uint32_t choiceId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterRequiredChoiceRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterRequiredChoiceRow, requirementId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(CharacterRequiredChoiceRow, choiceId), 0, 1, U32 },
        };
        return COLUMNS;
    }
};

/** The choice a value of a 3.3.5 character stands for. One value may stand for several choices, one row each. */
struct CharacterConversionRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationConversion", 0x98D50CBD };

    /// The values of a 3.3.5 character, as this table numbers them.
    enum VALUE : uint32_t {
        SKIN = 1,
        FACE = 2,
        HAIR_STYLE = 3,
        HAIR_COLOR = 4,
        FACIAL_HAIR = 5,
        VALUES = 6,
    };

    uint32_t id = 0;
    uint32_t raceId = 0;
    uint32_t sexId = 0;
    /// VALUE, and what that value is.
    uint32_t value = 0;
    uint32_t number = 0;
    uint32_t choiceId = 0;
    /// The row holds only for a character whose other value is this one; 0: always.
    uint32_t otherValue = 0;
    uint32_t otherNumber = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterConversionRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterConversionRow, raceId), 0, 1, U32, 8 },
            { offsetof(CharacterConversionRow, sexId), 1, 1, U32, 8 },
            { offsetof(CharacterConversionRow, value), 2, 1, U32 },
            { offsetof(CharacterConversionRow, number), 3, 1, U32 },
            { offsetof(CharacterConversionRow, choiceId), 4, 1, U32 },
            { offsetof(CharacterConversionRow, otherValue), 5, 1, U32 },
            { offsetof(CharacterConversionRow, otherNumber), 6, 1, U32 },
        };
        return COLUMNS;
    }
};

/** The places a choice gives some bones of the model: the shape of a face. */
struct CharacterBoneSetRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationBoneSet", 0xCC2CFF6E };

    uint32_t id = 0;
    /// The file of the places.
    uint32_t file = 0;
    /// The file of the model whose bones they are.
    uint32_t modelFile = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterBoneSetRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterBoneSetRow, file), 0, 1, U32 },
            { offsetof(CharacterBoneSetRow, modelFile), 1, 1, U32 },
        };
        return COLUMNS;
    }
};

/** A mesh of another model that a choice adds, which moves with the bones of the character. */
struct CharacterSkinnedModelRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationSkinnedModel", 0x4C32AA8A };

    uint32_t id = 0;
    /// The file of the other model.
    uint32_t file = 0;
    /// The mesh it shows: group * 100 + mesh.
    uint32_t group = 0;
    uint32_t mesh = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterSkinnedModelRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterSkinnedModelRow, file), 0, 1, U32 },
            { offsetof(CharacterSkinnedModelRow, group), 1, 1, U32 },
            { offsetof(CharacterSkinnedModelRow, mesh), 2, 1, U32 },
        };
        return COLUMNS;
    }
};

/** Another body a choice gives the character in place of the one of its model, as an orc that stands upright. */
struct CharacterBodyRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustomizationCondModel", 0x601A4522 };

    uint32_t id = 0;
    /// The CreatureModelData row of the body, of the newer file.
    uint32_t modelId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterBodyRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterBodyRow, modelId), 0, 1, U32 },
        };
        return COLUMNS;
    }
};

/** A mesh of what a character wears that another one takes the place of: the cloak that leaves room for a tail. */
struct CharacterItemGeosetRow {
    static constexpr Formats::TableLayout LAYOUT = { "ChrCustItemGeoModify", 0x2986E1F3 };

    uint32_t id = 0;
    uint32_t group = 0;
    uint32_t mesh = 0;
    uint32_t replacement = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CharacterItemGeosetRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CharacterItemGeosetRow, group), 0, 1, U32, 8 },
            { offsetof(CharacterItemGeosetRow, mesh), 1, 1, U32 },
            { offsetof(CharacterItemGeosetRow, replacement), 2, 1, U32 },
        };
        return COLUMNS;
    }
};

/** A group of meshes a helmet hides on a race. */
struct HelmetGeosetRow {
    static constexpr Formats::TableLayout LAYOUT = { "HelmetGeosetData", 0x103B3B37 };

    uint32_t id = 0;
    /// The number items name: the same as that of a HelmetGeosetVisData row of the 3.3.5 file.
    uint32_t helmetId = 0;
    uint32_t raceId = 0;
    uint32_t group = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(HelmetGeosetRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(HelmetGeosetRow, helmetId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(HelmetGeosetRow, raceId), 0, 1, U32 },
            { offsetof(HelmetGeosetRow, group), 1, 1, U32, 8 },
        };
        return COLUMNS;
    }
};

/** A file of a material. */
struct TextureFileRow {
    static constexpr Formats::TableLayout LAYOUT = { "TextureFileData", 0xBD7C74C2 };

    enum USAGE : uint32_t {
        COLOR = 0,
    };

    /// The FileDataID of the texture.
    uint32_t id = 0;
    /// USAGE: the colours of the material, or its shine and its glow.
    uint32_t usage = 0;
    uint32_t material = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(TextureFileRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(TextureFileRow, usage), 1, 1, U32, 8 },
            { offsetof(TextureFileRow, material), 2, 1, U32 },
        };
        return COLUMNS;
    }
};

/** A choice of a creature made like the character of a player. */
struct CreatureChoiceRow {
    static constexpr Formats::TableLayout LAYOUT = { "CreatureDisplayInfoOption", 0x2F331C33 };

    uint32_t id = 0;
    /// The CreatureExtraRow it belongs to.
    uint32_t extraId = 0;
    uint32_t optionId = 0;
    uint32_t choiceId = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureChoiceRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CreatureChoiceRow, extraId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(CreatureChoiceRow, optionId), 0, 1, U32 },
            { offsetof(CreatureChoiceRow, choiceId), 1, 1, U32 },
        };
        return COLUMNS;
    }
};

/** One thing a creature dressed like a character wears. */
struct CreatureItemRow {
    static constexpr Formats::TableLayout LAYOUT = { "NPCModelItemSlotDisplayInfo", 0xC2057F5B };

    /// The CreatureDisplayInfoExtra row of the creature.
    uint32_t extraId = 0;
    /// An ItemDisplayInfo row.
    int32_t itemDisplayId = 0;
    /// The slots of CreatureExtraRow::items, in the same order. A few rows have a slot past them, which nothing shows.
    uint32_t slot = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureItemRow, extraId), Formats::COLUMN_PARENT, 1, U32 },
            { offsetof(CreatureItemRow, itemDisplayId), 0, 1, I32 },
            { offsetof(CreatureItemRow, slot), 1, 1, U32 },
        };
        return COLUMNS;
    }
};

/**
 * A creature made like the character of a player. The 3.3.5 file gives the five values of its look, what it wears and
 * the name of its skin; the newer one gives its skin by number, and its look by choices (CreatureChoiceRow).
 */
struct CreatureExtraRow {
    static constexpr Formats::TableLayout LAYOUT = { "CreatureDisplayInfoExtra", 0x4D9FE25C };
    static constexpr Formats::StockLayout STOCK = { 21, 0 };
    static constexpr uint32_t ITEMS = 11;

    enum FLAGS : uint32_t {
        /// Of a 3.3.5 row, for a player: it wears the skin of the row and not its own.
        HAS_BAKED_TEXTURE = 0x1,
    };

    uint32_t id = 0;
    uint32_t raceId = 0;
    uint32_t sexId = 0;
    /// In a newer file; 0: no class of its own.
    uint32_t classId = 0;
    uint32_t flags = 0;
    /// The five values of a 3.3.5 file.
    uint32_t skinId = 0;
    uint32_t faceId = 0;
    uint32_t hairStyleId = 0;
    uint32_t hairColorId = 0;
    uint32_t facialHairId = 0;
    /// The ItemDisplayInfo rows of what it wears, by ITEM_SLOT, in a 3.3.5 file. The newer files have them in rows of their
    /// own (CreatureItemRow): who dresses a creature asks CreatureLooks::ItemsOf.
    int32_t items[ITEMS] = {};
    /// Its skin with what it wears painted on it: the name of a file in a 3.3.5 row, its materials in a newer one. The
    /// second is for the model of today, the first for the one before; most rows have one of them.
    const char* bakeName = "";
    uint32_t bakeMaterial = 0;
    uint32_t bakeMaterialHD = 0;

    static std::span<const Formats::RowColumn> Columns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureExtraRow, id), Formats::COLUMN_ID, 1, U32 },
            { offsetof(CreatureExtraRow, raceId), 1, 1, U32, 8 },
            { offsetof(CreatureExtraRow, sexId), 2, 1, U32, 8 },
            { offsetof(CreatureExtraRow, classId), 3, 1, U32, 8 },
            { offsetof(CreatureExtraRow, bakeMaterial), 5, 1, U32 },
            { offsetof(CreatureExtraRow, bakeMaterialHD), 6, 1, U32 },
        };
        return COLUMNS;
    }

    static std::span<const Formats::RowColumn> StockColumns() {
        using enum Formats::ColumnKind;
        static constexpr Formats::RowColumn COLUMNS[] = {
            { offsetof(CreatureExtraRow, id), 0, 1, U32 },
            { offsetof(CreatureExtraRow, raceId), 1, 1, U32 },
            { offsetof(CreatureExtraRow, sexId), 2, 1, U32 },
            { offsetof(CreatureExtraRow, skinId), 3, 1, U32 },
            { offsetof(CreatureExtraRow, faceId), 4, 1, U32 },
            { offsetof(CreatureExtraRow, hairStyleId), 5, 1, U32 },
            { offsetof(CreatureExtraRow, hairColorId), 6, 1, U32 },
            { offsetof(CreatureExtraRow, facialHairId), 7, 1, U32 },
            { offsetof(CreatureExtraRow, items), 8, ITEMS, I32 },
            { offsetof(CreatureExtraRow, flags), 19, 1, U32 },
            { offsetof(CreatureExtraRow, bakeName), 20, 1, Text },
        };
        return COLUMNS;
    }
};
