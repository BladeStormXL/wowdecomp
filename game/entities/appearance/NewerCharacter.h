#pragma once

#include <cstdint>
#include <memory>
#include <vector>
#include "engine/services/Types.h"
#include "game/data/tables/CharacterLooks.h"
#include "game/data/tables/ItemLooks.h"
#include "game/entities/appearance/CharacterSheet.h"
#include "game/entities/appearance/Types.h"

class CM2Model;
struct CreatureModelRow;
class ModelBoneSetFile;

/**
 * What a component has of a character whose model is of the newer files (CharacterLooks.h), in place of the pictures and
 * the meshes a 3.3.5 character takes from CharSections, CharHairGeosets and CharacterFacialHairStyles.
 *
 * The rest of the component serves both: what the character wears, its order, the armour, its colours. The armour is
 * laid in the rectangles the layout of the newer model gives the same parts of the body. An item that has a newer look
 * (ItemLooks.h) is worn by it: its models and its textures are read first, and put on with the rest of the look. One
 * that has none is that of the 3.3.5 files, put on as on a 3.3.5 body.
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
        /// As the look of an item names it; empty for a choice.
        std::string path;
    };

    /// A model of an item that is laid at a point of the body.
    struct Worn {
        ITEM_SLOT slot = ITEMSLOT_NONE;
        uint32_t link = 0;
        ItemModel source;
        /// Its own reference to it, beside that of the body.
        CM2Model* model = nullptr;
        std::vector<Picture> pictures;
    };

    /// A model of an item that moves with the bones of the body. Who draws it makes one of its own, from CharacterParts: this one keeps
    /// its file and its textures read, for it to be there in the frame the body changes.
    struct Piece {
        CharacterExtraModel part;
        std::string path;
        CM2Model* file = nullptr;
        std::vector<Picture> pictures;
    };

    const CharacterModelRow* model = nullptr;
    CharacterLook look;
    /// What the character shows: the parts of `look` and the pieces it wears, once it is shown whole.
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
    /// Whether `nextWorn`, `nextPieces` and `nextCape` are those of what it wears now.
    bool wornChosen = false;
    /// Whether a file of what it wears cannot be read: WearAgain.
    bool wornLost = false;
    /// The models of its items the body has, and those it is given with the next look.
    std::vector<Worn> worn;
    std::vector<Worn> nextWorn;
    /// The same for its pieces.
    std::vector<Piece> pieces;
    std::vector<Piece> nextPieces;
    /// The horns and other models of the choices of `look`.
    std::vector<Piece> choicePieces;
    /// What its cape gives the body, until the body has it.
    std::vector<Picture> nextCape;
    /// The newer look each item was put on with, which stays when ItemLooks has another one since; null for a 3.3.5 look.
    std::shared_ptr<const ItemLook> wornLooks[NUM_ITEM_SLOT];
    /// ItemLooks::Revision when `wornLooks` were last looked at.
    uint32_t looksRevision = 0;
    /// Whether a slot may have models of a 3.3.5 look on the body.
    bool hasStock[NUM_ITEM_SLOT] = {};
    /// The glow of each item: a row of ItemVisuals.
    int32_t visuals[NUM_ITEM_SLOT] = {};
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
    static void Forget(std::vector<Picture>& pictures);
    static void Forget(std::vector<Worn>& worn);
    static void Forget(std::vector<Piece>& pieces);
    void ForgetNextBody();
};
