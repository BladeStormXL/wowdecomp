#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include "game/data/db2/CharacterRows.h"
#include "game/data/db2/CreatureRows.h"

class CM2Model;

/**
 * The looks of creatures and their models, from the 3.3.5 files and from the newer ones.
 *
 * CreatureModelData and CreatureDisplayInfo are each read from both kinds of file into one table of rows
 * (g_creatureModelTable, g_creatureDisplayTable). The rows of the 3.3.5 file and those of the newer file are two sets:
 * each row is as its file has it, and nothing of one is written into the other. A CreatureDisplayRow or a
 * CreatureModelRow is what the game reads of a look or of a model, whichever file it comes from.
 *
 * Find is the one place that says which row an id means:
 *
 *  - the row of the newer file when it has one, with the model that row names, when that model can be drawn on the
 *    map the player is on;
 *  - else the row of the 3.3.5 file, whole, with its own model.
 *
 * Whether a model of the newer file can be drawn is known once one was loaded on the map: who loads one says so with
 * Watch, the answer is kept for the model until the map changes (ForgetMap), and Find reads it. One whose file turns
 * out damaged once it is read cannot be drawn anywhere, and that is kept to the end of the program. Until it is known the
 * newer row is the look. A look whose 3.3.5 file has no row to go back to keeps its newer row. Find decides and
 * writes nothing: the rows of both files stay as they are, and who holds a row that is no longer the one of its look
 * asks Find again.
 *
 * The model of a look is looked for in the set of the look first: a look of the newer file takes the row of the newer
 * file for its model, a look of the 3.3.5 file the row of the 3.3.5 file. What describes a model, its textures and its
 * groups of meshes, then goes with the model it was made for. Only a model the set of the look has no row for is taken
 * from the other set: it is a model of its own there.
 *
 * A row of the newer file names its files by number. Load works out the path of the model of each such row once, from
 * the tables of file names, into CreatureModelRow::modelName, and the name of the portrait of a look. A model with no
 * name, with a path longer than the 259 bytes the client keeps, or that no archive holds, has no path: a look that
 * names it is not given by Find. The textures of a look are asked for with TexturePath when its model is made.
 *
 * A look whose row names a row of CreatureDisplayInfoExtra is a creature made like the character of a player. That row
 * is of the same file as the look (ExtraOf). A newer look whose row the newer file lacks, or whose race has no newer
 * model, is not given by Find. A look the 3.3.5 file dresses that way keeps its 3.3.5 row when its newer row says
 * nothing of it.
 *
 * The looks the 3.3.5 file of races names are the characters of players, their corpses and those of the character
 * screens. Where the newer files have a model for the race and the sex, Find gives the look of that model for the
 * 3.3.5 id: its row has another id, and the game goes on to name the character by the 3.3.5 one. CharacterLooks.h has
 * the rest of such a character.
 *
 * The newer files have columns for the blood, the footprints, the camera shakes, the foley and the sounds of a
 * creature, which name rows of newer tables. Where the data has none of these tables the columns are not followed:
 * what the 3.3.5 tables say is asked from the 3.3.5 rows, with Stock, at the place that needs it.
 *
 * The rows stay where they are from Load to the end of the program: a pointer to one holds for the session. Find
 * searches two sorted lists; it opens no file.
 */

/// A look and its model, as Find gives them: both there, or neither.
struct CreatureLook {
    const CreatureDisplayRow* display = nullptr;
    const CreatureModelRow* model = nullptr;

    explicit operator bool() const {
        return this->display && this->model;
    }
};

/// One group of meshes a look shows of its model: the meshes (index + 1) * 100 to (index + 1) * 100 + 99 are hidden,
/// and the mesh (index + 1) * 100 + mesh is shown.
struct CreatureGeoset {
    uint32_t index;
    uint32_t mesh;
};

namespace CreatureLooks {

/// The most textures a look gives its model.
constexpr uint32_t TEXTURES = CreatureDisplayRow::TEXTURES;
/// The most groups of meshes a look names.
constexpr uint32_t GEOSETS = 32;

/// How many rows of the newer files Find does not give, and why.
struct LeftOut {
    std::string reason;
    uint32_t rows = 0;
    /// The first ids, for the console.
    std::vector<int32_t> examples;
};

/**
 * Finishes the rows of the newer files and makes the lists Find reads. Called once, after the tables are read and
 * before anything asks for a look.
 */
void Load();

/**
 * The look an id means, with its model. For a look the 3.3.5 file has whose model has no row in either file, the first
 * look (First), so its id is not the one asked for. Empty when no file has the id.
 */
CreatureLook Find(int32_t displayId);

/** The look alone: Find(displayId).display. Its model is ModelOf of it. */
const CreatureDisplayRow* FindDisplay(int32_t displayId);

/**
 * The row of a model asked for by its own id, not through a look: the row of the newer file when it has one whose
 * file can be opened, else the row of the 3.3.5 file.
 */
const CreatureModelRow* FindModel(int32_t modelId);

/**
 * A look that is there, for an id that has none or whose model has no row: the look of the lowest id of the 3.3.5
 * file that has its model, else of the newer file. Asked from the rows each time, like any look.
 */
CreatureLook First();

/** The model of a look, by the rule above. Null when neither set has a row with a file for it. */
const CreatureModelRow* ModelOf(const CreatureDisplayRow& display);

/** What a creature made like the character of a player is made of, from the file its look is of. Null for any other. */
const CreatureExtraRow* ExtraOf(const CreatureDisplayRow* display);

/**
 * What such a creature wears, by ITEM_SLOT, as rows of ItemDisplayInfo; 0: nothing. A row of the newer file has it in the
 * newer files. So has a row of the 3.3.5 file that says nothing of it, for a creature drawn with a newer body: its
 * clothes may only be painted on its skin otherwise, without its shoulders and its helmet.
 *
 * @param body    the row its model is made of
 */
std::span<const int32_t, CreatureExtraRow::ITEMS> ItemsOf(const CreatureExtraRow& extra, const CreatureModelRow* body);

/** Whether a row comes from the newer file. */
bool IsNewer(const CreatureDisplayRow& display);
bool IsNewer(const CreatureExtraRow& extra);
bool IsNewer(const CreatureModelRow& model);

/**
 * The row of the 3.3.5 file to ask for what only that file says of a look: its sounds, its blood, its sounds as an
 * NPC, the colours of its particles, its package of effects. The row itself when it is a 3.3.5 row, else the 3.3.5 row
 * of the same id, else, for a look with the newer model of a character, the 3.3.5 look of the character of that race
 * and sex. Null when there is none: the creature then has none of these.
 */
const CreatureDisplayRow* Stock(const CreatureDisplayRow* display);

/**
 * The row of the 3.3.5 file to ask for what only that file says of the model of a look: its sounds, its blood, the
 * texture of its footprints, its foley, its camera shakes. The row itself when it is a 3.3.5 row; else the model of
 * the 3.3.5 look of the same id, the creature the newer look stands for; else the 3.3.5 model of the same id. Null
 * when there is none.
 */
const CreatureModelRow* Stock(const CreatureDisplayRow* display, const CreatureModelRow* model);

/**
 * The path of a texture a look gives its model.
 *
 * @param index    0 to TEXTURES - 1; a look of the 3.3.5 file has three
 * @param path     at least 260 bytes. A look of the 3.3.5 file names a texture inside the folder of its model, without
 *                 its extension; a look of the newer file names a file by number, and the path is its whole name
 * @return         false when the look has no such texture, or when its file has no name that fits
 */
bool TexturePath(const CreatureDisplayRow& display, const CreatureModelRow& model, uint32_t index, char* path, size_t pathSize);

/**
 * The groups of meshes a look shows: the rows of CreatureDisplayInfoGeosetData for a look of the newer file, the
 * eight groups of four bits of its row for a look of the 3.3.5 file. A group at 0 is not listed: the model keeps what
 * it shows of it.
 *
 * @return    how many were written to `out`
 */
uint32_t Geosets(const CreatureDisplayRow& display, std::span<CreatureGeoset> out);

/// What Watch says of a loaded model.
enum class Watched : uint8_t {
    /// It is known whether the model can be drawn here: Find gives the look that goes with it from now on.
    Settled,
    /// Not yet: its programs are on their way, or it was in no frame yet. Ask again later.
    AskAgain,
};

/**
 * Sees whether a loaded model of the newer file can be drawn where it stands, the first time it is asked for the model
 * on the map, and keeps the answer. The way back to the 3.3.5 rows hangs on this alone: without it Find gives the
 * newer row wherever there is one.
 *
 * @param model     the row the model was loaded for; a row of the 3.3.5 file is settled at once
 * @param loaded    the model, in the scene it is drawn in. On the main thread
 */
Watched Watch(const CreatureModelRow& model, const CM2Model& loaded);

/** Whether Watch has seen that a model cannot be drawn on this map, or on none. */
bool IsNotDrawn(const CreatureModelRow& model);

/** Forgets what Watch has seen of the map, but not the damaged files. Called when the player enters a map. */
void ForgetMap();

/** The models of the newer file Watch has seen cannot be drawn on this map, for a check. */
std::span<const uint32_t> LastNotDrawn();

/** What Load left out, for the console and for a check. */
std::span<const LeftOut> LastLeftOut();

/**
 * For a check: nothing of the 3.3.5 files is read for a look of the newer file. Its model is a row of the newer file
 * or none, Stock gives no row for it, and a 3.3.5 row of its id is not looked at. The looks only the 3.3.5 file has
 * stay as they are.
 */
void ReadNewerAlone(bool alone);

} // namespace CreatureLooks
