#include "tools/scripted-world/ScriptedWorld.h"

#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "game/data/dbc/DBClient.h"
#include "game/ecs/Ecs.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include <cstdint>
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTint.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/spells/PendingSpellCastData.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellVisuals.h"
#include "game/spells/Types.h"
#include "game/ui/framework/GameUI.h"
#include "game/world/time/FrameTime.h"
#include "tools/scripted-world/Fields.h"
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>

// Scenes "looks-1" to "looks-4": how units look, as a player sees them, in four parts that each run alone, enter the
// world and leave it while units hold all of it. The display of a unit changes and comes back, a player changes
// its equipment one piece at a time, weapons are drawn and put away, units mount and dismount, are faded by an aura,
// tinted, flashed, die, go out of range, return, are destroyed; then the interface is loaded again with a model of the
// character in a window, the map changes, the character leaves for the list of characters and comes back. The fourth
// part has the server change the weapons of the character itself, looks at a fade in its middle, gives a rider an aura
// that changes how it sits, and has a mount appear under a unit by the visual of a spell. The scene
// writes, for each unit, what the client keeps of its look and what its models show: their files, how they hang on one
// another and in which order, their alpha and their tint.
//
// A model is read from the disk on other threads, and a fade lasts a second: the scene waits for the models, then for
// the fades, before it writes. Nothing it writes holds the clock of the client: a look in the middle of a fade or of
// a mount that appears writes only a fault.

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static const float OTHER_PLACE[4] = { 1629.36f, -4373.39f, 31.26f, 3.5f };

enum : uint16_t {
    F_UNIT_VIRTUAL_ITEM = F_UNIT + CGUnitData::UNIT_VIRTUAL_ITEM_SLOT_ID,
};

static const float* s_place = PLACE;
static Thing s_wolf, s_guard, s_rider, s_shade, s_friend, s_late, s_chest;
static uint32_t s_wolfDisplay, s_bearDisplay, s_guardDisplay, s_horseDisplay;
static uint32_t s_fadeSpell, s_tintSpell, s_flashKit, s_proceduralKit;
static uint32_t s_flashMs, s_proceduralMs;
static uint32_t s_appearSpell, s_appearCreature, s_appearMs, s_sitSpell;
static int32_t s_sitAnim;
static const CCharacterComponent* s_waiting;

// A point in front of the character, `front` yards away and `side` to its left.
static void At(float front, float side, float& x, float& y) {
    x = s_place[0] + front * cosf(s_place[3]) - side * sinf(s_place[3]);
    y = s_place[1] + front * sinf(s_place[3]) + side * cosf(s_place[3]);
}

static bool HasNoCase(const char* text, const char* part) {
    size_t length = strlen(part);

    for (; text && *text; text++) {
        if (!_strnicmp(text, part, length)) {
            return true;
        }
    }

    return false;
}

// The first display of a creature, with no looks of a player race, whose model file holds this text.
static uint32_t DisplayByModel(const char* text) {
    for (int32_t i = 0; i < g_creatureDisplayInfoDB.GetNumRecords(); i++) {
        CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecordByIndex(i);
        CreatureModelDataRec* model = display->m_modelID > 0 && !display->m_extendedDisplayInfoID ? g_creatureModelDataDB.GetRecord(display->m_modelID) : nullptr;

        if (model && HasNoCase(model->m_ModelName, text) && display->m_creatureModelAlpha == 255) {
            return static_cast<uint32_t>(display->m_ID);
        }
    }

    return 0;
}

// The first display of a creature that takes the looks of a player race.
static uint32_t DisplayWithLooks() {
    for (int32_t i = 0; i < g_creatureDisplayInfoDB.GetNumRecords(); i++) {
        CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecordByIndex(i);

        if (display->m_modelID > 0 && display->m_extendedDisplayInfoID && g_creatureDisplayInfoExtraDB.GetRecord(display->m_extendedDisplayInfoID) && g_creatureModelDataDB.GetRecord(display->m_modelID)) {
            return static_cast<uint32_t>(display->m_ID);
        }
    }

    return 0;
}

// The first spell that applies an aura whose visual, while the aura lasts, does this to the model of the unit.
static uint32_t AuraThatDoes(SPELL_VISUAL_CHAR_PROC what) {
    for (int32_t id = 1; id < 80000; id++) {
        SpellRec spell;

        if (!g_spellDB.GetRecord(id, &spell) || spell.m_effect[0] != SPELL_EFFECT_APPLY_AURA || !spell.m_spellVisualID[0] || (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_PASSIVE)) {
            continue;
        }

        const SpellVisualRec* visual = g_spellVisualDB.GetRecord(spell.m_spellVisualID[0]);
        const SpellVisualKitRec* kit = visual && visual->m_stateKit ? g_spellVisualKitDB.GetRecord(visual->m_stateKit) : nullptr;

        if (!kit || visual->m_hasMissile || visual->m_precastKit || visual->m_castKit || visual->m_impactKit) {
            continue;
        }

        uint32_t procs = 0;
        bool found = false;

        for (int32_t i = 0; i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
            procs += kit->m_charProc[i] != SPELL_VISUAL_CHAR_PROC_NONE ? 1 : 0;
            // An alpha that is seen: many of these auras leave their unit opaque.
            found = found || (kit->m_charProc[i] == what && (what != SPELL_VISUAL_CHAR_PROC_ALPHA || (kit->m_charParamZero[i] > 0.1f && kit->m_charParamZero[i] < 0.9f)));
        }

        if (found && procs == 1) {
            return static_cast<uint32_t>(id);
        }
    }

    return 0;
}

// The first kit of a spell visual that does this to the model of a unit and nothing else of that kind, and how long
// what it does lasts, in milliseconds.
static uint32_t KitThatDoes(SPELL_VISUAL_CHAR_PROC what, uint32_t& lastsMs) {
    for (int32_t index = 0; index < g_spellVisualKitDB.GetNumRecords(); index++) {
        const SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecordByIndex(index);
        uint32_t procs = 0;
        int32_t found = -1;

        for (int32_t i = 0; i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
            procs += kit->m_charProc[i] != SPELL_VISUAL_CHAR_PROC_NONE ? 1 : 0;

            if (kit->m_charProc[i] == what) {
                found = i;
            }
        }

        if (found < 0 || procs != 1) {
            continue;
        }

        float ms;

        if (what == SPELL_VISUAL_CHAR_PROC_FLASH_COLOR) {
            // A delay, then the time the colour takes to leave.
            ms = (kit->m_charParamOne[found] + kit->m_charParamTwo[found]) * 1000.0f;

            if (kit->m_charParamTwo[found] < 0.4f) {
                continue;
            }
        } else {
            // Half a second to the alpha, the time it is held, then the time back.
            ms = 500.0f + kit->m_charParamThree[found] + kit->m_charParamTwo[found];

            // One that is seen, and held long enough to be looked at.
            if (kit->m_charParamOne[found] < 0.0f || kit->m_charParamOne[found] >= 12.0f || kit->m_charParamZero[found] < 0.0f || kit->m_charParamZero[found] > 0.9f || kit->m_charParamThree[found] < 800.0f) {
                continue;
            }
        }

        if (ms >= 0.0f && ms < 8000.0f) {
            lastsMs = static_cast<uint32_t>(ms);
            return static_cast<uint32_t>(kit->m_ID);
        }
    }

    return 0;
}

// The first spell that mounts its caster and whose visual, while it is cast, has the mount appear under the caster; the
// creature the mount is, and how long the cast lasts.
static uint32_t SpellThatHasAMountAppear(uint32_t& creature, uint32_t& castMs) {
    for (int32_t id = 1; id < 80000; id++) {
        SpellRec spell;

        if (!g_spellDB.GetRecord(id, &spell) || !spell.m_spellVisualID[0]) {
            continue;
        }

        const SpellVisualRec* visual = g_spellVisualDB.GetRecord(spell.m_spellVisualID[0]);
        const SpellVisualKitRec* kit = visual && visual->m_precastKit ? g_spellVisualKitDB.GetRecord(visual->m_precastKit) : nullptr;
        const SpellCastTimesRec* times = g_spellCastTimesDB.GetRecord(spell.m_castingTimeIndex);
        bool appears = false;

        for (int32_t i = 0; kit && i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
            appears = appears || kit->m_charProc[i] == SPELL_VISUAL_CHAR_PROC_MOUNT_TRANSITION;
        }

        for (uint32_t i = 0; appears && times && times->m_base >= 1000 && i < NUM_SPELL_EFFECTS; i++) {
            if (spell.m_effect[i] == SPELL_EFFECT_APPLY_AURA && spell.m_effectAura[i] == SPELL_AURA_MOUNTED && spell.m_effectMiscValue[i] > 0) {
                creature = static_cast<uint32_t>(spell.m_effectMiscValue[i]);
                castMs = static_cast<uint32_t>(times->m_base);
                Log("measure: the spell that has a mount appear is %d %s", id, spell.m_name_lang ? spell.m_name_lang : "");
                return static_cast<uint32_t>(id);
            }
        }
    }

    return 0;
}

// The first spell that mounts its unit and whose visual, while the aura lasts, gives the rider another way to sit.
static uint32_t SpellThatChangesHowTheRiderSits(int32_t& anim) {
    for (int32_t id = 1; id < 80000; id++) {
        SpellRec spell;

        if (!g_spellDB.GetRecord(id, &spell) || !spell.m_spellVisualID[0]) {
            continue;
        }

        const SpellVisualRec* visual = g_spellVisualDB.GetRecord(spell.m_spellVisualID[0]);
        const SpellVisualKitRec* kit = visual && visual->m_stateKit ? g_spellVisualKitDB.GetRecord(visual->m_stateKit) : nullptr;

        if (!kit || kit->m_animID < 0 || kit->m_animID == ANIM_MOUNT) {
            continue;
        }

        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell.m_effect[i] == SPELL_EFFECT_APPLY_AURA && spell.m_effectAura[i] == SPELL_AURA_MOUNTED) {
                anim = kit->m_animID;
                Log("measure: the spell that changes how the rider sits is %d %s", id, spell.m_name_lang ? spell.m_name_lang : "");
                return static_cast<uint32_t>(id);
            }
        }
    }

    return 0;
}

static Thing Make(uint32_t low, const char* name, float front, float side, uint32_t display) {
    uint32_t entry = 930000 + low;
    g_server.creatures[entry] = { name, "", 7, display };
    float x, y;
    At(front, side, x, y);
    Thing unit = MakeUnit(entry, low, name, x, y, s_place[2], s_place[3] + 3.14159f);
    unit.Set(F_UNIT_FACTIONTEMPLATE, 35).Set(F_UNIT_DISPLAYID, display).Set(F_UNIT_NATIVEDISPLAYID, display);
    return unit;
}

static void FindLooks() {
    s_wolfDisplay = DisplayByModel("wolf");
    s_bearDisplay = DisplayByModel("bear");
    s_guardDisplay = DisplayWithLooks();
    s_horseDisplay = DisplayByModel("ridinghorse");
    s_fadeSpell = AuraThatDoes(SPELL_VISUAL_CHAR_PROC_ALPHA);
    s_tintSpell = AuraThatDoes(SPELL_VISUAL_CHAR_PROC_COLOR_TINT);
    s_flashKit = KitThatDoes(SPELL_VISUAL_CHAR_PROC_FLASH_COLOR, s_flashMs);
    s_proceduralKit = KitThatDoes(SPELL_VISUAL_CHAR_PROC_PROCEDURAL_FADE, s_proceduralMs);
}

static void MakePeople() {
    Trace("displays: a wolf %u, a bear %u, one with the looks of a player race %u, a horse %u", s_wolfDisplay, s_bearDisplay, s_guardDisplay, s_horseDisplay);
    Trace("spells: an aura that fades its unit %u, one that tints it %u; kits: one that flashes %u for %u ms, one that fades by itself %u for %u ms", s_fadeSpell, s_tintSpell, s_flashKit, s_flashMs,
        s_proceduralKit, s_proceduralMs);
    Check(s_wolfDisplay && s_bearDisplay && s_guardDisplay && s_horseDisplay && s_fadeSpell && s_tintSpell && s_flashKit, "the files of the game have each display, each aura and a kit that flashes");
    s_wolf = Make(300, "Look Wolf", 6.0f, -2.0f, s_wolfDisplay);
    s_guard = Make(301, "Look Guard", 5.0f, 3.0f, s_guardDisplay);
    s_rider = Make(302, "Look Rider", 9.0f, 0.0f, s_guardDisplay);
    s_shade = Make(303, "Look Shade", 8.0f, 4.0f, s_wolfDisplay);
    s_late = Make(304, "Look Late", 11.0f, -3.0f, s_bearDisplay);
    // A sword, a shield and a bow, put away.
    s_guard.Set(F_UNIT_VIRTUAL_ITEM, ItemEntryFor(13, 40, "Look Sword")).Set(F_UNIT_VIRTUAL_ITEM + 1, ItemEntryFor(14, 40, "Look Shield")).Set(F_UNIT_VIRTUAL_ITEM + 2, ItemEntryFor(15, 40, "Look Bow"));
    s_guard.SetBytes(F_UNIT_BYTES_2, 0, 0, 0, 0);
    float x, y;
    At(7.0f, -5.0f, x, y);
    s_friend = MakePlayer(6300, "Lookfriend", x, y, s_place[2], s_place[3] + 3.14159f);

    // The friend wears what the character wears.
    for (uint16_t slot = 0; slot < 19; slot++) {
        s_friend.Set(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot, g_server.player.Get(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot));
    }

    At(4.0f, -4.0f, x, y);
    uint32_t chest = GameObjectDisplay("chest", 0);
    g_server.gameObjects[930400] = { "Look Chest", 3, chest, {} };
    s_chest = MakeGameObject(930400, 400, "Look Chest", 3, chest, x, y, s_place[2], s_place[3]);
}

// Those that stand there through the scene, in the order they are written. The late one comes and goes by itself.
static std::vector<const Thing*> People() {
    return { &s_wolf, &s_guard, &s_rider, &s_shade, &s_friend };
}

static void SendPeople() {
    Update update;

    for (const Thing* thing : People()) {
        update.Create(*thing);
    }

    update.Create(s_chest);
    update.Send();
}

static CGObject_C* ObjectOf(uint64_t guid) {
    return ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_OBJECT, __FILE__, __LINE__);
}

static Unit UnitOf(uint64_t guid) {
    return Unit::Find(WOWGUID{ guid });
}

static bool ModelRead(CM2Model* model) {
    return model && model->IsLoaded(0, 1);
}

// Every unit of the scene in range has its models, and what hangs on them, read from the disk.
static bool Loaded() {
    std::vector<uint64_t> guids = { g_server.player.guid, s_late.guid };

    for (const Thing* thing : People()) {
        guids.push_back(thing->guid);
    }

    for (uint64_t guid : guids) {
        Unit unit = UnitOf(guid);

        if (unit && (!ModelRead(unit->GetObjectModel()) || !ModelRead(unit->GetModel()))) {
            return false;
        }
    }

    CGObject_C* chest = ObjectOf(s_chest.guid);
    return !chest || ModelRead(chest->GetObjectModel());
}

// The name the scene gave who has this GUID.
static std::string NameOf(uint64_t guid) {
    if (guid == g_server.player.guid) {
        return "the character";
    }

    for (const Thing* thing : { &s_wolf, &s_guard, &s_rider, &s_shade, &s_friend, &s_late, &s_chest }) {
        if (thing->guid == guid) {
            return thing->name;
        }
    }

    char text[32];
    snprintf(text, sizeof(text), "a stranger %08X", static_cast<uint32_t>(guid));
    return text;
}

// ---- What the client keeps of the look of an object: the two functions below are the only ones that know where.

struct KeptFade {
    uint32_t alpha;
    uint32_t to;
    uint32_t scale;
    bool fading;
    uint32_t start;
    uint32_t duration;
};

struct Kept {
    int32_t display, extra, modelData, sound, soundOverride, blood;
    int32_t displayId;
    uint32_t critter;
    float modelScale;
    uint32_t formHeldBack;
    int32_t sheath, sheathBefore;
    CM2Model* ranged;
    CM2Model* ammo;
    uint32_t ammoDisplay;
    const CCharacterComponent* component;
    int32_t mountDisplay;
    CM2Model* mountModel;
    float mountScale;
    bool mountAppears;
    uint32_t mountSpell;
    int32_t mountAnim;
    bool fadesByItself;
    uint32_t skipsMountAlpha;
    bool flash;
    uint32_t flashColor, flashDelay, flashDuration;
};

static KeptFade FadeKeptBy(const CGObject_C* object) {
    return { object->m_fade->m_alpha, object->m_fade->m_fadeEndAlpha, object->m_fade->m_alphaScale, object->m_fade->m_fadeDuration != 0, object->m_fade->m_fadeStartTime, object->m_fade->m_fadeDuration };
}

static Kept KeptBy(Unit unit) {
    Kept kept = {};
    kept.display = unit.State().m_appearance->m_displayInfo ? unit.State().m_appearance->m_displayInfo->id : 0;
    kept.extra = unit.State().m_appearance->m_displayInfoExtra ? unit.State().m_appearance->m_displayInfoExtra->id : 0;
    kept.modelData = unit.State().m_appearance->m_modelData ? unit.State().m_appearance->m_modelData->id : 0;
    kept.sound = unit.State().m_appearance->m_soundData ? unit.State().m_appearance->m_soundData->m_ID : 0;
    kept.soundOverride = unit.State().m_appearance->m_soundDataOverride ? unit.State().m_appearance->m_soundDataOverride->m_ID : 0;
    kept.blood = unit.State().m_appearance->m_bloodRec ? unit.State().m_appearance->m_bloodRec->m_ID : 0;
    kept.displayId = unit.State().m_appearance->m_displayId;
    kept.critter = unit.State().m_appearance->m_critterDisplayCreatureId;
    kept.modelScale = unit.State().m_appearance->m_modelScale;
    kept.formHeldBack = unit.State().m_appearance->m_shapeshiftSuppressed;
    kept.sheath = static_cast<int32_t>(unit.State().m_appearance->m_sheatheState);
    kept.sheathBefore = static_cast<int32_t>(unit.State().m_appearance->m_previousSheatheState);
    kept.ranged = unit.State().m_appearance->m_rangedWeaponModel;
    kept.ammo = unit.State().m_appearance->m_ammoModel;
    kept.ammoDisplay = unit.State().m_appearance->m_ammoDisplayId;
    kept.component = unit.State().m_appearance->m_characterComponent;
    const UnitMount& mount = Units::Mount(unit);
    kept.mountDisplay = mount.m_displayId;
    kept.mountModel = mount.m_model;
    // The scale of the last mount stays in a unit on foot, and is read only under a mount.
    kept.mountScale = mount.m_model ? unit.State().m_mountScale : 0.0f;
    kept.mountAppears = mount.m_transitionObject != nullptr;
    kept.mountSpell = mount.m_transitionSpellId;
    kept.mountAnim = mount.m_animBehaviorId;
    kept.fadesByItself = unit->m_fade->m_proceduralFadeStart != 0;
    kept.skipsMountAlpha = unit->m_fade->m_skipMountAlpha;
    const UnitTint* tint = unit.State().m_tint;
    kept.flash = tint != nullptr;
    kept.flashColor = tint ? (static_cast<uint32_t>(tint->m_flashColor.a) << 24 | static_cast<uint32_t>(tint->m_flashColor.r) << 16 | static_cast<uint32_t>(tint->m_flashColor.g) << 8 | tint->m_flashColor.b) : 0;
    kept.flashDelay = tint ? tint->m_flashDelay : 0;
    kept.flashDuration = tint ? tint->m_flashDuration : 0;
    return kept;
}

static uint32_t s_boxChecks;

// A check that writes only when it fails.
template <typename... Args>
static void Fault(bool ok, const char* format, Args... args) {
    s_boxChecks++;

    if (!ok) {
        Check(false, format, args...);
    }
}

static void EachObject(const std::function<void(CGObject_C*, bool)>& look) {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();

    if (!mgr) {
        return;
    }

    for (CGObject_C* object = mgr->m_objects.Head(); object; object = mgr->m_objects.Next(object)) {
        look(object, true);
    }

    for (CGObject_C* object = mgr->m_lazyCleanupObjects.Head(); object; object = mgr->m_lazyCleanupObjects.Next(object)) {
        look(object, false);
    }
}

// One kind of box of units: the entity of each unit holds the one its unit points at and no other, and the world counts
// as many as there are units with one. `needed` says whether the unit must have one (1), must have none (0), or may be
// on its way from one to the other (-1); it must not look at the box.
static void CheckBoxesOf(Ecs::Box box, const char* name, const std::function<void*(Unit)>& pointer, const std::function<int32_t(Unit, bool)>& needed) {
    uint32_t held = 0;
    EachObject([&](CGObject_C* object, bool inRange) {
        if (!object->IsA(TYPE_UNIT)) {
            return;
        }

        Unit unit = Unit::From(object);
        void* data = pointer(unit);
        held += data ? 1 : 0;
        std::string who = NameOf(unit->m_obj->m_guid.m_guid) + (inRange ? "" : " (out of range)");
        Fault(unit->m_entity != 0, "%s has an entity", who.c_str());
        Fault(Ecs::BoxOf(unit->m_entity, box) == data, "%s: the box of %s of its entity is the one the unit points at", who.c_str(), name);
        int32_t need = needed(unit, inRange);
        Fault(need < 0 || (data != nullptr) == (need == 1), "%s: it has a box of %s (%s) exactly while it has something to keep there (%s)", who.c_str(), name, data ? "yes" : "no", need == 1 ? "yes" : "no");
    });
    Fault(Ecs::BoxCount(box) == held, "%u boxes of %s in the world for %u units that hold one", Ecs::BoxCount(box), name, held);
}

// The flashes the scene asked for: the entity the unit had then, when, and for how long.
struct Flashed {
    uint64_t entity;
    uint32_t at;
    uint32_t lastsMs;
};

static std::map<uint64_t, Flashed> s_flashed;

// A flash lasts from the frame its message is read to the first frame the unit is drawn after its end.
static int32_t FlashNeeded(Unit unit, bool inRange) {
    auto flashed = s_flashed.find(unit->m_obj->m_guid.m_guid);

    if (flashed == s_flashed.end() || flashed->second.entity != unit->m_entity) {
        return 0;
    }

    uint32_t since = SceneTime() - flashed->second.at;

    if (since >= 60 && since + 250 < flashed->second.lastsMs) {
        return 1;
    }

    return since > flashed->second.lastsMs + 500 && inRange ? 0 : -1;
}

// The box of the fade: every object has one, of whatever kind, and the world counts one for each object. And the copy of
// its model in the world.
static void CheckFades() {
    uint32_t objects = 0;
    EachObject([&](CGObject_C* object, bool inRange) {
        objects++;
        std::string who = NameOf(object->m_obj->m_guid.m_guid) + (inRange ? "" : " (out of range)");
        Fault(object->m_entity != 0, "%s has an entity", who.c_str());
        Fault(object->m_fade != nullptr, "%s has a box of fade", who.c_str());
        Fault(Ecs::ModelOf(object->m_entity) == object->m_worldModel, "%s: the model noted for its entity is the one the object shows", who.c_str());
        Fault(Ecs::BoxOf(object->m_entity, Ecs::BOX_FADE) == object->m_fade, "%s: the box of fade of its entity is the one the object points at", who.c_str());
    });
    Fault(Ecs::BoxCount(Ecs::BOX_FADE) == objects, "%u boxes of fade in the world for %u objects", Ecs::BoxCount(Ecs::BOX_FADE), objects);
}

// Since when the server has each unit on foot: the entity it had then, and when the scene first saw its field empty.
struct OnFoot {
    uint64_t entity;
    uint32_t since;
};

static std::map<uint64_t, OnFoot> s_onFoot;

// The units the scene gave an aura that changes how the rider sits, and those under which a mount appears by a spell
// whose cast has not ended.
static std::set<uint64_t> s_sits;
static std::set<uint64_t> s_appearing;

// The server takes the last of its mount from this unit now: the three seconds it has to keep nothing start here, not
// at the next look.
static void OnFootNow(uint64_t guid) {
    Unit unit = Unit::Find(WOWGUID{ guid });

    if (unit) {
        s_onFoot[guid] = { unit->m_entity, SceneTime() };
    } else {
        s_onFoot.erase(guid);
    }
}

// The cast that has a mount appear under this unit starts, or ends in whatever way: from its end the unit has three
// seconds to keep nothing of it.
static void Appears(uint64_t guid, bool running) {
    if (running) {
        s_onFoot.erase(guid);
        s_appearing.insert(guid);
    } else {
        OnFootNow(guid);
        s_appearing.erase(guid);
    }
}

// A unit keeps something of its mount while the server gives it one, and while an aura gives it another way to sit,
// which the mount field of the server does not say. A unit the server has had on foot for three seconds, and under which
// no mount appears, keeps nothing; in between its mount may still be leaving.
static int32_t MountNeeded(Unit unit, bool inRange) {
    uint64_t guid = unit->m_obj->m_guid.m_guid;

    if (unit.Fields().unitFieldMountdisplayid || s_sits.count(guid)) {
        s_onFoot.erase(guid);
        return 1;
    }

    if (s_appearing.count(guid)) {
        s_onFoot.erase(guid);
        return -1;
    }

    auto onFoot = s_onFoot.find(guid);

    if (onFoot == s_onFoot.end() || onFoot->second.entity != unit->m_entity) {
        s_onFoot[guid] = { unit->m_entity, SceneTime() };
        return -1;
    }

    return SceneTime() - onFoot->second.since > 3000 ? 0 : -1;
}

// How the rider sits: the way of the aura the scene gave it while it has that aura, on a mount or not, and the plain one
// otherwise.
static void CheckSits() {
    EachObject([&](CGObject_C* object, bool inRange) {
        if (object->IsA(TYPE_UNIT)) {
            uint64_t guid = object->m_obj->m_guid.m_guid;
            int32_t sits = KeptBy(Unit::From(object)).mountAnim;
            int32_t wanted = s_sits.count(guid) ? s_sitAnim : static_cast<int32_t>(ANIM_MOUNT);
            Fault(sits == wanted, "%s%s rides with animation %d, the scene has it ride with %d", NameOf(guid).c_str(), inRange ? "" : " (out of range)", sits, wanted);
        }
    });
}

// The alpha an object had before the scene had it fade.
static std::map<uint64_t, uint32_t> s_alphaBefore;

static void NoteAlpha(uint64_t guid) {
    CGObject_C* object = ObjectOf(guid);

    if (object) {
        s_alphaBefore[guid] = FadeKeptBy(object).alpha;
    }
}

// In the middle of a fade: the object is in a fade that started from the alpha it had, and its alpha is where the time
// since the start puts it, between the alpha it had and the one it goes to. The alpha was set when the frame started,
// at most a few frames ago. Only a fault is written.
static void CheckMidFade() {
    for (const auto& noted : s_alphaBefore) {
        CGObject_C* object = ObjectOf(noted.first);
        std::string who = NameOf(noted.first);
        Fault(object != nullptr, "%s is there in the middle of its fade", who.c_str());

        if (!object) {
            continue;
        }

        KeptFade fade = FadeKeptBy(object);
        int32_t before = static_cast<int32_t>(noted.second);
        int32_t to = static_cast<int32_t>(fade.to);
        Fault(fade.fading && to != before, "%s is in a fade to another alpha: it had %d, goes to %d, fading %s", who.c_str(), before, to, fade.fading ? "yes" : "no");

        if (!fade.fading) {
            continue;
        }

        int32_t duration = static_cast<int32_t>(fade.duration);
        int32_t since = static_cast<int32_t>(FrameTime::s_curTimeMs - fade.start);
        int32_t late = since < 0 ? 0 : since > duration ? duration : since;
        int32_t early = late > 150 ? late - 150 : 0;
        int32_t a = before + (to - before) * early / duration;
        int32_t b = before + (to - before) * late / duration;
        int32_t low = (a < b ? a : b) - 2;
        int32_t high = (a < b ? b : a) + 2;
        int32_t alpha = static_cast<int32_t>(fade.alpha);
        Log("measure: %s is %d ms into its fade of %d ms from %d to %d: alpha %d", who.c_str(), since, duration, before, to, alpha);
        Fault(since >= 100 && since + 100 < duration, "%s is looked at in the middle of its fade: %d ms of %d", who.c_str(), since, duration);
        Fault(alpha >= low && alpha <= high, "%s, %d ms into its fade of %d ms from %d to %d, has alpha %d, outside %d to %d", who.c_str(), since, duration, before, to, alpha, low, high);
    }

    s_alphaBefore.clear();
}

// What must hold of the boxes of every object, in range or not. Only a fault is written.
static void CheckBoxes() {
    CheckFades();
    CheckSits();
    // Every unit has what decides how it looks, from its first frame to its last.
    CheckBoxesOf(Ecs::BOX_APPEARANCE, "appearance", [](Unit unit) -> void* { return unit.State().m_appearance; }, [](Unit, bool) { return 1; });
    CheckBoxesOf(Ecs::BOX_MOUNT, "mount", [](Unit unit) -> void* { return unit.State().m_mount; }, MountNeeded);
    CheckBoxesOf(Ecs::BOX_TINT, "tint", [](Unit unit) -> void* { return unit.State().m_tint; }, FlashNeeded);
}

// What must hold once the character has left the world: nothing of any object is left. Only a fault is written.
static void CheckNothingLeft() {
    Log("measure: %u checks of the boxes until now", s_boxChecks);

    for (uint32_t box = 0; box < Ecs::NUM_BOXES; box++) {
        Fault(Ecs::BoxCount(static_cast<Ecs::Box>(box)) == 0, "no box of kind %u is left once the character is out of the world: %u", box, Ecs::BoxCount(static_cast<Ecs::Box>(box)));
    }
}

// ---- What is seen.

// A model, what it shows, and the models that hang on it, in the order it keeps them.
static std::string ModelText(const CM2Model* model, uint32_t depth) {
    if (!model) {
        return "none";
    }

    char text[160];
    snprintf(text, sizeof(text), "%s (alpha %.3f, tint %.3f %.3f %.3f)", model->m_shared ? model->m_shared->m_fileNameWithoutPath : "?", model->m_fadeAlpha, model->m_diffuseTintR, model->m_diffuseTintG,
        model->m_diffuseTintB);
    std::string all = text;

    if (model->m_attachList && depth < 4) {
        all += " {";

        for (const CM2Model* child = model->m_attachList; child; child = child->m_attachNext) {
            snprintf(text, sizeof(text), "%s%u: ", child == model->m_attachList ? "" : "; ", child->m_attachmentId);
            all += text + ModelText(child, depth + 1);
        }

        all += "}";
    }

    return all;
}

static const char* FileOf(const CM2Model* model) {
    return !model ? "none" : model->m_shared ? model->m_shared->m_fileNameWithoutPath : "?";
}

static void ShowObject(CGObject_C* object, bool inRange) {
    uint64_t guid = object->m_obj->m_guid.m_guid;
    std::string who = NameOf(guid) + (inRange ? "" : " (out of range)");
    KeptFade fade = FadeKeptBy(object);
    Trace("  %s: alpha %u going to %u%s, at most %u; in the world %s", who.c_str(), fade.alpha, fade.to, fade.fading ? " (fading)" : "", fade.scale, object->m_worldObject ? "yes" : "no");

    if (object->IsA(TYPE_UNIT)) {
        Unit unit = Unit::From(object);
        Kept kept = KeptBy(unit);
        Trace("    display %d: record %d, looks %d, model data %d, sounds %d and %d, blood %d; scale %.3f, critter %u, form held back %u", kept.displayId, kept.display, kept.extra, kept.modelData, kept.sound,
            kept.soundOverride, kept.blood, kept.modelScale, kept.critter, kept.formHeldBack);
        Trace("    weapons %d, before %d; ranged %s, ammunition %s of display %u; a character component %s", kept.sheath, kept.sheathBefore, FileOf(kept.ranged), FileOf(kept.ammo), kept.ammoDisplay,
            kept.component ? "yes" : "no");
        Trace("    mount %d: model %s, scale %.3f, appearing %s, by spell %u, rides with animation %d", kept.mountDisplay, FileOf(kept.mountModel), kept.mountScale, kept.mountAppears ? "yes" : "no",
            kept.mountSpell, kept.mountAnim);
        Trace("    fades by itself %s, leaves its mount opaque %u; flash %s, colour %08X, after %u ms, for %u ms", kept.fadesByItself ? "yes" : "no", kept.skipsMountAlpha, kept.flash ? "yes" : "no", kept.flashColor,
            kept.flashDelay, kept.flashDuration);
        Trace("    dead %s; rendered as %s", Units::IsDeadOrGhost(unit) ? "yes" : "no", ModelText(unit->GetObjectModel(), 0).c_str());

        if (unit->GetModel() != unit->GetObjectModel()) {
            Trace("    its own model: %s", FileOf(unit->GetModel()));
        }
    } else {
        Trace("    rendered as %s", ModelText(object->GetObjectModel(), 0).c_str());
    }
}

// What the client keeps and shows for the objects of the scene, those in range then those that wait out of range,
// each in the order of the scene.
static void Show() {
    std::vector<uint64_t> guids = { g_server.player.guid };

    for (const Thing* thing : People()) {
        guids.push_back(thing->guid);
    }

    guids.push_back(s_late.guid);
    guids.push_back(s_chest.guid);

    for (uint32_t pass = 0; pass < 2; pass++) {
        for (uint64_t guid : guids) {
            EachObject([&](CGObject_C* object, bool inRange) {
                if (object->m_obj->m_guid.m_guid == guid && inRange == (pass == 0)) {
                    ShowObject(object, inRange);
                }
            });
        }
    }
}

static bool s_listening;

// What the addon wrote, then what is kept and seen.
static void Drain() {
    if (s_listening) {
        TraceLines("ScriptedWorldLooks_Lines");
    } else {
        RunLua("ScriptedWorldLooks_Lines = {}");
    }

    Show();
    CheckBoxes();
}

static void Change(Thing& unit, uint16_t field, uint32_t value) {
    unit.Set(field, value);
    Update().Values(unit, { field }).Send();
}

static void ChangeBytes(Thing& unit, uint16_t field, uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    unit.SetBytes(field, a, b, c, d);
    Update().Values(unit, { field }).Send();
}

// What happens, then the models it asks for, then `watch` ms of frames, then what is kept and seen.
static void Step(Script& script, uint32_t watch, const char* text, std::function<void()> action) {
    script.After(50, text, std::move(action));
    script.After(100, "the client took it", [] {});
    script.When("the models asked for are read", Loaded, 60000);
    script.After(watch, "what is kept and seen", Drain);
}

static void CheckEntities(const char* when) {
    Check(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%s: %u entities for %u objects in range and %u out of range", when, Entities(), ObjectsInManager(), ObjectsOutOfRange());
}

static void SetUp() {
    RunLua("CloseAllWindows()");
}

static void StepsPeople(Script& script) {
    script.After(1000, "the people of the scene arrive", [] {
        MakePeople();
        SendPeople();
    });
    script.After(100, "the client took them", [] {});
    script.When("their models are read", Loaded, 60000);
    script.After(4000, "the world around is there, the fades of the arrival are over", [] {
        CGGameUI::Target(WOWGUID{ s_friend.guid });
        CGGameUI::SetFocusTarget(WOWGUID{ s_wolf.guid });
    });
    // Which model was read first is not the same in two runs: what the addon saw of the arrival is not compared.
    script.After(300, "the friend is the target, the wolf the focus", [] {
        s_listening = false;
        Drain();
        s_listening = true;
    });
}

static const uint8_t AURA_SHOWN = AURA_FLAG_EFFECT_0 | AURA_FLAG_SELF_CAST;

static void SendKit(uint64_t unit, uint32_t kit) {
    if (kit == s_flashKit) {
        Unit flashed = UnitOf(unit);
        s_flashed[unit] = { flashed ? flashed->m_entity : 0, SceneTime(), s_flashMs };
    }

    Out out;
    out.U64(unit).U32(kit);
    out.Send(SMSG_PLAY_SPELL_VISUAL);
}

// Weapons: 0 put away, 1 those of the hands, 2 the ranged one.
static void Sheath(Thing& unit, uint8_t mode) {
    ChangeBytes(unit, F_UNIT_BYTES_2, mode, 0, 0, 0);
}

static void GiveAll() {
    Change(s_rider, F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
    Change(s_friend, F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
    Sheath(s_guard, 1);
    Change(s_wolf, F_UNIT_DISPLAYID, s_bearDisplay);
    SendAuras(s_shade.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 }, { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, true);
    SendAuras(s_friend.guid, { { 0, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, true);
}

static void StepsWindow(Script& script) {
    script.After(50, "a window with a model of the character, one of the friend, and their portraits", [] {
        RunLua("LookWindow = CreateFrame('DressUpModel', 'LookWindow', UIParent) LookWindow:SetWidth(200) LookWindow:SetHeight(300) LookWindow:SetPoint('CENTER') LookWindow:SetUnit('player') LookWindow:Show()");
        RunLua("LookOther = CreateFrame('PlayerModel', 'LookOther', UIParent) LookOther:SetWidth(200) LookOther:SetHeight(300) LookOther:SetPoint('LEFT') LookOther:SetUnit('target') LookOther:Show()");
        RunLua("LookPortrait = UIParent:CreateTexture('LookPortrait') LookPortrait:SetWidth(64) LookPortrait:SetHeight(64) LookPortrait:SetPoint('TOP') SetPortraitTexture(LookPortrait, 'player')");
    });
    script.After(3000, "what the windows show", [] {
        RunLua("local function file(frame) local model = frame:GetModel() return type(model) == 'string' and model or 'no file' end LookSeen = file(LookWindow) .. ' and ' .. file(LookOther)");
        std::string seen;
        Trace("  the windows show: %s", LuaGlobal("LookSeen", seen) ? seen.c_str() : "nothing");
    });
}

// Each part starts alike: the character enters the world and the people arrive.
static void StepsStart(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    s_place = PLACE;
    s_listening = false;
    FindLooks();
    StepsEnterWorld(script);
    script.After(500, "the settings of the scene", [] {
        std::string loaded;
        Check(LuaGlobal("ScriptedWorldLooks_Loaded", loaded) && loaded == "loaded", "the addon ScriptedWorldLooks is loaded (run.sh --addon <tools/scripted-world/addon/ScriptedWorldLooks>)");
        SetUp();
        Log("measure: an object is %u bytes, a unit %u, a player %u", static_cast<uint32_t>(sizeof(CGObject_C)), static_cast<uint32_t>(sizeof(CGObject_C) + sizeof(UnitState)), static_cast<uint32_t>(sizeof(CGObject_C) + sizeof(PlayerState)));
    });
    StepsPeople(script);
}

// And ends alike: out to the list of characters while units hold all of it, where nothing of them may be left.
static void StepsEnd(Script& script) {
    Step(script, 2000, "units mount, draw, change and have their auras; two are out of range", [] {
        GiveAll();
        Update().OutOfRange({ s_rider.guid, s_shade.guid }).Send();
    });
    script.After(50, "the character leaves", [] { s_listening = false; });
    StepsLogout(script);
    script.After(200, "nothing of the units is left", CheckNothingLeft);
    StepsQuit(script);
}

// The first part: displays, equipment, weapons.
static void SceneLooks1(Script& script) {
    StepsStart(script);

    // ---- The display changes by its field, and comes back.
    Step(script, 1500, "the wolf takes the display of a bear", [] { Change(s_wolf, F_UNIT_DISPLAYID, s_bearDisplay); });
    Step(script, 1500, "and its own again", [] { Change(s_wolf, F_UNIT_DISPLAYID, s_wolfDisplay); });
    Step(script, 1500, "the friend takes the display of a bear", [] { Change(s_friend, F_UNIT_DISPLAYID, s_bearDisplay); });
    Step(script, 1500, "and its own again", [] { Change(s_friend, F_UNIT_DISPLAYID, s_friend.Get(F_UNIT_NATIVEDISPLAYID)); });
    Step(script, 1500, "the character takes the display of a bear", [] { Change(g_server.player, F_UNIT_DISPLAYID, s_bearDisplay); });
    Step(script, 1500, "and its own again", [] { Change(g_server.player, F_UNIT_DISPLAYID, g_server.player.Get(F_UNIT_NATIVEDISPLAYID)); });
    Step(script, 1500, "the guard takes the display of a wolf, then its own, in one message", [] {
        Update update;
        s_guard.Set(F_UNIT_DISPLAYID, s_wolfDisplay);
        update.Values(s_guard, { F_UNIT_DISPLAYID });
        s_guard.Set(F_UNIT_DISPLAYID, s_guardDisplay);
        update.Values(s_guard, { F_UNIT_DISPLAYID });
        update.Send();
    });

    // ---- Equipment, one piece at a time: head, shoulders, chest, the weapon of the main hand, the shield, the cloak.
    static const uint16_t pieces[6] = { 0, 2, 4, 15, 16, 14 };

    for (uint16_t piece : pieces) {
        Step(script, 1500, "the friend takes a piece of equipment off", [piece] { Change(s_friend, F_PLAYER_VISIBLE_ITEM_1 + 2 * piece, 0); });
    }

    for (uint16_t piece : pieces) {
        Step(script, 1500, "the friend puts a piece of equipment on", [piece] { Change(s_friend, F_PLAYER_VISIBLE_ITEM_1 + 2 * piece, g_server.player.Get(F_PLAYER_VISIBLE_ITEM_1 + 2 * piece)); });
    }

    static uint32_t s_chestGuid[2], s_chestEntry;
    Step(script, 1500, "the character takes its chestpiece off", [] {
        Thing& player = g_server.player;
        s_chestGuid[0] = player.Get(F_PLAYER_INV_SLOT_HEAD + 8);
        s_chestGuid[1] = player.Get(F_PLAYER_INV_SLOT_HEAD + 9);
        s_chestEntry = player.Get(F_PLAYER_VISIBLE_ITEM_1 + 8);
        player.Set(F_PLAYER_INV_SLOT_HEAD + 8, 0).Set(F_PLAYER_INV_SLOT_HEAD + 9, 0).Set(F_PLAYER_VISIBLE_ITEM_1 + 8, 0);
        Update().Values(player, { static_cast<uint16_t>(F_PLAYER_INV_SLOT_HEAD + 8), static_cast<uint16_t>(F_PLAYER_INV_SLOT_HEAD + 9), static_cast<uint16_t>(F_PLAYER_VISIBLE_ITEM_1 + 8) }).Send();
    });
    Step(script, 1500, "and puts it on", [] {
        Thing& player = g_server.player;
        player.Set(F_PLAYER_INV_SLOT_HEAD + 8, s_chestGuid[0]).Set(F_PLAYER_INV_SLOT_HEAD + 9, s_chestGuid[1]).Set(F_PLAYER_VISIBLE_ITEM_1 + 8, s_chestEntry);
        Update().Values(player, { static_cast<uint16_t>(F_PLAYER_INV_SLOT_HEAD + 8), static_cast<uint16_t>(F_PLAYER_INV_SLOT_HEAD + 9), static_cast<uint16_t>(F_PLAYER_VISIBLE_ITEM_1 + 8) }).Send();
    });

    // ---- Weapons drawn and put away.
    Step(script, 3000, "the guard draws its sword and its shield", [] { Sheath(s_guard, 1); });
    Step(script, 3000, "the guard takes its bow", [] { Sheath(s_guard, 2); });
    Step(script, 3000, "the guard puts its weapons away", [] { Sheath(s_guard, 0); });
    Step(script, 3000, "the friend draws its weapons", [] { Sheath(s_friend, 1); });
    Step(script, 3000, "the friend takes its bow", [] { Sheath(s_friend, 2); });
    Step(script, 3000, "the friend puts its weapons away", [] { Sheath(s_friend, 0); });
    // The server changes the weapons of the character itself in the fourth part.
    Step(script, 3000, "the guard draws its weapons and goes out of range", [] {
        Sheath(s_guard, 1);
        Update().OutOfRange({ s_guard.guid }).Send();
    });
    Step(script, 3000, "the guard returns, weapons drawn", [] { Update().Create(s_guard).Send(); });
    Step(script, 3000, "the guard puts them away", [] { Sheath(s_guard, 0); });

    StepsEnd(script);
}

// The second part: mounts, a unit gone before its models are read, fades, tints, flashes.
static void SceneLooks2(Script& script) {
    StepsStart(script);
    uint64_t self = g_server.player.guid;

    // ---- Mount and dismount.
    Step(script, 2000, "the rider mounts", [] { Change(s_rider, F_UNIT_MOUNTDISPLAYID, s_horseDisplay); });
    Step(script, 2000, "the rider dismounts", [] { Change(s_rider, F_UNIT_MOUNTDISPLAYID, 0); });
    Step(script, 2000, "the friend mounts", [] { Change(s_friend, F_UNIT_MOUNTDISPLAYID, s_horseDisplay); });
    Step(script, 2000, "the friend takes the display of a bear on its mount", [] { Change(s_friend, F_UNIT_DISPLAYID, s_bearDisplay); });
    Step(script, 2000, "and its own again", [] { Change(s_friend, F_UNIT_DISPLAYID, s_friend.Get(F_UNIT_NATIVEDISPLAYID)); });
    Step(script, 2000, "the friend dismounts", [] { Change(s_friend, F_UNIT_MOUNTDISPLAYID, 0); });
    Step(script, 2000, "the character mounts", [] { Change(g_server.player, F_UNIT_MOUNTDISPLAYID, s_horseDisplay); });
    Step(script, 2000, "the character dismounts", [] { Change(g_server.player, F_UNIT_MOUNTDISPLAYID, 0); });
    Step(script, 2000, "the rider mounts and dismounts in one message", [] {
        Update update;
        s_rider.Set(F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
        update.Values(s_rider, { F_UNIT_MOUNTDISPLAYID });
        s_rider.Set(F_UNIT_MOUNTDISPLAYID, 0);
        update.Values(s_rider, { F_UNIT_MOUNTDISPLAYID });
        update.Send();
    });
    Step(script, 2000, "the rider mounts and goes out of range in one message", [] {
        s_rider.Set(F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
        Update().Values(s_rider, { F_UNIT_MOUNTDISPLAYID }).OutOfRange({ s_rider.guid }).Send();
    });
    Step(script, 2000, "the rider returns on its mount", [] { Update().Create(s_rider).Send(); });
    Step(script, 2000, "the rider is destroyed on its mount", [] { SendDestroy(s_rider.guid, false); });
    Step(script, 2000, "a new rider, on its mount", [] { Update().Create(s_rider, true).Send(); });
    Step(script, 2000, "it dismounts", [] { Change(s_rider, F_UNIT_MOUNTDISPLAYID, 0); });

    // ---- A unit that comes, mounted and armed, and is gone before its models are read.
    script.After(50, "a late one arrives on a mount and is destroyed in the next message", [] {
        s_late.Set(F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
        Update().Create(s_late, true).Send();
        SendDestroy(s_late.guid, false);
    });
    script.After(50, "a late one arrives on a mount, changes its display and goes out of range, frame after frame", [] { Update().Create(s_late, true).Send(); });
    script.After(0, "its display", [] { Change(s_late, F_UNIT_DISPLAYID, s_wolfDisplay); });
    script.After(0, "its mount", [] { Change(s_late, F_UNIT_MOUNTDISPLAYID, 0); });
    script.After(0, "out of range", [] { Update().OutOfRange({ s_late.guid }).Send(); });
    script.After(3000, "what is kept and seen", Drain);
    Step(script, 2000, "the late one returns", [] { Update().Create(s_late).Send(); });
    Step(script, 2000, "and is destroyed", [] { SendDestroy(s_late.guid, false); });

    // ---- Faded, tinted, flashed.
    Step(script, 2000, "the shade gets an aura that fades it", [] { SendAuras(s_shade.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false); });
    Step(script, 2000, "and one that tints it", [] { SendAuras(s_shade.guid, { { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false); });
    Step(script, 2000, "the one that fades it goes: it is seen again", [] { SendAuras(s_shade.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false); });
    Step(script, 2000, "and the other", [] { SendAuras(s_shade.guid, { { 1, 0, 0, 0, 0, 0, 0 } }, false); });
    Step(script, 2000, "the friend mounts and gets both", [] {
        Change(s_friend, F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
        SendAuras(s_friend.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 }, { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false);
    });
    Step(script, 2000, "the friend loses both and dismounts", [] {
        SendAuras(s_friend.guid, { { 0, 0, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0 } }, false);
        Change(s_friend, F_UNIT_MOUNTDISPLAYID, 0);
    });
    Step(script, 2000, "the character gets both", [self] { SendAuras(self, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 }, { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false); });
    Step(script, 2000, "and loses both", [self] { SendAuras(self, { { 0, 0, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0 } }, false); });
    script.After(50, "the wolf and the friend flash", [] {
        SendKit(s_wolf.guid, s_flashKit);
        SendKit(s_friend.guid, s_flashKit);
    });
    script.After(100, "during the flash", Drain);
    // The flash of the kit waits half a second, then fades for as long: this look falls in its second half. Nothing is
    // written here: the colour of the model is between two values, and where it is hangs on the frame.
    script.After(590, "in the second half of the flash", CheckBoxes);
    script.After(s_flashMs + 1500, "after the flash", Drain);
    script.After(50, "the wolf flashes and goes out of range", [] {
        SendKit(s_wolf.guid, s_flashKit);
        Update().OutOfRange({ s_wolf.guid }).Send();
    });
    script.After(s_flashMs + 1500, "after the time of the flash", Drain);
    Step(script, 2000, "the wolf returns", [] { Update().Create(s_wolf).Send(); });
    script.After(50, "the wolf flashes and is destroyed", [] {
        SendKit(s_wolf.guid, s_flashKit);
        SendDestroy(s_wolf.guid, false);
    });
    script.After(1000, "destroyed", Drain);
    Step(script, 2000, "a new wolf", [] { Update().Create(s_wolf, true).Send(); });

    if (s_proceduralKit) {
        // Half a second to the alpha of the kit, which is held at least 800 ms.
        script.After(50, "the shade fades by itself", [] { SendKit(s_shade.guid, s_proceduralKit); });
        script.After(900, "while its alpha is held", Drain);
        script.After(s_proceduralMs + 2500, "after its fade", Drain);
    }

    StepsEnd(script);
}

// The third part: death, arrival and departure, the interface loaded again, another map, out and in again.
static void SceneLooks3(Script& script) {
    StepsStart(script);

    // ---- Death.
    Step(script, 3000, "the wolf dies", [] { Change(s_wolf, F_UNIT_HEALTH, 0); });
    Step(script, 3000, "the friend dies, weapons drawn", [] {
        Sheath(s_friend, 1);
        Change(s_friend, F_UNIT_HEALTH, 0);
    });
    Step(script, 3000, "both live again", [] {
        Change(s_wolf, F_UNIT_HEALTH, s_wolf.Get(F_UNIT_MAXHEALTH));
        Change(s_friend, F_UNIT_HEALTH, s_friend.Get(F_UNIT_MAXHEALTH));
        Sheath(s_friend, 0);
    });

    // ---- Arrival and departure.
    Step(script, 2500, "the shade, the friend and the chest go out of range", [] { Update().OutOfRange({ s_shade.guid, s_friend.guid, s_chest.guid }).Send(); });
    Step(script, 2500, "they return", [] { Update().Create(s_shade).Create(s_friend).Create(s_chest).Send(); });
    Step(script, 2500, "the shade and the chest are destroyed", [] {
        SendDestroy(s_shade.guid, false);
        SendDestroy(s_chest.guid, false);
    });
    Step(script, 2500, "a new shade and a new chest", [] { Update().Create(s_shade, true).Create(s_chest, true).Send(); });

    // ---- The interface is loaded again, with models of players in windows.
    StepsWindow(script);
    Step(script, 2000, "units mount, draw, change and have their auras", GiveAll);
    script.After(50, "the interface is loaded again", [] {
        CheckEntities("before the interface is loaded again");
        s_listening = false;
        RunLua("ScriptedWorldLooks_Loaded = nil");
        RunLua("ReloadUI()");
    });
    script.When("the interface is loaded again", [] {
        std::string loaded;
        return LuaGlobal("ScriptedWorldLooks_Loaded", loaded) && loaded == "loaded";
    }, 60000, SetUp);
    script.After(3000, "how long the interface takes is not the same in two runs: what the new addon saw until now is not compared", [] {
        CheckEntities("after the interface was loaded again");
        CGGameUI::Target(WOWGUID{ s_friend.guid });
        CGGameUI::SetFocusTarget(WOWGUID{ s_wolf.guid });
        Drain();
        s_listening = true;
    });
    StepsWindow(script);
    Step(script, 2000, "the friend dismounts, the wolf is itself again", [] {
        Change(s_friend, F_UNIT_MOUNTDISPLAYID, 0);
        Change(s_wolf, F_UNIT_DISPLAYID, s_wolfDisplay);
    });

    // ---- Another map, while units hold all of it.
    Step(script, 2000, "units mount, draw, change and have their auras", GiveAll);
    script.After(50, "the server moves the character to another map", [] {
        s_listening = false;
        s_place = OTHER_PLACE;
        // How long the world takes to load a second time is not the same in two runs, and the client writes its clock
        // in these two.
        LinkTraceWithoutBytes(CMSG_TIME_SYNC_RESPONSE);
        LinkTraceWithoutBytes(MSG_MOVE_FALL_LAND);
        ServerChangeMap(1, OTHER_PLACE[0], OTHER_PLACE[1], OTHER_PLACE[2], OTHER_PLACE[3]);
    });
    script.When("the character is on the other map", [] { return InWorld() && MapOfManager() == 1 && HasObject(g_server.player.guid); }, 120000, [] { CheckEntities("on the other map"); });
    script.When("its models are read", Loaded, 60000);
    script.After(3000, "the character alone", Drain);
    StepsPeople(script);
    Step(script, 2000, "the rider mounts there", [] { Change(s_rider, F_UNIT_MOUNTDISPLAYID, s_horseDisplay); });

    // ---- Out to the list of characters while units hold all of it, and in again.
    Step(script, 2000, "units mount, draw, change and have their auras; two are out of range", [] {
        GiveAll();
        Change(g_server.player, F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
        Update().OutOfRange({ s_rider.guid, s_shade.guid }).Send();
    });
    script.After(50, "the character leaves", [] {
        s_listening = false;
        Unit character = UnitOf(g_server.player.guid);
        s_waiting = character ? KeptBy(character).component : nullptr;
        g_server.player.Set(F_UNIT_MOUNTDISPLAYID, 0);
    });
    StepsLogout(script);
    script.After(200, "nothing of the units is left, and the component of the character waits for it", [] {
        CheckNothingLeft();
        Trace("  the component of the character waits at the list of characters: %s", CCharacterComponent::m_activePlayerComponent ? "yes" : "no");
        Check(CCharacterComponent::m_activePlayerComponent == s_waiting, "the component that waits is the one the character had");
    });
    script.After(1000, "enter the world again", [] { RunLua("SelectCharacter(1) EnterWorld()"); });
    script.When("the character is in the world a second time", InWorld, 300000, [] {
        Check(HasObject(g_server.player.guid), "the client has the character");
        CheckEntities("in the world a second time");
    });
    script.When("its models are read", Loaded, 60000);
    script.After(3000, "the character alone", [] {
        SetUp();
        Drain();
    });
    StepsPeople(script);
    Step(script, 2000, "the rider mounts, the guard draws", [] {
        Change(s_rider, F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
        Sheath(s_guard, 1);
    });
    StepsEnd(script);
}

// PendingSpellCast::OnSpellGo: the caster twice, the count of the cast, the spell, its flags, the time of the server,
// who was hit, who was missed, the target. The caster casts at itself.
static void SendGo(uint64_t caster, uint32_t spell) {
    Out out;
    out.Packed(caster).Packed(caster).U8(0).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(ClockNow());
    out.U8(1).U64(caster).U8(0);
    out.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_UNIT)).Packed(caster);
    out.Send(SMSG_SPELL_GO);
}

// A fade, looked at in its middle, then after its end.
static void StepsFade(Script& script, const char* text, const Thing* thing, std::function<void()> action) {
    script.After(50, text, [thing, action] {
        NoteAlpha(thing->guid);
        action();
    });
    script.After(400, "in the middle of the fade", CheckMidFade);
    script.After(2000, "what is kept and seen", Drain);
}

static void StartsToAppear(const Thing& unit) {
    SendSpellStart(unit.guid, 0, s_appearSpell, s_appearMs, unit.guid);
    Appears(unit.guid, true);
}

// While the cast lasts a mount appears under the unit. How far it is hangs on when its model was read: only a fault is
// written. With the files of the game the mount never comes to its end by itself: no model of a rider has the events
// that say when it rises, and the model of the mount that appears plays no birth to its end. Each cast of the scene
// ends a mount that is still appearing.
static void CheckAppearing(const Thing& thing) {
    Unit unit = UnitOf(thing.guid);
    const MountTransitionObject* appearing = unit ? Units::Mount(unit).m_transitionObject : nullptr;
    Fault(appearing != nullptr, "a mount appears under %s while it casts", thing.name.c_str());

    if (appearing) {
        Log("measure: the mount under %s: flags %d, the spell that ends it %u", thing.name.c_str(), static_cast<int32_t>(appearing->m_flags), Units::Mount(unit).m_transitionSpellId);
    }

    CheckBoxes();
}

// The friend casts the spell, a mount appears under it, then `end` happens `afterMs` later.
static void StepsAppear(Script& script, const char* text, uint32_t afterMs, const char* endText, std::function<void()> end) {
    script.After(50, text, [] { StartsToAppear(s_friend); });
    script.After(afterMs, "while the mount appears", [] { CheckAppearing(s_friend); });
    script.After(50, endText, [end] {
        // Before the end: a unit that goes is no longer found by its GUID.
        Appears(s_friend.guid, false);
        end();
    });
    script.After(100, "the client took it", [] {});
    script.When("the models asked for are read", Loaded, 60000);
    script.After(4000, "what is kept and seen", Drain);
}

// The fourth part: the weapons of the character, a fade in its middle, another way to sit, a mount that appears.
static void SceneLooks4(Script& script) {
    StepsStart(script);
    uint64_t self = g_server.player.guid;
    s_appearSpell = SpellThatHasAMountAppear(s_appearCreature, s_appearMs);
    s_sitSpell = SpellThatChangesHowTheRiderSits(s_sitAnim);
    s_sits.clear();
    s_appearing.clear();
    script.After(50, "the spells of this part", [] {
        Trace("spells: one that has a mount appear under its caster %u, the creature %u, cast in %u ms; one that changes how the rider sits %u, with animation %d", s_appearSpell, s_appearCreature, s_appearMs,
            s_sitSpell, s_sitAnim);
        Check(s_appearSpell && s_sitSpell, "the files of the game have each spell");
        g_server.creatures[s_appearCreature] = { "Look Steed", "", 7, s_horseDisplay };
    });

    // ---- The server changes how the character carries its weapons.
    Step(script, 3000, "the server has the character draw its weapons", [] { Sheath(g_server.player, 1); });
    Step(script, 3000, "the server has the character take its ranged weapon", [] { Sheath(g_server.player, 2); });
    Step(script, 3000, "the server has the character put them away", [] { Sheath(g_server.player, 0); });

    // ---- A fade, looked at in its middle.
    StepsFade(script, "the shade gets an aura that fades it", &s_shade, [] { SendAuras(s_shade.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false); });
    StepsFade(script, "the aura goes: it is seen again", &s_shade, [] { SendAuras(s_shade.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false); });

    // ---- An aura that changes how the rider sits: the unit keeps it on foot, between two mounts.
    Step(script, 2000, "the character gets an aura that changes how it sits", [self] {
        s_sits.insert(self);
        SendAuras(self, { { 0, s_sitSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false);
    });
    Step(script, 2000, "the character mounts", [] { Change(g_server.player, F_UNIT_MOUNTDISPLAYID, s_horseDisplay); });
    Step(script, 4000, "the character dismounts and keeps the aura", [] { Change(g_server.player, F_UNIT_MOUNTDISPLAYID, 0); });
    Step(script, 2000, "the character mounts again", [] { Change(g_server.player, F_UNIT_MOUNTDISPLAYID, s_horseDisplay); });
    Step(script, 2000, "the aura goes on the mount", [self] {
        s_sits.erase(self);
        SendAuras(self, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
    });
    Step(script, 4000, "the character dismounts", [] { Change(g_server.player, F_UNIT_MOUNTDISPLAYID, 0); });
    Step(script, 2000, "the character gets the aura on foot", [self] {
        s_sits.insert(self);
        SendAuras(self, { { 0, s_sitSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false);
    });
    Step(script, 4000, "and loses it on foot", [self] {
        s_sits.erase(self);
        SendAuras(self, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
    });
    // Another unit keeps the way to sit of the aura when the aura goes: the client takes it back for the character
    // alone. The rider has it from here to the end of the scene.
    Step(script, 2000, "the rider gets the aura and mounts", [] {
        s_sits.insert(s_rider.guid);
        SendAuras(s_rider.guid, { { 0, s_sitSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false);
        Change(s_rider, F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
    });
    Step(script, 4000, "the rider loses the aura and dismounts", [] {
        SendAuras(s_rider.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
        Change(s_rider, F_UNIT_MOUNTDISPLAYID, 0);
    });

    // ---- A mount that appears under the friend while it casts.
    StepsAppear(script, "the friend casts a spell that has a mount appear under it", s_appearMs + 500, "the cast ends: the friend is mounted", [] {
        SendGo(s_friend.guid, s_appearSpell);
        Change(s_friend, F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
    });
    Step(script, 4000, "the friend dismounts", [] {
        Change(s_friend, F_UNIT_MOUNTDISPLAYID, 0);
        OnFootNow(s_friend.guid);
    });
    StepsAppear(script, "the friend casts it again", 700, "the cast fails", [] { SendSpellFailure(s_friend.guid, 0, s_appearSpell, 0); });
    StepsAppear(script, "the friend casts it again", 700, "the friend goes out of range", [] { Update().OutOfRange({ s_friend.guid }).Send(); });
    Step(script, 2000, "the friend returns", [] { Update().Create(s_friend).Send(); });
    StepsAppear(script, "the friend casts it again", 700, "the friend is destroyed", [] { SendDestroy(s_friend.guid, false); });
    Step(script, 2000, "a new friend", [] { Update().Create(s_friend, true).Send(); });

    // ---- Out to the list of characters while a mount appears under the friend and under the character, a rider sits
    // its other way and the shade fades.
    script.After(50, "the rider sits its other way on a mount, the shade is faded, the friend and the character cast", [] {
        SendAuras(s_rider.guid, { { 0, s_sitSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false);
        Change(s_rider, F_UNIT_MOUNTDISPLAYID, s_horseDisplay);
        SendAuras(s_shade.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false);
        StartsToAppear(s_friend);
        StartsToAppear(g_server.player);
    });
    script.After(100, "the client took it", [] {});
    script.When("the models asked for are read", Loaded, 60000);
    script.After(600, "while the mounts appear", [] {
        CheckAppearing(s_friend);
        CheckAppearing(g_server.player);
    });
    script.After(50, "the character leaves", [] { s_listening = false; });
    StepsLogout(script);
    script.After(200, "nothing of the units is left", CheckNothingLeft);
    StepsQuit(script);
}

static SceneEntry s_looks1("looks-1", "how units look, first part: a display that changes and comes back, equipment one piece at a time, weapons drawn and put away; out to the list of characters", SceneLooks1);
static SceneEntry s_looks2("looks-2", "how units look, second part: mounts, a unit gone before its models are read, fades, tints, flashes; out to the list of characters", SceneLooks2);
static SceneEntry s_looks3("looks-3", "how units look, third part: death; units that go, return, are destroyed; the interface loaded again with models in windows; another map; out to the list of characters and in again", SceneLooks3);
static SceneEntry s_looks4("looks-4", "how units look, fourth part: the weapons of the character changed by the server; a fade looked at in its middle; an aura that changes how a rider sits; a mount that appears by a spell, to its end, then with a cast that fails, a unit that goes out of range, one that is destroyed; out to the list of characters", SceneLooks4);
