#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "game/data/db/DBClient.h"
#include "game/data/tables/ClientTables.h"
#include "game/data/tables/CreatureTables.h"
#include "game/entities/units/Types.h"
#include "game/ui/framework/GameUI.h"
#include "tools/scripted-world/Fields.h"

// Scenes about the rows of creatures: what the client holds of CreatureModelData and CreatureDisplayInfo once the
// newer tables joined the 3.3.5 ones, and every look made once.
//
// "creature-rows" reads the two 3.3.5 files again, alone, and compares every row with the one the client holds: a row
// the newer file has no row for must be the row of the 3.3.5 file, member by member. It names the models the 3.3.5
// looks ask for that only the newer file has, writes what each row both files have took from the newer one, and counts
// the looks whose model or texture no archive holds. Then it makes a creature of each look of its part of the list
// (-part 3/20: the third twentieth), a batch at a time, waits for its model and lets it go.
//
// "creature-looks" puts creatures of the looks of -displays (ids with commas) in front of the character: they appear,
// are the target in turn, walk, carry the character as a mount, and die.

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static ArgumentEntry s_part("part");
static ArgumentEntry s_displays("displays");
static ArgumentEntry s_hold("hold");
static ArgumentEntry s_assumeDrawn("assume-drawn");
static ArgumentEntry s_from("from");
static ArgumentEntry s_to("to");
static ArgumentEntry s_without("without");
static ArgumentEntry s_stay("stay");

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
static ArgumentEntry s_ahead("ahead");
static ArgumentEntry s_apart("apart");

// ---- The rows

/// Whether an archive holds the model a row names: a 3.3.5 row writes .mdx or .mdl for a file that ends in .m2.
static bool ModelExists(const char* name) {
    std::string path = name;
    const size_t dot = path.rfind('.');

    if (dot != std::string::npos && (!_stricmp(path.c_str() + dot, ".mdx") || !_stricmp(path.c_str() + dot, ".mdl"))) {
        path.replace(dot, std::string::npos, ".m2");
    }

    return SFile::FileExists(path.c_str()) != 0;
}

static bool TextureExists(const char* model, const char* texture) {
    std::string path = model;
    const size_t cut = path.find_last_of("\\/");
    path.resize(cut == std::string::npos ? 0 : cut + 1);
    path += texture;
    path += ".blp";
    return SFile::FileExists(path.c_str()) != 0;
}

#define SAME(member) (a.member == b.member)

static bool SameModel(const CreatureModelDataRec& a, const CreatureModelDataRec& b) {
    return SAME(m_ID) && SAME(m_flags) && !strcmp(a.m_ModelName, b.m_ModelName) && SAME(m_sizeClass) && SAME(m_modelScale) && SAME(m_bloodID) && SAME(m_footprintTextureID) && SAME(m_footprintTextureLength)
        && SAME(m_footprintTextureWidth) && SAME(m_footprintParticleScale) && SAME(m_foleyMaterialID) && SAME(m_footstepShakeSize) && SAME(m_deathThudShakeSize) && SAME(m_soundID) && SAME(m_collisionWidth)
        && SAME(m_collisionHeight) && SAME(m_mountHeight) && SAME(m_geoBoxMinX) && SAME(m_geoBoxMinY) && SAME(m_geoBoxMinZ) && SAME(m_geoBoxMaxX) && SAME(m_geoBoxMaxY) && SAME(m_geoBoxMaxZ) && SAME(m_worldEffectScale)
        && SAME(m_attachedEffectScale) && SAME(m_missileCollisionRadius) && SAME(m_missileCollisionPush) && SAME(m_missileCollisionRaise);
}

static bool SameDisplay(const CreatureDisplayInfoRec& a, const CreatureDisplayInfoRec& b) {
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

/// The looks the scene makes: those of the 3.3.5 file in its order, then those only the newer file has.
static std::vector<int32_t> AllDisplays() {
    std::vector<int32_t> ids;

    for (int32_t i = 0; i < g_creatureDisplayInfoDB.GetNumRecords(); i++) {
        ids.push_back(g_creatureDisplayInfoDB.GetRecordByIndex(i)->m_ID);
    }

    const std::vector<int32_t>& added = CreatureTables::Last().addedDisplays;
    ids.insert(ids.end(), added.begin(), added.end());
    return ids;
}

static void CheckRows() {
    // The two 3.3.5 files, read again and alone.
    static WowClientDB<CreatureModelDataRec> stockModels;
    static WowClientDB<CreatureDisplayInfoRec> stockDisplays;
    stockModels.Load(__FILE__, __LINE__);
    stockDisplays.Load(__FILE__, __LINE__);
    const CreatureTables::Joined& joined = CreatureTables::Last();

    Check(stockModels.GetNumRecords() == g_creatureModelDataDB.GetNumRecords() && stockDisplays.GetNumRecords() == g_creatureDisplayInfoDB.GetNumRecords(), "the client counts the rows of the 3.3.5 files: %d models, %d looks",
        g_creatureModelDataDB.GetNumRecords(), g_creatureDisplayInfoDB.GetNumRecords());

    std::vector<int32_t> changedModels, changedDisplays, standIns;
    uint32_t sameModels = 0, sameDisplays = 0, newerModels = 0, newerDisplays = 0, wrongRows = 0;

    for (int32_t i = 0; i < stockModels.GetNumRecords(); i++) {
        const CreatureModelDataRec& stock = *stockModels.GetRecordByIndex(i);
        const CreatureModelDataRec& held = *g_creatureModelDataDB.GetRecordByIndex(i);

        if (const CreatureModelRow* row = CreatureTables::Model(stock.m_ID)) {
            newerModels++;
            wrongRows += row->id != static_cast<uint32_t>(stock.m_ID) || g_creatureModelTable.KindOf(*row) != Formats::SourceKind::Modern || !row->file ? 1 : 0;
        } else if (SameModel(stock, held) && g_creatureModelDataDB.GetRecord(stock.m_ID) == &held) {
            sameModels++;
        } else {
            changedModels.push_back(stock.m_ID);
        }
    }

    // The models the looks of the 3.3.5 file ask for and its own table of models lacks.
    std::map<int32_t, uint32_t> askedFor;

    for (int32_t i = 0; i < stockDisplays.GetNumRecords(); i++) {
        const CreatureDisplayInfoRec& stock = *stockDisplays.GetRecordByIndex(i);
        const CreatureDisplayInfoRec& held = *g_creatureDisplayInfoDB.GetRecordByIndex(i);
        const bool lacks = !stockModels.GetRecord(stock.m_modelID);

        if (lacks) {
            askedFor[stock.m_modelID]++;
        }

        if (const CreatureDisplayRow* row = CreatureTables::Display(stock.m_ID)) {
            newerDisplays++;
            wrongRows += row->id != static_cast<uint32_t>(stock.m_ID) || g_creatureDisplayTable.KindOf(*row) != Formats::SourceKind::Modern ? 1 : 0;
        } else if (SameDisplay(stock, held) && g_creatureDisplayInfoDB.GetRecord(stock.m_ID) == &held) {
            sameDisplays++;
        } else if (lacks && !g_creatureModelDataDB.GetRecord(stock.m_modelID)) {
            standIns.push_back(stock.m_ID);
        } else {
            changedDisplays.push_back(stock.m_ID);
        }
    }

    Check(wrongRows == 0, "the rows of the newer files are found by id, each with its id, for the %u models and %u looks both files have; not so: %u", newerModels,
        newerDisplays, wrongRows);
    Check(changedModels.empty(), "the %u models the newer file has no row for are the rows of the 3.3.5 file, member by member (%u others have a newer row); not so: %s", sameModels, newerModels, Ids(changedModels).c_str());
    Check(changedDisplays.empty(), "the %u looks the newer file has no row for are the rows of the 3.3.5 file, member by member (%u others have a newer row, %u have a stand-in); not so: %s", sameDisplays, newerDisplays,
        static_cast<uint32_t>(standIns.size()), Ids(changedDisplays).c_str());

    for (const auto& [model, looks] : askedFor) {
        const CreatureModelDataRec* row = g_creatureModelDataDB.GetRecord(model);
        Check(row && ModelExists(row->m_ModelName), "model %d, which %u looks of the 3.3.5 file ask for and its models lack: %s", model, looks, row ? row->m_ModelName : "no row");
    }

    Check(standIns.empty(), "no look of the 3.3.5 file has a stand-in: %s", Ids(standIns).c_str());

    // What the rows both files have took from the newer one.
    for (const CreatureTables::Renewed& renewed : joined.renewedModels) {
        if (!renewed.changes.empty()) {
            Trace("model %d of both files: %s", renewed.id, renewed.changes.c_str());
        }
    }

    for (const CreatureTables::Renewed& renewed : joined.renewedDisplays) {
        if (!renewed.changes.empty()) {
            Trace("look %d of both files: %s", renewed.id, renewed.changes.c_str());
        }
    }

    Trace("rows of their own: %u models, %u looks; rows of both files: %u models, %u looks", static_cast<uint32_t>(joined.addedModels.size()), static_cast<uint32_t>(joined.addedDisplays.size()),
        static_cast<uint32_t>(joined.renewedModels.size()), static_cast<uint32_t>(joined.renewedDisplays.size()));

    Trace("the newer rows were joined in %u ms at the start", joined.milliseconds);

    for (const CreatureTables::Refusal& refusal : joined.refusals) {
        Trace("left as they were: %u %s (%s)", refusal.rows, refusal.reason.c_str(), Ids(refusal.examples).c_str());
    }

    for (const int32_t id : joined.addedModels) {
        const CreatureModelDataRec* row = g_creatureModelDataDB.GetRecord(id);
        Check(row && row->m_ID == id && ModelExists(row->m_ModelName), "the model %d of the newer file has a row and a file", id);
    }

    // Every look the client can be asked for: its model and its textures, in the archives or not.
    std::vector<int32_t> noModelRow, noModelFile, noTexture;

    for (const int32_t id : AllDisplays()) {
        const CreatureDisplayInfoRec* look = g_creatureDisplayInfoDB.GetRecord(id);
        const CreatureModelDataRec* model = look ? g_creatureModelDataDB.GetRecord(look->m_modelID) : nullptr;

        if (!model) {
            noModelRow.push_back(id);
            continue;
        }

        if (!ModelExists(model->m_ModelName)) {
            noModelFile.push_back(id);
            continue;
        }

        for (const char* texture : look->m_textureVariation) {
            if (*texture && !TextureExists(model->m_ModelName, texture)) {
                noTexture.push_back(id);
                break;
            }
        }
    }

    Check(noModelRow.empty(), "every look has the row of its model; not so: %u (%s)", static_cast<uint32_t>(noModelRow.size()), Ids(noModelRow).c_str());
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
            s_otherModel += ClientModelDisplay(unit.guid) != unit.Get(F_UNIT_DISPLAYID) ? 1 : 0;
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
        Check(s_otherModel == 0, "each had the model of its look when it left; not so: %u", s_otherModel);
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_creatureRows("creature-rows", "the rows of creatures against the 3.3.5 files read alone, then a creature of every look of -part n/m made and let go", SceneCreatureRows);

// ---- Scene "creature-looks"

static std::vector<Thing> s_looks;

static void EachLook(const std::function<void(Thing&, Update&)>& change) {
    Update update;

    for (Thing& unit : s_looks) {
        change(unit, update);
    }

    update.Send();
}

static void SceneCreatureLooks(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "creatures of the looks stand in front of the character", [] {
        const std::vector<int32_t> displays = Numbers(Option("displays", ""));
        // -assume-drawn 1: every newer model is taken as one that can be drawn, so none goes back to its 3.3.5 one.
        CreatureTables::AssumeDrawn(atoi(Option("assume-drawn", "0")) != 0);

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
            update.Create(s_looks.back());
        }

        update.Send();
    });
    script.When("they are there", [] { return std::all_of(s_looks.begin(), s_looks.end(), [](const Thing& unit) { return HasObject(unit.guid); }); }, 20000, [] {
        for (const Thing& unit : s_looks) {
            const CreatureDisplayInfoRec* look = g_creatureDisplayInfoDB.GetRecord(static_cast<int32_t>(unit.Get(F_UNIT_DISPLAYID)));
            const CreatureModelDataRec* model = look ? g_creatureModelDataDB.GetRecord(look->m_modelID) : nullptr;
            Check(look && model && ClientModelDisplay(unit.guid) == unit.Get(F_UNIT_DISPLAYID), "%s has the model of its look: %s, textures '%s' '%s' '%s', scale %g x %g, collision %g x %g, sound %d", unit.name.c_str(),
                model ? model->m_ModelName : "no row", look ? look->m_textureVariation[0] : "", look ? look->m_textureVariation[1] : "", look ? look->m_textureVariation[2] : "", look ? look->m_creatureModelScale : 0.0f,
                model ? model->m_modelScale : 0.0f, model ? model->m_collisionWidth : 0.0f, model ? model->m_collisionHeight : 0.0f, look && look->m_soundID ? look->m_soundID : model ? model->m_soundID : 0);
        }
    });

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

        Trace("newer models nothing of which could be drawn, whose looks went back to the 3.3.5 model: %s", Ids(CreatureTables::Last().fellBack).c_str());

        for (const Thing& unit : s_looks) {
            const CreatureDisplayInfoRec* look = g_creatureDisplayInfoDB.GetRecord(static_cast<int32_t>(unit.Get(F_UNIT_DISPLAYID)));
            const CreatureModelDataRec* model = look ? g_creatureModelDataDB.GetRecord(look->m_modelID) : nullptr;
            Trace("%s ends with the model %s, texture '%s', sound %d", unit.name.c_str(), model ? model->m_ModelName : "no row", look ? look->m_textureVariation[0] : "", look && look->m_soundID ? look->m_soundID : model ? model->m_soundID : 0);
            Check(ClientDead(unit.guid), "%s is dead", unit.name.c_str());
            guids.push_back(unit.guid);
        }

        Update().OutOfRange(guids).Send();
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_creatureLooks("creature-looks", "creatures of the looks of -displays appear, are the target, walk, carry the character and die", SceneCreatureLooks);
