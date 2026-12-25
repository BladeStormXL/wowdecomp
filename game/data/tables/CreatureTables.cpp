#include "game/data/tables/CreatureTables.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string_view>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/formats/names/FileNames.h"
#include "engine/services/WorldFileNames.h"
#include "game/data/db/DBClient.h"
#include "game/data/tables/ClientTables.h"

// See CreatureTables.h.

namespace {

/// The longest path the client keeps for a model or a texture, without the zero that ends it.
constexpr size_t LONGEST_PATH = 259;
/// The folder the client looks for the picture of a portrait in.
constexpr std::string_view PORTRAITS = "interface\\icons";

CreatureTables::Joined s_joined;
// The rows of their own and the texts of all the rows: neither kind of list moves what it holds when it grows.
std::deque<CreatureModelDataRec> s_models;
std::deque<CreatureDisplayInfoRec> s_displays;
std::deque<std::string> s_texts;

const char* Keep(std::string_view text) {
    s_texts.emplace_back(text);
    return s_texts.back().c_str();
}

void Refuse(const char* reason, int32_t id) {
    auto found = std::find_if(s_joined.refusals.begin(), s_joined.refusals.end(), [&](const CreatureTables::Refusal& refusal) { return refusal.reason == reason; });

    if (found == s_joined.refusals.end()) {
        s_joined.refusals.push_back({ reason, 0, {} });
        found = s_joined.refusals.end() - 1;
    }

    found->rows++;

    if (found->examples.size() < 8) {
        found->examples.push_back(id);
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

/// A model path as the 3.3.5 files and the newer ones both write it: lower case, without its extension.
std::string ModelKey(std::string_view path) {
    const std::string_view folder = Folder(path);
    std::string key(folder);
    key += '\\';
    key += BaseName(path);
    std::transform(key.begin(), key.end(), key.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    return key;
}

/// The name of a file a newer row names by number, when it has one that fits and an archive holds the file.
bool NameOf(const Formats::FileNames& names, uint32_t file, const char* what, int32_t id, std::string& name) {
    const std::string_view found = names.Find(file);
    char reason[96];

    if (found.empty()) {
        snprintf(reason, sizeof(reason), "%s with no name in the tables of file names", what);
    } else if (found.size() > LONGEST_PATH) {
        snprintf(reason, sizeof(reason), "%s whose path is longer than %u bytes", what, static_cast<unsigned>(LONGEST_PATH));
    } else {
        name.assign(found);

        if (SFile::FileExists(name.c_str())) {
            return true;
        }

        snprintf(reason, sizeof(reason), "%s that no archive holds", what);
    }

    Refuse(reason, id);
    return false;
}

std::string Number(float value) {
    char text[32];
    snprintf(text, sizeof(text), "%.9g", value);
    return text;
}

/// Gives a member the value of the row of the table, and notes the change. A member the newer file has no column for
/// holds in that row the value of the 3.3.5 file, which is the value the member has.
template <class Value>
void Take(Value& member, Value value, const char* name, std::string& changes) {
    if (member != value) {
        changes += std::string(changes.empty() ? "" : ", ") + name + " " + (std::is_floating_point_v<Value> ? Number(static_cast<float>(member)) : std::to_string(static_cast<int64_t>(member))) + " -> "
            + (std::is_floating_point_v<Value> ? Number(static_cast<float>(value)) : std::to_string(static_cast<int64_t>(value)));
        member = value;
    }
}

void TakeText(const char*& member, std::string_view value, const char* name, std::string& changes) {
    if (!SameText(member, value)) {
        changes += std::string(changes.empty() ? "" : ", ") + name + " '" + member + "' -> '" + std::string(value) + "'";
        member = Keep(value);
    }
}

/// The sounds a newer row names, when the 3.3.5 table of sounds has the row. A newer row that names none, or one the
/// client cannot find, leaves the member as it is.
void TakeSound(int32_t& member, uint32_t sound, const char* unknown, int32_t id, std::string& changes) {
    if (!sound) {
        return;
    }

    if (g_creatureSoundDataDB.GetRecord(static_cast<int32_t>(sound))) {
        Take(member, static_cast<int32_t>(sound), "m_soundID", changes);
    } else {
        Refuse(unknown, id);
    }
}

/// A 3.3.5 row with nothing in it: the members no column of the newer file fills stay so.
template <class Rec>
Rec Blank() {
    Rec rec;
    memset(static_cast<void*>(&rec), 0, sizeof(rec));
    return rec;
}

void FillModel(const CreatureModelRow& row, const char* modelName, CreatureModelDataRec& rec, std::string& changes) {
    if (!SameText(ModelKey(rec.m_ModelName), ModelKey(modelName))) {
        TakeText(rec.m_ModelName, modelName, "m_ModelName", changes);
    }

    Take(rec.m_flags, static_cast<CreatureModelDataRec::MODEL_FLAGS>(row.flags), "m_flags", changes);
    Take(rec.m_sizeClass, row.sizeClass, "m_sizeClass", changes);
    Take(rec.m_modelScale, row.modelScale, "m_modelScale", changes);
    Take(rec.m_footprintTextureLength, row.footprintTextureLength, "m_footprintTextureLength", changes);
    Take(rec.m_footprintTextureWidth, row.footprintTextureWidth, "m_footprintTextureWidth", changes);
    Take(rec.m_footprintParticleScale, row.footprintParticleScale, "m_footprintParticleScale", changes);
    Take(rec.m_collisionWidth, row.collisionWidth, "m_collisionWidth", changes);
    Take(rec.m_collisionHeight, row.collisionHeight, "m_collisionHeight", changes);
    Take(rec.m_mountHeight, row.mountHeight, "m_mountHeight", changes);
    Take(rec.m_geoBoxMinX, row.geoBox[0], "m_geoBoxMinX", changes);
    Take(rec.m_geoBoxMinY, row.geoBox[1], "m_geoBoxMinY", changes);
    Take(rec.m_geoBoxMinZ, row.geoBox[2], "m_geoBoxMinZ", changes);
    Take(rec.m_geoBoxMaxX, row.geoBox[3], "m_geoBoxMaxX", changes);
    Take(rec.m_geoBoxMaxY, row.geoBox[4], "m_geoBoxMaxY", changes);
    Take(rec.m_geoBoxMaxZ, row.geoBox[5], "m_geoBoxMaxZ", changes);
    Take(rec.m_worldEffectScale, row.worldEffectScale, "m_worldEffectScale", changes);
    Take(rec.m_attachedEffectScale, row.attachedEffectScale, "m_attachedEffectScale", changes);
    Take(rec.m_missileCollisionRadius, row.missileCollisionRadius, "m_missileCollisionRadius", changes);
    Take(rec.m_missileCollisionPush, row.missileCollisionPush, "m_missileCollisionPush", changes);
    Take(rec.m_missileCollisionRaise, row.missileCollisionRaise, "m_missileCollisionRaise", changes);
    TakeSound(rec.m_soundID, row.newerSoundId, "models whose newer sounds have no row in the 3.3.5 table of sounds: those of the 3.3.5 row stay", rec.m_ID, changes);
}

void JoinModels(const Formats::FileNames& names) {
    std::vector<CreatureModelDataRec*> added;

    for (const CreatureModelRow& row : g_creatureModelTable.Rows()) {
        if (g_creatureModelTable.KindOf(row) != Formats::SourceKind::Modern) {
            continue; // the row of the 3.3.5 file, which the client holds already
        }

        const int32_t id = static_cast<int32_t>(row.id);
        CreatureModelDataRec* held = g_creatureModelDataDB.GetRecord(id);
        std::string name;
        const bool named = NameOf(names, row.file, held ? "models both files have, whose newer row names a file" : "models only the newer file has, of a file", id, name);

        if (held) {
            // Without a file of its own the newer row is a row about another model: the 3.3.5 row stays whole.
            if (named) {
                CreatureTables::Renewed renewed = { id, {} };
                FillModel(row, name.c_str(), *held, renewed.changes);
                s_joined.renewedModels.push_back(std::move(renewed));
            }
        } else if (named) {
            s_models.push_back(Blank<CreatureModelDataRec>());
            CreatureModelDataRec& rec = s_models.back();
            std::string changes;
            rec.m_ID = id;
            rec.m_ModelName = "";
            FillModel(row, name.c_str(), rec, changes);
            added.push_back(&rec);
            s_joined.addedModels.push_back(id);
        }
    }

    g_creatureModelDataDB.AddRecords(added.data(), static_cast<int32_t>(added.size()));
}

/// The groups of meshes of the looks, as the 3.3.5 row packs them: four bits for each of the first eight groups.
struct Geosets {
    struct Packed {
        uint32_t displayId;
        uint32_t packed;
        bool whole;
    };

    std::vector<Packed> byDisplay;

    Geosets() {
        for (const CreatureDisplayGeosetRow& row : g_creatureDisplayGeosetTable.Rows()) {
            this->byDisplay.push_back({ row.displayId, row.index < 8 && row.value < 16 ? row.value << (4 * row.index) : 0, row.index < 8 && row.value < 16 });
        }

        std::stable_sort(this->byDisplay.begin(), this->byDisplay.end(), [](const Packed& a, const Packed& b) { return a.displayId < b.displayId; });
    }

    /// False when the newer table has no row for the look. `whole` is false when a row asks for a group or a mesh
    /// the four bits cannot say.
    bool Find(uint32_t displayId, uint32_t& packed, bool& whole) const {
        auto at = std::lower_bound(this->byDisplay.begin(), this->byDisplay.end(), displayId, [](const Packed& a, uint32_t id) { return a.displayId < id; });
        const bool found = at != this->byDisplay.end() && at->displayId == displayId;
        packed = 0;
        whole = true;

        for (; at != this->byDisplay.end() && at->displayId == displayId; ++at) {
            packed |= at->packed;
            whole = whole && at->whole;
        }

        return found;
    }
};

/**
 * The members no column of the newer file fills name rows of 3.3.5 tables: sounds, blood, footprints, foley and camera
 * shakes. A model the newer file gives a look in place of its 3.3.5 model takes those it lacks from that model, so the
 * creature keeps its voice. True when a member was taken.
 */
bool InheritStockMembers(const CreatureModelDataRec& from, CreatureModelDataRec& to) {
    bool taken = false;
    const auto take = [&](int32_t CreatureModelDataRec::* member) {
        if (!(to.*member) && from.*member) {
            to.*member = from.*member;
            taken = true;
        }
    };
    take(&CreatureModelDataRec::m_soundID);
    take(&CreatureModelDataRec::m_bloodID);
    take(&CreatureModelDataRec::m_footprintTextureID);
    take(&CreatureModelDataRec::m_foleyMaterialID);
    take(&CreatureModelDataRec::m_footstepShakeSize);
    take(&CreatureModelDataRec::m_deathThudShakeSize);
    return taken;
}

void FillDisplay(const CreatureDisplayRow& row, const Formats::FileNames& names, const Geosets& geosets, bool held, CreatureDisplayInfoRec& rec, std::string& changes) {
    const int32_t id = static_cast<int32_t>(row.id);
    const CreatureModelDataRec* model = g_creatureModelDataDB.GetRecord(static_cast<int32_t>(row.modelId));

    if (model) {
        const CreatureModelDataRec* before = held ? g_creatureModelDataDB.GetRecord(rec.m_modelID) : nullptr;
        Take(rec.m_modelID, static_cast<int32_t>(row.modelId), "m_modelID", changes);

        if (before && before != model && InheritStockMembers(*before, *g_creatureModelDataDB.GetRecord(rec.m_modelID))) {
            Refuse("looks both files have that change model: the newer model had no sounds, blood or footprints of the 3.3.5 tables, and took those of the 3.3.5 model", id);
        }
    } else {
        Refuse("looks both files have, whose newer row names a model with no row: the model of the 3.3.5 file stays", id);
        model = g_creatureModelDataDB.GetRecord(rec.m_modelID);
    }

    Take(rec.m_creatureModelScale, row.modelScale, "m_creatureModelScale", changes);
    Take(rec.m_creatureModelAlpha, static_cast<int32_t>(row.modelAlpha), "m_creatureModelAlpha", changes);
    Take(rec.m_sizeClass, row.sizeClass, "m_sizeClass", changes);
    TakeSound(rec.m_soundID, row.newerSoundId, "looks whose newer sounds have no row in the 3.3.5 table of sounds: those of the 3.3.5 row stay", id, changes);

    for (uint32_t i = 0; i < NUM_CREATURE_TEXTURE_VARIATIONS; i++) {
        std::string name;

        if (!row.textureFile[i]) {
            TakeText(rec.m_textureVariation[i], "", "m_textureVariation", changes);
        } else if (!NameOf(names, row.textureFile[i], held ? "textures of looks both files have, of a file" : "textures of looks only the newer file has, of a file", id, name)) {
            continue;
        } else if (!model || !SameText(Folder(name), Folder(model->m_ModelName))) {
            Refuse("textures outside the folder of their model", id);
        } else {
            TakeText(rec.m_textureVariation[i], BaseName(name), "m_textureVariation", changes);
        }
    }

    if (row.textureFile[NUM_CREATURE_TEXTURE_VARIATIONS]) {
        Refuse("fourth textures, which the 3.3.5 row has no place for", id);
    }

    std::string portrait;

    if (!row.portraitTextureFile) {
        TakeText(rec.m_portraitTextureName, "", "m_portraitTextureName", changes);
    } else if (NameOf(names, row.portraitTextureFile, "portraits of a file", id, portrait)) {
        if (SameText(Folder(portrait), PORTRAITS)) {
            TakeText(rec.m_portraitTextureName, BaseName(portrait), "m_portraitTextureName", changes);
        } else {
            Refuse("portraits outside Interface\\Icons", id);
        }
    }

    uint32_t packed = 0;
    bool whole = true;

    if (geosets.Find(row.id, packed, whole)) {
        Take(rec.m_creatureGeosetData, static_cast<int32_t>(packed), "m_creatureGeosetData", changes);

        if (!whole) {
            Refuse("looks with a group of meshes past the eighth, or a mesh past the fifteenth of its group", id);
        }
    }
}

void JoinDisplays(const Formats::FileNames& names) {
    const Geosets geosets;
    std::vector<CreatureDisplayInfoRec*> added;

    for (const CreatureDisplayRow& row : g_creatureDisplayTable.Rows()) {
        if (g_creatureDisplayTable.KindOf(row) != Formats::SourceKind::Modern) {
            continue;
        }

        const int32_t id = static_cast<int32_t>(row.id);
        CreatureDisplayInfoRec* held = g_creatureDisplayInfoDB.GetRecord(id);

        if (row.extendedDisplayInfoId) {
            Refuse(held ? "looks both files have, made like the character of a player in the newer one: the 3.3.5 row stays" : "looks only the newer file has, made like the character of a player", id);
            continue;
        }

        if (held) {
            // A look the 3.3.5 file dresses like a character has nothing the newer row can stand for.
            if (held->m_extendedDisplayInfoID) {
                Refuse("looks both files have, made like the character of a player in the 3.3.5 one: the 3.3.5 row stays", id);
                continue;
            }

            CreatureTables::Renewed renewed = { id, {} };
            FillDisplay(row, names, geosets, true, *held, renewed.changes);
            s_joined.renewedDisplays.push_back(std::move(renewed));
            continue;
        }

        if (!g_creatureModelDataDB.GetRecord(static_cast<int32_t>(row.modelId))) {
            Refuse("looks only the newer file has, of a model with no row", id);
            continue;
        }

        s_displays.push_back(Blank<CreatureDisplayInfoRec>());
        CreatureDisplayInfoRec& rec = s_displays.back();
        std::string changes;
        rec.m_ID = id;
        rec.m_portraitTextureName = "";

        for (const char*& texture : rec.m_textureVariation) {
            texture = "";
        }

        FillDisplay(row, names, geosets, false, rec, changes);
        added.push_back(&rec);
        s_joined.addedDisplays.push_back(id);
    }

    g_creatureDisplayInfoDB.AddRecords(added.data(), static_cast<int32_t>(added.size()));
}

uint32_t Changed(const std::vector<CreatureTables::Renewed>& rows) {
    return static_cast<uint32_t>(std::count_if(rows.begin(), rows.end(), [](const CreatureTables::Renewed& row) { return !row.changes.empty(); }));
}

} // namespace

void CreatureTables::Join() {
    s_joined = {};

    if (g_creatureModelTable.Rows().empty() && g_creatureDisplayTable.Rows().empty()) {
        return;
    }

    const Formats::FileNames& names = WorldFileNames::All();
    JoinModels(names);
    JoinDisplays(names);

    ConsoleWriteA("Creatures of the newer tables: %u models and %u looks of their own; of those both files have, %u models of %u and %u looks of %u took a value", DEFAULT_COLOR,
        static_cast<uint32_t>(s_joined.addedModels.size()), static_cast<uint32_t>(s_joined.addedDisplays.size()), Changed(s_joined.renewedModels), static_cast<uint32_t>(s_joined.renewedModels.size()),
        Changed(s_joined.renewedDisplays), static_cast<uint32_t>(s_joined.renewedDisplays.size()));

    for (const Refusal& refusal : s_joined.refusals) {
        std::string ids;

        for (const int32_t id : refusal.examples) {
            ids += (ids.empty() ? "" : ", ") + std::to_string(id);
        }

        ConsoleWriteA("Creatures of the newer tables: %u %s (%s%s)", WARNING_COLOR, refusal.rows, refusal.reason.c_str(), ids.c_str(), refusal.rows > refusal.examples.size() ? ", ..." : "");
    }
}

const CreatureModelRow* CreatureTables::Model(int32_t id) {
    return id < 0 ? nullptr : g_creatureModelTable.FindOf(Formats::SourceKind::Modern, static_cast<uint32_t>(id));
}

const CreatureDisplayRow* CreatureTables::Display(int32_t id) {
    return id < 0 ? nullptr : g_creatureDisplayTable.FindOf(Formats::SourceKind::Modern, static_cast<uint32_t>(id));
}

const CreatureTables::Joined& CreatureTables::Last() {
    return s_joined;
}
