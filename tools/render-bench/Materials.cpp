#include "tools/render-bench/Materials.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <iterator>
#include <ranges>
#include <span>
#include <vector>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/CImVector.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelDraws.h"
#include "engine/models/ModelMaterials.h"
#include "game/world/World.h"

namespace {

/// One texture it is given, in all its batches.
const char* const BEAST = "Creature\\Wolf\\Wolf.mdx";
/// Many parts, of which those that ask for the same are joined, and several textures it is given.
const char* const PERSON = "Character\\Human\\Male\\HumanMale.mdx";

const CImVector RED = { 0x00, 0x00, 0xFF, 0xFF };
const CImVector BLUE = { 0xFF, 0x00, 0x00, 0xFF };

bool s_right = true;

void Expect(bool condition, const char* what) {
    printf("%s: %s\n", condition ? "ok" : "WRONG", what);
    fflush(stdout);
    s_right = s_right && condition;
}

/// Has its texels there, as after the first draw with it.
void Fill(HTEXTURE texture) {
    CGxTex* const filled = TextureGetGxTex(texture, 1, nullptr);

    if (filled->m_needsUpdate) {
        g_theGxDevicePtr->TexMarkForUpdate(filled, CiRect(), 1);
    }
}

CM2Model* CreateModel(const char* file) {
    CM2Model* const model = World::s_m2Scene->CreateModel(file, 0);

    if (model) {
        model->WaitForLoad(nullptr);

        for (uint32_t i = 0; i < model->m_shared->Model().textures.size(); i++) {
            if (model->m_textures[i]) {
                Fill(model->m_textures[i]);
            }
        }
    }

    return model;
}

/// The numbers of the materials of its batches, in order. 0 for a batch the programs of the game have to draw.
std::vector<uint32_t> Numbers(const CM2Model& model) {
    const std::span<const ModelDrawnBatch> batches = model.GetDrawnBatches();
    std::vector<uint32_t> numbers;

    for (uint32_t i = 0; i < batches.size(); i++) {
        numbers.push_back(model.GetMaterial(i, model.GetDrawnSections()[batches[i].batch.section]).number.value);
    }

    return numbers;
}

bool HasAll(const CM2Model& model) {
    const std::vector<uint32_t> numbers = Numbers(model);
    return !numbers.empty() && std::ranges::count(numbers, 0u) == 0;
}

bool HasNone(const CM2Model& model) {
    const std::vector<uint32_t> numbers = Numbers(model);
    return std::ranges::count(numbers, 0u) == static_cast<ptrdiff_t>(numbers.size());
}

void Update(CM2Model& model) {
    model.UpdateMaterials(*g_theGxDevicePtr->World());
}

/// The words the records of a batch should name: the texture the old draws read, repeated as the file asks.
bool NamesItsTextures(const CM2Model& model) {
    const std::span<const uint32_t> places = model.m_shared->GetMaterials().Textures();
    const std::span<const ModelTextureStage> stages = model.m_shared->GetDraws().drawn.stages;
    std::vector<uint32_t> read;
    std::ranges::transform(stages, std::back_inserter(read), &ModelTextureStage::texture);

    return std::ranges::all_of(read, [&](uint32_t place) { return std::ranges::find(places, place) != places.end(); })
        && std::ranges::all_of(places, [&](uint32_t place) { return std::ranges::find(read, place) != read.end(); });
}

// ---- Two beasts of one colour, one of another, and a person of joined parts

CM2Model* s_first;
CM2Model* s_second;
CM2Model* s_other;
CM2Model* s_person;
CM2Model* s_whole;
HTEXTURE s_red;
HTEXTURE s_blue;

void GiveSkin(CM2Model& model, HTEXTURE texture) {
    model.ReplaceTexture(M2TEX_MONSTER_1, texture);
}

/// What a texture is drawn with is known from the frame after it was filled.
void Create() {
    s_first = CreateModel(BEAST);
    s_second = CreateModel(BEAST);
    s_other = CreateModel(BEAST);
    s_person = CreateModel(PERSON);
    s_whole = CreateModel(PERSON);
    s_red = TextureCreateSolid(RED);
    s_blue = TextureCreateSolid(BLUE);
    Fill(s_red);
    Fill(s_blue);
}

void CheckSharing() {
    GiveSkin(*s_first, s_red);
    GiveSkin(*s_second, s_red);
    GiveSkin(*s_other, s_blue);
    Expect(HasNone(*s_first), "a model has no material before a frame asks for them");

    for (CM2Model* const model : { s_first, s_second, s_other }) {
        Update(*model);
    }

    const ModelMaterials& materials = s_first->m_shared->GetMaterials();
    Expect(HasAll(*s_first) && NamesItsTextures(*s_first), "the batches of a creature have materials, of the textures they read");
    Expect(Numbers(*s_first) == Numbers(*s_second), "two creatures of one skin share them");
    Expect(Numbers(*s_first) != Numbers(*s_other) && HasAll(*s_other) && materials.SetCount() == 2, "one of another skin does not");

    GiveSkin(*s_second, s_blue);
    Expect(HasNone(*s_second), "a new skin takes the materials away");
    Update(*s_second);
    Expect(HasAll(*s_second) && Numbers(*s_second) == Numbers(*s_other) && Numbers(*s_first) != Numbers(*s_second), "and the next ones are those of the new skin");
    GiveSkin(*s_second, s_red);
    Update(*s_second);
    Expect(Numbers(*s_second) == Numbers(*s_first) && materials.SetCount() == 2, "the skin of before brings those of before");
}

/// Whether two batches of a stock file list the same, as the client asks it before it draws them as one.
bool ListsTheSame(const ModelSkin& skin, const ModelBatch& a, const ModelBatch& b) {
    if (a.color != b.color || a.material != b.material || a.stageCount != b.stageCount || skin.sections[a.section].boneListPlace != skin.sections[b.section].boneListPlace) {
        return false;
    }

    for (uint32_t i = 0; i < a.stageCount; i++) {
        const ModelTextureStage& x = skin.stages[a.firstStage + i];
        const ModelTextureStage& y = skin.stages[b.firstStage + i];

        if (x.texture != y.texture || x.transform != y.transform || x.weight != y.weight) {
            return false;
        }
    }

    return true;
}

void CheckJoined() {
    for (CM2Model* const model : { s_person, s_whole }) {
        model->ReplaceTexture(M2TEX_SKIN, s_red);
        model->ReplaceTexture(M2TEX_HAIR, s_blue);
        // The bare body, one hair and one face.
        model->SetGeometryVisible(0, UINT16_MAX, 0);
        model->SetGeometryVisible(0, 3, 1);

        for (uint32_t group = 1; group <= 15; group++) {
            model->SetGeometryVisible(group * 100 + 1, group * 100 + 2, 1);
        }
    }

    s_person->OptimizeVisibleGeometry();
    Expect(s_person->m_optGeo && !s_whole->m_optGeo, "a person joins the parts that ask for the same");

    if (!s_person->m_optGeo) {
        return;
    }

    Update(*s_person);
    Update(*s_whole);
    const ModelDraws& draws = s_whole->m_shared->GetDraws();
    const ModelSkin& skin = *s_whole->m_shared->GetSkin();
    const std::vector<uint32_t> whole = Numbers(*s_whole);
    const std::vector<uint32_t> joined = Numbers(*s_person);
    // From the batches as the file has them, with the rule of the stock client: those that follow each other and list the same color, material,
    // bones and textures are one. What the drawing made of them only says which have a draw.
    std::vector<uint32_t> expected;
    std::vector<uint32_t> triangles;
    const ModelBatch* first = nullptr;
    uint32_t shown = 0;

    for (uint32_t place = 0; place < skin.batches.size(); place++) {
        const ModelBatch& batch = skin.batches[place];

        if (!s_whole->m_skinSections[batch.section]) {
            continue;
        }

        const uint32_t part = draws.numbers[place];

        if (part == ModelDraws::NONE) {
            first = nullptr;
            continue;
        }

        shown++;

        if (!first || !ListsTheSame(skin, *first, batch)) {
            expected.push_back(whole[part]);
            triangles.push_back(0);
            first = &batch;
        }

        triangles.back() += skin.sections[batch.section].indexCount / 3;
    }

    std::vector<uint32_t> drawn;

    for (const ModelDrawnBatch& batch : s_person->GetDrawnBatches()) {
        drawn.push_back(s_person->GetDrawnSections()[batch.batch.section].indexCount / 3);
    }

    printf("joined parts: %zu for %u batches that show; their materials:", joined.size(), shown);

    for (const uint32_t number : joined) {
        printf(" %u", number);
    }

    printf("\n");
    Expect(shown > expected.size(), "some of its parts follow each other and list the same");
    Expect(drawn == triangles, "each run of them is one part, with the triangles of all");
    Expect(HasAll(*s_person) && joined == expected, "a joined part has the material of those it is made of");
    Expect(!std::ranges::equal(joined, whole | std::views::take(joined.size())), "which is not that of the batch of its number");
}

} // namespace

MATERIALS_STATE MaterialsPaint() {
    static uint32_t s_frame;
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, { 0x40, 0x40, 0x40, 0xFF });

    switch (s_frame++) {
        case 0:
            Create();
            return MATERIALS_RUNNING;
        case 1:
            CheckSharing();
            CheckJoined();
            return s_right ? MATERIALS_RUNNING : MATERIALS_WRONG;
        case 2: {
            Expect(HasNone(*s_first) && HasNone(*s_person), "the materials of a frame are not for the next one, which may not ask for them");
            Update(*s_first);
            Expect(HasAll(*s_first), "until it does");

            // The game writes the texture again: what was recorded before in this frame would show it.
            CGxTex* const written = TextureGetGxTex(s_blue, 0, nullptr);
            g_theGxDevicePtr->TexMarkForUpdate(written, CiRect(), 1);
            Update(*s_other);
            Update(*s_first);
            Expect(HasNone(*s_other) && HasAll(*s_first), "a texture written in this frame keeps its models on the programs of the game, and no other");
            return MATERIALS_RUNNING;
        }
        case 3: {
            CGxTex* const written = TextureGetGxTex(s_blue, 0, nullptr);
            Update(*s_other);
            Expect(!written->m_needsUpdate && HasAll(*s_other), "for that frame alone");
            // The function that gives its texels is another, which the next draw calls.
            g_theGxDevicePtr->TexSetUserData(written, written->m_userFunc, written->m_userArg);
            Update(*s_other);
            Expect(written->m_writtenFrame == g_theGxDevicePtr->m_frameCount && HasNone(*s_other), "texels that come from elsewhere are a texture written again");
            g_theGxDevicePtr->TexMarkForUpdate(written, CiRect(), 1);
            return MATERIALS_RUNNING;
        }
        default:
            break;
    }

    Update(*s_other);
    Expect(HasAll(*s_other), "for that frame alone too");
    // The files stay: the models that come back later find them.
    ModelMaterials& beasts = s_first->m_shared->GetMaterials();
    const size_t sets = beasts.SetCount();
    s_other->Release();
    Expect(sets == 2 && beasts.SetCount() == 1, "a model that goes gives its materials back");
    s_second->Release();
    Expect(beasts.SetCount() == 1, "but those another one still has");
    // The last ones go with their models and their materials: the end of the device looks for what is left.
    s_first->Release();
    s_person->Release();
    s_whole->Release();
    HandleClose(std::bit_cast<HOBJECT>(s_red));
    HandleClose(std::bit_cast<HOBJECT>(s_blue));
    return s_right ? MATERIALS_RIGHT : MATERIALS_WRONG;
}
