// The checks of the passes over the screen that need no file and no graphics device: the pictures by setting, the order of
// the draws of the occlusion, the places of what the blocks hold, written here a second time as rows, and the records.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Passes.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Blocks.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: passes: %s\n", what);
    }
}

void ExpectOf(bool right, const char* what, uint32_t of) {
    if (!right) {
        g_failures++;
        printf("wrong: passes: %s (%u)\n", what, of);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint64_t UNREAD = 0x1000;

/// Fills memory of the right size with a guard behind it, then memory one byte short, which must stay as it was.
template <typename Fill>
Bytes Filled(size_t size, const Fill& fill, const char* what) {
    constexpr size_t GUARD = 32;
    Bytes bytes(size + GUARD, UNTOUCHED);
    Expect(fill(std::span<std::byte>(bytes.data(), size)), what);
    Expect(std::all_of(bytes.begin() + static_cast<ptrdiff_t>(size), bytes.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a fill wrote past its size");

    Bytes small(size, UNTOUCHED);
    Expect(!fill(std::span<std::byte>(small.data(), size - 1)), "a fill refuses memory that is too small");
    Expect(std::all_of(small.begin(), small.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a refused fill writes nothing");

    bytes.resize(size);
    return bytes;
}

PassSettings AllOff() {
    PassSettings settings;
    settings.ssao = 0;
    settings.shadowMaps = 0;
    settings.localLights = false;
    return settings;
}

std::set<Picture> Made(const PassSettings& settings, uint32_t width, uint32_t height) {
    std::array<PictureDescription, PICTURES> pictures;
    const uint32_t count = DescribePictures(settings, width, height, pictures);
    std::set<Picture> made;

    for (uint32_t i = 0; i < count; i++) {
        made.insert(pictures[i].picture);
    }

    return made;
}

void CheckPictures() {
    std::array<PictureDescription, PICTURES> pictures;

    Expect(!NeedsPrepass(AllOff()) && !NeedsShadowMask(AllOff()), "nothing is needed with everything off");
    Expect(DescribePictures(AllOff(), 1920, 1080, pictures) == 0 && PictureBytes(AllOff(), 1920, 1080) == 0, "no picture with everything off");

    // The defaults: all but the motion.
    const PassSettings best;
    const uint32_t count = DescribePictures(best, 1920, 1080, pictures);
    Expect(count == PICTURES - 1, "the defaults make every picture but the motion");
    Expect(DescribePictures(best, 1920, 1080, std::span(pictures).first(PICTURES - 1)) == 0, "no picture without room for all");
    Expect(DescribePictures(best, 0, 1080, pictures) == 0 && DescribePictures(best, 1920, 0, pictures) == 0, "no picture for a screen without a size");

    std::map<Picture, PictureDescription> by;

    for (uint32_t i = 0; i < count; i++) {
        Expect(i == 0 || pictures[i - 1].picture < pictures[i].picture, "the pictures come in their order");
        by[pictures[i].picture] = pictures[i];
    }

    const uint64_t screen = 1920ull * 1080;
    const uint64_t half = 960ull * 540;
    const uint64_t halfLevels = half + 480 * 270 + 240 * 135 + 120 * 67;
    Expect(by[Picture::LinearDepth].bytes == screen * 4 && by[Picture::LinearDepth].format == PictureFormat::R32Float, "the linear depth");
    Expect(by[Picture::LinearDepth].neutral[0] == 6000.0f && by[Picture::LinearDepth].hasNeutral, "the linear depth of nothing");
    Expect(by[Picture::LinearDepth].writer == PASS_PREPASS && by[Picture::LinearDepth].readers == (PASS_OCCLUSION | PASS_SHADOW_MASK | PASS_LIGHT_IMAGE | PASS_LATER),
        "who reads the linear depth");
    Expect(by[Picture::Normals].bytes == screen * 4 && by[Picture::Normals].neutral == std::array<float, 4>{ 0.5f, 0.5f, 0.0f, 0.0f }, "the normals");
    Expect(by[Picture::HalfDepth2].bytes == halfLevels * 2 && by[Picture::HalfDepth2].levels == 4 && by[Picture::HalfDepth2].width == 960 && !by[Picture::HalfDepth2].hasNeutral,
        "a half depth and its levels");
    Expect(by[Picture::OcclusionWorkB].bytes == half * 2 && by[Picture::OcclusionLayers].bytes == half * 2 * 4 && by[Picture::OcclusionLayers].layers == 4, "the work pictures");
    Expect(by[Picture::OcclusionImportanceA].width == 480 && by[Picture::OcclusionImportanceA].height == 270 && by[Picture::OcclusionImportanceA].bytes == 480 * 270, "the importance");
    Expect(by[Picture::Occlusion].bytes == screen && by[Picture::Occlusion].neutral[0] == 1.0f && by[Picture::Occlusion].readers == PASS_SHADOW_MASK, "the occlusion");
    Expect(by[Picture::ShadowMask].bytes == screen * 4 && by[Picture::ShadowMask].neutral == std::array<float, 4>{ 1.0f, 1.0f, 1.0f, 1.0f } && by[Picture::ShadowMask].readers == PASS_COLOURS,
        "the mask");
    Expect(by[Picture::LightImage].bytes == screen * 8 && by[Picture::LightImage].neutral[0] == 0.0f && by[Picture::LightImage].writer == PASS_LIGHT_IMAGE, "the light image");

    uint64_t sum = 0;

    for (uint32_t i = 0; i < count; i++) {
        sum += pictures[i].bytes;
    }

    Expect(PictureBytes(best, 1920, 1080) == sum && sum == screen * 21 + halfLevels * 8 + half * 12 + 2 * 480 * 270, "the bytes of all pictures");

    // Sizes that are odd round up, level after level down.
    DescribePictures(best, 1281, 721, pictures);

    for (const PictureDescription& picture : pictures) {
        if (picture.picture == Picture::HalfDepth0) {
            Expect(picture.width == 641 && picture.height == 361 && picture.bytes == 2ull * (641 * 361 + 320 * 180 + 160 * 90 + 80 * 45), "the half of an odd size");
        } else if (picture.picture == Picture::OcclusionImportanceB) {
            Expect(picture.width == 321 && picture.height == 181, "the quarter of an odd size");
        }
    }

    Expect(ScaledSize(1, PictureScale::Quarter) == 1 && ScaledSize(5, PictureScale::Half) == 3 && ScaledSize(5, PictureScale::Quarter) == 2, "sizes round up");

    // Each setting alone.
    PassSettings settings = AllOff();
    settings.localLights = true;
    Expect(Made(settings, 64, 64) == std::set<Picture>{ Picture::LinearDepth, Picture::Normals, Picture::LightImage }, "the pictures of the local lights alone");
    settings.lightFormat = LightImageFormat::Packed;
    Expect(PictureBytes(settings, 64, 64) == 64 * 64 * 12 && DescribePicture(Picture::LightImage, settings).format == PictureFormat::B10G11R11Float, "the packed light image");

    settings = AllOff();
    settings.shadowMaps = 1;
    Expect(Made(settings, 64, 64) == std::set<Picture>{ Picture::LinearDepth, Picture::Normals, Picture::ShadowMask }, "the pictures of the shadow alone");
    settings.motion = true;
    Expect(Made(settings, 64, 64).count(Picture::Motion) == 1, "the motion with its switch");
    Expect(Made([] { PassSettings off = AllOff(); off.motion = true; return off; }(), 64, 64).empty(), "no motion without a prepass");

    settings = AllOff();
    settings.ssao = 1;
    settings.ssaoBlur = 0;
    Expect(Made(settings, 64, 64) == std::set<Picture>{ Picture::LinearDepth, Picture::Normals, Picture::HalfDepth0, Picture::HalfDepth1, Picture::HalfDepth2, Picture::HalfDepth3,
               Picture::OcclusionLayers, Picture::Occlusion, Picture::ShadowMask },
        "the pictures of the cheapest occlusion");
    settings.ssaoBlur = 1;
    Expect(Made(settings, 64, 64).count(Picture::OcclusionWorkA) == 1 && Made(settings, 64, 64).count(Picture::OcclusionWorkB) == 0, "one work picture for one smoothing");
    settings.ssaoBlur = 7;
    Expect(Made(settings, 64, 64).count(Picture::OcclusionWorkB) == 1 && Made(settings, 64, 64).count(Picture::OcclusionImportanceA) == 0, "two work pictures at most");
    settings.ssao = 9;
    settings.ssaoBlur = 0;
    Expect(Made(settings, 64, 64).count(Picture::OcclusionImportanceB) == 1 && Made(settings, 64, 64).count(Picture::OcclusionWorkA) == 1, "a level past the last is the last");

    // The switches of the kinds change no picture.
    settings = PassSettings();
    settings.prepassGround = settings.prepassBuildings = settings.prepassModels = false;
    Expect(PictureBytes(settings, 640, 480) == PictureBytes(PassSettings(), 640, 480), "a kind left out frees no picture");
}

ModelKind ModelKindOf(uint16_t shader, ModelBlend blend, ModelVertices vertices) {
    ModelMaterial material;
    material.shader = shader;
    material.textureCount = 1;
    material.blend = blend;
    ModelKind kind = MakeModelKind(material, vertices, {}, {});
    kind.prepass = true;
    return kind;
}

void CheckPrepassChoice() {
    ProgramPair programs;
    ProgramPair motion;

    GroundKind ground;
    ground.prepass = true;
    ground.layers = 7;
    Expect(ChooseGroundPrograms(ground, programs) == GroundChoice::Chosen && programs.vertex == ProgramName{ "prepassterrain", 0, Stage::Vertex } && programs.pixel == ProgramName{ "prepassterrain", 0, Stage::Pixel },
        "the prepass of the ground");
    Expect(NameMotionPrograms(programs, motion) && motion.vertex.entry == 1 && motion.pixel.entry == 1 && motion.pixel.container == "prepassterrain", "the motion of the ground is named");
    ground.reflects = true;
    Expect(ChooseGroundPrograms(ground, programs) == GroundChoice::Reflection && programs == ProgramPair(), "a chunk whose colours are refused has no prepass");

    constexpr std::pair<ModelVertices, uint32_t> VERTICES[] = { { ModelVertices::Still, 4 }, { ModelVertices::OneBone, 12 }, { ModelVertices::FourBones, 20 }, { ModelVertices::InView, 76 } };

    for (const auto& [vertices, entry] : VERTICES) {
        ModelKind kind = ModelKindOf(0x0000, ModelBlend::Opaque, vertices);
        ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex == ProgramName{ "prepassmodel2", entry, Stage::Vertex } && programs.pixel == ProgramName{ "prepassmodel2", 0, Stage::Pixel },
            "the prepass of an opaque model", entry);
        ExpectOf(NameMotionPrograms(programs, motion) && motion.vertex.entry == entry + 1 && motion.pixel.entry == 1, "the motion of a model is named", entry);

        // What is cut out takes the programs of its colours, the vertex one as it is.
        kind = ModelKindOf(0x0010, ModelBlend::CutOut, vertices);
        ProgramPair colours;
        ModelKind coloured = kind;
        coloured.prepass = false;
        Expect(ChooseModelPrograms(coloured, colours) == ModelChoice::Chosen, "the colours of a cut out model");
        ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex == colours.vertex && programs.pixel == ProgramName{ colours.pixel.container, 784, Stage::Pixel },
            "the prepass of a cut out model", entry);
        ExpectOf(!NameMotionPrograms(programs, motion) && motion == ProgramPair(), "no motion is known for what is cut out", entry);
    }

    // The quality that takes a layer away takes it away in the prepass too.
    ModelMaterial two;
    two.shader = 0x0011;
    two.textureCount = 2;
    two.blend = ModelBlend::CutOut;
    ModelQuality lessened;
    lessened.layers = false;
    ModelKind kind = MakeModelKind(two, ModelVertices::OneBone, lessened, {});
    ProgramPair colours;
    Expect(ChooseModelPrograms(kind, colours) == ModelChoice::Chosen, "the colours of a lessened model");
    kind.prepass = true;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.pixel.container == colours.pixel.container && programs.vertex == colours.vertex, "the prepass follows the quality of the colours");

    for (const ModelBlend blend : { ModelBlend::Blended, ModelBlend::AddedWhole, ModelBlend::Added, ModelBlend::Multiplied, ModelBlend::MultipliedTwice, ModelBlend::AddedOver }) {
        Expect(ChooseModelPrograms(ModelKindOf(0x0010, blend, ModelVertices::OneBone), programs) == ModelChoice::UnwrittenPrepass && programs == ProgramPair(), "no prepass of a blended model");
    }

    kind = ModelKindOf(0x0000, ModelBlend::Opaque, ModelVertices::OneBone);
    kind.writesDepth = false;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::UnwrittenPrepass && programs == ProgramPair(), "no prepass of a model that writes no depth");
    kind.writesDepth = true;
    kind.motion = true;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Motion && programs == ProgramPair(), "the motion is not chosen");
    kind = ModelKindOf(0x0000, ModelBlend::Opaque, ModelVertices::OneBone);
    kind.textureCount = 0;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Textures, "a model that is refused has no prepass");

    BuildingKind building;
    building.prepass = true;
    Expect(ChooseBuildingPrograms(building, programs) == BuildingChoice::Chosen && NameMotionPrograms(programs, motion) && motion.vertex == ProgramName{ "prepassmapobj", 5, Stage::Vertex } && motion.pixel.entry == 1,
        "the motion of a building is named");
    building.blend = BuildingBlend::CutOut;
    Expect(ChooseBuildingPrograms(building, programs) == BuildingChoice::Chosen && !NameMotionPrograms(programs, motion), "no motion is known for a cut out building");
}

// ---------------------------------------------------------------------------------------------------------------
// With a player's files
// ---------------------------------------------------------------------------------------------------------------

constexpr uint32_t NO_ENTRY = UINT32_MAX;

struct Wanted {
    ProgramName program;
    /// What it may read, as Reads::places has it; and what it must read.
    std::set<uint32_t> may;
    std::set<uint32_t> must;
    /// The bindings of buffers it may name beyond those of the layout.
    bool count = false;
    const char* what = "";
    /// An entry of the same file whose reads bound those of this one, instead of may.
    uint32_t within = NO_ENTRY;
};

bool IsWithin(const std::set<uint32_t>& part, const std::set<uint32_t>& whole) {
    return std::includes(whole.begin(), whole.end(), part.begin(), part.end());
}

bool SameName(std::string_view a, const std::string& b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

} // namespace

uint32_t RunPassChecks() {
    g_failures = 0;
    CheckPictures();
    CheckPrepassChoice();
    return g_failures;
}

uint32_t RunPassFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    std::vector<Wanted> wanted;
    const auto with = [](std::set<uint32_t> a, const std::set<uint32_t>& b) { a.insert(b.begin(), b.end()); return a; };

    // The prepass of the ground: the two blocks of its vertex stage and three locations; its pixels read nothing.
    {
        GroundKind kind;
        kind.prepass = true;
        ProgramPair programs;
        ChooseGroundPrograms(kind, programs);
        wanted.push_back({ programs.vertex, { 3, 4, 300, 301, 302 }, { 3, 4, 300, 301, 302 }, false, "the vertex program of the ground's prepass" });
        wanted.push_back({ programs.pixel, {}, {}, false, "the pixel program of the ground's prepass" });
    }

    // The prepass of the models. Those of their own: the places and the projection, the vertices of the colours, no texture.
    for (const ModelVertices vertices : { ModelVertices::Still, ModelVertices::OneBone, ModelVertices::FourBones, ModelVertices::InView }) {
        ProgramPair programs;
        ChooseModelPrograms(ModelKindOf(0x0000, ModelBlend::Opaque, vertices), programs);
        const bool bones = vertices == ModelVertices::OneBone || vertices == ModelVertices::FourBones;
        const std::set<uint32_t> locations = bones ? std::set<uint32_t>{ 300, 301, 302, 303, 304 } : std::set<uint32_t>{ 300, 301, 302 };
        wanted.push_back({ programs.vertex, with({ 0, 4 }, locations), { 0, 4, 300 }, false, "a vertex program of the models' prepass" });
        wanted.push_back({ programs.pixel, {}, {}, false, "the pixel program of the models' prepass" });
    }

    // What is cut out: every pixel file of the colours has the entry, which reads the surface block and nothing that the
    // program of the colours of the same batch does not read: the record of the colours serves it. The files whose
    // combiner leaves the surface whole read no picture there.
    std::set<std::string_view> files;

    for (uint32_t shader = 0; shader < 0x8000 + 40; shader = shader == 0x77 ? 0x8000 : shader + 1) {
        for (uint8_t textures = 1; textures <= 4; textures++) {
            ModelMaterial material;
            material.shader = static_cast<uint16_t>(shader);
            material.textureCount = textures;
            material.blend = ModelBlend::CutOut;
            ModelKind kind = MakeModelKind(material, ModelVertices::OneBone, {}, {});
            ProgramPair colours;
            ChooseModelPrograms(kind, colours);
            kind.prepass = true;
            ProgramPair programs;

            if (ChooseModelPrograms(kind, programs) != ModelChoice::Chosen || !files.insert(programs.pixel.container).second) {
                continue;
            }

            Expect(colours.pixel.container == programs.pixel.container && colours.vertex == programs.vertex, "what is cut out takes the files of its colours");
            wanted.push_back({ programs.pixel, {}, { 0 }, false, "the program that cuts a model in the prepass", colours.pixel.entry });
        }
    }

    Expect(files.size() >= 10, "the pixel files of the cut out models are found");

    std::set<std::pair<std::string_view, uint32_t>> found;
    std::set<uint32_t> capabilities;
    uint32_t checked = 0;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        const std::string name = entry.path().stem().string();

        if (!entry.is_regular_file() || entry.path().extension() != ".bls" || std::ranges::none_of(wanted, [&](const Wanted& one) { return SameName(one.program.container, name); })) {
            continue;
        }

        const Bytes bytes = ReadFile(entry.path());
        Container container;

        if (!container.Open(bytes, nullptr)) {
            continue;
        }

        std::set<uint32_t> done;

        for (const Wanted& one : wanted) {
            if (!SameName(one.program.container, name) || one.program.stage != container.ProgramStage() || !done.insert(one.program.entry).second) {
                continue;
            }

            found.insert({ one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry });

            std::vector<std::byte> program;
            Translation translation;
            std::string message;
            const bool read = container.Present(one.program.entry) && container.Program(one.program.entry, program, nullptr);
            Expect(read, one.what);

            if (!read) {
                printf("       the folder has no entry %u of %s\n", one.program.entry, name.c_str());
                continue;
            }

            // A program that may read nothing has no record to read.
            const bool translated = Translate(program, {}, translation, nullptr) && translation.stage == one.program.stage;
            const bool nothingToRead = one.may.empty() && one.within == NO_ENTRY;
            const bool right = translated && translation.readsRecords != nothingToRead;
            Expect(right, "a chosen program translates, for its stage, and reads its record");

            if (!right) {
                continue;
            }

            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a chosen program is valid once translated");
            const Reads reads = ReadsOf(translation.spirv, one.program.stage);
            std::set<uint32_t> may = one.may;

            if (one.within != NO_ENTRY) {
                std::vector<std::byte> other;
                Translation bound;

                if (container.Present(one.within) && container.Program(one.within, other, nullptr) && Translate(other, {}, bound, nullptr)) {
                    may = ReadsOf(bound.spirv, one.program.stage).places;
                }
            }

            const bool within = IsWithin(reads.places, may) && IsWithin(one.must, reads.places);
            Expect(within, one.what);

            if (!within) {
                printf("       %s %u reads:", name.c_str(), one.program.entry);

                for (const uint32_t place : reads.places) {
                    printf(" %u", place);
                }

                printf("\n");
            }

            capabilities.insert(reads.capabilities.begin(), reads.capabilities.end());
            checked++;
        }
    }

    for (const Wanted& one : wanted) {
        if (!found.count({ one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry })) {
            g_failures++;
            printf("wrong: passes: the folder has no %s file %.*s\n", StageName(one.program.stage), static_cast<int>(one.program.container.size()), one.program.container.data());
        }
    }

    printf("pass programs of the folder: %u checked; capabilities:", checked);

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
