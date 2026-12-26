#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "game/data/tables/ItemRows.h"

/**
 * What an item looks like on a newer body, from the tables of the newer files (ItemRows.h).
 *
 * The server names a look by its row of the 3.3.5 file. The newer files follow the items: the 3.3.5 look is followed
 * through the items that have it to the look these have today. When they have several, or when no item has any, the row
 * of the same number is taken, if there is one. A look only the 3.3.5 file has stays a 3.3.5 look, whole.
 *
 * So does one that a file is missing for: an item is worn as one file or the other says it, never half of each.
 *
 * Without the newer tables nothing has a newer look. Main thread only.
 */

/// A texture of a model of an item.
struct ItemTexture {
    /// The kind of texture of the model.
    uint32_t type = 0;
    /// Its path.
    std::string file;

    bool operator==(const ItemTexture&) const = default;
};

/// A model of an item, as one wearer has it.
struct ItemModel {
    /// Which one of the look: of shoulders, 0 the left one and 1 the right one.
    uint32_t place = 0;
    /// Its number, and its path.
    uint32_t file = 0;
    std::string path;
    /// The row says that it moves with the bones of the body.
    bool isPiece = false;
    /// It is as high as a part of the body, seen from the feet. A model that is laid at a point is near its own middle.
    bool standsOnGround = false;
    /// False for a file made for another race, taken because the wearer has none.
    bool isOfRace = true;
    std::vector<ItemTexture> textures;
};

/// The look of an item on one wearer.
struct ItemLook {
    static constexpr uint32_t SECTIONS = 8;

    const ItemDisplayRow* row = nullptr;
    /// The paths of what it paints on each part of the body, empty for nothing.
    std::string sections[SECTIONS];
    std::vector<ItemModel> models;
    /// Of a look without a model: what it gives the body itself. The cloth of a cape.
    std::vector<ItemTexture> textures;
};

namespace ItemLooks {

/** Joins the rows. Called once, after the tables and the 3.3.5 rows of items are read. */
void Load();

/**
 * The newer look of an item.
 *
 * @param displayId    of the 3.3.5 file, or one the newer file alone has
 * @param classId      0: not known
 * @return             null: it has none, and its 3.3.5 look is worn. Not to be kept: GiveUp frees it
 */
const ItemLook* Of(uint32_t displayId, uint32_t raceId, uint32_t sexId, uint32_t classId);

/** A file that is there cannot be read: the looks that have it are taken as if it were missing. False: known already. */
bool GiveUp(const std::string& path);

/** Whether GiveUp was told of a file. */
bool IsGivenUp(const char* path);

} // namespace ItemLooks
