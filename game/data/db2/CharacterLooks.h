#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>
#include "game/data/db2/CharacterRows.h"

struct CreatureDisplayRow;
struct CreatureModelRow;

/**
 * How a character looks, from the tables of the newer files (CharacterRows.h): the model of its race and sex, and from
 * its choices the meshes that model shows and the textures it wears.
 *
 * A newer model has options, each with choices. A character may be given its choices, one by one (GivenChoice). What
 * they leave open is said by the five numbers of a 3.3.5 character, its skin, its face, its hair, the colour of its
 * hair, its beard: the table of conversion says which choices each number stands for. A creature dressed like a
 * character has its choices in a table of its own. An option that nothing chose takes its first choice, and a choice
 * that asks for a class or for another choice the character does not have gives its place to the first one that can be
 * taken.
 *
 * All of it is of the newer files: nothing is filled from CharSections, CharHairGeosets or CharacterFacialHairStyles,
 * and those are read for a character drawn with its 3.3.5 model alone. CreatureLooks says which of the two models a
 * character has. Without the newer files Load leaves everything empty, and no race has a newer model.
 *
 * The setting hdPlayerModels is read by Load: 0 gives the races their 3.3.5 models back. A creature that only the newer
 * files have keeps its look.
 *
 * Main thread only: which files of textures an archive holds is asked once for each, as looks need them.
 */

/// How a layer is laid on what is under it.
enum class CharacterBlend : uint8_t {
    /// Takes the place of what is under it, alpha included.
    Copy,
    /// Laid by its alpha.
    Alpha,
    /// The colours multiplied, laid by its alpha.
    Multiply,
    /// Darkens where what is under it is dark, lightens where it is light, laid by its alpha.
    Overlay,
    /// The colours added, less their product, laid by its alpha.
    Screen,
    /// Laid by its alpha, and what is under it becomes as opaque as both together.
    AlphaAdd,
};

/// A rectangle of the skin of a model.
struct CharacterRectangle {
    uint32_t section = 0;
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;
};

/// The size of the skin of a model and its rectangles.
struct CharacterLayout {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<CharacterRectangle> rectangles;
};

/// One texture laid on a character.
struct CharacterLayer {
    /// The path of the texture.
    std::string file;
    /// CharacterLayerRow::TARGETS, or another number: what of the character it shows.
    uint32_t target = 0;
    /// CharacterLayerRow::sections.
    int32_t sections = -1;
    CharacterBlend blend = CharacterBlend::Copy;
};

/// A texture of the model, put together from its layers, the first one under the others.
struct CharacterTexture {
    /// The kind of texture of the model: CharacterLayerRow::textureType.
    uint32_t type = 0;
    std::vector<CharacterLayer> layers;
};

/// A texture given to an extra model.
struct CharacterExtraTexture {
    /// The kind of texture of the model.
    uint32_t type = 0;
    /// The path of its file.
    std::string file;

    bool operator==(const CharacterExtraTexture&) const = default;
};

/// Another model a character has beside its own, moved by the same bones. One file may be there several times with other
/// textures: the file and the textures together say which model it is.
struct CharacterExtraModel {
    /// The number of its file: WorldFileNames::All() has the path.
    uint32_t file = 0;
    /// The sections it shows, as group * 100 + mesh. The others are hidden.
    std::vector<uint32_t> geosets;
    /// A kind the model needs and that is not here is the one of the character. Empty for the models of the choices.
    std::vector<CharacterExtraTexture> textures;

    bool operator==(const CharacterExtraModel&) const = default;
};

/// What the choices of a character, and what it wears, ask of who draws its model.
struct CharacterParts {
    /// The numbers of the files that give bones another place, in the order they apply.
    std::vector<uint32_t> boneSets;
    /// The models that move with the bones of its own.
    std::vector<CharacterExtraModel> models;

    bool operator==(const CharacterParts&) const = default;
};

/// A choice given to a character by its number, whatever its five numbers say.
struct GivenChoice {
    /// ChrCustomizationOption. 0: the one of the choice.
    uint32_t option = 0;
    /// ChrCustomizationChoice.
    uint32_t choice = 0;

    bool operator==(const GivenChoice&) const = default;
};

/// What becomes of a choice that was given.
enum class ChoiceFate : uint32_t {
    Kept = 0,
    /// The tables have no such choice.
    UnknownChoice = 1,
    /// Its option is one of another model.
    OtherModel = 2,
    /// It was given for another option than its own.
    OptionMismatch = 3,
    /// Another one given after it is of the same option.
    DuplicateOption = 4,
    /// It needs another choice the character does not have.
    NeedsChoice = 5,
    /// There is no character with a newer model to say it of.
    NotJudged = 255,
};

/// What a model shows for the choices of a character.
struct CharacterLook {
    const CharacterModelRow* model = nullptr;
    const CharacterLayout* layout = nullptr;
    /// The choices taken, one for each option at most.
    std::vector<uint32_t> choices;
    /// The meshes shown, as group * 100 + mesh.
    std::vector<uint32_t> geosets;
    /// Every mesh the options of the model can show: those that are not in `geosets` are hidden.
    std::span<const uint32_t> governed;
    std::vector<CharacterTexture> textures;
    std::vector<const CharacterItemGeosetRow*> itemGeosets;
    CharacterParts parts;

    explicit operator bool() const {
        return this->model != nullptr;
    }
};

/// The five numbers of a 3.3.5 character.
struct CharacterValues {
    uint32_t raceId = 0;
    uint32_t sexId = 0;
    /// 0: not known, as for a corpse. The other numbers may then name what only one class has.
    uint32_t classId = 0;
    uint32_t skin = 0;
    uint32_t face = 0;
    uint32_t hairStyle = 0;
    uint32_t hairColor = 0;
    uint32_t facialHair = 0;
};

namespace CharacterLooks {

/** Joins the rows. Called once, after the tables are read and before CreatureLooks::Load. */
void Load();

/** Finds the paths of the models. Called by CreatureLooks::Load, once it knows the files of the newer creatures. */
void FinishModels();

/** The model of a race and a sex, or null when the newer files have none for them. */
const CharacterModelRow* Find(uint32_t raceId, uint32_t sexId);

/** The race of a model: the first one, of those that share it. 0: none. */
uint32_t RaceOf(const CharacterModelRow& model);

/**
 * The look of creature a race and a sex have in the newer files, for the look the 3.3.5 file of races gives them: the
 * server and the game name the characters of a race by that 3.3.5 look.
 *
 * @return    a row of the newer file, or null when `displayId` is not the look of a race, when its race has none, or when
 *            the setting is off
 */
const CreatureDisplayRow* DisplayOfRace(uint32_t displayId);

/**
 * The look the 3.3.5 file of races gives the character of a newer model: what to ask for what only the 3.3.5 files
 * say of such a character, its voice and its blood. 0: no race of the 3.3.5 file has the model.
 */
uint32_t StockDisplayOf(const CharacterModelRow& model);

/**
 * The model of character a body is of.
 *
 * The file of a body decides, whichever row names it: the meshes and the textures of a newer body are those of its
 * choices, and the 3.3.5 files know nothing of them. A 3.3.5 row that names such a file is drawn by the newer rules,
 * also when the data has the same file at the path of the 3.3.5 model of the race.
 *
 * @return    null for any other model
 */
const CharacterModelRow* OfBody(const CreatureModelRow* body);

/**
 * Whether a file is the one of a newer body, as OfBody, for who has the model and not its row.
 *
 * @param path    of a loaded model, whatever its extension
 */
bool IsBodyFile(const char* path);

/** Whether a file is the one of a body. */
bool IsFileOf(const CreatureModelRow& body, const char* path);

/** Whether the newer files have choices at all. */
bool HasChoices();

/** The option of a choice. 0: there is no such choice. */
uint32_t OptionOf(uint32_t choiceId);

/** What a model shows for a character: what it was given, and for the rest its 3.3.5 numbers. */
CharacterLook Choose(const CharacterModelRow& model, const CharacterValues& values, std::span<const GivenChoice> given = {});

/**
 * The choices Choose takes, without what they show.
 *
 * @param fates    as many as `given`, or none: what becomes of each
 * @return         one choice for each option of the model that has one, in the order of the options
 */
std::vector<GivenChoice> Judge(const CharacterModelRow& model, const CharacterValues& values, std::span<const GivenChoice> given, std::span<ChoiceFate> fates);

/**
 * The body of a character: the one of its model, or another one that a choice puts in its place and that can be drawn.
 * Null when the model has none that can be drawn.
 */
const CreatureModelRow* BodyOf(const CharacterModelRow& model, const CharacterValues& values, std::span<const GivenChoice> given);

/**
 * Whether the newer files have a list of choices for a creature dressed like a character. They have one for creatures of
 * the 3.3.5 file too: a creature has one number in both files, and a list says more of a newer body than the five numbers.
 */
bool HasOwnChoices(const CreatureExtraRow& extra);

/**
 * Whether a creature can be dressed by the race and the sex of its row. The 3.3.5 rules have them as indexes into their
 * tables, and need a race of the 3.3.5 files. A newer body needs one of the newer files, which have races of their own.
 */
bool CanDress(const CreatureExtraRow& extra, const CreatureModelRow* body);

/** What a model shows for a creature dressed like a character, from its own list of choices. */
CharacterLook ChooseCreature(const CharacterModelRow& model, const CreatureExtraRow& extra);

/** The skin of such a creature, with what it wears painted on it. False when it has none that an archive holds. */
bool BakedSkin(const CreatureExtraRow& extra, char* path, size_t pathSize);

/** The files of the colours of a material: its number, then that of the file. */
std::span<const std::pair<uint32_t, uint32_t>> FilesOfMaterial(uint32_t material);

/**
 * Whether a helmet hides a group of meshes on a race.
 *
 * @param known    set to whether the newer file knows the helmet at all; when it does not, the 3.3.5 row says it
 */
bool HelmetHides(uint32_t helmetId, uint32_t raceId, uint32_t group, bool& known);

} // namespace CharacterLooks
