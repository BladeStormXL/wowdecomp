#pragma once

#include <cstdint>
#include <string>
#include "engine/math/C3Vector.h"
#include "game/entities/effects/NewerVisualsBox.h"
#include "game/entities/objects/WGUID.h"

class CGObject_C;
class Unit;
class SpellRec;
struct SpellVisualRow;
enum MISS_REASON : int32_t;

/**
 * The visuals of spells of the newer tables, played from their own rows.
 *
 * A newer visual is a list of events. An event starts a kit at a moment of the spell (the start of the cast, the
 * cast, the flight of a missile, the impact, the aura, the channel, an area) on the caster, on the target or at a
 * place, and names the moment that ends it. A kit is a list of effects: a model put on the body, a sound, an
 * animation of the unit. The missiles of a visual are the rows of its set. Each is read where it is played, from the
 * row itself: no 3.3.5 record is made, asked or changed, and a visual the newer table does not have stays a 3.3.5
 * visual, played whole by the code written for it. `Of` is the one place where the choice is made.
 *
 * A model of a kit is an effect in the list of the object it is on, as the models of 3.3.5 kits are, and it keeps the
 * rows it came from. What has to happen later (a start after a delay, the flight of a missile) waits in a box of the
 * entity of the object and goes with it.
 *
 * The end of an effect. An effect an event started ends, whichever comes first:
 *  - at the moment the event names as its end;
 *  - when the event names no such moment, or names "one shot": at the end of its own animation or sound. A looped
 *    sound has no such end: it ends at the moment that closes the one that started it (the end of the cast for the
 *    start of the cast, of the aura, of the channel, of the area, of the flight), and is not played when nothing
 *    closes its start;
 *  - when the cast fails, for all that the start of the cast started;
 *  - with the object that holds it, and when the client clears the effects of the spell on it, as it does for any
 *    effect.
 * `Ends`, in NewerVisuals.cpp, is that rule.
 *
 * On whom, and how often. A row for the caster at the impact or for an aura is the one of the caster who is himself hit
 * or himself bears the aura; everyone else has the row for the target. When a visual has no other row for its impact
 * than one for the caster, it shows on him, once for the cast. A row at a place shows once for the cast, whatever the
 * number of people hit. An aura shows once on its bearer, whoever gave it, for as long as one of them lasts. What a
 * channel shows is on the one who channels. `Concerns` and `TargetTypeOf`, in NewerVisuals.cpp, are that rule.
 *
 * What the tables ask and the client cannot do is left out, counted by reason and named once in the console: the
 * types of effect whose table the data does not have, a model or a sound that is not there, a place the model of the
 * unit lacks. The rest of the kit plays.
 */
namespace NewerVisuals {

/// Why something a newer visual asks for shows nothing.
enum Reason : uint32_t {
    REASON_TARGET_KIND,      ///< an event on a kind of target that is not known
    REASON_NO_OBJECT,        ///< the object the event is on is not there
    REASON_KIT_MISSING,      ///< the kit of an event has no row
    REASON_KIT_EMPTY,        ///< a kit without any effect
    REASON_EFFECT_TABLE,     ///< a type of effect whose table the data does not have
    REASON_EFFECT_TYPE,      ///< a type of effect that is not known
    REASON_ROW_MISSING,      ///< an effect names a row its table does not have
    REASON_MODEL_KIND,       ///< a model said by an item or by a look of creature, not by a file
    REASON_MODEL_MISSING,    ///< the file of a model is not in the data
    REASON_ATTACHMENT,       ///< the model of the object has no such attachment
    REASON_SOUND_MISSING,    ///< the sounds of the data have no such sound, or it has no file
    REASON_SOUND_NO_END,     ///< a looped sound that nothing would end
    REASON_ANIMATION,        ///< an animation the client does not have, or said by a kit of animations
    REASON_ANIMATION_AURA,   ///< an animation held while an aura lasts
    REASON_PROCEDURE,        ///< a procedure
    REASON_MISSILE_MODEL,    ///< a missile without a model that can be shown
    NUM_REASONS
};

/// What was played and what was left out since the start of the program.
struct Counts {
    uint32_t events = 0;     ///< event rows whose kit was started
    uint32_t models = 0;
    uint32_t sounds = 0;
    uint32_t animations = 0;
    uint32_t missiles = 0;
    uint32_t ended = 0;      ///< effects ended by a moment
    uint32_t later = 0;      ///< starts and ends put off by a delay
    uint32_t leftOut[NUM_REASONS] = {};
    /// Played, but not all the rows ask: a model placed without its positioner, a missile flown without its motion.
    uint32_t withoutPositioner = 0;
    uint32_t withoutMotion = 0;
};

const char* ReasonName(Reason reason);
const Counts& Counted();
/// The counts as lines of text, one for each number that is not 0.
std::string Describe();

/** The newer visual of this id, null when the newer table does not have it. */
const SpellVisualRow* Find(int32_t visualId);
/**
 * The choice: the newer visual of the spell when the newer table has the visual the spell names, else null, and the
 * spell is played by its 3.3.5 visual.
 */
const SpellVisualRow* Of(const SpellRec* spell);
/** The id of visual the spell names, with less blood when the player asks for it. */
int32_t VisualIdOf(const SpellRec* spell);

/// One moment of a spell, for Start and End.
struct Moment {
    const SpellVisualRow* visual = nullptr;
    uint32_t spellId = 0;
    uint32_t event = 0;        ///< SpellVisualEventRow::Event
    WOWGUID caster{};
    WOWGUID target{};
    bool hasPlace = false;
    C3Vector place;
    WOWGUID transport{};
    bool failed = false;       ///< for End: the cast failed
    bool ofCast = true;        ///< for Start: what the cast shows once is part of it, false after the first target
    bool ofEmote = false;      ///< the kit of an emote, without a visual
};

/** Starts the kits of the events of the visual that start at this moment. */
void Start(const Moment& moment);
/** Ends what the rule of the end says this moment ends. */
void End(const Moment& moment);

// ---- The moments of the client.

void PrecastStart(Unit caster, const SpellRec* spell, WOWGUID target);
void PrecastEnd(Unit caster, int32_t spellId, WOWGUID target, bool failed);

/// What the cast of a spell hit and missed, for Go.
struct GoTargets {
    const WOWGUID* hits = nullptr;
    uint32_t hitCount = 0;
    const WOWGUID* misses = nullptr;
    const MISS_REASON* missReasons = nullptr;    ///< one for each miss
    const MISS_REASON* reflectResults = nullptr; ///< one for each miss
    uint32_t missCount = 0;
    bool hasPlace = false;
    C3Vector place;
    WOWGUID transport{};
};

/** The cast went: the kits of the cast, the missiles, and the impact at once when the spell has no speed. */
void Go(Unit caster, const SpellRec* spell, const GoTargets& targets);
void AuraStart(Unit unit, const SpellRec* spell, WOWGUID caster);
/** @param last  the unit has no other aura of this spell: what the aura shows ends */
void AuraEnd(Unit unit, const SpellRec* spell, WOWGUID caster, bool last);
void ChannelStart(Unit caster, const SpellRec* spell, WOWGUID target);
void ChannelEnd(Unit caster, int32_t spellId);
/**
 * An area begins. Its object updates no effect itself and may be without any model: its effects are among those no
 * object holds, and know the area as their starter.
 */
void AreaStart(CGObject_C* area, const SpellRec* spell);
/** The area leaves, for good or out of sight: what it started ends, each model with its own end when it has one. */
void AreaEnd(CGObject_C* area);
/**
 * The animation a unit holds while it casts or channels a spell of a newer visual.
 *
 * @param casting   true for the cast, false for the channel
 * @return          false when the visual asks for none
 */
bool CastingAnim(const SpellRec* spell, bool casting, uint32_t* anim);

/**
 * The kits of the emotes of a unit. A kit an emote names is no spell: it is shown on the unit itself, its models and its
 * looped sounds last until it is taken off, and its animation is the one of the emote (Units::ChooseEmoteAnim).
 * Units::UpdateEmoteKit says when.
 */
RunningNewerVisuals::Emotes EmotesOf(Unit unit);
/**
 * Makes the unit show these kits and no other of an emote. One that is already shown stays as it is, and is shown once
 * when both emotes name it; on another model than before, all start again.
 */
void ShowEmotes(Unit unit, const RunningNewerVisuals::Emotes& wanted);
/** The animation a kit asks its unit to hold; false when it asks for none the client has. */
bool KitAnim(uint32_t kitId, uint32_t* anim);

/** Once a frame: the starts and the ends that waited, the missiles in flight. */
void Tick();

/**
 * The object leaves the sight of the player, whole, and may return: what it still had to do is dropped. Its effects
 * are cleared by the object itself, those of its auras too: they start again when it returns with its auras.
 */
void Gone(CGObject_C* object);

// ---- For checks.

/**
 * How many effects of newer visuals the object holds now, or started when it is an area; `lasting`: only those that do
 * not end by themselves.
 */
uint32_t EffectsOn(const CGObject_C* object, bool lasting);
/** How many objects have something waiting now. */
uint32_t Waiting();

} // namespace NewerVisuals
