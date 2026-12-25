#pragma once

#include <cstdint>
#include <memory>
#include <vector>
#include "engine/services/Types.h"
#include "game/data/tables/CharacterLooks.h"
#include "game/entities/appearance/CharacterSheet.h"

class CM2Model;
struct CreatureModelRow;
class ModelBoneSetFile;

/**
 * What a component has of a character whose model is of the newer files (CharacterLooks.h), in place of the pictures and
 * the meshes a 3.3.5 character takes from CharSections, CharHairGeosets and CharacterFacialHairStyles.
 *
 * The rest of the component serves both: what the character wears, its order, the armour, its colours. The armour is
 * that of the 3.3.5 files, laid in the rectangles the layout of the newer model gives the same parts of the body.
 */
struct NewerCharacter {
    /// A texture of the model that is made of several pictures.
    struct Sheet {
        /// CharacterTexture::type.
        uint32_t type = 0;
        std::unique_ptr<CharacterSheet> sheet;
        /// Whether the look that was asked for has it. One that is left out goes when that look is shown.
        bool asked = false;
        /// Whether the model was given the texture.
        bool given = false;
    };

    /// A texture of the model that is one file.
    struct Picture {
        /// CharacterTexture::type.
        uint32_t type = 0;
        HTEXTURE texture = nullptr;
    };

    const CharacterModelRow* model = nullptr;
    CharacterLook look;
    /// CharacterLook::parts of what the character shows: those of `look` once it is shown whole.
    CharacterParts parts;
    /// Another number each time `parts` changes, and never one that another character had. 0: no choice was made.
    uint32_t partsVersion = 0;
    /// Whether `look` is the one of the present values.
    bool chosen = false;
    /// Whether the sheets were asked for the present look and the present armour.
    bool asked = false;
    /// The skin of a creature that has it whole in a file, with what it wears.
    HTEXTURE baked = nullptr;
    std::vector<Sheet> sheets;
    /// Those of `look` the model was not given yet.
    std::vector<Picture> pictures;
    /// The files that pose the bones of `look`, kept from the choice on for the model to find them read.
    std::vector<std::shared_ptr<ModelBoneSetFile>> boneSets;
    /// The list of choices `look` was taken with, and the one the character shows whole: CharacterChoices::RevisionOf.
    uint32_t chosenRevision = 0;
    uint32_t shownRevision = 0;
    /// Whether the character was shown whole once.
    bool shown = false;
    /// The model of the body the choices ask for in place of the present one, while it is read, and its row.
    CM2Model* nextBody = nullptr;
    const CreatureModelRow* nextBodyRow = nullptr;
    /// Whether the file of the present body is damaged, and what can be done about it is done.
    bool damaged = false;

    ~NewerCharacter();
    void ForgetPictures();
    void ForgetNextBody();
};
