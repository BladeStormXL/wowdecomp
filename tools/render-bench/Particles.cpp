#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <memory>
#include <random>
#include <span>
#include <vector>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/graphics/particles/GfxSingletonManager.h"
#include "engine/graphics/particles/ParticleRecords.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/math/CImVector.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "game/world/World.h"
#include "tools/render-bench/Image.h"
#include "tools/render-bench/Particles.h"
#include "Shaders/ReadParticles.h"

namespace {

using RUNTIME_FLAGS = CParticleEmitter2::RUNTIME_FLAGS;

// ---- Emitters made for the test

constexpr float NEAR_PLANE = 0.4f;
constexpr float FIELD_OF_VIEW = 0.9f;
constexpr float ASPECT = 16.0f / 9.0f;
/// The size of the picture the corners are compared in, whatever the window's.
constexpr float PICTURE_HEIGHT = 2160.0f;
constexpr float LARGEST_PIXELS = 0.01f;
constexpr float LARGEST_TEXCOORD = 0.00001f;
/// Far from the origin, as most of the places of the game: a sum in another order would show.
const C3Vector EYE(-8913.2f, 554.6f, 93.8f);
constexpr uint32_t MOST_KEYS = 6;
constexpr int32_t KEY_UNIT = 32767;

/** Numbers that are the same in every run and with every compiler. */
class Dice {
    public:
    explicit Dice(uint32_t seed) : m_engine(seed) {}

    /// Under so many.
    uint32_t Number(uint32_t count) { return static_cast<uint32_t>(this->m_engine() % count); }
    float Between(float least, float most) { return least + (most - least) * static_cast<float>(this->m_engine() & 0xFFFFFF) / 16777215.0f; }
    C3Vector Vector(float size) {
        const float x = this->Between(-size, size);
        const float y = this->Between(-size, size);
        return C3Vector(x, y, this->Between(-size, size));
    }

    private:
    std::mt19937 m_engine;
};

/** A curve with its keys beside it: the arrays of a file name their data by how far it is. */
template<typename Value>
struct Curve {
    M2PartTrack<Value> track;
    std::array<fixed16, MOST_KEYS> times;
    std::array<Value, MOST_KEYS> values;

    void SetCount(uint32_t count) {
        this->track.m_times.count = count;
        this->track.m_times.Set(this->times.data());
        this->track.m_values.count = count;
        this->track.m_values.Set(this->values.data());
    }
};

/** What an emitter of the test is of: each is a kind of its own. */
struct Kind {
    enum HEAD { HEAD_NONE, HEAD_FLAT, HEAD_ALONG, HEAD_TILTED, HEAD_ALONG_TILTED, HEADS };
    enum TAIL { TAIL_NONE, TAIL_FULL, TAIL_CLAMPED, TAILS };
    enum SPIN { SPIN_NONE, SPIN_AT_BIRTH, SPIN_SAME, SPIN_VARIES, SPIN_BOTH_WAYS, SPINS };
    enum CURVES { CURVES_SHORT, CURVES_FEW_KEYS, CURVES_MANY_KEYS, CURVES_COUNT };
    enum CELLS { CELLS_NONE, CELLS_CURVES, CELLS_RANDOM, CELLS_COUNT };
    enum SIZES { SIZES_SAME, SIZES_VARY, SIZES_APART, SIZES_COUNT };
    enum TWINKLE { TWINKLE_NONE, TWINKLE_HIDES, TWINKLE_SCALES, TWINKLE_BOTH, TWINKLES };
    enum SPACE { SPACE_WORLD, SPACE_FRAME, SPACE_MODEL, SPACES };

    uint32_t head = HEAD_FLAT;
    uint32_t tail = TAIL_NONE;
    uint32_t spin = SPIN_NONE;
    uint32_t curves = CURVES_SHORT;
    uint32_t cells = CELLS_NONE;
    uint32_t sizes = SIZES_SAME;
    uint32_t twinkle = TWINKLE_NONE;
    uint32_t space = SPACE_WORLD;
    bool scaled = false;
    bool replaced = false;
    bool sorted = false;
};

Kind RollKind(Dice& dice) {
    Kind kind;
    kind.head = dice.Number(Kind::HEADS);
    kind.tail = kind.head ? dice.Number(Kind::TAILS) : 1 + dice.Number(Kind::TAILS - 1);
    kind.spin = dice.Number(Kind::SPINS);
    kind.curves = dice.Number(Kind::CURVES_COUNT);
    // Short curves have none of what makes each particle different.
    kind.cells = dice.Number(kind.curves == Kind::CURVES_SHORT ? Kind::CELLS_RANDOM : Kind::CELLS_COUNT);
    kind.sizes = kind.curves == Kind::CURVES_SHORT ? Kind::SIZES_SAME : dice.Number(Kind::SIZES_COUNT);
    kind.twinkle = dice.Number(Kind::TWINKLES);
    kind.space = dice.Number(Kind::SPACES);
    kind.scaled = dice.Number(2);
    // The game has three colours to give, and reads what is behind them for a fourth key.
    kind.replaced = kind.curves != Kind::CURVES_MANY_KEYS && dice.Number(4) == 0;
    kind.sorted = dice.Number(4) == 0;
    return kind;
}

/** The keys of one emitter, and what the emitter is. It never moves. */
class TestEmitter {
    public:
    CPlaneParticleEmitter emitter;
    C44Matrix frame;

    TestEmitter(const Kind& kind, const CParticleMat& material, uint32_t particles, const C44Matrix& view, Dice& dice) : m_kind(kind) {
        CParticleEmitter2& made = this->emitter;
        made.m_viewPos = EYE;
        made.m_flags = 0;
        made.SetParticleStyle(kind.head != Kind::HEAD_NONE, kind.tail != Kind::TAIL_NONE, dice.Between(0.05f, 1.0f), kind.tail == Kind::TAIL_CLAMPED);
        made.m_flags |= kind.head == Kind::HEAD_ALONG || kind.head == Kind::HEAD_ALONG_TILTED ? RUNTIME_FLAGS::VELOCITY_ALIGNED_HEAD : 0;
        made.m_flags |= kind.head == Kind::HEAD_TILTED || kind.head == Kind::HEAD_ALONG_TILTED ? RUNTIME_FLAGS::USE_BILLBOARD_AXIS : 0;
        made.m_flags |= kind.sorted ? RUNTIME_FLAGS::SORT_PARTICLES : 0;
        made.m_flags |= kind.scaled ? RUNTIME_FLAGS::TRANSFORM_SCALE : 0;
        made.m_flags |= kind.space == Kind::SPACE_MODEL ? RUNTIME_FLAGS::LOCAL_SPACE : 0;
        made.m_flags |= kind.spin == Kind::SPIN_BOTH_WAYS ? RUNTIME_FLAGS::RANDOM_SPIN_DIRECTION : 0;
        made.m_flags |= kind.cells == Kind::CELLS_RANDOM ? RUNTIME_FLAGS::RANDOM_TEXTURE : 0;
        made.m_flags |= kind.sizes == Kind::SIZES_APART ? RUNTIME_FLAGS::SCALE_VARIATION : 0;
        made.SetTextureDimensions(1u << dice.Number(4), 1u << dice.Number(4));
        made.m_alphaScale = dice.Between(0.3f, 1.0f);

        CParticleEmitter2::Params& particle = made.m_particle;
        particle.material = material;
        particle.life = dice.Between(0.2f, 6.0f);
        particle.lifeVariation = kind.curves == Kind::CURVES_SHORT ? 0.0f : dice.Between(0.0f, 1.0f) * particle.life;
        particle.initialSpin = kind.spin != Kind::SPIN_NONE ? dice.Between(-3.0f, 3.0f) : 0.0f;
        particle.spin = kind.spin >= Kind::SPIN_SAME ? dice.Between(-8.0f, 8.0f) : 0.0f;
        particle.initialSpinVariation = kind.spin >= Kind::SPIN_VARIES ? dice.Between(0.0f, 3.0f) : 0.0f;
        particle.spinVariation = kind.spin >= Kind::SPIN_VARIES && dice.Number(2) ? dice.Between(0.1f, 3.0f) : 0.0f;
        particle.scaleVariationX = kind.sizes != Kind::SIZES_SAME ? dice.Between(0.1f, 1.5f) : 0.0f;
        particle.scaleVariationY = kind.sizes != Kind::SIZES_SAME ? dice.Between(0.1f, 1.5f) : 0.0f;

        const bool hides = kind.twinkle == Kind::TWINKLE_HIDES || kind.twinkle == Kind::TWINKLE_BOTH;
        const bool scales = kind.twinkle == Kind::TWINKLE_SCALES || kind.twinkle == Kind::TWINKLE_BOTH;
        made.m_twinkleFPS = dice.Between(1.0f, 60.0f);
        made.m_twinkleOnOff = hides ? dice.Between(0.2f, 0.9f) : 1.0f;
        made.m_twinkleScaleBase = scales ? dice.Between(0.3f, 1.0f) : 1.0f;
        made.m_twinkleScaleSpan = scales ? dice.Between(0.1f, 1.0f) : 0.0f;

        this->SetPlace(dice);
        this->SetCurves(dice);
        this->SetParticles(particles, view, dice);
    }

    const C44Matrix* FrameOfReference() const { return this->m_kind.space == Kind::SPACE_FRAME ? &this->frame : nullptr; }
    const Kind& GetKind() const { return this->m_kind; }

    private:
    Kind m_kind;
    Curve<C3Vector> m_colors;
    Curve<fixed16> m_alphas;
    Curve<C2Vector> m_sizes;
    Curve<uint16_t> m_headCells;
    Curve<uint16_t> m_tailCells;

    void SetPlace(Dice& dice) {
        const auto turn = [&dice](C44Matrix& matrix) {
            matrix.Translate(EYE + dice.Vector(20.0f));
            matrix.RotateAroundZ(dice.Between(0.0f, 6.0f));
            matrix.RotateAroundX(dice.Between(0.0f, 6.0f));
        };
        turn(this->frame);
        turn(this->emitter.m_xform);
        this->emitter.m_xformScale = dice.Between(0.2f, 3.0f);
        this->emitter.m_xform.Scale(this->emitter.m_xformScale);
    }

    /// @param count  of keys; the first is for a birth, the last for a death
    template<typename Value, typename Roll>
    static const M2PartTrack<Value>* SetKeys(Curve<Value>& curve, uint32_t count, int32_t middle, Dice& dice, Roll&& roll) {
        int32_t time = 0;

        for (uint32_t i = 0; i < count; i++) {
            curve.times[i].m_value = static_cast<int16_t>(i && i == count - 1 ? KEY_UNIT : count == 3 && i ? middle : time);
            curve.values[i] = roll();
            // Now and then the next key is at the same time.
            time += dice.Number(5) ? 300 + static_cast<int32_t>(dice.Number(KEY_UNIT / MOST_KEYS - 300)) : 0;
        }

        curve.SetCount(count);
        return &curve.track;
    }

    void SetCurves(Dice& dice) {
        CParticleEmitter2::Params& particle = this->emitter.m_particle;
        const bool shortened = this->m_kind.curves == Kind::CURVES_SHORT;
        const int32_t middle = 1000 + static_cast<int32_t>(dice.Number(KEY_UNIT - 2000));
        const auto count = [&] { return this->m_kind.curves == Kind::CURVES_MANY_KEYS ? 4 + dice.Number(MOST_KEYS - 3) : 1 + dice.Number(3); };
        const uint32_t cells = this->emitter.m_textureRows * this->emitter.m_textureCols;
        particle.colorTrack = SetKeys(this->m_colors, count(), middle, dice, [&dice] {
            const float red = dice.Between(0.0f, 255.0f);
            const float green = dice.Between(0.0f, 255.0f);
            return C3Vector(red, green, dice.Between(0.0f, 255.0f));
        });
        particle.alphaTrack = SetKeys(this->m_alphas, count(), middle, dice, [&dice] {
            fixed16 alpha;
            alpha.m_value = static_cast<int16_t>(dice.Number(KEY_UNIT + 1));
            return alpha;
        });
        particle.scaleTrack = SetKeys(this->m_sizes, count(), middle, dice, [&dice, shortened] {
            const float width = dice.Between(0.02f, 1.5f);
            return C2Vector(width, shortened ? width : dice.Between(0.02f, 1.5f));
        });

        // Without keys the cell is the first, or a random one.
        const auto setCells = [&](Curve<uint16_t>& curve) {
            const uint32_t keys = this->m_kind.cells == Kind::CELLS_CURVES ? count() : 0;
            return SetKeys(curve, keys, middle, dice, [&dice, cells] { return static_cast<uint16_t>(dice.Number(cells)); });
        };
        particle.headCellTrack = setCells(this->m_headCells);
        particle.tailCellTrack = setCells(this->m_tailCells);

        if (shortened) {
            this->emitter.DetermineIfSimple();
        }

        if (this->m_kind.replaced) {
            const auto color = [&dice] { return CImVector(static_cast<uint8_t>(dice.Number(256)), static_cast<uint8_t>(dice.Number(256)), static_cast<uint8_t>(dice.Number(256)), 255); };
            const CImVector first = color();
            const CImVector second = color();
            this->emitter.SetParticleColors(first, second, color());
        }
    }

    void SetParticles(uint32_t count, const C44Matrix& view, Dice& dice) {
        CParticleEmitter2::ParticleXform xform;
        this->emitter.RenderParticlesPrep(this->FrameOfReference(), view, xform);
        const C44Matrix fromView = xform.m_particle.AffineInverse();
        this->emitter.m_particles.SetCount(count);
        this->emitter.m_liveList.SetCount(count);

        for (uint32_t i = 0; i < count; i++) {
            CParticle2& particle = this->emitter.m_particles[i];
            const float depth = dice.Between(1.0f, 40.0f);
            const float across = depth * tanf(FIELD_OF_VIEW * 0.5f);
            particle.m_position = C3Vector(dice.Between(-across, across), dice.Between(-across, across) / ASPECT, depth) * fromView;
            particle.m_velocity = dice.Number(12) ? dice.Vector(4.0f) : C3Vector(0.0f, 0.0f, 0.0f);
            particle.m_lifeSeed.m_value = static_cast<int16_t>(static_cast<int32_t>(dice.Number(65535)) - KEY_UNIT);
            particle.m_randomSeed = static_cast<uint16_t>(dice.Number(65536));
            const float life = static_cast<float>(particle.m_lifeSeed.m_value) * this->emitter.m_particle.lifeVariation / static_cast<float>(KEY_UNIT) + this->emitter.m_particle.life;
            // Some have just been born.
            particle.m_age = dice.Number(12) ? dice.Between(0.0f, 0.999f) * std::max(life, 0.001f) : 0.0f;
            // Not in the order of their memory.
            this->emitter.m_liveList[i] = (i * 7) % count;
        }
    }
};

/** The view as an emitter gets it: turned as the camera is, and the emitter moves to the eye by itself. */
C44Matrix TurnedView() {
    C44Matrix view;
    GxuXformCreateLookAtSgCompat(C3Vector(0.0f, 0.0f, 0.0f), C3Vector(8.0f, 3.0f, -2.5f), C3Vector(0.0f, 0.0f, 1.0f), view);
    return view;
}

// ---- The corners

/** GxVBF_PCT. */
struct Vertex {
    C3Vector position;
    CImVector color;
    C2Vector texcoord;
};

static_assert(sizeof(Vertex) == 24);

/** What the program writes of a corner (ReadParticles.hlsl). */
struct CornerRow {
    C3Vector position;
    float u;
    float v;
    float spare[3];
    /// Red first.
    std::array<float, 4> color;
};

static_assert(sizeof(CornerRow) == 48);

/** ReadParticlesPush of ReadParticles.hlsl. */
struct ReadPush {
    GxVk::GpuPointer<GxVk::TablesGpu> tables;
    uint32_t view = 0;
    uint32_t pass = 0;
    GxVk::GpuPointer<CornerRow> corners;
    uint32_t first = 0;
    uint32_t emitter = 0;
    uint32_t count = 0;
};

using Quad = std::array<CornerRow, CParticleEmitter2::VERTICES_PER_QUAD>;

/** How far the corners are from the game's, at most, and what was compared. */
struct Differences {
    float pixels = 0.0f;
    float color = 0.0f;
    float texcoord = 0.0f;
    uint32_t emitters = 0;
    uint32_t quads = 0;
    uint32_t hidden = 0;
    /// Emitters that do not show the same quads.
    uint32_t others = 0;

    void Print(const char* name) const {
        printf("%-28s %6u emitters %8u quads, %6u hidden: %.5f pixels of %.0f lines, color %.3f of 255, texture %.7f, %u emitters with other quads%s\n", name, this->emitters, this->quads, this->hidden, this->pixels,
            PICTURE_HEIGHT, this->color, this->texcoord, this->others, this->Alike() ? "" : ": TOO DIFFERENT");
        fflush(stdout);
    }

    bool Alike() const {
        return this->pixels <= LARGEST_PIXELS && this->color <= 1.0f && this->texcoord <= LARGEST_TEXCOORD && !this->others;
    }

    void Add(const Differences& more) {
        this->pixels = std::max(this->pixels, more.pixels);
        this->color = std::max(this->color, more.color);
        this->texcoord = std::max(this->texcoord, more.texcoord);
        this->emitters += more.emitters;
        this->quads += more.quads;
        this->hidden += more.hidden;
        this->others += more.others;
    }
};

/** An emitter whose corners are asked of both. */
struct Asked {
    CParticleEmitter2* emitter;
    const C44Matrix* frameOfReference;
};

CGxDeviceVulkan& Device() {
    return *static_cast<CGxDeviceVulkan*>(g_theGxDevicePtr);
}

/** Two that are as large as nothing look alike, whatever they are made of. */
bool Shows(const Quad& quad) {
    return std::any_of(quad.begin() + 1, quad.end(), [&](const CornerRow& corner) { return (corner.position - quad[0].position).Mag() > 0.000001f; });
}

std::vector<Quad> ShownQuads(std::span<const CornerRow> corners) {
    std::vector<Quad> quads;

    for (size_t i = 0; i + 4 <= corners.size(); i += 4) {
        const Quad quad = { corners[i], corners[i + 1], corners[i + 2], corners[i + 3] };

        if (Shows(quad)) {
            quads.push_back(quad);
        }
    }

    return quads;
}

/** The corners the game writes, as the program would. */
std::vector<CornerRow> GameCorners(const Asked& asked, const C44Matrix& view) {
    CParticleEmitter2& emitter = *asked.emitter;
    const uint32_t materialFlags = emitter.m_particle.material.flags;
    emitter.m_particle.material.flags &= ~CParticleMat::FLAGS::LIT;
    std::vector<Vertex> vertices(emitter.GetDrawnParticles() * emitter.m_vertsPerParticle);
    std::vector<CSortableParticleRecord> records(emitter.GetSortRecords() + 1);
    const CAaBox bounds = emitter.m_worldBounds;
    vertices.resize(emitter.WriteVertices(asked.frameOfReference, view, view.AffineInverse(), vertices.data(), records.data()));
    emitter.m_worldBounds = bounds;
    emitter.m_particle.material.flags = materialFlags;

    std::vector<CornerRow> corners;

    for (const Vertex& vertex : vertices) {
        const CImVector& color = vertex.color;
        corners.push_back({ vertex.position, vertex.texcoord.x, vertex.texcoord.y, {}, { static_cast<float>(color.r), static_cast<float>(color.g), static_cast<float>(color.b), static_cast<float>(color.a) } });
    }

    return corners;
}

/** How far apart the two show in the picture. A corner outside of it moves the edges inside of it by less than itself. */
float PixelsApart(const C3Vector& game, const C3Vector& ours) {
    const float depth = std::max(std::fabs(game.z), NEAR_PLANE);
    const float halfHeight = depth * tanf(FIELD_OF_VIEW * 0.5f);
    const float outside = std::max({ std::fabs(game.x) / (halfHeight * ASPECT), std::fabs(game.y) / halfHeight, 1.0f });
    return (game - ours).Mag() / halfHeight * PICTURE_HEIGHT * 0.5f / outside;
}

Differences CompareCorners(std::span<const CornerRow> game, std::span<const CornerRow> ours) {
    Differences result;
    const std::vector<Quad> expected = ShownQuads(game);
    const std::vector<Quad> made = ShownQuads(ours);
    result.emitters = 1;
    result.quads = static_cast<uint32_t>(expected.size());
    result.hidden = static_cast<uint32_t>(ours.size() / 4 - made.size());
    result.others = expected.size() != made.size();

    for (size_t i = 0; i < std::min(expected.size(), made.size()); i++) {
        for (uint32_t corner = 0; corner < 4; corner++) {
            const CornerRow& a = expected[i][corner];
            const CornerRow& b = made[i][corner];
            result.pixels = std::max(result.pixels, PixelsApart(a.position, b.position));
            result.texcoord = std::max({ result.texcoord, std::fabs(a.u - b.u), std::fabs(a.v - b.v) });

            for (uint32_t channel = 0; channel < 4; channel++) {
                result.color = std::max(result.color, std::fabs(a.color[channel] - b.color[channel] * 255.0f));
            }
        }
    }

    return result;
}

/**
 * Has the program make the corners of the emitters, one after the other in the order they are asked in, and waits for them.
 *
 * @return nothing when there is no memory for them
 */
std::vector<std::vector<CornerRow>> OurCorners(std::span<const Asked> asked, const C44Matrix& view) {
    CGxDeviceVulkan& device = Device();
    auto& renderer = *static_cast<WorldRendererVulkan*>(device.World());
    uint32_t particles = 0;
    uint32_t rows = 0;

    for (const Asked& one : asked) {
        particles += one.emitter->GetDrawnParticles();
        rows += one.emitter->GetDrawnParticles() * one.emitter->m_vertsPerParticle;
    }

    ParticleRoom room;

    if (!rows || !renderer.AddParticles(room, particles, static_cast<uint32_t>(asked.size()))) {
        return {};
    }

    std::vector<ParticleStyleNumber> styles;
    std::vector<CSortableParticleRecord> records;
    uint32_t first = 0;

    for (uint32_t i = 0; i < asked.size(); i++) {
        CParticleEmitter2& emitter = *asked[i].emitter;
        CParticleEmitter2::ParticleXform xform;
        emitter.RenderParticlesPrep(asked[i].frameOfReference, view, xform);
        records.resize(emitter.GetSortRecords() + 1);
        emitter.WriteParticles(xform, room.particles.data() + first, records.data());
        styles.push_back(renderer.CreateParticleStyle(ParticleRecords::MakeStyle(emitter)));
        ParticleRecords::Setting setting;
        setting.style = renderer.NumberInRecord(styles.back().value);
        setting.firstParticle = room.firstParticle + first;
        room.emitters[i] = ParticleRecords::MakeEmitter(emitter, xform, setting);
        first += emitter.GetDrawnParticles();
    }

    const GxVk::Program* program = device.m_pipelines.GetProgram(GxVk::Shaders::ReadParticles, sizeof(GxVk::Shaders::ReadParticles), "ReadParticles", nullptr, 0);
    GxVk::Buffer buffer = device.m_vk.CreateBuffer(sizeof(CornerRow) * rows, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, GxVk::BufferMemory::Readback, "RenderBench corners");
    ReadPush push;
    push.tables.address = renderer.Tables().Root();
    push.corners.address = buffer.address;
    std::vector<std::vector<CornerRow>> corners;

    if (program && buffer.handle && push.tables.address) {
        device.IPassEnd();
        const VkCommandBuffer commands = device.m_frames.Commands();
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, device.m_pipelines.GetCompute(program));

        for (uint32_t i = 0; i < asked.size(); i++) {
            push.emitter = room.firstEmitter + i;
            push.count = asked[i].emitter->GetDrawnParticles() * asked[i].emitter->m_vertsPerParticle;
            vkCmdPushConstants(commands, device.m_bindless.Layout(), GxVk::Bindless::PUSH_STAGES, 0, sizeof(push), &push);
            vkCmdDispatch(commands, (push.count + 63) / 64, 1, 1);
            push.first += push.count;
        }

        device.m_frames.Finish();
        const std::span<CornerRow> read = GxVk::MappedRecords<CornerRow>(buffer);
        size_t start = 0;

        for (const Asked& one : asked) {
            const size_t count = one.emitter->GetDrawnParticles() * one.emitter->m_vertsPerParticle;
            const std::span<CornerRow> own = read.subspan(start, count);
            corners.emplace_back(own.begin(), own.end());
            start += count;
        }
    }

    device.m_vk.DestroyBuffer(buffer);

    for (const ParticleStyleNumber style : styles) {
        renderer.DestroyParticleStyle(style);
    }

    return corners;
}

bool CheckKinds() {
    static constexpr uint32_t EMITTERS = 6000;
    static constexpr uint32_t PARTICLES = 24;
    const C44Matrix view = TurnedView();
    // Fills the numbers of the twinkle.
    ParticleSystemManager::GetInstance();
    Dice dice(1);
    std::vector<std::unique_ptr<TestEmitter>> emitters;
    std::vector<Asked> asked;

    for (uint32_t i = 0; i < EMITTERS; i++) {
        const CParticleMat material = { GxBlend_Alpha, CParticleMat::FLAGS::NONE };
        emitters.push_back(std::make_unique<TestEmitter>(RollKind(dice), material, 1 + dice.Number(PARTICLES), view, dice));
        asked.push_back({ &emitters.back()->emitter, emitters.back()->FrameOfReference() });
    }

    const std::vector<std::vector<CornerRow>> ours = OurCorners(asked, view);

    if (ours.empty()) {
        puts("the program gives no corner");
        return false;
    }

    std::vector<Differences> found;

    for (uint32_t i = 0; i < EMITTERS; i++) {
        found.push_back(CompareCorners(GameCorners(asked[i], view), ours[i]));
    }

    const auto sum = [&](const char* name, auto&& belongs) {
        Differences total;

        for (uint32_t i = 0; i < EMITTERS; i++) {
            if (belongs(emitters[i]->GetKind(), emitters[i]->emitter)) {
                total.Add(found[i]);
            }
        }

        total.Print(name);
        return total.Alike() && total.quads;
    };
    using Emitter = CParticleEmitter2;
    bool alike = sum("all", [](const Kind&, const Emitter&) { return true; });
    alike &= sum("flat", [](const Kind& kind, const Emitter&) { return kind.head == Kind::HEAD_FLAT && !kind.tail && kind.spin < Kind::SPIN_SAME; });
    alike &= sum("flat, turning", [](const Kind& kind, const Emitter&) { return kind.head == Kind::HEAD_FLAT && !kind.tail && kind.spin >= Kind::SPIN_SAME; });
    alike &= sum("flat, turning both ways", [](const Kind& kind, const Emitter&) { return kind.head == Kind::HEAD_FLAT && !kind.tail && kind.spin == Kind::SPIN_BOTH_WAYS; });
    alike &= sum("along their way", [](const Kind& kind, const Emitter&) { return kind.head == Kind::HEAD_ALONG && !kind.tail; });
    alike &= sum("tilted", [](const Kind& kind, const Emitter&) { return kind.head == Kind::HEAD_TILTED && !kind.tail && kind.spin < Kind::SPIN_SAME; });
    alike &= sum("tilted, turning", [](const Kind& kind, const Emitter&) { return kind.head == Kind::HEAD_TILTED && !kind.tail && kind.spin >= Kind::SPIN_SAME; });
    alike &= sum("tilted, along their way", [](const Kind& kind, const Emitter&) { return kind.head == Kind::HEAD_ALONG_TILTED && !kind.tail; });
    alike &= sum("tail alone", [](const Kind& kind, const Emitter&) { return !kind.head && kind.tail == Kind::TAIL_FULL; });
    alike &= sum("tail alone, short at birth", [](const Kind& kind, const Emitter&) { return !kind.head && kind.tail == Kind::TAIL_CLAMPED; });
    alike &= sum("head and tail", [](const Kind& kind, const Emitter&) { return kind.head && kind.tail; });
    alike &= sum("short curves", [](const Kind&, const Emitter& emitter) { return (emitter.m_flags & RUNTIME_FLAGS::SIMPLE_TRACKS) != 0; });
    alike &= sum("long curves, 1 to 3 keys", [](const Kind& kind, const Emitter&) { return kind.curves == Kind::CURVES_FEW_KEYS; });
    alike &= sum("long curves, 4 to 6 keys", [](const Kind& kind, const Emitter&) { return kind.curves == Kind::CURVES_MANY_KEYS; });
    alike &= sum("colours given", [](const Kind& kind, const Emitter&) { return kind.replaced; });
    alike &= sum("cells of curves", [](const Kind& kind, const Emitter&) { return kind.cells == Kind::CELLS_CURVES; });
    alike &= sum("random cells", [](const Kind& kind, const Emitter&) { return kind.cells == Kind::CELLS_RANDOM; });
    alike &= sum("sizes vary", [](const Kind& kind, const Emitter&) { return kind.sizes == Kind::SIZES_VARY; });
    alike &= sum("widths and heights vary", [](const Kind& kind, const Emitter&) { return kind.sizes == Kind::SIZES_APART; });
    alike &= sum("twinkle hides", [](const Kind& kind, const Emitter&) { return kind.twinkle == Kind::TWINKLE_HIDES; });
    alike &= sum("twinkle scales", [](const Kind& kind, const Emitter&) { return kind.twinkle == Kind::TWINKLE_SCALES; });
    alike &= sum("in the space of a model", [](const Kind& kind, const Emitter&) { return kind.space == Kind::SPACE_MODEL; });
    alike &= sum("on something that moves", [](const Kind& kind, const Emitter&) { return kind.space == Kind::SPACE_FRAME; });
    alike &= sum("sorted", [](const Kind& kind, const Emitter&) { return kind.sorted; });
    return alike;
}

} // namespace

PARTICLES_STATE ParticlesPaint(const std::string& folder) {
    if (!g_theGxDevicePtr->World()) {
        puts("the renderer is missing");
        return PARTICLES_DIFFERENT;
    }

    return CheckKinds() ? PARTICLES_ALIKE : PARTICLES_DIFFERENT;
}

static void AskEmitter(std::vector<Asked>& asked, CParticleEmitter2* emitter, const CM2Model* model) {
    if (!emitter->IsModelEmitter() && emitter->GetDrawnParticles() && emitter->m_vertsPerParticle) {
        asked.push_back({ emitter, model->m_frameOfReference });
    }

    for (uint32_t i = 0; i < emitter->GetChildEmitterCount(); i++) {
        AskEmitter(asked, emitter->GetChildEmitter(i), model);
    }
}

bool ParticlesCheckScene(const char* scene) {
    CM2Scene* models = World::s_m2Scene;
    C44Matrix view = models->m_view;
    view.d0 = view.d1 = view.d2 = 0.0f;
    std::vector<Asked> asked;

    for (const CM2Model* model = models->m_modelList; model; model = model->m_sceneNext) {
        for (uint32_t i = 0; model->m_particleEmitters && i < model->m_shared->m_data->particles.count; i++) {
            AskEmitter(asked, model->m_particleEmitters[i], model);
        }
    }

    if (asked.empty()) {
        printf("%-28s no particles\n", scene);
        return true;
    }

    const std::vector<std::vector<CornerRow>> ours = OurCorners(asked, view);
    Differences total;

    for (size_t i = 0; i < ours.size(); i++) {
        total.Add(CompareCorners(GameCorners(asked[i], view), ours[i]));
    }

    total.Print(scene);
    return total.quads && total.Alike();
}
