#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>
#include "engine/base/Handle.h"
#include "engine/base/Status.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/models/ExtraModel.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "engine/models/data/ModelData.h"
#include "engine/models/ModelBoneSets.h"
#include "engine/services/WorldFileNames.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/HelmetGeosetVisDataRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/db2/CharacterLooks.h"
#include "game/data/db2/CreatureLooks.h"
#include "game/data/db2/ItemLooks.h"
#include "game/entities/appearance/CharacterChoices.h"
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
/// The point of a newer body the buckle of a belt is laid at.
constexpr MODEL_ATTACHMENT_ID BUCKLE_LINK = static_cast<MODEL_ATTACHMENT_ID>(53);
/// Those of what is worn.
constexpr uint32_t GLOVE_GROUP = 4;
constexpr uint32_t BOOT_GROUP = 5;
constexpr uint32_t SLEEVE_GROUP = 8;
constexpr uint32_t KNEE_GROUP = 9;
constexpr uint32_t CHEST_GROUP = 10;
constexpr uint32_t THIGH_GROUP = 11;
constexpr uint32_t SKIRT_GROUP = 13;
constexpr uint32_t BELT_GROUP = 18;
constexpr uint32_t SKULL_GROUP = 21;
constexpr uint32_t TORSO_GROUP = 22;
constexpr uint32_t HAND_GROUP = 23;
constexpr uint32_t SHOULDER_GROUP = 26;
constexpr uint32_t HELMET_GROUP = 27;
constexpr uint32_t UPPER_ARM_GROUP = 28;

/// The level of the setting of the textures of characters at which a newer skin has its own size.
constexpr uint32_t WHOLE_LEVEL = 8;
/// How often what is worn may be found damaged before a look is shown as it is. Each time a file is given up, and a body has fewer.
constexpr uint32_t MOST_LOST = 64;
/// The layer of the breast that only the colours of a guild have.
constexpr int32_t GUILD_LAYER = 3;
/// The texture of the eyes, and how many times it is halved from the size of the skin.
constexpr uint32_t EYES = 19;
constexpr uint32_t EYES_LEVEL = 3;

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

/// The value of all channels of the texture that changes nothing of what it is combined with, as a texture after the first.
uint8_t NeutralOf(uint16_t effect) {
    constexpr uint8_t ADDED = 0, DOUBLED = 128, MULTIPLIED = 255;

    // 0 is Opaque_Mod2xNA_Alpha. Of the others most add what they have after the first.
    if (effect & ModelBatch::EFFECT_BY_NUMBER) {
        return effect == ModelBatch::EFFECT_BY_NUMBER ? DOUBLED : ADDED;
    }

    switch (effect & ModelBatch::EFFECT_COMBINER_MASK) {
        case M2COMBINER_ADD:
        case M2COMBINER_ADD_NA: return ADDED;
        case M2COMBINER_MOD2X:
        case M2COMBINER_MOD2X_NA: return DOUBLED;
        default: return MULTIPLIED;
    }
}

/// Says once for each file what a look has no texture for.
void TellLeftOut(const CM2Model& model, uint32_t kind) {
    static std::set<std::pair<std::string, uint32_t>> s_told;

    if (s_told.emplace(model.m_shared->m_fileName, kind).second) {
        ConsoleWriteA("Characters: no look gives %s a texture of kind %u (%u so far)", WARNING_COLOR, model.m_shared->m_fileName, kind, static_cast<uint32_t>(s_told.size()));
    }
}

/// The kinds of texture that a model needs for some of its sections and was given none for. The file has white in their
/// place, which is never what a look is.
struct Untextured {
    /// The places of the sections whose ground is among them.
    std::set<uint32_t> sections;
    /// The kinds the other sections need, each with the value of all channels of the texture to give in its place. One that
    /// is added in a part and multiplied in another is as where it is added: it is then black in the other, and nothing glows.
    std::map<uint32_t, uint8_t> kinds;
};

/**
 * Looks at the whole model, whatever its level of detail: the sections of a level are the same ones.
 *
 * @param model      a model whose file is read
 * @param isShown    whether a section is one to look at, by its place
 * @param isGiven    whether a kind of texture has one, by its number
 */
template <class IsShown, class IsGiven>
Untextured FindUntextured(const CM2Model& model, const IsShown& isShown, const IsGiven& isGiven) {
    Untextured found;
    const ModelSkin& skin = *model.m_shared->Whole().GetSkin();
    const ModelData& data = model.m_shared->Model();
    /// Whether each section has a first texture: of a batch that covers what is behind it, when it has one.
    std::map<uint32_t, bool> covering;
    std::map<uint32_t, bool> laidOver;

    /// The kind a batch needs and was not given, or 0.
    const auto missing = [&](const ModelBatch& batch, uint32_t stage) -> uint32_t {
        const uint32_t texture = skin.stages[batch.firstStage + stage].texture;
        return texture < data.textures.size() && data.textures[texture].kind && !isGiven(data.textures[texture].kind) ? data.textures[texture].kind : 0;
    };

    for (const ModelBatch& batch : skin.batches) {
        if (isShown(batch.section)) {
            const bool covers = batch.material < data.materials.size() && data.materials[batch.material].blend <= M2BLEND_ALPHA_KEY;
            (covers ? covering : laidOver)[batch.section] |= !batch.stageCount || !missing(batch, 0);
        }
    }

    // Nothing is laid over a ground that is not there.
    covering.merge(laidOver);

    for (const auto& [section, hasGround] : covering) {
        if (!hasGround) {
            found.sections.insert(section);
        }
    }

    for (const ModelBatch& batch : skin.batches) {
        for (uint32_t stage = 0; isShown(batch.section) && stage < batch.stageCount; stage++) {
            const uint32_t kind = missing(batch, stage);

            if (!kind) {
                continue;
            }

            TellLeftOut(model, kind);

            if (!found.sections.contains(batch.section)) {
                const uint8_t neutral = stage ? NeutralOf(batch.effect) : 0;
                const auto [known, isNew] = found.kinds.try_emplace(kind, neutral);
                known->second = std::min(known->second, neutral);
            }
        }
    }

    return found;
}

/// Whether a body was given a texture of a kind: of its own, and not what its file has there, or for the models on it.
bool IsGivenTo(const CM2Model& body, uint32_t kind) {
    const std::span<const ModelTexture> textures = body.m_shared->Model().textures;

    for (size_t i = 0; i < textures.size(); i++) {
        if (textures[i].kind == kind) {
            return body.m_textures[i] && body.m_textures[i] != body.m_shared->m_textures[i];
        }
    }

    return std::ranges::any_of(body.m_otherTextures, [kind](const CM2Model::GivenTexture& given) { return given.kind == kind; });
}

void HideSections(CM2Model* model, const std::set<uint32_t>& sections) {
    for (const uint32_t section : sections) {
        model->SetGeosetVisibilityRange(section, section, 0);
    }
}

bool IsSameLook(const ItemLook* one, const ItemLook* other) {
    return one == other || (one && other && *one == *other);
}

/// The group of meshes a model of an item shows: `mesh` alone, when it has it.
void ShowVariant(CM2Model* model, uint32_t group, int32_t mesh) {
    const uint32_t shown = MeshOf(group, static_cast<uint32_t>(mesh));

    if (mesh > 0 && mesh <= CHARACTER_GEOSET_ID::LAST_VARIANT && std::ranges::any_of(model->m_shared->GetSkin()->sections, [shown](const ModelSection& section) { return section.id == shown; })) {
        HideGroup(model, group);
        Show(model, shown);
    }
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

void PublishParts(NewerCharacter& newer, CharacterParts parts) {
    if (!newer.partsVersion || parts != newer.parts) {
        static uint32_t s_version = 0;
        newer.partsVersion = ++s_version;
        newer.parts = std::move(parts);
    }
}

/// The groups of meshes a piece of each slot shows, in the order of the numbers of its look.
std::span<const uint32_t> PieceGroups(ITEM_SLOT slot) {
    static constexpr uint32_t HEAD[] = { HELMET_GROUP, SKULL_GROUP }, SHOULDERS[] = { SHOULDER_GROUP }, CHEST[] = { SLEEVE_GROUP, CHEST_GROUP, SKIRT_GROUP, TORSO_GROUP, UPPER_ARM_GROUP };
    static constexpr uint32_t WAIST[] = { BELT_GROUP }, LEGS[] = { THIGH_GROUP, KNEE_GROUP, SKIRT_GROUP }, FEET[] = { BOOT_GROUP, FEET_GROUP }, WRISTS[] = { HAND_GROUP }, HANDS[] = { GLOVE_GROUP, HAND_GROUP }, BACK[] = { CAPE_GROUP };

    switch (slot) {
        case ITEMSLOT_HEAD:
            return HEAD;
        case ITEMSLOT_SHOULDER:
            return SHOULDERS;
        case ITEMSLOT_CHEST:
            return CHEST;
        case ITEMSLOT_BELT:
            return WAIST;
        case ITEMSLOT_PANTS:
            return LEGS;
        case ITEMSLOT_BOOTS:
            return FEET;
        case ITEMSLOT_BRACERS:
            return WRISTS;
        case ITEMSLOT_GLOVES:
            return HANDS;
        case ITEMSLOT_CAPE:
            return BACK;
        default:
            return {};
    }
}

/// Whether a model of a look moves with the bones of the body, for the slot it is worn in.
bool IsPiece(ITEM_SLOT slot, const ItemModel& model) {
    // The clothes of some creatures are made around the body, and their row does not say so.
    const bool isAround = slot >= ITEMSLOT_CHEST && slot <= ITEMSLOT_GLOVES && model.standsOnGround && model.isOfRace;
    return !PieceGroups(slot).empty() && (model.isPiece || isAround);
}

} // namespace

NewerCharacter::~NewerCharacter() {
    Forget(this->pictures);
    Forget(this->nextCape);
    Forget(this->worn);
    Forget(this->nextWorn);
    Forget(this->pieces);
    Forget(this->nextPieces);
    Forget(this->choicePieces);
    this->ForgetNextBody();

    if (this->baked) {
        TextureClose(this->baked);
    }
}

void NewerCharacter::Forget(std::vector<Picture>& pictures) {
    for (const Picture& picture : pictures) {
        TextureClose(picture.texture);
    }

    pictures.clear();
}

void NewerCharacter::Forget(std::vector<Worn>& worn) {
    for (Worn& one : worn) {
        Forget(one.pictures);
        one.model->Release();
    }

    worn.clear();
}

void NewerCharacter::Forget(std::vector<Piece>& pieces) {
    for (Piece& one : pieces) {
        Forget(one.pictures);
        one.file->Release();
    }

    pieces.clear();
}

void NewerCharacter::ForgetNextBody() {
    if (this->nextBody) {
        this->nextBody->Release();
        this->nextBody = nullptr;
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

    if (CreatureLooks::IsNewer(extra) || CharacterLooks::HasOwnChoices(extra)) {
        this->creature = &extra;
    }

    if (CreatureLooks::IsNewer(extra)) {
        if (CharacterLooks::BakedSkin(extra, this->npcSkinTexture, sizeof(this->npcSkinTexture))) {
            this->flags |= DATA_FLAGS::NPC_SKIN;
        }

        // Without a file of its own the skin is put together from the choices, as that of a player.
        return true;
    }

    if (!extra.bakeName || !*extra.bakeName) {
        return CharacterLooks::OfBody(this->body) != nullptr;
    }

    this->flags |= DATA_FLAGS::NPC_SKIN;
    SStrPrintf(this->npcSkinTexture, sizeof(this->npcSkinTexture), "%s%s", "Textures\\BakedNpcTextures\\", extra.bakeName);
    return true;
}

bool CCharacterComponent::InitNewer() {
    CM2Model* model = this->m_data.model2;
    const CharacterModelRow* character = CharacterLooks::OfBody(this->m_data.body);

    if (!character) {
        return false;
    }

    this->m_newer = std::make_unique<NewerCharacter>();
    this->m_newer->model = character;
    // Known before it was made: there was no other one to take.
    this->m_newer->damaged = CreatureLooks::IsNotDrawn(*this->m_data.body);
    this->m_flags = (this->m_flags & ~(FLAGS::DISPLAY_RESET_MASK | FLAGS::BARE_FEET)) | FLAGS::TEXTURES_AND_GEOSETS_DIRTY;
    this->m_flags |= character->flags & CharacterModelRow::FLAGS::BARE_FEET ? FLAGS::BARE_FEET : 0;
    this->m_dirtySections = 0xFFFFFFFF;
    this->InvalidateComponentRequest();
    this->m_gxTexFormat = this->m_data.flags & ComponentData::DATA_FLAGS::HIGH_RESOLUTION ? CCharacterComponent::s_gxFormatHigh : CCharacterComponent::s_gxFormat;

    if (this->m_baseTexture) {
        GxTexSetCannotUpdate(TextureGetGxTex(this->m_baseTexture, 1, nullptr));
        TextureClose(this->m_baseTexture);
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
    return version ? &this->m_newer->parts : nullptr;
}

void CCharacterComponent::Follow(const CharacterSubject& subject) {
    this->m_data.subject = subject;
    CharacterChoices::Come(*this);

    // Its list may have changed while it followed nobody.
    if (this->m_newer && this->m_newer->chosen && subject.kind != CharacterSubject::Kind::Nobody && this->m_newer->chosenRevision != CharacterChoices::RevisionOf(subject.guid)) {
        this->FollowChoices();
    }
}

void CCharacterComponent::FollowChoices() {
    if (!this->m_newer || this->m_data.creature) {
        return;
    }

    NewerCharacter& newer = *this->m_newer;
    CM2Model* model = this->m_data.model2;
    const CreatureModelRow* body = this->m_data.subject.remake ? CharacterLooks::BodyOf(*newer.model, CharacterChoices::ValuesOf(this->m_data.preferences), CharacterChoices::Of(this->m_data.subject.guid)) : nullptr;
    newer.ForgetNextBody();

    if (body && body != this->m_data.body) {
        // The choices are taken with the new body. It is read before the present one goes, and is not to be seen until then.
        newer.nextBody = model->m_scene->CreateModel(body->modelName, 0);

        if (newer.nextBody) {
            newer.nextBodyRow = body;
            newer.nextBody->m_runtimeFlags &= ~(M2_FLAGS::M2_DRAW_ENABLED | M2_FLAGS::M2_PARTICLES_ENABLED);
            return;
        }
    }

    this->ChangeNewer();
    this->Prep();
}

bool CCharacterComponent::IsNextBodyRead() const {
    return this->m_newer && this->m_newer->nextBody && this->m_newer->nextBody->IsLoaded(0, 0);
}

bool CCharacterComponent::FindsBodyDamaged() {
    if (!this->m_newer || this->m_newer->damaged || this->m_data.model2->m_shared->GetLoadState() != ModelLoadState::Refused) {
        return false;
    }

    CreatureLooks::Watch(*this->m_data.body, *this->m_data.model2);
    this->m_newer->damaged = true;
    return true;
}

void CCharacterComponent::LeaveDamagedBody() {
    if (this->m_newer && this->m_newer->nextBody && this->m_newer->nextBody->m_shared->GetLoadState() == ModelLoadState::Refused) {
        CreatureLooks::Watch(*this->m_newer->nextBodyRow, *this->m_newer->nextBody);
        this->FollowChoices();
    }
}

const CharacterModelRow* CCharacterComponent::GetNewerModel() const {
    return this->m_newer ? this->m_newer->model : nullptr;
}

uint32_t CCharacterComponent::GetShownRevision() const {
    return this->m_newer ? this->m_newer->shownRevision : 0;
}

void CCharacterComponent::ChangeNewer() {
    this->m_newer->chosen = false;
    this->m_flags |= FLAGS::GEOSETS_DIRTY;
    this->SetDirtySections(0xFFFFFFFF);
}

void CCharacterComponent::ChooseNewer() {
    NewerCharacter& newer = *this->m_newer;
    // Looking for files may ask an extension, and it may give another list: that one is chosen the next time.
    newer.chosen = true;

    if (this->m_data.creature) {
        newer.look = CharacterLooks::ChooseCreature(*newer.model, *this->m_data.creature);
    } else {
        const bool follows = this->m_data.subject.kind != CharacterSubject::Kind::Nobody;
        newer.chosenRevision = follows ? CharacterChoices::RevisionOf(this->m_data.subject.guid) : 0;
        newer.look = CharacterLooks::Choose(*newer.model, CharacterChoices::ValuesOf(this->m_data.preferences), follows ? CharacterChoices::Of(this->m_data.subject.guid) : std::span<const GivenChoice>());
    }

    // Who reads the parts may start with them before the first look is whole. After that they change with what is shown.
    if (!newer.partsVersion) {
        PublishParts(newer, newer.look.parts);
    }

    NewerCharacter::Forget(newer.pictures);

    for (const CharacterTexture& texture : newer.look.textures) {
        if (HTEXTURE picture = IsOnePicture(texture) ? OpenTexture(texture.layers[0].file.c_str()) : nullptr) {
            newer.pictures.push_back({ texture.type, picture, {} });
        }
    }

    newer.boneSets.clear();

    for (const uint32_t file : newer.look.parts.boneSets) {
        newer.boneSets.push_back(ModelBoneSetFile::Of(file));
    }

    std::vector<NewerCharacter::Piece> before = std::exchange(newer.choicePieces, {});

    for (const CharacterExtraModel& part : newer.look.parts.models) {
        NewerCharacter::Piece piece;
        char path[260];
        WorldFileNames::Find(part.file, "m2", path, sizeof(path));
        piece.file = SFile::FileExists(path) ? this->m_data.model2->m_scene->CreateModel(path, CM2Model::INSTANCE_INITIALIZE_ON_DEMAND) : nullptr;

        if (!piece.file) {
            continue;
        }

        piece.part = part;
        piece.file->m_runtimeFlags &= ~(M2_FLAGS::M2_DRAW_ENABLED | M2_FLAGS::M2_PARTICLES_ENABLED);

        for (const CharacterExtraTexture& texture : part.textures) {
            if (HTEXTURE picture = OpenTexture(texture.file.c_str())) {
                piece.pictures.push_back({ texture.type, picture, {} });
            }
        }

        newer.choicePieces.push_back(std::move(piece));
    }

    // After the next ones: a file of both stays read.
    NewerCharacter::Forget(before);
}

bool CCharacterComponent::FilesLoaded(bool wait) {
    bool loaded = true;

    const auto read = [&](const std::vector<NewerCharacter::Picture>& pictures) {
        for (const NewerCharacter::Picture& picture : pictures) {
            if (wait) {
                TextureGetGxTex(picture.texture, 1, nullptr);
            }

            const bool isRead = TextureIsLoaded(picture.texture) != 0;
            loaded &= isRead;

            // A choice has no other look to show.
            if (isRead && !picture.path.empty() && TextureIsUnreadable(picture.texture)) {
                ItemLooks::GiveUp(picture.path);
                this->m_newer->wornLost = true;
            }
        }
    };

    read(this->m_newer->pictures);
    read(this->m_newer->nextCape);

    const auto readModel = [&](CM2Model& model, const std::string& path) {
        const bool isRead = model.IsLoaded(wait, 0) != 0;

        if (model.m_shared->GetLoadState() == ModelLoadState::Refused) {
            ItemLooks::GiveUp(path);
            this->m_newer->wornLost = true;
        } else {
            loaded &= isRead;
        }
    };

    for (const NewerCharacter::Worn& one : this->m_newer->nextWorn) {
        read(one.pictures);
        readModel(*one.model, one.source.path);
    }

    for (const NewerCharacter::Piece& one : this->m_newer->nextPieces) {
        read(one.pictures);
        readModel(*one.file, one.path);
    }

    // The character is shown without one that cannot be read.
    for (const NewerCharacter::Piece& one : this->m_newer->choicePieces) {
        read(one.pictures);
        loaded &= one.file->IsLoaded(wait, 0) != 0 || one.file->m_shared->GetLoadState() == ModelLoadState::Refused;
    }

    for (const std::shared_ptr<ModelBoneSetFile>& file : this->m_newer->boneSets) {
        if (wait) {
            file->Wait();
        }

        loaded &= file->IsRead();
    }

    return loaded || wait;
}

void CCharacterComponent::AskNewerSheets() {
    NewerCharacter& newer = *this->m_newer;
    const CharacterLayout* layout = newer.look.layout;

    for (NewerCharacter::Sheet& one : newer.sheets) {
        one.asked = false;
    }

    if (!layout) {
        return;
    }

    const uint32_t setting = CCharacterComponent::s_mipLevels < WHOLE_LEVEL ? WHOLE_LEVEL - CCharacterComponent::s_mipLevels : 0;
    const bool noPants = this->m_flags & FLAGS::HIDE_PANTS_AND_BELT;

    for (const CharacterTexture& texture : newer.look.textures) {
        const bool skin = texture.type == M2TEX_SKIN;

        if (IsOnePicture(texture) || (skin && newer.baked)) {
            continue;
        }

        const uint32_t smaller = texture.type == EYES ? EYES_LEVEL : setting;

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
                                    }) });
            sheet = newer.sheets.end() - 1;
        }

        sheet->asked = true;
        sheet->sheet->Ask(std::max(layout->width >> smaller, 8u), std::max(layout->height >> smaller, 8u), skin ? this->m_gxTexFormat : GxTex_Argb8888, std::move(layers));
    }
}

bool CCharacterComponent::HelmetHidesGroup(uint32_t group) const {
    // The server's number of a sex may be any.
    const uint32_t sex = this->m_data.preferences.m_sexID ? 1 : 0;
    uint32_t helmetId = 0;
    ItemDisplayInfoRec item;

    if (const ItemLook* helmet = this->NewerLook(ITEMSLOT_HEAD)) {
        helmetId = helmet->row->helmetHides[sex];
    } else if (this->m_itemDisplayID[ITEMSLOT_HEAD] && g_itemDisplayInfoDB.GetRecord(this->m_itemDisplayID[ITEMSLOT_HEAD], &item)) {
        helmetId = item.m_helmetGeosetVisID[sex];
    }

    if (!helmetId) {
        return false;
    }

    const uint32_t raceId = this->m_data.preferences.m_raceID;
    bool known;
    const bool hides = CharacterLooks::HelmetHides(helmetId, raceId, group, known);
    return hides || (!known && StockHelmetHides(helmetId, raceId, group));
}

void CCharacterComponent::ShowNewerGeosets() {
    CM2Model* model = this->m_data.model2;
    const CharacterLook& look = this->m_newer->look;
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

    for (uint32_t group = 0; group < GROUPS; group++) {
        if (this->HelmetHidesGroup(group)) {
            HideGroup(model, group);
            Show(model, MeshOf(group, 1));
        }
    }

    this->DressGeosets();

    if (this->m_itemDisplayID[ITEMSLOT_BOOTS] && !(this->m_flags & FLAGS::BARE_FEET)) {
        this->WearGeoset(MeshOf(FEET_GROUP, 2));
    }

    this->DressNewerGeosets();

    // A choice of the character may ask for another cut of its cape.
    if (!look.itemGeosets.empty() && this->m_itemDisplayID[ITEMSLOT_CAPE]) {
        const uint32_t worn = static_cast<uint32_t>(this->WornGroup(ITEMSLOT_CAPE, ItemDisplayInfoRec::GEOSET_GROUP::PRIMARY) + 1);

        for (const CharacterItemGeosetRow* change : look.itemGeosets) {
            if (change->group == CAPE_GROUP && change->mesh == worn) {
                this->WearGeoset(MeshOf(CAPE_GROUP, change->replacement));
                break;
            }
        }
    }

    model->OptimizeVisibleGeometry();
}

const ItemLook* CCharacterComponent::NewerLook(ITEM_SLOT slot) const {
    return this->m_newer && slot != ITEMSLOT_11 && this->m_itemDisplayID[slot] ? this->m_newer->wornLooks[slot].get() : nullptr;
}

std::shared_ptr<const ItemLook> CCharacterComponent::LookOf(uint32_t displayId) const {
    const CharacterPreferences& who = this->m_data.preferences;
    return ItemLooks::Share(displayId, who.m_raceID, who.m_sexID, who.m_classId);
}

void CCharacterComponent::FreeLayersOf(uint32_t displayId) {
    for (int32_t section = 0; section < NUM_COMPONENT_SECTIONS; section++) {
        for (int32_t layer = 0; layer < NUM_SECTION_LAYERS; layer++) {
            if (displayId && this->m_section[section].m_layerItemDisplayId[layer] == displayId) {
                this->FreeSectionTexture(static_cast<COMPONENT_SECTIONS>(section), layer);
            }
        }
    }
}

void CCharacterComponent::ChangeWorn() {
    this->m_newer->wornChosen = false;
    this->m_flags |= FLAGS::GEOSETS_DIRTY;
    this->SetDirtySections(0xFFFFFFFF);
}

bool CCharacterComponent::WearNewer(ITEM_SLOT slot, uint32_t displayId, int32_t itemVisual) {
    if (!this->m_newer || slot == ITEMSLOT_11) {
        return false;
    }

    NewerCharacter& newer = *this->m_newer;
    std::shared_ptr<const ItemLook> look = this->LookOf(displayId);
    ItemDisplayInfoRec stock;

    if (!look && !g_itemDisplayInfoDB.GetRecord(static_cast<int32_t>(displayId), &stock)) {
        // Neither file knows it: what the slot has stays.
        return false;
    }

    if (this->m_itemDisplayID[slot] != displayId) {
        newer.wornLooks[slot] = std::move(look);
    } else if (!IsSameLook(look.get(), newer.wornLooks[slot].get())) {
        // The same item has lost its look since it was put on.
        this->FreeLayersOf(displayId);
        newer.wornLooks[slot] = std::move(look);
    }

    newer.visuals[slot] = itemVisual;
    this->ChangeWorn();

    if (!newer.wornLooks[slot]) {
        // A 3.3.5 item is put on right after this, and must not find the model of a newer one in its place.
        for (NewerCharacter::Worn& one : newer.worn) {
            if (one.slot == slot && one.model->m_attachParent) {
                one.model->DetachFromParent();
            }
        }

        newer.hasStock[slot] = true;
        return false;
    }

    this->m_itemDisplayID[slot] = displayId;
    WornItem item;

    if (slot != ITEMSLOT_HEAD && slot != ITEMSLOT_SHOULDER && slot != ITEMSLOT_CAPE && this->FindWorn(displayId, item)) {
        this->PaintItem(slot, item);
    }

    return true;
}

void CCharacterComponent::FindLostTexture(uint32_t displayId, COMPONENT_SECTIONS section, HTEXTURECACHE texture) {
    WornItem item;

    // What the 3.3.5 files lack is not painted. Of a newer look, nothing is worn without the rest.
    if (this->m_newer && this->FindWorn(displayId, item) && item.look && !SStrCmpI(TextureCacheGetFileName(texture), item.textures[section], STORM_MAX_STR)) {
        ItemLooks::GiveUp(item.look->sections[section]);
        this->m_newer->wornLost = true;
    }
}

bool CCharacterComponent::WearAgain() {
    NewerCharacter& newer = *this->m_newer;
    newer.wornLost = false;
    newer.looksRevision = ItemLooks::Revision();
    std::vector<ITEM_SLOT> changed;

    for (int32_t i = 0; i < ITEMSLOT_11; i++) {
        const ITEM_SLOT slot = static_cast<ITEM_SLOT>(i);

        if (this->m_itemDisplayID[slot] && !IsSameLook(this->LookOf(this->m_itemDisplayID[slot]).get(), newer.wornLooks[slot].get())) {
            changed.push_back(slot);
        }
    }

    // All of them first: the next look may paint other parts, and in another order.
    for (const ITEM_SLOT slot : changed) {
        this->FreeLayersOf(this->m_itemDisplayID[slot]);
    }

    for (const ITEM_SLOT slot : changed) {
        const uint32_t displayId = this->m_itemDisplayID[slot];
        const int32_t visual = newer.visuals[slot];

        if (slot == ITEMSLOT_TABARD && this->m_section[SECTION_TORSO_UPPER].m_layerTex[GUILD_LAYER]) {
            // The colours of a guild are painted in its place, and the item does not know them.
            newer.wornLooks[slot] = this->LookOf(displayId);
            this->ChangeWorn();
            continue;
        }

        this->RemoveItem(slot);
        this->AddItem(slot, static_cast<int32_t>(displayId), visual);
    }

    return !changed.empty();
}

void CCharacterComponent::ChooseWorn() {
    NewerCharacter& newer = *this->m_newer;
    const auto lose = [&newer](const std::string& path) {
        ItemLooks::GiveUp(path);
        newer.wornLost = true;
    };
    const auto open = [&lose](const std::vector<CharacterExtraTexture>& textures, std::vector<NewerCharacter::Picture>& pictures) {
        for (const CharacterExtraTexture& texture : textures) {
            if (HTEXTURE picture = OpenTexture(texture.file.c_str())) {
                pictures.push_back({ texture.type, picture, texture.file });
            } else {
                lose(texture.file);
            }
        }
    };
    const auto add = [&](ITEM_SLOT slot, uint32_t link, const ItemModel& source) {
        NewerCharacter::Worn next;
        next.slot = slot;
        next.link = link;
        next.source = source;
        const auto present = std::ranges::find_if(newer.worn, [&](const NewerCharacter::Worn& one) { return one.slot == slot && one.link == link && one.source.path == source.path && one.source.textures == source.textures && one.model->m_attachParent == this->m_data.model2; });

        if (present != newer.worn.end()) {
            // The one it has goes on, with its particles.
            next.model = present->model;
            next.model->m_refCount++;
        } else {
            next.model = this->m_data.model2->m_scene->CreateModel(source.path.c_str(), 0);

            if (!next.model) {
                lose(source.path);
                return;
            }

            // Not to be seen before the body has it.
            next.model->m_runtimeFlags &= ~(M2_FLAGS::M2_DRAW_ENABLED | M2_FLAGS::M2_PARTICLES_ENABLED);
            open(source.textures, next.pictures);

            for (const NewerCharacter::Picture& picture : next.pictures) {
                next.model->ReplaceTexture(picture.type, picture.texture);
            }
        }

        newer.nextWorn.push_back(std::move(next));
    };

    // The skirt of what the chest wears hides what is under it, and some of it takes the place of trousers and of a belt.
    const bool noPants = this->m_flags & FLAGS::HIDE_PANTS_AND_BELT;
    const bool hasRobe = this->WornGroup(ITEMSLOT_CHEST, ItemDisplayInfoRec::GEOSET_GROUP::ROBE) != 0;
    const bool hasSkirt = hasRobe || (!noPants && this->WornGroup(ITEMSLOT_PANTS, ItemDisplayInfoRec::GEOSET_GROUP::ROBE));
    const auto isHidden = [&](ITEM_SLOT slot, uint32_t group) { return (slot == ITEMSLOT_BOOTS && group == BOOT_GROUP && hasSkirt) || (slot == ITEMSLOT_PANTS && (hasRobe || noPants)) || (slot == ITEMSLOT_BELT && noPants); };
    const auto addPiece = [&](ITEM_SLOT slot, const ItemLook& look, const ItemModel& source) {
        CharacterExtraModel part = { source.file, {}, source.textures };
        const std::span<const uint32_t> groups = PieceGroups(slot);

        for (size_t i = 0; i < groups.size(); i++) {
            const int32_t mesh = look.row->attachmentGroups[i] + 1;

            if (mesh > 0 && mesh <= CHARACTER_GEOSET_ID::LAST_VARIANT && !isHidden(slot, groups[i])) {
                part.geosets.push_back(MeshOf(groups[i], static_cast<uint32_t>(mesh)));
            }
        }

        // The pieces of a set are meshes of one file.
        const auto same = std::ranges::find_if(newer.nextPieces, [&part](const NewerCharacter::Piece& one) { return one.part.file == part.file && one.part.textures == part.textures; });

        if (same != newer.nextPieces.end()) {
            same->part.geosets.insert(same->part.geosets.end(), part.geosets.begin(), part.geosets.end());
            return;
        }

        NewerCharacter::Piece piece;
        piece.path = source.path;
        piece.file = part.geosets.empty() ? nullptr : this->m_data.model2->m_scene->CreateModel(source.path.c_str(), CM2Model::INSTANCE_INITIALIZE_ON_DEMAND);

        if (piece.file) {
            piece.file->m_runtimeFlags &= ~(M2_FLAGS::M2_DRAW_ENABLED | M2_FLAGS::M2_PARTICLES_ENABLED);
            open(source.textures, piece.pictures);
            piece.part = std::move(part);
            newer.nextPieces.push_back(std::move(piece));
        }
    };

    NewerCharacter::Forget(newer.nextWorn);
    NewerCharacter::Forget(newer.nextPieces);
    NewerCharacter::Forget(newer.nextCape);

    for (int32_t i = 0; i < NUM_ITEM_SLOT; i++) {
        const ITEM_SLOT slot = static_cast<ITEM_SLOT>(i);

        if (const ItemLook* look = this->NewerLook(slot)) {
            for (const ItemModel& model : look->models) {
                if (IsPiece(slot, model)) {
                    addPiece(slot, *look, model);
                }
            }
        }
    }

    if (const ItemLook* belt = noPants ? nullptr : this->NewerLook(ITEMSLOT_BELT)) {
        for (const ItemModel& model : belt->models) {
            if (!IsPiece(ITEMSLOT_BELT, model)) {
                add(ITEMSLOT_BELT, BUCKLE_LINK, model);
                break;
            }
        }
    }

    if (const ItemLook* helmet = this->NewerLook(ITEMSLOT_HEAD)) {
        for (const ItemModel& model : helmet->models) {
            if (!model.isPiece) {
                add(ITEMSLOT_HEAD, ATTACH_HELM, model);
                break;
            }
        }
    }

    if (const ItemLook* shoulders = this->NewerLook(ITEMSLOT_SHOULDER)) {
        for (const ItemModel& model : shoulders->models) {
            if (!model.isPiece) {
                add(ITEMSLOT_SHOULDER, model.place ? MODEL_ATTACHMENT_ID::ATTACH_SHOULDERR : MODEL_ATTACHMENT_ID::ATTACH_SHOULDERL, model);
            }
        }
    }

    if (const ItemLook* cape = this->NewerLook(ITEMSLOT_CAPE)) {
        open(cape->textures, newer.nextCape);
    }

    newer.wornChosen = true;
}

namespace {

/// The variant of a shoulder that a look shows, of a file that has several: the one its row names, else the one that has
/// a kind of texture of its own the look gives.
int32_t ShoulderVariant(const CM2Model& model, const ItemLook& look, const ItemModel& source) {
    if (look.row->attachmentGroups[0]) {
        return look.row->attachmentGroups[0] + 1;
    }

    const ModelSkin& skin = *model.m_shared->Whole().GetSkin();
    const std::span<const ModelTexture> textures = model.m_shared->Model().textures;
    // The kinds of texture of each variant of the group.
    std::map<uint32_t, std::set<uint32_t>> kinds;

    for (const ModelBatch& batch : skin.batches) {
        const uint32_t mesh = skin.sections[batch.section].id;

        if (mesh / CHARACTER_GEOSET_ID::GROUP_SIZE != SHOULDER_GROUP) {
            continue;
        }

        std::set<uint32_t>& own = kinds[mesh % CHARACTER_GEOSET_ID::GROUP_SIZE];

        for (uint32_t stage = 0; stage < batch.stageCount; stage++) {
            const uint32_t texture = skin.stages[batch.firstStage + stage].texture;

            if (texture < textures.size() && textures[texture].kind) {
                own.insert(textures[texture].kind);
            }
        }
    }

    for (auto variant = kinds.rbegin(); kinds.size() > 1 && variant != kinds.rend(); ++variant) {
        std::set<uint32_t> own = variant->second;

        for (const auto& [mesh, others] : kinds) {
            if (mesh != variant->first) {
                std::erase_if(own, [&others](uint32_t kind) { return others.contains(kind); });
            }
        }

        if (!own.empty() && std::ranges::all_of(own, [&source](uint32_t kind) { return std::ranges::any_of(source.textures, [kind](const CharacterExtraTexture& texture) { return texture.type == kind; }); })) {
            return static_cast<int32_t>(variant->first);
        }
    }

    return 1;
}

} // namespace

void CCharacterComponent::DressNewer() {
    NewerCharacter& newer = *this->m_newer;
    CM2Model* body = this->m_data.model2;

    // What it no longer has goes first: the next one may be laid at the same point.
    for (const NewerCharacter::Worn& one : newer.worn) {
        if (one.model->m_attachParent == body && std::ranges::none_of(newer.nextWorn, [&one](const NewerCharacter::Worn& next) { return next.model == one.model; })) {
            one.model->DetachFromParent();
        }
    }

    // So does a 3.3.5 one, when a newer look or nothing takes its place. Nothing else is touched: a spell may have a model there.
    for (const auto& [slot, link] : { std::pair(ITEMSLOT_HEAD, ATTACH_HELM), std::pair(ITEMSLOT_SHOULDER, MODEL_ATTACHMENT_ID::ATTACH_SHOULDERL), std::pair(ITEMSLOT_SHOULDER, MODEL_ATTACHMENT_ID::ATTACH_SHOULDERR), std::pair(ITEMSLOT_BELT, BUCKLE_LINK) }) {
        if (newer.hasStock[slot] && (!this->m_itemDisplayID[slot] || this->NewerLook(slot))) {
            body->DetachAllChildrenById(link);
        }
    }

    for (int32_t slot = 0; slot < ITEMSLOT_11; slot++) {
        newer.hasStock[slot] &= this->m_itemDisplayID[slot] && !newer.wornLooks[slot];
    }

    for (const NewerCharacter::Worn& next : newer.nextWorn) {
        const ItemLook* look = this->NewerLook(next.slot);

        if (next.model->m_shared->GetLoadState() == ModelLoadState::Refused) {
            continue;
        }

        if (next.model->m_attachParent != body) {
            next.model->AttachToParent(body, next.link, nullptr, 0);

            if (newer.visuals[next.slot] > 0) {
                CCharacterComponent::ComponentUtilAddItemVisual(next.model, newer.visuals[next.slot]);
            }
        }

        if (!look) {
            continue;
        }

        const int32_t* groups = look->row->attachmentGroups;

        if (next.slot == ITEMSLOT_HEAD) {
            ShowVariant(next.model, HELMET_GROUP, groups[0] + 1);
            ShowVariant(next.model, SKULL_GROUP, groups[1] + 1);
        } else if (next.slot == ITEMSLOT_SHOULDER) {
            ShowVariant(next.model, SHOULDER_GROUP, ShoulderVariant(*next.model, *look, next.source));
        } else if (next.slot == ITEMSLOT_BELT) {
            ShowVariant(next.model, BELT_GROUP, (look->row->geosetOverride ? look->row->geosetOverride : groups[0]) + 1);
        }

        const Untextured untextured = FindUntextured(*next.model, [&next](uint32_t section) { return next.model->m_skinSections[section] != 0; }, [&next](uint32_t kind) { return std::ranges::any_of(next.source.textures, [kind](const CharacterExtraTexture& texture) { return texture.type == kind; }); });

        HideSections(next.model, untextured.sections);

        for (const auto& [kind, value] : untextured.kinds) {
            if (HTEXTURE neutral = TextureCreateSolid(CImVector(value, value, value, value))) {
                next.model->ReplaceTexture(kind, neutral);
                TextureClose(neutral);
            }
        }

        next.model->OptimizeVisibleGeometry();
    }

    std::swap(newer.worn, newer.nextWorn);
    NewerCharacter::Forget(newer.nextWorn);
    newer.wornChosen = false;

    for (const NewerCharacter::Picture& picture : newer.nextCape) {
        body->ReplaceTexture(picture.type, picture.texture);
    }

    NewerCharacter::Forget(newer.nextCape);
}

void CCharacterComponent::JoinParts() {
    NewerCharacter& newer = *this->m_newer;
    CharacterParts parts = newer.look.parts;

    // The horns and the blindfold of a choice are under the helmet as the meshes of the body are.
    for (CharacterExtraModel& model : parts.models) {
        std::erase_if(model.geosets, [this](uint32_t mesh) { return this->HelmetHidesGroup(mesh / CHARACTER_GEOSET_ID::GROUP_SIZE); });
    }

    std::erase_if(parts.models, [](const CharacterExtraModel& model) { return model.geosets.empty(); });

    for (const NewerCharacter::Piece& piece : newer.nextPieces) {
        if (piece.file->m_shared->GetLoadState() == ModelLoadState::Refused) {
            continue;
        }

        CharacterExtraModel part = piece.part;
        const std::span<const ModelSection> sections = piece.file->m_shared->GetSkin()->sections;
        std::ranges::sort(part.geosets);
        part.geosets.erase(std::ranges::unique(part.geosets).begin(), part.geosets.end());
        std::erase_if(part.geosets, [sections](uint32_t mesh) { return std::ranges::none_of(sections, [mesh](const ModelSection& section) { return section.id == mesh; }); });

        if (!part.geosets.empty()) {
            parts.models.push_back(std::move(part));
        }
    }

    PublishParts(newer, std::move(parts));
    std::vector<ExtraModel> models;

    for (const CharacterExtraModel& one : newer.parts.models) {
        ExtraModel& model = models.emplace_back(ExtraModel{ one.file, one.geosets, {} });

        for (const CharacterExtraTexture& texture : one.textures) {
            model.textures.push_back({ texture.type, texture.file });
        }

        // What it wears, or what comes with a choice: horns, a blindfold.
        const NewerCharacter::Piece* piece = nullptr;

        for (const std::vector<NewerCharacter::Piece>* pieces : { &newer.nextPieces, &newer.choicePieces }) {
            const auto same = std::ranges::find_if(*pieces, [&one](const NewerCharacter::Piece& next) { return next.part.file == one.file && next.part.textures == one.textures; });
            piece = !piece && same != pieces->end() ? &*same : piece;
        }

        if (!piece || piece->file->m_shared->GetLoadState() != ModelLoadState::Ready) {
            continue;
        }

        // The kinds it is given none for are those of the body.
        const std::span<const ModelSection> sections = piece->file->m_shared->GetSkin()->sections;
        const auto isShown = [&](uint32_t section) { return std::ranges::find(model.sections, sections[section].id) != model.sections.end(); };
        const auto isGiven = [&](uint32_t kind) { return std::ranges::any_of(one.textures, [kind](const CharacterExtraTexture& texture) { return texture.type == kind; }) || std::ranges::any_of(newer.look.textures, [kind](const CharacterTexture& texture) { return texture.type == kind; }) || IsGivenTo(*this->m_data.model2, kind); };
        const Untextured untextured = FindUntextured(*piece->file, isShown, isGiven);

        // A mesh in several parts keeps those that have their texture.
        std::erase_if(model.sections, [&](uint32_t mesh) {
            for (uint32_t section = 0; section < sections.size(); section++) {
                if (sections[section].id == mesh && !untextured.sections.contains(section)) {
                    return false;
                }
            }

            return true;
        });

        for (const auto& [kind, value] : untextured.kinds) {
            model.textures.push_back({ kind, {}, value });
        }

        if (model.sections.empty()) {
            models.pop_back();
        }
    }

    this->m_data.model2->SetExtraModels(models);
    std::swap(newer.pieces, newer.nextPieces);
    NewerCharacter::Forget(newer.nextPieces);
}

void CCharacterComponent::DressNewerGeosets() {
    // The groups a 3.3.5 body does not have, and which number of the look of each slot names a mesh of them.
    static constexpr struct {
        ITEM_SLOT slot;
        uint32_t group;
        uint32_t number;
    } GROUPS_OF_SLOTS[] = {
        { ITEMSLOT_HEAD, HELMET_GROUP, 0 },
        { ITEMSLOT_HEAD, SKULL_GROUP, 1 },
        { ITEMSLOT_SHOULDER, SHOULDER_GROUP, 0 },
        { ITEMSLOT_CHEST, CHEST_GROUP, 1 },
        { ITEMSLOT_CHEST, TORSO_GROUP, 3 },
        { ITEMSLOT_CHEST, UPPER_ARM_GROUP, 4 },
        { ITEMSLOT_GLOVES, HAND_GROUP, 1 },
    };

    for (const auto& one : GROUPS_OF_SLOTS) {
        const ItemLook* look = this->NewerLook(one.slot);

        // The first mesh of a group is shown without that.
        if (look && look->row->groups[one.number] > 0) {
            this->WearGeoset(static_cast<int32_t>(MeshOf(one.group, 1)) + look->row->groups[one.number]);
        }
    }

    const ItemLook* boots = this->NewerLook(ITEMSLOT_BOOTS);

    if (!boots || (this->m_flags & FLAGS::BARE_FEET)) {
        return;
    }

    const int32_t feet = boots->row->groups[1];
    const bool hasSkirt = this->WornGroup(ITEMSLOT_CHEST, ItemDisplayInfoRec::GEOSET_GROUP::ROBE) || this->WornGroup(ITEMSLOT_PANTS, ItemDisplayInfoRec::GEOSET_GROUP::ROBE);

    if (feet > 0) {
        this->WearGeoset(static_cast<int32_t>(MeshOf(FEET_GROUP, 0)) + feet);
    } else if (feet < 0 && !hasSkirt) {
        // The mesh of the boot goes down to the ground. A skirt is worn in its place, and leaves the feet to be seen.
        HideGroup(this->m_data.model2, FEET_GROUP);
    }
}

bool CCharacterComponent::GoOnNewer(int64_t* room) {
    NewerCharacter& newer = *this->m_newer;
    CM2Model* model = this->m_data.model2;
    const bool wait = !room;
    const bool hasCard = g_theGxDevicePtr && g_theGxDevicePtr->CapsHasContext(-1);

    if (wait) {
        model->IsLoaded(1, 0);
    }

    if (!newer.chosen) {
        this->ChooseNewer();
    }

    bool ready = false;

    // Once more for each file of what it wears that turns out to be damaged.
    for (uint32_t lost = 0;; lost++) {
        // It may have been found with another who wears the same.
        if (newer.looksRevision != ItemLooks::Revision()) {
            this->WearAgain();
        }

        if (!newer.wornChosen) {
            this->ChooseWorn();
        }

        if (!newer.asked) {
            // A sheet is made whole: the armour of all of it is needed.
            this->m_dirtySections = 0xFFFFFFFF;

            if (!newer.baked && !this->ItemsLoaded(wait) && !wait) {
                return false;
            }
        }

        if (newer.wornLost && lost < MOST_LOST && this->WearAgain()) {
            continue;
        }

        if (!newer.asked) {
            this->AskNewerSheets();
            this->DestroyRenderTextures();
            newer.asked = true;
        }

        // First, all the look is made of. What the character showed before stays, whole, until the last of it is there.
        ready = this->FilesLoaded(wait);

        if (!newer.wornLost || lost >= MOST_LOST || !this->WearAgain()) {
            break;
        }
    }

    int64_t bytes = 0;

    for (const NewerCharacter::Sheet& one : newer.sheets) {
        if (one.asked) {
            ready &= one.sheet->Prepare(wait);
            bytes += static_cast<int64_t>(one.sheet->BytesToGive());
        }
    }

    // The items need the meshes of the model.
    if (!ready || !hasCard || !(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return false;
    }

    if (room && bytes) {
        if (*room <= 0) {
            return false;
        }

        *room -= bytes;
    }

    // Then the whole of it at once. Nothing may fail from here on.
    if (this->m_flags & FLAGS::GEOSETS_DIRTY) {
        this->GeosRenderPrep();
    }

    for (NewerCharacter::Sheet& one : newer.sheets) {
        if (one.asked) {
            one.sheet->Give();

            if (!one.given) {
                model->ReplaceTexture(one.type, one.sheet->Texture());
                one.given = true;
            }
        }
    }

    for (const NewerCharacter::Picture& picture : newer.pictures) {
        model->ReplaceTexture(picture.type, picture.texture);
    }

    // A texture of the look before that this one has as a file, or not at all. Kept, the next look with it would find it
    // given already, and once lost by the card nothing would ask for it again.
    std::erase_if(newer.sheets, [](const NewerCharacter::Sheet& one) { return !one.asked; });
    NewerCharacter::Forget(newer.pictures);
    model->SetBoneSets(newer.look.parts.boneSets);
    this->DressNewer();
    this->JoinParts();

    // The body stays without a skin: one that is white is seen, and one that is not there cannot be told from a creature that is missing.
    if (!IsGivenTo(*model, M2TEX_SKIN)) {
        TellLeftOut(*model, M2TEX_SKIN);
    }

    // All else it was to be given is there now. The mesh of a hair nothing paints, say, is not to be seen.
    if (const Untextured untextured = FindUntextured(*model, [model](uint32_t section) { return model->m_skinSections[section] != 0; }, [model](uint32_t kind) { return kind == M2TEX_SKIN || IsGivenTo(*model, kind); }); !untextured.sections.empty()) {
        HideSections(model, untextured.sections);
        model->OptimizeVisibleGeometry();
    }

    this->m_flags &= ~FLAGS::TEXTURES_DIRTY;
    this->m_dirtySections = 0;

    const bool first = !std::exchange(newer.shown, true);
    const bool otherList = std::exchange(newer.shownRevision, newer.chosenRevision) != newer.chosenRevision;
    CharacterChoices::Shown(*this, first, otherList);
    return true;
}
