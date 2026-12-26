#include "game/data/tables/ItemLooks.h"
#include <algorithm>
#include <memory>
#include <span>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/formats/names/FileNames.h"
#include "engine/services/WorldFileNames.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/tables/ClientTables.h"
#include "game/data/tables/RowLists.h"

// See ItemLooks.h.

namespace {

using RowLists::RowsBy;

/// The longest path the cache of the textures of characters keeps, without the zero that ends it.
constexpr size_t LONGEST_PATH = 126;
/// The texture an item gives a model, and a cape the body: M2TEX_OBJECT_SKIN.
constexpr uint32_t OBJECT_SKIN = 2;
/// The middle of a model that is laid at a point is lower than this, in yards. Feet, the lowest of the body, are not.
constexpr float GROUND_MODEL_MIDDLE = 0.25f;

RowsBy s_bodyTexturesByDisplay;
RowsBy s_modelTexturesByDisplay;
/// The rows of the files of each model.
RowsBy s_filesByModel;
/// The newer look of each 3.3.5 one its items lead to. Sorted.
RowsBy s_displayByStock;
/// The files that are there and cannot be read.
std::unordered_set<std::string> s_damaged;

struct Wearer {
    uint32_t raceId;
    uint32_t sexId;
    uint32_t classId;
};

struct Key {
    uint32_t displayId;
    uint32_t wearer;

    bool operator==(const Key&) const = default;
};

struct HashKey {
    size_t operator()(const Key& key) const {
        return static_cast<size_t>((static_cast<uint64_t>(key.wearer) << 32 | key.displayId) * 0x9E3779B97F4A7C15ull >> 16);
    }
};

/// The looks that were asked for; null for one that is worn as the 3.3.5 file has it.
std::unordered_map<Key, std::shared_ptr<const ItemLook>, HashKey> s_looks;
uint32_t s_revision = 0;

/// The path of a file, or an empty text when no archive holds it.
std::string PathOf(uint32_t file) {
    std::string path(WorldFileNames::All().Find(file));

    if (path.empty() || path.size() > LONGEST_PATH || s_damaged.contains(path) || !SFile::FileExists(path.c_str())) {
        return {};
    }

    return path;
}

/// Whether the 3.3.5 row of a look shows anything.
bool StockShows(uint32_t displayId) {
    ItemDisplayInfoRec row;

    if (!g_itemDisplayInfoDB.GetRecord(static_cast<int32_t>(displayId), &row)) {
        return false;
    }

    const auto isText = [](const char* text) { return text && *text; };
    return std::ranges::any_of(row.m_modelName, isText) || std::ranges::any_of(row.m_modelTexture, isText) || std::ranges::any_of(row.m_texture, isText) || std::ranges::any_of(row.m_geosetGroup, [](int32_t group) { return group != 0; });
}

/// How well a file made for someone suits a wearer; less than 0: not at all.
template <class Row>
int32_t Suits(const Row& row, const Wearer& wearer, int32_t otherRace) {
    const bool oneSex = row.sexId < 2;

    if ((oneSex && row.sexId != wearer.sexId) || (row.classId && row.classId != wearer.classId)) {
        return -1;
    }

    const int32_t race = row.raceId == wearer.raceId ? 3 : otherRace > 0 && row.raceId == static_cast<uint32_t>(otherRace) ? 2 : row.raceId == 0 ? 1 : 0;
    return race * 4 + (oneSex ? 2 : 0) + (row.classId ? 1 : 0);
}

/// The file of a material a wearer has. 0: it has none.
uint32_t TextureFor(uint32_t material, const Wearer& wearer) {
    const auto files = CharacterLooks::FilesOfMaterial(material);

    if (files.size() == 1) {
        return files[0].second;
    }

    const ItemRaceRow* race = g_itemRaceTable.Find(wearer.raceId);
    const int32_t otherRace = race ? (wearer.sexId ? race->femaleTextureRace : race->maleTextureRace) : 0;
    uint32_t best = 0, any = 0;
    int32_t bestSuits = -1;

    for (const auto& [key, file] : files) {
        const ItemTextureWearerRow* row = g_itemTextureWearerTable.Find(file);
        const int32_t suits = row ? Suits(*row, wearer, otherRace) : -1;

        if (!row && !any) {
            any = file;
        }

        if (suits > bestSuits) {
            best = file;
            bestSuits = suits;
        }
    }

    return best ? best : any;
}

/// The least number ModelFor gives a file made for the race of the wearer or for every race.
constexpr int32_t OF_RACE = 8;

/**
 * The file of a model a wearer has.
 *
 * @param place       of shoulders: which one
 * @param isOfRace    set to whether it is made for the race of the wearer, or for every one
 * @return            null: it has none
 */
const ModelFileRow* ModelFor(uint32_t model, uint32_t place, const Wearer& wearer, bool& isOfRace) {
    const auto files = RowLists::Of(s_filesByModel, model);
    const ItemRaceRow* race = g_itemRaceTable.Find(wearer.raceId);
    const int32_t otherRace = race ? (wearer.sexId ? race->femaleModelRace : race->maleModelRace) : 0;
    const ModelFileRow* best = nullptr;
    int32_t bestSuits = -1;
    isOfRace = true;

    for (const auto& [key, at] : files) {
        const ModelFileRow& file = g_modelFileTable.Rows()[at];
        const ItemModelWearerRow* row = g_itemModelWearerTable.Find(file.file);
        // A file nothing says anything of is for everyone.
        int32_t suits = OF_RACE;

        if (row) {
            suits = Suits(*row, wearer, otherRace);

            // The shoulders of one side stand on the other one when there is nothing better.
            if (suits >= 0 && files.size() > 1 && row->place >= 0) {
                suits = suits * 2 + (static_cast<uint32_t>(row->place) == place ? 1 : 0);
            } else if (suits >= 0) {
                suits *= 2;
            }
        }

        if (suits > bestSuits) {
            best = &file;
            bestSuits = suits;
            isOfRace = suits >= OF_RACE;
        }
    }

    return best;
}

/// The textures of a model of a look, or of the body for a look without models. Clears `whole` when one is missing.
std::vector<CharacterExtraTexture> TexturesOf(const ItemDisplayRow& row, uint32_t model, const Wearer& wearer, bool& whole) {
    std::vector<CharacterExtraTexture> textures;
    const auto add = [&](uint32_t type, uint32_t material) {
        if (!material || std::ranges::any_of(textures, [type](const CharacterExtraTexture& one) { return one.type == type; })) {
            return;
        }

        std::string path = PathOf(TextureFor(material, wearer));

        if (path.empty()) {
            whole = false;
        } else {
            textures.push_back({ type, std::move(path) });
        }
    };

    for (const auto& [key, at] : RowLists::Of(s_modelTexturesByDisplay, row.id)) {
        const ItemModelTextureRow& texture = g_itemModelTextureTable.Rows()[at];

        if (texture.model == model && texture.type) {
            add(texture.type, texture.material);
        }
    }

    add(OBJECT_SKIN, row.materials[model]);
    return textures;
}

/// A look with all it has. Clears `whole` when a file of it is missing.
std::unique_ptr<ItemLook> Join(const ItemDisplayRow& row, const Wearer& wearer, bool& whole) {
    auto look = std::make_unique<ItemLook>();
    look->row = &row;

    for (const auto& [key, at] : RowLists::Of(s_bodyTexturesByDisplay, row.id)) {
        const ItemBodyTextureRow& texture = g_itemBodyTextureTable.Rows()[at];

        if (texture.section < ItemLook::SECTIONS && texture.material) {
            std::string& path = look->sections[texture.section];
            path = PathOf(TextureFor(texture.material, wearer));
            whole &= !path.empty();
        }
    }

    for (uint32_t place = 0; place < ItemDisplayRow::MODELS; place++) {
        if (!row.models[place]) {
            continue;
        }

        const bool isPiece = row.modelTypes[place] == ItemDisplayRow::PIECE;
        bool isOfRace;
        const ModelFileRow* file = ModelFor(row.models[place], place, wearer, isOfRace);

        if (!file || (isPiece && !isOfRace)) {
            // A piece that was not made for a race: it wears the rest of the look.
            whole &= isPiece;
            continue;
        }

        ItemModel model;
        model.place = place;
        model.file = file->file;
        model.path = PathOf(file->file);
        model.isPiece = isPiece;
        model.isOfRace = isOfRace;
        // The helmet of another race is worn when the 3.3.5 file has none either.
        whole &= isOfRace;
        model.standsOnGround = (file->box[2] + file->box[5]) / 2 > GROUND_MODEL_MIDDLE;
        model.textures = TexturesOf(row, place, wearer, whole);

        if (model.path.empty()) {
            whole = false;
        } else {
            look->models.push_back(std::move(model));
        }
    }

    if (!row.models[0] && !row.models[1]) {
        look->textures = TexturesOf(row, 0, wearer, whole);
    }

    return look;
}

/// Follows the items of the 3.3.5 file to the look each has today.
void FollowItems() {
    // Of each item: the appearance with the least modifier, and of those the first one.
    std::vector<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t>> appearances;
    appearances.reserve(g_itemModifiedAppearanceTable.Rows().size());

    for (const ItemModifiedAppearanceRow& row : g_itemModifiedAppearanceTable.Rows()) {
        const ItemAppearanceRow* appearance = g_itemAppearanceTable.Find(row.appearanceId);

        if (appearance && g_itemDisplayTable.Find(appearance->displayId)) {
            appearances.emplace_back(row.itemId, row.modifier, row.order, appearance->displayId);
        }
    }

    std::ranges::sort(appearances);
    // The newer looks of each 3.3.5 one.
    RowsBy found;

    for (int32_t i = 0; i < g_itemDB.GetNumRecords(); i++) {
        const ItemRec* item = g_itemDB.GetRecordByIndex(i);

        if (!item || item->m_displayInfoID <= 0) {
            continue;
        }

        const uint32_t itemId = static_cast<uint32_t>(item->m_id);
        const auto first = std::ranges::lower_bound(appearances, itemId, {}, [](const auto& one) { return std::get<0>(one); });

        if (first != appearances.end() && std::get<0>(*first) == itemId) {
            found.emplace_back(static_cast<uint32_t>(item->m_displayInfoID), std::get<3>(*first));
        }
    }

    std::ranges::sort(found);
    found.erase(std::ranges::unique(found).begin(), found.end());
    s_displayByStock.clear();

    for (size_t first = 0; first < found.size();) {
        const uint32_t stock = found[first].first;
        size_t end = first;
        bool hasItself = false;

        for (; end < found.size() && found[end].first == stock; end++) {
            hasItself |= found[end].second == stock;
        }

        // Items that were alike and no longer are: nothing says which one is meant, unless one of them kept the number.
        s_displayByStock.emplace_back(stock, end - first == 1 ? found[first].second : hasItself ? stock : 0);
        first = end;
    }
}

} // namespace

void ItemLooks::Load() {
    s_looks.clear();
    s_revision++;
    s_damaged.clear();
    RowLists::List(g_itemBodyTextureTable, s_bodyTexturesByDisplay, [](const ItemBodyTextureRow& row) { return row.displayId; });
    RowLists::List(g_itemModelTextureTable, s_modelTexturesByDisplay, [](const ItemModelTextureRow& row) { return row.displayId; });
    RowLists::List(g_modelFileTable, s_filesByModel, [](const ModelFileRow& row) { return row.model; });
    s_displayByStock.clear();

    if (g_itemDisplayTable.Rows().empty()) {
        return;
    }

    FollowItems();
    ConsoleWriteA("Items: %u looks are read from the newer file, and %u looks of the 3.3.5 file lead to one of them", DEFAULT_COLOR, static_cast<uint32_t>(g_itemDisplayTable.Rows().size()), static_cast<uint32_t>(std::ranges::count_if(s_displayByStock, [](const auto& one) { return one.second != 0; })));
}

namespace {

/// The look of an item on a wearer. Null: nothing newer is known of the item.
const std::shared_ptr<const ItemLook>* Find(uint32_t displayId, const Wearer& wearer) {
    if (!displayId || g_itemDisplayTable.Rows().empty()) {
        return nullptr;
    }

    const Key key = { displayId, (wearer.raceId & 0xFFFF) << 16 | (wearer.sexId & 0xFF) << 8 | (wearer.classId & 0xFF) };

    if (const auto known = s_looks.find(key); known != s_looks.end()) {
        return &known->second;
    }

    const auto now = RowLists::Of(s_displayByStock, displayId);
    const uint32_t newerId = now.empty() ? displayId : now[0].second;
    const ItemDisplayRow* row = newerId ? g_itemDisplayTable.Find(newerId) : nullptr;

    // Not kept: the ids a server may send have no end.
    if (!row) {
        return nullptr;
    }

    bool whole = true;
    std::shared_ptr<const ItemLook> look = Join(*row, wearer, whole);
    const bool shows = !look->models.empty() || !look->textures.empty() || std::ranges::any_of(look->sections, [](const std::string& path) { return !path.empty(); }) || std::ranges::any_of(row->groups, [](int32_t group) { return group != 0; });

    // Of a look with a hole, the 3.3.5 one is worn when there is one.
    if (!(whole && shows) && StockShows(displayId)) {
        look = nullptr;
    }

    return &s_looks.emplace(key, std::move(look)).first->second;
}

} // namespace

const ItemLook* ItemLooks::Of(uint32_t displayId, uint32_t raceId, uint32_t sexId, uint32_t classId) {
    const std::shared_ptr<const ItemLook>* look = Find(displayId, { raceId, sexId, classId });
    return look ? look->get() : nullptr;
}

std::shared_ptr<const ItemLook> ItemLooks::Share(uint32_t displayId, uint32_t raceId, uint32_t sexId, uint32_t classId) {
    const std::shared_ptr<const ItemLook>* look = Find(displayId, { raceId, sexId, classId });
    return look ? *look : nullptr;
}

bool ItemLooks::GiveUp(const std::string& path) {
    if (!s_damaged.insert(path).second) {
        return false;
    }

    ConsoleWriteA("Items: %s cannot be read: what has it is worn as the 3.3.5 file has it", WARNING_COLOR, path.c_str());
    s_looks.clear();
    s_revision++;
    return true;
}

uint32_t ItemLooks::Revision() {
    return s_revision;
}
