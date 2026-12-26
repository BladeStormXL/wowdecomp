// The ground seen from far (FarGround.h): one tile, seen from above, with a picture whose four quarters have colours of their own. With small
// programs that show the picture alone; with the folder of a player's files on the command line by these too.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
#include <vector>
#include "engine/graphics/device/vulkan/FarGround.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "tools/gx-vulkan-test/GroundScene.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/modern-programs-test/Test.h"

using namespace GxVk;

namespace {

namespace Modern = ModernPrograms;
using GroundTest::Picture;
using ModernProgramsTest::Bytes;
using Files = std::map<std::string, Bytes>;

constexpr uint32_t SIDE = 96;
constexpr uint32_t TILE = 1234;
/// In the same place, with pictures of its own.
constexpr uint32_t OTHER_TILE = 1235;
constexpr float NEAR_CLIP = 0.1f;
constexpr float HEIGHT = 40.0f;
const C3Vector CORNER(3200.0f, -5333.3335f, 0.0f);

const char* const VERTEX = R"(
cbuffer Place : register(b2) { float4 toView[4]; float4 prepassPicture; float4 colourPicture; };
cbuffer Projection : register(b4) { float4 toClip[4]; };
struct Out { float4 position : SV_Position; float2 picture : A; };
Out main(float3 at : P0) {
    float4 place = float4(at, 1);
    float4 view = float4(dot(toView[0], place), dot(toView[1], place), dot(toView[2], place), 1);
    Out result;
    result.position = float4(dot(toClip[0], view), dot(toClip[1], view), dot(toClip[2], view), dot(toClip[3], view));
    result.picture = at.yx * colourPicture.xy + colourPicture.zw;
    return result;
}
)";

const char* const PIXEL = R"(
Texture2D colours : register(t0);
struct In { float4 position : SV_Position; float2 picture : A; };
float4 main(In input) : SV_Target { return float4(colours.Load(int3(input.picture * 2, 0)).rgb, 1); }
)";

const char* const PREPASS_PIXEL = R"(
Texture2D normals : register(t1);
struct In { float4 position : SV_Position; float2 picture : A; };
struct Out { float4 normal : SV_Target0; float4 rest : SV_Target1; };
Out main(In input) { Out result; result.normal = float4(normals.Load(int3(input.picture * 2, 0)).rgb, 1); result.rest = 0; return result; }
)";

struct Colour {
    int32_t red = 0;
    int32_t green = 0;
    int32_t blue = 0;

    bool operator==(const Colour&) const = default;
};

constexpr Colour CLEAR = { 0, 0, 255 };
/// North west, north east, south west, south east.
constexpr std::array<Colour, 4> QUARTERS = { { { 250, 10, 10 }, { 10, 250, 10 }, { 250, 250, 10 }, { 10, 250, 250 } } };
/// Up, as the files have it.
constexpr Colour UP = { 128, 255, 128 };

/** The tile and who looks at it. */
class Sight {
    public:
    Sight(Test& test, const Files& files) : m_test(test) {
        test.MakeTargets(SIDE, SIDE);
        this->m_ground.Create(test.context, test.frames, test.bindless, test.pipelines, std::make_shared<TranslatedPrograms>([files](const std::string& name, size_t most, std::vector<std::byte>& bytes) {
            const auto found = files.find(name);
            bytes = found != files.end() && found->second.size() <= most ? found->second : Bytes();
            return !bytes.empty();
        }, std::string()), [](void*, HTEXTURE texture, bool) {
            const Picture* const picture = static_cast<const Picture*>(texture);
            return GroundPicture{ picture->image.view, picture->image.number };
        }, nullptr);

        for (float x : { 0.0f, -Modern::FAR_GROUND_TILE_SIDE }) {
            for (float y : { 0.0f, -Modern::FAR_GROUND_TILE_SIDE }) {
                this->m_places.push_back({ x, y, HEIGHT });
            }
        }

        SamplerDesc sampler;
        this->m_tables.clampSampler = test.bindless.Sampler(sampler);
        this->m_tables.screenPictures.fill(Bindless::BLACK_SLOT);
        this->m_white = test.bindless.AddImage(test.bindless.WhiteView());
        this->m_tables.screenPictures[static_cast<uint32_t>(GroundScreenPicture::ShadowMask)] = this->m_white;
        this->m_targets = { test.desc.colorFormat, test.desc.depthFormat, test.depth.samples };
        ImageDesc rest;
        rest.format = VK_FORMAT_B8G8R8A8_UNORM;
        rest.width = rest.height = SIDE;
        rest.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        this->m_rest = test.context.CreateImage(rest);
        TargetFormats prepass = this->m_targets;
        prepass.more[0] = rest.format;
        this->m_ground.SetPrepassTargets(prepass);
    }

    ~Sight() {
        this->m_test.frames.Finish();
        this->m_ground.Destroy();
        this->m_test.bindless.RemoveImage(this->m_white);
        this->m_test.frames.Retire(this->m_rest);
        this->m_test.frames.Retire(this->m_colours.image);
        this->m_test.frames.Retire(this->m_normals.image);
        this->m_test.frames.Retire(this->m_otherColours.image);
        this->m_test.frames.Retire(this->m_otherNormals.image);
    }

    Sight(const Sight&) = delete;
    Sight& operator=(const Sight&) = delete;

    bool Tell() {
        constexpr uint16_t INDICES[] = { 0, 2, 1, 1, 2, 3 };
        return this->m_ground.TileMade(TILE, CORNER, &this->m_colours, &this->m_normals, this->m_places, INDICES);
    }

    /// Another tile, with all it needs: once it is drawn the pipelines are there, and what is not drawn after it lacks something else.
    bool TellOther() {
        constexpr uint16_t INDICES[] = { 0, 2, 1, 1, 2, 3 };
        this->Fill(this->m_otherColours, QUARTERS);
        this->Fill(this->m_otherNormals, { UP, UP, UP, UP });
        return this->m_ground.TileMade(OTHER_TILE, CORNER, &this->m_otherColours, &this->m_otherNormals, this->m_places, INDICES);
    }

    void Fill(Picture& picture, const std::array<Colour, 4>& texels) {
        ImageDesc desc;
        desc.format = VK_FORMAT_R8G8B8A8_UNORM;
        desc.width = desc.height = 2;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        picture.image = this->m_test.context.CreateImage(desc);
        const Slice slice = this->m_test.frames.Upload(16, 16);

        for (size_t i = 0; i < texels.size(); i++) {
            const uint8_t texel[] = { static_cast<uint8_t>(texels[i].red), static_cast<uint8_t>(texels[i].green), static_cast<uint8_t>(texels[i].blue), 255 };
            memcpy(slice.data + i * sizeof(texel), texel, sizeof(texel));
        }

        const VkCommandBuffer uploads = this->m_test.frames.Uploads();
        VkBufferImageCopy region = {};
        region.bufferOffset = slice.offset;
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { 2, 2, 1 };
        Transition(uploads, picture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdCopyBufferToImage(uploads, slice.buffer, picture.image.handle, picture.image.layout, 1, &region);
        Transition(uploads, picture.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }

    /**
     * Makes a view ready, from over the middle of the tile and `along` yards to the south of it, high enough for the tile to be half as wide as the picture.
     *
     * @param patient  asks again until the programs are there, for 20 seconds at most
     */
    uint32_t Look(float along, bool patient, uint32_t tile = TILE) {
        GroundView view;
        const float half = Modern::FAR_GROUND_TILE_SIDE * 0.5f;
        view.camera.place = { CORNER.x - half - along, CORNER.y - half, HEIGHT + Modern::FAR_GROUND_TILE_SIDE };
        // The east is to the right, the north up, and the ground ahead.
        view.camera.turn.m = { 0.0f, 1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
        view.camera.viewToClip.m = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, -NEAR_CLIP, 0.0f };
        view.lastCamera = view.camera;
        view.placeLight.skyAmbient = view.placeLight.horizonAmbient = view.placeLight.groundAmbient = { 1.0f, 1.0f, 1.0f };
        view.width = view.height = SIDE;
        view.screenPasses = true;
        const FarGroundPiece pieces[] = { { tile, 0, 3 }, { tile, 3, 3 } };
        uint32_t made = this->m_ground.Prepare(view, this->m_tables, this->m_targets, pieces);

        for (uint32_t i = 0; patient && !made && this->m_ground.FindPrograms() != FarGroundRenderer::Programs::Never && i < 20000; i++) {
            this->m_test.frames.Submit();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            made = this->m_ground.Prepare(view, this->m_tables, this->m_targets, pieces);
        }

        return made;
    }

    /// Draws a view into the depth, and then its colours where they have that depth alone.
    void Draw(uint32_t view, bool colours) {
        // For its states alone: they outlive a pass.
        const VkCommandBuffer commands = this->m_test.BeginPass();
        vkCmdEndRendering(commands);
        this->m_test.bindless.Bind(commands);
        this->Begin(commands, true);
        this->m_inPrepass = this->m_ground.DrawPrepass(commands, view);
        vkCmdEndRendering(commands);
        this->m_drawn = 0;

        if (colours) {
            this->Begin(commands, false);
            vkCmdSetDepthWriteEnable(commands, VK_FALSE);
            vkCmdSetDepthCompareOp(commands, VK_COMPARE_OP_EQUAL);
            this->m_drawn = this->m_ground.Draw(commands, view);
            vkCmdEndRendering(commands);
        }

        this->m_test.ReadBack();
    }

    /// @param x  of the picture, from 0 to 1, as y, which goes down
    Colour At(float x, float y) const {
        const uint8_t* const texel = this->m_test.Pixel(static_cast<uint32_t>(x * SIDE), static_cast<uint32_t>(y * SIDE));
        return { texel[2], texel[1], texel[0] };
    }

    /// The middle of the quarters of the tile when it is half as wide as the picture, in the order of QUARTERS.
    std::array<Colour, 4> Quarters(float down) const {
        return { this->At(0.375f, 0.375f + down), this->At(0.625f, 0.375f + down), this->At(0.375f, 0.625f + down), this->At(0.625f, 0.625f + down) };
    }

    /// Nothing around the tile, and every pixel of it has another colour than before.
    bool IsWhole() const {
        bool isRight = true;

        for (uint32_t y = 0; y < SIDE; y++) {
            for (uint32_t x = 0; x < SIDE; x++) {
                constexpr uint32_t FIRST = SIDE / 4;
                const bool isInside = x >= FIRST && x < SIDE - FIRST && y >= FIRST && y < SIDE - FIRST;
                const uint8_t* const texel = this->m_test.Pixel(x, y);
                isRight &= isInside == (Colour{ texel[2], texel[1], texel[0] } != CLEAR);
            }
        }

        return isRight;
    }

    FarGround m_ground;
    Picture m_colours;
    Picture m_normals;
    Picture m_otherColours;
    Picture m_otherNormals;
    uint32_t m_inPrepass = 0;
    uint32_t m_drawn = 0;

    private:
    /// @param prepass  with both its targets, and the depth cleared; otherwise the depth is what it left
    void Begin(VkCommandBuffer commands, bool prepass) {
        VkRenderingAttachmentInfo colours[2] = {};
        Image* const images[] = { &this->m_test.color, &this->m_rest };

        for (uint32_t i = 0; i < 2; i++) {
            Transition(commands, *images[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            colours[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            colours[i].imageView = images[i]->targetViews[0];
            colours[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colours[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            colours[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            colours[i].clearValue.color = { { 0.0f, 0.0f, 1.0f, 1.0f } };
        }

        Transition(commands, this->m_test.depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        VkRenderingAttachmentInfo depth = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depth.imageView = this->m_test.depth.targetViews[0];
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depth.loadOp = prepass ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.clearValue.depthStencil = { 1.0f, 0 };
        VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendering.renderArea = { { 0, 0 }, { SIDE, SIDE } };
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = prepass ? 2 : 1;
        rendering.pColorAttachments = colours;
        rendering.pDepthAttachment = &depth;
        vkCmdBeginRendering(commands, &rendering);
    }

    Test& m_test;
    /// The second target of the prepass.
    Image m_rest;
    std::vector<C3Vector> m_places;
    FarGroundTables m_tables;
    TargetFormats m_targets;
    uint32_t m_white = 0;
};

} // namespace

void CheckFarGround(Test& test, const char* folder) {
    const ModernProgramsTest::Compiler compiler(DXC_EXECUTABLE);
    const Modern::ProgramPair colours = Modern::ChooseFarGroundPrograms({ .shadowMask = true, .prepass = false });
    const Modern::ProgramPair prepass = Modern::ChooseFarGroundPrograms({ .shadowMask = true, .prepass = true });
    Bytes vertex;
    Bytes pixel;
    Bytes prepassPixel;
    std::string message;
    const bool isMade = compiler.Compile(VERTEX, "vs_6_0", vertex, message) && compiler.Compile(PIXEL, "ps_6_0", pixel, message) && compiler.Compile(PREPASS_PIXEL, "ps_6_0", prepassPixel, message);
    Expect(isMade, "the small programs of the far ground are compiled");

    if (!isMade) {
        printf("  %s\n", message.c_str());
        return;
    }

    const std::vector<uint32_t> entries(64, 0);
    Files files;
    files[TranslatedPrograms::FileName(colours.vertex.container, colours.vertex.stage)] = ModernProgramsTest::MakeContainer({ vertex }, entries);
    files[TranslatedPrograms::FileName(colours.pixel.container, colours.pixel.stage)] = ModernProgramsTest::MakeContainer({ pixel }, entries);
    files[TranslatedPrograms::FileName(prepass.vertex.container, prepass.vertex.stage)] = ModernProgramsTest::MakeContainer({ vertex }, entries);
    files[TranslatedPrograms::FileName(prepass.pixel.container, prepass.pixel.stage)] = ModernProgramsTest::MakeContainer({ prepassPixel }, entries);

    {
        Sight sight(test, files);
        Expect(sight.TellOther() && sight.Look(0.0f, true, OTHER_TILE), "a first tile has the pipelines made");
        sight.m_ground.Update();
        Expect(!sight.m_ground.IsReady(TILE) && !sight.Look(0.0f, false), "a tile of the far ground nobody told is not drawn");
        Expect(sight.Tell() && !sight.m_ground.IsReady(TILE), "one whose pictures are on their way is not ready");
        sight.Fill(sight.m_colours, QUARTERS);
        Expect(!sight.m_ground.IsReady(TILE), "nor with one of the two");

        Expect(!sight.Look(0.0f, false) && sight.Look(0.0f, false, OTHER_TILE), "and a view of it says so before anything is drawn, where one of the other tile does not");
        sight.m_ground.Update();
        sight.Fill(sight.m_normals, { UP, UP, UP, UP });
        Expect(sight.m_ground.IsReady(TILE), "with both it is");
        const uint32_t view = sight.Look(0.0f, true);
        // Half a tile to the south: the tile is a quarter of the picture higher.
        const uint32_t other = sight.Look(Modern::FAR_GROUND_TILE_SIDE * 0.5f, false);
        Expect(view && other && view != other, "two views of it are ready at once");
        sight.Draw(view, false);
        Expect(sight.m_inPrepass == 1 && sight.m_ground.IsInPrepass(view) && !sight.m_ground.IsInPrepass(other) && sight.IsWhole() && sight.At(0.5f, 0.5f) == UP, "the pass before the colours covers it with its normals");
        sight.Draw(view, true);
        Expect(sight.m_drawn == 1 && sight.IsWhole() && sight.Quarters(0.0f) == QUARTERS, "and the colours have that same depth everywhere, each quarter where it belongs");
        sight.Draw(other, true);
        Expect(sight.m_drawn == 1 && sight.Quarters(-0.25f) == QUARTERS && sight.At(0.5f, 0.6f) == CLEAR, "the other view is from its own place");
        sight.m_ground.TileGone(TILE);
        sight.Draw(view, true);
        Expect(!sight.m_drawn && !sight.m_ground.IsReady(TILE) && !sight.Look(0.0f, false), "one that is gone is drawn by no view");
        sight.m_ground.Update();
        Expect(!sight.m_ground.TargetsOf(view), "and a view ends with its frame");
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    {
        Sight sight(test, files);
        sight.TellOther();
        uint32_t tries = 0;
        test.context.m_refuses = [&tries](const char* name) {
            const bool isIt = name && !strcmp(name, "Far ground vertex records");
            tries += isIt;
            return isIt;
        };

        for (uint32_t i = 0; !tries && i < 20000; i++) {
            sight.Look(0.0f, false, OTHER_TILE);
            test.frames.Submit();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        bool isNone = tries == 1;

        for (uint32_t i = 0; i < 30; i++) {
            sight.m_ground.Update();
            isNone &= !sight.Look(0.0f, false, OTHER_TILE);
        }

        isNone &= tries == 1;
        test.context.m_refuses = {};

        for (uint32_t i = 0; i < 40; i++) {
            sight.m_ground.Update();
        }

        Expect(isNone && sight.Look(0.0f, false, OTHER_TILE), "without memory for its records a view is not made ready, nothing is asked for again at once, and later it is");
    }

    {
        _putenv_s("WOW_VK_REFUSE_GROUND", "all");
        Sight sight(test, files);
        sight.TellOther();
        const uint32_t view = sight.Look(0.0f, true, OTHER_TILE);
        _putenv_s("WOW_VK_REFUSE_GROUND", "");
        Expect(!view && sight.m_ground.FindPrograms() == FarGroundRenderer::Programs::Never, "programs the driver refuses are none, for good");
    }
#endif

    if (folder) {
        for (auto& [name, bytes] : files) {
            bytes = ModernProgramsTest::ReadFile(std::filesystem::path(folder) / name);
        }

        Sight sight(test, files);
        sight.Tell();
        sight.Fill(sight.m_colours, QUARTERS);
        sight.Fill(sight.m_normals, { UP, UP, UP, UP });
        const uint32_t view = sight.Look(0.0f, true);
        sight.Draw(view, true);
        const std::array<Colour, 4> shown = sight.Quarters(0.0f);
        const bool isRight = shown[0].red > shown[0].green && shown[1].green > shown[1].red && shown[2].red > shown[2].blue && shown[2].green > shown[2].blue && shown[3].blue > shown[3].red;
        Expect(view && sight.m_drawn == 1 && sight.IsWhole(), "the programs of the player's files draw a tile with one depth in both passes");
        Expect(isRight, "with each quarter of its picture where it belongs");

        if (!isRight) {
            for (const Colour& colour : shown) {
                printf("  a quarter is %d %d %d\n", colour.red, colour.green, colour.blue);
            }
        }
    }
}
