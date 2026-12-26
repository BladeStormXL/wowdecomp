#pragma once

#include <string>
#include <vector>
#include "engine/formats/tables/Table.h"
#include "game/data/db2/AnimationRows.h"
#include "game/data/db2/CharacterRows.h"
#include "game/data/db2/CreatureRows.h"
#include "game/data/db2/GroundEffectRows.h"
#include "game/data/db2/ItemRows.h"
#include "game/data/db2/LightRows.h"
#include "game/data/db2/LiquidRows.h"
#include "game/data/db2/PlacedObjectRows.h"
#include "game/data/db2/SpellVisualRows.h"

/**
 * The tables the client reads from its 3.3.5 file (.dbc) and from a newer file (.db2) together, as rows of one type.
 *
 * When a newer file is present its data are used (TableRules.h): for an id both files have the row of the newer file
 * wins, as its file has it, and the row of the 3.3.5 file is kept apart, whole. Neither is filled from the other. A row
 * only one file has is the row of that file. The rows of the newer files come first, then those the 3.3.5 file alone
 * has. A newer file whose layout is not the one its row type was written for is left out, with one line in the console
 * that names the table and both layout numbers; so is a damaged one. Without any newer file a table holds the rows of
 * the 3.3.5 file, in its order.
 *
 * The rows are read when the client starts and stay where they are until it ends: a row pointer holds for the
 * session. The rows of liquids and of ground effects are loaded and joined, but nothing draws from them yet: the client
 * still reads its 3.3.5 tables for both. The light of a frame finds the sets of the
 * lights around the camera and their LightData rows by id, a search in a sorted list for each; no file is opened and
 * no text is compared for a frame.
 *
 * A newer file may hold parts the client has no key for. Their rows are not in the table; the console says how many
 * a file kept back, and Sources() counts them.
 */
extern Formats::Table<LightRow> g_lightTable;
extern Formats::Table<LightParamsRow> g_lightParamsTable;
extern Formats::Table<LightDataRow> g_lightDataTable;
extern Formats::Table<LightSkyboxRow> g_lightSkyboxTable;
extern Formats::Table<LiquidTypeRow> g_liquidTypeTable;
extern Formats::Table<LiquidObjectRow> g_liquidObjectTable;
extern Formats::Table<LiquidMaterialRow> g_liquidMaterialTable;
extern Formats::Table<GroundEffectTextureRow> g_groundEffectTextureTable;
extern Formats::Table<GroundEffectDoodadRow> g_groundEffectDoodadTable;
/// The props a newer map has beside those of its tiles, and what they look like, from newer files alone: PlacedObjects.h.
extern Formats::Table<PlacedObjectRow> g_placedObjectTable;
extern Formats::Table<PlacedObjectDisplayRow> g_placedObjectDisplayTable;
/// The creatures: the models and the looks of the 3.3.5 files, and those of the newer files where the data has them,
/// each row as its file has it. CreatureLooks.h says which row an id means. The groups of meshes have a newer file
/// alone.
extern Formats::Table<CreatureModelRow> g_creatureModelTable;
extern Formats::Table<CreatureDisplayRow> g_creatureDisplayTable;
extern Formats::Table<CreatureDisplayGeosetRow> g_creatureDisplayGeosetTable;
/// The creatures made like the character of a player, of both kinds of file.
extern Formats::Table<CreatureExtraRow> g_creatureExtraTable;
/// The animations and the emotes, of both kinds of file. Animations.h says which row an id means and what it says.
extern Formats::Table<AnimationRow> g_animationTable;
extern Formats::Table<EmoteRow> g_emoteTable;
/// The looks of characters, from newer files alone: empty without them. CharacterLooks.h follows them.
extern Formats::Table<CharacterModelRow> g_characterModelTable;
extern Formats::Table<CharacterRaceModelRow> g_characterRaceModelTable;
extern Formats::Table<CharacterLayerRow> g_characterLayerTable;
extern Formats::Table<CharacterLayoutRow> g_characterLayoutTable;
extern Formats::Table<CharacterRectangleRow> g_characterRectangleTable;
extern Formats::Table<CharacterOptionRow> g_characterOptionTable;
extern Formats::Table<CharacterChoiceRow> g_characterChoiceTable;
extern Formats::Table<CharacterElementRow> g_characterElementTable;
extern Formats::Table<CharacterGeosetRow> g_characterGeosetTable;
extern Formats::Table<CharacterMaterialRow> g_characterMaterialTable;
extern Formats::Table<CharacterRequirementRow> g_characterRequirementTable;
extern Formats::Table<CharacterRequiredChoiceRow> g_characterRequiredChoiceTable;
extern Formats::Table<CharacterConversionRow> g_characterConversionTable;
extern Formats::Table<CharacterBoneSetRow> g_characterBoneSetTable;
extern Formats::Table<CharacterSkinnedModelRow> g_characterSkinnedModelTable;
extern Formats::Table<CharacterBodyRow> g_characterBodyTable;
extern Formats::Table<CharacterItemGeosetRow> g_characterItemGeosetTable;
extern Formats::Table<CreatureChoiceRow> g_creatureChoiceTable;
/// What the creatures dressed like characters wear. CreatureLooks::Load takes what it needs of it and empties the table.
extern Formats::Table<CreatureItemRow> g_creatureItemTable;
extern Formats::Table<HelmetGeosetRow> g_helmetGeosetTable;
extern Formats::Table<TextureFileRow> g_textureFileTable;
extern Formats::Table<ItemDisplayRow> g_itemDisplayTable;
extern Formats::Table<ItemBodyTextureRow> g_itemBodyTextureTable;
extern Formats::Table<ItemModelTextureRow> g_itemModelTextureTable;
extern Formats::Table<ItemModelWearerRow> g_itemModelWearerTable;
extern Formats::Table<ItemTextureWearerRow> g_itemTextureWearerTable;
extern Formats::Table<ModelFileRow> g_modelFileTable;
extern Formats::Table<ItemAppearanceRow> g_itemAppearanceTable;
extern Formats::Table<ItemModifiedAppearanceRow> g_itemModifiedAppearanceTable;
extern Formats::Table<ItemRaceRow> g_itemRaceTable;
/// The newer visuals of spells, where the data has their newer files: empty without them. Each holds the rows of its
/// newer file alone, and the 3.3.5 files of the same names stay with the records the client reads them into.
/// NewerVisuals.h says how they are played. The two tables of sounds are those a newer visual names its sounds in.
extern Formats::Table<SpellVisualRow> g_spellVisualTable;
extern Formats::Table<SpellVisualKitRow> g_spellVisualKitTable;
extern Formats::Table<SpellVisualKitModelAttachRow> g_spellVisualKitModelAttachTable;
extern Formats::Table<SpellVisualEffectNameRow> g_spellVisualEffectNameTable;
extern Formats::Table<SpellVisualEventRow> g_spellVisualEventTable;
extern Formats::Table<SpellVisualKitEffectRow> g_spellVisualKitEffectTable;
extern Formats::Table<SpellVisualMissileRow> g_spellVisualMissileTable;
extern Formats::Table<SpellVisualAnimRow> g_spellVisualAnimTable;
extern Formats::Table<SpellProceduralEffectRow> g_spellProceduralEffectTable;
extern Formats::Table<SoundKitRow> g_soundKitTable;
extern Formats::Table<SoundKitEntryRow> g_soundKitEntryTable;

namespace ClientTables {

/**
 * Reads the tables from the open archives. The three tables of light the 3.3.5 client cannot start without stop it
 * as before when their 3.3.5 file is missing or refused; nothing else here does.
 */
void Load();

/**
 * The files of a table as Load reads them, in its order: the 3.3.5 file when the client has one, then the newer file
 * of the language, then the newer file. A newer file is looked for in DB2FilesClient, then in DBFilesClient. A file
 * the archives do not hold is not in the list.
 *
 * @param table     the name of the table, as its files have it
 * @param stock     whether the 3.3.5 client has a file for it
 * @param locale    the four letters of the language, or an empty text for none
 */
std::vector<Formats::TableSource> ReadSources(const char* table, bool stock, const std::string& locale);

/** The four letters of the language of the client, or an empty text when it has none yet. */
std::string Locale();

} // namespace ClientTables
