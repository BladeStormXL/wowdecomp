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
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/graphics/particles/GfxSingletonManager.h"
#include "engine/graphics/particles/ParticleRecords.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"
#include "engine/math/geometry/CiRect.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2LightRecords.h"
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
    /// The scale of its bone: a file may bring it to nothing.
    enum SCALE { SCALE_WHOLE, SCALE_NONE, SCALE_FLAT, SCALES };
    /// The last two keys of the stuck ones are at one time: the game divides by nothing there.
    enum TRACKS { TRACKS_WHOLE, TRACKS_FEW_TIMES, TRACKS_STUCK, TRACKS_COUNT };

    uint32_t head = HEAD_FLAT;
    uint32_t tail = TAIL_NONE;
    uint32_t spin = SPIN_NONE;
    uint32_t curves = CURVES_SHORT;
    uint32_t cells = CELLS_NONE;
    uint32_t sizes = SIZES_SAME;
    uint32_t twinkle = TWINKLE_NONE;
    uint32_t space = SPACE_WORLD;
    uint32_t scale = SCALE_WHOLE;
    uint32_t tracks = TRACKS_WHOLE;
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
    kind.scale = dice.Number(8) ? Kind::SCALE_WHOLE : 1 + dice.Number(Kind::SCALES - 1);
    kind.tracks = kind.curves != Kind::CURVES_SHORT && !kind.replaced && !dice.Number(8) ? 1 + dice.Number(Kind::TRACKS_COUNT - 1) : Kind::TRACKS_WHOLE;
    return kind;
}

/** How large the particles are, how far from the eye, and how much hides what is behind them. */
struct Extent {
    float largest = 1.5f;
    float nearest = 1.0f;
    float farthest = 40.0f;
    float leastAlpha = 0.0f;
};

/** The keys of one emitter, and what the emitter is. It never moves. */
class TestEmitter {
    public:
    CPlaneParticleEmitter emitter;
    C44Matrix frame;

    TestEmitter(const Kind& kind, const CParticleMat& material, uint32_t particles, const Extent& extent, const C44Matrix& view, Dice& dice) : m_kind(kind), m_extent(extent) {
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
        made.m_alphaScale = dice.Between(std::max(extent.leastAlpha, 0.3f), 1.0f);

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

    /** The game reads what lies behind the times when a track has fewer than values: the right answer is that of whole tracks. */
    void DropValuesWithoutTime() {
        const auto drop = [](auto& curve) { curve.track.m_values.count = std::min(curve.track.m_values.count, curve.track.m_times.count); };
        drop(this->m_colors);
        drop(this->m_alphas);
        drop(this->m_sizes);
        drop(this->m_headCells);
        drop(this->m_tailCells);
    }

    private:
    Kind m_kind;
    Extent m_extent;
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
        this->emitter.m_xformScale = this->m_kind.scale == Kind::SCALE_NONE ? 0.0f : dice.Between(0.2f, 3.0f);
        this->emitter.m_xform.Scale(this->emitter.m_xformScale);

        if (this->m_kind.scale == Kind::SCALE_FLAT) {
            // The axis of a tilted head, or one of those its quad is made of.
            const uint32_t axis = dice.Number(3);
            const C3Vector scale(axis == 0 ? 0.0f : 1.0f, axis == 1 ? 0.0f : 1.0f, axis == 2 ? 0.0f : 1.0f);
            this->emitter.m_xform.Scale(scale);
            this->frame.Scale(scale);
            this->emitter.m_xformScale *= scale.x;
        } else if (this->m_kind.scale == Kind::SCALE_NONE) {
            this->frame.Scale(0.0f);
        }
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
        particle.alphaTrack = SetKeys(this->m_alphas, count(), middle, dice, [&] {
            fixed16 alpha;
            alpha.m_value = static_cast<int16_t>(dice.Between(this->m_extent.leastAlpha, 1.0f) * static_cast<float>(KEY_UNIT));
            return alpha;
        });
        particle.scaleTrack = SetKeys(this->m_sizes, count(), middle, dice, [&, shortened] {
            const float width = dice.Between(0.02f, this->m_extent.largest);
            return C2Vector(width, shortened ? width : dice.Between(0.02f, this->m_extent.largest));
        });

        // Without keys the cell is the first, or a random one.
        const auto setCells = [&](Curve<uint16_t>& curve) {
            const uint32_t keys = this->m_kind.cells == Kind::CELLS_CURVES ? count() : 0;
            return SetKeys(curve, keys, middle, dice, [&dice, cells] { return static_cast<uint16_t>(dice.Number(cells)); });
        };
        particle.headCellTrack = setCells(this->m_headCells);
        particle.tailCellTrack = setCells(this->m_tailCells);

        if (this->m_kind.tracks != Kind::TRACKS_WHOLE) {
            const bool stuck = this->m_kind.tracks == Kind::TRACKS_STUCK;
            const auto drop = [&dice, stuck](auto& curve) {
                uint32_t& times = curve.track.m_times.count;
                times -= !stuck && times > 1 ? 1 + dice.Number(times - 1) : 0;

                if (times > 1) {
                    const int32_t before = curve.times[times - 2].m_value;
                    curve.times[times - 1].m_value = static_cast<int16_t>(stuck ? before : std::max<int32_t>(curve.times[times - 1].m_value, before + 100));
                }
            };
            drop(this->m_colors);
            drop(this->m_alphas);
            drop(this->m_sizes);
            drop(this->m_headCells);
            drop(this->m_tailCells);
        }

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
        // There is no way back into a space without a size.
        const bool flat = this->m_kind.scale != Kind::SCALE_WHOLE && this->m_kind.space != Kind::SPACE_WORLD;
        const C44Matrix fromView = flat ? C44Matrix() : xform.m_particle.AffineInverse();
        this->emitter.m_particles.SetCount(count);
        this->emitter.m_liveList.SetCount(count);

        for (uint32_t i = 0; i < count; i++) {
            CParticle2& particle = this->emitter.m_particles[i];
            const float depth = dice.Between(this->m_extent.nearest, this->m_extent.farthest);
            const float across = depth * tanf(FIELD_OF_VIEW * 0.5f);
            particle.m_position = C3Vector(dice.Between(-across, across), dice.Between(-across, across) / ASPECT, depth) * fromView;
            particle.m_velocity = dice.Number(12) ? dice.Vector(4.0f) : C3Vector(0.0f, 0.0f, 0.0f);
            particle.m_lifeSeed.m_value = static_cast<int16_t>(static_cast<int32_t>(dice.Number(65535)) - KEY_UNIT);
            particle.m_randomSeed = static_cast<uint16_t>(dice.Number(65536));
            const float life = static_cast<float>(particle.m_lifeSeed.m_value) * this->emitter.m_particle.lifeVariation / static_cast<float>(KEY_UNIT) + this->emitter.m_particle.life;
            // Some have just been born, and some are at the end of their life or past it.
            const uint32_t stage = dice.Number(24);
            const float whole = std::max(life, 0.001f);
            particle.m_age = stage > 3 ? dice.Between(0.0f, 0.999f) * whole : stage > 1 ? 0.0f : stage ? whole : dice.Between(1.0f, 1.3f) * whole;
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
    /// Corners with a number that is none.
    uint32_t broken = 0;

    void Print(const char* name) const {
        printf("%-28s %6u emitters %8u quads, %6u hidden: %.5f pixels of %.0f lines, color %.3f of 255, texture %.7f, %u emitters with other quads, %u broken corners%s\n", name, this->emitters, this->quads, this->hidden, this->pixels,
            PICTURE_HEIGHT, this->color, this->texcoord, this->others, this->broken, this->Alike() ? "" : ": TOO DIFFERENT");
        fflush(stdout);
    }

    bool Alike() const {
        return this->pixels <= LARGEST_PIXELS && this->color <= 1.0f && this->texcoord <= LARGEST_TEXCOORD && !this->others && !this->broken;
    }

    void Add(const Differences& more) {
        this->pixels = std::max(this->pixels, more.pixels);
        this->color = std::max(this->color, more.color);
        this->texcoord = std::max(this->texcoord, more.texcoord);
        this->emitters += more.emitters;
        this->quads += more.quads;
        this->hidden += more.hidden;
        this->others += more.others;
        this->broken += more.broken;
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

bool IsWhole(const CornerRow& corner) {
    const float numbers[] = { corner.position.x, corner.position.y, corner.position.z, corner.u, corner.v, corner.color[0], corner.color[1], corner.color[2], corner.color[3] };
    return std::all_of(std::begin(numbers), std::end(numbers), [](float number) { return std::isfinite(number); });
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

uint32_t CountBroken(std::span<const CornerRow> corners) {
    return static_cast<uint32_t>(std::count_if(corners.begin(), corners.end(), [](const CornerRow& corner) { return !IsWhole(corner); }));
}

Differences CompareCorners(std::span<const CornerRow> game, std::span<const CornerRow> ours) {
    Differences result;
    const std::vector<Quad> expected = ShownQuads(game);
    const std::vector<Quad> made = ShownQuads(ours);
    result.emitters = 1;
    result.quads = static_cast<uint32_t>(expected.size());
    result.hidden = static_cast<uint32_t>(ours.size() / 4 - made.size());
    result.others = expected.size() != made.size();
    // No comparison is false for them.
    result.broken = CountBroken(ours) + CountBroken(game);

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
        setting.style = styles.back().value;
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
    Dice dice(1);
    std::vector<std::unique_ptr<TestEmitter>> emitters;
    std::vector<Asked> asked;

    for (uint32_t i = 0; i < EMITTERS; i++) {
        const CParticleMat material = { GxBlend_Alpha, CParticleMat::FLAGS::NONE };
        emitters.push_back(std::make_unique<TestEmitter>(RollKind(dice), material, 1 + dice.Number(PARTICLES), Extent(), view, dice));
        asked.push_back({ &emitters.back()->emitter, emitters.back()->FrameOfReference() });
    }

    const std::vector<std::vector<CornerRow>> ours = OurCorners(asked, view);

    if (ours.empty()) {
        puts("the program gives no corner");
        return false;
    }

    std::vector<Differences> found;

    for (uint32_t i = 0; i < EMITTERS; i++) {
        if (emitters[i]->GetKind().tracks == Kind::TRACKS_FEW_TIMES) {
            emitters[i]->DropValuesWithoutTime();
        }

        if (emitters[i]->GetKind().tracks == Kind::TRACKS_STUCK) {
            // Nothing to compare with, but the program has to give numbers.
            found.push_back({ .emitters = 1, .hidden = static_cast<uint32_t>(ours[i].size() / 4), .broken = CountBroken(ours[i]) });
        } else {
            found.push_back(CompareCorners(GameCorners(asked[i], view), ours[i]));
        }
    }

    const auto sum = [&](const char* name, auto&& belongs) {
        Differences total;

        for (uint32_t i = 0; i < EMITTERS; i++) {
            if (belongs(emitters[i]->GetKind(), emitters[i]->emitter)) {
                total.Add(found[i]);
            }
        }

        total.Print(name);
        return total.Alike() && (total.quads || total.hidden);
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
    alike &= sum("scaled to nothing", [](const Kind& kind, const Emitter&) { return kind.scale == Kind::SCALE_NONE && kind.space != Kind::SPACE_WORLD; });
    alike &= sum("one flat axis", [](const Kind& kind, const Emitter&) { return kind.scale == Kind::SCALE_FLAT && kind.space != Kind::SPACE_WORLD; });
    alike &= sum("fewer times than values", [](const Kind& kind, const Emitter&) { return kind.tracks == Kind::TRACKS_FEW_TIMES; });
    alike &= sum("two keys at one time", [](const Kind& kind, const Emitter&) { return kind.tracks == Kind::TRACKS_STUCK; });
    alike &= sum("sorted", [](const Kind& kind, const Emitter&) { return kind.sorted; });
    return alike;
}

// ---- The pictures

constexpr uint32_t TEXTURE_SIZE = 128;
constexpr uint32_t MOST_LIGHTS = 4;
constexpr uint32_t LARGEST_DIFFERENCE = 1;
/// The pixels that may be further apart, of a million: with corners some ten thousandths of a pixel from the game's, an edge falls
/// on the other side of the middle of a pixel here and there. Each sample of a pixel has edges of its own.
constexpr uint32_t MOST_EDGES = 10;
/// Those that may be apart at all among close lights: taken at the wrong place of a pixel, the light is off by little, but at every edge.
constexpr uint32_t MOST_APART = 100;
const CImVector CLEAR_COLOR(70, 40, 30, 90);
constexpr float LIGHT_COLORS[MOST_LIGHTS][3] = { { 1.0f, 0.6f, 0.2f }, { 0.2f, 0.5f, 1.0f }, { 0.3f, 0.9f, 0.3f }, { 0.8f, 0.1f, 0.7f } };

CGxTex* s_texture;

/** How the emitters of a picture are drawn. */
struct Look {
    EGxBlend blend = GxBlend_Alpha;
    bool lit = false;
    bool fog = false;
    /// Point lights of the first light setting; the second has one less.
    uint32_t lights = 0;
    /// Of a model that fades.
    float alpha = 1.0f;
    /// Small particles with strong lights among them: their light is another one from corner to corner, and with several samples a
    /// pixel shows where it is taken.
    bool closeLights = false;
    /// Every other emitter adds, whatever the blend is.
    bool joined = false;

    Look Of(size_t emitter) const {
        Look look = *this;
        look.blend = this->joined && emitter % 2 ? GxBlend_Add : this->blend;
        return look;
    }

    bool Fades() const { return this->alpha < 1.0f; }

    CParticleMat Material() const {
        const bool solid = this->blend == GxBlend_Opaque || this->blend == GxBlend_AlphaKey;
        return { static_cast<uint32_t>(this->blend), (this->lit ? CParticleMat::FLAGS::LIT : 0u) | (this->fog ? CParticleMat::FLAGS::FOGGED : 0u) | (solid ? CParticleMat::FLAGS::DEPTH_WRITE : 0u) };
    }

    std::string Name() const {
        static constexpr const char* BLENDS[] = { "opaque", "key", "alpha", "add", "mod", "mod2x" };
        std::string name = this->blend == GxBlend_NoAlphaAdd ? "no-alpha-add" : BLENDS[this->blend];
        name += this->lit ? "-lit" : "";
        name += this->fog ? "-fog" : "";
        name += this->lights ? "-" + std::to_string(this->lights) + "-lights" : "";
        name += this->closeLights ? "-close" : "";
        name += this->joined ? "-joined" : "";
        return name + (this->Fades() ? "-fading" : "");
    }
};

std::vector<Look> MakeLooks() {
    std::vector<Look> looks;

    for (const EGxBlend blend : { GxBlend_Opaque, GxBlend_AlphaKey, GxBlend_Alpha, GxBlend_Add, GxBlend_NoAlphaAdd, GxBlend_Mod, GxBlend_Mod2x }) {
        looks.push_back({ .blend = blend });
        looks.push_back({ .blend = blend, .fog = true });
        looks.push_back({ .blend = blend, .lit = true });
        looks.push_back({ .blend = blend, .lit = true, .fog = true, .lights = 1 });
        looks.push_back({ .blend = blend, .lit = true, .fog = true, .lights = 2 });
        looks.push_back({ .blend = blend, .lit = true, .lights = 3 });
        looks.push_back({ .blend = blend, .lit = true, .fog = true, .lights = 4 });

        if (blend == GxBlend_Opaque || blend == GxBlend_AlphaKey) {
            looks.push_back({ .blend = blend, .fog = true, .alpha = 0.6f });
            looks.push_back({ .blend = blend, .lit = true, .lights = 2, .alpha = 0.35f });
        }
    }

    looks.push_back({ .blend = GxBlend_Alpha, .lit = true, .lights = 4, .closeLights = true });
    looks.push_back({ .blend = GxBlend_Add, .lit = true, .lights = 4, .closeLights = true });

    if (g_theGxDevicePtr->World()->JoinsParticles()) {
        looks.push_back({ .joined = true });
        looks.push_back({ .lit = true, .fog = true, .lights = 3, .joined = true });
    }

    return looks;
}

/** A light setting of the game with its point lights. It never moves. */
class TestLighting {
    public:
    CM2Lighting lighting;

    TestLighting(uint32_t count, bool fog, bool close, Dice& dice) {
        this->lighting.m_sunDir = C3Vector(dice.Between(-0.5f, 0.5f), dice.Between(-0.5f, 0.5f), dice.Between(0.3f, 1.0f));
        this->lighting.m_sunDiffuse = C3Vector(dice.Between(0.2f, 1.2f), dice.Between(0.2f, 0.9f), dice.Between(0.2f, 0.6f));
        this->lighting.m_sunAmbient = C3Vector(dice.Between(0.1f, 0.4f), dice.Between(0.1f, 0.4f), dice.Between(0.1f, 0.4f));
        this->lighting.m_lightCount = count;

        for (uint32_t i = 0; i < count; i++) {
            CM2Light& light = this->m_lights[i];
            light.m_type = M2LIGHT_POINT;
            light.m_viewPos = C3Vector(dice.Between(-6.0f, 6.0f), dice.Between(-4.0f, 4.0f), dice.Between(2.0f, 25.0f));
            light.m_dirColor = C3Vector(LIGHT_COLORS[i][0], LIGHT_COLORS[i][1], LIGHT_COLORS[i][2]);
            light.m_constantAttenuation = dice.Between(0.0f, 1.0f);
            light.m_linearAttenuation = dice.Between(0.1f, 0.4f);
            light.m_quadraticAttenuation = dice.Between(0.0f, 0.05f);

            if (close) {
                light.m_viewPos = C3Vector(dice.Between(-12.0f, 12.0f), dice.Between(-7.0f, 7.0f), dice.Between(24.0f, 28.0f));
                light.m_dirColor = light.m_dirColor * 4.0f;
                light.m_constantAttenuation = 0.05f;
                light.m_linearAttenuation = 0.0f;
                light.m_quadraticAttenuation = 0.6f;
            }
            this->lighting.m_lights[i] = &light;
        }

        if (fog) {
            this->lighting.SetFog(C3Vector(0.6f, dice.Between(0.2f, 0.9f), 0.35f), 4.0f, 45.0f, dice.Between(0.7f, 1.8f));
        } else {
            this->lighting.m_fogScale = 0.0f;
        }
    }

    private:
    std::array<CM2Light, MOST_LIGHTS> m_lights;
};

/** Emitters that are drawn alike but for their light settings, which they have in turns. */
struct Group {
    Look look;
    std::vector<std::unique_ptr<TestLighting>> lightings;
    std::vector<std::unique_ptr<TestEmitter>> emitters;

    CM2Lighting& Lighting(size_t emitter) const { return this->lightings[emitter % this->lightings.size()]->lighting; }
};

Group MakeGroup(const Look& look, uint32_t emitters, uint32_t particles, const Extent& extent, Dice& dice) {
    Group group = { look, {}, {} };
    group.lightings.push_back(std::make_unique<TestLighting>(look.lights, look.fog, look.closeLights, dice));
    group.lightings.push_back(std::make_unique<TestLighting>(look.lights ? look.lights - 1 : 0, look.fog, look.closeLights, dice));

    for (uint32_t i = 0; i < emitters; i++) {
        Kind kind = RollKind(dice);
        // The game has no right picture of the others.
        kind.tracks = Kind::TRACKS_WHOLE;
        group.emitters.push_back(std::make_unique<TestEmitter>(kind, look.Of(i).Material(), particles, extent, TurnedView(), dice));
    }

    return group;
}

/** Tiles, and an alpha that changes everywhere, for each blend to have something to show. Each level has colours of its own. */
void UpdateTexture(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    static std::vector<CImVector> s_level;

    if (command != GxTex_Latch) {
        return;
    }

    s_level.clear();

    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
            const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
            const bool tile = (static_cast<uint32_t>(u * 8.0f) + static_cast<uint32_t>(v * 8.0f)) & 1;
            const float wave = 127.5f + 127.5f * sinf(u * 25.0f) * cosf(v * 19.0f);
            s_level.push_back(CImVector(tile ? 200 : 60, static_cast<uint8_t>(40.0f + 180.0f * u), static_cast<uint8_t>(40.0f + 180.0f * v), static_cast<uint8_t>(wave)));
        }
    }

    texelStrideInBytes = width * sizeof(CImVector);
    texels = s_level.data();
}

void SetCamera() {
    C44Matrix projection;
    GxuXformCreateProjection_SG(FIELD_OF_VIEW, ASPECT, NEAR_PLANE, 200.0f, projection);
    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    GxXformSetProjection(projection);
    GxXformSetView(TurnedView());
    GxXformSet(GxXform_World, C44Matrix());
    CShaderEffect::UpdateProjMatrix();
}

/** What the scene sets before it draws an emitter: the light and the fog of a blend, then its material. */
void SetGameLook(const Look& look, CM2Lighting& lighting) {
    const bool multiplies = look.blend == GxBlend_Mod || look.blend == GxBlend_Mod2x;
    const bool adds = look.blend == GxBlend_Add || look.blend == GxBlend_NoAlphaAdd;
    GxRsSet(GxRs_Texture0, s_texture);
    CShaderEffectManager::GetEffect(look.lit ? "Particle" : "Particle_Unlit")->SetCurrent();
    CShaderEffect::SetLocalLighting(&lighting, look.lit && !multiplies, nullptr);
    CShaderEffect::s_shadowValue = 0;

    const auto byte = [](float value) { return static_cast<uint8_t>(value * 255.0f + 0.5f); };
    const C3Vector& own = lighting.m_fogColor;
    const CImVector fogColor = adds ? CImVector(0, 0, 0, 0)
        : look.blend == GxBlend_Mod ? CImVector(255, 255, 255, 0)
        : look.blend == GxBlend_Mod2x ? CImVector(128, 128, 128, 0)
        : CImVector(byte(own.z), byte(own.y), byte(own.x), 255);

    if (look.fog) {
        CShaderEffect::SetFogParams(lighting.m_fogStart, lighting.m_fogEnd, lighting.m_fogDensity, fogColor);
    }

    CShaderEffect::SetFogEnabled(look.fog);

    const bool solid = look.blend == GxBlend_Opaque || look.blend == GxBlend_AlphaKey;
    GxRsSet(GxRs_ColorWrite, 15);
    GxRsSet(GxRs_BlendingMode, solid && look.Fades() ? GxBlend_Alpha : look.blend);
    CShaderEffect::SetAlphaRef(look.blend == GxBlend_Opaque ? 0.0f : look.blend == GxBlend_AlphaKey ? look.alpha * 0.87843138f : 1.0f / 255.0f);
    GxRsSet(GxRs_Culling, 0);
    GxRsSet(GxRs_DepthTest, 1);
    GxRsSet(GxRs_DepthFunc, GxCmp_LEqual);
    GxRsSet(GxRs_DepthWrite, solid);

    C4Vector diffuse;
    diffuse.x = diffuse.y = diffuse.z = 1.0f;
    diffuse.w = look.alpha;
    CShaderEffect::SetDiffuse(diffuse);
    CShaderEffect::SetEmissive(C4Vector(CImVector(0, 0, 0, 0)));
}

/** With the states there are. */
void DrawGameEmitter(CParticleEmitter2& emitter, const C44Matrix* frameOfReference) {
    static std::vector<CSortableParticleRecord> s_records;
    const C44Matrix view = TurnedView();
    const EGxVertexBufferFormat format = emitter.m_particle.material.flags & CParticleMat::FLAGS::LIT ? GxVBF_PNCT : GxVBF_PCT;
    CGxBuf* buffer = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, GxVertexSize(format), emitter.GetDrawnParticles() * emitter.m_vertsPerParticle);
    void* memory = g_theGxDevicePtr->BufLock(buffer);
    s_records.resize(emitter.GetSortRecords() + 1);
    const uint32_t vertices = emitter.WriteVertices(frameOfReference, view, view.AffineInverse(), memory, s_records.data());
    g_theGxDevicePtr->BufUnlock(buffer, 0);
    buffer->m_hasData = 1;

    if (vertices) {
        CParticleEmitter2::RenderParticleVertices(buffer, format, vertices, vertices / CParticleEmitter2::VERTICES_PER_QUAD * CParticleEmitter2::INDICES_PER_QUAD);
    }
}

void DrawWithGame(const Group& group) {
    for (size_t i = 0; i < group.emitters.size(); i++) {
        SetGameLook(group.look.Of(i), group.Lighting(i));
        DrawGameEmitter(group.emitters[i]->emitter, group.emitters[i]->FrameOfReference());
    }
}

/**
 * All the emitters of a group in one draw.
 *
 * @return false when there was no room for them
 */
bool DrawWithOurs(const Group& group, std::vector<ParticleStyleNumber>& styles) {
    static std::vector<CSortableParticleRecord> s_records;
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    const C44Matrix view = TurnedView();
    uint32_t particles = 0;

    for (const auto& one : group.emitters) {
        particles += one->emitter.GetDrawnParticles();
    }

    std::vector<uint32_t> lights;

    for (const auto& one : group.lightings) {
        const M2LightRecord record = MakeLightRecord(one->lighting);
        lights.push_back(renderer.AddLight(record.light, record.Locals()));
    }

    GxVk::ViewGpu viewRecord = {};
    std::copy_n(&g_theGxDevicePtr->m_projNative.a0, std::size(viewRecord.viewProjection), viewRecord.viewProjection);
    SetRows(viewRecord.toView, view);
    ParticleDraw draw;
    draw.view = renderer.AddView(viewRecord);
    draw.pipeline = ParticleRecords::MakePipeline(group.look.Material(), group.look.Fades());

    if (group.look.joined && !ParticleRecords::JoinPipelines(draw.pipeline, ParticleRecords::MakePipeline(group.look.Of(1).Material(), false), true)) {
        return false;
    }

    draw.indices = CParticleEmitter2::s_indexBuf;
    ParticleRoom room;

    if (!draw.view || !lights[0] || !lights[1] || !renderer.AddParticles(room, particles, static_cast<uint32_t>(group.emitters.size()))) {
        return false;
    }

    uint32_t first = 0;

    for (uint32_t i = 0; i < group.emitters.size(); i++) {
        CParticleEmitter2& emitter = group.emitters[i]->emitter;
        CParticleEmitter2::ParticleXform xform;
        emitter.RenderParticlesPrep(group.emitters[i]->FrameOfReference(), view, xform);
        s_records.resize(emitter.GetSortRecords() + 1);
        emitter.WriteParticles(xform, room.particles.data() + first, s_records.data());
        styles.push_back(renderer.CreateParticleStyle(ParticleRecords::MakeStyle(emitter)));
        ParticleRecords::Setting setting;
        setting.style = styles.back().value;
        setting.light = renderer.NumberInRecord(lights[i % lights.size()]);
        setting.texture = renderer.TextureWord(s_texture);
        setting.firstParticle = room.firstParticle + first;
        setting.alpha = group.look.alpha;
        setting.fog = group.Lighting(i).m_fogScale > 0.0f;
        room.emitters[i] = ParticleRecords::MakeEmitter(emitter, xform, setting);
        room.commands[i] = ParticleRecords::MakeCommand(emitter, room.firstEmitter + i);
        first += emitter.GetDrawnParticles();
    }

    renderer.DrawParticles(draw, room.firstCommand, static_cast<uint32_t>(group.emitters.size()));
    return true;
}

Image ReadImage() {
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    CiRect rect;
    rect.minX = 0;
    rect.minY = 0;
    rect.maxX = static_cast<int32_t>(window.maxX - window.minX);
    rect.maxY = static_cast<int32_t>(window.maxY - window.minY);
    TSGrowableArray<CImVector> pixels;
    GxReadPixels(rect, pixels);

    Image image;
    image.width = static_cast<uint32_t>(rect.maxX);
    image.height = static_cast<uint32_t>(rect.maxY);

    for (uint32_t i = 0; i < pixels.Count(); i++) {
        image.pixels.insert(image.pixels.end(), { pixels[i].b, pixels[i].g, pixels[i].r, pixels[i].a });
    }

    return image;
}

/** How two pictures differ, the alpha of the target included: what is drawn later may read it. */
struct PixelDifferences {
    uint32_t largest = 0;
    uint32_t pixels = 0;
    uint32_t over = 0;
};

PixelDifferences ComparePixels(const Image& a, const Image& b) {
    PixelDifferences result;

    for (size_t i = 0; i + 4 <= std::min(a.pixels.size(), b.pixels.size()); i += 4) {
        uint32_t apart = 0;

        for (size_t channel = 0; channel < 4; channel++) {
            apart = std::max(apart, static_cast<uint32_t>(abs(a.pixels[i + channel] - b.pixels[i + channel])));
        }

        result.largest = std::max(result.largest, apart);
        result.pixels += apart != 0;
        result.over += apart > LARGEST_DIFFERENCE;
    }

    return result;
}

/**
 * One group with both programs, between others that the game draws in the two pictures. In ours, the draw that comes after the
 * group finds the states as those before it left them, and nothing sets them again.
 *
 * @param chunk  the most commands of one call, as on a card that takes fewer; 0 for what this one takes
 * @param total  of all the pictures
 */
bool ComparePicture(const Look& look, uint32_t seed, uint32_t chunk, const std::string& folder, PixelDifferences& total) {
    Dice dice(seed);
    const Extent close = { .largest = 0.5f, .nearest = 3.0f, .farthest = 18.0f };
    const Group behind = MakeGroup({ .blend = GxBlend_Opaque, .fog = true }, 6, 60, { .largest = 1.5f, .nearest = 12.0f, .farthest = 40.0f }, dice);
    const Group before = MakeGroup({ .blend = GxBlend_Alpha, .lit = true, .lights = 3 }, 1, 20, close, dice);
    // Under an alpha key only what is nearly whole shows.
    Extent own = close;
    own.leastAlpha = look.blend == GxBlend_AlphaKey ? 0.95f : 0.0f;
    const Group group = look.closeLights ? MakeGroup(look, 12, 400, { .largest = 0.4f, .nearest = 22.0f, .farthest = 30.0f }, dice) : MakeGroup(look, look.joined ? 60 : 12, 30, own, dice);
    const Group after = MakeGroup({ .blend = GxBlend_Alpha, .lit = true, .lights = 3 }, 1, 20, close, dice);
    const auto drawBefore = [&] {
        SetCamera();
        GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CLEAR_COLOR);
        DrawWithGame(behind);
        DrawWithGame(before);
    };
    const auto drawAfter = [&] { DrawGameEmitter(after.emitters[0]->emitter, after.emitters[0]->FrameOfReference()); };

    drawBefore();
    const Image background = ReadImage();
    drawBefore();
    DrawWithGame(group);
    SetGameLook(before.look, before.Lighting(0));
    drawAfter();
    const Image game = ReadImage();

    uint32_t& limit = Device().m_vk.m_properties.limits.maxDrawIndirectCount;
    const uint32_t most = limit;
    limit = chunk ? chunk : most;
    std::vector<ParticleStyleNumber> styles;
    drawBefore();
    const bool drawn = DrawWithOurs(group, styles);
    drawAfter();
    limit = most;
    const Image ours = ReadImage();

    for (const ParticleStyleNumber style : styles) {
        g_theGxDevicePtr->World()->DestroyParticleStyle(style);
    }

    const PixelDifferences result = ComparePixels(game, ours);
    const PixelDifferences shown = ComparePixels(background, game);
    total = { std::max(total.largest, result.largest), total.pixels + result.pixels, total.over + result.over };
    const uint32_t mostApart = look.closeLights ? static_cast<uint32_t>(MOST_APART * (game.pixels.size() / 4) / 1000000) : UINT32_MAX;
    const bool alike = drawn && shown.over && result.pixels <= mostApart && result.over <= MOST_EDGES * Device().m_targets.samples * (game.pixels.size() / 4) / 1000000 && !game.pixels.empty() && game.pixels.size() == ours.pixels.size();
    printf("%-28s %7u pixels, %6u apart by %u at most, %u by more than %u%s\n", look.Name().c_str(), shown.pixels, result.pixels, result.largest, result.over, LARGEST_DIFFERENCE, alike ? "" : ": TOO DIFFERENT");
    fflush(stdout);

    if (!alike) {
        const std::string path = folder + "\\particles-" + look.Name();
        ImageDifference difference;
        Image shownDifference;
        ImageCompare(game, ours, LARGEST_DIFFERENCE, 64, difference, shownDifference);
        ImageWriteBmp((path + "-game.bmp").c_str(), game);
        ImageWriteBmp((path + "-ours.bmp").c_str(), ours);
        ImageWriteBmp((path + "-difference.bmp").c_str(), shownDifference);
    }

    return alike;
}

} // namespace

PARTICLES_STATE ParticlesPaint(const std::string& folder) {
    static const std::vector<Look> s_looks = MakeLooks();
    static uint32_t s_picture;
    static bool s_alike = true;
    static PixelDifferences s_total;

    if (!s_texture) {
        // Sampled as the client's settings have the world's textures sampled, which is how the records name theirs.
        const CGxTexFlags flags(GxTex_Anisotropic, 1, 1, 0, 0, 0, 16);

        if (!g_theGxDevicePtr->World() || !CShaderEffectManager::GetEffect("Particle") || !CShaderEffectManager::GetEffect("Particle_Unlit")
            || !GxTexCreate(TEXTURE_SIZE, TEXTURE_SIZE, GxTex_Argb8888, flags, nullptr, UpdateTexture, s_texture)) {
            puts("the programs of the game or the renderer are missing");
            return PARTICLES_DIFFERENT;
        }

        // Fills the numbers of the twinkle.
        ParticleSystemManager::GetInstance();
        s_alike = CheckKinds();
        return PARTICLES_RUNNING;
    }

    if (s_picture < s_looks.size()) {
        const uint32_t chunks[] = { 0, 1, 3 };
        s_alike &= ComparePicture(s_looks[s_picture], s_picture + 1, chunks[s_picture % std::size(chunks)], folder, s_total);
        s_picture++;
        return PARTICLES_RUNNING;
    }

    printf("%zu pictures with %u samples: %u pixels apart, %u by more than %u, the largest by %u\n", s_looks.size(), Device().m_targets.samples, s_total.pixels, s_total.over, LARGEST_DIFFERENCE, s_total.largest);
    return s_alike ? PARTICLES_ALIKE : PARTICLES_DIFFERENT;
}

static void AskEmitter(std::vector<Asked>& asked, CParticleEmitter2* emitter, const CM2Model* model) {
    if (!emitter->IsModelEmitter() && emitter->GetDrawnParticles() && emitter->m_vertsPerParticle) {
        asked.push_back({ emitter, model->m_frameOfReference });
    }

    for (uint32_t i = 0; i < emitter->GetChildEmitterCount(); i++) {
        AskEmitter(asked, emitter->GetChildEmitter(i), model);
    }
}

static void ListEmitters(std::vector<CParticleEmitter2*>& emitters, CParticleEmitter2* emitter) {
    emitters.push_back(emitter);

    for (uint32_t i = 0; i < emitter->GetChildEmitterCount(); i++) {
        ListEmitters(emitters, emitter->GetChildEmitter(i));
    }
}

void ParticlesMakePlain(uint32_t every) {
    std::vector<CParticleEmitter2*> emitters;

    for (const CM2Model* model = World::s_m2Scene->m_modelList; model; model = model->m_sceneNext) {
        for (uint32_t i = 0; model->m_particleEmitters && i < model->m_shared->m_data->particles.count; i++) {
            ListEmitters(emitters, model->m_particleEmitters[i]);
        }
    }

    const HTEXTURE plain = TextureCreateSolid(CImVector(200, 120, 60, 160));

    for (size_t i = 0; i < emitters.size(); i += every) {
        emitters[i]->SetTexture(plain);
    }

    printf("%zu emitters, each %u. in one colour\n", emitters.size(), every);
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
