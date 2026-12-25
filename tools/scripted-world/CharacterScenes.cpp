#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "engine/models/data/ModelData.h"
#include "engine/services/WorldFileNames.h"
#include "game/data/db/DBClient.h"
#include "game/data/tables/CharacterLooks.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/corpses/Corpse.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/units/Unit_C.h"
#include "game/ui/framework/GameUI.h"
#include "tools/scripted-world/Fields.h"

// "characters": players of the races and the sexes of -people stand in front of the character, a row of them, and their
// textures and meshes are written in the trace. -people <one>/<one>..., each race:sex:skin:face:hair:colour:beard:class,
// where what is left out is 0 and the class 1. -dressed 1: they wear what the character wears. -corpses 1: each has a
// corpse with the same look and the same clothes before it. -self <one>: the character has this look. -becomes <one>: half way
// through -hold, the server gives all of them the skin, the face, the hair and the beard of this look; a client takes the face
// only with a new player. -in-turn 1: the character targets each of them, half a second one after the other, and again after
// -becomes, for an addon that shows the target. -ahead, -apart, -hold: as in "creature-looks".

static ArgumentEntry s_people("people");
static ArgumentEntry s_dressed("dressed");
static ArgumentEntry s_withCorpses("corpses");
static ArgumentEntry s_self("self");
static ArgumentEntry s_becomes("becomes");
static ArgumentEntry s_inTurn("in-turn");

static const float SPOT[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static std::vector<Thing> s_persons;
static std::vector<Thing> s_corpses;

/// The words of a corpse, counted from the start of the object.
constexpr uint16_t CORPSE = OBJECT_END;
constexpr uint16_t F_CORPSE_OWNER = CORPSE + CGCorpseData::CORPSE_FIELD_OWNER;
constexpr uint16_t F_CORPSE_DISPLAY = CORPSE + CGCorpseData::CORPSE_FIELD_DISPLAY_ID;
constexpr uint16_t F_CORPSE_ITEM = CORPSE + CGCorpseData::CORPSE_FIELD_ITEM;
constexpr uint16_t F_CORPSE_BYTES_1 = CORPSE + CGCorpseData::CORPSE_FIELD_BYTES_1;
constexpr uint16_t F_CORPSE_BYTES_2 = CORPSE + CGCorpseData::CORPSE_FIELD_BYTES_2;

static Thing MakePerson(uint32_t low, const char* text, float x, float y, float facing) {
    uint32_t numbers[8] = { 1, 0, 0, 0, 0, 0, 0, 1 };

    for (uint32_t i = 0; i < 8 && *text && *text != '/'; i++) {
        char* end;
        numbers[i] = static_cast<uint32_t>(strtoul(text, &end, 10));
        text = *end == ':' ? end + 1 : end;
    }

    const auto [race, sex, skin, face, hair, color, beard, classId] = numbers;
    char name[32];
    snprintf(name, sizeof(name), "%s%u", sex ? "Female" : "Male", race);
    Thing person = MakePlayer(low, name, x, y, SPOT[2], facing);
    const ChrRacesRec* rec = g_chrRacesDB.GetRecord(static_cast<int32_t>(race));
    const uint32_t display = !rec ? 49 : static_cast<uint32_t>(sex ? rec->m_FemaleDisplayId : rec->m_MaleDisplayId);
    person.Set(F_UNIT_DISPLAYID, display).Set(F_UNIT_NATIVEDISPLAYID, display);
    person.SetBytes(F_UNIT_BYTES_0, static_cast<uint8_t>(race), static_cast<uint8_t>(classId), static_cast<uint8_t>(sex), 1);
    person.SetBytes(F_PLAYER_BYTES, static_cast<uint8_t>(skin), static_cast<uint8_t>(face), static_cast<uint8_t>(hair), static_cast<uint8_t>(color));
    person.SetBytes(F_PLAYER_BYTES_2, static_cast<uint8_t>(beard), 0, 0, 2);
    person.SetBytes(F_PLAYER_BYTES_3, static_cast<uint8_t>(sex), 0, 0, 0);
    PlayerName& entry = g_server.names[person.guid];
    entry.race = static_cast<uint8_t>(race);
    entry.sex = static_cast<uint8_t>(sex);
    entry.classId = static_cast<uint8_t>(classId);

    if (atoi(Option("dressed", "0"))) {
        for (uint16_t slot = 0; slot < 19; slot++) {
            person.Set(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot, g_server.player.Get(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot));
        }
    }

    return person;
}

static Thing MakeCorpse(uint32_t low, const Thing& person, float x, float y) {
    Thing corpse;
    corpse.guid = 0xF101000000000000ull | low;
    corpse.typeId = ID_CORPSE;
    corpse.name = "Corpse of " + person.name;
    corpse.place = person.place;
    corpse.place.x = x;
    corpse.place.y = y;
    corpse.SetGuid(F_GUID, corpse.guid).Set(F_TYPE, HEIR_TYPE_CORPSE).SetFloat(F_SCALE, 1.0f);
    corpse.SetGuid(F_CORPSE_OWNER, person.guid).Set(F_CORPSE_DISPLAY, person.Get(F_UNIT_DISPLAYID));
    const uint32_t body = person.Get(F_UNIT_BYTES_0), look = person.Get(F_PLAYER_BYTES);
    corpse.SetBytes(F_CORPSE_BYTES_1, 0, body & 0xFF, (body >> 16) & 0xFF, look & 0xFF);
    corpse.SetBytes(F_CORPSE_BYTES_2, (look >> 8) & 0xFF, (look >> 16) & 0xFF, (look >> 24) & 0xFF, person.Get(F_PLAYER_BYTES_2) & 0xFF);

    for (uint16_t slot = 0; slot < 19; slot++) {
        const auto item = g_server.items.find(person.Get(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot));

        if (item != g_server.items.end()) {
            corpse.Set(F_CORPSE_ITEM + slot, item->second.displayId | item->second.inventoryType << 24);
        }
    }

    return corpse;
}

static const CCharacterComponent* ComponentOf(uint64_t guid) {
    const CGUnit_C* unit = static_cast<const CGUnit_C*>(ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_UNIT, __FILE__, __LINE__));
    return unit ? unit->m_appearance->m_characterComponent : nullptr;
}

static bool IsDressed(const Thing& person) {
    const CCharacterComponent* component = ComponentOf(person.guid);
    return component && component->GetBaseTexture() && !(component->m_flags & CCharacterComponent::FLAGS::TEXTURES_AND_GEOSETS_DIRTY);
}

/// The meshes a model shows.
static std::string MeshesOf(const CM2Model& model) {
    std::string text;
    const auto sections = model.m_shared->GetSkin()->sections;

    for (uint32_t i = 0; i < sections.size(); i++) {
        if (model.m_skinSections[i]) {
            text += (text.empty() ? "" : " ") + std::to_string(sections[i].id);
        }
    }

    return text;
}

/// The files that pose the bones of its face.
static std::string BoneSetsOf(const CCharacterComponent& component) {
    uint32_t version;
    const CharacterParts* parts = component.GetParts(version);
    std::string text;

    for (const uint32_t file : parts ? parts->boneSets : std::vector<uint32_t>()) {
        char name[260];
        WorldFileNames::Find(file, "bone", name, sizeof(name));
        text += std::string(" ") + name;
    }

    return text.empty() ? " none" : text;
}

/// Gives a person the look of another: with its race, its sex and its class, or without them.
static void TakeLook(Thing& person, const Thing& other, bool all) {
    person.Set(F_PLAYER_BYTES, other.Get(F_PLAYER_BYTES)).Set(F_PLAYER_BYTES_2, other.Get(F_PLAYER_BYTES_2));

    if (all) {
        for (const uint16_t field : { F_UNIT_BYTES_0, F_UNIT_DISPLAYID, F_UNIT_NATIVEDISPLAYID, F_PLAYER_BYTES_3 }) {
            person.Set(field, other.Get(field));
        }
    }
}

/// The character targets each of the people of -people.
static void TargetInTurn(Script& script) {
    if (!atoi(Option("in-turn", "0"))) {
        return;
    }

    const std::string people = Option("people", "1:0/1:1");

    for (size_t i = 0; i < 1 + static_cast<size_t>(std::count(people.begin(), people.end(), '/')); i++) {
        script.After(500, "one of them is the target", [i] {
            CGGameUI::Target(WOWGUID{ s_persons[i].guid });
        });
    }
}

static void SceneCharacters(Script& script) {
    BuildPlayer(0, 1519, SPOT[0], SPOT[1], SPOT[2], SPOT[3]);

    if (const char* self = Option("self", nullptr)) {
        TakeLook(g_server.player, MakePerson(699, self, SPOT[0], SPOT[1], SPOT[3]), true);
    }

    StepsEnterWorld(script);
    script.After(500, "people stand in front of the character", [] {
        std::vector<const char*> texts;

        for (const char* at = Option("people", "1:0/1:1"); at; at = strchr(at, '/')) {
            at += *at == '/' ? 1 : 0;
            texts.push_back(at);
        }

        Update update;
        const float ahead[2] = { std::cos(SPOT[3]), std::sin(SPOT[3]) };
        const float distance = static_cast<float>(atof(Option("ahead", "4")));

        for (size_t i = 0; i < texts.size(); i++) {
            const float side = (static_cast<float>(i) - static_cast<float>(texts.size() - 1) * 0.5f) * static_cast<float>(atof(Option("apart", "1.5")));
            const auto at = [&](float far) { return std::pair(SPOT[0] + ahead[0] * far - ahead[1] * side, SPOT[1] + ahead[1] * far + ahead[0] * side); };
            const auto [x, y] = at(distance);
            s_persons.push_back(MakePerson(700 + static_cast<uint32_t>(i), texts[i], x, y, SPOT[3] + 3.14159f));
            update.Create(s_persons.back());

            if (atoi(Option("corpses", "0"))) {
                const auto [corpseX, corpseY] = at(distance - 2.0f);
                s_corpses.push_back(MakeCorpse(800 + static_cast<uint32_t>(i), s_persons.back(), corpseX, corpseY));
                update.Create(s_corpses.back());
            }
        }

        update.Send();
    });
    script.When("they are there, with their textures", [] { return std::all_of(s_persons.begin(), s_persons.end(), IsDressed); }, 60000, [] {
        for (const Thing& person : s_persons) {
            const CCharacterComponent* component = ComponentOf(person.guid);
            const CreatureLook look = CreatureLooks::Find(static_cast<int32_t>(person.Get(F_UNIT_DISPLAYID)));
            Check(look && ClientModelDisplay(person.guid) == look.display->id, "%s has the look its id means: %u", person.name.c_str(), look ? look.display->id : 0);
            Trace("%s: a model of the %s file, %s; meshes %s", person.name.c_str(), look && CreatureLooks::IsNewer(*look.model) ? "newer" : "3.3.5", ClientModelFile(person.guid).c_str(), MeshesOf(*component->m_data.model2).c_str());
            Trace("%s: bone sets%s", person.name.c_str(), BoneSetsOf(*component).c_str());
        }

        for (const Thing& corpse : s_corpses) {
            Check(HasObject(corpse.guid), "%s is there", corpse.name.c_str());
        }
    });
    TargetInTurn(script);
    const uint32_t hold = static_cast<uint32_t>(atoi(Option("hold", "6000")));

    if (Option("becomes", nullptr)) {
        script.After(hold / 2, "they take another look", [] {
            const Thing other = MakePerson(698, Option("becomes", ""), SPOT[0], SPOT[1], SPOT[3]);
            Update update;

            for (Thing& person : s_persons) {
                TakeLook(person, other, false);
                update.Values(person, { F_PLAYER_BYTES, F_PLAYER_BYTES_2 });
            }

            update.Send();
        });
        script.After(500, "they have it", [] {
            for (const Thing& person : s_persons) {
                Trace("%s: bone sets%s", person.name.c_str(), BoneSetsOf(*ComponentOf(person.guid)).c_str());
            }
        });
        TargetInTurn(script);
    }

    script.After(Option("becomes", nullptr) ? hold - hold / 2 : hold, "they go", [] {
        std::vector<uint64_t> guids;

        for (const std::vector<Thing>* things : { &s_persons, &s_corpses }) {
            for (const Thing& thing : *things) {
                guids.push_back(thing.guid);
            }
        }

        Update().OutOfRange(guids).Send();
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_characters("characters", "players of the races, the sexes and the looks of -people appear, and their corpses", SceneCharacters);
