#include "engine/graphics/device/modern-programs/ProgramList.h"

#include <algorithm>
#include <array>
#include <map>
#include <mutex>
#include <tuple>
#include <unordered_set>
#include <vector>
#include "engine/graphics/device/modern-programs/Bending.h"
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/modern-programs/Decal.h"
#include "engine/graphics/device/modern-programs/EdgeSmoothing.h"
#include "engine/graphics/device/modern-programs/FarGround.h"
#include "engine/graphics/device/modern-programs/Grass.h"
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Passes.h"
#include "engine/graphics/device/modern-programs/ScreenFog.h"
#include "engine/graphics/device/modern-programs/Sky.h"
#include "engine/graphics/device/modern-programs/SunMaps.h"
#include "engine/graphics/device/modern-programs/Water.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// What is gathered
// ---------------------------------------------------------------------------------------------------------------

/// The bones a vertex program reads. With whether a program reads the lamps of the grass, all that the options of a program
/// depend on beside the caller's choices.
enum class Bones : uint8_t {
    None,
    OfModel,
    /// Of what casts into the maps of the sun, whose block of the places starts otherwise.
    OfCaster,
};

/// The options of a program, for the list and for a draw alike.
TranslateOptions OptionsFor(const ListChoices& choices, Stage stage, Bones bones, bool readsGrassLamps) {
    const bool byDraw = stage == Stage::Vertex || stage == Stage::Pixel;
    TranslateOptions options;

    options.form = !byDraw && choices.form == RecordForm::NumberedByDraw ? RecordForm::Numbered : choices.form;
    options.bonesApart = choices.bonesApart && bones != Bones::None;
    options.sunCaster = options.bonesApart && bones == Bones::OfCaster;

    if (readsGrassLamps) {
        // The cells are in the register after the lamps.
        static_assert(GRASS_LAMP_CELLS_BINDING == GRASS_LAMPS_BINDING + 1);
        options.buffersFirstBinding = choices.grassLampsBinding - (GRASS_LAMPS_BINDING - BUFFERS_FIRST_BINDING);
    }

    return options;
}

char Lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

/// The files do not tell capitals apart, and two sources may write one name with others.
bool SameContainer(std::string_view a, std::string_view b) {
    return a.data() == b.data() ? a.size() == b.size() : std::ranges::equal(a, b, {}, Lower, Lower);
}

/// Some entries of a file.
class Entries {
    public:
    void Add(uint32_t entry) {
        const size_t word = entry / 64;

        if (word >= this->m_words.size()) {
            this->m_words.resize(word + 1);
        }

        this->m_words[word] |= 1ull << (entry % 64);
    }

    void Add(const Entries& others) {
        this->m_words.resize(std::max(this->m_words.size(), others.m_words.size()));

        for (size_t i = 0; i < others.m_words.size(); i++) {
            this->m_words[i] |= others.m_words[i];
        }
    }

    bool Has(uint32_t entry) const {
        const size_t word = entry / 64;
        return word < this->m_words.size() && (this->m_words[word] >> (entry % 64) & 1) != 0;
    }

    private:
    std::vector<uint64_t> m_words;
};

struct Found {
    std::string_view container;
    Stage stage = Stage::Unknown;
    Bones bones = Bones::None;
    bool readsGrassLamps = false;
    Entries entries;
};

/// The names the functions that choose give, in the order they first come.
class Gathering {
    public:
    void Add(const ProgramName& name, Bones bones, bool readsGrassLamps = false) {
        if (name.container.empty()) {
            return;
        }

        // The same name comes many times in a row, and by the same letters in memory.
        Slot& slot = this->m_slots[(std::hash<const char*>()(name.container.data()) + static_cast<size_t>(name.stage) * 5 + static_cast<size_t>(bones) * 11) % SLOTS];

        if (slot.data != name.container.data() || slot.size != name.container.size() || slot.stage != name.stage || slot.bones != bones || slot.readsGrassLamps != readsGrassLamps) {
            slot = { name.container.data(), name.container.size(), name.stage, bones, readsGrassLamps, this->Find(name, bones, readsGrassLamps) };
        }

        this->m_found[slot.found].entries.Add(name.entry);
    }

    /// A pair of a draw. Only its vertex program may read bones.
    void Add(const ProgramPair& programs, Bones bones) {
        this->Add(programs.vertex, bones);
        this->Add(programs.pixel, Bones::None);
    }

    /// A pair of the prepass, and the pair that writes motion as well where the library names one.
    void AddPrepass(const ProgramPair& programs, Bones bones) {
        this->Add(programs, bones);

        ProgramPair motion;

        if (NameMotionPrograms(programs, motion)) {
            this->Add(motion, bones);
        }
    }

    const std::vector<Found>& All() const { return this->m_found; }

    private:
    static constexpr size_t SLOTS = 64;

    struct Slot {
        const char* data = nullptr;
        size_t size = 0;
        Stage stage = Stage::Unknown;
        Bones bones = Bones::None;
        bool readsGrassLamps = false;
        size_t found = 0;
    };

    size_t Find(const ProgramName& name, Bones bones, bool readsGrassLamps) {
        const auto same = [&](const Found& found) {
            return found.stage == name.stage && found.bones == bones && found.readsGrassLamps == readsGrassLamps && SameContainer(found.container, name.container);
        };
        const auto found = std::ranges::find_if(this->m_found, same);

        if (found != this->m_found.end()) {
            return static_cast<size_t>(found - this->m_found.begin());
        }

        this->m_found.push_back({ name.container, name.stage, bones, readsGrassLamps, {} });
        return this->m_found.size() - 1;
    }

    std::array<Slot, SLOTS> m_slots;
    std::vector<Found> m_found;
};

// ---------------------------------------------------------------------------------------------------------------
// The walks: every kind that can change a name is asked for. The checks of the library ask for far more, every
// switch against every other, and look for a name that is missing here.
// ---------------------------------------------------------------------------------------------------------------

// What the walks below take for the whole of an input: how many fields each of its structures has, and every value of each
// of its enumerations. A structure that gains a field, of any size, or an enumeration that gains a value, does not build
// until it is counted here: it is to be walked below, and asked in the checks, first.

/// Stands for a field of any type.
struct AnyField {
    template <typename Type>
    operator Type() const;
};

/// How many fields a structure has: the most values it can be made of. Padding hides none.
template <typename Structure, typename... Fields>
constexpr size_t FieldCount() {
    if constexpr (requires { Structure{ Fields()..., AnyField() }; }) {
        return FieldCount<Structure, Fields..., AnyField>();
    } else {
        return sizeof...(Fields);
    }
}

static_assert(FieldCount<GroundKind>() == 6 && FieldCount<FarGroundKind>() == 2);
static_assert(FieldCount<BuildingKind>() == 7 && FieldCount<BuildingQuality>() == 9);
static_assert(FieldCount<ModelKind>() == 12 && FieldCount<ModelQuality>() == 10);
static_assert(FieldCount<DecalKind>() == 6);
static_assert(FieldCount<SceneWays>() == 2 && FieldCount<SunCasterKind>() == 5);
static_assert(FieldCount<PassSettings>() == 14);
static_assert(FieldCount<FogSettings>() == 11 && FieldCount<FogInputs>() == 6 && FieldCount<FogBody>() == 27);
static_assert(FieldCount<SkySettings>() == 8 && FieldCount<SkyInputs>() == 9 && FieldCount<SkyBox>() == 4 && FieldCount<SkyPlanet>() == 8);
static_assert(FieldCount<GrassSettings>() == 8 && FieldCount<GrassWays>() == 3 && FieldCount<GrassLampInputs>() == 5);
static_assert(FieldCount<WaterSettings>() == 4 && FieldCount<WaterHas>() == 2);
static_assert(FieldCount<SmoothingSettings>() == 4);
static_assert(FieldCount<BendSettings>() == 1 && FieldCount<BendHas>() == 3);

// A switch that leaves a value out is an error here, whatever the warnings of the build are.
#pragma clang diagnostic push
#pragma clang diagnostic error "-Wswitch"

[[maybe_unused]] constexpr void EveryValueIsWalked(GroundMix mix, BuildingBlend buildingBlend, LightSource lights, ModelBlend modelBlend, ModelVertices vertices,
    SunCasterPlaces places, SunCasterCover cover, FogScreenFilter filter, FogBlend fogBlend, LightImageFormat lightFormat, SkyPart skyPart,
    GrassLampStep lampStep, GrassPicture grassPicture) {
    switch (mix) {
        case GroundMix::Over:
        case GroundMix::Weights:
        case GroundMix::Heights:
            break;
    }

    switch (buildingBlend) {
        case BuildingBlend::Opaque:
        case BuildingBlend::CutOut:
        case BuildingBlend::Blended:
        case BuildingBlend::Added:
            break;
    }

    switch (lights) {
        case LightSource::Screen:
        case LightSource::Cells:
            break;
    }

    switch (modelBlend) {
        case ModelBlend::Opaque:
        case ModelBlend::CutOut:
        case ModelBlend::Blended:
        case ModelBlend::AddedWhole:
        case ModelBlend::Added:
        case ModelBlend::Multiplied:
        case ModelBlend::MultipliedTwice:
        case ModelBlend::AddedOver:
            break;
    }

    switch (vertices) {
        case ModelVertices::Still:
        case ModelVertices::OneBone:
        case ModelVertices::FourBones:
        case ModelVertices::InView:
            break;
    }

    switch (places) {
        case SunCasterPlaces::One:
        case SunCasterPlaces::Numbered:
        case SunCasterPlaces::Copies:
        case SunCasterPlaces::CopiesOneBone:
        case SunCasterPlaces::CopiesFourBones:
            break;
    }

    switch (cover) {
        case SunCasterCover::Opaque:
        case SunCasterCover::CutOut:
        case SunCasterCover::Blended:
            break;
    }

    switch (filter) {
        case FogScreenFilter::Linear:
        case FogScreenFilter::CubicAcross:
        case FogScreenFilter::Cubic:
        case FogScreenFilter::CubicFifth:
            break;
    }

    switch (fogBlend) {
        case FogBlend::Off:
        case FogBlend::Plain:
        case FogBlend::Near:
        case FogBlend::NearInDepth:
            break;
    }

    switch (lightFormat) {
        case LightImageFormat::Float16:
        case LightImageFormat::Packed:
            break;
    }

    switch (skyPart) {
        case SkyPart::Dome:
        case SkyPart::Stars:
        case SkyPart::Planet:
        case SkyPart::Clouds:
        case SkyPart::Box:
        case SkyPart::CelestialBox:
        case SkyPart::FogBand:
            break;
    }

    switch (lampStep) {
        case GrassLampStep::Ground:
        case GrassLampStep::Lamps:
            break;
    }

    switch (grassPicture) {
        case GrassPicture::LampDepth:
        case GrassPicture::LampNormals:
        case GrassPicture::Lamps:
            break;
    }
}

#pragma clang diagnostic pop

bool Bit(uint32_t bits, uint32_t number) {
    return (bits >> number & 1) != 0;
}

void WalkGround(Gathering& to) {
    for (uint32_t layers = 0; layers <= GROUND_MAX_LAYERS + 1; layers++) {
        for (const GroundMix mix : { GroundMix::Over, GroundMix::Weights, GroundMix::Heights }) {
            for (uint32_t bits = 0; bits < 1u << 4; bits++) {
                GroundKind kind;
                kind.layers = layers;
                kind.mix = mix;
                kind.shadowMask = Bit(bits, 0);
                kind.reflects = Bit(bits, 1);
                kind.colourGrading = Bit(bits, 2);
                kind.prepass = Bit(bits, 3);

                ProgramPair programs;

                if (ChooseGroundPrograms(kind, programs) != GroundChoice::Chosen) {
                    continue;
                }

                if (kind.prepass) {
                    to.AddPrepass(programs, Bones::None);
                } else {
                    to.Add(programs, Bones::None);
                }
            }
        }
    }
}

void WalkFarGround(Gathering& to) {
    for (const bool shadowMask : { true, false }) {
        to.Add(ChooseFarGroundPrograms({ shadowMask, false }), Bones::None);
        to.AddPrepass(ChooseFarGroundPrograms({ shadowMask, true }), Bones::None);
    }
}

/// Past the last shader a file of a building has, with room: the choice refuses the numbers it does not know.
constexpr uint32_t BUILDING_SHADERS_END = 64;

void WalkBuildings(Gathering& to) {
    for (const BuildingBlend blend : { BuildingBlend::Opaque, BuildingBlend::CutOut, BuildingBlend::Blended, BuildingBlend::Added }) {
        BuildingKind first;
        bool drawn = false;

        // What the shader decides, with what the quality makes of it.
        for (uint32_t shader = 0; shader < BUILDING_SHADERS_END; shader++) {
            for (uint32_t bits = 0; bits < 1u << 3; bits++) {
                BuildingKind kind;
                kind.shader = shader;
                kind.blend = blend;
                kind.quality.layers = Bit(bits, 0);
                kind.quality.reflections = Bit(bits, 1);
                kind.prepass = Bit(bits, 2);

                ProgramPair programs;

                if (ChooseBuildingPrograms(kind, programs) != BuildingChoice::Chosen) {
                    continue;
                }

                if (kind.prepass) {
                    to.AddPrepass(programs, Bones::None);
                    continue;
                }

                to.Add(programs, Bones::None);

                if (!drawn) {
                    first = kind;
                    drawn = true;
                }
            }
        }

        // What the rest decides: the same for every shader that is drawn.
        for (uint32_t bits = 0; drawn && bits < 1u << 12; bits++) {
            BuildingKind kind = first;
            kind.unfogged = Bit(bits, 0);
            kind.ways.lights = Bit(bits, 1) ? LightSource::Cells : LightSource::Screen;
            kind.ways.shadowMaps = Bit(bits, 2);
            kind.quality.shadows = Bit(bits, 3);
            kind.quality.occlusion = Bit(bits, 4);
            kind.quality.localLights = Bit(bits, 5);
            kind.quality.lightCells = Bit(bits, 6);
            kind.quality.fullLight = Bit(bits, 7);
            kind.quality.fogs = Bit(bits, 8);
            kind.quality.fogGrid = Bit(bits, 9);
            kind.quality.reflections = Bit(bits, 10);
            kind.quality.layers = Bit(bits, 11);

            ProgramPair programs;

            if (ChooseBuildingPrograms(kind, programs) == BuildingChoice::Chosen) {
                to.Add(programs, Bones::None);
            }
        }
    }
}

/// The numbers of a model's shader that the choice tells apart: the bits it reads of a number that combines two textures,
/// and the numbers of the shaders that are named one by one, with room after the last.
constexpr uint32_t MODEL_COMBINED_BITS[] = { 0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x4000 };
constexpr uint32_t MODEL_BY_NUMBER = 0x8000;
constexpr uint32_t MODEL_NUMBERS_END = 64;
constexpr uint32_t MODEL_COMBINED_END = 1u << std::size(MODEL_COMBINED_BITS);
constexpr uint8_t MODEL_BLENDS_END = static_cast<uint8_t>(ModelBlend::AddedOver) + 1;

uint16_t ModelShader(uint32_t number) {
    if (number >= MODEL_COMBINED_END) {
        return static_cast<uint16_t>(MODEL_BY_NUMBER | (number - MODEL_COMBINED_END));
    }

    uint32_t shader = 0;

    for (uint32_t bit = 0; bit < std::size(MODEL_COMBINED_BITS); bit++) {
        shader |= Bit(number, bit) ? MODEL_COMBINED_BITS[bit] : 0;
    }

    return static_cast<uint16_t>(shader);
}

Bones BonesOf(const ModelKind& kind) {
    std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS> inputs;
    const uint32_t count = ListModelVertexInputs(kind, inputs);
    return std::find(inputs.begin(), inputs.begin() + count, ModelVertexData::Bones) != inputs.begin() + count ? Bones::OfModel : Bones::None;
}

/// Two files and a blend, by the letters of their names in memory: enough to tell which kinds need not be asked again.
struct ModelFiles {
    const char* vertex = nullptr;
    const char* pixel = nullptr;
    ModelBlend blend = ModelBlend::Opaque;

    bool operator==(const ModelFiles&) const = default;
};

struct ModelFilesHash {
    size_t operator()(const ModelFiles& files) const {
        const std::hash<const char*> hash;
        return hash(files.vertex) * 31 + hash(files.pixel) * 7 + static_cast<size_t>(files.blend);
    }
};

void WalkModels(Gathering& to) {
    // Which files a material takes: its shader, its textures, its blend, and what the quality makes of them. One kind is
    // kept for each pair of files and blend, and one for each pixel file and blend.
    std::unordered_set<ModelFiles, ModelFilesHash> seen;
    std::vector<ModelKind> pairs;
    std::vector<ModelKind> pixels;

    for (uint32_t number = 0; number < MODEL_COMBINED_END + MODEL_NUMBERS_END; number++) {
        for (uint8_t textures = 1; textures <= 2; textures++) {
            for (uint8_t blend = 0; blend < MODEL_BLENDS_END; blend++) {
                for (uint32_t bits = 0; bits < 1u << 2; bits++) {
                    ModelKind kind;
                    kind.shader = ModelShader(number);
                    kind.textureCount = textures;
                    kind.blend = static_cast<ModelBlend>(blend);
                    kind.quality.layers = Bit(bits, 0);
                    kind.quality.reflections = Bit(bits, 1);

                    ProgramPair programs;

                    if (ChooseModelPrograms(kind, programs) != ModelChoice::Chosen) {
                        continue;
                    }

                    if (seen.insert({ programs.vertex.container.data(), programs.pixel.container.data(), kind.blend }).second) {
                        pairs.push_back(kind);
                    }

                    if (seen.insert({ nullptr, programs.pixel.container.data(), kind.blend }).second) {
                        pixels.push_back(kind);
                    }
                }
            }
        }
    }

    // How the vertices reach their place, in the colours and in the prepass.
    for (ModelKind kind : pairs) {
        for (const ModelVertices vertices : { ModelVertices::Still, ModelVertices::OneBone, ModelVertices::FourBones, ModelVertices::InView }) {
            for (const bool prepass : { false, true }) {
                kind.vertices = vertices;
                kind.prepass = prepass;

                ProgramPair programs;

                if (ChooseModelPrograms(kind, programs) != ModelChoice::Chosen) {
                    continue;
                }

                if (prepass) {
                    to.AddPrepass(programs, BonesOf(kind));
                } else {
                    to.Add(programs, BonesOf(kind));
                }
            }
        }
    }

    // What the pixel program has. ModelQuality::softEdges and fogs do what softEdge and unfogged do here, and fogGrid
    // chooses nothing.
    for (ModelKind kind : pixels) {
        for (uint32_t bits = 0; bits < 1u << 11; bits++) {
            kind.writesDepth = Bit(bits, 0);
            kind.unfogged = Bit(bits, 1);
            kind.softEdge = Bit(bits, 2);
            kind.glow = Bit(bits, 3);
            kind.ways.lights = Bit(bits, 4) ? LightSource::Cells : LightSource::Screen;
            kind.ways.shadowMaps = Bit(bits, 5);
            kind.quality.shadows = Bit(bits, 6);
            kind.quality.occlusion = Bit(bits, 7);
            kind.quality.localLights = Bit(bits, 8);
            kind.quality.lightCells = Bit(bits, 9);
            kind.quality.fullLight = Bit(bits, 10);

            ProgramPair programs;

            if (ChooseModelPrograms(kind, programs) == ModelChoice::Chosen) {
                to.Add(programs.pixel, Bones::None);
            }
        }
    }
}

void WalkSunCasters(Gathering& to) {
    for (const SunCasterPlaces places : { SunCasterPlaces::One, SunCasterPlaces::Numbered, SunCasterPlaces::Copies, SunCasterPlaces::CopiesOneBone, SunCasterPlaces::CopiesFourBones }) {
        for (const SunCasterCover cover : { SunCasterCover::Opaque, SunCasterCover::CutOut, SunCasterCover::Blended }) {
            for (uint32_t bits = 0; bits < 1u << 3; bits++) {
                SunCasterKind kind;
                kind.places = places;
                kind.cover = cover;
                kind.writesDepth = Bit(bits, 0);
                kind.inView = Bit(bits, 1);
                kind.fading = Bit(bits, 2);

                ProgramPair programs;

                if (ChooseSunCasterPrograms(kind, programs) != SunCasterChoice::Chosen) {
                    continue;
                }

                std::array<SunCasterInput, MAX_SUN_CASTER_INPUTS> inputs;
                const uint32_t count = ListSunCasterInputs(kind, inputs);
                const bool bones = std::find(inputs.begin(), inputs.begin() + count, SunCasterInput::Bones) != inputs.begin() + count;
                to.Add(programs, bones ? Bones::OfCaster : Bones::None);
            }
        }
    }
}

/// The decals: every blend with a shader of one texture, by what decides a program.
void WalkDecals(Gathering& to) {
    for (uint32_t bits = 0; bits < 1u << 5; bits++) {
        for (uint32_t blend = 0; blend <= static_cast<uint32_t>(ModelBlend::AddedOver); blend++) {
            DecalKind kind;
            kind.shader = 0x10;
            kind.blend = static_cast<ModelBlend>(blend);
            kind.unlit = Bit(bits, 4);
            kind.quality.shadows = Bit(bits, 0);
            kind.quality.occlusion = Bit(bits, 1);
            kind.quality.fullLight = Bit(bits, 2);
            kind.ways.lights = Bit(bits, 3) ? LightSource::Cells : LightSource::Screen;
            ProgramPair programs;

            if (ChooseDecalPrograms(kind, programs) == DecalChoice::Chosen) {
                to.Add(programs, Bones::None);
            }
        }
    }
}

void WalkPasses(Gathering& to) {
    // Every level of the occlusion and one past the last, on a screen that has it. The size changes no name.
    constexpr uint32_t WIDTH = 1920;
    constexpr uint32_t HEIGHT = 1080;

    for (uint32_t level = 0; level <= 5; level++) {
        for (uint32_t blurs = 0; blurs <= 3; blurs++) {
            PassSettings settings;
            settings.ssao = level;
            settings.ssaoBlur = blurs;

            std::array<OcclusionDraw, MAX_OCCLUSION_DRAWS> draws;
            const uint32_t count = PlanOcclusion(settings, WIDTH, HEIGHT, draws);

            for (uint32_t i = 0; i < count; i++) {
                to.Add(draws[i].programs, Bones::None);
            }
        }
    }

    to.Add(ShadowMaskPrograms(), Bones::None);
    to.Add(LightImagePrograms(), Bones::None);
}

/// The fog: its steps over the grid, which are compute programs, and its draw over the screen.
void WalkFog(Gathering& to) {
    // A view from the origin, and a body of fog before the eye that no setting leaves out.
    SceneFrame frame;
    frame.frame.width = 1920;
    frame.frame.height = 1080;

    const PassView view = { 1.0f, 1.0f };
    const GlobalFog global;
    FogBody body;
    body.place = { 0.0f, 0.0f, 50.0f };
    body.size = { 10.0f, 10.0f, 10.0f };
    body.density = 1.0f;

    const auto add = [&](const FogPlan& plan) {
        for (uint32_t i = 0; i < plan.stepCount; i++) {
            to.Add(plan.steps[i].program, Bones::None);
        }
    };

    // The slices and the blend, over two frames: the second one mixes with the first.
    for (uint32_t effects = 0; effects <= 5; effects++) {
        for (const FogBlend blend : { FogBlend::Off, FogBlend::Plain, FogBlend::Near, FogBlend::NearInDepth }) {
            FogSettings settings;
            settings.graphicsComputeEffects = effects;
            settings.blend = blend;

            FogInputs inputs;
            inputs.globalFogs = { &global, 1 };

            const FogPlan first = PlanFog(settings, frame, view, {}, inputs, {});
            add(first);
            add(PlanFog(settings, frame, view, {}, inputs, first.kept));
        }
    }

    // What a body is and what the frame has for it.
    for (uint32_t bits = 0; bits < 1u << 4; bits++) {
        FogSettings settings;
        settings.cullBodies = false;
        body.flags = Bit(bits, 0) ? FOG_BODY_CUT_BY_SHADOW : 0;

        FogInputs inputs;
        inputs.bodies = { &body, 1 };
        inputs.sunMaps = Bit(bits, 1) ? 1 : 0;
        inputs.noise = Bit(bits, 2);
        inputs.lamps = Bit(bits, 3);
        add(PlanFog(settings, frame, view, {}, inputs, {}));
    }

    for (const FogScreenFilter filter : { FogScreenFilter::Linear, FogScreenFilter::CubicAcross, FogScreenFilter::Cubic, FogScreenFilter::CubicFifth }) {
        FogSettings settings;
        settings.screenFilter = filter;
        to.Add(FogScreenPrograms(settings), Bones::None);
    }
}

/// The sky: its parts that are no model. Its models are batches like any other, walked with them.
void WalkSky(Gathering& to) {
    for (const SkyPart part : { SkyPart::Dome, SkyPart::Stars, SkyPart::Planet, SkyPart::Clouds, SkyPart::Box, SkyPart::CelestialBox, SkyPart::FogBand }) {
        for (const bool layered : { false, true }) {
            const ProgramPair programs = SkyPrograms(part, layered);

            if (!programs.vertex.container.empty()) {
                to.Add(programs, Bones::None);
            }
        }
    }
}

/// The plants of the ground, and the two draws of the picture of their lamps.
void WalkGrass(Gathering& to) {
    for (uint32_t bits = 0; bits < 1u << 4; bits++) {
        GrassSettings settings;
        settings.sunShadows = Bit(bits, 0);
        GrassWays ways;
        ways.depthTarget = Bit(bits, 1);
        ways.fogGrid = Bit(bits, 2);
        SceneWays scene;
        scene.shadowMaps = Bit(bits, 3);
        to.Add(ChooseGrassPrograms(settings, ways, scene), Bones::None);
    }

    // A first frame makes both draws.
    GrassLampInputs inputs;
    inputs.lampLists = true;
    const GrassLampPlan plan = PlanGrassLamps({}, {}, {}, inputs, {});

    for (uint32_t i = 0; i < plan.drawCount; i++) {
        to.Add(plan.draws[i].programs.vertex, Bones::None);
        to.Add(plan.draws[i].programs.pixel, Bones::None, plan.draws[i].readsLampLists);
    }
}

/// The water: every level of its settings against what a caller has, with and without a list of fogs, from above and from under.
void WalkWater(Gathering& to) {
    for (uint32_t bits = 0; bits < 16; bits++) {
        for (uint32_t levels = 0; levels < 4 * 4 * 3 * 3; levels++) {
            const WaterSettings settings = { levels % 4, levels / 4 % 4, levels / 16 % 3, levels / 48 % 3 };
            const WaterChoice choice = ChooseWater(settings, { Bit(bits, 0), Bit(bits, 1) }, Bit(bits, 2), Bit(bits, 3));

            if (choice.drawn) {
                to.Add(choice.programs, Bones::None);
            }
        }
    }
}

/// The smoothing of the edges: every quality of its one way that is drawn.
void WalkSmoothing(Gathering& to) {
    for (uint32_t quality = 0; quality < SMOOTHING_QUALITIES; quality++) {
        for (uint32_t bits = 0; bits < 1u << 2; bits++) {
            SmoothingSettings settings;
            settings.cmaa2Quality = quality;
            settings.cmaa2ExtraSharpness = Bit(bits, 0);
            settings.cmaa2HalfFloat = Bit(bits, 1);
            const SmoothingPlan plan = PlanSmoothing(settings, 1920, 1080);

            for (uint32_t i = 0; i < plan.stepCount; i++) {
                to.Add(plan.steps[i].program, Bones::None);
            }
        }
    }
}

/// The particles that bend what is behind them: every setting against what a caller has.
void WalkBending(Gathering& to) {
    for (uint32_t refraction = 0; refraction <= 2; refraction++) {
        for (uint32_t bits = 0; bits < 1u << 3; bits++) {
            const BendChoice choice = ChooseBending({ refraction }, { Bit(bits, 0), Bit(bits, 1), Bit(bits, 2) });

            if (choice.drawn) {
                to.Add(choice.heights, Bones::None);
                to.Add(choice.apply, Bones::None);
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The lists
// ---------------------------------------------------------------------------------------------------------------

/// The list of one set of choices: a use, and its entries at the same place.
struct List {
    std::vector<ContainerUse> uses;
    std::vector<Entries> entries;
};

constexpr RecordForm FORMS[] = { RecordForm::Single, RecordForm::Numbered, RecordForm::NumberedByDraw };

List MakeList(const std::vector<Found>& all, const ListChoices& choices) {
    List list;

    for (const Found& found : all) {
        const ContainerUse use = { found.container, found.stage, OptionsFor(choices, found.stage, found.bones, found.readsGrassLamps) };
        const auto same = [&](const ContainerUse& other) { return other.stage == use.stage && other.options == use.options && SameContainer(other.container, use.container); };
        const auto listed = std::ranges::find_if(list.uses, same);

        // What the choices do not tell apart is one use.
        if (listed != list.uses.end()) {
            list.entries[static_cast<size_t>(listed - list.uses.begin())].Add(found.entries);
            continue;
        }

        list.uses.push_back(use);
        list.entries.push_back(found.entries);
    }

    return list;
}

/// The list of each set of choices asked for so far.
class Lists {
    public:
    Lists() {
        WalkGround(this->m_gathering);
        WalkFarGround(this->m_gathering);
        WalkBuildings(this->m_gathering);
        WalkModels(this->m_gathering);
        WalkDecals(this->m_gathering);
        WalkSunCasters(this->m_gathering);
        WalkPasses(this->m_gathering);
        WalkFog(this->m_gathering);
        WalkSky(this->m_gathering);
        WalkGrass(this->m_gathering);
        WalkWater(this->m_gathering);
        WalkSmoothing(this->m_gathering);
        WalkBending(this->m_gathering);
    }

    /// It stays where it is and as it is.
    const List& Of(const ListChoices& choices) {
        const std::tuple key(choices.form, choices.bonesApart, choices.grassLampsBinding);
        const std::lock_guard lock(this->m_mutex);
        auto made = this->m_lists.find(key);

        if (made == this->m_lists.end()) {
            made = this->m_lists.emplace(key, MakeList(this->m_gathering.All(), choices)).first;
        }

        return made->second;
    }

    private:
    Gathering m_gathering;
    std::mutex m_mutex;
    std::map<std::tuple<RecordForm, bool, uint32_t>, List> m_lists;
};

const List* ListOf(const ListChoices& choices) {
    // Never destroyed: a thread that outlives the end of the program may still read it.
    static Lists& lists = *new Lists();
    return std::ranges::find(FORMS, choices.form) == std::end(FORMS) ? nullptr : &lists.Of(choices);
}

/// Gives every set of options of a file to @p take: those of its lines in the list, or the choices alone for a file without a line.
template <typename Take>
void ForEachOptions(const ListChoices& choices, std::string_view container, Stage stage, Take&& take) {
    const List* const list = ListOf(choices);
    bool listed = false;

    for (size_t i = 0; list && i < list->uses.size(); i++) {
        const ContainerUse& use = list->uses[i];

        if (use.stage == stage && SameContainer(use.container, container)) {
            take(use.options);
            listed = true;
        }
    }

    if (!listed) {
        take(OptionsFor(choices, stage, Bones::None, false));
    }
}

} // namespace

std::span<const ContainerUse> ListContainers(const ListChoices& choices) {
    const List* const list = ListOf(choices);
    return list ? std::span<const ContainerUse>(list->uses) : std::span<const ContainerUse>();
}

uint32_t ListOptions(const ListChoices& choices, std::string_view container, Stage stage, std::array<TranslateOptions, MAX_OPTIONS_OF_A_CONTAINER>& options) {
    uint32_t count = 0;

    ForEachOptions(choices, container, stage, [&](const TranslateOptions& set) {
        if (count < MAX_OPTIONS_OF_A_CONTAINER) {
            options[count++] = set;
        }
    });

    return count;
}

std::vector<TranslateOptions> ContainerOptions(const ListChoices& choices, std::string_view container, Stage stage) {
    std::vector<TranslateOptions> options;
    ForEachOptions(choices, container, stage, [&](const TranslateOptions& set) { options.push_back(set); });
    return options;
}

bool OptionsOf(const ListChoices& choices, const ProgramName& program, TranslateOptions& options) {
    options = OptionsFor(choices, program.stage, Bones::None, false);

    const List* const list = ListOf(choices);

    for (size_t i = 0; list && i < list->uses.size(); i++) {
        const ContainerUse& use = list->uses[i];

        if (use.stage == program.stage && list->entries[i].Has(program.entry) && SameContainer(use.container, program.container)) {
            options = use.options;
            return true;
        }
    }

    return false;
}

} // namespace ModernPrograms
