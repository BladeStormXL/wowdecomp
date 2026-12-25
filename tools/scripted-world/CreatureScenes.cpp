#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/formats/names/FileNames.h"
#include "engine/services/WorldFileNames.h"
#include "game/data/db/DBClient.h"
#include "game/data/tables/CharacterLooks.h"
#include "game/data/tables/ClientTables.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/units/Types.h"
#include "game/ui/framework/GameUI.h"
#include "tools/scripted-world/Fields.h"

// Scenes about the looks of creatures: the rows the client holds of CreatureModelData and CreatureDisplayInfo, from the
// 3.3.5 files and from the newer ones, and every look made once.
//
// "creature-rows" reads the two 3.3.5 files again, alone, and compares every record with the row of the 3.3.5 file the
// table holds and with the record of the client's own 3.3.5 table: nothing of a newer file may be in either. It then
// works out, apart from the client, which row each id means and which model goes with it, and compares that with what
// the client finds; it compares what the newer rows say of a model with what the 3.3.5 rows say of the same file;
// and it counts the looks whose model or texture no archive holds. Then it makes a creature of each look of its part
// of the list (-part 3/20: the third twentieth), a batch at a time, waits for its model and lets it go: each must hold
// the file its look names.
//
// "creature-looks" puts creatures of the looks of -displays (ids with commas) in front of the character: they appear,
// are the target in turn, walk, carry the character as a mount, and die. -newer-alone 1: nothing of the 3.3.5 files is
// read for a look of the newer file. -map and -spot: on another map. -ends-newer and -ends-stock: the rows some of
// the looks must end on, where a model of the newer file that cannot be drawn leaves the look to its 3.3.5 row.
// -weapon-kit 1: each gets a spell visual with an effect on the weapons. -comes-back 1: they leave the range as soon as
// their models are read, before it is known whether these can be drawn, and come back a second later; the first look
// must be one of the newer file that can be drawn: the client asks four times a second at most, so the others, made
// just after it was asked about the first, leave before it asks about them.

using Formats::SourceKind;

static float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static ArgumentEntry s_part("part");
static ArgumentEntry s_displays("displays");
static ArgumentEntry s_hold("hold");
static ArgumentEntry s_newerAlone("newer-alone");
static ArgumentEntry s_from("from");
static ArgumentEntry s_to("to");
static ArgumentEntry s_without("without");
static ArgumentEntry s_stay("stay");
static ArgumentEntry s_ahead("ahead");
static ArgumentEntry s_apart("apart");
static ArgumentEntry s_map("map");
static ArgumentEntry s_spot("spot");
static ArgumentEntry s_endsNewer("ends-newer");
static ArgumentEntry s_endsStock("ends-stock");
static ArgumentEntry s_weaponKit("weapon-kit");
static ArgumentEntry s_comesBack("comes-back");

/// -map <id> -spot <x>,<y>,<z>: where the character stands, in place of the square of the 3.3.5 city.
static uint32_t PlaceOfScene() {
    sscanf(Option("spot", ""), "%f,%f,%f", &PLACE[0], &PLACE[1], &PLACE[2]);
    return static_cast<uint32_t>(atoi(Option("map", "0")));
}

/// The numbers of a list written 1,2,3.
static std::vector<int32_t> Numbers(const char* list) {
    std::vector<int32_t> numbers;

    for (const char* at = list; *at;) {
        char* end;
        numbers.push_back(static_cast<int32_t>(strtol(at, &end, 10)));
        at = *end ? end + 1 : end;
    }

    return numbers;
}

// ---- The rows

/// A model path as the 3.3.5 files and the newer ones both write it: lower case, without its extension.
static std::string ModelKey(const char* name) {
    std::string key = name;
    const size_t dot = key.rfind('.');

    if (dot != std::string::npos && key.find_first_of("\\/", dot) == std::string::npos) {
        key.resize(dot);
    }

    std::transform(key.begin(), key.end(), key.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    return key;
}

/// Whether an archive holds the model a row names: a 3.3.5 row writes .mdx or .mdl for a file that ends in .m2.
static bool ModelExists(const char* name) {
    return *name && SFile::FileExists((ModelKey(name) + ".m2").c_str()) != 0;
}

/// Whether an archive holds a texture as the client asks for it: a path without an extension is a .blp.
static bool TextureExists(const char* path) {
    const char* dot = strrchr(path, '.');
    const bool extension = dot && !strpbrk(dot, "\\/");
    return SFile::FileExists(extension ? path : (std::string(path) + ".blp").c_str()) != 0;
}

#define SAME(row, rec) (a.row == b.rec)

static bool SameModel(const CreatureModelRow& a, const CreatureModelDataRec& b) {
    return a.id == static_cast<uint32_t>(b.m_ID) && a.flags == static_cast<uint32_t>(b.m_flags) && !strcmp(a.modelName, b.m_ModelName) && SAME(sizeClass, m_sizeClass) && SAME(modelScale, m_modelScale) && SAME(bloodId, m_bloodID)
        && SAME(footprintTextureId, m_footprintTextureID) && SAME(footprintTextureLength, m_footprintTextureLength) && SAME(footprintTextureWidth, m_footprintTextureWidth) && SAME(footprintParticleScale, m_footprintParticleScale)
        && SAME(foleyMaterialId, m_foleyMaterialID) && SAME(footstepShakeSize, m_footstepShakeSize) && SAME(deathThudShakeSize, m_deathThudShakeSize) && SAME(soundId, m_soundID) && SAME(collisionWidth, m_collisionWidth)
        && SAME(collisionHeight, m_collisionHeight) && SAME(mountHeight, m_mountHeight) && SAME(geoBox[0], m_geoBoxMinX) && SAME(geoBox[1], m_geoBoxMinY) && SAME(geoBox[2], m_geoBoxMinZ) && SAME(geoBox[3], m_geoBoxMaxX)
        && SAME(geoBox[4], m_geoBoxMaxY) && SAME(geoBox[5], m_geoBoxMaxZ) && SAME(worldEffectScale, m_worldEffectScale) && SAME(attachedEffectScale, m_attachedEffectScale) && SAME(missileCollisionRadius, m_missileCollisionRadius)
        && SAME(missileCollisionPush, m_missileCollisionPush) && SAME(missileCollisionRaise, m_missileCollisionRaise) && a.file == 0 && a.newerSoundId == 0;
}

static bool SameDisplay(const CreatureDisplayRow& a, const CreatureDisplayInfoRec& b) {
    return a.id == static_cast<uint32_t>(b.m_ID) && a.modelId == static_cast<uint32_t>(b.m_modelID) && SAME(soundId, m_soundID) && SAME(extendedDisplayInfoId, m_extendedDisplayInfoID) && SAME(modelScale, m_creatureModelScale)
        && a.modelAlpha == static_cast<uint32_t>(b.m_creatureModelAlpha) && !strcmp(a.textureVariation[0], b.m_textureVariation[0]) && !strcmp(a.textureVariation[1], b.m_textureVariation[1])
        && !strcmp(a.textureVariation[2], b.m_textureVariation[2]) && !strcmp(a.portraitTextureName, b.m_portraitTextureName) && SAME(sizeClass, m_sizeClass) && SAME(bloodId, m_bloodID) && SAME(npcSoundId, m_npcsoundID)
        && SAME(particleColorId, m_particleColorID) && SAME(creatureGeosetData, m_creatureGeosetData) && SAME(objectEffectPackageId, m_objectEffectPackageID) && a.portraitTextureFile == 0 && a.textureFile[0] == 0
        && a.textureFile[1] == 0 && a.textureFile[2] == 0 && a.textureFile[3] == 0 && a.newerSoundId == 0;
}

#undef SAME
#define SAME(member) (a.member == b.member)

static bool SameModelRec(const CreatureModelDataRec& a, const CreatureModelDataRec& b) {
    return SAME(m_ID) && SAME(m_flags) && !strcmp(a.m_ModelName, b.m_ModelName) && SAME(m_sizeClass) && SAME(m_modelScale) && SAME(m_bloodID) && SAME(m_footprintTextureID) && SAME(m_footprintTextureLength)
        && SAME(m_footprintTextureWidth) && SAME(m_footprintParticleScale) && SAME(m_foleyMaterialID) && SAME(m_footstepShakeSize) && SAME(m_deathThudShakeSize) && SAME(m_soundID) && SAME(m_collisionWidth)
        && SAME(m_collisionHeight) && SAME(m_mountHeight) && SAME(m_geoBoxMinX) && SAME(m_geoBoxMinY) && SAME(m_geoBoxMinZ) && SAME(m_geoBoxMaxX) && SAME(m_geoBoxMaxY) && SAME(m_geoBoxMaxZ) && SAME(m_worldEffectScale)
        && SAME(m_attachedEffectScale) && SAME(m_missileCollisionRadius) && SAME(m_missileCollisionPush) && SAME(m_missileCollisionRaise);
}

static bool SameDisplayRec(const CreatureDisplayInfoRec& a, const CreatureDisplayInfoRec& b) {
    return SAME(m_ID) && SAME(m_modelID) && SAME(m_soundID) && SAME(m_extendedDisplayInfoID) && SAME(m_creatureModelScale) && SAME(m_creatureModelAlpha) && !strcmp(a.m_textureVariation[0], b.m_textureVariation[0])
        && !strcmp(a.m_textureVariation[1], b.m_textureVariation[1]) && !strcmp(a.m_textureVariation[2], b.m_textureVariation[2]) && !strcmp(a.m_portraitTextureName, b.m_portraitTextureName) && SAME(m_sizeClass)
        && SAME(m_bloodID) && SAME(m_npcsoundID) && SAME(m_particleColorID) && SAME(m_creatureGeosetData) && SAME(m_objectEffectPackageID);
}

#undef SAME

static std::string Ids(const std::vector<int32_t>& ids, size_t most = 12) {
    std::string text;

    for (size_t i = 0; i < ids.size() && i < most; i++) {
        text += (i ? ", " : "") + std::to_string(ids[i]);
    }

    return ids.size() > most ? text + ", ..." : text;
}

/// The looks the scene makes: those of the 3.3.5 file in its order, then those only the newer file has that the client
/// gives a look for.
static std::vector<int32_t> AllDisplays() {
    std::vector<int32_t> ids;

    for (int32_t i = 0; i < g_creatureDisplayInfoDB.GetNumRecords(); i++) {
        ids.push_back(g_creatureDisplayInfoDB.GetRecordByIndex(i)->m_ID);
    }

    for (const CreatureDisplayRow& row : g_creatureDisplayTable.Rows()) {
        if (g_creatureDisplayTable.KindOf(row) == SourceKind::Modern && !g_creatureDisplayTable.FindOf(SourceKind::Stock, row.id) && CreatureLooks::Find(static_cast<int32_t>(row.id))) {
            ids.push_back(static_cast<int32_t>(row.id));
        }
    }

    return ids;
}

/// Two numbers a 3.3.5 row and a newer row give for one model, when they say the same: the newer files round a little.
static bool Close(float a, float b) {
    return std::fabs(a - b) <= 0.02f * std::max(std::fabs(a), std::fabs(b)) + 0.001f;
}

/// The model the client must find for a look, worked out here from the two sets of rows.
static const CreatureModelRow* ExpectedModel(const CreatureDisplayRow& display, bool newer) {
    const CreatureModelRow* ofNewer = g_creatureModelTable.FindOf(SourceKind::Modern, display.modelId);
    const CreatureModelRow* ofStock = g_creatureModelTable.FindOf(SourceKind::Stock, display.modelId);
    const std::string_view name = ofNewer ? WorldFileNames::All().Find(ofNewer->file) : std::string_view();
    const bool opens = !name.empty() && name.size() <= 259 && SFile::FileExists(std::string(name).c_str());

    if (newer) {
        return ofNewer ? (opens ? ofNewer : nullptr) : ofStock;
    }

    return ofStock ? ofStock : opens ? ofNewer : nullptr;
}

static void CheckRows() {
    // The two 3.3.5 files, read again and alone.
    static WowClientDB<CreatureModelDataRec> stockModels;
    static WowClientDB<CreatureDisplayInfoRec> stockDisplays;
    stockModels.Load(__FILE__, __LINE__);
    stockDisplays.Load(__FILE__, __LINE__);

    // Each set whole, as its file has it: the rows of the 3.3.5 files.
    std::vector<int32_t> otherModels, otherDisplays, writtenModels, writtenDisplays;

    for (int32_t i = 0; i < stockModels.GetNumRecords(); i++) {
        const CreatureModelDataRec& stock = *stockModels.GetRecordByIndex(i);
        const CreatureModelRow* row = g_creatureModelTable.FindOf(SourceKind::Stock, static_cast<uint32_t>(stock.m_ID));
        const CreatureModelDataRec* held = g_creatureModelDataDB.GetRecord(stock.m_ID);

        if (!row || !SameModel(*row, *stockModels.GetRecord(stock.m_ID))) {
            otherModels.push_back(stock.m_ID);
        }

        if (!held || !SameModelRec(*held, *stockModels.GetRecord(stock.m_ID))) {
            writtenModels.push_back(stock.m_ID);
        }
    }

    for (int32_t i = 0; i < stockDisplays.GetNumRecords(); i++) {
        const CreatureDisplayInfoRec& stock = *stockDisplays.GetRecordByIndex(i);
        const CreatureDisplayRow* row = g_creatureDisplayTable.FindOf(SourceKind::Stock, static_cast<uint32_t>(stock.m_ID));
        const CreatureDisplayInfoRec* held = g_creatureDisplayInfoDB.GetRecord(stock.m_ID);

        if (!row || !SameDisplay(*row, *stockDisplays.GetRecord(stock.m_ID))) {
            otherDisplays.push_back(stock.m_ID);
        }

        if (!held || !SameDisplayRec(*held, *stockDisplays.GetRecord(stock.m_ID))) {
            writtenDisplays.push_back(stock.m_ID);
        }
    }

    Check(otherModels.empty() && otherDisplays.empty(), "the rows of the 3.3.5 files are those of the files read alone, member by member, with nothing of a newer file: %d models, %d looks; not so: models %s, looks %s",
        stockModels.GetNumRecords(), stockDisplays.GetNumRecords(), Ids(otherModels).c_str(), Ids(otherDisplays).c_str());
    Check(writtenModels.empty() && writtenDisplays.empty() && stockModels.GetNumRecords() == g_creatureModelDataDB.GetNumRecords() && stockDisplays.GetNumRecords() == g_creatureDisplayInfoDB.GetNumRecords(),
        "the 3.3.5 tables of the client hold what their files hold and no row more: %d models, %d looks; not so: models %s, looks %s", g_creatureModelDataDB.GetNumRecords(), g_creatureDisplayInfoDB.GetNumRecords(),
        Ids(writtenModels).c_str(), Ids(writtenDisplays).c_str());

    // The rows of the newer files: found by id, and what they say of a model against what the 3.3.5 row says of the
    // same file. A column read from the wrong field, or a number changed on the way, shows here.
    uint32_t newerModels = 0, newerDisplays = 0, wrongIds = 0, sameFile = 0, agree = 0, sameModel = 0, agreeLooks = 0;
    std::vector<int32_t> disagree;

    for (const CreatureModelRow& row : g_creatureModelTable.Rows()) {
        if (g_creatureModelTable.KindOf(row) != SourceKind::Modern) {
            continue;
        }

        newerModels++;
        wrongIds += g_creatureModelTable.FindOf(SourceKind::Modern, row.id) != &row || !row.file ? 1 : 0;
        const CreatureModelRow* stock = g_creatureModelTable.FindOf(SourceKind::Stock, row.id);

        if (stock && *row.modelName && ModelKey(row.modelName) == ModelKey(stock->modelName)) {
            sameFile++;
            bool close = Close(row.collisionWidth, stock->collisionWidth) && Close(row.collisionHeight, stock->collisionHeight) && Close(row.modelScale, stock->modelScale) && Close(row.mountHeight, stock->mountHeight)
                && row.sizeClass == stock->sizeClass;

            for (uint32_t i = 0; i < 6; i++) {
                close = close && Close(row.geoBox[i], stock->geoBox[i]);
            }

            agree += close ? 1 : 0;

            if (!close) {
                disagree.push_back(static_cast<int32_t>(row.id));
            }
        }
    }

    for (const CreatureDisplayRow& row : g_creatureDisplayTable.Rows()) {
        if (g_creatureDisplayTable.KindOf(row) != SourceKind::Modern) {
            continue;
        }

        newerDisplays++;
        wrongIds += g_creatureDisplayTable.FindOf(SourceKind::Modern, row.id) != &row ? 1 : 0;
        const CreatureDisplayRow* stock = g_creatureDisplayTable.FindOf(SourceKind::Stock, row.id);

        if (stock && stock->modelId == row.modelId) {
            sameModel++;
            agreeLooks += Close(row.modelScale, stock->modelScale) && row.modelAlpha == stock->modelAlpha && row.sizeClass == stock->sizeClass ? 1 : 0;
        }
    }

    Check(wrongIds == 0, "the rows of the newer files are found by id, each with its id and its file: %u models, %u looks; not so: %u", newerModels, newerDisplays, wrongIds);
    Check(agree * 4 >= sameFile * 3, "of %u models both files have for one file, %u have the same size, collision, mount height and box in both, within two parts in a hundred; not so: %s", sameFile, agree, Ids(disagree).c_str());
    Check(agreeLooks * 4 >= sameModel * 3, "of %u looks both files have for one model, %u have the same scale, alpha and size class in both", sameModel, agreeLooks);

    // Which row an id means, worked out here and asked from the client.
    std::set<int32_t> ids;

    for (const std::span<const CreatureDisplayRow> rows : { g_creatureDisplayTable.Rows(), g_creatureDisplayTable.Shadowed() }) {
        for (const CreatureDisplayRow& row : rows) {
            ids.insert(static_cast<int32_t>(row.id));
        }
    }

    uint32_t fromNewer = 0, fromStock = 0, none = 0, newerOnNewer = 0, newerOnStock = 0, stockOnNewer = 0, stockRows = 0, standIns = 0;
    // The look that stands for one without a model, worked out here: the lowest id of the 3.3.5 file that has its model.
    CreatureLook first;

    for (const int32_t id : ids) {
        const CreatureDisplayRow* stock = g_creatureDisplayTable.FindOf(SourceKind::Stock, static_cast<uint32_t>(id));
        const CreatureDisplayRow* newer = g_creatureDisplayTable.FindOf(SourceKind::Modern, static_cast<uint32_t>(id));

        if (stock && !first) {
            if (newer && !newer->extendedDisplayInfoId && !stock->extendedDisplayInfoId && ExpectedModel(*newer, true)) {
                first = { newer, ExpectedModel(*newer, true) };
            } else if (ExpectedModel(*stock, false)) {
                first = { stock, ExpectedModel(*stock, false) };
            }
        }
    }

    Check(CreatureLooks::First().display == first.display && CreatureLooks::First().model == first.model, "the look that stands for one without a model is the lowest id of the 3.3.5 file that has its model: %u",
        first ? first.display->id : 0);
    std::vector<int32_t> wrongLooks, wrongStock, noModelFile, noTexture;
    std::map<uint32_t, uint32_t> modelsOnlyNewer;
    // The looks of the races, by the id the 3.3.5 file of races gives them, while the setting shows their newer models.
    std::map<int32_t, const CreatureDisplayRow*> raceLooks;

    for (int32_t i = 0; i < g_chrRacesDB.GetNumRecords(); i++) {
        const ChrRacesRec* race = g_chrRacesDB.GetRecordByIndex(i);

        for (uint32_t sex = 0; sex < 2; sex++) {
            const int32_t id = sex ? race->m_FemaleDisplayId : race->m_MaleDisplayId;
            const CharacterModelRow* model = CharacterLooks::Find(race->m_ID, sex);

            if (model && CharacterLooks::DisplayOfRace(static_cast<uint32_t>(id))) {
                raceLooks.emplace(id, g_creatureDisplayTable.FindOf(SourceKind::Modern, model->displayId));
            }
        }
    }

    for (const int32_t id : ids) {
        const CreatureDisplayRow* newer = g_creatureDisplayTable.FindOf(SourceKind::Modern, static_cast<uint32_t>(id));
        const CreatureDisplayRow* stock = g_creatureDisplayTable.FindOf(SourceKind::Stock, static_cast<uint32_t>(id));
        CreatureLook expected;

        if (newer ? newer->extendedDisplayInfoId ? CreatureLooks::ExtraOf(newer) != nullptr : !(stock && stock->extendedDisplayInfoId) : false) {
            expected = { newer, ExpectedModel(*newer, true) };
        } else if (const auto race = raceLooks.find(id); !newer && race != raceLooks.end() && race->second) {
            expected = { race->second, ExpectedModel(*race->second, true) };
        }

        if (!expected && stock) {
            expected = { stock, ExpectedModel(*stock, false) };
        }

        // A look of the 3.3.5 file whose model has no row in either file looks like the first look; one only the
        // newer file has is no look.
        if (!expected) {
            expected = stock ? first : CreatureLook();
            standIns += stock ? 1 : 0;
        }

        const CreatureLook found = CreatureLooks::Find(id);

        if (found.display != expected.display || found.model != expected.model || CreatureLooks::FindDisplay(id) != expected.display || (found && CreatureLooks::ModelOf(*found.display) != found.model)) {
            wrongLooks.push_back(id);
            continue;
        }

        // A look that stands for another is counted, and not looked at as the look of this id.
        if (found && found.display->id != static_cast<uint32_t>(id)) {
            continue;
        }

        if (!found) {
            none++;
            continue;
        }

        const bool newerLook = g_creatureDisplayTable.KindOf(*found.display) == SourceKind::Modern;
        const bool newerModel = g_creatureModelTable.KindOf(*found.model) == SourceKind::Modern;
        fromNewer += newerLook ? 1 : 0;
        fromStock += newerLook ? 0 : 1;
        newerOnNewer += newerLook && newerModel ? 1 : 0;
        newerOnStock += newerLook && !newerModel ? 1 : 0;
        stockOnNewer += !newerLook && newerModel ? 1 : 0;

        if (!newerLook && newerModel) {
            modelsOnlyNewer[found.model->id]++;
        }

        // What only the 3.3.5 files say is asked from the 3.3.5 rows: the row itself, the one of the same id, or for the
        // body of a race the look the 3.3.5 file of races gives it.
        const CreatureDisplayRow* expectedStock = newerLook ? stock : found.display;

        if (const CharacterModelRow* character = expectedStock ? nullptr : CharacterLooks::OfBody(found.model)) {
            const auto race = std::find_if(raceLooks.begin(), raceLooks.end(), [character](const auto& one) { return one.second && one.second->id == character->displayId; });
            expectedStock = race != raceLooks.end() ? g_creatureDisplayTable.FindOf(SourceKind::Stock, static_cast<uint32_t>(race->first)) : nullptr;
        }

        const CreatureDisplayRow* stockDisplay = CreatureLooks::Stock(found.display);
        const CreatureModelRow* stockModel = CreatureLooks::Stock(found.display, found.model);
        const CreatureModelRow* expectedStockModel = !newerModel ? found.model : expectedStock && g_creatureModelTable.FindOf(SourceKind::Stock, expectedStock->modelId) ? g_creatureModelTable.FindOf(SourceKind::Stock, expectedStock->modelId)
            : g_creatureModelTable.FindOf(SourceKind::Stock, found.model->id);
        stockRows += stockDisplay ? 1 : 0;

        if (stockDisplay != expectedStock || stockModel != expectedStockModel) {
            wrongStock.push_back(id);
        }

        if (!ModelExists(found.model->modelName)) {
            noModelFile.push_back(id);
            continue;
        }

        char path[260];

        for (uint32_t i = 0; i < CreatureLooks::TEXTURES; i++) {
            if (CreatureLooks::TexturePath(*found.display, *found.model, i, path, sizeof(path)) && !TextureExists(path)) {
                noTexture.push_back(id);
                break;
            }
        }
    }

    Check(wrongLooks.empty(), "the client finds for each id the row the rule gives, with its model: %u looks from the newer file (%u on a model of the newer file, %u on a model only the 3.3.5 file has), %u from the 3.3.5 file "
        "(%u of them on a model only the newer file has), %u with no look, %u of the 3.3.5 file without a model that look like the first look; not so: %s", fromNewer, newerOnNewer, newerOnStock, fromStock, stockOnNewer, none, standIns, Ids(wrongLooks).c_str());
    Check(wrongStock.empty(), "what only the 3.3.5 files say is asked from the 3.3.5 row of the look and of its model: %u looks have one; not so: %s", stockRows, Ids(wrongStock).c_str());

    for (const auto& [model, looks] : modelsOnlyNewer) {
        const CreatureModelRow* row = g_creatureModelTable.FindOf(SourceKind::Modern, model);
        Check(row && ModelExists(row->modelName), "model %u, which %u looks of the 3.3.5 file ask for and its models lack: %s", model, looks, row ? row->modelName : "no row");
    }

    // The textures and the groups of meshes of the looks of the newer file, each against its own table read here.
    uint32_t textures = 0, fourth = 0, wrongTextures = 0, geosetLooks = 0, geosetRows = 0, wrongGeosets = 0;

    for (const CreatureDisplayRow& row : g_creatureDisplayTable.Rows()) {
        if (g_creatureDisplayTable.KindOf(row) != SourceKind::Modern) {
            continue;
        }

        const CreatureLook found = CreatureLooks::Find(static_cast<int32_t>(row.id));

        if (found.display != &row) {
            continue;
        }

        char path[260];

        for (uint32_t i = 0; i < CreatureLooks::TEXTURES; i++) {
            const std::string_view name = row.textureFile[i] ? WorldFileNames::All().Find(row.textureFile[i]) : std::string_view();
            const bool has = CreatureLooks::TexturePath(row, *found.model, i, path, sizeof(path));
            textures += has ? 1 : 0;
            fourth += has && i == 3 ? 1 : 0;
            wrongTextures += has != (!name.empty() && name.size() <= 259) || (has && name != path) ? 1 : 0;
        }

        std::vector<std::pair<uint32_t, uint32_t>> expected, given;

        for (const CreatureDisplayGeosetRow& geoset : g_creatureDisplayGeosetTable.Rows()) {
            if (geoset.displayId == row.id && geoset.value) {
                expected.emplace_back(geoset.index, geoset.value);
            }
        }

        CreatureGeoset geosets[CreatureLooks::GEOSETS];
        const uint32_t count = CreatureLooks::Geosets(row, geosets);

        for (uint32_t i = 0; i < count; i++) {
            given.emplace_back(geosets[i].index, geosets[i].mesh);
        }

        std::sort(expected.begin(), expected.end());
        std::sort(given.begin(), given.end());
        geosetLooks += expected.empty() ? 0 : 1;
        geosetRows += static_cast<uint32_t>(expected.size());
        wrongGeosets += expected != given ? 1 : 0;
    }

    Check(wrongTextures == 0, "the textures of the looks of the newer file are the files their rows name by number: %u textures, %u of them a fourth one; not so: %u", textures, fourth, wrongTextures);
    Check(wrongGeosets == 0, "the groups of meshes of the looks of the newer file are the rows of their own table: %u rows for %u looks; not so: %u", geosetRows, geosetLooks, wrongGeosets);

    for (const CreatureLooks::LeftOut& leftOut : CreatureLooks::LastLeftOut()) {
        Trace("not given: %u %s (%s)", leftOut.rows, leftOut.reason.c_str(), Ids(leftOut.examples).c_str());
    }

    Trace("looks whose model no archive holds: %u (%s)", static_cast<uint32_t>(noModelFile.size()), Ids(noModelFile).c_str());
    Trace("looks with a texture no archive holds: %u (%s)", static_cast<uint32_t>(noTexture.size()), Ids(noTexture).c_str());
}

// ---- Every look made once

static std::vector<int32_t> s_list;
static std::vector<Thing> s_batch;
static size_t s_next;
static uint32_t s_since;
static uint32_t s_made;
static uint32_t s_otherModel;
static std::vector<int32_t> s_otherFile;
static enum { IDLE, THERE, LEAVING, DONE } s_state;
static const size_t BATCH = 40;

static Thing MakeLook(uint32_t entry, uint32_t low, int32_t display, float x, float y, float facing) {
    char name[32];
    snprintf(name, sizeof(name), "Look %d", display);
    g_server.creatures[entry] = { name, "", 7, static_cast<uint32_t>(display) };
    return MakeUnit(entry, low, name, x, y, PLACE[2], facing);
}

static bool AllThere(bool there) {
    for (const Thing& unit : s_batch) {
        if (HasObject(unit.guid) != there) {
            return false;
        }
    }

    return true;
}

/// Whether a unit holds the file the look it was made for names now. A look with no row, or whose file no archive
/// holds, is not judged.
static bool HoldsItsFile(const Thing& unit) {
    const CreatureLook look = CreatureLooks::Find(static_cast<int32_t>(unit.Get(F_UNIT_DISPLAYID)));
    return !look || !ModelExists(look.model->modelName) || ModelKey(ClientModelFile(unit.guid).c_str()) == ModelKey(look.model->modelName);
}

/// One turn of the batches; true when the whole part was made and let go.
static bool PlayBatches() {
    if (s_state == IDLE) {
        if (s_next >= s_list.size()) {
            s_state = DONE;
            return true;
        }

        const size_t end = std::min(s_next + BATCH, s_list.size());
        // Before the creatures are sent: a run that stops names the batch it stopped in.
        Trace("looks %u to %u of the part: %d to %d", static_cast<uint32_t>(s_next), static_cast<uint32_t>(end - 1), s_list[s_next], s_list[end - 1]);
        Update update;
        s_batch.clear();

        for (size_t i = s_next; i < end; i++) {
            const size_t place = i - s_next;
            // In front of the character, eight to a row, so that each is drawn while it stays.
            const float ahead[2] = { std::cos(PLACE[3]), std::sin(PLACE[3]) };
            const float distance = 10.0f + 4.0f * static_cast<float>(place / 8);
            const float side = (static_cast<float>(place % 8) - 3.5f) * 4.0f;
            s_batch.push_back(MakeLook(930000 + static_cast<uint32_t>(i), 50000 + static_cast<uint32_t>(i), s_list[i], PLACE[0] + ahead[0] * distance - ahead[1] * side, PLACE[1] + ahead[1] * distance + ahead[0] * side, PLACE[3] + 3.14159f));
            update.Create(s_batch.back());
        }

        update.Send();
        s_next = end;
        s_since = SceneTime();
        s_state = THERE;
    } else if (s_state == THERE && AllThere(true) && SceneTime() - s_since >= static_cast<uint32_t>(atoi(Option("stay", "250")))) {
        std::vector<uint64_t> guids;

        for (const Thing& unit : s_batch) {
            s_made++;
            const CreatureLook look = CreatureLooks::Find(static_cast<int32_t>(unit.Get(F_UNIT_DISPLAYID)));
            s_otherModel += look && ClientModelDisplay(unit.guid) != look.display->id ? 1 : 0;

            if (!HoldsItsFile(unit)) {
                s_otherFile.push_back(static_cast<int32_t>(unit.Get(F_UNIT_DISPLAYID)));
            }

            guids.push_back(unit.guid);
        }

        Update().OutOfRange(guids).Send();
        s_state = LEAVING;
    } else if (s_state == LEAVING && AllThere(false)) {
        s_state = IDLE;
    }

    return false;
}

static void SceneCreatureRows(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "the rows of creatures the client holds, against the 3.3.5 files read alone", CheckRows);
    script.After(0, "the part of the looks to make", [] {
        uint32_t part = 1, parts = 1;
        sscanf(Option("part", "1/1"), "%u/%u", &part, &parts);
        Check(part >= 1 && parts >= 1 && part <= parts, "-part %s names a part", Option("part", "1/1"));
        const std::vector<int32_t> all = AllDisplays();
        const size_t first = all.size() * (part - 1) / parts;
        const size_t last = all.size() * part / parts;
        s_list.assign(all.begin() + static_cast<ptrdiff_t>(first), all.begin() + static_cast<ptrdiff_t>(last));
        // -from <id> -to <id>: only the looks of the part between these two ids. -without <id>,<id>...: not these.
        const int32_t from = atoi(Option("from", "0")), to = atoi(Option("to", "2147483647"));
        const std::vector<int32_t> without = Numbers(Option("without", ""));
        const size_t whole = s_list.size();
        std::erase_if(s_list, [&](int32_t id) { return id < from || id > to || std::find(without.begin(), without.end(), id) != without.end(); });
        Trace("part %u of %u: %u looks of %u, %u left out by -from, -to and -without", part, parts, static_cast<uint32_t>(s_list.size()), static_cast<uint32_t>(all.size()), static_cast<uint32_t>(whole - s_list.size()));
    });
    script.When("a creature of each look was made and let go", PlayBatches, 900000, [] {
        Check(s_made == s_list.size(), "%u creatures were made for %u looks", s_made, static_cast<uint32_t>(s_list.size()));
        Check(s_otherModel == 0, "each had the look its id means when it left; not so: %u", s_otherModel);
        Check(s_otherFile.empty(), "each held the file its look names when it left; not so: %u (%s)", static_cast<uint32_t>(s_otherFile.size()), Ids(s_otherFile).c_str());
        std::vector<int32_t> notDrawn(CreatureLooks::LastNotDrawn().begin(), CreatureLooks::LastNotDrawn().end());
        Trace("models of the newer file seen not to be drawn on this map: %u (%s)", static_cast<uint32_t>(notDrawn.size()), Ids(notDrawn, 40).c_str());
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_creatureRows("creature-rows", "the rows of creatures of both kinds of file, which one each id means, then a creature of every look of -part n/m made and let go", SceneCreatureRows);

// ---- Scene "creature-looks"

static std::vector<Thing> s_looks;

static void EachLook(const std::function<void(Thing&, Update&)>& change) {
    Update update;

    for (Thing& unit : s_looks) {
        change(unit, update);
    }

    update.Send();
}

/// What a unit shows, in words: the rows it was given and the file it holds.
static void TraceLook(const Thing& unit, const char* when) {
    const CreatureLook look = CreatureLooks::Find(static_cast<int32_t>(unit.Get(F_UNIT_DISPLAYID)));
    const CreatureDisplayRow* stockDisplay = look ? CreatureLooks::Stock(look.display) : nullptr;
    const CreatureModelRow* stockModel = look ? CreatureLooks::Stock(look.display, look.model) : nullptr;
    char texture[260] = "";

    if (look) {
        CreatureLooks::TexturePath(*look.display, *look.model, 0, texture, sizeof(texture));
    }

    Trace("%s %s: a look of the %s file on a model of the %s file, %s; it holds %s; texture '%s', scale %g x %g, collision %g x %g, sound %d", unit.name.c_str(), when,
        look && CreatureLooks::IsNewer(*look.display) ? "newer" : "3.3.5", look && CreatureLooks::IsNewer(*look.model) ? "newer" : "3.3.5", look ? look.model->modelName : "no row", ClientModelFile(unit.guid).c_str(), texture,
        look ? look.display->modelScale : 0.0f, look ? look.model->modelScale : 0.0f, look ? look.model->collisionWidth : 0.0f, look ? look.model->collisionHeight : 0.0f,
        stockDisplay && stockDisplay->soundId ? stockDisplay->soundId : stockModel ? stockModel->soundId : 0);
}

static void SceneCreatureLooks(Script& script) {
    const uint32_t map = PlaceOfScene();
    BuildPlayer(map, map ? 0 : 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "creatures of the looks stand in front of the character", [] {
        const std::vector<int32_t> displays = Numbers(Option("displays", ""));
        // -newer-alone 1: nothing of the 3.3.5 files is read for a look of the newer file.
        CreatureLooks::ReadNewerAlone(atoi(Option("newer-alone", "0")) != 0);

        Check(!displays.empty(), "-displays names looks");
        Update update;
        const float ahead[2] = { std::cos(PLACE[3]), std::sin(PLACE[3]) };

        for (size_t i = 0; i < displays.size(); i++) {
            // -ahead <yards> and -apart <yards>: how far they stand from the character and from each other.
            const float distance = static_cast<float>(atof(Option("ahead", "14")));
            const float side = (static_cast<float>(i) - static_cast<float>(displays.size() - 1) * 0.5f) * static_cast<float>(atof(Option("apart", "5")));
            const float x = PLACE[0] + ahead[0] * distance - ahead[1] * side;
            const float y = PLACE[1] + ahead[1] * distance + ahead[0] * side;
            s_looks.push_back(MakeLook(940000 + static_cast<uint32_t>(i), 60000 + static_cast<uint32_t>(i), displays[i], x, y, PLACE[3] + 3.14159f));

            if (!i || !atoi(Option("comes-back", "0"))) {
                update.Create(s_looks.back());
            }
        }

        update.Send();
    });

    if (atoi(Option("comes-back", "0"))) {
        script.When("the model of the first is read", [] { return !s_looks.empty() && ClientModelLoaded(s_looks[0].guid); }, 20000);
        script.After(50, "the others appear", [] {
            Update update;

            for (size_t i = 1; i < s_looks.size(); i++) {
                update.Create(s_looks[i]);
            }

            update.Send();
        });
    }

    script.When("they are there", [] { return std::all_of(s_looks.begin(), s_looks.end(), [](const Thing& unit) { return HasObject(unit.guid); }); }, 20000, [] {
        for (const Thing& unit : s_looks) {
            const CreatureLook look = CreatureLooks::Find(static_cast<int32_t>(unit.Get(F_UNIT_DISPLAYID)));
            Check(look && ClientModelDisplay(unit.guid) == look.display->id, "%s has the look its id means: %u", unit.name.c_str(), look ? look.display->id : 0);
            TraceLook(unit, "is there");
        }

        // -weapon-kit 1: each gets a spell visual that puts an effect on its weapons, which reads the flags of its model.
        if (atoi(Option("weapon-kit", "0"))) {
            uint32_t kit = 0;

            for (int32_t i = 0; i < g_spellVisualKitDB.GetNumRecords() && !kit; i++) {
                const SpellVisualKitRec* rec = g_spellVisualKitDB.GetRecordByIndex(i);
                kit = g_spellVisualEffectNameDB.GetRecord(rec->m_leftWeaponEffect) && g_spellVisualEffectNameDB.GetRecord(rec->m_rightWeaponEffect) ? static_cast<uint32_t>(rec->m_ID) : 0;
            }

            Check(kit != 0, "a spell visual with an effect on the weapons: %u", kit);

            for (const Thing& unit : s_looks) {
                Out out;
                out.U64(unit.guid).U32(kit);
                out.Send(SMSG_PLAY_SPELL_VISUAL);
            }
        }
    });

    if (atoi(Option("comes-back", "0"))) {
        script.When("their models are read: they leave", [] { return std::all_of(s_looks.begin(), s_looks.end(), [](const Thing& unit) { return ClientModelLoaded(unit.guid); }); }, 20000, [] {
            Check(CreatureLooks::LastNotDrawn().empty(), "no model was seen yet not to be drawn");
            std::vector<uint64_t> guids;

            for (const Thing& unit : s_looks) {
                guids.push_back(unit.guid);
            }

            Update().OutOfRange(guids).Send();
        });
        script.After(1000, "they come back", [] {
            Check(CreatureLooks::LastNotDrawn().empty(), "no model was seen not to be drawn while they were away");
            Check(ObjectsOutOfRange() >= s_looks.size(), "the client kept them aside: %u objects", ObjectsOutOfRange());
            EachLook([](Thing& unit, Update& update) { update.Create(unit); });
        });
    }

    for (size_t i = 0; i < 8; i++) {
        // -hold <ms>: how long they stand before anything happens, for a picture.
        script.After(i ? 400 : static_cast<uint32_t>(atoi(Option("hold", "6000"))), "the character takes the next one as its target", [i] {
            if (i < s_looks.size()) {
                CGGameUI::Target(WOWGUID{ s_looks[i].guid });
            }
        });
    }

    script.After(500, "they walk four yards towards the character", [] {
        const float ahead[2] = { std::cos(PLACE[3]), std::sin(PLACE[3]) };
        uint32_t spline = 1;

        for (Thing& unit : s_looks) {
            const float x = unit.place.x - ahead[0] * 4.0f;
            const float y = unit.place.y - ahead[1] * 4.0f;
            SendMonsterMove(unit, unit.place.x, unit.place.y, unit.place.z, x, y, unit.place.z, 1600, spline++);
            unit.place.x = x;
            unit.place.y = y;
        }
    });
    script.After(3000, "the character rides a creature of the first look", [] {
        g_server.player.Set(F_UNIT_MOUNTDISPLAYID, s_looks.empty() ? 0 : s_looks[0].Get(F_UNIT_DISPLAYID));
        Update().Values(g_server.player, { F_UNIT_MOUNTDISPLAYID }).Send();
    });
    script.After(2500, "the character steps down", [] {
        g_server.player.Set(F_UNIT_MOUNTDISPLAYID, 0);
        Update().Values(g_server.player, { F_UNIT_MOUNTDISPLAYID }).Send();
    });
    script.After(1000, "they die", [] {
        EachLook([](Thing& unit, Update& update) {
            unit.Set(F_UNIT_HEALTH, 0).Set(F_UNIT_DYNAMIC_FLAGS, UNIT_DYNFLAG_DEAD | UNIT_DYNFLAG_LOOTABLE);
            update.Values(unit, { F_UNIT_HEALTH, F_UNIT_DYNAMIC_FLAGS });
        });
    });
    script.After(4000, "they are dead for the client, and go", [] {
        std::vector<uint64_t> guids;

        for (const Thing& unit : s_looks) {
            TraceLook(unit, "ends");
            Check(HoldsItsFile(unit), "%s holds the file its look names", unit.name.c_str());
            const int32_t id = static_cast<int32_t>(unit.Get(F_UNIT_DISPLAYID));
            const CreatureLook look = CreatureLooks::Find(id);
            // -ends-newer <id>,<id>... and -ends-stock <id>,<id>...: the file these looks must end on.
            const std::vector<int32_t> newer = Numbers(Option("ends-newer", "")), stock = Numbers(Option("ends-stock", ""));

            if (std::find(newer.begin(), newer.end(), id) != newer.end()) {
                Check(look && CreatureLooks::IsNewer(*look.display) && CreatureLooks::IsNewer(*look.model), "%s ends on the rows of the newer files", unit.name.c_str());
            }

            if (std::find(stock.begin(), stock.end(), id) != stock.end()) {
                Check(look && !CreatureLooks::IsNewer(*look.display) && !CreatureLooks::IsNewer(*look.model), "%s ends on the rows of the 3.3.5 files", unit.name.c_str());
            }
            Check(ClientDead(unit.guid), "%s is dead", unit.name.c_str());
            guids.push_back(unit.guid);
        }

        std::vector<int32_t> notDrawn(CreatureLooks::LastNotDrawn().begin(), CreatureLooks::LastNotDrawn().end());
        Trace("models of the newer file seen not to be drawn on this map: %u (%s)", static_cast<uint32_t>(notDrawn.size()), Ids(notDrawn, 40).c_str());
        Update().OutOfRange(guids).Send();
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_creatureLooks("creature-looks", "creatures of the looks of -displays appear, are the target, walk, carry the character and die", SceneCreatureLooks);
