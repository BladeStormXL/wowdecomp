#include "game/data/db2/CreatureLooks.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <string_view>
#include <unordered_map>
#include <utility>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/formats/names/FileNames.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/services/WorldFileNames.h"
#include "game/data/db2/CharacterLooks.h"
#include "game/data/db2/ClientTables.h"
#include "game/data/db2/ItemLooks.h"

// See CreatureLooks.h.

namespace {

using Formats::SourceKind;

/// The longest path the client keeps for a model or a texture, without the zero that ends it.
constexpr size_t LONGEST_PATH = 259;
/// The folder the client looks for the picture of a portrait in.
constexpr std::string_view PORTRAITS = "interface\\icons";

// The paths worked out for the rows of the newer files: a list that does not move what it holds when it grows.
std::deque<std::string> s_texts;
std::vector<CreatureLooks::LeftOut> s_leftOut;
// The rows of CreatureDisplayInfoGeosetData by the look they belong to: the look, then the place of the row.
std::vector<std::pair<uint32_t, uint32_t>> s_geosets;
// The id of the look that stands for a look without a model: the lowest id of the 3.3.5 file that has a look, else
// of the newer file. -1: none.
int32_t s_firstId = -1;
// What the creatures wear whose own row does not say it, by the number of that row.
std::unordered_map<uint32_t, std::array<int32_t, CreatureExtraRow::ITEMS>> s_itemsByExtra;
bool s_newerAlone = false;

// The way back to the 3.3.5 rows: what Watch has seen of each model of the newer file on this map, by the place of
// its row in the table.
enum class Drawn : uint8_t { NotAsked, Yes, No };
std::vector<Drawn> s_drawn;
std::vector<uint32_t> s_notDrawn;
// The places of the rows whose file is damaged. A few at most.
std::vector<size_t> s_damaged;

bool IsDamaged(size_t place) {
    return std::find(s_damaged.begin(), s_damaged.end(), place) != s_damaged.end();
}

/// The place of a row of models in the table, or its size for a row that is not one of the table's.
size_t PlaceOf(const CreatureModelRow& model) {
    const std::span<const CreatureModelRow> rows = g_creatureModelTable.Rows();
    const CreatureModelRow* const first = rows.data();
    const CreatureModelRow* const at = &model;

    if (!std::less<const CreatureModelRow*>()(at, first) && std::less<const CreatureModelRow*>()(at, first + rows.size())) {
        return static_cast<size_t>(at - first);
    }

    return rows.size();
}

const CreatureDisplayRow* NewerDisplay(uint32_t id);
const CreatureDisplayRow* StockDisplay(uint32_t id);

/// The look an id means in the rows themselves, without the look that stands for one that has no model.
CreatureLook FindOwn(uint32_t id) {
    CreatureLook ofNewer, ofStock;

    if (const CreatureDisplayRow* newer = NewerDisplay(id)) {
        ofNewer = { newer, CreatureLooks::ModelOf(*newer) };
    }

    if (const CreatureDisplayRow* stock = StockDisplay(id)) {
        ofStock = { stock, CreatureLooks::ModelOf(*stock) };
    }

    // The way back: a newer model that is not drawn on this map leaves the id to the 3.3.5 row, where that row has a
    // model of its own to show.
    if (ofNewer && ofStock && CreatureLooks::IsNotDrawn(*ofNewer.model) && !CreatureLooks::IsNotDrawn(*ofStock.model)) {
        return ofStock;
    }

    return ofNewer ? ofNewer : ofStock ? ofStock : CreatureLook();
}

const char* Keep(std::string_view text) {
    s_texts.emplace_back(text);
    return s_texts.back().c_str();
}

void LeaveOut(const char* reason, uint32_t id) {
    auto found = std::find_if(s_leftOut.begin(), s_leftOut.end(), [&](const CreatureLooks::LeftOut& leftOut) { return leftOut.reason == reason; });

    if (found == s_leftOut.end()) {
        s_leftOut.push_back({ reason, 0, {} });
        found = s_leftOut.end() - 1;
    }

    found->rows++;

    if (found->examples.size() < 8) {
        found->examples.push_back(static_cast<int32_t>(id));
    }
}

bool SameText(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

/// The folder of a path, without the last separator; empty for a bare name.
std::string_view Folder(std::string_view path) {
    const size_t cut = path.find_last_of("\\/");
    return cut == std::string_view::npos ? std::string_view() : path.substr(0, cut);
}

/// The name of a file without its folder and without its extension.
std::string_view BaseName(std::string_view path) {
    const size_t cut = path.find_last_of("\\/");
    std::string_view name = cut == std::string_view::npos ? path : path.substr(cut + 1);
    const size_t dot = name.rfind('.');
    return dot == std::string_view::npos ? name : name.substr(0, dot);
}

/// The row of the newer file for a model, when its file can be opened.
const CreatureModelRow* NewerModel(uint32_t id) {
    const CreatureModelRow* row = g_creatureModelTable.FindOf(SourceKind::Modern, id);
    return row && *row->modelName ? row : nullptr;
}

const CreatureModelRow* StockModel(uint32_t id) {
    return g_creatureModelTable.FindOf(SourceKind::Stock, id);
}

const CreatureDisplayRow* StockDisplay(uint32_t id) {
    return g_creatureDisplayTable.FindOf(SourceKind::Stock, id);
}

/// The row of the newer file for a look, when the client can make a creature of it.
const CreatureDisplayRow* NewerDisplay(uint32_t id) {
    const CreatureDisplayRow* row = g_creatureDisplayTable.FindOf(SourceKind::Modern, id);

    if (!row) {
        return CharacterLooks::DisplayOfRace(id);
    }

    if (row->extendedDisplayInfoId) {
        return CreatureLooks::ExtraOf(row) ? row : nullptr;
    }

    // A look the 3.3.5 file dresses like a character: its newer row has nothing to dress it with.
    const CreatureDisplayRow* stock = s_newerAlone ? nullptr : StockDisplay(id);
    return stock && stock->extendedDisplayInfoId ? nullptr : row;
}

/// The paths of the models of the newer file, each asked once: a model without one is a model nothing can show.
void FinishModels(const Formats::FileNames& names) {
    for (CreatureModelRow& row : g_creatureModelTable.Finish()) {
        if (g_creatureModelTable.KindOf(row) != SourceKind::Modern) {
            continue;
        }

        const std::string_view name = names.Find(row.file);
        row.modelName = "";

        if (name.empty()) {
            LeaveOut("models of the newer file, of a file with no name in the tables of file names", row.id);
        } else if (name.size() > LONGEST_PATH) {
            LeaveOut("models of the newer file, of a file whose path is longer than 259 bytes", row.id);
        } else {
            const char* path = Keep(name);

            if (SFile::FileExists(path)) {
                row.modelName = path;
            } else {
                LeaveOut("models of the newer file, of a file that no archive holds", row.id);
            }
        }
    }
}

void FinishDisplays(const Formats::FileNames& names) {
    for (CreatureDisplayRow& row : g_creatureDisplayTable.Finish()) {
        if (g_creatureDisplayTable.KindOf(row) != SourceKind::Modern) {
            continue;
        }

        row.portraitTextureName = "";

        if (row.portraitTextureFile) {
            const std::string_view portrait = names.Find(row.portraitTextureFile);

            if (portrait.empty()) {
                LeaveOut("portraits of looks of the newer file, of a file with no name in the tables of file names", row.id);
            } else if (!SameText(Folder(portrait), PORTRAITS)) {
                LeaveOut("portraits of looks of the newer file, outside Interface\\Icons", row.id);
            } else {
                row.portraitTextureName = Keep(BaseName(portrait));
            }
        }

        if (row.extendedDisplayInfoId) {
            if (!CreatureLooks::ExtraOf(&row)) {
                LeaveOut("looks of the newer file made like the character of a player, whose own row or whose race the newer files do not have", row.id);
            }
        } else if (const CreatureDisplayRow* stock = g_creatureDisplayTable.FindOf(SourceKind::Stock, row.id); stock && stock->extendedDisplayInfoId) {
            LeaveOut("looks of the newer file that the 3.3.5 file dresses like the character of a player: the 3.3.5 row is the look", row.id);
        } else if (!CreatureLooks::ModelOf(row)) {
            LeaveOut("looks of the newer file whose model has no row with a file that can be opened", row.id);
        }
    }
}

bool HasItems(const CreatureExtraRow& extra) {
    return std::ranges::any_of(extra.items, [](int32_t item) { return item != 0; });
}

/// Keeps what is worn by the creatures whose own row does not say it. The table has the creatures of the whole newer
/// game, and goes after that.
void ListItems() {
    s_itemsByExtra.clear();

    for (const CreatureItemRow& item : g_creatureItemTable.Rows()) {
        const CreatureExtraRow* extra = item.slot < CreatureExtraRow::ITEMS ? g_creatureExtraTable.Find(item.extraId) : nullptr;

        if (extra && !HasItems(*extra)) {
            s_itemsByExtra[item.extraId][item.slot] = item.itemDisplayId;
        }
    }

    if (!s_itemsByExtra.empty()) {
        ConsoleWriteA("Creatures: the clothes of %u made like characters are read from the newer file", DEFAULT_COLOR, static_cast<uint32_t>(s_itemsByExtra.size()));
    }

    g_creatureItemTable = {};
}

void ListGeosets() {
    const std::span<const CreatureDisplayGeosetRow> rows = g_creatureDisplayGeosetTable.Rows();
    s_geosets.clear();
    s_geosets.reserve(rows.size());

    for (size_t row = 0; row < rows.size(); row++) {
        s_geosets.emplace_back(rows[row].displayId, static_cast<uint32_t>(row));
    }

    std::sort(s_geosets.begin(), s_geosets.end());
}

} // namespace

void CreatureLooks::Load() {
    CharacterLooks::Load();
    ItemLooks::Load();
    s_texts.clear();
    s_leftOut.clear();
    s_firstId = -1;
    s_damaged.clear();
    ForgetMap();
    ListGeosets();
    ListItems();

    uint32_t newerModels = 0, newerDisplays = 0;

    for (const CreatureModelRow& row : g_creatureModelTable.Rows()) {
        newerModels += g_creatureModelTable.KindOf(row) == SourceKind::Modern ? 1 : 0;
    }

    for (const CreatureDisplayRow& row : g_creatureDisplayTable.Rows()) {
        newerDisplays += g_creatureDisplayTable.KindOf(row) == SourceKind::Modern ? 1 : 0;
    }

    if (newerModels || newerDisplays) {
        const Formats::FileNames& names = WorldFileNames::All();
        FinishModels(names);
        CharacterLooks::FinishModels();
        FinishDisplays(names);
        ConsoleWriteA("Creatures: %u models and %u looks are read from the newer files", DEFAULT_COLOR, newerModels, newerDisplays);
    }

    // A look of the 3.3.5 file whose model has no row in either file: Find gives the first look in its place.
    for (const std::span<const CreatureDisplayRow> rows : { g_creatureDisplayTable.Rows(), g_creatureDisplayTable.Shadowed() }) {
        for (const CreatureDisplayRow& row : rows) {
            if (g_creatureDisplayTable.KindOf(row) == SourceKind::Stock && !ModelOf(row)) {
                LeaveOut("looks of the 3.3.5 file whose model has no row: they look like the first look of the table", row.id);
            }
        }
    }

    for (const LeftOut& leftOut : s_leftOut) {
        std::string ids;

        for (const int32_t id : leftOut.examples) {
            ids += (ids.empty() ? "" : ", ") + std::to_string(id);
        }

        ConsoleWriteA("Creatures: %u %s (%s%s)", WARNING_COLOR, leftOut.rows, leftOut.reason.c_str(), ids.c_str(), leftOut.rows > leftOut.examples.size() ? ", ..." : "");
    }

    // The look that stands for one without a model: only its id is kept, and First asks the rows each time.
    for (const SourceKind kind : { SourceKind::Stock, SourceKind::Modern }) {
        for (const std::span<const CreatureDisplayRow> rows : { g_creatureDisplayTable.Rows(), g_creatureDisplayTable.Shadowed() }) {
            for (const CreatureDisplayRow& row : rows) {
                if (g_creatureDisplayTable.KindOf(row) == kind && (s_firstId < 0 || row.id < static_cast<uint32_t>(s_firstId)) && row.id <= 0x7FFFFFFF && FindOwn(row.id)) {
                    s_firstId = static_cast<int32_t>(row.id);
                }
            }
        }

        if (s_firstId >= 0) {
            break;
        }
    }
}

const CreatureModelRow* CreatureLooks::ModelOf(const CreatureDisplayRow& display) {
    if (IsNewer(display)) {
        // A row of the newer file whose file cannot be opened is not a model of the 3.3.5 file either.
        return g_creatureModelTable.FindOf(SourceKind::Modern, display.modelId) || s_newerAlone ? NewerModel(display.modelId) : StockModel(display.modelId);
    }

    const CreatureModelRow* stock = StockModel(display.modelId);
    return stock ? stock : NewerModel(display.modelId);
}

CreatureLook CreatureLooks::Find(int32_t displayId) {
    if (displayId < 0) {
        return {};
    }

    const uint32_t id = static_cast<uint32_t>(displayId);

    if (const CreatureLook look = FindOwn(id)) {
        return look;
    }

    // A look the 3.3.5 file has, whose model has no row in either file, looks like the first look: who reads a look
    // goes on to its model and counts on finding it. An id no file has stays without a look.
    return StockDisplay(id) ? First() : CreatureLook();
}

CreatureLooks::Watched CreatureLooks::Watch(const CreatureModelRow& model, const CM2Model& loaded) {
    const std::span<const CreatureModelRow> rows = g_creatureModelTable.Rows();
    const size_t at = PlaceOf(model);

    if (at >= rows.size() || !IsNewer(model) || IsDamaged(at)) {
        return Watched::Settled;
    }

    if (loaded.m_shared && loaded.m_shared->GetLoadState() == ModelLoadState::Refused) {
        s_damaged.push_back(at);
        s_notDrawn.push_back(model.id);
        ConsoleWriteA("Creatures: the file of %s is damaged; the looks that have a row in the 3.3.5 file take it", WARNING_COLOR, model.modelName);
        return Watched::Settled;
    }

    if (s_drawn.size() != rows.size()) {
        s_drawn.assign(rows.size(), Drawn::NotAsked);
    }

    if (s_drawn[at] != Drawn::NotAsked) {
        return Watched::Settled;
    }

    // A model no frame has shown yet may be asked before the world it stands in was drawn once.
    if (!loaded.m_scene || !(loaded.m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) || loaded.m_frameStamp == 0xFFFFFFFF) {
        return Watched::AskAgain;
    }

    const ModelFilePrograms::Drawable drawable = ModelFilePrograms::FindDrawable(*loaded.m_scene, loaded);

    if (drawable.answer == ModelFilePrograms::Drawable::Answer::NotKnownYet) {
        return Watched::AskAgain;
    }

    if (drawable.answer == ModelFilePrograms::Drawable::Answer::No) {
        s_drawn[at] = Drawn::No;
        s_notDrawn.push_back(model.id);
        ConsoleWriteA("Creatures: none of the %u batches of %s can be drawn on this map; the looks that have a row in the 3.3.5 file take it", WARNING_COLOR, drawable.batches, model.modelName);
    } else {
        s_drawn[at] = Drawn::Yes;
    }

    return Watched::Settled;
}

bool CreatureLooks::IsNotDrawn(const CreatureModelRow& model) {
    const size_t at = PlaceOf(model);
    return (at < s_drawn.size() && s_drawn[at] == Drawn::No) || IsDamaged(at);
}

void CreatureLooks::ForgetMap() {
    s_drawn.clear();
    s_notDrawn.clear();
}

std::span<const uint32_t> CreatureLooks::LastNotDrawn() {
    return s_notDrawn;
}

const CreatureDisplayRow* CreatureLooks::FindDisplay(int32_t displayId) {
    return Find(displayId).display;
}

const CreatureModelRow* CreatureLooks::FindModel(int32_t modelId) {
    if (modelId < 0) {
        return nullptr;
    }

    const CreatureModelRow* newer = NewerModel(static_cast<uint32_t>(modelId));
    return newer ? newer : StockModel(static_cast<uint32_t>(modelId));
}

CreatureLook CreatureLooks::First() {
    return s_firstId < 0 ? CreatureLook() : FindOwn(static_cast<uint32_t>(s_firstId));
}

bool CreatureLooks::IsNewer(const CreatureDisplayRow& display) {
    return g_creatureDisplayTable.KindOf(display) == SourceKind::Modern;
}

bool CreatureLooks::IsNewer(const CreatureModelRow& model) {
    return g_creatureModelTable.KindOf(model) == SourceKind::Modern;
}

const CreatureDisplayRow* CreatureLooks::Stock(const CreatureDisplayRow* display) {
    if (!display || !IsNewer(*display)) {
        return display;
    }

    if (s_newerAlone) {
        return nullptr;
    }

    if (const CreatureDisplayRow* stock = StockDisplay(display->id)) {
        return stock;
    }

    // A character of a newer model: the look the 3.3.5 file of races gives its race.
    const CharacterModelRow* character = CharacterLooks::OfBody(ModelOf(*display));
    const uint32_t ofRace = character ? CharacterLooks::StockDisplayOf(*character) : 0;
    return ofRace ? StockDisplay(ofRace) : nullptr;
}

const CreatureExtraRow* CreatureLooks::ExtraOf(const CreatureDisplayRow* display) {
    if (!display || display->extendedDisplayInfoId <= 0) {
        return nullptr;
    }

    const uint32_t id = static_cast<uint32_t>(display->extendedDisplayInfoId);

    if (!IsNewer(*display)) {
        return g_creatureExtraTable.FindOf(SourceKind::Stock, id);
    }

    const CreatureExtraRow* extra = g_creatureExtraTable.FindOf(SourceKind::Modern, id);
    return extra && CharacterLooks::Find(extra->raceId, extra->sexId) ? extra : nullptr;
}

std::span<const int32_t, CreatureExtraRow::ITEMS> CreatureLooks::ItemsOf(const CreatureExtraRow& extra, const CreatureModelRow* body) {
    if (IsNewer(extra) || (CharacterLooks::OfBody(body) && !HasItems(extra))) {
        if (const auto listed = s_itemsByExtra.find(extra.id); listed != s_itemsByExtra.end()) {
            return listed->second;
        }
    }

    return extra.items;
}

bool CreatureLooks::IsNewer(const CreatureExtraRow& extra) {
    return g_creatureExtraTable.KindOf(extra) == SourceKind::Modern;
}

const CreatureModelRow* CreatureLooks::Stock(const CreatureDisplayRow* display, const CreatureModelRow* model) {
    if (model && !IsNewer(*model)) {
        return model;
    }

    if (s_newerAlone) {
        return nullptr;
    }

    if (const CreatureDisplayRow* stock = Stock(display)) {
        if (const CreatureModelRow* ofLook = StockModel(stock->modelId)) {
            return ofLook;
        }
    }

    return model ? StockModel(model->id) : nullptr;
}

bool CreatureLooks::TexturePath(const CreatureDisplayRow& display, const CreatureModelRow& model, uint32_t index, char* path, size_t pathSize) {
    if (IsNewer(display)) {
        const std::string_view name = index < CreatureDisplayRow::TEXTURES && display.textureFile[index] ? WorldFileNames::All().Find(display.textureFile[index]) : std::string_view();

        if (name.empty() || name.size() > LONGEST_PATH || name.size() >= pathSize) {
            return false;
        }

        memcpy(path, name.data(), name.size());
        path[name.size()] = '\0';
        return true;
    }

    const char* texture = index < CreatureDisplayRow::STOCK_TEXTURES ? display.textureVariation[index] : "";
    const std::string_view folder = Folder(model.modelName);

    if (!*texture || folder.size() + 1 + strlen(texture) > LONGEST_PATH || folder.size() + 1 + strlen(texture) >= pathSize) {
        return false;
    }

    // Inside the folder of the model, as the 3.3.5 client writes it: the name of the model up to its last backslash.
    const char* cut = strrchr(model.modelName, '\\');
    const size_t kept = cut ? static_cast<size_t>(cut + 1 - model.modelName) : 0;
    memcpy(path, model.modelName, kept);
    strcpy(path + kept, texture);
    return true;
}

uint32_t CreatureLooks::Geosets(const CreatureDisplayRow& display, std::span<CreatureGeoset> out) {
    uint32_t count = 0;

    if (IsNewer(display)) {
        const std::span<const CreatureDisplayGeosetRow> rows = g_creatureDisplayGeosetTable.Rows();

        for (auto at = std::lower_bound(s_geosets.begin(), s_geosets.end(), std::pair<uint32_t, uint32_t>(display.id, 0)); at != s_geosets.end() && at->first == display.id && count < out.size(); ++at) {
            const CreatureDisplayGeosetRow& row = rows[at->second];

            if (row.value) {
                out[count++] = { row.index, row.value };
            }
        }

        return count;
    }

    for (uint32_t index = 0; index < 8 && count < out.size(); index++) {
        const uint32_t mesh = (static_cast<uint32_t>(display.creatureGeosetData) >> (4 * index)) & 0xF;

        if (mesh) {
            out[count++] = { index, mesh };
        }
    }

    return count;
}

std::span<const CreatureLooks::LeftOut> CreatureLooks::LastLeftOut() {
    return s_leftOut;
}

void CreatureLooks::ReadNewerAlone(bool alone) {
    s_newerAlone = alone;
}
