// The list of every file of programs the library can name: it holds every name the functions that choose give, with the
// options a draw needs, and no line that none of them gives; with a player's files, what it holds is there and translates.

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_set>
#include "engine/graphics/device/modern-programs/Bending.h"
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Decal.h"
#include "engine/graphics/device/modern-programs/EdgeSmoothing.h"
#include "engine/graphics/device/modern-programs/FarGround.h"
#include "engine/graphics/device/modern-programs/Grass.h"
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Passes.h"
#include "engine/graphics/device/modern-programs/ProgramList.h"
#include "engine/graphics/device/modern-programs/ScreenFog.h"
#include "engine/graphics/device/modern-programs/Sky.h"
#include "engine/graphics/device/modern-programs/SunMaps.h"
#include "engine/graphics/device/modern-programs/Water.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

namespace {

using namespace ModernPrograms;
namespace fs = std::filesystem;

uint32_t g_failures = 0;
std::map<std::string, uint32_t> g_printed;

/// A check that fails for many names is printed for the first ones.
void Expect(bool right, const char* what, const std::string& of = {}) {
    if (right) {
        return;
    }

    g_failures++;

    if (g_printed[what]++ < 4) {
        printf("wrong: list: %s%s%s\n", what, of.empty() ? "" : ": ", of.c_str());
    }
}

double Milliseconds(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

std::string Lower(std::string_view text) {
    std::string lower(text);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    return lower;
}

/// The bones a vertex program reads, as the kind it was chosen for says: the check's own rule, not the list's.
enum Bones : uint32_t {
    NO_BONES = 1,
    MODEL_BONES = 2,
    CASTER_BONES = 4,
};

struct Name {
    std::string container;
    Stage stage = Stage::Unknown;
    uint32_t entry = 0;

    auto operator<=>(const Name&) const = default;
};

std::string Text(const Name& name) {
    return name.container + " " + StageName(name.stage) + " " + std::to_string(name.entry);
}

/// Every name the functions that choose gave, with the bones of the kinds that gave it.
class Names {
    public:
    void Add(const ProgramName& name, Bones bones) {
        this->asked++;

        Slot& slot = this->m_slots[(std::hash<const char*>()(name.container.data()) + name.entry * 31u + static_cast<size_t>(name.stage) * 5 + bones) % SLOTS];

        if (slot.data == name.container.data() && slot.size == name.container.size() && slot.entry == name.entry && slot.stage == name.stage && slot.bones == bones) {
            return;
        }

        slot = { name.container.data(), name.container.size(), name.entry, name.stage, bones };
        this->all[{ Lower(name.container), name.stage, name.entry }] |= bones;
    }

    void Add(const ProgramPair& programs, Bones bones) {
        this->Add(programs.vertex, bones);
        this->Add(programs.pixel, NO_BONES);
    }

    /// A pair, and the pair with motion where the library names one for it.
    void AddWithMotion(const ProgramPair& programs, Bones bones) {
        this->Add(programs, bones);

        ProgramPair motion;

        if (NameMotionPrograms(programs, motion)) {
            this->Add(motion, bones);
        }
    }

    std::map<Name, uint32_t> all;
    uint64_t asked = 0;

    private:
    static constexpr size_t SLOTS = 1u << 14;

    struct Slot {
        const char* data = nullptr;
        size_t size = 0;
        uint32_t entry = 0;
        Stage stage = Stage::Unknown;
        uint32_t bones = 0;
    };

    std::vector<Slot> m_slots = std::vector<Slot>(SLOTS);
};

/// Filled by the checks without a folder, read by those with one.
Names g_names;

bool Bit(uint64_t bits, uint32_t number) {
    return (bits >> number & 1) != 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Every input of every function that names a program
// ---------------------------------------------------------------------------------------------------------------

void AskGround(Names& names) {
    std::vector<uint32_t> layers;

    for (uint32_t i = 0; i <= 40; i++) {
        layers.push_back(i);
    }

    layers.insert(layers.end(), { 255, 256, 65536, UINT32_MAX });

    for (const uint32_t count : layers) {
        for (uint8_t mix = 0; mix <= 4; mix++) {
            for (uint32_t bits = 0; bits < 1u << 4; bits++) {
                GroundKind kind;
                kind.layers = count;
                kind.mix = static_cast<GroundMix>(mix);
                kind.shadowMask = Bit(bits, 0);
                kind.reflects = Bit(bits, 1);
                kind.colourGrading = Bit(bits, 2);
                kind.prepass = Bit(bits, 3);

                ProgramPair programs;

                if (ChooseGroundPrograms(kind, programs) == GroundChoice::Chosen) {
                    names.AddWithMotion(programs, NO_BONES);
                }
            }
        }
    }
}

void AskFarGround(Names& names) {
    for (uint32_t bits = 0; bits < 1u << 2; bits++) {
        names.AddWithMotion(ChooseFarGroundPrograms({ Bit(bits, 0), Bit(bits, 1) }), NO_BONES);
    }
}

constexpr uint32_t BUILDING_BITS = 14;

BuildingKind BuildingKindOf(uint32_t shader, uint8_t blend, uint64_t bits) {
    BuildingKind kind;
    kind.shader = shader;
    kind.blend = static_cast<BuildingBlend>(blend);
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
    kind.prepass = Bit(bits, 12);
    kind.motion = Bit(bits, 13);
    return kind;
}

/// Every shader up to 299 and some far ones, against every blend and every switch.
void AskBuildings(Names& names) {
    std::vector<uint32_t> shaders;

    for (uint32_t i = 0; i < 300; i++) {
        shaders.push_back(i);
    }

    shaders.insert(shaders.end(), { 1000, 0x8000, 0x10000, UINT32_MAX });

    for (const uint32_t shader : shaders) {
        for (uint8_t blend = 0; blend < 4; blend++) {
            for (uint64_t bits = 0; bits < 1u << BUILDING_BITS; bits++) {
                ProgramPair programs;

                if (ChooseBuildingPrograms(BuildingKindOf(shader, blend, bits), programs) == BuildingChoice::Chosen) {
                    names.AddWithMotion(programs, NO_BONES);
                }
            }
        }
    }
}

constexpr uint32_t MODEL_BITS = 18;

/// The switches of a model's kind: 12 of the quality and the ways, 4 of the batch, and the two passes.
void SetModelSwitches(ModelKind& kind, uint64_t bits) {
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
    kind.quality.fogs = Bit(bits, 11);
    kind.quality.fogGrid = Bit(bits, 12);
    kind.quality.softEdges = Bit(bits, 13);
    kind.quality.reflections = Bit(bits, 14);
    kind.quality.layers = Bit(bits, 15);
    kind.prepass = Bit(bits, 16);
    kind.motion = Bit(bits, 17);
}

bool AskModel(const ModelKind& kind, Names& names, ProgramPair& programs) {
    if (ChooseModelPrograms(kind, programs) != ModelChoice::Chosen) {
        return false;
    }

    const Bones bones = kind.vertices == ModelVertices::OneBone || kind.vertices == ModelVertices::FourBones ? MODEL_BONES : NO_BONES;

    if (kind.prepass) {
        names.AddWithMotion(programs, bones);
    } else {
        names.Add(programs, bones);
    }

    return true;
}

struct ModelFiles {
    const char* vertex = nullptr;
    const char* pixel = nullptr;
    uint8_t blend = 0;

    bool operator==(const ModelFiles&) const = default;
};

struct ModelFilesHash {
    size_t operator()(const ModelFiles& files) const {
        const std::hash<const char*> hash;
        return hash(files.vertex) * 31 + hash(files.pixel) * 7 + files.blend;
    }
};

/**
 * All inputs against each other are too many (some 10^13), so three walks:
 *
 *   - every one of the 65 536 shaders, 0 to 3 and 255 textures, every blend and one past the last, with and
 *     without the layers and the reflections: all that decides the two files;
 *   - for each pair of files and blend that came out, one kind against every switch and every way to reach the place;
 *   - kinds drawn at random, every field free: nothing is held still there.
 */
void AskModels(Names& names) {
    std::unordered_set<ModelFiles, ModelFilesHash> seen;
    std::vector<ModelKind> kept;
    ProgramPair programs;

    for (uint32_t shader = 0; shader <= UINT16_MAX; shader++) {
        for (const uint8_t textures : { 0, 1, 2, 3, 255 }) {
            for (uint8_t blend = 0; blend <= 8; blend++) {
                for (uint32_t bits = 0; bits < 4; bits++) {
                    ModelKind kind;
                    kind.shader = static_cast<uint16_t>(shader);
                    kind.textureCount = textures;
                    kind.blend = static_cast<ModelBlend>(blend);
                    kind.quality.layers = Bit(bits, 0);
                    kind.quality.reflections = Bit(bits, 1);

                    if (AskModel(kind, names, programs) && seen.insert({ programs.vertex.container.data(), programs.pixel.container.data(), blend }).second) {
                        kept.push_back(kind);
                    }
                }
            }
        }
    }

    for (ModelKind kind : kept) {
        // The layers and the reflections stay those of the kind: they chose its files.
        const ModelQuality quality = kind.quality;

        for (uint8_t vertices = 0; vertices < 4; vertices++) {
            kind.vertices = static_cast<ModelVertices>(vertices);

            for (uint64_t bits = 0; bits < 1u << MODEL_BITS; bits++) {
                SetModelSwitches(kind, bits);
                kind.quality.layers = quality.layers;
                kind.quality.reflections = quality.reflections;
                AskModel(kind, names, programs);
            }
        }
    }

    Random random = { 2024 };

    for (uint32_t i = 0; i < 30'000'000; i++) {
        const uint64_t a = random.Next();
        const uint64_t b = random.Next();
        ModelKind kind;
        // Half of them among the numbers that name a shader one by one, which are few.
        kind.shader = static_cast<uint16_t>(Bit(a, 63) ? 0x8000 | (a & 0x3F) : a & 0xFFFF);
        kind.textureCount = static_cast<uint8_t>(a >> 17 & 3);
        kind.blend = static_cast<ModelBlend>(a >> 19 & 7);
        kind.vertices = static_cast<ModelVertices>(a >> 22 & 3);
        SetModelSwitches(kind, b);
        AskModel(kind, names, programs);
    }

    printf("list: models: %zu pairs of files and blend, each against %u switches and 4 ways to the place\n", kept.size(), MODEL_BITS);
}

void AskSunCasters(Names& names) {
    for (uint8_t places = 0; places < 5; places++) {
        for (uint8_t cover = 0; cover < 3; cover++) {
            for (uint32_t bits = 0; bits < 1u << 3; bits++) {
                SunCasterKind kind;
                kind.places = static_cast<SunCasterPlaces>(places);
                kind.cover = static_cast<SunCasterCover>(cover);
                kind.writesDepth = Bit(bits, 0);
                kind.inView = Bit(bits, 1);
                kind.fading = Bit(bits, 2);

                ProgramPair programs;

                if (ChooseSunCasterPrograms(kind, programs) == SunCasterChoice::Chosen) {
                    const bool bones = kind.places == SunCasterPlaces::CopiesOneBone || kind.places == SunCasterPlaces::CopiesFourBones;
                    names.AddWithMotion(programs, bones ? CASTER_BONES : NO_BONES);
                }
            }
        }
    }
}

void AskPasses(Names& names) {
    for (const uint32_t side : { 1u, 14u, 15u, 16u, 640u, 1080u, 1920u, 16384u }) {
        for (const uint32_t level : { 0u, 1u, 2u, 3u, 4u, 5u, 100u, UINT32_MAX }) {
            for (const uint32_t blurs : { 0u, 1u, 2u, 3u, 100u, UINT32_MAX }) {
                for (uint32_t bits = 0; bits < 1u << 10; bits++) {
                    PassSettings settings;
                    settings.ssao = level;
                    settings.ssaoBlur = blurs;
                    settings.shadowMaps = Bit(bits, 0) ? MAX_SHADOW_MAPS : 0;
                    settings.shadowSoft = Bit(bits, 1);
                    settings.shadowBlendCascades = Bit(bits, 2);
                    settings.shadowDepth16 = Bit(bits, 3);
                    settings.localLights = Bit(bits, 4);
                    settings.prepassGround = Bit(bits, 5);
                    settings.prepassBuildings = Bit(bits, 6);
                    settings.prepassModels = Bit(bits, 7);
                    settings.motion = Bit(bits, 8);
                    settings.depthReadLater = Bit(bits, 9);

                    std::array<OcclusionDraw, MAX_OCCLUSION_DRAWS> draws;
                    const uint32_t count = PlanOcclusion(settings, side, side * 9 / 16 + 1, draws);

                    for (uint32_t i = 0; i < count; i++) {
                        names.AddWithMotion(draws[i].programs, NO_BONES);
                    }
                }
            }
        }
    }

    names.AddWithMotion(ShadowMaskPrograms(), NO_BONES);
    names.AddWithMotion(LightImagePrograms(), NO_BONES);
}

/// The decals: shaders these programs cannot do too.
void AskDecals(Names& names) {
    for (const uint32_t shader : { 0x0000, 0x0010, 0x0011, 0x4010, 0x4014, 0x8001 }) {
        for (uint32_t blend = 0; blend <= 8; blend++) {
            for (uint32_t bits = 0; bits < 32; bits++) {
                DecalKind kind;
                kind.shader = static_cast<uint16_t>(shader);
                kind.textureCount = 2;
                kind.blend = static_cast<ModelBlend>(blend);
                kind.quality.shadows = Bit(bits, 0);
                kind.quality.occlusion = Bit(bits, 1);
                kind.quality.fullLight = Bit(bits, 2);
                kind.ways.lights = Bit(bits, 3) ? LightSource::Cells : LightSource::Screen;
                kind.unlit = Bit(bits, 4);
                ProgramPair programs;

                if (ChooseDecalPrograms(kind, programs) == DecalChoice::Chosen) {
                    names.Add(programs, NO_BONES);
                }
            }
        }
    }
}

/// The water: every setting, levels past the highest too, against what a caller has.
void AskWater(Names& names) {
    for (uint32_t bits = 0; bits < 16; bits++) {
        for (uint32_t levels = 0; levels < 6 * 6 * 5 * 5; levels++) {
            const WaterSettings settings = { levels % 6, levels / 6 % 6, levels / 36 % 5, levels / 180 % 5 };
            const WaterChoice choice = ChooseWater(settings, { Bit(bits, 0), Bit(bits, 1) }, Bit(bits, 2), Bit(bits, 3));

            if (choice.drawn) {
                names.AddWithMotion(choice.programs, NO_BONES);
            }
        }
    }
}

/// The sky: every plan of every setting, with all a frame can have.
void AskSky(Names& names) {
    for (uint32_t bits = 0; bits < 1u << 14; bits++) {
        SkySettings settings;
        settings.sky = !Bit(bits, 0);
        settings.domeOnly = Bit(bits, 1);
        settings.skyBoxes = !Bit(bits, 2);
        settings.skyCloudLOD = Bit(bits, 3) ? 0 : 3;
        settings.planets = !Bit(bits, 4);
        settings.stars = !Bit(bits, 5);

        SkyInputs inputs;
        inputs.boxCount = Bit(bits, 6) ? 2 : 0;
        inputs.boxes[0] = { Bit(bits, 7) ? 7u : 0u, 1.0f, true, Bit(bits, 8) };
        inputs.boxes[1] = { 4, 0.5f, true, false };
        inputs.planetCount = Bit(bits, 9) ? 2 : 0;
        inputs.planets[1].layered = Bit(bits, 10);
        inputs.cloudPicture = Bit(bits, 11);
        inputs.light.cloudDensity = 1.0f;
        inputs.starModel = Bit(bits, 12);
        inputs.light.stars = 1.0f;
        inputs.order = Bit(bits, 13) ? SkyOrder::AfterWorld : SkyOrder::BeforeWorld;

        SkyPlan plan;
        PlanSky(settings, inputs, plan);

        for (uint32_t step = 0; step < plan.stepCount; step++) {
            if (!plan.steps[step].programs.vertex.container.empty()) {
                names.Add(plan.steps[step].programs, NO_BONES);
            }
        }
    }
}

/// The fog: every setting against what a frame has, over three frames, so that the second and the third mix with the one before.
void AskFog(Names& names) {
    SceneFrame frame;
    frame.frame.width = 1920;
    frame.frame.height = 1080;

    const PassView view = { 1.0f, 0.6f };
    const GlobalFog global;
    FogBody body;
    body.place = { 0.0f, 0.0f, 50.0f };
    body.size = { 10.0f, 10.0f, 10.0f };
    body.density = 1.0f;

    for (const uint32_t effects : { 0u, 1u, 2u, 3u, 4u, 5u, 100u }) {
        for (uint8_t blend = 0; blend < 4; blend++) {
            for (uint32_t bits = 0; bits < 1u << 10; bits++) {
                FogSettings settings;
                settings.graphicsComputeEffects = effects;
                settings.blend = static_cast<FogBlend>(blend);
                settings.volumeFog = !Bit(bits, 0);
                settings.cullBodies = Bit(bits, 1);
                settings.bodyShadows = Bit(bits, 2);
                settings.lamps = Bit(bits, 3);
                body.flags = Bit(bits, 4) ? FOG_BODY_CUT_BY_SHADOW : 0;

                FogInputs inputs;
                inputs.bodies = { &body, Bit(bits, 5) ? 1u : 0u };
                inputs.globalFogs = { &global, Bit(bits, 6) ? 1u : 0u };
                inputs.sunMaps = Bit(bits, 7) ? 2 : 0;
                inputs.noise = Bit(bits, 8);
                inputs.lamps = Bit(bits, 9);

                FogKept kept;

                for (uint32_t i = 0; i < 3; i++) {
                    const FogPlan plan = PlanFog(settings, frame, view, {}, inputs, kept);
                    kept = plan.kept;

                    for (uint32_t step = 0; step < plan.stepCount; step++) {
                        if (!plan.steps[step].program.container.empty()) {
                            names.Add(plan.steps[step].program, NO_BONES);
                        }
                    }
                }
            }
        }
    }

    for (uint8_t filter = 0; filter < 8; filter++) {
        FogSettings settings;
        settings.screenFilter = static_cast<FogScreenFilter>(filter);
        names.AddWithMotion(FogScreenPrograms(settings), NO_BONES);
    }
}

/// The grass: every setting and way against each other, and the picture of the lamps over three frames, the last with another view.
void AskGrass(Names& names) {
    for (uint32_t bits = 0; bits < 1u << 11; bits++) {
        GrassSettings settings;
        settings.groundEffectDensity = Bit(bits, 0) ? 0 : 256;
        settings.groundEffectDist = Bit(bits, 1) ? 0.0f : 320.0f;
        settings.sunShadows = Bit(bits, 2);
        settings.lamps = Bit(bits, 3);
        settings.farDensity = Bit(bits, 4) ? 64 : 256;

        GrassWays ways;
        ways.depthTarget = Bit(bits, 5);
        ways.fogGrid = Bit(bits, 6);
        ways.bakedShadow = Bit(bits, 10);

        SceneWays scene;
        scene.shadowMaps = Bit(bits, 7);
        scene.lights = Bit(bits, 8) ? LightSource::Cells : LightSource::Screen;
        names.AddWithMotion(ChooseGrassPrograms(settings, ways, scene), NO_BONES);

        GrassLampInputs inputs;
        inputs.lampLists = Bit(bits, 9);
        SceneFrame frame;
        GrassLampKept kept;

        for (uint32_t i = 0; i < 3; i++) {
            frame.frame.groundToView.m[12] = i == 2 ? 5.0f : 0.0f;
            const GrassLampPlan plan = PlanGrassLamps(settings, frame, {}, inputs, kept);
            kept = plan.kept;

            for (uint32_t draw = 0; draw < plan.drawCount; draw++) {
                names.AddWithMotion(plan.draws[draw].programs, NO_BONES);
            }
        }
    }
}

/// The smoothing of the edges: every setting, past its bounds too, on several sizes.
void AskSmoothing(Names& names) {
    for (uint32_t mode = 0; mode < 8; mode++) {
        for (uint32_t quality = 0; quality < 6; quality++) {
            for (uint32_t bits = 0; bits < 1u << 3; bits++) {
                const SmoothingSettings settings = { mode, quality, Bit(bits, 0), Bit(bits, 1) };
                const SmoothingPlan plan = Bit(bits, 2) ? PlanSmoothing(settings, 1, 1) : PlanSmoothing(settings, 2560, 1440);

                for (uint32_t i = 0; i < plan.stepCount; i++) {
                    if (!plan.steps[i].program.container.empty()) {
                        names.Add(plan.steps[i].program, NO_BONES);
                    }
                }
            }
        }
    }
}

/// The particles that bend: every setting, past its bounds too, against what a caller has.
void AskBending(Names& names) {
    for (uint32_t bits = 0; bits < 1u << 6; bits++) {
        const BendChoice choice = ChooseBending({ bits >> 3 }, { Bit(bits, 0), Bit(bits, 1), Bit(bits, 2) });

        if (choice.drawn) {
            names.AddWithMotion(choice.heights, NO_BONES);
            names.AddWithMotion(choice.apply, NO_BONES);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The names against the list
// ---------------------------------------------------------------------------------------------------------------

constexpr RecordForm FORMS[] = { RecordForm::Single, RecordForm::Numbered, RecordForm::NumberedByDraw };

/// A program of another stage than vertex and pixel is refused with a record numbered by draw.
RecordForm FormFor(const ListChoices& choices, Stage stage) {
    return stage != Stage::Vertex && stage != Stage::Pixel && choices.form == RecordForm::NumberedByDraw ? RecordForm::Numbered : choices.form;
}

TranslateOptions OptionsFor(const ListChoices& choices, Stage stage, uint32_t bones) {
    TranslateOptions options;
    options.form = FormFor(choices, stage);
    options.bonesApart = choices.bonesApart && bones != NO_BONES;
    options.sunCaster = choices.bonesApart && bones == CASTER_BONES;
    return options;
}

std::string Text(const ContainerUse& use) {
    return std::string(use.container) + " " + StageName(use.stage) + (use.options.bonesApart ? use.options.sunCaster ? " bones of a caster" : " bones" : "");
}

using Line = std::tuple<std::string, Stage, uint32_t>;

void CheckAgainst(const Names& names, const ListChoices& choices, bool print) {
    const std::span<const ContainerUse> uses = ListContainers(choices);

    Expect(!uses.empty(), "the list holds something");
    Expect(ListContainers(choices).data() == uses.data() && ListContainers(choices).size() == uses.size(), "the list stays where it is");

    // No line twice, and without the bones apart no file twice.
    std::set<Line> lines;
    std::set<std::pair<std::string, Stage>> files;

    for (const ContainerUse& use : uses) {
        Expect(lines.insert({ Lower(use.container), use.stage, use.options.Key() }).second, "no file comes twice with the same options", Text(use));
        const bool again = !files.insert({ Lower(use.container), use.stage }).second;
        Expect(!again || choices.bonesApart, "no file comes twice when no option differs", Text(use));
        Expect(use.options.form == FormFor(choices, use.stage) && (choices.bonesApart || !use.options.bonesApart) && (use.options.bonesApart || !use.options.sunCaster), "the options of a line are the choices and what it needs", Text(use));
        Expect(!use.options.bonesApart || use.stage == Stage::Vertex, "only vertex programs read bones apart", Text(use));
    }

    // Every name a function gave: its file is in the list with the options of its kind, and a draw is told the same.
    std::set<Line> given;

    for (const auto& [name, bones] : names.all) {
        Expect(std::has_single_bit(bones), "a program has the same bones for every kind that takes it", Text(name));

        const TranslateOptions wanted = OptionsFor(choices, name.stage, bones);
        const Line line = { name.container, name.stage, wanted.Key() };
        TranslateOptions told;
        Expect(OptionsOf(choices, { name.container, name.entry, name.stage }, told) && told == wanted, "a draw is given the options of its program", Text(name));
        Expect(lines.count(line) != 0, "the file of a name is in the list with the options of its kind", Text(name));
        given.insert(line);
    }

    // Every line: given by some input.
    for (const ContainerUse& use : uses) {
        Expect(given.count({ Lower(use.container), use.stage, use.options.Key() }) != 0, "a line of the list is given by some input", Text(use));

        // What a caller that goes over the files is told: the lines of the file, in the order of the list.
        std::array<TranslateOptions, MAX_OPTIONS_OF_A_CONTAINER> options;
        const uint32_t count = ListOptions(choices, Lower(use.container), use.stage, options);
        std::vector<TranslateOptions> wanted;

        for (const ContainerUse& other : uses) {
            if (other.stage == use.stage && Lower(other.container) == Lower(use.container)) {
                wanted.push_back(other.options);
            }
        }

        Expect(wanted.size() <= MAX_OPTIONS_OF_A_CONTAINER && count == wanted.size() && std::equal(wanted.begin(), wanted.end(), options.begin()), "the options of a file are those of its lines", Text(use));
        Expect(ContainerOptions(choices, Lower(use.container), use.stage) == wanted && ContainerOptions(choices, use.container, use.stage) == wanted, "every set of options of a file is one of its lines, and every line one of them", Text(use));
        Expect(std::set<uint32_t>{ wanted.empty() ? 0 : wanted.front().Key(), wanted.empty() ? 0 : wanted.back().Key() }.size() == wanted.size(), "no set of options comes twice for a file", Text(use));
    }

    Expect(given.size() == lines.size(), "the list has as many lines as the functions give");

    if (print) {
        printf("list: bones %s: %zu lines for %zu files; the functions gave %zu names\n", choices.bonesApart ? "apart" : "in their block", uses.size(), files.size(), names.all.size());
    }
}

/// Lamps of the grass at another binding: one line of the list has other options, and a draw and a file are told the same.
void CheckGrassLamps() {
    const ListChoices choices = { RecordForm::NumberedByDraw, true, 22 };
    const std::span<const ContainerUse> usual = ListContainers({ RecordForm::NumberedByDraw, true });
    const std::span<const ContainerUse> moved = ListContainers(choices);
    uint32_t different = 0;
    Expect(moved.size() == usual.size() && ListContainers(choices).data() == moved.data() && moved.data() != usual.data(), "the lamps of the grass elsewhere: a list of its own, as long");

    for (size_t i = 0; i < std::min(moved.size(), usual.size()); i++) {
        if (moved[i] == usual[i]) {
            continue;
        }

        different++;
        ContainerUse back = moved[i];
        back.options.buffersFirstBinding = BUFFERS_FIRST_BINDING;
        Expect(back == usual[i] && moved[i].container == "TerrainLightMap" && moved[i].stage == Stage::Pixel && moved[i].options.buffersFirstBinding == 20
            && moved[i].options.Key() != usual[i].options.Key(), "only the buffers of the second step of the lamps are elsewhere", Text(moved[i]));
    }

    Expect(different == 1, "the lamps of the grass elsewhere change one line");

    TranslateOptions options;
    std::array<TranslateOptions, MAX_OPTIONS_OF_A_CONTAINER> several;
    Expect(OptionsOf(choices, { "TerrainLightMap", 0, Stage::Pixel }, options) && options.buffersFirstBinding == 20, "the draw of the lamps is told where its buffers are");
    Expect(ListOptions(choices, "terrainlightmap", Stage::Pixel, several) == 1 && several[0] == options, "the file of the lamps is told where its buffers are");
}

void CheckStrangers() {
    const ListChoices choices = { RecordForm::NumberedByDraw, true };
    const std::span<const ContainerUse> uses = ListContainers(choices);
    std::array<TranslateOptions, MAX_OPTIONS_OF_A_CONTAINER> several;
    TranslateOptions options;
    options.bonesApart = true;

    Expect(!OptionsOf(choices, { "no such file", 0, Stage::Pixel }, options) && options == TranslateOptions(), "a name that no function gives has the choices alone");
    Expect(ListOptions(choices, "no such file", Stage::Vertex, several) == 1 && several[0] == TranslateOptions(), "a file that is not listed has the choices alone");
    Expect(ListOptions(choices, "no such file", Stage::Compute, several) == 1 && several[0] == TranslateOptions{ RecordForm::Numbered }, "a file of another stage is not numbered by draw");
    Expect(ListOptions({ RecordForm::Single, true }, "no such file", Stage::Compute, several) == 1 && several[0] == TranslateOptions{ RecordForm::Single }, "a file of another stage keeps any other form");
    Expect(ContainerOptions(choices, "no such file", Stage::Vertex) == std::vector{ TranslateOptions() }, "every set of a file that is not listed is the choices alone");
    Expect(ContainerOptions(choices, "no such file", Stage::Compute) == std::vector{ TranslateOptions{ RecordForm::Numbered } }, "and for another stage, not numbered by draw");

    if (uses.empty()) {
        return;
    }

    // A name of the list in the other stage, and an entry no function gives.
    const Stage other = uses[0].stage == Stage::Vertex ? Stage::Compute : Stage::Geometry;
    Expect(ListOptions(choices, uses[0].container, other, several) == 1 && several[0] == TranslateOptions{ RecordForm::Numbered }, "a listed name in another stage is another file");
    Expect(!OptionsOf(choices, { uses[0].container, 4'000'000, uses[0].stage }, options), "an entry that no function gives is no name of the library");

    ListChoices noForm;
    noForm.form = static_cast<RecordForm>(77);
    Expect(ListContainers(noForm).empty(), "a form that is none has no list");

    // The same list from several threads at once.
    std::array<std::thread, 8> threads;
    std::atomic<uint32_t> different = 0;

    for (std::thread& thread : threads) {
        thread = std::thread([&] {
            for (const RecordForm form : FORMS) {
                for (const bool bonesApart : { false, true }) {
                    const ListChoices asked = { form, bonesApart };
                    different += ListContainers(asked).data() != ListContainers(asked).data();
                }
            }

            different += ListContainers(choices).data() != uses.data();
        });
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    Expect(different == 0, "the list is the same from every thread");
}

// ---------------------------------------------------------------------------------------------------------------
// The list when the program ends
// ---------------------------------------------------------------------------------------------------------------

size_t g_linesBefore = 0;
size_t g_lettersBefore = 0;

size_t LettersOf(std::span<const ContainerUse> uses) {
    size_t letters = 0;

    for (const ContainerUse& use : uses) {
        letters += Lower(use.container).size() + use.options.Key();
    }

    return letters;
}

/// Run when the program ends, after what was made later than its registration is destroyed: a thread left behind reads the
/// list as late as this. Each step is announced first, so that a fault says where it is.
void ReadListAtTheEnd() {
    const auto say = [](const char* what) {
        fprintf(stderr, "list at the end: %s\n", what);
        fflush(stderr);
    };

    const ListChoices choices = { RecordForm::NumberedByDraw, true };
    say("asking for the list");
    const std::span<const ContainerUse> uses = ListContainers(choices);
    say("reading its lines");
    const size_t letters = LettersOf(uses);
    say("asking for the options of a draw");
    TranslateOptions options;
    const bool named = OptionsOf(choices, ShadowMaskPrograms().pixel, options);
    say("asking for the options of a file");
    std::array<TranslateOptions, MAX_OPTIONS_OF_A_CONTAINER> several;
    const uint32_t count = ListOptions(choices, "shadowmap", Stage::Vertex, several);

    if (uses.size() != g_linesBefore || letters != g_lettersBefore || !named || count != 2) {
        say("wrong: not what it held before");
        std::_Exit(1);
    }

    say("the same as before");
}

// ---------------------------------------------------------------------------------------------------------------
// With a player's files
// ---------------------------------------------------------------------------------------------------------------

struct File {
    std::string name;
    Bytes bytes;
    Container container;
    bool listed = false;
};

struct Job {
    size_t file = 0;
    uint32_t entry = 0;
    TranslateOptions options;
    /// What a draw with the bones apart would ask of a program that is listed without: it must read none.
    TranslateOptions withBones;
};

struct Done {
    bool translated = false;
    bool valid = true;
    Stage stage = Stage::Unknown;
    bool readsBonesApart = false;
    bool readsBonesWhenAsked = false;
    uint64_t bytes = 0;
    double ms = 0.0;
    std::string reason;
};

std::vector<Done> Run(const std::vector<File>& files, const std::vector<Job>& jobs, unsigned threads, const std::string* validatorDll, double& wallMs) {
    std::vector<Done> done(jobs.size());
    std::atomic<size_t> next = 0;
    const auto start = std::chrono::steady_clock::now();

    const auto work = [&] {
        const std::unique_ptr<Validator> validator = validatorDll ? std::make_unique<Validator>(*validatorDll) : nullptr;
        std::vector<std::byte> program;

        for (size_t i = next++; i < jobs.size(); i = next++) {
            const Job& job = jobs[i];
            Done& one = done[i];
            Translation translation;

            if (!files[job.file].container.Program(job.entry, program, &one.reason)) {
                continue;
            }

            // The translation alone: not the reading of the file.
            const auto from = std::chrono::steady_clock::now();
            one.translated = Translate(program, job.options, translation, &one.reason);
            one.ms = Milliseconds(from);
            one.stage = translation.stage;
            one.readsBonesApart = translation.readsBonesApart;
            one.bytes = translation.spirv.size() * sizeof(uint32_t);

            if (!one.translated || !validator) {
                continue;
            }

            one.valid = validator->Available() && validator->Validate(translation.spirv, one.reason);

            if (!(job.withBones == job.options)) {
                Translation other;
                one.readsBonesWhenAsked = !Translate(program, job.withBones, other, nullptr) || other.readsBonesApart || other.spirv != translation.spirv;
            }
        }
    };

    std::vector<std::thread> pool;

    for (unsigned i = 0; i < threads; i++) {
        pool.emplace_back(work);
    }

    for (std::thread& thread : pool) {
        thread.join();
    }

    wallMs = Milliseconds(start);
    return done;
}

/// The names the functions give: each is in the folder, translates with the options a draw is told, and is valid.
void CheckNamesInFolder(const std::vector<File>& files, const ListChoices& choices, const std::string& validatorDll, unsigned threads) {
    const std::span<const ContainerUse> uses = ListContainers(choices);
    const auto fileOf = [&](const std::string& name, Stage stage) {
        const auto file = std::ranges::find_if(files, [&](const File& one) { return one.name == name && one.container.ProgramStage() == stage; });
        return file == files.end() ? SIZE_MAX : static_cast<size_t>(file - files.begin());
    };

    for (const ContainerUse& use : uses) {
        Expect(fileOf(Lower(use.container), use.stage) != SIZE_MAX, "the folder has every file of the list", Text(use));
    }

    std::vector<Job> jobs;
    std::vector<Name> jobNames;
    std::set<std::tuple<size_t, std::array<std::byte, 16>, uint32_t>> seen;

    for (const auto& [name, bones] : g_names.all) {
        const size_t file = fileOf(name.container, name.stage);

        if (file == SIZE_MAX) {
            continue;
        }

        const Container& container = files[file].container;
        Expect(container.Present(name.entry), "a name that a function gives is a program of its file", Text(name));

        Job job = { file, name.entry, {}, {} };
        OptionsOf(choices, { name.container, name.entry, name.stage }, job.options);
        job.withBones = job.options;

        for (const ContainerUse& use : uses) {
            if (use.stage == name.stage && use.options.bonesApart && Lower(use.container) == name.container) {
                job.withBones = use.options;
            }
        }

        if (container.Present(name.entry) && seen.insert({ file, container.Identity(name.entry), job.options.Key() }).second) {
            jobs.push_back(job);
            jobNames.push_back(name);
        }
    }

    double wallMs = 0.0;
    const std::vector<Done> done = Run(files, jobs, threads, &validatorDll, wallMs);
    uint64_t bytes = 0;

    for (size_t i = 0; i < done.size(); i++) {
        const Done& one = done[i];
        const std::string of = Text(jobNames[i]);

        Expect(one.translated, "a program that a function names translates with the options a draw is told", of + ": " + one.reason);

        if (!one.translated) {
            continue;
        }

        bytes += one.bytes;
        Expect(one.valid, "a program that a function names is valid", of + ": " + one.reason);
        Expect(one.stage == jobNames[i].stage, "a program is of the stage of its name", of);
        Expect(one.readsBonesApart == jobs[i].options.bonesApart, "a program reads its bones apart when its options say so, and only then", of);
        Expect(!one.readsBonesWhenAsked, "a program told plain options has no bones to read apart", of);
    }

    printf("list: bones %s: %zu names are %zu different programs of the folder, %.1f MiB of SPIR-V, all translated and validated\n", choices.bonesApart ? "apart" : "in their block",
        g_names.all.size(), jobs.size(), static_cast<double>(bytes) / 1048576.0);
}

/// What a client does at its first start: every program of every file, with each set of options of its file. Timed.
void TranslateFolder(const std::vector<File>& files, const ListChoices& choices, unsigned threads) {
    std::vector<Job> jobs;
    std::vector<bool> special;
    size_t entries = 0;
    size_t programs = 0;
    size_t listedFiles = 0;

    for (size_t f = 0; f < files.size(); f++) {
        const Container& container = files[f].container;
        std::array<TranslateOptions, MAX_OPTIONS_OF_A_CONTAINER> options;
        const uint32_t count = ListOptions(choices, files[f].name, container.ProgramStage(), options);
        std::set<std::array<std::byte, 16>> seen;

        entries += container.EntryCount();
        listedFiles += files[f].listed;

        for (uint32_t entry = 0; entry < container.EntryCount(); entry++) {
            if (!container.Present(entry) || !seen.insert(container.Identity(entry)).second) {
                continue;
            }

            programs++;

            for (uint32_t i = 0; i < count; i++) {
                jobs.push_back({ f, entry, options[i], options[i] });
                special.push_back(options[i].bonesApart);
            }
        }
    }

    double wallMs = 0.0;
    const std::vector<Done> done = Run(files, jobs, threads, nullptr, wallMs);
    uint64_t bytes = 0;
    double ms = 0.0;
    size_t refused = 0;
    size_t refusedListed = 0;
    size_t refusedSpecial = 0;
    size_t specials = 0;
    size_t listed = 0;

    for (size_t i = 0; i < done.size(); i++) {
        bytes += done[i].bytes;
        ms += done[i].ms;
        refused += !done[i].translated;
        listed += files[jobs[i].file].listed;
        specials += special[i];
        refusedListed += !done[i].translated && files[jobs[i].file].listed && !special[i];
        refusedSpecial += !done[i].translated && special[i];
    }

    printf("list: the whole folder, bones %s: %zu files (%zu of the list), %zu entries, %zu different programs, %zu translations (%zu of the list, %zu with the bones apart)\n",
        choices.bonesApart ? "apart" : "in their block", files.size(), listedFiles, entries, programs, jobs.size(), listed, specials);
    printf("list:   refused: %zu (%zu plain of the list, %zu with the bones apart); %.1f MiB of SPIR-V\n", refused, refusedListed, refusedSpecial, static_cast<double>(bytes) / 1048576.0);
    printf("list:   translation alone, no validation: %.0f ms on %u threads; %.2f ms a translation on its thread, %.0f ms summed\n", wallMs, threads, ms / static_cast<double>(std::max<size_t>(jobs.size(), 1)), ms);
}

} // namespace

uint32_t RunListChecks() {
    g_failures = 0;
    g_printed.clear();

    // Registered before the list is made: it runs after everything made since is destroyed.
    static const int registered = std::atexit(ReadListAtTheEnd);
    Expect(registered == 0, "the reader of the end is registered");

    // The first call asks every function that chooses; the others find the answer.
    auto start = std::chrono::steady_clock::now();
    const std::span<const ContainerUse> first = ListContainers({});
    const double firstMs = Milliseconds(start);
    printf("list: the first call takes %.2f ms for %zu lines\n", firstMs, first.size());

    start = std::chrono::steady_clock::now();
    g_names = {};
    AskGround(g_names);
    AskFarGround(g_names);
    AskBuildings(g_names);
    AskModels(g_names);
    AskSunCasters(g_names);
    AskPasses(g_names);
    AskFog(g_names);
    AskSky(g_names);
    AskGrass(g_names);
    AskDecals(g_names);
    AskWater(g_names);
    AskSmoothing(g_names);
    AskBending(g_names);
    printf("list: %.0f million programs asked of the functions that choose, in %.0f ms\n", static_cast<double>(g_names.asked) / 1e6, Milliseconds(start));

    for (const RecordForm form : FORMS) {
        for (const bool bonesApart : { false, true }) {
            CheckAgainst(g_names, { form, bonesApart }, form == RecordForm::NumberedByDraw);
        }
    }

    CheckGrassLamps();
    CheckStrangers();
    g_linesBefore = ListContainers({ RecordForm::NumberedByDraw, true }).size();
    g_lettersBefore = LettersOf(ListContainers({ RecordForm::NumberedByDraw, true }));
    return g_failures;
}

uint32_t RunListFolderChecks(const std::filesystem::path& folder, const std::string& validatorDll, unsigned threads) {
    g_failures = 0;
    g_printed.clear();

    std::set<std::string> listed;

    for (const ContainerUse& use : ListContainers({})) {
        listed.insert(Lower(use.container));
    }

    std::vector<fs::path> paths;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        if (entry.is_regular_file() && entry.path().extension() == ".bls") {
            paths.push_back(entry.path());
        }
    }

    std::sort(paths.begin(), paths.end());
    std::vector<File> files(paths.size());

    for (size_t i = 0; i < paths.size(); i++) {
        files[i].name = Lower(paths[i].stem().string());
        files[i].bytes = ReadFile(paths[i]);
        files[i].container.Open(files[i].bytes, nullptr);
    }

    for (File& file : files) {
        file.listed = listed.count(file.name) != 0 && std::ranges::any_of(ListContainers({}), [&](const ContainerUse& use) { return use.stage == file.container.ProgramStage() && Lower(use.container) == file.name; });
    }

    if (g_names.all.empty()) {
        Expect(false, "the checks without a folder ran first");
        return g_failures;
    }

    // The checks on every thread of the machine; only the timed run takes the number that was asked.
    const unsigned all = std::max(1u, std::thread::hardware_concurrency());
    CheckNamesInFolder(files, { RecordForm::NumberedByDraw, false }, validatorDll, all);
    CheckNamesInFolder(files, { RecordForm::NumberedByDraw, true }, validatorDll, all);
    TranslateFolder(files, { RecordForm::NumberedByDraw, true }, threads);
    return g_failures;
}

} // namespace ModernProgramsTest
