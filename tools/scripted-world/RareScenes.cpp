#include "tools/scripted-world/ScriptedWorld.h"

#include "engine/models/M2Model.h"
#include "game/data/dbc/DBClient.h"
#include "game/ecs/Ecs.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitCombat_C.h"
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitCombatRound.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitThreats.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/spells/PendingSpellCastData.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/sound/SoundInterface2Internal.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "tools/scripted-world/Fields.h"
#include <cmath>
#include <cstdlib>
#include <map>

// Scene "rare": what few units have, as a player and an addon meet it. The threat lists of units, the rounds of a fight
// and the sounds a unit holds: the server fills them, empties them, and has the units go out of range, return, die, be
// destroyed, while the interface is loaded again, the map changes and the character leaves and comes back. The addon
// ScriptedWorldRare writes what the script functions answer inside each event; the scene adds what the client holds for
// each unit and the sounds and the texts over heads that were asked for.
//
// The frame a model is read from the disk is not the same in two runs, and the end of a round comes with an event of
// the animation. So the units stand there, and the scene waits for their models, before anything is asked of them.

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static const float OTHER_PLACE[4] = { 1629.36f, -4373.39f, 31.26f, 3.5f };

enum : uint16_t {
    F_UNIT_SUMMON = F_UNIT + CGUnitData::UNIT_FIELD_SUMMON,
    F_UNIT_SUMMONEDBY = F_UNIT + CGUnitData::UNIT_FIELD_SUMMONEDBY,
    F_UNIT_PETNUMBER = F_UNIT + CGUnitData::UNIT_FIELD_PETNUMBER,
};

enum : uint32_t {
    FACTION_MONSTER = 14,  // hated by everybody
    FACTION_FRIENDLY = 35, // a friend of everybody
};

static const float* s_place = PLACE;
static Thing s_wolf, s_bear, s_spirit, s_guard, s_hound, s_friend;
static std::vector<Thing> s_pack;
static Thing s_cart, s_rider;
static bool s_listening;
static bool s_showEffects;

// A point in front of the character, `front` yards away and `side` to its left.
static void At(float front, float side, float& x, float& y) {
    x = s_place[0] + front * cosf(s_place[3]) - side * sinf(s_place[3]);
    y = s_place[1] + front * sinf(s_place[3]) + side * cosf(s_place[3]);
}

static const CreatureSoundDataRec* SoundOf(const CreatureDisplayInfoRec* display) {
    const CreatureSoundDataRec* sound = g_creatureSoundDataDB.GetRecord(display->m_soundID);

    if (!sound) {
        CreatureModelDataRec* model = g_creatureModelDataDB.GetRecord(display->m_modelID);
        sound = model ? g_creatureSoundDataDB.GetRecord(model->m_soundID) : nullptr;
    }

    return sound;
}

enum Voice : uint32_t {
    VOICE_AGGRO,  // cries out when it sees an enemy, and has no sound that loops
    VOICE_LOOP,   // has a sound that loops while it lives
    VOICE_PET,    // answers the orders of a master
    VOICE_HELLO,  // greets who clicks on it
};

// The first display of a creature that has this voice, from the files of the game.
static uint32_t DisplayWith(Voice voice) {
    for (int32_t i = 0; i < g_creatureDisplayInfoDB.GetNumRecords(); i++) {
        CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecordByIndex(i);

        if (display->m_modelID <= 0 || display->m_extendedDisplayInfoID) {
            continue;
        }

        const CreatureSoundDataRec* sound = SoundOf(display);
        NPCSoundsRec* greetings = g_npcSoundsDB.GetRecord(display->m_npcsoundID);
        bool found = false;

        switch (voice) {
            case VOICE_AGGRO:
                found = sound && sound->m_soundAggroID && sound->m_soundDeathID && !sound->m_loopSoundID;
                break;
            case VOICE_LOOP:
                found = sound && sound->m_loopSoundID && SI2::GetSoundKitDef(sound->m_loopSoundID);
                break;
            case VOICE_PET:
                found = sound && sound->m_soundPetAttackID && sound->m_soundPetOrderID && !sound->m_loopSoundID;
                break;
            case VOICE_HELLO:
                found = greetings && greetings->m_SoundID[NPCSOUND_HELLO] && greetings->m_SoundID[NPCSOUND_PISSED] && !(sound && sound->m_loopSoundID);
                break;
        }

        if (found) {
            return static_cast<uint32_t>(display->m_ID);
        }
    }

    return 0;
}

static Thing Make(uint32_t low, const char* name, float front, float side, uint32_t faction, uint32_t display) {
    uint32_t entry = 920000 + low;
    g_server.creatures[entry] = { name, "", 7, display };
    float x, y;
    At(front, side, x, y);
    Thing unit = MakeUnit(entry, low, name, x, y, s_place[2], s_place[3] + 3.14159f);
    unit.Set(F_UNIT_FACTIONTEMPLATE, faction).Set(F_UNIT_DISPLAYID, display).Set(F_UNIT_NATIVEDISPLAYID, display);
    return unit;
}

static void MakePeople() {
    uint32_t aggro = DisplayWith(VOICE_AGGRO);
    uint32_t loop = DisplayWith(VOICE_LOOP);
    uint32_t pet = DisplayWith(VOICE_PET);
    uint32_t hello = DisplayWith(VOICE_HELLO);
    Trace("displays: one that cries out %u, one that hums %u, one that obeys %u, one that greets %u", aggro, loop, pet, hello);
    Check(aggro && loop && pet && hello, "the files of the game have a display for each voice");
    s_wolf = Make(100, "Rare Wolf", 6.0f, -2.0f, FACTION_MONSTER, aggro);
    s_bear = Make(101, "Rare Bear", 8.0f, 2.0f, FACTION_MONSTER, aggro);
    s_spirit = Make(102, "Rare Spirit", 11.0f, 0.0f, FACTION_MONSTER, loop);
    s_guard = Make(103, "Rare Guard", 5.0f, 4.0f, FACTION_FRIENDLY, hello);
    s_hound = Make(104, "Rare Hound", 3.0f, -3.0f, FACTION_FRIENDLY, pet);
    s_hound.SetGuid(F_UNIT_SUMMONEDBY, g_server.player.guid).Set(F_UNIT_PETNUMBER, 77);
    float x, y;
    At(7.0f, -5.0f, x, y);
    s_friend = MakePlayer(6200, "Rarefriend", x, y, s_place[2], s_place[3]);
    s_pack.clear();

    for (uint32_t i = 0; i < 10; i++) {
        char name[32];
        snprintf(name, sizeof(name), "Pack %02u", i);
        s_pack.push_back(Make(200 + i, name, 14.0f + 2.0f * static_cast<float>(i / 5), -4.0f + 2.0f * static_cast<float>(i % 5), FACTION_MONSTER, aggro));
    }
}

static std::vector<const Thing*> People() {
    std::vector<const Thing*> people = { &s_wolf, &s_bear, &s_spirit, &s_guard, &s_hound, &s_friend };

    for (const Thing& one : s_pack) {
        people.push_back(&one);
    }

    return people;
}

static void SendPeople() {
    Update update;

    for (const Thing* thing : People()) {
        update.Create(*thing);
    }

    // The wolf looks at the friend: "targettarget" names the friend while the wolf is the target.
    s_wolf.SetGuid(F_UNIT_TARGET, s_friend.guid);
    update.Values(s_wolf, { F_UNIT_TARGET, static_cast<uint16_t>(F_UNIT_TARGET + 1) });
    g_server.player.SetGuid(F_UNIT_SUMMON, s_hound.guid);
    update.Values(g_server.player, { F_UNIT_SUMMON, static_cast<uint16_t>(F_UNIT_SUMMON + 1) });
    update.Send();
}

static Unit UnitOf(uint64_t guid) {
    return Unit::Find(WOWGUID{ guid });
}

static Unit UnitOf(const Thing& thing) {
    return UnitOf(thing.guid);
}

static bool Loaded() {
    for (const Thing* thing : People()) {
        Unit unit = UnitOf(*thing);

        if (!unit || !unit->GetObjectModel() || !unit->GetObjectModel()->IsLoaded(0, 0)) {
            return false;
        }
    }

    Player self = ClntObjMgrGetActivePlayerObj();
    return self && self->GetObjectModel() && self->GetObjectModel()->IsLoaded(0, 0);
}

// The name the scene gave who has this GUID.
static std::string NameOf(uint64_t guid) {
    if (!guid) {
        return "nobody";
    }

    if (guid == g_server.player.guid) {
        return "the character";
    }

    for (const Thing* thing : People()) {
        if (thing->guid == guid) {
            return thing->name;
        }
    }

    for (const Thing* thing : { &s_cart, &s_rider }) {
        if (thing->guid == guid) {
            return thing->name;
        }
    }

    char text[32];
    snprintf(text, sizeof(text), "a stranger %08X", static_cast<uint32_t>(guid));
    return text;
}

// ---- What the client holds for a unit: the three functions below are the only ones that know where.

// The threat list of a unit, in the order the client keeps it, after whom it attacks. A unit attacks somebody of its
// list: without a list nothing is written.
static std::string ThreatsOf(Unit unit) {
    std::string text;

    for (UnitThreat* entry = unit.State().m_threats ? unit.State().m_threats->m_list.m_fulllist.Head() : nullptr; entry; entry = unit.State().m_threats->m_list.m_fulllist.Next(entry)) {
        char one[96];
        snprintf(one, sizeof(one), " [%s status %u, %u%%, %d]", NameOf(entry->m_key.m_guid.m_guid).c_str(), entry->m_status, entry->m_percent, entry->m_threat);
        text += one;
    }

    if (!text.empty()) {
        text = "highest " + NameOf(Units::GetHighestThreatGuid(unit).m_guid) + ":" + text;
    }

    return text;
}

// The last round of a unit that attacks, while it waits for its end.
static const ATTACKROUNDINFO& RoundOf(Unit unit) {
    return Units::AttackRound(unit);
}

// The effects and the missiles a unit holds: the heads of its lists, and how many spell visuals wait for their time.
struct Held {
    const CEffect* fishingLine;
    const CEffect* auras;
    const CEffect* procs;
    const CMissile* toFire;
    const CMissile* stuck;
    const CEffect* mount;
    uint32_t later;
};

static Held HeldBy(Unit unit) {
    const UnitEffects& effects = Units::Effects(unit);
    return { effects.m_fishingLineEffect, effects.m_auraEffects, effects.m_procEffects, effects.m_missileList, effects.m_pendingMissiles, effects.m_mountTransitionEffect, effects.m_delayedSpellVisualKits.m_count };
}

static const char* const SOUND_NAMES[5] = { "the greeting", "the cry", "the order", "the emote", "the hum" };

// One of the five sounds a unit holds.
static SI2SoundHandle* SoundOf(Unit unit, uint32_t index) {
    if (!unit.State().m_sound) {
        return nullptr;
    }

    SI2SoundHandle* const sounds[5] = { &unit.State().m_sound->m_npcInteract, &unit.State().m_sound->m_npc, &unit.State().m_sound->m_ai, &unit.State().m_sound->m_reaction, &unit.State().m_sound->m_loop };
    return sounds[index];
}

// ---- What the scene knows a unit holds, from what it sent: asked of the unit at the steps where no clock of the
// computer decides. A unit that let go too early of what it keeps for these fails here. Only a fault is written.

template <typename... Args>
static void Must(bool ok, const char* format, Args... args) {
    if (!ok) {
        Check(false, format, args...);
    }
}

enum Kept : uint32_t {
    KEPT_FADE,    // the effect of an aura that fades its unit
    KEPT_TINT,    // the effect of an aura that tints its unit
    KEPT_TO_FIRE, // a missile it has still to fire
    KEPT_STUCK,   // a missile stuck in it
};

static void MustHold(uint64_t guid, Kept what) {
    static const char* const NAMES[] = { "the effect of the aura that fades it", "the effect of the aura that tints it", "the missile it has to fire", "the missile stuck in it" };
    Unit unit = UnitOf(guid);
    bool has = false;

    if (unit) {
        Held held = HeldBy(unit);
        has = (what == KEPT_FADE && held.auras) || (what == KEPT_TINT && held.procs) || (what == KEPT_TO_FIRE && held.toFire) || (what == KEPT_STUCK && held.stuck);
    }

    Must(has, "%s holds %s, as the scene left it", NameOf(guid).c_str(), NAMES[what]);
}

static void MustSound(const Thing& thing, uint32_t index) {
    Unit unit = UnitOf(thing);
    SI2SoundHandle* sound = unit ? SoundOf(unit, index) : nullptr;
    Must(sound && SI2::IsPlaying(sound), "%s holds %s, which the scene had it start", thing.name.c_str(), SOUND_NAMES[index]);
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

// What must hold of the boxes of every unit, in range or not. Only a fault is written.
static void CheckBoxes();

// What must hold once the character has left the world: nothing of any unit is left. Only a fault is written.
static void CheckNothingLeft() {
    Log("measure: %u checks of the boxes of units until now", s_boxChecks);
    for (uint32_t box = 0; box < Ecs::NUM_BOXES; box++) {
        Fault(Ecs::BoxCount(static_cast<Ecs::Box>(box)) == 0, "no box of kind %u is left once the character is out of the world: %u", box, Ecs::BoxCount(static_cast<Ecs::Box>(box)));
    }
}

// ----

static void EachUnit(const std::function<void(Unit, bool)>& look);

// One kind of box: the entity of each unit holds the one its unit points at and no other, a unit has one exactly while
// it has something to keep there, and the world counts as many as there are units with one. Where what a unit has to
// keep cannot be read without the box (sounds, effects), `needed` is null: MustSound and MustHold ask for what the
// scene knows is there, and the function of each of these boxes asks that an empty one goes.
static void CheckBoxesOf(Ecs::Box box, const char* name, const std::function<void*(Unit)>& pointer, const std::function<bool(Unit)>& needed) {
    uint32_t held = 0;
    EachUnit([&](Unit unit, bool inRange) {
        void* data = pointer(unit);
        held += data ? 1 : 0;
        std::string who = NameOf(unit->m_obj->m_guid.m_guid) + (inRange ? "" : " (out of range)");
        Fault(unit->m_entity != 0, "%s has an entity", who.c_str());
        Fault(Ecs::BoxOf(unit->m_entity, box) == data, "%s: the box of %s of its entity is the one the unit points at", who.c_str(), name);

        if (needed) {
            Fault((data != nullptr) == needed(unit), "%s: it has a box of %s (%s) exactly while it has something to keep there (%s)", who.c_str(), name, data ? "yes" : "no", needed(unit) ? "yes" : "no");
        }
    });
    Fault(Ecs::BoxCount(box) == held, "%u boxes of %s in the world for %u units that hold one", Ecs::BoxCount(box), name, held);
}

static void CheckBoxesNow() {
    CheckBoxesOf(Ecs::BOX_THREAT, "threat", [](Unit unit) -> void* { return unit.State().m_threats; },
        [](Unit unit) { return unit.State().m_threats && (unit.State().m_threats->m_highest.m_guid || unit.State().m_threats->m_list.m_fulllist.Head()); });
}

static void CheckBoxesOfRound() {
    CheckBoxesOf(Ecs::BOX_COMBAT_ROUND, "round", [](Unit unit) -> void* { return unit.State().m_attackRound; },
        [](Unit unit) { return unit.State().m_attackRound && (unit.State().m_attackRound->m_round.attacker.m_guid || unit.State().m_attackRound->m_round.victim.m_guid); });
    EachUnit([](Unit unit, bool) { Fault(!unit.State().m_attackRound || !unit.State().m_attackRound->m_held, "no function holds the round of %s between two frames", NameOf(unit->m_obj->m_guid.m_guid).c_str()); });
}

// A sound ends by the clock of the sound card, and its box goes at the next frame its unit is drawn: a box found
// silent is a fault only when it was silent at the check before too, on a unit in range.
static void CheckBoxesOfSound() {
    static std::map<uint64_t, void*> s_silent;
    std::map<uint64_t, void*> silent;
    CheckBoxesOf(Ecs::BOX_SOUND, "sound", [](Unit unit) -> void* { return unit.State().m_sound; }, nullptr);
    EachUnit([&](Unit unit, bool inRange) {
        if (unit.State().m_sound && unit.State().m_sound->IsSilent() && inRange) {
            uint64_t guid = unit->m_obj->m_guid.m_guid;
            auto before = s_silent.find(guid);
            Fault(before == s_silent.end() || before->second != unit.State().m_sound, "%s: its box of sound goes once it holds no sound", NameOf(guid).c_str());
            silent[guid] = unit.State().m_sound;
        }
    });
    s_silent = silent;
}

// The box of the effects goes at the next frame its unit is drawn after its last effect left: one found empty is a
// fault only when it was empty at the check before too, on a unit in range.
static void CheckBoxesOfEffects() {
    static std::map<uint64_t, void*> s_empty;
    std::map<uint64_t, void*> empty;
    CheckBoxesOf(Ecs::BOX_EFFECTS, "effects", [](Unit unit) -> void* { return unit.State().m_effects; }, nullptr);
    EachUnit([&](Unit unit, bool inRange) {
        if (unit.State().m_effects && unit.State().m_effects->HoldsNone() && inRange) {
            uint64_t guid = unit->m_obj->m_guid.m_guid;
            auto before = s_empty.find(guid);
            Fault(before == s_empty.end() || before->second != unit.State().m_effects, "%s: its box of effects goes once it holds none", NameOf(guid).c_str());
            empty[guid] = unit.State().m_effects;
        }
    });
    s_empty = empty;
}

static void EachUnit(const std::function<void(Unit, bool)>& look) {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();

    if (!mgr) {
        return;
    }

    for (CGObject_C* object = mgr->m_objects.Head(); object; object = mgr->m_objects.Next(object)) {
        if (object->IsA(TYPE_UNIT)) {
            look(Unit::From(object), true);
        }
    }

    for (CGObject_C* object = mgr->m_lazyCleanupObjects.Head(); object; object = mgr->m_lazyCleanupObjects.Next(object)) {
        if (object->IsA(TYPE_UNIT)) {
            look(Unit::From(object), false);
        }
    }
}

// What the client holds for the units of the scene, those in range then those that wait out of range, each in the
// order of the scene.
static void Show() {
    std::vector<uint64_t> guids = { g_server.player.guid };

    for (const Thing* thing : People()) {
        guids.push_back(thing->guid);
    }

    for (const Thing* thing : { &s_cart, &s_rider }) {
        if (thing->guid) {
            guids.push_back(thing->guid);
        }
    }

    for (uint32_t pass = 0; pass < 2; pass++) {
        for (uint64_t guid : guids) {
            EachUnit([&](Unit unit, bool inRange) {
                if (unit->m_obj->m_guid.m_guid != guid || inRange != (pass == 0)) {
                    return;
                }

                const char* where = inRange ? "" : " (out of range)";
                std::string threats = ThreatsOf(unit);

                if (!threats.empty()) {
                    Trace("  threat on %s%s: %s", NameOf(guid).c_str(), where, threats.c_str());
                }

                const ATTACKROUNDINFO& round = RoundOf(unit);

                if (round.attacker.m_guid || round.victim.m_guid) {
                    Trace("  round of %s%s: %s on %s, hit %08X, damage %d, state %u, blocked %u", NameOf(guid).c_str(), where, NameOf(round.attacker.m_guid).c_str(), NameOf(round.victim.m_guid).c_str(),
                        round.hitInfo, round.damage, static_cast<uint32_t>(round.victimState), round.blocked);
                }

                if (s_showEffects) {
                    Held held = HeldBy(unit);
                    std::string text;
                    char one[64];

                    for (const CEffect* effect = held.auras; effect; effect = effect->m_next) {
                        snprintf(one, sizeof(one), " [fade of spell %u to %.2f]", effect->m_spellId, effect->m_alpha);
                        text += one;
                    }

                    for (const CEffect* effect = held.procs; effect; effect = effect->m_next) {
                        snprintf(one, sizeof(one), " [tint of spell %u]", effect->m_spellId);
                        text += one;
                    }

                    for (const CMissile* missile = held.toFire; missile; missile = missile->m_next) {
                        snprintf(one, sizeof(one), " [missile to fire of spell %u, cast %u]", missile->m_spellID, missile->m_castID);
                        text += one;
                    }

                    for (const CMissile* missile = held.stuck; missile; missile = missile->m_next) {
                        snprintf(one, sizeof(one), " [missile stuck of spell %u]", missile->m_spellID);
                        text += one;
                    }

                    if (held.fishingLine) {
                        text += " [a fishing line]";
                    }

                    if (held.mount) {
                        text += " [a mount that appears]";
                    }

                    if (!text.empty()) {
                        Trace("  %s%s holds:%s", NameOf(guid).c_str(), where, text.c_str());
                    }
                }

                if (const CVehicle_C* vehicle = unit.State().m_vehicle) {
                    std::string riders;

                    for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
                        riders += " [" + NameOf(passenger->m_ownerGuid ? passenger->m_ownerGuid->m_guid : 0) + "]";
                    }

                    Trace("  %s%s is a vehicle: record %d, free seats %02X, its unit %s, carries:%s", NameOf(guid).c_str(), where, vehicle->m_vehicleRec ? vehicle->m_vehicleRec->m_id : 0, vehicle->m_freeSeatMask,
                        vehicle->m_unit == unit ? "itself" : "ANOTHER", riders.empty() ? " nobody" : riders.c_str());
                }

                if (const CVehiclePassenger_C* passenger = unit.State().m_vehiclePassenger) {
                    Trace("  %s%s is a passenger: of %s seat %u, on its way to %s seat %u, state %d, its unit %s", NameOf(guid).c_str(), where, NameOf(passenger->m_vehicleGuid.m_guid).c_str(), passenger->m_seat,
                        NameOf(passenger->m_transitionVehicleGuid.m_guid).c_str(), passenger->m_transitionSeat, static_cast<int32_t>(passenger->m_state), passenger->m_unit == unit ? "itself" : "ANOTHER");
                }
            });
        }
    }
}

// Which of its sounds a unit holds now. A sound ends by the clock of the sound card, not by the one of the scene: it is
// asked only where the answer cannot depend on it.
static void ShowSounds(const Thing& thing) {
    Unit unit = UnitOf(thing);

    if (!unit) {
        Trace("  %s is not there", thing.name.c_str());
        return;
    }

    std::string text;

    for (uint32_t i = 0; i < 5; i++) {
        if (SoundOf(unit, i) && SI2::IsPlaying(SoundOf(unit, i))) {
            text += std::string(text.empty() ? "" : ", ") + SOUND_NAMES[i];
        }
    }

    Trace("  %s holds: %s", thing.name.c_str(), text.empty() ? "no sound" : text.c_str());
}

static void CheckBoxes() {
    CheckBoxesNow();
    CheckBoxesOfRound();
    CheckBoxesOfSound();
    CheckBoxesOfEffects();
    CheckBoxesOf(Ecs::BOX_VEHICLE, "vehicle", [](Unit unit) -> void* { return unit.State().m_vehicle; }, [](Unit unit) { return unit.State().m_vehicle != nullptr; });
    CheckBoxesOf(Ecs::BOX_PASSENGER, "passenger", [](Unit unit) -> void* { return unit.State().m_vehiclePassenger; }, [](Unit unit) { return unit.State().m_vehiclePassenger != nullptr; });
}

static void TellNewUnits();

static void Drain() {
    TraceLines("ScriptedWorldRare_Lines");
    Show();
    CheckBoxes();
    TellNewUnits();
}

// ---- The linker's --wrap: what is asked of the sound and of the texts over heads, while the scene listens.

extern "C" SI2_RESULT __real__ZN3SI212PlaySoundKitEiPK8C3VectorP14SI2SoundHandleP21SE2SoundKitPropertiesjPjii(int32_t soundKitId, const C3Vector* position, SI2SoundHandle* object,
    SE2SoundKitProperties* properties, uint32_t advancedId, uint32_t* soundId, int32_t checkDistance, BOOL keepPlaying);
extern "C" SI2_RESULT __real__ZN3SI211PlayUISoundEi(int32_t soundKitId);
extern "C" void __real__ZN3SI212PlayHitSoundEPK17CGUnitVirtualItemiiPK8C3Vectori(const CGUnitVirtualItem* weapon, int32_t impactType, int32_t crit, const C3Vector* position, int32_t self);
extern "C" SI2_RESULT __real__ZN3SI215PlayMissedSoundEbPK8C3Vectori(bool oneHand, const C3Vector* position, int32_t self);
extern "C" SI2_RESULT __real__ZN3SI221PlayWeaponSwooshSoundE22WEAPONSWING_SOUNDTYPESiPK8C3Vectorii(WEAPONSWING_SOUNDTYPES type, int32_t crit, const C3Vector* position, int32_t quiet, int32_t self);
extern "C" void __real__Z20PlayerNameCreateTextP14PLAYERNAMEDESCjPKcPK9CImVectorPKi(PLAYERNAMEDESC* desc, uint32_t type, const char* text, const CImVector* color, const int32_t* pvpRank);

// A kit that does not exist is written without its number: the client may ask for one with a number it read nowhere.
static std::string KitName(int32_t soundKitId) {
    SOUNDKITDEF* def = SI2::GetSoundKitDef(soundKitId);
    return def && def->m_name ? "kit " + std::to_string(soundKitId) + " " + def->m_name : "a kit that does not exist";
}

// A sound asked for with a place to keep it: written when the place is one of the five of a unit of the scene.
extern "C" SI2_RESULT __wrap__ZN3SI212PlaySoundKitEiPK8C3VectorP14SI2SoundHandleP21SE2SoundKitPropertiesjPjii(int32_t soundKitId, const C3Vector* position, SI2SoundHandle* object,
    SE2SoundKitProperties* properties, uint32_t advancedId, uint32_t* soundId, int32_t checkDistance, BOOL keepPlaying) {
    SI2_RESULT result = __real__ZN3SI212PlaySoundKitEiPK8C3VectorP14SI2SoundHandleP21SE2SoundKitPropertiesjPjii(soundKitId, position, object, properties, advancedId, soundId, checkDistance, keepPlaying);

    if (s_listening && object) {
        EachUnit([&](Unit unit, bool inRange) {
            for (uint32_t i = 0; i < 5; i++) {
                if (SoundOf(unit, i) == object) {
                    Trace("  sound: %s of %s%s: %s, %s, answer %d, %s", SOUND_NAMES[i], NameOf(unit->m_obj->m_guid.m_guid).c_str(), inRange ? "" : " (out of range)", KitName(soundKitId).c_str(),
                        position ? "at its place" : "at the listener", static_cast<int32_t>(result), SI2::IsPlaying(object) ? "it plays" : "it does not play");
                }
            }
        });
    }

    return result;
}

extern "C" SI2_RESULT __wrap__ZN3SI211PlayUISoundEi(int32_t soundKitId) {
    if (s_listening) {
        Trace("  sound of the interface: %s", KitName(soundKitId).c_str());
    }

    return __real__ZN3SI211PlayUISoundEi(soundKitId);
}

extern "C" void __wrap__ZN3SI212PlayHitSoundEPK17CGUnitVirtualItemiiPK8C3Vectori(const CGUnitVirtualItem* weapon, int32_t impactType, int32_t crit, const C3Vector* position, int32_t self) {
    if (s_listening) {
        Trace("  sound of a hit: %s, on impact type %d, %s, %s", weapon ? "a weapon" : "no weapon", impactType, crit ? "critical" : "plain", self ? "of the character" : "of others");
    }

    __real__ZN3SI212PlayHitSoundEPK17CGUnitVirtualItemiiPK8C3Vectori(weapon, impactType, crit, position, self);
}

extern "C" SI2_RESULT __wrap__ZN3SI215PlayMissedSoundEbPK8C3Vectori(bool oneHand, const C3Vector* position, int32_t self) {
    if (s_listening) {
        Trace("  sound of a miss: %s, %s", oneHand ? "one hand" : "two hands", self ? "of the character" : "of others");
    }

    return __real__ZN3SI215PlayMissedSoundEbPK8C3Vectori(oneHand, position, self);
}

extern "C" SI2_RESULT __wrap__ZN3SI221PlayWeaponSwooshSoundE22WEAPONSWING_SOUNDTYPESiPK8C3Vectorii(WEAPONSWING_SOUNDTYPES type, int32_t crit, const C3Vector* position, int32_t quiet, int32_t self) {
    if (s_listening) {
        Trace("  sound of a swing: type %d, %s, %s, %s", static_cast<int32_t>(type), crit ? "critical" : "plain", quiet ? "quiet" : "loud", self ? "of the character" : "of others");
    }

    return __real__ZN3SI221PlayWeaponSwooshSoundE22WEAPONSWING_SOUNDTYPESiPK8C3Vectorii(type, crit, position, quiet, self);
}

extern "C" void __wrap__Z20PlayerNameCreateTextP14PLAYERNAMEDESCjPKcPK9CImVectorPKi(PLAYERNAMEDESC* desc, uint32_t type, const char* text, const CImVector* color, const int32_t* pvpRank) {
    if (s_listening) {
        std::string owner = "somebody";

        EachUnit([&](Unit unit, bool) {
            if (unit->m_nameDesc == desc) {
                owner = NameOf(unit->m_obj->m_guid.m_guid);
            }
        });

        Trace("  text over %s: type %u, \"%s\"", owner.c_str(), type, text ? text : "");
    }

    __real__Z20PlayerNameCreateTextP14PLAYERNAMEDESCjPKcPK9CImVectorPKi(desc, type, text, color, pvpRank);
}

// ---- The messages. Each layout is the one its handler in the client reads.

using Threats = std::vector<std::pair<uint64_t, uint32_t>>;

// Packet_ThreatUpdate: the unit, then who is on its list and how much each weighs.
static void SendThreat(const Thing& unit, const Threats& list) {
    Out out;
    out.Packed(unit.guid).U32(static_cast<uint32_t>(list.size()));

    for (const auto& one : list) {
        out.Packed(one.first).U32(one.second);
    }

    out.Send(SMSG_THREAT_UPDATE);
}

// The same with who the unit attacks, before the list.
static void SendHighestThreat(const Thing& unit, uint64_t highest, const Threats& list) {
    Out out;
    out.Packed(unit.guid).Packed(highest).U32(static_cast<uint32_t>(list.size()));

    for (const auto& one : list) {
        out.Packed(one.first).U32(one.second);
    }

    out.Send(SMSG_HIGHEST_THREAT_UPDATE);
}

// A client that keeps whom a unit attacks inside the unit may start a new unit with what its memory held there. The
// scene tells every new unit that it attacks nobody, as a server does with the first list it sends, so that nothing
// after depends on it. A unit is new when its entity is.
static void TellNewUnits() {
    static std::map<uint64_t, uint64_t> s_told;
    std::map<uint64_t, uint64_t> now;
    EachUnit([&](Unit unit, bool inRange) {
        uint64_t guid = unit->m_obj->m_guid.m_guid;
        auto told = s_told.find(guid);

        if (told != s_told.end() && told->second == unit->m_entity) {
            now[guid] = unit->m_entity;
        } else if (inRange) {
            now[guid] = unit->m_entity;
            Thing who;
            who.guid = guid;
            SendHighestThreat(who, 0, {});
        }
    });
    s_told = now;
}

static void SendThreatRemove(const Thing& unit, uint64_t who) {
    Out out;
    out.Packed(unit.guid).Packed(who);
    out.Send(SMSG_THREAT_REMOVE);
}

static void SendThreatClear(const Thing& unit) {
    Out out;
    out.Packed(unit.guid);
    out.Send(SMSG_THREAT_CLEAR);
}

// Packet_Group_29.
static void SendAttackStart(uint64_t attacker, uint64_t victim) {
    Out out;
    out.U64(attacker).U64(victim);
    out.Send(SMSG_ATTACK_START);
}

static void SendAttackStop(uint64_t attacker, uint64_t victim, bool dead) {
    Out out;
    out.Packed(attacker).Packed(victim).U32(dead ? 1 : 0);
    out.Send(SMSG_ATTACK_STOP);
}

// ATTACKROUNDINFO::Unpack: one kind of damage, physical; what was absorbed, resisted and blocked when the flags say so.
static void SendSwing(uint64_t attacker, uint64_t victim, uint32_t hitInfo, uint32_t damage, VICTIMSTATES state, uint32_t held = 0) {
    Out out;
    out.U32(hitInfo).Packed(attacker).Packed(victim).U32(damage).U32(0);
    out.U8(1).U32(1).F32(static_cast<float>(damage)).U32(damage);

    if (hitInfo & (HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_ABSORB | HIT_INFO_FLAGS::HIT_INFO_FLAG_PARTIAL_ABSORB)) {
        out.U32(held);
    }

    if (hitInfo & (HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_RESIST | HIT_INFO_FLAGS::HIT_INFO_FLAG_PARTIAL_RESIST)) {
        out.U32(held);
    }

    out.U8(static_cast<uint8_t>(state)).U32(0).U32(0);

    if (hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_BLOCK) {
        out.U32(held);
    }

    out.Send(SMSG_ATTACKER_STATE_UPDATE);
}

// Packet_SMSG_AI_REACTION and Packet_SMSG_PET_ACTION_SOUND.
static void SendReaction(const Thing& unit, uint32_t reaction) {
    Out out;
    out.U64(unit.guid).U32(reaction);
    out.Send(SMSG_AI_REACTION);
}

static void SendPetSound(const Thing& unit, uint32_t action) {
    Out out;
    out.U64(unit.guid).U32(action);
    out.Send(SMSG_PET_ACTION_SOUND);
}

// CGChat::OnTextEmote: who, the emote, its number, the name of who it is aimed at.
static void SendTextEmote(uint64_t who, uint32_t emote) {
    Out out;
    out.U64(who).U32(emote).U32(0).U32(1).U8(0);
    out.Send(SMSG_TEXT_EMOTE);
}

static void Change(Thing& unit, uint16_t field, uint32_t value) {
    unit.Set(field, value);
    Update().Values(unit, { field }).Send();
}

// What happens, then `watch` ms of frames, then what the addon wrote and what the client holds.
static void Step(Script& script, uint32_t watch, const char* text, std::function<void()> action) {
    script.After(50, text, std::move(action));
    script.After(watch, "what the addon wrote and what the units hold", Drain);
}

// The same, then what the scene knows the units hold at that moment.
static void Step(Script& script, uint32_t watch, const char* text, std::function<void()> action, std::function<void()> then) {
    script.After(50, text, std::move(action));
    script.After(watch, "what the addon wrote and what the units hold", [then] {
        Drain();
        then();
    });
}

static void Ask(Script& script, const char* what) {
    std::string source = std::string("ScriptedWorldRare_Ask = '") + what + "'";
    std::string text = std::string("the addon is asked: ") + what;
    Step(script, 100, text.c_str(), [source] { RunLua(source.c_str()); });
}

static void SetUp() {
    // The warnings of threat always, with their texts and their sounds; the sounds of emotes.
    RunLua("SetCVar('threatWarning', 3) SetCVar('threatWorldText', 1) SetCVar('threatPlaySounds', 1) SetCVar('Sound_EnableEmoteSounds', 1) SetCVar('Sound_EnablePetSounds', 1)");
    RunLua("CloseAllWindows()");
}

static void CheckEntities(const char* when) {
    Check(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%s: %u entities for %u objects in range and %u out of range", when, Entities(), ObjectsInManager(), ObjectsOutOfRange());
}

static void StepsPeople(Script& script) {
    script.After(1000, "the people of the scene arrive", [] {
        MakePeople();
        SendPeople();
    });
    script.When("their models are read", Loaded, 60000);
    script.After(4000, "the world around is there", [] {
        CGGameUI::Target(WOWGUID{ s_wolf.guid });
        CGGameUI::SetFocusTarget(WOWGUID{ s_bear.guid });
    });
    script.After(200, "the wolf is the target, the bear the focus", [] {
        s_listening = true;
        Drain();
    });
}

// A list on the wolf and one on the bear, as most parts of the scene start.
static void GiveLists() {
    uint64_t self = g_server.player.guid;
    SendHighestThreat(s_wolf, self, { { self, 500 }, { s_friend.guid, 450 }, { s_hound.guid, 30 } });
    SendHighestThreat(s_bear, s_friend.guid, { { s_friend.guid, 200 }, { self, 150 } });
}

static void StepsThreat(Script& script) {
    static uint64_t self;
    self = g_server.player.guid;

    Step(script, 200, "the wolf has the character and the friend on its list, and attacks nobody yet", [] { SendThreat(s_wolf, { { self, 100 }, { s_friend.guid, 300 } }); });
    Step(script, 200, "it attacks the friend", [] { SendHighestThreat(s_wolf, s_friend.guid, { { s_friend.guid, 300 }, { self, 100 } }); });
    Step(script, 200, "the character comes close to the friend", [] { SendThreat(s_wolf, { { self, 290 } }); });
    Step(script, 200, "and passes it: a warning", [] { SendThreat(s_wolf, { { self, 330 } }); });
    Step(script, 200, "the wolf turns to the character", [] { SendHighestThreat(s_wolf, self, { { self, 400 }, { s_friend.guid, 300 } }); });
    Step(script, 200, "the friend comes close again, the hound joins", [] { SendThreat(s_wolf, { { s_friend.guid, 420 }, { s_hound.guid, 50 } }); });
    Step(script, 200, "the friend falls back", [] { SendThreat(s_wolf, { { s_friend.guid, 100 } }); });
    Step(script, 200, "the bear attacks the character, alone on its list", [] { SendHighestThreat(s_bear, self, { { self, 10 } }); });
    Ask(script, "threat");
    Step(script, 200, "a stranger and nobody on the list of the bear, a weight of 0, a weight past the greatest", [] {
        SendThreat(s_bear, { { GuidPlayer(9999), 5 }, { 0, 7 }, { s_friend.guid, 0 }, { s_hound.guid, 4000000000u } });
    });
    Step(script, 200, "an empty message for the bear, then one that names nobody as attacked", [] {
        SendThreat(s_bear, {});
        SendHighestThreat(s_bear, 0, { { self, 20 } });
    });
    Step(script, 200, "the bear attacks the friend, who was on its list and is not in the message", [] { SendHighestThreat(s_bear, s_friend.guid, {}); });
    Ask(script, "threat");
    Step(script, 200, "the friend leaves the list of the wolf", [] { SendThreatRemove(s_wolf, s_friend.guid); });
    Step(script, 200, "the character, whom it attacks, leaves it too", [] { SendThreatRemove(s_wolf, self); });
    Step(script, 200, "somebody who is not on it leaves it; the hound leaves it: it is empty", [] {
        SendThreatRemove(s_wolf, s_bear.guid);
        SendThreatRemove(s_wolf, s_hound.guid);
    });
    Step(script, 200, "the list of the bear is cleared, twice", [] {
        SendThreatClear(s_bear);
        SendThreatClear(s_bear);
    });
    Ask(script, "threat");
    Step(script, 200, "a message about the threat of a unit nobody knows, in the three kinds", [] {
        Thing nobody;
        nobody.guid = GuidUnit(920999, 999);
        SendThreat(nobody, { { self, 1 } });
        SendThreatRemove(nobody, self);
        SendThreatClear(nobody);
    });

    // ---- Units that go with a list.
    Step(script, 200, "both have a list again", GiveLists);
    Step(script, 300, "the wolf goes out of range", [] { Update().OutOfRange({ s_wolf.guid }).Send(); });
    Step(script, 200, "a message about it while it is away", [] {
        Check(InLazyList(s_wolf.guid), "the wolf waits out of range");
        SendThreat(s_wolf, { { self, 100 } });
    });
    Step(script, 300, "it returns", [] { Update().Create(s_wolf).Send(); });
    Ask(script, "threat");
    Step(script, 200, "it has a list again", GiveLists);
    Step(script, 300, "it goes out of range and returns in one message", [] { Update().OutOfRange({ s_wolf.guid }).Create(s_wolf, true).Send(); });
    Step(script, 200, "it has a list again", GiveLists);
    Step(script, 300, "it is destroyed", [] { SendDestroy(s_wolf.guid, false); });
    Step(script, 300, "it is made again", [] { Update().Create(s_wolf, true).Send(); });
    Step(script, 200, "it has a list again", GiveLists);
    Step(script, 300, "it dies", [] { Change(s_wolf, F_UNIT_HEALTH, 0); });
    Step(script, 300, "it is destroyed, dead", [] { SendDestroy(s_wolf.guid, true); });
    Step(script, 300, "it is made again, alive", [] {
        s_wolf.Set(F_UNIT_HEALTH, 12000);
        Update().Create(s_wolf, true).Send();
    });
    Step(script, 300, "the friend, on the list of the bear, goes out of range; the hound goes too", [] { Update().OutOfRange({ s_friend.guid, s_hound.guid }).Send(); });
    Ask(script, "threat");
    Step(script, 300, "both return", [] { Update().Create(s_friend).Create(s_hound).Send(); });
    Step(script, 300, "ten units get a list each, in one frame", [] {
        for (uint32_t i = 0; i < s_pack.size(); i++) {
            SendHighestThreat(s_pack[i], i % 2 ? self : s_friend.guid, { { self, 100 + i }, { s_friend.guid, 105 } });
        }
    });
    Step(script, 300, "five of them go out of range, two are destroyed, one has its list cleared", [] {
        Update().OutOfRange({ s_pack[0].guid, s_pack[2].guid, s_pack[4].guid, s_pack[6].guid, s_pack[8].guid }).Send();
        SendDestroy(s_pack[1].guid, false);
        SendDestroy(s_pack[3].guid, true);
        SendThreatClear(s_pack[5]);
    });
    Step(script, 300, "all of them are there again", [] {
        Update update;

        for (uint32_t i : { 8u, 0u, 1u, 6u, 3u, 2u, 4u }) {
            update.Create(s_pack[i], i == 1 || i == 3);
        }

        update.Send();
    });
    Ask(script, "threat");
}

static void StepsFight(Script& script) {
    static uint64_t self;
    self = g_server.player.guid;
    const uint32_t HIT = HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM;

    Step(script, 200, "the wolf starts to attack the character, the character the wolf", [] {
        SendAttackStart(s_wolf.guid, self);
        SendAttackStart(self, s_wolf.guid);
    });
    Step(script, 100, "the wolf hits the character", [HIT] { SendSwing(s_wolf.guid, self, HIT, 120, VS_WOUND); });
    Step(script, 2000, "its round ends with the animation", [] {});
    Step(script, 100, "the character hits the wolf, a critical hit", [HIT] { SendSwing(self, s_wolf.guid, HIT | HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL, 950, VS_WOUND); });
    Step(script, 2000, "the round ends", [] {});
    Step(script, 100, "the wolf misses, the bear is dodged, the friend is parried by the bear", [] {
        SendSwing(s_wolf.guid, self, HIT_INFO_FLAGS::HIT_INFO_FLAG_MISS, 0, VS_NONE);
        SendSwing(s_bear.guid, self, 0, 0, VS_DODGE);
        SendSwing(s_friend.guid, s_bear.guid, 0, 0, VS_PARRY);
    });
    Step(script, 2000, "the rounds end", [] {});
    Step(script, 100, "the wolf is blocked for all it does, the bear is absorbed, the friend is evaded", [HIT] {
        SendSwing(s_wolf.guid, self, HIT | HIT_INFO_FLAGS::HIT_INFO_FLAG_BLOCK, 0, VS_WOUND, 80);
        SendSwing(s_bear.guid, self, HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_ABSORB, 0, VS_WOUND, 60);
        SendSwing(s_friend.guid, s_bear.guid, 0, 0, VS_EVADE);
    });
    Step(script, 2000, "the rounds end", [] {});
    Step(script, 100, "the wolf hits twice in one frame: the first round ends when the second comes", [HIT] {
        SendSwing(s_wolf.guid, self, HIT, 101, VS_WOUND);
        SendSwing(s_wolf.guid, self, HIT | HIT_INFO_FLAGS::HIT_INFO_FLAG_OFFHAND, 102, VS_WOUND);
    });
    Step(script, 100, "and a third time before the second ended, on the friend", [HIT] { SendSwing(s_wolf.guid, s_friend.guid, HIT | HIT_INFO_FLAGS::HIT_INFO_FLAG_CRUSHING, 103, VS_WOUND); });
    Step(script, 2000, "the round ends", [] {});
    Step(script, 100, "the wolf hits, and stops attacking before its round ended", [HIT] {
        SendSwing(s_wolf.guid, self, HIT, 104, VS_WOUND);
        SendAttackStop(s_wolf.guid, self, false);
    });
    Step(script, 2000, "nothing is left to end", [] {});
    Step(script, 100, "a hit by somebody who is not there, on the bear; a hit by the bear on somebody who is not there", [HIT] {
        SendSwing(GuidUnit(920998, 998), s_bear.guid, HIT, 105, VS_WOUND);
        SendSwing(s_bear.guid, GuidUnit(920997, 997), HIT, 106, VS_WOUND);
    });
    Step(script, 2000, "the rounds end", [] {});

    // ---- Units that go with a round.
    Step(script, 100, "the wolf hits and goes out of range in the same frame", [HIT] {
        SendSwing(s_wolf.guid, self, HIT, 108, VS_WOUND);
        Update().OutOfRange({ s_wolf.guid }).Send();
    });
    Step(script, 300, "it returns", [] { Update().Create(s_wolf).Send(); });
    Step(script, 2000, "what is left of its round", [] {});
    Step(script, 100, "the wolf hits, and the character it hits goes nowhere, but the bear hits the friend, who goes out of range", [HIT] {
        SendSwing(s_wolf.guid, self, HIT, 109, VS_WOUND);
        SendSwing(s_bear.guid, s_friend.guid, HIT, 110, VS_WOUND);
        Update().OutOfRange({ s_friend.guid }).Send();
    });
    Step(script, 2000, "the rounds end", [] {});
    Step(script, 100, "the friend returns; the wolf hits and is destroyed in the same frame", [HIT] {
        Update().Create(s_friend).Send();
        SendSwing(s_wolf.guid, self, HIT, 111, VS_WOUND);
        SendDestroy(s_wolf.guid, false);
    });
    Step(script, 300, "it is made again", [] { Update().Create(s_wolf, true).Send(); });
    Step(script, 100, "it hits and dies in the same frame", [HIT] {
        SendSwing(s_wolf.guid, self, HIT, 112, VS_WOUND);
        Change(s_wolf, F_UNIT_HEALTH, 0);
    });
    Step(script, 2000, "what is left of its round", [] {});
    Step(script, 300, "it lives again; the character kills the bear with a hit, and stops", [HIT] {
        Change(s_wolf, F_UNIT_HEALTH, 12000);
        SendSwing(self, s_bear.guid, HIT, 12000, VS_WOUND);
        Change(s_bear, F_UNIT_HEALTH, 0);
        SendAttackStop(self, s_bear.guid, true);
    });
    Step(script, 2000, "the round ends", [] {});
    Step(script, 300, "the bear lives again; ten units hit the character in one frame", [HIT] {
        Change(s_bear, F_UNIT_HEALTH, 12000);

        for (uint32_t i = 0; i < s_pack.size(); i++) {
            SendSwing(s_pack[i].guid, self, HIT, 200 + i, VS_WOUND);
        }
    });
    Step(script, 100, "three of them go out of range, two are destroyed, the others hit again", [HIT] {
        Update().OutOfRange({ s_pack[0].guid, s_pack[2].guid, s_pack[4].guid }).Send();
        SendDestroy(s_pack[1].guid, false);
        SendDestroy(s_pack[3].guid, true);

        for (uint32_t i = 5; i < s_pack.size(); i++) {
            SendSwing(s_pack[i].guid, self, HIT, 300 + i, VS_WOUND);
        }
    });
    Step(script, 2000, "the rounds end", [] {});
    Step(script, 300, "all of them are there again", [] {
        Update update;

        for (uint32_t i : { 4u, 0u, 1u, 3u, 2u }) {
            update.Create(s_pack[i], i == 1 || i == 3);
        }

        update.Send();
    });
    Step(script, 2000, "what is left of the rounds of those that were away", [] {});
}

// The first emote that has a voice for the character.
static uint32_t EmoteWithVoice() {
    Player self = ClntObjMgrGetActivePlayerObj();

    for (uint32_t emote = 1; self && emote < 500; emote++) {
        if (SI2::GetTextEmoteSoundID(emote, Units::GetDisplayRace(self), Units::GetVoiceSex(self))) {
            return emote;
        }
    }

    return 0;
}

static void ShowAllSounds() {
    for (const Thing* thing : { &s_wolf, &s_bear, &s_spirit, &s_guard, &s_hound }) {
        ShowSounds(*thing);
    }

    ShowSounds(g_server.player);
}

static void StepsSound(Script& script) {
    // A sound of a unit lasts a few seconds of the clock of the sound card: every step that asks whether one plays comes
    // in the same frame as its start, or eight seconds after.
    script.After(8000, "the sounds of the fights are over", ShowAllSounds);
    Step(script, 100, "the wolf sees an enemy and cries out, twice in one frame", [] {
        SendReaction(s_wolf, AI_REACT_HOSTILE);
        SendReaction(s_wolf, AI_REACT_HOSTILE);
    });
    script.After(50, "who holds a sound", [] {
        ShowAllSounds();
        MustSound(s_wolf, 1);
        MustSound(s_spirit, 4);
    });
    Step(script, 100, "the hound is given an order while the wolf cries, then told to attack: the second is more than the first", [] {
        SendPetSound(s_hound, PET_ACTION_SOUND_ORDER);
        SendPetSound(s_hound, PET_ACTION_SOUND_ATTACK);
        SendPetSound(s_hound, PET_ACTION_SOUND_ORDER);
        ShowAllSounds();
    });
    Step(script, 100, "the guard is clicked on, three times in one frame", [] {
        for (uint32_t i = 0; i < 3; i++) {
            if (Unit guard = UnitOf(s_guard)) {
                Units::HandleNPCFeedback(guard);
            }
        }

        ShowAllSounds();
        MustSound(s_guard, 0);
        MustSound(s_spirit, 4);
    });
    Step(script, 100, "the character cheers", [] {
        uint32_t emote = EmoteWithVoice();
        Check(emote != 0, "an emote has a voice for the character");
        SendTextEmote(g_server.player.guid, emote);
    });
    script.After(50, "who holds a sound", ShowAllSounds);
    Step(script, 100, "the spirit is looked at: it hums since it came", [] { ShowSounds(s_spirit); });
    Step(script, 300, "the spirit dies: its hum stops; the wolf dies with its cry", [] {
        SendReaction(s_wolf, AI_REACT_HOSTILE);
        Change(s_spirit, F_UNIT_HEALTH, 0);
        Change(s_wolf, F_UNIT_HEALTH, 0);
    });
    script.After(8000, "the sounds are over", ShowAllSounds);
    Step(script, 300, "both live again", [] {
        Change(s_spirit, F_UNIT_HEALTH, 12000);
        Change(s_wolf, F_UNIT_HEALTH, 12000);
    });
    script.After(100, "who holds a sound", [] {
        ShowAllSounds();
        MustSound(s_spirit, 4);
    });

    // ---- Units that go with a sound.
    Step(script, 100, "the wolf cries out and goes out of range, the guard greets and goes, the spirit goes with its hum, in one frame", [] {
        SendReaction(s_wolf, AI_REACT_HOSTILE);

        if (Unit guard = UnitOf(s_guard)) {
            Units::HandleNPCFeedback(guard);
        }

        ShowAllSounds();
        Update().OutOfRange({ s_wolf.guid, s_guard.guid, s_spirit.guid }).Send();
    });
    Step(script, 100, "a message about the cry of the wolf while it is away", [] { SendReaction(s_wolf, AI_REACT_HOSTILE); });
    Step(script, 300, "the three return", [] { Update().Create(s_wolf).Create(s_guard).Create(s_spirit).Send(); });
    script.After(8000, "the sounds are over", ShowAllSounds);
    Step(script, 100, "the wolf cries out and is destroyed, the spirit is destroyed with its hum, the hound obeys and is destroyed", [] {
        SendReaction(s_wolf, AI_REACT_HOSTILE);
        SendPetSound(s_hound, PET_ACTION_SOUND_ATTACK);
        ShowAllSounds();
        SendDestroy(s_wolf.guid, false);
        SendDestroy(s_spirit.guid, true);
        SendDestroy(s_hound.guid, false);
    });
    Step(script, 300, "the three are made again", [] { Update().Create(s_wolf, true).Create(s_spirit, true).Create(s_hound, true).Send(); });
    script.After(8000, "the sounds are over", ShowAllSounds);
    Step(script, 100, "ten units cry out in one frame", [] {
        for (const Thing& one : s_pack) {
            SendReaction(one, AI_REACT_HOSTILE);
        }
    });
    Step(script, 100, "five of them go out of range, two are destroyed", [] {
        Update().OutOfRange({ s_pack[0].guid, s_pack[2].guid, s_pack[4].guid, s_pack[6].guid, s_pack[8].guid }).Send();
        SendDestroy(s_pack[1].guid, false);
        SendDestroy(s_pack[3].guid, true);
    });
    Step(script, 300, "all of them are there again", [] {
        Update update;

        for (uint32_t i : { 8u, 0u, 1u, 6u, 3u, 2u, 4u }) {
            update.Create(s_pack[i], i == 1 || i == 3);
        }

        update.Send();
    });
    script.After(8000, "the sounds are over", ShowAllSounds);
}

// ---- Vehicles and their passengers.

// Packet_SMSG_PLAYER_VEHICLE_DATA: the unit, then the record of the vehicle it is, 0 when it is one no more.
static void SendVehicleData(const Thing& unit, uint32_t vehicleId) {
    Out out;
    out.Packed(unit.guid).U32(vehicleId);
    out.Send(SMSG_PLAYER_VEHICLE_DATA);
}

// The first record of vehicle with two seats at least.
static uint32_t VehicleWithSeats() {
    for (int32_t i = 0; i < g_vehicleDB.GetNumRecords(); i++) {
        const VehicleRec* rec = g_vehicleDB.GetRecordByIndex(i);

        if (rec->m_seatID[0] && rec->m_seatID[1] && g_vehicleSeatDB.GetRecord(rec->m_seatID[0]) && g_vehicleSeatDB.GetRecord(rec->m_seatID[1])) {
            return static_cast<uint32_t>(rec->m_id);
        }
    }

    return 0;
}

static void Seat(Thing& who, const Thing* vehicle, int8_t seat) {
    who.place.transport = vehicle ? vehicle->guid : 0;
    who.place.tx = 0.0f;
    who.place.ty = 0.0f;
    who.place.tz = vehicle ? 1.0f : 0.0f;
    who.place.seat = seat;
}

static void AskRide(Script& script) {
    Ask(script, "ride target focus player");
}

static void StepsRide(Script& script) {
    static uint32_t s_vehicleId;
    script.After(100, "a cart and who will ride it", [] {
        s_vehicleId = VehicleWithSeats();
        Trace("record of vehicle: %u", s_vehicleId);
        Check(s_vehicleId != 0, "the files of the game have a vehicle with two seats");
        s_cart = Make(300, "Rare Cart", 4.0f, 6.0f, FACTION_FRIENDLY, s_guard.Get(F_UNIT_DISPLAYID));
        s_cart.guid = WOWGUID_TYPE_VEHICLE | (s_cart.guid & ~WOWGUID_TYPE_MASK);
        s_cart.SetGuid(F_GUID, s_cart.guid);
        s_rider = Make(301, "Rare Rider", 4.0f, 6.0f, FACTION_FRIENDLY, s_guard.Get(F_UNIT_DISPLAYID));
        Update().Create(s_cart).Send();
    });
    script.When("the cart is there", [] { return UnitOf(s_cart) != nullptr; }, 10000, [] {
        CGGameUI::Target(WOWGUID{ s_cart.guid });
    });
    AskRide(script);
    Step(script, 300, "the cart becomes a vehicle", [] { SendVehicleData(s_cart, s_vehicleId); });
    AskRide(script);
    Step(script, 300, "it is told the same record again", [] { SendVehicleData(s_cart, s_vehicleId); });
    Step(script, 500, "a rider appears on its first seat", [] {
        Seat(s_rider, &s_cart, 0);
        Update().Create(s_rider).Send();
    });
    script.When("the rider is there", [] { return UnitOf(s_rider) != nullptr; }, 10000, [] {
        CGGameUI::SetFocusTarget(WOWGUID{ s_rider.guid });
    });
    Step(script, 3000, "the rider has sat down", [] {});
    AskRide(script);
    Step(script, 3000, "the other player climbs on the second seat", [] {
        Seat(s_friend, &s_cart, 1);
        SendPlayerMove(MSG_MOVE_HEARTBEAT, s_friend, 0, s_friend.place.x, s_friend.place.y, s_friend.place.z, s_friend.place.facing);
    });
    AskRide(script);
    Step(script, 200, "the other player steps down: on its way out", [] {
        Seat(s_friend, nullptr, -1);
        SendPlayerMove(MSG_MOVE_HEARTBEAT, s_friend, 0, s_friend.place.x, s_friend.place.y, s_friend.place.z, s_friend.place.facing);
    });
    Step(script, 5000, "and out", [] {});
    Step(script, 3000, "the other player climbs on again", [] {
        Seat(s_friend, &s_cart, 1);
        SendPlayerMove(MSG_MOVE_HEARTBEAT, s_friend, 0, s_friend.place.x, s_friend.place.y, s_friend.place.z, s_friend.place.facing);
    });
    Step(script, 1000, "the cart is a vehicle no more, with both on it", [] { SendVehicleData(s_cart, 0); });
    AskRide(script);
    Step(script, 1000, "it is one again", [] { SendVehicleData(s_cart, s_vehicleId); });
    Step(script, 3000, "the other player steps down for good", [] {
        Seat(s_friend, nullptr, -1);
        SendPlayerMove(MSG_MOVE_HEARTBEAT, s_friend, 0, s_friend.place.x, s_friend.place.y, s_friend.place.z, s_friend.place.facing);
    });
    Step(script, 1000, "the cart goes out of range with its rider on it", [] { Update().OutOfRange({ s_cart.guid }).Send(); });
    AskRide(script);
    Step(script, 1500, "the cart returns", [] { Update().Create(s_cart).Send(); });
    Step(script, 500, "it is a vehicle again", [] { SendVehicleData(s_cart, s_vehicleId); });
    Step(script, 1000, "the rider goes out of range on its seat", [] { Update().OutOfRange({ s_rider.guid }).Send(); });
    Step(script, 3000, "the rider returns on its seat", [] { Update().Create(s_rider).Send(); });
    Step(script, 1000, "the rider is destroyed on its seat", [] { SendDestroy(s_rider.guid, false); });
    Step(script, 3000, "a new rider on the seat", [] { Update().Create(s_rider, true).Send(); });
    Step(script, 1000, "the cart is destroyed under its rider", [] { SendDestroy(s_cart.guid, false); });
    AskRide(script);
    Step(script, 1500, "a new cart, a vehicle at once", [] {
        Update().Create(s_cart, true).Send();
        SendVehicleData(s_cart, s_vehicleId);
    });
    // The world destroys its objects the oldest first, and a vehicle must have lost its passengers by then: who stays
    // on the cart to the end is older than the cart.
    Step(script, 1000, "the rider goes out of range for good", [] { Update().OutOfRange({ s_rider.guid }).Send(); });
    Step(script, 3000, "the other player climbs on the new cart", [] {
        Seat(s_friend, &s_cart, 1);
        SendPlayerMove(MSG_MOVE_HEARTBEAT, s_friend, 0, s_friend.place.x, s_friend.place.y, s_friend.place.z, s_friend.place.facing);
    });
    script.After(50, "the cart is the target", [] {
        CGGameUI::Target(WOWGUID{ s_cart.guid });
        CGGameUI::SetFocusTarget(WOWGUID{ s_friend.guid });
    });
    AskRide(script);
}

// The state every unit of the scene leaves with: a list, a round that waits, a sound.
static void GiveAll() {
    uint64_t self = g_server.player.guid;
    GiveLists();
    SendSwing(s_wolf.guid, self, HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM, 130, VS_WOUND);
    SendSwing(self, s_wolf.guid, HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM, 131, VS_WOUND);
    SendReaction(s_bear, AI_REACT_HOSTILE);
    SendPetSound(s_hound, PET_ACTION_SOUND_ATTACK);

    for (uint32_t i = 0; i < s_pack.size(); i++) {
        SendHighestThreat(s_pack[i], self, { { self, 100 + i } });
        SendSwing(s_pack[i].guid, self, HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM, 140 + i, VS_WOUND);
        SendReaction(s_pack[i], AI_REACT_HOSTILE);
    }
}

static void SceneRare(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    s_place = PLACE;
    s_listening = false;
    StepsEnterWorld(script);
    script.After(500, "the settings of the scene", [] {
        std::string loaded;
        Check(LuaGlobal("ScriptedWorldRare_Loaded", loaded) && loaded == "loaded", "the addon ScriptedWorldRare is loaded (run.sh --addon <tools/scripted-world/addon/ScriptedWorldRare>)");
        SetUp();
        Log("measure: a unit is %u bytes, a player %u", static_cast<uint32_t>(sizeof(CGObject_C) + sizeof(UnitState)), static_cast<uint32_t>(sizeof(CGObject_C) + sizeof(PlayerState)));
    });
    StepsPeople(script);
    const char* only = Option("part", "");

    if (!*only || !strcmp(only, "threat")) {
        StepsThreat(script);
    }

    if (!*only || !strcmp(only, "fight")) {
        StepsFight(script);
    }

    if (!*only || !strcmp(only, "sound")) {
        StepsSound(script);
    }

    if (!*only || !strcmp(only, "ride")) {
        StepsRide(script);
    }

    // ---- The interface is loaded again while units hold all of it.
    Step(script, 100, "every unit gets a list, a round and a sound", GiveAll);
    script.After(50, "the interface is loaded again", [] {
        CheckEntities("before the interface is loaded again");
        s_listening = false;
        RunLua("ScriptedWorldRare_Loaded = nil");
        RunLua("ReloadUI()");
    });
    script.When("the interface is loaded again", [] {
        std::string loaded;
        return LuaGlobal("ScriptedWorldRare_Loaded", loaded) && loaded == "loaded";
    }, 60000, SetUp);
    script.After(3000, "how long the interface takes is not the same in two runs: what the new addon saw until now is not compared", [] {
        RunLua("ScriptedWorldRare_Lines = {}");
        CheckEntities("after the interface was loaded again");
        s_listening = true;
        CGGameUI::Target(WOWGUID{ s_wolf.guid });
        CGGameUI::SetFocusTarget(WOWGUID{ s_bear.guid });
    });
    Ask(script, "threat");
    Step(script, 200, "the lists of before change", [] { SendThreat(s_wolf, { { s_friend.guid, 600 } }); });
    Step(script, 2000, "the wolf hits", [] { SendSwing(s_wolf.guid, g_server.player.guid, HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM, 132, VS_WOUND); });

    // ---- Another map, while units hold all of it.
    Step(script, 100, "every unit gets a list, a round and a sound", GiveAll);
    script.After(50, "the server moves the character to another map", [] {
        Drain();
        s_place = OTHER_PLACE;
        // How long the world takes to load a second time is not the same in two runs, and the client writes its clock
        // in these two.
        LinkTraceWithoutBytes(CMSG_TIME_SYNC_RESPONSE);
        LinkTraceWithoutBytes(MSG_MOVE_FALL_LAND);
        ServerChangeMap(1, OTHER_PLACE[0], OTHER_PLACE[1], OTHER_PLACE[2], OTHER_PLACE[3]);
    });
    script.When("the character is on the other map", [] { return InWorld() && MapOfManager() == 1 && HasObject(g_server.player.guid); }, 120000, [] {
        Drain();
        CheckEntities("on the other map");
    });
    Ask(script, "threat");
    StepsPeople(script);
    Ask(script, "threat");
    Step(script, 200, "the lists of the other map are not there: new ones", GiveLists);
    Step(script, 2000, "the wolf hits there", [] { SendSwing(s_wolf.guid, g_server.player.guid, HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM, 133, VS_WOUND); });

    // ---- The character leaves while units hold all of it. It does not come back: how long the world takes to load a
    // second time is not the same in two runs, and the client writes its clock in what it sends then.
    Step(script, 100, "every unit gets a list, a round and a sound; two are out of range", [] {
        GiveAll();
        Update().OutOfRange({ s_pack[0].guid, s_bear.guid }).Send();
    });
    script.After(50, "the character leaves", [] {
        Drain();
        s_listening = false;
    });
    StepsLogout(script);
    script.After(200, "nothing of the units is left", CheckNothingLeft);
    StepsQuit(script);
}

// ---- Effects and missiles.

// PendingSpellCast::OnSpellStartPacket and OnSpellGo, as the scene of the auras sends them.
static void SendCast(uint64_t caster, uint32_t spell, uint32_t castTimeMs, uint64_t target) {
    Out out;
    out.Packed(caster).Packed(caster).U8(0).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(castTimeMs);
    out.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_UNIT)).Packed(target);
    out.Send(SMSG_SPELL_START);
}

static void SendGo(uint64_t caster, uint32_t spell, uint64_t target) {
    Out out;
    out.Packed(caster).Packed(caster).U8(0).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(ClockNow());
    out.U8(1).U64(target).U8(0);
    out.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_UNIT)).Packed(target);
    out.Send(SMSG_SPELL_GO);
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
            found = found || kit->m_charProc[i] == what;
        }

        if (found && procs == 1) {
            return static_cast<uint32_t>(id);
        }
    }

    return 0;
}

// The first spell shot with the weapon of the ranged slot whose missile is the ammunition, and flies.
static uint32_t ShotSpell() {
    for (int32_t id = 1; id < 80000; id++) {
        SpellRec spell;

        if (!g_spellDB.GetRecord(id, &spell) || !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) || (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_PASSIVE) || spell.m_speed <= 0.0f
            || (spell.m_attributesExD & SPELL_ATTR4::SPELL_ATTR4_BOUNCY_CHAIN_MISSILES)) {
            continue;
        }

        const SpellVisualRec* visual = g_spellVisualDB.GetRecord(spell.m_spellVisualID[0]);

        if (visual && visual->m_hasMissile && visual->m_missileModel == SPELL_MISSILE_MODEL_AMMUNITION) {
            return static_cast<uint32_t>(id);
        }
    }

    return 0;
}

// The first item of this class, and of this subclass when one is asked for, that has a display.
static const ItemRec* ItemOf(ITEM_CLASS itemClass, int32_t subclass, INVENTORY_TYPES inventoryType) {
    for (int32_t i = 0; i < g_itemDB.GetNumRecords(); i++) {
        const ItemRec* item = g_itemDB.GetRecordByIndex(i);
        ItemDisplayInfoRec display;

        if (item->m_classID == itemClass && (subclass < 0 || item->m_subclassID == subclass) && item->m_inventoryType == inventoryType && g_itemDisplayInfoDB.GetRecord(item->m_displayInfoID, &display)) {
            return item;
        }
    }

    return nullptr;
}

static const uint16_t F_UNIT_RANGED_ITEM = F_UNIT + CGUnitData::UNIT_VIRTUAL_ITEM_SLOT_ID + 2;
static uint32_t s_shotSpell, s_bow, s_arrowDisplay;

// PendingSpellCast::OnSpellGo of a shot: the display of the ammunition and its place in the inventory come last.
static void SendShot(uint64_t caster, uint64_t target) {
    Out out;
    out.Packed(caster).Packed(caster).U8(0).U32(s_shotSpell).U32(PendingSpellCastData::CAST_HAS_AMMO).U32(ClockNow());
    out.U8(1).U64(target).U8(0);
    out.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_UNIT)).Packed(target);
    out.U32(s_arrowDisplay).U32(INVTYPE_AMMO);
    out.Send(SMSG_SPELL_GO);
}

static bool ArrowInFriend() {
    Unit victim = UnitOf(s_friend);
    return victim && HeldBy(victim).stuck;
}

// The guard shoots the friend, once nothing of an earlier shot is left, and the arrow sticks in the friend for five
// seconds. The frame the arrow leaves the bow is the frame its model is read: nothing is asked before it has landed.
static void StepsShot(Script& script, const char* text) {
    script.When("the models are read and no arrow is in the friend", [] { return Loaded() && !ArrowInFriend(); }, 60000);
    script.After(50, text, [] { SendShot(s_guard.guid, s_friend.guid); });
    script.When("the arrow is stuck in the friend", ArrowInFriend, 30000, [] {
        Drain();
        MustHold(s_friend.guid, KEPT_STUCK);
    });
    Step(script, 300, "a moment later", [] {}, [] { MustHold(s_friend.guid, KEPT_STUCK); });
}

static const uint32_t SPELL_WITH_MISSILE = 133;
static const uint8_t AURA_SHOWN = AURA_FLAG_EFFECT_0 | AURA_FLAG_SELF_CAST;
static uint32_t s_fadeSpell, s_tintSpell;

static void GiveEffects() {
    SendCast(s_wolf.guid, SPELL_WITH_MISSILE, 30000, s_bear.guid);
    SendAuras(s_spirit.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 }, { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, true);
    SendAuras(s_hound.guid, { { 0, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, true);

    for (const Thing& one : s_pack) {
        SendCast(one.guid, SPELL_WITH_MISSILE, 30000, s_bear.guid);
        SendAuras(one.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 } }, true);
    }
}

static void SceneRareEffects(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    s_place = PLACE;
    s_listening = false;
    s_showEffects = true;
    s_cart = Thing();
    s_rider = Thing();
    StepsEnterWorld(script);
    script.After(500, "the settings of the scene", [] {
        SetUp();
        s_fadeSpell = AuraThatDoes(SPELL_VISUAL_CHAR_PROC_ALPHA);
        s_tintSpell = AuraThatDoes(SPELL_VISUAL_CHAR_PROC_COLOR_TINT);
        Trace("spells: an aura that fades its unit %u, one that tints it %u", s_fadeSpell, s_tintSpell);
        Check(s_fadeSpell && s_tintSpell, "the files of the game have an aura for each");
        const ItemRec* bow = ItemOf(ITEM_CLASS_WEAPON, ITEM_SUBCLASS_WEAPON_BOW, INVTYPE_RANGED);
        const ItemRec* arrow = ItemOf(ITEM_CLASS_PROJECTILE, -1, INVTYPE_AMMO);
        s_shotSpell = ShotSpell();
        s_bow = bow ? static_cast<uint32_t>(bow->m_id) : 0;
        s_arrowDisplay = arrow ? static_cast<uint32_t>(arrow->m_displayInfoID) : 0;
        Trace("a shot: spell %u, with the bow %u and arrows of display %u", s_shotSpell, s_bow, s_arrowDisplay);
        Check(s_shotSpell && s_bow && s_arrowDisplay, "the files of the game have a shot, a bow and arrows");
    });
    StepsPeople(script);
    uint64_t self = g_server.player.guid;

    // ---- Missiles.
    Step(script, 1000, "the wolf starts a cast of 3 s on the bear", [] { SendCast(s_wolf.guid, SPELL_WITH_MISSILE, 3000, s_bear.guid); });
    Step(script, 100, "the spell goes", [] { SendGo(s_wolf.guid, SPELL_WITH_MISSILE, s_bear.guid); }, [] { MustHold(s_wolf.guid, KEPT_TO_FIRE); });
    Step(script, 5000, "the missile has landed", [] {});
    Step(script, 100, "the spell goes again, with no cast before", [] { SendGo(s_wolf.guid, SPELL_WITH_MISSILE, s_bear.guid); }, [] { MustHold(s_wolf.guid, KEPT_TO_FIRE); });
    Step(script, 5000, "the missile has landed", [] {});
    Step(script, 1000, "the wolf starts a cast and goes out of range", [] {
        SendCast(s_wolf.guid, SPELL_WITH_MISSILE, 3000, s_bear.guid);
        Update().OutOfRange({ s_wolf.guid }).Send();
    });
    Step(script, 3000, "the wolf returns", [] { Update().Create(s_wolf).Send(); });
    Step(script, 1000, "the wolf starts a cast, then is destroyed", [] { SendCast(s_wolf.guid, SPELL_WITH_MISSILE, 3000, s_bear.guid); });
    Step(script, 1000, "destroyed", [] { SendDestroy(s_wolf.guid, false); });
    Step(script, 3000, "a new wolf", [] { Update().Create(s_wolf, true).Send(); });
    Step(script, 100, "the bear casts at the wolf, which goes out of range while the missile flies", [] { SendGo(s_bear.guid, SPELL_WITH_MISSILE, s_wolf.guid); });
    Step(script, 5000, "out of range", [] { Update().OutOfRange({ s_wolf.guid }).Send(); });
    Step(script, 3000, "the wolf returns", [] { Update().Create(s_wolf).Send(); });
    Step(script, 100, "the bear casts at the wolf, and is destroyed while the missile flies", [] { SendGo(s_bear.guid, SPELL_WITH_MISSILE, s_wolf.guid); });
    Step(script, 5000, "destroyed", [] { SendDestroy(s_bear.guid, false); });
    Step(script, 3000, "a new bear", [] { Update().Create(s_bear, true).Send(); });
    Step(script, 100, "the wolf casts at the character", [self] { SendGo(s_wolf.guid, SPELL_WITH_MISSILE, self); });
    Step(script, 5000, "the missile has landed", [] {});
    Step(script, 1000, "the wolf dies in the middle of a cast", [] {
        SendCast(s_wolf.guid, SPELL_WITH_MISSILE, 3000, s_bear.guid);
        Change(s_wolf, F_UNIT_HEALTH, 0);
    });
    Step(script, 3000, "and lives again", [] { Change(s_wolf, F_UNIT_HEALTH, s_wolf.Get(F_UNIT_MAXHEALTH)); });

    // ---- An arrow that sticks in its victim, which then goes out of range, dies, is destroyed, or keeps it to its end.
    Step(script, 300, "the guard takes a bow", [] { Change(s_guard, F_UNIT_RANGED_ITEM, s_bow); });
    StepsShot(script, "the guard shoots the friend, who goes out of range with the arrow in it");
    Step(script, 300, "out of range", [] { Update().OutOfRange({ s_friend.guid }).Send(); });
    Step(script, 1000, "the friend returns", [] { Update().Create(s_friend).Send(); });
    StepsShot(script, "the guard shoots the friend, who dies with the arrow in it");
    Step(script, 300, "dead", [] { Change(s_friend, F_UNIT_HEALTH, 0); });
    Step(script, 300, "and alive again", [] { Change(s_friend, F_UNIT_HEALTH, s_friend.Get(F_UNIT_MAXHEALTH)); });
    StepsShot(script, "the guard shoots the friend, who is destroyed with the arrow in it");
    Step(script, 300, "destroyed", [] { SendDestroy(s_friend.guid, false); });
    Step(script, 1000, "a new friend", [] { Update().Create(s_friend, true).Send(); });
    StepsShot(script, "the guard shoots the friend, who keeps the arrow to its end");
    Step(script, 7000, "the arrow has gone", [] {}, [] { Must(!ArrowInFriend(), "the arrow leaves the friend after its five seconds"); });

    // ---- What an aura does to the model of its unit.
    auto spiritHas = [](bool fade, bool tint) {
        return [fade, tint] {
            if (fade) {
                MustHold(s_spirit.guid, KEPT_FADE);
            }

            if (tint) {
                MustHold(s_spirit.guid, KEPT_TINT);
            }
        };
    };
    Step(script, 1000, "the spirit gets an aura that fades it", [] { SendAuras(s_spirit.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false); }, spiritHas(true, false));
    Step(script, 1000, "and one that tints it", [] { SendAuras(s_spirit.guid, { { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false); }, spiritHas(true, true));
    Step(script, 1000, "the one that fades it goes", [] { SendAuras(s_spirit.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false); }, spiritHas(false, true));
    Step(script, 1000, "and the other", [] { SendAuras(s_spirit.guid, { { 1, 0, 0, 0, 0, 0, 0 } }, false); });
    Step(script, 1000, "both again", [] { SendAuras(s_spirit.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 }, { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false); }, spiritHas(true, true));
    Step(script, 1000, "the spirit goes out of range with both", [] { Update().OutOfRange({ s_spirit.guid }).Send(); });
    Step(script, 3000, "the spirit returns with both", [] {
        Update().Create(s_spirit).Send();
        SendAuras(s_spirit.guid, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 }, { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, true);
    }, spiritHas(true, true));
    Step(script, 1000, "the spirit is destroyed with both", [] { SendDestroy(s_spirit.guid, false); });
    Step(script, 3000, "a new spirit, with none", [] { Update().Create(s_spirit, true).Send(); });
    Step(script, 1000, "the character gets both", [self] { SendAuras(self, { { 0, s_fadeSpell, AURA_SHOWN, 80, 1, 0, 0 }, { 1, s_tintSpell, AURA_SHOWN, 80, 1, 0, 0 } }, false); }, [self] {
        MustHold(self, KEPT_FADE);
        MustHold(self, KEPT_TINT);
    });
    Step(script, 1000, "and loses both", [self] { SendAuras(self, { { 0, 0, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0 } }, false); });

    // ---- Another map, then away, while units hold all of it.
    Step(script, 1000, "units cast and have their auras", GiveEffects, [spiritHas] {
        spiritHas(true, true)();
        MustHold(s_hound.guid, KEPT_TINT);

        for (const Thing& one : s_pack) {
            MustHold(one.guid, KEPT_FADE);
        }
    });
    script.After(50, "the server moves the character to another map", [] {
        Drain();
        s_place = OTHER_PLACE;
        // How long the world takes to load a second time is not the same in two runs, and the client writes its clock
        // in these two.
        LinkTraceWithoutBytes(CMSG_TIME_SYNC_RESPONSE);
        LinkTraceWithoutBytes(MSG_MOVE_FALL_LAND);
        ServerChangeMap(1, OTHER_PLACE[0], OTHER_PLACE[1], OTHER_PLACE[2], OTHER_PLACE[3]);
    });
    script.When("the character is on the other map", [] { return InWorld() && MapOfManager() == 1 && HasObject(g_server.player.guid); }, 120000, [] {
        Drain();
        CheckEntities("on the other map");
    });
    StepsPeople(script);
    Step(script, 1000, "units cast and have their auras; two are out of range", [] {
        GiveEffects();
        Update().OutOfRange({ s_pack[0].guid, s_spirit.guid }).Send();
    }, [] {
        MustHold(s_hound.guid, KEPT_TINT);

        for (uint32_t i = 1; i < s_pack.size(); i++) {
            MustHold(s_pack[i].guid, KEPT_FADE);
        }
    });
    script.After(50, "the character leaves", [] {
        Drain();
        s_listening = false;
    });
    StepsLogout(script);
    script.After(200, "nothing of the units is left", CheckNothingLeft);
    StepsQuit(script);
}

static ArgumentEntry s_part("part");
static SceneEntry s_rareEffects("rare-effects", "the effects and the missiles units hold: casts with a missile, auras that fade or tint their unit; units that go, return, die; another map; a character that leaves", SceneRareEffects);
static SceneEntry s_rare("rare", "what few units have, as an addon and a player meet it: threat lists, rounds of a fight, sounds; units that go, return, die; the interface loaded again; another map; a logout", SceneRare);
