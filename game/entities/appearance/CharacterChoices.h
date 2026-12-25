#pragma once

#include <cstdint>
#include <span>
#include "game/data/tables/CharacterLooks.h"
#include "game/ui/character-select/ComponentData.h"

class CCharacterComponent;

/**
 * The choices given to the characters of players, for the newer models (CharacterLooks.h).
 *
 * A list gives choices to a subject: CREATION, the character of the creation screen, or the GUID of a player, wherever
 * that player is drawn: the selection screen, the world, the frames of the interface, and the corpse the player leaves.
 * It is kept by subject, also when nobody of that subject is there: a character that comes later comes with it. What
 * the list does not name, or names in a way that cannot be drawn (ChoiceFate), is said by the five numbers of the
 * character, then by its class, then by the first choice.
 *
 * A list lives until Clear or Forget. What a character shows stays until the new look is whole. A list that puts another
 * body in place of the one of the model has the character made again (CharacterSubject::remake).
 *
 * The characters of one subject may be several, a unit of the world and its copies in the interface. Read, List and
 * Look speak of the character itself, never of a copy.
 *
 * Main thread only. Every function answers at once; the drawing follows in the coming frames.
 */
namespace CharacterChoices {

/// The subject of the creation screen.
constexpr uint64_t CREATION = 0;
/// The longest list.
constexpr uint32_t LONGEST = 64;

struct State {
    /// Of the last Set or Clear, 0: never set. One counter for all subjects, which only grows.
    uint32_t revision = 0;
    /// The one the character shows whole: `revision` once it is done.
    uint32_t shownRevision = 0;
    /// Whether a character of the subject is there. When it is not, what follows is 0.
    bool isDrawn = false;
    /// Whether it has a newer model. A list does not change a 3.3.5 one.
    bool isNewer = false;
    /// CharacterModelRow::id.
    uint32_t modelId = 0;
    uint32_t raceId = 0;
    uint32_t sexId = 0;
    uint32_t classId = 0;
    /// The entries of the list, and those that are ChoiceFate::Kept.
    uint32_t setCount = 0;
    uint32_t keptCount = 0;
};

/**
 * Gives a subject a list in place of the one it had. Of two entries for one option the later wins. No entry at all is
 * Clear. A list that names the same choices for the same options as the present one, in any order, changes nothing.
 *
 * @return    the revision; 0, and nothing is done, for more than LONGEST entries, for `choices` null with a count, or
 *            when the data has no newer looks
 */
uint32_t Set(uint64_t subject, const GivenChoice* choices, uint32_t count);

/** Forgets the list of a subject. Gives the revision, or 0 when the subject never had a list. */
uint32_t Clear(uint64_t subject);

State Read(uint64_t subject);

/**
 * The list as it was set.
 *
 * @param out         where to write; null only counts
 * @param fates       what becomes of each entry, judged now. Null: it is not asked
 * @param capacity    how many entries `out` and `fates` hold
 * @return            how many entries the list has
 */
uint32_t List(uint64_t subject, GivenChoice* out, ChoiceFate* fates, uint32_t capacity);

/**
 * The whole look of the character of a subject: one choice for each option of its model, in the order of the options.
 * Same rule as List. 0 without a character that has a newer model.
 */
uint32_t Look(uint64_t subject, GivenChoice* out, uint32_t capacity);

/**
 * Sets the function told when a character first shows its look whole, then each time the revision it shows changes. It
 * is called between two frames, never from inside Set or Clear, and may call both. A copy is not told, nor an item put
 * on. One function; null removes it.
 */
void SetShown(void (*function)(uint64_t subject, uint32_t revision));

/**
 * Forgets every list and the function of SetShown: who gave them goes, and the client with it. No character is changed
 * for it. The revisions go on.
 */
void Forget();

// ---- For those who draw the characters.

/** The list of a subject; empty when it has none. */
std::span<const GivenChoice> Of(uint64_t subject);

/** State::revision. */
uint32_t RevisionOf(uint64_t subject);

/** The five numbers of a character, with its race, sex and class. */
CharacterValues ValuesOf(const CharacterPreferences& preferences);

/**
 * The model to make for a character of a subject.
 *
 * @param usual    the one of its look, which it has unless a choice puts another body in its place
 */
const CreatureModelRow* BodyOf(uint64_t subject, const CharacterPreferences& preferences, const CreatureModelRow* usual);

/** A component has a subject from now on, as CharacterSubject of its data says. */
void Come(CCharacterComponent& component);

/** A component goes away. */
void Leave(CCharacterComponent& component);

/**
 * A component shows a new look, whole.
 *
 * @param first        it showed none before
 * @param otherList    the look follows another list than the one before
 */
void Shown(CCharacterComponent& component, bool first, bool otherList);

/**
 * Makes again the characters whose next body is read, or whose present one is damaged, and tells what was shown. Once a
 * frame, between two frames.
 */
void GoOn();

} // namespace CharacterChoices
