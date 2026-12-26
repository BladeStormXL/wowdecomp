#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include "engine/base/Coordinate.h"
#include "engine/base/Status.h"
#include "engine/event/Event.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/models/ExtraModel.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/data/ModelData.h"
#include "engine/services/WorldFileNames.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ItemRec.h"
#include "game/data/db2/CharacterLooks.h"
#include "game/data/db2/ClientTables.h"
#include "game/data/db2/CreatureLooks.h"
#include "game/data/db2/ItemLooks.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/CharacterSheet.h"
#include "game/entities/corpses/Corpse.h"
#include "game/entities/corpses/Corpses.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include <cstdint>
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitState.h"
#include "game/ui/character-select/CharacterCreation.h"
#include "game/ui/character-select/CharacterSelection.h"
#include "game/ui/character-select/CharacterSelectionDisplay.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "tools/scripted-world/Fields.h"

// "characters": players of the races and the sexes of -people stand in front of the character, a row of them, and their
// textures and meshes are written in the trace. -people <one>/<one>..., each race:sex:skin:face:hair:colour:beard:class,
// where what is left out is 0 and the class 1. -dressed 1: they wear what the character wears. -corpses 1: each has a
// corpse with the same look and the same clothes before it. -self <one>: the character has this look. -becomes <one>: half way
// through -hold, the server gives all of them the skin, the face, the hair and the beard of this look; a client takes the face
// only with a new player. -in-turn 1: the character targets each of them, half a second one after the other, and again after
// -becomes, for an addon that shows the target. -wears <items>/<items>...: each of them wears these items, numbers of Item.dbc between
// commas, and one list serves for all; what it wears by the newer files is traced. -then-wears <items>/...: what the server has them
// wear half way through -hold. -turned <angle>: they turn away from the character by that much. -given <choice>/<choice>...: each
// has these choices of the newer files, those that are of its model. -dying 1: they die half way through -hold. -swimming 1: they
// swim, first on the spot, then forward in the last seconds of -hold; there is no water here and the client stops who swims
// without, so they fly, with the same sequences. -ahead, -apart, -hold: as in "creature-looks".
// -extra <model>/<model>...: each and its corpse has these extra models, each the number of a file, the sections it shows and its
// textures by kind: file:section,section:kind=file:kind=file. -extra parts: those of its look. -extra-then: half way through -hold
// they have this list instead. -point 1: the mouse goes to what stands out the most of their extra models. -emote <Emotes>: what they do all the time.
// -alone 1: they show nothing but their extra models. -abreast <n>: they stand in rows of n. -opacity <0 to 1>: half way through
// -hold they fade to it. -bodiless 1: half way through -hold the server hides their bodies. -measure <n>: how long a frame takes,
// from n of them.

static ArgumentEntry s_people("people");
static ArgumentEntry s_dressed("dressed");
static ArgumentEntry s_withCorpses("corpses");
static ArgumentEntry s_self("self");
static ArgumentEntry s_becomes("becomes");
static ArgumentEntry s_inTurn("in-turn");
static ArgumentEntry s_wears("wears");
static ArgumentEntry s_thenWears("then-wears");
static ArgumentEntry s_turned("turned");
static ArgumentEntry s_given("given");
static ArgumentEntry s_dying("dying");
static ArgumentEntry s_extra("extra");
static ArgumentEntry s_extraThen("extra-then");
static ArgumentEntry s_emote("emote");
static ArgumentEntry s_point("point");
static ArgumentEntry s_bones("bones");
static ArgumentEntry s_alone("alone");
static ArgumentEntry s_abreast("abreast");
static ArgumentEntry s_opacity("opacity");
static ArgumentEntry s_bodiless("bodiless");
static ArgumentEntry s_measure("measure");
static ArgumentEntry s_swimming("swimming");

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
    // A race that only the newer files have is shown by its look there.
    const CharacterModelRow* const newer = rec ? nullptr : CharacterLooks::Find(race, sex);
    const uint32_t display = rec ? static_cast<uint32_t>(sex ? rec->m_FemaleDisplayId : rec->m_MaleDisplayId) : newer ? newer->displayId : 49;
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
    Unit unit = Unit::Find(WOWGUID{ guid });
    return unit ? unit.State().m_appearance->m_characterComponent : nullptr;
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

/// The animation each person, and each corpse, plays.
static void TraceSequences() {
    for (const Thing& person : s_persons) {
        CM2Model& model = *ComponentOf(person.guid)->m_data.model2;
        uint32_t variation = 0;
        Trace("%s plays %u, %u of %zu sequences", person.name.c_str(), model.GetBoneSequenceId(0xFFFFFFFF), model.GetBoneSequenceAnimId(0xFFFFFFFF, &variation), model.m_shared->Model().skeleton->sequences.size());
    }

    for (const Thing& thing : s_corpses) {
        const Corpse corpse = Corpse::Find(WOWGUID{ thing.guid });
        CM2Model* model = corpse ? corpse.Object()->m_worldModel : nullptr;
        Trace("%s plays %u", thing.name.c_str(), model ? model->GetBoneSequenceId(0xFFFFFFFF) : 0);
    }
}

/// The models of -extra or -extra-then for a person.
static std::vector<ExtraModel> ExtraModelsOf(const char* option, const CCharacterComponent& component) {
    std::vector<ExtraModel> models;
    const std::string text = Option(option, "");

    if (text == "parts") {
        uint32_t version;
        const CharacterParts* const parts = component.GetParts(version);

        for (const CharacterExtraModel& one : parts ? parts->models : std::vector<CharacterExtraModel>()) {
            ExtraModel& model = models.emplace_back(ExtraModel{ one.file, one.geosets, {} });

            for (const CharacterExtraTexture& texture : one.textures) {
                model.textures.push_back({ texture.type, texture.file });
            }
        }

        return models;
    }

    for (const char* at = text.c_str(); *at;) {
        char* end;
        ExtraModel& model = models.emplace_back();
        model.file = strtoul(at, &end, 10);

        while (*end == ':' || *end == ',') {
            const uint32_t number = strtoul(end + 1, &end, 10);

            if (*end == '=') {
                char name[260];
                WorldFileNames::Find(strtoul(end + 1, &end, 10), "blp", name, sizeof(name));
                model.textures.push_back({ number, name });
            } else {
                model.sections.push_back(number);
            }
        }

        at = *end == '/' ? end + 1 : "";
    }

    return models;
}

/// The extra models a model has, by the number of their file.
static std::multimap<uint32_t, const CM2Model*> ExtraModelsOn(const CM2Model& model) {
    std::multimap<uint32_t, const CM2Model*> found;

    for (const CM2Model* child = model.m_attachList; child; child = child->m_attachNext) {
        if (child->IsExtraModel()) {
            found.emplace(child->m_onBody->model.file, child);
        }
    }

    return found;
}

/// Gives all the people and their corpses the extra models of an option.
static void GiveExtraModels(const char* option) {
    for (size_t i = 0; i < s_persons.size() + s_corpses.size(); i++) {
        const Thing& person = s_persons[i % s_persons.size()];
        const uint64_t guid = i < s_persons.size() ? person.guid : s_corpses[i - s_persons.size()].guid;
        CGObject_C* const object = ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_OBJECT, __FILE__, __LINE__);
        const CCharacterComponent* const component = ComponentOf(person.guid);
        CM2Model* const model = object ? object->GetObjectModel() : nullptr;

        if (!model || !component) {
            Check(false, "somebody to give the extra models to is there");
            continue;
        }

        const std::vector<ExtraModel> wanted = ExtraModelsOf(option, *component);
        const std::multimap<uint32_t, const CM2Model*> before = ExtraModelsOn(*model);
        model->SetExtraModels(wanted);
        const std::multimap<uint32_t, const CM2Model*> after = ExtraModelsOn(*model);
        Check(after.size() == wanted.size(), "%u extra models of %u", static_cast<uint32_t>(after.size()), static_cast<uint32_t>(wanted.size()));
        Trace("%u of them stayed", static_cast<uint32_t>(std::ranges::count_if(after, [&before](const auto& one) { return std::ranges::any_of(before, [&one](const auto& other) { return other.second == one.second; }); })));
    }
}

/// What the extra models of the people are, once they are read.
static void TraceExtraModels() {
    for (const Thing& person : s_persons) {
        const CM2Model& body = *ComponentOf(person.guid)->m_data.model2;

        for (const auto& [file, model] : ExtraModelsOn(body)) {
            const bool ready = (model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) && model->m_onBody->bones;
            Check(ready, "the extra model %s is read, and has its bones", model->m_shared->m_fileName);

            if (!ready) {
                continue;
            }

            std::string all;
            std::string kinds;

            for (const ModelSection& section : model->m_shared->GetSkin()->sections) {
                all += " " + std::to_string(section.id);
            }

            for (size_t i = 0; i < model->m_shared->Model().textures.size(); i++) {
                kinds += " " + std::to_string(model->m_shared->Model().textures[i].kind) + (!model->m_textures[i] ? " (none)" : model->m_textures[i] == model->m_shared->m_textures[i] ? " (the one of a model that is given none)" : "");
            }

            const std::vector<uint16_t>& bones = model->m_onBody->bones->ofBody;
            const ModelBones& own = model->m_shared->Model().skeleton->bones;
            const ModelBones& ofBody = body.m_shared->Model().skeleton->bones;
            uint32_t apart = 0;

            for (size_t i = 0; i < bones.size(); i++) {
                const bool isNamesake = bones[i] != ExtraModelBones::BODY && own.nameHash[i] == ofBody.nameHash[bones[i]] && std::memcmp(&model->m_boneMatrices[i], &body.m_boneMatrices[bones[i]], sizeof(C44Matrix)) == 0;
                apart += !isNamesake;

                if (Option("bones", nullptr)) {
                    Trace("bone %zu of %08X, of the body %u of %08X, %s", i, own.nameHash[i], bones[i], ofBody.nameHash[bones[i]], isNamesake ? "together" : "APART");
                }
            }

            Check(!apart, "%u bones are not where the one with their name is", apart);
            Trace("%s: meshes %s of%s; textures of kinds%s; %zu bones, %zu follow the body itself%s; %s", model->m_shared->m_fileName, MeshesOf(*model).c_str(), all.c_str(), kinds.c_str(), bones.size(), static_cast<size_t>(std::ranges::count(bones, ExtraModelBones::BODY)), model->m_onBody->bones->isSameOrder ? ", in the order of the body" : "",
                model->m_bonePlace.first == body.m_bonePlace.first ? "drawn with the bones of the body" : "with bones of its own");
        }
    }
}

/// The mouse goes to the triangle of a model that is the farthest from the middle of those it shows.
static void PointAt(const CM2Model& model) {
    const std::span<const ModelVertex> vertices = model.m_shared->GetGeometry()->Vertices();
    const std::span<const uint16_t> indices = model.m_shared->GetGeometry()->Indices();
    const std::span<const ModelSection> sections = model.m_shared->GetSkin()->sections;
    std::vector<C3Vector> places;
    C3Vector middle(0.0f, 0.0f, 0.0f);

    for (size_t i = 0; i < sections.size(); i++) {
        for (uint32_t j = 0; model.m_skinSections[i] && j + 2 < sections[i].indexCount; j += 3) {
            C3Vector place(0.0f, 0.0f, 0.0f);

            for (uint32_t k = 0; k < 3; k++) {
                const ModelVertex& vertex = vertices[indices[sections[i].firstIndex + j + k]];

                for (uint32_t one = 0; one < 4; one++) {
                    place = place + vertex.position * model.m_boneMatrices[vertex.bones[one]] * model.m_scene->m_viewInv * (static_cast<float>(vertex.weights[one]) / (3.0f * 255.0f));
                }
            }

            places.push_back(place);
            middle = middle + place;
        }
    }

    if (places.empty()) {
        Check(false, "the model shows something to point at");
        return;
    }

    middle = middle * (1.0f / static_cast<float>(places.size()));
    const auto distance = [&middle](const C3Vector& place) { return std::hypot(place.x - middle.x, place.y - middle.y, place.z - middle.z); };
    const C3Vector place = *std::ranges::max_element(places, {}, distance);
    C3Vector screen(0.0f, 0.0f, 0.0f);
    uint32_t bounds = 0;
    Check(CGWorldFrame::GetActive()->GetScreenCoordinates(place, &screen, &bounds), "it is on the screen");
    EVENT_DATA_MOUSE data = {};
    data.mode = MOUSE_MODE_NORMAL;
    data.button = MOUSE_BUTTON_NONE;
    DDCToNDC(screen.x, screen.y, &data.x, &data.y);
    data.time = ClockNow();
    EventQueuePost(nullptr, EVENT_ID_MOUSEMOVE, &data, sizeof(data));
}

/// The server says that they all fly: on the spot, or forward.
static void Fly(uint16_t opcode, uint32_t flags) {
    for (const Thing& person : s_persons) {
        Out out;
        out.Packed(person.guid).U32(MOVEMENTFLAG_CAN_FLY | MOVEMENTFLAG_FLYING | flags).U16(0).U32(ClockNow());
        out.F32(person.place.x).F32(person.place.y).F32(person.place.z + 1.0f).F32(person.place.facing);
        // The pitch, and the time of a fall.
        out.F32(0.0f).U32(0).Send(opcode);
    }
}

/// Whether each of them plays this sequence.
static void CheckSequence(uint32_t id, const char* what) {
    for (const Thing& person : s_persons) {
        const uint32_t played = ComponentOf(person.guid)->m_data.model2->GetBoneSequenceId(0xFFFFFFFF);
        Check(played == id, "%s %s: plays %u, %u is wanted", person.name.c_str(), what, played, id);
    }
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

/// Dresses a person with a list of items of an option, the list of its place among the people or the last one.
static void Wear(Thing& person, const char* lists, size_t place) {
    for (const char* next = strchr(lists, '/'); place && next; next = strchr(lists, '/'), place--) {
        lists = next + 1;
    }

    // The place each type of item has on the body, from the head to the back and to the tabard.
    static constexpr struct {
        INVENTORY_TYPES type;
        uint16_t slot;
    } PLACES[] = {
        { INVTYPE_HEAD, 0 }, { INVTYPE_SHOULDERS, 2 }, { INVTYPE_BODY, 3 }, { INVTYPE_CHEST, 4 }, { INVTYPE_ROBE, 4 }, { INVTYPE_WAIST, 5 }, { INVTYPE_LEGS, 6 }, { INVTYPE_FEET, 7 }, { INVTYPE_WRISTS, 8 }, { INVTYPE_HANDS, 9 }, { INVTYPE_CLOAK, 14 }, { INVTYPE_TABARD, 18 },
    };

    for (uint16_t slot = 0; slot < 19; slot++) {
        person.Set(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot, 0);
    }

    while (*lists && *lists != '/') {
        char* end;
        const int32_t entry = static_cast<int32_t>(strtol(lists, &end, 10));
        const ItemRec* item = g_itemDB.GetRecord(entry);
        const auto at = std::ranges::find_if(PLACES, [item](const auto& one) { return item && one.type == item->m_inventoryType; });
        Check(at != std::end(PLACES), "the item %d can be worn", entry);

        if (at != std::end(PLACES)) {
            person.Set(F_PLAYER_VISIBLE_ITEM_1 + 2 * at->slot, static_cast<uint32_t>(entry));
            ItemTemplate& known = g_server.items[static_cast<uint32_t>(entry)];
            known.name = "Item " + std::to_string(entry);
            known.itemClass = static_cast<uint32_t>(item->m_classID);
            known.subClass = static_cast<uint32_t>(item->m_subclassID);
            known.displayId = static_cast<uint32_t>(item->m_displayInfoID);
            known.inventoryType = static_cast<uint32_t>(item->m_inventoryType);
        }

        lists = *end == ',' ? end + 1 : end;

        if (end == lists && *end != '/') {
            break;
        }
    }
}

/// Traces what a character wears: the newer look of each item it has one for, the models at its points and those that move with its bones.
static void TraceWorn(const char* name, const CCharacterComponent& component) {
    const CharacterPreferences& who = component.m_data.preferences;
    std::string newer;
    uint32_t helmets = 0, shoulders = 0;

    for (int32_t slot = 0; slot < NUM_ITEM_SLOT; slot++) {
        const uint32_t display = component.GetItemDisplay(static_cast<ITEM_SLOT>(slot));

        if (const ItemLook* look = component.GetNewerModel() ? ItemLooks::Of(display, who.m_raceID, who.m_sexID, who.m_classId) : nullptr) {
            newer += " " + std::to_string(slot) + ":" + std::to_string(display) + ">" + std::to_string(look->row->id) + "(" + std::to_string(std::ranges::count_if(look->sections, [](const std::string& path) { return !path.empty(); })) + ")";
            const uint32_t points = static_cast<uint32_t>(std::ranges::count_if(look->models, [](const ItemModel& model) { return !model.isPiece; }));
            helmets += slot == ITEMSLOT_HEAD ? std::min(points, 1u) : 0;
            shoulders += slot == ITEMSLOT_SHOULDER ? points : 0;
        } else if (display) {
            newer += " " + std::to_string(slot) + ":" + std::to_string(display);
        }
    }

    Trace("%s: wears%s", name, newer.c_str());
    uint32_t foundHelmets = 0, foundShoulders = 0;

    for (const CM2Model* model = component.m_data.model2->m_attachList; model; model = model->m_attachNext) {
        const char* file = model->m_shared->m_fileName;
        Trace("%s: at %u %s; meshes %s", name, model->m_attachmentId, file, MeshesOf(*model).c_str());
        // What only the 3.3.5 files name may be missing from them too.
        const bool isNewer = (model->m_attachmentId == ATTACH_HELM && helmets) || (model->m_attachmentId != ATTACH_HELM && shoulders);
        Check(!isNewer || !SStrStrI(file, "ErrorCube"), "%s wears no model that is missing", name);
        foundHelmets += model->m_attachmentId == ATTACH_HELM;
        foundShoulders += model->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_SHOULDERL || model->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_SHOULDERR;
    }

    Check(foundHelmets >= helmets && foundShoulders >= shoulders && foundHelmets <= 1 && foundShoulders <= 2, "%s has one helmet and its shoulders: %u, %u", name, foundHelmets, foundShoulders);
    uint32_t version;
    const CharacterParts* parts = component.GetParts(version);

    for (const CharacterExtraModel& model : parts ? parts->models : std::vector<CharacterExtraModel>()) {
        char file[260];
        std::string meshes;
        WorldFileNames::Find(model.file, "m2", file, sizeof(file));

        for (const uint32_t mesh : model.geosets) {
            meshes += " " + std::to_string(mesh);
        }

        Trace("%s: moves with it %s; meshes%s", name, file, meshes.c_str());
    }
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

/// The choices of -given.
static std::vector<GivenChoice> GivenChoices() {
    std::vector<GivenChoice> given;

    for (const char* choice = Option("given", nullptr); choice; choice = strchr(choice, '/')) {
        choice += *choice == '/' ? 1 : 0;
        given.push_back({ 0, static_cast<uint32_t>(strtoul(choice, nullptr, 10)) });
    }

    return given;
}

/// Counts the time of the frames of -measure: all of it, that of the main thread on the processor, and that of the card.
static void MeasureFrames(Script& script) {
    struct Times {
        std::chrono::steady_clock::time_point start;
        double startOfThread = 0.0;
        double card = 0.0;
        uint64_t draws = 0;
        uint32_t frames = 0;
    };

    const auto ofThread = [] {
        FILETIME made, ended, kernel, user;
        GetThreadTimes(GetCurrentThread(), &made, &ended, &kernel, &user);
        const auto ms = [](const FILETIME& time) { return static_cast<double>(static_cast<uint64_t>(time.dwHighDateTime) << 32 | time.dwLowDateTime) / 10000.0; };
        return ms(kernel) + ms(user);
    };
    const auto times = std::make_shared<Times>();
    script.After(2000, "their frames are counted", [times, ofThread] {
        times->start = std::chrono::steady_clock::now();
        times->startOfThread = ofThread();
    });
    script.When("enough of them", [times] {
#ifdef WOWDECOMP_DEBUG_FEATURES
        times->card += GxPerfCounter(GxPerf_GpuMicroseconds) / 1000.0;
        times->draws += GxPerfCounter(GxPerf_Batches);
#endif
        return ++times->frames >= static_cast<uint32_t>(atoi(Option("measure", "1")));
    }, 600000, [times, ofThread] {
        const double all = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - times->start).count();
        Trace("%u frames of %zu people: %.3f ms each, the main thread at work %.3f, the card %.3f, %llu draws", times->frames, s_persons.size(), all / times->frames, (ofThread() - times->startOfThread) / times->frames, times->card / times->frames, static_cast<unsigned long long>(times->draws / times->frames));
    });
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

        const float apart = static_cast<float>(atof(Option("apart", "1.5")));
        const size_t abreast = Option("abreast", nullptr) ? std::max(atoi(Option("abreast", "1")), 1) : texts.size();

        for (size_t i = 0; i < texts.size(); i++) {
            const float side = (static_cast<float>(i % abreast) - static_cast<float>(abreast - 1) * 0.5f) * apart;
            const auto at = [&](float far) { return std::pair(SPOT[0] + ahead[0] * far - ahead[1] * side, SPOT[1] + ahead[1] * far + ahead[0] * side); };
            const auto [x, y] = at(distance + static_cast<float>(i / abreast) * apart);
            s_persons.push_back(MakePerson(700 + static_cast<uint32_t>(i), texts[i], x, y, SPOT[3] + 3.14159f + static_cast<float>(atof(Option("turned", "0")))));
            s_persons.back().Set(F_UNIT_NPC_EMOTESTATE, static_cast<uint32_t>(atoi(Option("emote", "0"))));

            if (const char* items = Option("wears", nullptr)) {
                Wear(s_persons.back(), items, i);
            }

            update.Create(s_persons.back());
            if (const std::vector<GivenChoice> given = GivenChoices(); !given.empty()) {
                CharacterChoices::Set(s_persons.back().guid, given.data(), static_cast<uint32_t>(given.size()));
            }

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

            if (Option("wears", nullptr)) {
                TraceWorn(person.name.c_str(), *component);
            }
        }

        for (const Thing& corpse : s_corpses) {
            Check(HasObject(corpse.guid), "%s is there", corpse.name.c_str());
        }

        TraceSequences();
    });

    if (Option("extra", nullptr)) {
        script.After(100, "they take extra models", [] {
            GiveExtraModels("extra");

            for (size_t i = 0; atoi(Option("alone", "0")) && i < s_persons.size(); i++) {
                ComponentOf(s_persons[i].guid)->m_data.model2->SetGeometryVisible(0, UINT32_MAX, 0);
            }
        });
        script.After(1500, "they have them", TraceExtraModels);

        for (size_t i = 0; atoi(Option("point", "0")) && i < 1 + static_cast<size_t>(std::ranges::count(std::string(Option("people", "1:0/1:1")), '/')); i++) {
            const auto first = [i] { return ExtraModelsOn(*ComponentOf(s_persons[i].guid)->m_data.model2).begin()->second; };
            const auto shown = std::make_shared<std::vector<uint32_t>>();
            script.After(100, "the mouse goes to an extra model of a body that shows nothing itself", [i, first, shown] {
                CM2Model& body = *ComponentOf(s_persons[i].guid)->m_data.model2;
                const std::span<const ModelSection> sections = body.m_shared->GetSkin()->sections;

                for (size_t one = 0; one < sections.size(); one++) {
                    if (body.m_skinSections[one]) {
                        shown->push_back(sections[one].id);
                    }
                }

                body.SetGeometryVisible(0, UINT32_MAX, 0);
                PointAt(*first());
            });
            script.After(300, "the mouse is over it", [i, shown] {
                Check(CGWorldFrame::GetActive()->m_hitGuid == WOWGUID{ s_persons[i].guid }, "the mouse is over %s by its extra model", s_persons[i].name.c_str());

                for (const uint32_t section : *shown) {
                    ComponentOf(s_persons[i].guid)->m_data.model2->SetGeometryVisible(section, section, 1);
                }
            });
        }
    }

    if (Option("measure", nullptr)) {
        MeasureFrames(script);
    }

    TargetInTurn(script);
    const uint32_t hold = static_cast<uint32_t>(atoi(Option("hold", "6000")));

    if (Option("opacity", nullptr)) {
        script.After(hold / 2, "they fade", [] {
            for (const Thing& person : s_persons) {
                ClntObjMgrObjectPtr(WOWGUID{ person.guid }, TYPE_OBJECT, __FILE__, __LINE__)->DoFade(static_cast<float>(atof(Option("opacity", "1"))), 1000);
            }
        });
    }

    if (atoi(Option("bodiless", "0"))) {
        script.After(hold / 2, "their bodies are hidden", [] {
            constexpr uint16_t FLAGS = F_UNIT + CGUnitData::UNIT_FIELD_FLAGS_2;
            Update update;

            for (Thing& person : s_persons) {
                person.Set(FLAGS, UNIT_FLAGS2::UNIT_FLAG2_HIDE_BODY);
                update.Values(person, { FLAGS });
            }

            update.Send();
        });
    }

    if (Option("extra-then", nullptr)) {
        script.After(hold / 2, "they take other extra models", [] { GiveExtraModels("extra-then"); });
        script.After(500, "they have those", TraceExtraModels);
        TargetInTurn(script);
    }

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

    if (Option("then-wears", nullptr)) {
        script.After(hold / 2, "they change what they wear", [] {
            Update update;

            for (size_t i = 0; i < s_persons.size(); i++) {
                std::map<uint16_t, uint32_t> fields;
                Wear(s_persons[i], Option("then-wears", ""), i);

                for (uint16_t slot = 0; slot < 19; slot++) {
                    const uint16_t field = static_cast<uint16_t>(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot);
                    fields[field] = s_persons[i].Get(field);
                }

                update.Values(s_persons[i].guid, fields);
            }

            update.Send();
        });
        // The first frames after the message still show the look before.
        script.After(500, "the change was seen", [] {});
        script.When("they wear it", [] { return std::ranges::all_of(s_persons, IsDressed); }, 30000, [] {
            for (const Thing& person : s_persons) {
                const CCharacterComponent* component = ComponentOf(person.guid);
                Trace("%s: meshes %s", person.name.c_str(), MeshesOf(*component->m_data.model2).c_str());
                TraceWorn(person.name.c_str(), *component);
            }
        });
    }

    if (atoi(Option("swimming", "0"))) {
        script.After(0, "they swim on the spot", [] { Fly(MSG_MOVE_HEARTBEAT, 0); });
        script.After(hold - 1500, "they still do", [] {
            TraceSequences();
            CheckSequence(ANIM_SWIM_IDLE, "swims on the spot");
            Fly(MSG_MOVE_START_FORWARD, MOVEMENTFLAG_FORWARD);
        });
        script.After(1000, "they swim forward", [] {
            TraceSequences();
            CheckSequence(ANIM_SWIM, "swims forward");
        });
    }

    const bool dying = atoi(Option("dying", "0"));

    if (dying) {
        script.After(hold / 2, "they die", [] {
            Update update;

            for (Thing& person : s_persons) {
                person.Set(F_UNIT_HEALTH, 0);
                update.Values(person, { F_UNIT_HEALTH });
            }

            update.Send();
        });
        script.After(500, "they fall", [] { TraceSequences(); });
        script.After(3500, "they lie", [] { TraceSequences(); });
    }

    script.After(Option("becomes", nullptr) || Option("then-wears", nullptr) || dying ? hold - hold / 2 : hold, "they go", [] {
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

// ---- "character-choices"

namespace {

using CharacterChoices::CREATION;

// Choices of the newer files that no five numbers give: an orc that stands upright, and one that does not.
constexpr uint32_t POSTURE = 24;
constexpr uint32_t HUNCHED = 438;
constexpr uint32_t UPRIGHT = 439;
// A dead with a mottled skin, one with another, and a face only that other one may have.
constexpr uint32_t DEAD_SKIN = 567;
constexpr uint32_t OTHER_SKIN = 6527;
constexpr uint32_t MOTTLED = 6528;
constexpr uint32_t FACE_OF_OTHER_SKIN = 50245;
// Eyes that do not glow: their texture is put together, and the mesh of what they reflect is shown.
constexpr uint32_t DULL_EYES = 45121;
// A face of the orcs that only a death knight may have.
constexpr uint32_t FACE_OF_DEATH_KNIGHT = 393;
// The texture of the eyes of a model.
constexpr uint32_t EYES = 19;

constexpr const char* ORC = "orcmale_hd";
constexpr const char* UPRIGHT_ORC = "orcmaleupright";

Thing s_dead;
Thing s_orc;
Thing s_orcCorpse;
Thing s_knight;
Thing s_knightCorpse;
std::vector<std::pair<uint64_t, uint32_t>> s_told;
bool s_setting = false;

void Told(uint64_t subject, uint32_t revision) {
    Check(!s_setting, "nothing is told from inside a set");
    Trace("told: %llX shows %u", static_cast<unsigned long long>(subject), revision);
    s_told.emplace_back(subject, revision);
}

uint32_t SetChoices(uint64_t subject, const std::vector<GivenChoice>& choices) {
    s_setting = true;
    const uint32_t revision = CharacterChoices::Set(subject, choices.data(), static_cast<uint32_t>(choices.size()));
    s_setting = false;
    return revision;
}

std::string FatesOf(uint64_t subject) {
    ChoiceFate fates[CharacterChoices::LONGEST];
    const uint32_t count = CharacterChoices::List(subject, nullptr, fates, CharacterChoices::LONGEST);
    std::string text;

    for (uint32_t i = 0; i < count; i++) {
        text += (i ? " " : "") + std::to_string(static_cast<uint32_t>(fates[i]));
    }

    return text;
}

void CheckFates(uint64_t subject, const char* expected) {
    const std::string fates = FatesOf(subject);
    Check(fates == expected, "the fates are %s: %s", expected, fates.c_str());
}

/// Whether the character of a subject shows its last list whole, with a model of this name.
bool Shows(uint64_t subject, const CCharacterComponent* component, const char* model) {
    const CharacterChoices::State state = CharacterChoices::Read(subject);
    const bool dressed = component && component->m_data.model2 && !(component->m_flags & CCharacterComponent::FLAGS::TEXTURES_AND_GEOSETS_DIRTY);

    if (component && component->m_data.model2) {
        static std::map<uint64_t, std::string> s_seen;
        char text[400];
        snprintf(text, sizeof(text), "%llX: flags %X, shown %u of %u, %s", static_cast<unsigned long long>(subject), component->m_flags, state.shownRevision, state.revision, component->m_data.model2->m_shared->m_fileName);

        if (s_seen[subject] != text) {
            s_seen[subject] = text;
            Log("%s", text);
        }
    }

    return dressed && state.isNewer && state.shownRevision == state.revision && strstr(component->m_data.model2->m_shared->m_fileName, model);
}

const CCharacterComponent* SelectedComponent() {
    return CCharacterSelection::s_selectionIndex < 0 || CCharacterSelection::s_characterList.Count() == 0 ? nullptr : CCharacterSelection::s_characterList[CCharacterSelection::s_selectionIndex].m_component;
}

void TraceLook(uint64_t subject, const CCharacterComponent* component) {
    const CharacterChoices::State state = CharacterChoices::Read(subject);
    GivenChoice look[64];
    const uint32_t count = std::min(CharacterChoices::Look(subject, look, 64), 64u);
    std::string text;

    for (uint32_t i = 0; i < count; i++) {
        text += " " + std::to_string(look[i].option) + ":" + std::to_string(look[i].choice);
    }

    Trace("%llX: model %u, race %u, sex %u, class %u, %u of %u kept; look%s; meshes %s", static_cast<unsigned long long>(subject), state.modelId, state.raceId, state.sexId, state.classId, state.keptCount, state.setCount, text.c_str(), MeshesOf(*component->m_data.model2).c_str());
}

/// The texture a model wears for one of its own kinds.
const CGxTex* Worn(const CCharacterComponent& component, uint32_t kind) {
    const CM2Model& model = *component.m_data.model2;
    const auto textures = model.m_shared->Model().textures;

    for (size_t i = 0; i < textures.size(); i++) {
        if (textures[i].kind == kind && model.m_textures[i]) {
            return TextureGetGxTex(model.m_textures[i], 0, nullptr);
        }
    }

    return nullptr;
}

/// Whether the eyes of a character are put together, and not a file as it is.
bool HasMadeEyes(const CCharacterComponent& component) {
    const CGxTex *eyes = Worn(component, EYES), *skin = Worn(component, M2TEX_SKIN);
    return eyes && skin && eyes->m_userFunc == skin->m_userFunc;
}

/// The frame a skin was given its pixels at.
int32_t SkinFrame(const CCharacterComponent* component) {
    const CGxTex* skin = component && component->GetBaseTexture() ? TextureGetGxTex(component->GetBaseTexture(), 0, nullptr) : nullptr;
    return skin ? skin->m_writtenFrame : -1;
}

/// The two looks the dead goes to and from: in one its eyes are a file, in the other they are put together.
const std::vector<GivenChoice> LOOK_A = { { 0, MOTTLED } };
const std::vector<GivenChoice> LOOK_B = { { DEAD_SKIN, OTHER_SKIN }, { 0, FACE_OF_OTHER_SKIN }, { 0, DULL_EYES } };
constexpr uint32_t HAIR_COLOR_A = 4;
constexpr uint32_t HAIR_COLOR_B = 2;

/// What the test of a change keeps: the pictures of the next skin, and textures that are read before those of the change.
std::vector<std::shared_ptr<CharacterPicture>> s_skinPictures;
std::vector<HTEXTURE> s_before;
int32_t s_skinFrame = 0;
bool s_skinWasFirst = false;

/// Gives the dead a look and a colour of hair. The pictures of its new skin are read already, and what else the look needs has to
/// wait for many others: a skin that is shown as soon as it is made is then seen on the old look.
void Become(const std::vector<GivenChoice>& choices, uint32_t hairColor) {
    CCharacterComponent* component = Unit::Find(WOWGUID{ s_dead.guid }).State().m_appearance->m_characterComponent;
    CharacterValues values = CharacterChoices::ValuesOf(component->m_data.preferences);
    values.hairColor = hairColor;
    const CharacterLook look = CharacterLooks::Choose(*component->GetNewerModel(), values, choices);

    for (const CharacterTexture& texture : look.textures) {
        for (const CharacterLayer& layer : texture.layers) {
            if (texture.type == M2TEX_SKIN) {
                s_skinPictures.push_back(CharacterPicture::Of(layer.file));
                s_skinPictures.back()->IsReady(true);
            }
        }
    }

    static size_t s_next = 0;
    const std::span<const TextureFileRow> files = g_textureFileTable.Rows();

    for (uint32_t opened = 0; opened < 1200 && s_next < files.size(); s_next += 7) {
        char path[260];

        if (WorldFileNames::Find(files[s_next].id, "blp", path, sizeof(path))) {
            CStatus status;
            const CGxTexFlags flags(GxTex_LinearMipLinear, 1, 1, 0, 0, 0, 1);

            if (HTEXTURE texture = TextureCreate(path, flags, &status, 0)) {
                s_before.push_back(texture);
                opened++;
            }
        }
    }

    s_skinFrame = SkinFrame(component);
    s_skinWasFirst = false;
    component->SetHairColor(static_cast<int32_t>(hairColor), true, nullptr);
    SetChoices(s_dead.guid, choices);
}

/// Whether the dead shows its last look whole. Asked at each frame, it sees a skin that changes before the rest.
bool HasBecome() {
    const CCharacterComponent* component = ComponentOf(s_dead.guid);
    const bool whole = Shows(s_dead.guid, component, "scourgemale_hd");
    s_skinWasFirst |= !whole && SkinFrame(component) != s_skinFrame;
    return whole;
}

void CheckBecome(bool madeEyes) {
    const CCharacterComponent* component = ComponentOf(s_dead.guid);
    TraceLook(s_dead.guid, component);
    Check(!s_skinWasFirst, "the skin changed with the rest of the look, not before");
    Check(SkinFrame(component) != s_skinFrame, "the skin changed");
    Check(HasMadeEyes(*component) == madeEyes, "the eyes are %s", madeEyes ? "put together" : "a file as it is");
    s_skinPictures.clear();

    for (const HTEXTURE texture : s_before) {
        TextureClose(texture);
    }

    s_before.clear();
}

/// How many times the interface was told that the model of the target changed.
int32_t ModelsTold() {
    std::string count;
    return LuaGlobal("ScriptedModelsTold", count) ? atoi(count.c_str()) : 0;
}

int32_t s_modelsTold = 0;

/// Whether the five numbers of a character give it a choice.
bool IsGiven(const CCharacterComponent* component, uint32_t choice) {
    const std::vector<GivenChoice> look = CharacterLooks::Judge(*component->GetNewerModel(), CharacterChoices::ValuesOf(component->m_data.preferences), {}, {});
    return std::any_of(look.begin(), look.end(), [choice](const GivenChoice& one) { return one.choice == choice; });
}

bool CorpseHas(const char* model) {
    const Corpse corpse = Corpse::Find(WOWGUID{ s_orcCorpse.guid });
    CM2Model* worn = corpse ? corpse.Object()->m_worldModel : nullptr;
    return worn && worn->IsLoaded(0, 0) && strstr(worn->m_shared->m_fileName, model);
}

/// A path in small letters, without its extension.
std::string PathKeyOf(const char* file) {
    std::string path(file);
    path.resize(std::min(path.rfind('.'), path.size()));
    std::transform(path.begin(), path.end(), path.begin(), [](unsigned char letter) { return letter == '/' ? '\\' : static_cast<char>(std::tolower(letter)); });
    return path;
}

/// A row of the 3.3.5 file that names the file of a newer body is one of that model, and no other row of it is.
void CheckBodies() {
    std::map<std::string, const CreatureModelRow*> bodies;
    uint32_t newer = 0, shared = 0, wrong = 0;
    const auto pathOf = [](const CreatureModelRow& row) { return PathKeyOf(row.modelName); };

    for (const CreatureModelRow& row : g_creatureModelTable.Rows()) {
        if (CreatureLooks::IsNewer(row) && CharacterLooks::OfBody(&row)) {
            bodies.emplace(pathOf(row), &row);
            newer++;
        }
    }

    for (const std::span<const CreatureModelRow> rows : { g_creatureModelTable.Rows(), g_creatureModelTable.Shadowed() }) {
        for (const CreatureModelRow& row : rows) {
            if (!CreatureLooks::IsNewer(row)) {
                const bool same = bodies.contains(pathOf(row));
                shared += same;
                wrong += (CharacterLooks::OfBody(&row) != nullptr) != same;

                if (same) {
                    Trace("the 3.3.5 model %u names the file of the newer one %u: %s", row.id, bodies[pathOf(row)]->id, row.modelName);
                }
            }
        }
    }

    Trace("%u rows are bodies of newer models, %u rows of the 3.3.5 file name one of their files", newer, shared);
    Check(newer && !wrong, "the rows of the 3.3.5 file go by the file they name: %u do not", wrong);
}

void SceneCharacterChoices(Script& script) {
    BuildPlayer(0, 1519, SPOT[0], SPOT[1], SPOT[2], SPOT[3]);
    static uint64_t s_player;
    s_player = g_server.player.guid;
    const uint32_t display = static_cast<uint32_t>(g_chrRacesDB.GetRecord(2)->m_MaleDisplayId);
    g_server.player.Set(F_UNIT_DISPLAYID, display).Set(F_UNIT_NATIVEDISPLAYID, display).SetBytes(F_UNIT_BYTES_0, 2, 1, 0, 1);
    g_server.names[s_player].race = 2;

    // ---- The character list
    StepsLogin(script);
    script.When("the character list is there: a list before the character", AtCharacterList, 60000, [] {
        CheckBodies();
        CharacterChoices::SetShown(&Told);
        const GivenChoice upright = { POSTURE, UPRIGHT };
        Check(CharacterChoices::Clear(12345) == 0, "nothing to forget of a subject that never had a list");
        Check(CharacterChoices::Set(12345, nullptr, 3) == 0, "no list without choices");
        Check(CharacterChoices::Set(12345, &upright, 65) == 0, "no list of 65 choices");
        Check(SetChoices(12345, { upright }) > 0, "a list for nobody is kept");
        CheckFates(12345, "255");
        Check(!CharacterChoices::Read(12345).isDrawn && CharacterChoices::Look(12345, nullptr, 0) == 0, "nobody of it is there");
        Check(SetChoices(s_player, { upright }) > 0, "the player is given a list");
        RunLua("SelectCharacter(1)");
    });
    script.When("the character of the list stands upright", [] { return Shows(s_player, SelectedComponent(), UPRIGHT_ORC); }, 60000, [] {
        TraceLook(s_player, SelectedComponent());
        CheckFates(s_player, "0");
        const uint32_t revision = CharacterChoices::Read(s_player).revision;
        Check(SetChoices(s_player, { { 0, HUNCHED }, { 0, UPRIGHT } }) == revision, "a list that means the same changes nothing");
        Check(CharacterChoices::List(s_player, nullptr, nullptr, 0) == 1, "the entries first given stay");
        Check(SetChoices(s_player, { { 0, HUNCHED } }) > revision, "another list has another revision");
        Check(CharacterChoices::Read(s_player).shownRevision == revision, "the old look stays for now");
    });
    script.When("it stands hunched", [] { return Shows(s_player, SelectedComponent(), ORC); }, 60000, [] {
        TraceLook(s_player, SelectedComponent());
        SetChoices(s_player, { { 0, UPRIGHT } });
    });
    script.When("it stands upright again", [] { return Shows(s_player, SelectedComponent(), UPRIGHT_ORC); }, 60000, [] {
        RunLua("SetGlueScreen('charcreate')");
    });

    // ---- The creation screen
    script.When("the creation screen is there: an orc", [] { return CCharacterCreation::m_character != nullptr; }, 60000, [] {
        for (uint32_t race = 0; race < 10 && CCharacterCreation::m_character->m_data.preferences.m_raceID != 2; race++) {
            CCharacterCreation::SetSelectedRace(race);
        }

        CCharacterCreation::SetSelectedSex(0);
        Check(CCharacterCreation::m_character->m_data.preferences.m_raceID == 2, "it is an orc");
        SetChoices(CREATION, { { POSTURE, UPRIGHT } });
    });
    script.When("the new character stands upright", [] { return Shows(CREATION, CCharacterCreation::m_character, UPRIGHT_ORC); }, 60000, [] {
        TraceLook(CREATION, CCharacterCreation::m_character);
        CCharacterCreation::SetSelectedSex(1);
        CheckFates(CREATION, "2");
    });
    script.When("a woman of the orcs has no such choice", [] { return Shows(CREATION, CCharacterCreation::m_character, "orcfemale_hd"); }, 60000, [] {
        TraceLook(CREATION, CCharacterCreation::m_character);
        CCharacterCreation::SetSelectedSex(0);
        CheckFates(CREATION, "0");
    });
    script.When("a man stands upright again", [] { return Shows(CREATION, CCharacterCreation::m_character, UPRIGHT_ORC); }, 60000, [] {
        s_setting = true;
        CharacterChoices::Clear(CREATION);
        s_setting = false;
    });
    script.When("without a list the new character is hunched", [] { return Shows(CREATION, CCharacterCreation::m_character, ORC); }, 60000, [] {
        CheckFates(CREATION, "");
        RunLua("SetGlueScreen('charselect')");
    });

    // ---- The world
    StepsEnterWorldFromList(script);
    script.When("the character stands upright in the world", [] { return Shows(s_player, ComponentOf(s_player), UPRIGHT_ORC); }, 60000, [] {
        TraceLook(s_player, ComponentOf(s_player));
        const float ahead[2] = { std::cos(SPOT[3]), std::sin(SPOT[3]) };
        s_dead = MakePerson(700, "5:0:1:1:3:2:1", SPOT[0] + ahead[0] - ahead[1] * 2.0f, SPOT[1] + ahead[1] + ahead[0] * 2.0f, SPOT[3] + 3.14159f);
        s_orc = MakePerson(701, "2:0:1:1:3:2:1", SPOT[0] + ahead[0] + ahead[1] * 2.0f, SPOT[1] + ahead[1] - ahead[0] * 2.0f, SPOT[3] + 3.14159f);
        s_orcCorpse = MakeCorpse(801, s_orc, SPOT[0] - ahead[0] * 2.0f + ahead[1] * 2.0f, SPOT[1] - ahead[1] * 2.0f - ahead[0] * 2.0f);
        SetChoices(s_dead.guid, { { 0, MOTTLED }, { 0, FACE_OF_OTHER_SKIN } });
        Update().Create(s_dead).Create(s_orc).Create(s_orcCorpse).Send();
        RunLua("DressUpFrame:Show() DressUpModel:SetUnit('player')");
    });
    script.When("a dead, an orc and its corpse are there", [] { return Shows(s_dead.guid, ComponentOf(s_dead.guid), "scourgemale_hd") && Shows(s_orc.guid, ComponentOf(s_orc.guid), ORC) && CorpseHas(ORC); }, 60000, [] {
        TraceLook(s_dead.guid, ComponentOf(s_dead.guid));
        TraceLook(s_orc.guid, ComponentOf(s_orc.guid));
        CheckFates(s_dead.guid, "0 5");
        SetChoices(s_dead.guid, { { DEAD_SKIN, OTHER_SKIN }, { 0, FACE_OF_OTHER_SKIN }, { 0, DULL_EYES } });
        CheckFates(s_dead.guid, "0 0 0");
        // Another option than its own, one no table has, one of another model, and two of one option.
        SetChoices(s_orc.guid, { { POSTURE, HUNCHED }, { DEAD_SKIN, HUNCHED }, { 0, 999999 }, { 0, MOTTLED }, { 0, UPRIGHT } });
        CheckFates(s_orc.guid, "4 3 1 2 0");
        SetChoices(s_player, { { 0, HUNCHED } });
    });
    script.When("the dead changed, the orc and its corpse stand upright, the character is hunched", [] { return Shows(s_dead.guid, ComponentOf(s_dead.guid), "scourgemale_hd") && Shows(s_orc.guid, ComponentOf(s_orc.guid), UPRIGHT_ORC) && CorpseHas(UPRIGHT_ORC) && Shows(s_player, ComponentOf(s_player), ORC); }, 60000, [] {
        TraceLook(s_dead.guid, ComponentOf(s_dead.guid));
        TraceLook(s_orc.guid, ComponentOf(s_orc.guid));
        TraceLook(s_player, ComponentOf(s_player));
        SetChoices(s_player, { { 0, UPRIGHT } });
    });
    script.When("the character stands upright once more", [] { return Shows(s_player, ComponentOf(s_player), UPRIGHT_ORC); }, 60000, [] {
        CGGameUI::Target(WOWGUID{ s_dead.guid });
        Become(LOOK_A, HAIR_COLOR_A);
    });

    // ---- A look changes in one frame, and a texture may be a file in one look and put together in the next
    script.When("the dead has another skin, other hair and other eyes", HasBecome, 60000, [] {
        CheckBecome(false);
        Become(LOOK_B, HAIR_COLOR_B);
    });
    script.When("it has the look before again", HasBecome, 60000, [] {
        CheckBecome(true);
        Become(LOOK_A, HAIR_COLOR_A);
    });
    script.When("and the other one again", HasBecome, 60000, [] {
        CheckBecome(false);
        g_theGxDevicePtr->DeviceSetBaseMipLevel(g_theGxDevicePtr->DeviceBaseMipLevel());
        s_skinFrame = SkinFrame(ComponentOf(s_dead.guid));
    });
    script.When("the card lost its textures: the skin is given again", [] { return SkinFrame(ComponentOf(s_dead.guid)) != s_skinFrame; }, 60000);
    script.After(500, "the dead changes once more", [] {
        const CCharacterComponent* component = ComponentOf(s_dead.guid);
        Check(!component->m_link.m_next && !(component->m_flags & CCharacterComponent::FLAGS::TEXTURES_AND_GEOSETS_DIRTY), "all of its look is there again");
        Become(LOOK_B, HAIR_COLOR_B);
    });
    script.When("it still follows its choices", HasBecome, 60000, [] {
        CheckBecome(true);
        RunLua("ScriptedModelsTold = 0 local f = CreateFrame('Frame') f:RegisterEvent('UNIT_MODEL_CHANGED') f:SetScript('OnEvent', function(_, _, unit) if unit == 'target' then ScriptedModelsTold = ScriptedModelsTold + 1 end end)");
    });
    // The frames of the interface copy a model when they are told: before the new look is there they would keep the old one.
    script.After(500, "the dead has the colour of its hair from the server", [] {
        Update update;
        s_dead.SetBytes(F_PLAYER_BYTES, 1, 1, 3, HAIR_COLOR_A + 1);
        update.Values(s_dead, { F_PLAYER_BYTES });
        update.Send();
    });
    script.When("it has it", [] {
        const CCharacterComponent* component = ComponentOf(s_dead.guid);
        const bool whole = component->m_data.preferences.m_hairColorId == HAIR_COLOR_A + 1 && !(component->m_flags & CCharacterComponent::FLAGS::TEXTURES_AND_GEOSETS_DIRTY);
        s_modelsTold = whole ? s_modelsTold : ModelsTold();
        return whole;
    }, 60000);
    script.After(200, "the interface was told once it was there", [] {
        Check(ModelsTold() > s_modelsTold, "told %d times before, %d after", s_modelsTold, ModelsTold());
        const float ahead[2] = { std::cos(SPOT[3]), std::sin(SPOT[3]) };
        s_knight = MakePerson(702, "2:0:1:9:3:2:1:6", SPOT[0] + ahead[0] * 3.0f, SPOT[1] + ahead[1] * 3.0f, SPOT[3] + 3.14159f);
        s_knightCorpse = MakeCorpse(802, s_knight, SPOT[0] - ahead[0] * 3.0f, SPOT[1] - ahead[1] * 3.0f);
        Update().Create(s_knight).Create(s_knightCorpse).Send();
    });
    script.When("a death knight and its corpse are there", [] {
        const Corpse corpse = Corpse::Find(WOWGUID{ s_knightCorpse.guid });
        const CCharacterComponent* lies = corpse ? corpse.State().m_component : nullptr;
        return Shows(s_knight.guid, ComponentOf(s_knight.guid), ORC) && lies && lies->GetNewerModel() && !(lies->m_flags & CCharacterComponent::FLAGS::TEXTURES_AND_GEOSETS_DIRTY); }, 60000, [] {
        const CCharacterComponent* lies = Corpse::Find(WOWGUID{ s_knightCorpse.guid }).State().m_component;
        Check(IsGiven(ComponentOf(s_knight.guid), FACE_OF_DEATH_KNIGHT), "the death knight has a face of its class");
        Check(IsGiven(lies, FACE_OF_DEATH_KNIGHT), "its corpse, which does not say its class, has the same face");
        Trace("the death knight: meshes %s; bone sets%s", MeshesOf(*ComponentOf(s_knight.guid)->m_data.model2).c_str(), BoneSetsOf(*ComponentOf(s_knight.guid)).c_str());
        Trace("its corpse: meshes %s; bone sets%s", MeshesOf(*lies->m_data.model2).c_str(), BoneSetsOf(*lies).c_str());
    });
    script.After(static_cast<uint32_t>(atoi(Option("hold", "3000"))), "they go", [] {
        Update().OutOfRange({ s_dead.guid, s_orc.guid, s_orcCorpse.guid, s_knight.guid, s_knightCorpse.guid }).Send();
    });
    script.After(200, "their lists stay", [] {
        Check(!CharacterChoices::Read(s_orc.guid).isDrawn, "the orc is no longer there");
        CheckFates(s_orc.guid, "255 255 255 255 255");
        Check(std::count(s_told.begin(), s_told.end(), std::pair(s_orc.guid, CharacterChoices::RevisionOf(s_orc.guid))) == 1, "the list of the orc was told once");
        Check(std::count(s_told.begin(), s_told.end(), std::pair(s_orc.guid, 0u)) == 1, "its first look was told once");
        SetChoices(s_orc.guid, { { 0, HUNCHED } });
        Update().Create(s_orc).Send();
    });
    script.When("the orc comes back with the list given while it was away", [] { return Shows(s_orc.guid, ComponentOf(s_orc.guid), ORC); }, 60000, [] {
        CheckFates(s_orc.guid, "0");
        Update().OutOfRange({ s_orc.guid }).Send();
    });
    StepsLogout(script);
    script.When("back at the list the character stands upright", [] { return Shows(s_player, SelectedComponent(), UPRIGHT_ORC); }, 60000, [] { CharacterChoices::SetShown(nullptr); });
    StepsQuit(script);
}

// ---- "character-damaged": the file of one of the two bodies of an orc, or one of the poses of its face, is damaged in the
// data the scene runs on. -shows: the file of the model that the orcs asked to stand upright end with, among those that can
// be read.

ArgumentEntry s_shownModel("shows");

/// Whether a character is finished, with the model of -shows.
bool IsFinished(const CCharacterComponent* component) {
    return component && component->m_data.model2 && component->m_data.model2->IsLoaded(0, 0) && !(component->m_flags & CCharacterComponent::FLAGS::TEXTURES_AND_GEOSETS_DIRTY) && component->GetBaseTexture() && strstr(PathKeyOf(component->m_data.model2->m_shared->m_fileName).c_str(), Option("shows", ORC));
}

const CCharacterComponent* ComponentOfCorpse(const Thing& thing) {
    const Corpse corpse = Corpse::Find(WOWGUID{ thing.guid });
    return corpse ? corpse.State().m_component : nullptr;
}

void SceneCharacterDamaged(Script& script) {
    BuildPlayer(0, 1519, SPOT[0], SPOT[1], SPOT[2], SPOT[3]);
    static uint64_t s_player;
    s_player = g_server.player.guid;
    const uint32_t display = static_cast<uint32_t>(g_chrRacesDB.GetRecord(2)->m_MaleDisplayId);
    g_server.player.Set(F_UNIT_DISPLAYID, display).Set(F_UNIT_NATIVEDISPLAYID, display).SetBytes(F_UNIT_BYTES_0, 2, 1, 0, 1);
    g_server.names[s_player].race = 2;
    StepsLogin(script);
    script.When("the character list is there", AtCharacterList, 60000, [] {
        SetChoices(s_player, { { POSTURE, UPRIGHT } });
        RunLua("SelectCharacter(1)");
    });
    script.When("the character of the list has a body that can be read", [] { return IsFinished(SelectedComponent()); }, 30000);
    StepsEnterWorldFromList(script);
    script.When("the character has one in the world", [] { return IsFinished(ComponentOf(s_player)); }, 30000, [] {
        const float ahead[2] = { std::cos(SPOT[3]), std::sin(SPOT[3]) };
        s_orc = MakePerson(701, "2:0:1:4:3:2:1", SPOT[0] + ahead[0] * 2.0f, SPOT[1] + ahead[1] * 2.0f, SPOT[3] + 3.14159f);
        s_orcCorpse = MakeCorpse(801, s_orc, SPOT[0] - ahead[0] * 2.0f, SPOT[1] - ahead[1] * 2.0f);
        Update().Create(s_orc).Create(s_orcCorpse).Send();
    });
    script.When("an orc and its corpse are there", [] { return HasObject(s_orc.guid) && ComponentOf(s_orc.guid) && !(ComponentOf(s_orc.guid)->m_flags & CCharacterComponent::FLAGS::TEXTURES_AND_GEOSETS_DIRTY); }, 30000, [] {
        SetChoices(s_orc.guid, { { 0, UPRIGHT }, { 0, FACE_OF_DEATH_KNIGHT } });
    });
    script.When("asked to stand upright, both have a body that can be read", [] {
        const CharacterChoices::State state = CharacterChoices::Read(s_orc.guid);
        return IsFinished(ComponentOf(s_orc.guid)) && (!state.isNewer || state.shownRevision == state.revision) && IsFinished(ComponentOfCorpse(s_orcCorpse)); }, 30000, [] {
        TraceLook(s_orc.guid, ComponentOf(s_orc.guid));
        Trace("bone sets%s", BoneSetsOf(*ComponentOf(s_orc.guid)).c_str());
        Update().OutOfRange({ s_orc.guid, s_orcCorpse.guid }).Send();
    });
    script.After(200, "they go", [] { Update().Create(s_orc).Create(s_orcCorpse).Send(); });
    script.When("they come back finished", [] { return IsFinished(ComponentOf(s_orc.guid)) && IsFinished(ComponentOfCorpse(s_orcCorpse)); }, 30000, [] {
        // Another player with the same list, who was never seen.
        const float ahead[2] = { std::cos(SPOT[3]), std::sin(SPOT[3]) };
        s_knight = MakePerson(702, "2:0:1:4:3:2:1", SPOT[0] + ahead[0] * 4.0f, SPOT[1] + ahead[1] * 4.0f, SPOT[3] + 3.14159f);
        SetChoices(s_knight.guid, { { 0, UPRIGHT } });
        Update().Create(s_knight).Send();
    });
    script.When("so does one who arrives later", [] { return IsFinished(ComponentOf(s_knight.guid)); }, 30000);
    StepsLogout(script);
    StepsQuit(script);
}

} // namespace

static SceneEntry s_characterDamaged("character-damaged", "orcs with a damaged body or a damaged pose of the face are finished all the same", SceneCharacterDamaged);
static SceneEntry s_characterChoices("character-choices", "lists of choices change the characters of the list, of the creation screen and of the world", SceneCharacterChoices);
static SceneEntry s_characters("characters", "players of the races, the sexes and the looks of -people appear, and their corpses", SceneCharacters);
