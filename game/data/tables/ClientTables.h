#pragma once

#include <string>
#include <vector>
#include "engine/formats/tables/Table.h"
#include "game/data/tables/CreatureRows.h"
#include "game/data/tables/GroundEffectRows.h"
#include "game/data/tables/LightRows.h"
#include "game/data/tables/LiquidRows.h"
#include "game/data/tables/SpellVisualRows.h"

/**
 * The tables the client reads from its 3.3.5 file (.dbc) and from a newer file (.db2) together, as rows of one type.
 *
 * When a newer file is present its data are used (TableRules.h): for an id both files have the row of the newer file
 * wins, column by column, and what the newer file has no column for is taken from the row of the 3.3.5 file. A row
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
/// The creatures, where the data has their newer files: the newer row wins an id both files have, filled from the
/// 3.3.5 row where its file has no column. Empty without a newer file. CreatureTables.h says how these rows reach the
/// rows the 3.3.5 client reads. The groups of meshes have a newer file alone.
extern Formats::Table<CreatureModelRow> g_creatureModelTable;
extern Formats::Table<CreatureDisplayRow> g_creatureDisplayTable;
extern Formats::Table<CreatureDisplayGeosetRow> g_creatureDisplayGeosetTable;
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
