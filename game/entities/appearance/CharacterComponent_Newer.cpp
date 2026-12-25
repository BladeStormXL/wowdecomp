#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>
#include "engine/base/Handle.h"
#include "engine/base/Status.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/HelmetGeosetVisDataRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/tables/CharacterLooks.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/NewerCharacter.h"

// The characters whose model is of the newer files. See NewerCharacter.h.

namespace {

/// The groups of meshes of a newer model, a hundred numbers each.
constexpr uint32_t GROUPS = 100;
/// The parts of the face, which are all shown.
constexpr uint32_t FACE_GROUP = 32;
/// The ears, where the first mesh stands for none.
constexpr uint32_t EAR_GROUP = 7;
/// The groups that show nothing unless a choice asks for it: the glow of the eyes, and what the hands of some hold.
constexpr uint32_t ASKED_GROUPS[] = { 17, 35 };
/// The feet: the first mesh has toes, the second fits in a boot.
constexpr uint32_t FEET_GROUP = 20;
constexpr uint32_t CAPE_GROUP = 15;

/// The level of the setting of the textures of characters at which a newer skin has its own size.
constexpr uint32_t WHOLE_LEVEL = 8;

uint32_t MeshOf(uint32_t group, uint32_t mesh) {
    return group * CHARACTER_GEOSET_ID::GROUP_SIZE + mesh;
}

void HideGroup(CM2Model* model, uint32_t group) {
    // The first group has the body, as its mesh 0.
    model->SetGeometryVisible(MeshOf(group, group ? 0 : 1), MeshOf(group, CHARACTER_GEOSET_ID::LAST_VARIANT), 0);
}

void Show(CM2Model* model, uint32_t mesh) {
    model->SetGeometryVisible(mesh, mesh, 1);
}

/// Whether a texture of the model is a file as it is.
bool IsOnePicture(const CharacterTexture& texture) {
    return texture.type != M2TEX_SKIN && texture.layers.size() == 1 && texture.layers[0].sections == -1;
}

HTEXTURE OpenTexture(const char* path) {
    CStatus status;
    const CGxTexFlags flags(GxTex_LinearMipLinear, 1, 1, 0, 0, 0, 1);
    return TextureCreate(path, flags, &status, 0);
}

/// Whether a helmet hides a group of meshes, from the 3.3.5 file: for a helmet the newer one does not have.
bool StockHelmetHides(uint32_t helmetId, uint32_t raceId, uint32_t group) {
    // The groups of the columns of the file.
    static constexpr uint32_t COLUMNS[] = { 0, 1, 2, 3, EAR_GROUP, 16, 17 };
    const HelmetGeosetVisDataRec* row = g_helmetGeosetVisDataDB.GetRecord(helmetId);
    const auto column = std::find(std::begin(COLUMNS), std::end(COLUMNS), group);
    return row && raceId < 32 && column != std::end(COLUMNS) && (row->m_hideGeoset[column - std::begin(COLUMNS)] & (1u << raceId));
}

} // namespace

NewerCharacter::~NewerCharacter() {
    if (this->baked) {
        HandleClose(reinterpret_cast<HOBJECT>(this->baked));
    }
}

bool ComponentData::SetCreature(const CreatureExtraRow& extra) {
    this->preferences.m_raceID = extra.raceId;
    this->preferences.m_sexID = extra.sexId;
    this->preferences.m_skinID = extra.skinId;
    this->preferences.m_faceId = extra.faceId;
    this->preferences.m_hairStyleId = extra.hairStyleId;
    this->preferences.m_hairColorId = extra.hairColorId;
    this->preferences.m_facialHairId = extra.facialHairId;

    if (CreatureLooks::IsNewer(extra)) {
        this->creature = &extra;

        if (CharacterLooks::BakedSkin(extra, this->npcSkinTexture, sizeof(this->npcSkinTexture))) {
            this->flags |= DATA_FLAGS::NPC_SKIN;
        }

        // Without a file of its own the skin is put together from the choices, as that of a player.
        return true;
    }

    if (!extra.bakeName || !*extra.bakeName) {
        return false;
    }

    this->flags |= DATA_FLAGS::NPC_SKIN;
    SStrPrintf(this->npcSkinTexture, sizeof(this->npcSkinTexture), "%s%s", "Textures\\BakedNpcTextures\\", extra.bakeName);
    return true;
}

bool CCharacterComponent::InitNewer() {
    CM2Model* model = this->m_data.model2;
    const CharacterModelRow* character = CharacterLooks::OfFile(model->m_shared->m_fileName);

    if (!character) {
        return false;
    }

    this->m_newer = std::make_unique<NewerCharacter>();
    this->m_newer->model = character;
    this->m_flags = (this->m_flags & ~(FLAGS::DISPLAY_RESET_MASK | FLAGS::BARE_FEET)) | FLAGS::TEXTURES_AND_GEOSETS_DIRTY;
    this->m_flags |= character->flags & CharacterModelRow::FLAGS::BARE_FEET ? FLAGS::BARE_FEET : 0;
    this->m_dirtySections = 0xFFFFFFFF;
    this->InvalidateComponentRequest();
    this->m_gxTexFormat = this->m_data.flags & ComponentData::DATA_FLAGS::HIGH_RESOLUTION ? CCharacterComponent::s_gxFormatHigh : CCharacterComponent::s_gxFormat;

    if (this->m_baseTexture) {
        GxTexSetCannotUpdate(TextureGetGxTex(this->m_baseTexture, 1, nullptr));
        HandleClose(reinterpret_cast<HOBJECT>(this->m_baseTexture));
        this->m_baseTexture = nullptr;
    }

    if (this->m_data.flags & ComponentData::DATA_FLAGS::NPC_SKIN) {
        this->m_newer->baked = OpenTexture(this->m_data.npcSkinTexture);

        if (this->m_newer->baked) {
            model->ReplaceTexture(M2TEX_SKIN, this->m_newer->baked);
        } else {
            this->m_data.flags &= ~ComponentData::DATA_FLAGS::NPC_SKIN;
        }
    }

    return true;
}

const CharacterParts* CCharacterComponent::GetParts(uint32_t& version) const {
    version = this->m_newer ? this->m_newer->partsVersion : 0;
    return version ? &this->m_newer->look.parts : nullptr;
}

void CCharacterComponent::ChangeNewer() {
    this->m_newer->chosen = false;
    this->m_flags |= FLAGS::GEOSETS_DIRTY;
    this->SetDirtySections(0xFFFFFFFF);
}

void CCharacterComponent::ChooseNewer() {
    NewerCharacter& newer = *this->m_newer;
    const CharacterPreferences& chosen = this->m_data.preferences;

    const CharacterParts before = std::move(newer.look.parts);

    if (this->m_data.creature) {
        newer.look = CharacterLooks::ChooseCreature(*newer.model, *this->m_data.creature);
    } else {
        CharacterValues values;
        values.raceId = chosen.m_raceID;
        values.sexId = chosen.m_sexID;
        values.classId = chosen.m_classId;
        values.skin = chosen.m_skinID;
        values.face = chosen.m_faceId;
        values.hairStyle = chosen.m_hairStyleId;
        values.hairColor = chosen.m_hairColorId;
        values.facialHair = chosen.m_facialHairId;
        newer.look = CharacterLooks::Choose(*newer.model, values);
    }

    if (!newer.partsVersion || newer.look.parts != before) {
        static uint32_t s_version = 0;
        newer.partsVersion = ++s_version;
    }

    for (const CharacterTexture& texture : newer.look.textures) {
        if (!IsOnePicture(texture)) {
            continue;
        }

        if (HTEXTURE picture = OpenTexture(texture.layers[0].file.c_str())) {
            this->m_data.model2->ReplaceTexture(texture.type, picture);
            HandleClose(reinterpret_cast<HOBJECT>(picture));
        }
    }

    this->m_data.model2->SetBoneSets(newer.look.parts.boneSets);
    newer.chosen = true;
}

void CCharacterComponent::AskNewerSheets() {
    NewerCharacter& newer = *this->m_newer;
    const CharacterLayout* layout = newer.look.layout;

    if (!layout) {
        return;
    }

    const uint32_t smaller = CCharacterComponent::s_mipLevels < WHOLE_LEVEL ? WHOLE_LEVEL - CCharacterComponent::s_mipLevels : 0;
    const bool noPants = this->m_flags & FLAGS::HIDE_PANTS_AND_BELT;

    for (const CharacterTexture& texture : newer.look.textures) {
        const bool skin = texture.type == M2TEX_SKIN;

        if (IsOnePicture(texture) || (skin && newer.baked)) {
            continue;
        }

        std::vector<CharacterSheetLayer> layers;
        const auto lay = [&](const std::shared_ptr<CharacterPicture>& picture, CharacterBlend blend, int32_t x, int32_t y, int32_t width, int32_t height) {
            if (picture) {
                layers.push_back({ picture, blend, x >> smaller, y >> smaller, std::max(width >> smaller, 1), std::max(height >> smaller, 1) });
            }
        };
        // Lays a picture on the parts of the body that are asked for.
        const auto layOn = [&](const std::shared_ptr<CharacterPicture>& picture, CharacterBlend blend, uint32_t sections) {
            for (const CharacterRectangle& at : layout->rectangles) {
                if (sections & (1u << at.section)) {
                    lay(picture, blend, at.x, at.y, at.width, at.height);
                }
            }
        };

        for (const CharacterLayer& layer : texture.layers) {
            // What is under the armour of a part of the body is not drawn with it.
            if (layer.target == CharacterLayerRow::TARGETS::UNDERWEAR_TORSO && (this->m_section[SECTION_TORSO_UPPER].m_layerMask & 0x7)) {
                continue;
            }

            if (layer.target == CharacterLayerRow::TARGETS::UNDERWEAR_LEGS && !noPants && (this->m_section[SECTION_LEG_UPPER].m_layerMask & 0x3)) {
                continue;
            }

            const std::shared_ptr<CharacterPicture> picture = CharacterPicture::Of(layer.file);

            if (layer.sections == -1) {
                lay(picture, layer.blend, 0, 0, static_cast<int32_t>(layout->width), static_cast<int32_t>(layout->height));
            } else {
                layOn(picture, layer.blend, static_cast<uint32_t>(layer.sections));
            }
        }

        if (skin) {
            // The layers of the armour that each part of the body shows, as in RenderPrepAU and those after it.
            const struct {
                COMPONENT_SECTIONS section;
                int32_t first;
                int32_t end;
            } ARMOUR[] = {
                { SECTION_ARM_UPPER, 0, 2 },
                { SECTION_ARM_LOWER, 0, NUM_SECTION_LAYERS },
                { SECTION_HAND, 0, 1 },
                { SECTION_TORSO_UPPER, 0, 5 },
                { SECTION_TORSO_LOWER, 0, NUM_SECTION_LAYERS },
                { SECTION_LEG_UPPER, noPants ? 1 : 0, noPants ? 2 : 3 },
                { SECTION_LEG_LOWER, noPants ? 1 : 0, noPants ? 4 : 6 },
                { SECTION_FOOT, 0, 1 },
            };

            for (const auto& part : ARMOUR) {
                for (int32_t layer = part.first; layer < part.end; layer++) {
                    if (this->m_section[part.section].HasCompMip(layer)) {
                        layOn(CharacterPicture::Of(this->m_section[part.section].m_layerTex[layer]), CharacterBlend::Alpha, 1u << part.section);
                    }
                }
            }
        }

        auto sheet = std::find_if(newer.sheets.begin(), newer.sheets.end(), [&texture](const NewerCharacter::Sheet& one) { return one.type == texture.type; });

        if (sheet == newer.sheets.end()) {
            newer.sheets.push_back({ texture.type, std::make_unique<CharacterSheet>([this] {
                                        this->SetDirtySections(0xFFFFFFFF);
                                        this->Prep();
                                    }),
                false });
            sheet = newer.sheets.end() - 1;
        }

        sheet->sheet->Ask(std::max(layout->width >> smaller, 8u), std::max(layout->height >> smaller, 8u), this->m_gxTexFormat, std::move(layers));
    }
}

bool CCharacterComponent::ShowNewerGeosets() {
    CM2Model* model = this->m_data.model2;

    // The items need the meshes the model has.
    if (!(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return false;
    }

    NewerCharacter& newer = *this->m_newer;

    if (!newer.chosen) {
        this->ChooseNewer();
    }

    const CharacterLook& look = newer.look;
    model->SetGeometryVisible(CHARACTER_GEOSET_ID::BASE_MODEL, 0xFFFF, 0);
    Show(model, CHARACTER_GEOSET_ID::BASE_MODEL);

    for (uint32_t group = 1; group < GROUPS; group++) {
        if (group == FACE_GROUP) {
            model->SetGeometryVisible(MeshOf(group, 0), MeshOf(group, CHARACTER_GEOSET_ID::LAST_VARIANT), 1);
        } else if (std::find(std::begin(ASKED_GROUPS), std::end(ASKED_GROUPS), group) == std::end(ASKED_GROUPS)) {
            Show(model, MeshOf(group, group == EAR_GROUP ? 2 : 1));
        }
    }

    for (const uint32_t mesh : look.governed) {
        // A bald head names the body: what a model always shows.
        if (mesh != CHARACTER_GEOSET_ID::BASE_MODEL) {
            model->SetGeometryVisible(mesh, mesh, 0);
        }
    }

    // A choice shows its mesh alone in its group. Two choices may each show one of the same group.
    for (const uint32_t mesh : look.geosets) {
        if (mesh / CHARACTER_GEOSET_ID::GROUP_SIZE != FACE_GROUP) {
            HideGroup(model, mesh / CHARACTER_GEOSET_ID::GROUP_SIZE);
        }
    }

    for (const uint32_t mesh : look.geosets) {
        Show(model, mesh);
    }

    ItemDisplayInfoRec item;

    if (this->m_itemDisplayID[ITEMSLOT_HEAD] && g_itemDisplayInfoDB.GetRecord(this->m_itemDisplayID[ITEMSLOT_HEAD], &item)) {
        const uint32_t helmetId = item.m_helmetGeosetVisID[this->m_data.preferences.m_sexID];
        const uint32_t raceId = this->m_data.preferences.m_raceID;

        for (uint32_t group = 0; helmetId && group < GROUPS; group++) {
            bool known;
            const bool hides = CharacterLooks::HelmetHides(helmetId, raceId, group, known);

            if (hides || (!known && StockHelmetHides(helmetId, raceId, group))) {
                HideGroup(model, group);
                Show(model, MeshOf(group, 1));
            }
        }
    }

    this->DressGeosets();

    if (this->m_itemDisplayID[ITEMSLOT_BOOTS] && !(this->m_flags & FLAGS::BARE_FEET)) {
        this->WearGeoset(MeshOf(FEET_GROUP, 2));
    }

    // A choice of the character may ask for another cut of its cape.
    if (!look.itemGeosets.empty() && this->m_itemDisplayID[ITEMSLOT_CAPE] && g_itemDisplayInfoDB.GetRecord(this->m_itemDisplayID[ITEMSLOT_CAPE], &item)) {
        const uint32_t worn = item.m_geosetGroup[ItemDisplayInfoRec::GEOSET_GROUP::PRIMARY] + 1;

        for (const CharacterItemGeosetRow* change : look.itemGeosets) {
            if (change->group == CAPE_GROUP && change->mesh == worn) {
                this->WearGeoset(MeshOf(CAPE_GROUP, change->replacement));
                break;
            }
        }
    }

    model->OptimizeVisibleGeometry();
    return true;
}

bool CCharacterComponent::GoOnNewer(bool wait) {
    NewerCharacter& newer = *this->m_newer;
    const bool hasCard = g_theGxDevicePtr && g_theGxDevicePtr->CapsHasContext(-1);

    if (wait) {
        this->m_data.model2->IsLoaded(1, 0);
    }

    if (!newer.chosen) {
        this->ChooseNewer();
    }

    if (!newer.asked) {
        // A sheet is made whole: the armour of all of it is needed.
        this->m_dirtySections = 0xFFFFFFFF;

        if (!newer.baked && !this->ItemsLoaded(wait) && !wait) {
            return false;
        }

        this->AskNewerSheets();
        this->DestroyRenderTextures();
        newer.asked = true;
    }

    bool shown = true;

    for (NewerCharacter::Sheet& one : newer.sheets) {
        shown &= one.sheet->Go(wait, hasCard);
    }

    if (!shown) {
        return false;
    }

    // With the textures, for the armour and its meshes to come together.
    if (this->m_flags & FLAGS::GEOSETS_DIRTY) {
        this->GeosRenderPrep();

        if (this->m_flags & FLAGS::GEOSETS_DIRTY) {
            return false;
        }
    }

    for (NewerCharacter::Sheet& one : newer.sheets) {
        if (!one.given) {
            this->m_data.model2->ReplaceTexture(one.type, one.sheet->Texture());
            one.given = true;
        }
    }

    this->m_flags &= ~FLAGS::TEXTURES_DIRTY;
    this->m_dirtySections = 0;
    return true;
}
