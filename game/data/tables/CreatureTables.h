#pragma once

#include <cstdint>
#include <string>
#include <vector>

/**
 * The rows of creatures of the newer tables, joined to those the client read from its 3.3.5 files.
 *
 * The client holds a model of creature as a CreatureModelDataRec and a look as a CreatureDisplayInfoRec, found by id
 * in g_creatureModelDataDB and g_creatureDisplayInfoDB. When CreatureModelData.db2 and CreatureDisplayInfo.db2 are in
 * the data, each of their rows is read into these same types, from its own fields:
 *
 *  - an id the 3.3.5 file lacks gets a row of its own, which GetRecord finds like any other;
 *  - an id both files have keeps its row where it is, and each member the newer file has a column for takes the value
 *    of the newer row. The members it has no column for keep the value of the 3.3.5 file: the blood, the footprints,
 *    the camera shakes and the particle colours, whose ids are those of 3.3.5 tables.
 *
 * The sounds are the one such member a newer row can give: its table of sounds keeps the ids of the 3.3.5 one, so a
 * sound the 3.3.5 table has a row for is taken, and any other leaves the member as it is. A look both files have whose
 * newer row names another model, one without these members, gives that model those of its 3.3.5 model.
 *
 * A newer row names its model and its textures by number. The names come from the tables of file names. A model that
 * has no name, whose name is longer than the 259 bytes the client keeps for a path, or that no archive holds, is
 * refused: a row of its own is then not made, and a row both files have keeps the model of the 3.3.5 file. A texture
 * is held as the 3.3.5 file holds it, by its name inside the folder of the model; one that has no name, that no
 * archive holds or that is in another folder is left out the same way. The fourth texture of a newer row has no place
 * in the 3.3.5 row. Each refusal is counted by its reason, and the console says the counts.
 *
 * A look whose newer row names a row of the newer CreatureDisplayInfoExtra is a creature made like the character of a
 * player, from tables the client does not read: it is left as the 3.3.5 file has it, or without a row.
 *
 * Without the newer files nothing is read and every row is the row of the 3.3.5 file.
 *
 * The records are what the code written for the 3.3.5 files reads, and hold only what such a file can say. The rows of
 * the newer files stay whole for the session in g_creatureModelTable and g_creatureDisplayTable: Model and Display
 * give them by id, for a reader of a column the records have no place for.
 */

struct CreatureModelRow;
struct CreatureDisplayRow;

namespace CreatureTables {

/// What one row both files have took from the newer one, in words: "model 114: ModelName a -> b, m_flags 0 -> 4096".
struct Renewed {
    int32_t id;
    std::string changes;
};

/// How many rows were left as they were, and why.
struct Refusal {
    std::string reason;
    uint32_t rows = 0;
    /// The first ids, for the console.
    std::vector<int32_t> examples;
};

struct Joined {
    /// The ids that got a row of their own.
    std::vector<int32_t> addedModels;
    std::vector<int32_t> addedDisplays;
    /// The rows both files have, changed or not.
    std::vector<Renewed> renewedModels;
    std::vector<Renewed> renewedDisplays;
    std::vector<Refusal> refusals;
};

/**
 * Joins the newer rows to g_creatureModelDataDB and g_creatureDisplayInfoDB. Called once, after the 3.3.5 tables and
 * the newer ones are read, and before anything reads a creature row.
 */
void Join();

/**
 * The row a newer file has for a model or a look, as the file has it, with the members only the 3.3.5 file has taken
 * from its row when it has the id too. Null when no newer file has the id. The row stays where it is until the tables
 * are read again.
 */
const CreatureModelRow* Model(int32_t id);
const CreatureDisplayRow* Display(int32_t id);

/** What Join did, for a check. */
const Joined& Last();

} // namespace CreatureTables
