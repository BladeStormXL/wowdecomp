// The pictures of the shadows and of the lamps on the ground (GroundLighting.h), read by a small program as those of others read them.
#include <string>
#include <Shaders/ReadScreenPs.h>
#include "tools/gx-vulkan-test/GroundScene.h"

using namespace GxVk;
using namespace GroundTest;

namespace {

/** Our own programs, with a pixel program that shows the pictures of the screen. */
class ReadScreen final : public GroundPrograms {
    public:
    Sizes BlockSizes() const override {
        Sizes sizes = this->m_own->BlockSizes();
        sizes.sizeInLayers = true;
        return sizes;
    }

    Found Find(Pipelines& pipelines, const GroundKind& kind) override {
        Found found = this->m_own->Find(pipelines, kind);
        found.pixel = pipelines.GetProgram(Shaders::ReadScreenPs, sizeof(Shaders::ReadScreenPs), "ReadScreenPs", nullptr, 0);
        return found;
    }

    void FillView(const GroundFrame& frame, std::span<uint8_t> to) const override { this->m_own->FillView(frame, to); }

    void FillLayers(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override {
        std::array<uint8_t, sizeof(GroundLayersGpu)> bytes = {};
        this->m_own->FillLayers(frame, chunk, bytes);
        const uint32_t size = frame.view.width | frame.view.height << 16;
        memcpy(bytes.data() + offsetof(GroundLayersGpu, spare), &size, sizeof(size));
        memcpy(to.data(), bytes.data(), bytes.size());
    }

    void FillPlacement(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override { this->m_own->FillPlacement(frame, chunk, to); }
    std::array<float, 4> CornerRow(const C3Vector& origin, const GroundChunkValues& chunk) const override { return this->m_own->CornerRow(origin, chunk); }

    void FillPixelRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        std::array<uint8_t, sizeof(GroundRecordGpu)> bytes = {};
        this->m_own->FillPixelRecord(frame, chunk, blocks, bytes);
        const uint32_t slots[2] = { frame.screenPictures[static_cast<uint32_t>(GroundScreenPicture::ShadowMask)], frame.screenPictures[static_cast<uint32_t>(GroundScreenPicture::Light0)] };
        memcpy(bytes.data() + offsetof(GroundRecordGpu, images) + sizeof(uint32_t), slots, sizeof(slots));
        memcpy(to.data(), bytes.data(), bytes.size());
    }

    void FillVertexRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        this->m_own->FillVertexRecord(frame, chunk, blocks, to);
    }

    private:
    std::unique_ptr<GroundPrograms> m_own = MakeOwnGroundPrograms();
};

constexpr uint32_t ROW = 300;
constexpr uint32_t COLUMN = 300;
constexpr uint32_t WEST = 40;
constexpr uint32_t EAST = 200;
/// What the program shows where no shadow and no lamp is.
constexpr Color FLAT = { 255, 0, 128 };
/// Half of the light of a lamp, in linear light: 0.5 to the power 2.2.
constexpr int32_t LAMP = 55;

/// Two chunks beside each other, seen from above, for the program that reads the screen.
struct Lit {
    explicit Lit(Test& test) : scene(test) {
        this->scene.m_ground.SetPrograms(std::make_shared<ReadScreen>());
        HTEXTURE const picture = this->scene.AddPicture({ 200, 100, 50 });

        for (uint32_t i = 0; i < 2; i++) {
            Source source(i, ROW, COLUMN + i);
            source.Add(picture);
            this->scene.m_ground.ChunkMade(source.Chunk());
        }

        LightGpu light = {};
        light.rule = GXVK_LIGHT_TINTED;
        light.fogOffset = 1.0f;
        light.fogDensity = 1.0f;
        this->scene.SetLight(light);
    }

    /// The west of the first chunk in the shadow.
    void AddShadow() { this->scene.SetShadow(ROW, COLUMN, 2, { 0, 255, 0, 255 }); }

    /// A red one so far above the middle that all of the chunk is right under it.
    static LocalLightGpu Lamp(float red) {
        LocalLightGpu lamp = {};
        lamp.position[0] = lamp.position[1] = -CHUNK / 2.0f;
        lamp.position[2] = 2000.0f;
        lamp.color[0] = red;
        lamp.attenuation[0] = 1.0f;
        return lamp;
    }

    void AddLamp() { this->scene.m_locals = { Lamp(0.5f) }; }

    bool Shows(const Color& west, const Color& east) {
        return this->scene.Show(this->camera, this->all, VK_CULL_MODE_FRONT_BIT) == 2 && this->scene.Shows(WEST, MIDDLE, west) && this->scene.Shows(EAST, MIDDLE, east);
    }

    const GroundLighting& Lighting() const { return this->scene.m_ground.Lighting(); }

    Scene scene;
    Camera camera = Camera::Above(ROW, COLUMN);
    std::array<uint32_t, 2> all = { 0, 1 };
};

void CheckPictures(Test& test) {
    Lit lit(test);
    const GroundLighting& lighting = lit.Lighting();
    Expect(lit.Shows(FLAT, FLAT) && !lighting.Bytes() && !lighting.Drawn(), "without a shadow and a lamp the pictures of the screen are flat and take no memory");
    lit.AddShadow();
    Expect(lit.Shows({ 0, 0, 128 }, FLAT) && lighting.View(GroundLighting::Shadow) && !lighting.View(GroundLighting::Lamps), "a shadow is in its picture, where it is on the ground");
    lit.AddLamp();
    Expect(lit.Shows({ 0, LAMP, 128 }, { 255, LAMP, 128 }) && lighting.View(GroundLighting::Lamps), "a lamp is in the other one, in linear light");
    lit.scene.m_hasShadow = false;
    Expect(lit.Shows({ 255, LAMP, 128 }, { 255, LAMP, 128 }), "a lamp alone");
    lit.scene.m_locals.push_back(Lit::Lamp(0.5f));
    lit.scene.m_lampsOfChunk = 1;
    const bool one = lit.Shows({ 255, LAMP, 128 }, { 255, LAMP, 128 });
    lit.scene.m_lampsOfChunk = 8;
    lit.scene.m_locals.resize(12, Lit::Lamp(0.25f));
    // Two of a half and six of a quarter.
    Expect(one && lit.Shows({ 255, 183, 128 }, { 255, 183, 128 }), "a chunk receives as many of them as the view says");
    lit.scene.m_locals.clear();
    const bool flat = lit.Shows(FLAT, FLAT);
    const uint32_t cleared = lighting.Cleared();
    const uint32_t drawn = lighting.Drawn();
    Expect(flat && lit.Shows(FLAT, FLAT) && lighting.Cleared() == cleared && lighting.Drawn() == drawn, "once they are gone the pictures are flat again, and nothing is drawn");

    lit.AddLamp();
    lit.AddShadow();
    test.MakeTargets(SIDE, SIDE / 2);
    const bool half = lit.scene.Show(lit.camera, lit.all) == 2 && lit.scene.Shows(WEST, MIDDLE / 2, { 0, LAMP, 128 }) && lit.scene.Shows(EAST, MIDDLE / 2, { 255, LAMP, 128 });
    const VkDeviceSize halfBytes = lighting.Bytes();
    test.MakeTargets(SIDE, SIDE);
    Expect(half && lit.Shows({ 0, LAMP, 128 }, { 255, LAMP, 128 }) && lighting.Bytes() > halfBytes, "the pictures follow the size of the screen");
    const VkDeviceSize wholeBytes = lighting.Bytes();
    lit.scene.m_lightingScale = 0.25f;
    Expect(lit.Shows({ 0, LAMP, 128 }, { 255, LAMP, 128 }) && lighting.Bytes() < wholeBytes / 4, "and are smaller when the view says so");
    lit.scene.m_lightingScale = 1.0f;

    if (test.context.Samples(4) == VK_SAMPLE_COUNT_4_BIT) {
        test.MakeTargets(SIDE, SIDE, VK_SAMPLE_COUNT_4_BIT);
        Expect(lit.Shows({ 0, LAMP, 128 }, { 255, LAMP, 128 }), "a view with several samples reads them");
        test.MakeTargets(SIDE, SIDE);
    }

    lit.scene.m_ground.SetPrograms(nullptr);
    const uint32_t before = lighting.Drawn();
    Expect(lit.scene.Show(lit.camera, lit.all) == 2 && lighting.Drawn() <= before + 2, "our own programs have no use for them");
    const uint32_t after = lighting.Drawn();
    lit.scene.Show(lit.camera, lit.all);
    Expect(lighting.Drawn() == after, "nor is one drawn for them");
}

/// A picture nobody has a use for any more.
void CheckKept(Test& test) {
    Lit lit(test);
    const GroundLighting& lighting = lit.Lighting();
    const auto hasShadow = [&lighting] { return lighting.View(GroundLighting::Shadow) != VK_NULL_HANDLE; };
    const auto hasLamps = [&lighting] { return lighting.View(GroundLighting::Lamps) != VK_NULL_HANDLE; };
    constexpr double SOON = GroundLighting::KEPT_SECONDS * 0.75;
    lit.scene.m_time = 100.0;
    lit.AddShadow();
    lit.AddLamp();
    const bool both = lit.Shows({ 0, LAMP, 128 }, { 255, LAMP, 128 });
    const VkDeviceSize bothBytes = lighting.Bytes();
    lit.scene.m_hasShadow = false;
    lit.scene.m_time += SOON;
    const bool soon = lit.Shows({ 255, LAMP, 128 }, { 255, LAMP, 128 }) && hasShadow();
    lit.scene.m_time += SOON;
    Expect(both && soon && lit.Shows({ 255, LAMP, 128 }, { 255, LAMP, 128 }) && !hasShadow() && hasLamps() && lighting.Bytes() < bothBytes,
        "a picture without a use is kept for some seconds, then its memory is given back");
    lit.scene.m_locals.clear();
    lit.scene.m_time += SOON;
    const bool flat = lit.Shows(FLAT, FLAT) && hasLamps();
    lit.scene.m_time += SOON;
    Expect(flat && lit.Shows(FLAT, FLAT) && !lighting.Bytes(), "without the last one nothing is kept");
    lit.AddShadow();
    lit.AddLamp();
    Expect(lit.Shows({ 0, LAMP, 128 }, { 255, LAMP, 128 }) && lighting.Bytes() == bothBytes, "and both come back with their use");

    for (uint32_t i = 0; i < 4; i++) {
        lit.scene.m_time += SOON;
        lit.scene.m_locals.clear();
        lit.Shows({ 0, 0, 128 }, FLAT);
        lit.scene.m_time += SOON;
        lit.AddLamp();
        lit.scene.Prepare(lit.camera, lit.all);
        lit.scene.EndFrame();
    }

    Expect(hasLamps(), "one that is used now and then stays");
    lit.scene.m_locals.clear();
    lit.scene.m_time = 0.0;
    const bool again = lit.Shows({ 0, 0, 128 }, FLAT) && hasLamps();
    lit.scene.m_time += SOON * 2.0;
    Expect(again && lit.Shows({ 0, 0, 128 }, FLAT) && !hasLamps(), "a time that starts again counts from there");
}

/// A view after the other in one submission: the pictures are the same.
void CheckViews(Test& test) {
    Lit lit(test);
    lit.AddShadow();
    lit.AddLamp();
    lit.Shows({ 0, LAMP, 128 }, { 255, LAMP, 128 });
    Buffer back = test.context.CreateBuffer(SIDE * SIDE * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "First view");
    const std::vector<uint8_t> both = lit.scene.Pixels();
    lit.scene.Prepare(lit.camera, lit.all);
    lit.scene.Draw(VK_CULL_MODE_FRONT_BIT);
    CopyTarget(test, back);
    lit.scene.m_locals.clear();
    lit.scene.Prepare(Camera::Above(ROW, COLUMN + 1), lit.all);
    lit.scene.Draw(VK_CULL_MODE_FRONT_BIT);
    test.ReadBack();
    lit.scene.m_tables.EndFrame();
    const std::vector<uint8_t> first(back.mapped, back.mapped + SIDE * SIDE * 4);
    Expect(first == both && lit.scene.Shows(WEST, MIDDLE, FLAT) && lit.scene.Shows(EAST, MIDDLE, FLAT), "each view of a submission has its own shadows and lamps");
    test.context.DestroyBuffer(back);

    // The first view of the next submission has neither, and the second one asks for what is not there yet.
    lit.scene.m_ground.Clear();
    Expect(!lit.Lighting().Bytes(), "a ground that is cleared gives the memory of the pictures back");
    Lit other(test);
    other.scene.WaitForPipelines(other.camera, other.all);
    other.scene.Prepare(other.camera, other.all);
    other.scene.Draw(VK_CULL_MODE_FRONT_BIT);
    other.AddLamp();
    other.scene.Prepare(other.camera, other.all);
    other.scene.Draw(VK_CULL_MODE_FRONT_BIT);
    test.ReadBack();
    other.scene.m_tables.EndFrame();
    Expect(other.scene.Shows(WEST, MIDDLE, FLAT) && other.Shows({ 255, LAMP, 128 }, { 255, LAMP, 128 }), "a later view of a submission has a picture from the next one on");
}

/// The device goes, with the pictures in use.
void CheckLostDevice(Test& test) {
    Lit lit(test);
    lit.AddLamp();
    const bool before = lit.Shows({ 255, LAMP, 128 }, { 255, LAMP, 128 });
    lit.scene.m_ground.Destroy();
    lit.scene.MakeGround();
    HTEXTURE const picture = lit.scene.AddPicture({ 200, 100, 50 });

    for (uint32_t i = 0; i < 2; i++) {
        Source source(i, ROW, COLUMN + i);
        source.Add(picture);
        lit.scene.m_ground.ChunkMade(source.Chunk());
    }

    Expect(before && lit.Shows({ 255, LAMP, 128 }, { 255, LAMP, 128 }), "the pictures are made again after a lost device");
}

/// One hill before another: the light of the one behind is not on the one in front.
void CheckHills(Test& test) {
    Lit lit(test);
    lit.AddLamp();
    // The chunk in the north faces the lamp, a steep one south of it does not.
    Source steep(1, ROW + 1, COLUMN);
    steep.Add(lit.scene.AddPicture({ 200, 100, 50 }));

    for (uint32_t i = 0; i < GROUND_HEIGHTS; i++) {
        steep.heights[i] = 60.0f;
        steep.normals[i * 3 + 2] = -127;
    }

    lit.scene.m_ground.ChunkMade(steep.Chunk());
    Camera camera = Camera::Above(ROW, COLUMN);
    constexpr float HALF = 0.70710678f;
    camera.up = { HALF, 0.0f, HALF };
    camera.back = { -HALF, 0.0f, HALF };
    camera.point.z = 30.0f;
    lit.scene.Show(camera, lit.all, VK_CULL_MODE_NONE);
    uint32_t dark = 0;
    uint32_t bright = 0;

    for (uint32_t y = 0; y < SIDE; y++) {
        const uint8_t* const pixel = test.Pixel(MIDDLE, y);
        dark += pixel[2] == 255 && pixel[1] == 0;
        bright += pixel[2] == 255 && abs(pixel[1] - LAMP) <= 2;
    }

    printf("  a column of %u pixels: %u with the lamp, %u without\n", SIDE, bright, dark);
    Expect(dark > 150 && bright > 5 && bright < 40, "a chunk without light hides the light behind it");
}

#ifdef WOWDECOMP_DEBUG_FEATURES
/// A card that has no memory for a while, for one thing after the other.
void CheckNoRoom(Test& test) {
    std::string refused;
    test.context.m_refuses = [&refused](const char* name) { return refused == name; };

    for (const char* name : { "Ground lighting depth", "Ground shadow picture", "Ground lamp picture" }) {
        Lit lit(test);
        lit.AddShadow();
        lit.AddLamp();
        refused = name;
        const bool shadow = name == std::string("Ground lamp picture");
        const bool goesOn = lit.Shows(shadow ? Color{ 0, 0, 128 } : FLAT, FLAT);
        refused.clear();
        printf("  without %s\n", name);
        Expect(goesOn, "the ground is drawn all the same, without what is in the picture");
        bool there = false;

        for (uint32_t i = 0; i < 100 && !there; i++) {
            lit.scene.Prepare(lit.camera, lit.all);
            lit.scene.EndFrame();
            there = lit.Lighting().View(GroundLighting::Shadow) && lit.Lighting().View(GroundLighting::Lamps);
        }

        Expect(there && lit.Shows({ 0, LAMP, 128 }, { 255, LAMP, 128 }), "and has it once there is memory");
    }

    test.context.m_refuses = nullptr;
}
#endif

} // namespace

void CheckGroundLighting(Test& test) {
    if (!test.bindless.RunSlotsLeft()) {
        return;
    }

    CheckPictures(test);
    CheckKept(test);
    CheckViews(test);
    CheckLostDevice(test);
    CheckHills(test);
#ifdef WOWDECOMP_DEBUG_FEATURES
    CheckNoRoom(test);
#endif
}
