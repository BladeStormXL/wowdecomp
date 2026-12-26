#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/appearance/Types.h"
#include "game/ui/login/Types.h"

class CCharacterComponent;
class CM2Model;
struct CreatureExtraRow;
struct CreatureModelRow;

/// Whose choices a character follows, and what is done with it when they change (CharacterChoices.h).
struct CharacterSubject {
    enum class Kind : uint8_t {
        /// Nobody's: a creature, or a character known by its five numbers alone.
        Nobody,
        /// It is the character itself.
        Itself,
        /// One more model of it: a frame of the interface, a corpse.
        Copy,
    };

    Kind kind = Kind::Nobody;
    /// The GUID of a player, or CharacterChoices::CREATION.
    uint64_t guid = 0;
    /// What has the component, for `remake` and `shown`.
    void* owner = nullptr;
    /**
     * Makes the character again, whose choices ask for another body, or whose body is damaged. The model of another body
     * is read, and the component is asked again at the next frame when it is still there. Null: it keeps its body.
     */
    void (*remake)(CCharacterComponent& component) = nullptr;
    /// A new look is now shown, in place of another one: who has copies of the character makes them again. Null: nobody has any.
    void (*shown)(CCharacterComponent& component) = nullptr;
};

class ComponentData {
    public:
    enum DATA_FLAGS : uint32_t {
        NPC_SKIN = 0x1,
        HIGH_RESOLUTION = 0x2,
        INITIAL_CLEAR_MASK = 0x3u,
    };

    enum DATA_BITS : int32_t {
        HIGH_RESOLUTION_BIT_INDEX = 1,
    };

    CharacterPreferences preferences;
    CM2Model* model2;
    /// The row `model2` was made of. Its file says by which rules the character is drawn: without one, by those of the 3.3.5 files.
    const CreatureModelRow* body;
    uint32_t flags;
    char npcSkinTexture [260];
    uint32_t geosets [NUM_CHARGEOSETS];
    /// The creature the character is, when the newer files have its choices, which say its look in place of the preferences.
    /// Null for a player and for a creature that has its five numbers alone.
    const CreatureExtraRow* creature;
    CharacterSubject subject;

    ComponentData();
    void SetPreferences(const CharacterPreferences* preferences);
    /**
     * Takes the race, the sex, the look and the skin of a creature made like the character of a player. `body` is set before.
     *
     * @return    false for a row of the 3.3.5 file that names no skin: such a creature is not dressed, but on a newer body, whose choices
     *            make a skin
     */
    bool SetCreature(const CreatureExtraRow& extra);
};

inline ComponentData::ComponentData() {
    this->flags &= ~ComponentData::DATA_FLAGS::INITIAL_CLEAR_MASK;
    this->preferences.m_raceID = 0;
    this->preferences.m_sexID = 0;
    this->preferences.m_classId = 0;
    this->preferences.m_hairColorId = 0;
    this->preferences.m_skinID = 0;
    this->preferences.m_faceId = 0;
    this->preferences.m_facialHairId = 0;
    this->preferences.m_hairStyleId = 0;
    this->npcSkinTexture[0] = 0;
    this->model2 = nullptr;
    this->body = nullptr;
    this->creature = nullptr;
    this->geosets[CHARGEOSET_HAIR] = CHARACTER_GEOSET_ID::HAIR_DEFAULT;
    this->geosets[CHARGEOSET_BEARD] = CHARACTER_GEOSET_ID::BEARD_DEFAULT;
    this->geosets[CHARGEOSET_SIDEBURN] = CHARACTER_GEOSET_ID::SIDEBURN_DEFAULT;
    this->geosets[CHARGEOSET_MOUSTACHE] = CHARACTER_GEOSET_ID::MOUSTACHE_DEFAULT;
    this->geosets[CHARGEOSET_GLOVE] = CHARACTER_GEOSET_ID::GLOVE_DEFAULT;
    this->geosets[CHARGEOSET_BOOT] = CHARACTER_GEOSET_ID::BOOT_DEFAULT;
    this->geosets[CHARGEOSET_SHIRT] = CHARACTER_GEOSET_ID::SHIRT_DEFAULT;
    this->geosets[CHARGEOSET_EAR] = CHARACTER_GEOSET_ID::EAR_VARIANT_2;
    this->geosets[CHARGEOSET_SLEEVES] = CHARACTER_GEOSET_ID::SLEEVES_DEFAULT;
    this->geosets[CHARGEOSET_PANTS] = CHARACTER_GEOSET_ID::PANTS_DEFAULT;
    this->geosets[CHARGEOSET_DOUBLET] = CHARACTER_GEOSET_ID::DOUBLET_DEFAULT;
    this->geosets[CHARGEOSET_PANTDOUBLET] = CHARACTER_GEOSET_ID::PANTDOUBLET_DEFAULT;
    this->geosets[CHARGEOSET_TABARD] = CHARACTER_GEOSET_ID::TABARD_DEFAULT;
    this->geosets[CHARGEOSET_ROBE] = CHARACTER_GEOSET_ID::ROBE_DEFAULT;
    this->geosets[CHARGEOSET_LOINCLOTH] = CHARACTER_GEOSET_ID::LOINCLOTH_DEFAULT;
    this->geosets[CHARGEOSET_CAPE] = CHARACTER_GEOSET_ID::CAPE_DEFAULT;
    this->geosets[CHARGEOSET_FACIALJEWELRY] = CHARACTER_GEOSET_ID::FACIALJEWELRY_DEFAULT;
    this->geosets[CHARGEOSET_EYEEFFECTS] = CHARACTER_GEOSET_ID::EYEEFFECTS_DEFAULT;
    this->geosets[CHARGEOSET_BELT] = CHARACTER_GEOSET_ID::BELT_DEFAULT;
}

inline void ComponentData::SetPreferences(const CharacterPreferences* preferences) {
    if (!preferences) {
        return;
    }

    this->preferences.m_raceID = preferences->m_raceID;
    this->preferences.m_sexID = preferences->m_sexID;
    this->preferences.m_classId = preferences->m_classId;
    this->preferences.m_hairColorId = preferences->m_hairColorId;
    this->preferences.m_skinID = preferences->m_skinID;
    this->preferences.m_faceId = preferences->m_faceId;
    this->preferences.m_facialHairId = preferences->m_facialHairId;
    this->preferences.m_hairStyleId = preferences->m_hairStyleId;
}
