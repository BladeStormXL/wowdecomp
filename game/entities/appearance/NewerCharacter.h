#pragma once

#include <cstdint>
#include <memory>
#include <vector>
#include "engine/services/Types.h"
#include "game/data/tables/CharacterLooks.h"
#include "game/entities/appearance/CharacterSheet.h"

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
        /// Whether the model was given the texture.
        bool given = false;
    };

    const CharacterModelRow* model = nullptr;
    CharacterLook look;
    /// Another number each time `look.parts` changes, and never one that another character had. 0: no choice was made.
    uint32_t partsVersion = 0;
    /// Whether `look` is the one of the present values.
    bool chosen = false;
    /// Whether the sheets were asked for the present look and the present armour.
    bool asked = false;
    /// The skin of a creature that has it whole in a file, with what it wears.
    HTEXTURE baked = nullptr;
    std::vector<Sheet> sheets;

    ~NewerCharacter();
};
