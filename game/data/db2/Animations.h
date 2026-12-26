#pragma once

#include <cstdint>
#include "game/data/db2/AnimationRows.h"
#include "game/data/records/EmotesRec.h"

/**
 * What the game asks about an animation and about an emote, from the 3.3.5 files and from the newer ones.
 *
 * AnimationData and Emotes are each read from both kinds of file into one table of rows (g_animationTable,
 * g_emoteTable). Find is the one place that says which row an id means: the row of the newer file when it has one, else
 * the row of the 3.3.5 file, whole. The two kinds of row do not say things the same way, and the questions below are
 * asked here so that nobody else reads a flag of either.
 *
 * An animation without a row is still one: the newer emotes name some that no table describes, and a model that has the
 * sequence plays it. A model that has not falls back on the way it stands.
 */
namespace Animations {

/// Works out what the questions need from the rows. After ClientTables::Load, before anything asks.
void Load();

const AnimationRow* Find(uint32_t id);
/// One past the greatest id a script may name: the 506 of the 3.3.5 client while the rows are those of its file, every id
/// a model can hold once there are newer rows.
uint32_t Count();
/// Its name, "" when its file gives none.
const char* NameOf(uint32_t id);

/// What the animation is for the game, an id of ANIMATION_ID; ANIM_COUNT when it has no row.
int32_t BehaviorOf(uint32_t id);
/**
 * The animation that is this behaviour in this form (ANIMATION_TIER). An id whose own row has a form other than the
 * first is given back as it is, and so is an id past those of the 3.3.5 file whose row has the form asked for, whatever
 * its behaviour; without such a row, the lowest id of the behaviour in the form. An id past those of the 3.3.5 file that
 * no row describes is its own first form.
 */
bool FindForm(uint32_t behavior, int32_t tier, uint32_t* id);

/// What an animation is besides its behaviour. A behaviour the 3.3.5 client knows is answered by the lists of the client
/// (UnitAnimationKinds.h); these are for those it does not know, from the flags of their newer row.
enum class Kind {
    UpperBody,
    MeleeAttack,
    WeaponSpecial,
    Wound,
    Unarmed,
    DeadOrDying,
    Bow,
    Rifle,
    Thrown,
};

/// True for an animation whose behaviour the 3.3.5 client does not know, when its newer row says it is of the kind.
bool IsNewerOfKind(uint32_t id, Kind kind);

/// The animation stops the movement of its unit. What the newer rows say of it is not known (AnimationRows.h), so this
/// is what the 3.3.5 file says of the id, and no for an id it does not have.
bool StopsMovement(uint32_t id);

/// What the animation does with the weapons of its unit. No for an id without a row.
struct Weapons {
    bool awayAtOnce = false; ///< put away before anything else is looked at
    bool away = false;
    bool drawn = false;
};

Weapons WeaponsOf(uint32_t id);

/// The row it is asked of, played by a model that lacks the sequence: its fallback runs backwards, or stays on its last
/// frame.
bool FallbackPlaysBackwards(const AnimationRow& row);
bool FallbackHoldsLastFrame(const AnimationRow& row);

/**
 * The animations to try in place of one, from the nearest. The data has chains that come back to where they were: the
 * walk ends then, whatever their length, and keeps nothing of the way but one id.
 */
class Fallbacks {
    public:
    explicit Fallbacks(uint32_t id)
        : m_id(id), m_mark(id) {}

    uint32_t Id() const { return this->m_id; }
    /// Moves to the animation played in place of this one, and gives the row that names it. Null at the end: the
    /// animation has no row, is its own fallback, or the walk came back.
    const AnimationRow* Next();

    private:
    uint32_t m_id;
    // The walk is compared with one id it went through, which moves on at each doubling of the distance: a circle of
    // any length ends up holding it.
    uint32_t m_mark;
    uint32_t m_taken = 0;
    uint32_t m_limit = 1;
};

} // namespace Animations

namespace Emotes {

const EmoteRow* Find(uint32_t id);

/// The animation of the emote. A newer row that has none says so with -1: the unit stands.
int32_t AnimationOf(const EmoteRow& emote);
bool Has(const EmoteRow& emote, EMOTE_FLAGS flag);
EMOTESPECPROCS ProcedureOf(const EmoteRow& emote);
/// The first emote with the flag that has none of the flags of a talk asked before it (Units::RequestTalkEmote), or null.
const EmoteRow* FirstTalk(EMOTE_FLAGS flag);
/// The sound of the emote as its own row names it.
int32_t SoundOf(const EmoteRow& emote);
/// The sound the 3.3.5 file gives the emote: for a newer row whose sound the client does not have. 0: none.
int32_t StockSoundOf(const EmoteRow& emote);

} // namespace Emotes
