#include "engine/graphics/particles/ParticleRecords.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iterator>
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/math/C2Vector.h"
#include "engine/models/data/ModelData.h"

using GxVk::ParticleRowGpu;
using RUNTIME_FLAGS = CParticleEmitter2::RUNTIME_FLAGS;

static_assert(CParticleEmitter2::RND_TABLE_SIZE == GXVK_TWINKLE_ROWS * 4);

/// What a pixel needs of the alpha of a model under an alpha key.
static constexpr float ALPHA_KEY = 0.87843138f;
/// Under this scale the game takes the axes of the model as they are.
static constexpr float SMALLEST_SCALE = 0.00000023841858f;

/// The keys of one curve. A style names a row by 16 bits: only a damaged file has more, and its curve then ends early.
static constexpr uint32_t MOST_KEYS = 8192;
/// Colour, alpha, size, and the cells of the head and of the tail.
static constexpr uint32_t CURVES = 5;
static_assert(GXVK_STYLE_ROWS + GXVK_TWINKLE_ROWS + CURVES * MOST_KEYS <= 1 << 16);

static ParticleRowGpu Row(float x, float y, float z, float w) {
    return std::bit_cast<ParticleRowGpu>(std::array { x, y, z, w });
}

/**
 * The keys of a curve that a program can read: the game would read past the end of a track that has fewer times than values.
 */
template<typename Value>
static uint32_t CountKeys(const ModelLifeTrack<Value>& track) {
    return static_cast<uint32_t>(track.values.size() > 1 ? std::clamp<size_t>(std::min(track.values.size(), track.times.size()), 1, MOST_KEYS) : track.values.size());
}

/**
 * Adds the keys of a curve to a style.
 *
 * @param write  gives the row of a key from its time and its number
 * @return what the style says of the curve
 */
template<typename Value, typename Write>
static uint32_t AddKeys(std::vector<ParticleRowGpu>& rows, const ModelLifeTrack<Value>& track, Write&& write) {
    const uint32_t first = static_cast<uint32_t>(rows.size());
    const uint32_t count = CountKeys(track);

    for (uint32_t i = 0; i < count; i++) {
        rows.push_back(write(i < track.times.size() ? static_cast<float>(track.times[i].value) : 0.0f, i));
    }

    // The program needs one key at least: an empty curve is one of zeros.
    if (!count) {
        rows.push_back({});
    }

    return first | std::max(count, 1u) << 16;
}

static uint32_t AddShortKeys(std::vector<ParticleRowGpu>& rows, const CParticleEmitter2::SimpleKey* keys) {
    const uint32_t first = static_cast<uint32_t>(rows.size());

    for (uint32_t i = 0; i < CParticleEmitter2::NUM_PARTICLE_KEYS; i++) {
        const CParticleEmitter2::SimpleKey& key = keys[i];
        const std::array<ParticleRowGpu, GXVK_SHORT_KEY_ROWS> added = {
            Row(key.m_color.r, key.m_color.g, key.m_color.b, key.m_color.a),
            Row(static_cast<float>(key.m_deltaR), static_cast<float>(key.m_deltaG), static_cast<float>(key.m_deltaB), static_cast<float>(key.m_deltaA)),
            Row(key.m_scale, key.m_deltaScale, static_cast<float>(key.m_headCell), static_cast<float>(key.m_deltaHeadCell)),
            Row(static_cast<float>(key.m_tailCell), static_cast<float>(key.m_deltaTailCell), 0.0f, 0.0f),
        };
        rows.insert(rows.end(), added.begin(), added.end());
    }

    return first | CParticleEmitter2::NUM_PARTICLE_KEYS << 16;
}

static uint32_t GetStyleFlags(const CParticleEmitter2& emitter) {
    static constexpr struct {
        uint32_t emitter;
        uint32_t style;
    } FLAGS[] = {
        { RUNTIME_FLAGS::HEAD, GXVK_STYLE_HEAD },
        { RUNTIME_FLAGS::TAIL, GXVK_STYLE_TAIL },
        { RUNTIME_FLAGS::VELOCITY_ALIGNED_HEAD, GXVK_STYLE_ALONG_VELOCITY },
        { RUNTIME_FLAGS::USE_BILLBOARD_AXIS, GXVK_STYLE_TILTED },
        { RUNTIME_FLAGS::RANDOM_SPIN_DIRECTION, GXVK_STYLE_SPINS_BOTH_WAYS },
        { RUNTIME_FLAGS::CLAMP_TAIL, GXVK_STYLE_YOUNG_TAIL_SHORT },
        { RUNTIME_FLAGS::SIMPLE_TRACKS, GXVK_STYLE_SHORT_CURVES },
        { RUNTIME_FLAGS::RANDOM_TEXTURE, GXVK_STYLE_RANDOM_CELL },
        { RUNTIME_FLAGS::SCALE_VARIATION, GXVK_STYLE_SIZES_APART },
    };
    uint32_t flags = 0;

    for (const auto& flag : FLAGS) {
        flags |= emitter.m_flags & flag.emitter ? flag.style : 0;
    }

    // The angle at birth alone does not turn a particle.
    flags |= emitter.m_particle.spin != 0.0f || emitter.m_particle.spinVariation != 0.0f ? GXVK_STYLE_SPINS : 0;
    flags |= emitter.m_twinkleOnOff < 1.0f || emitter.m_twinkleScaleSpan != 0.0f ? GXVK_STYLE_TWINKLES : 0;
    return flags;
}

std::vector<ParticleRowGpu> ParticleRecords::MakeStyle(const CParticleEmitter2& emitter) {
    const CParticleEmitter2::Params& particle = emitter.m_particle;
    GxVk::ParticleStyleGpu style = {};
    style.flags = GetStyleFlags(emitter);
    style.columns = emitter.m_textureCols;
    style.cellShift = emitter.m_textureCellShift;
    style.cells = emitter.m_textureRows * emitter.m_textureCols;
    style.cellSize[0] = emitter.m_textureCellWidth;
    style.cellSize[1] = emitter.m_textureCellHeight;
    style.sizeVariation[0] = particle.scaleVariationX;
    style.sizeVariation[1] = particle.scaleVariationY;
    style.spin[0] = particle.initialSpin;
    style.spin[1] = particle.initialSpinVariation;
    style.spinRate[0] = particle.spin;
    style.spinRate[1] = particle.spinVariation;
    style.twinkleRate = emitter.m_twinkleFPS;
    style.twinkleOn = emitter.m_twinkleOnOff;
    style.twinkleBase = emitter.m_twinkleScaleBase;
    style.twinkleSpan = emitter.m_twinkleScaleSpan;
    style.tailLength = particle.tailLength;
    style.lifeVariation = particle.lifeVariation;

    std::vector<ParticleRowGpu> rows(GXVK_STYLE_ROWS);

    if (style.flags & GXVK_STYLE_TWINKLES) {
        for (uint32_t i = 0; i < CParticleEmitter2::RND_TABLE_SIZE; i += 4) {
            const float* numbers = CParticleEmitter2::s_rndTable + i;
            rows.push_back(Row(numbers[0], numbers[1], numbers[2], numbers[3]));
        }
    }

    if (style.flags & GXVK_STYLE_SHORT_CURVES) {
        style.midTime = particle.simpleMidTime;
        style.colorKeys = AddShortKeys(rows, particle.simpleKeys);
    } else {
        // A track of one key keeps its colour, whatever the emitter was given.
        const bool replaced = emitter.m_flags & RUNTIME_FLAGS::PROP_PARTICLE_COLOR_SET && particle.colorTrack->values.size() != 1;
        style.colorKeys = AddKeys(rows, *particle.colorTrack, [&](float time, uint32_t key) {
            const C3Vector& color = replaced ? particle.replacementColors[std::min<size_t>(key, std::size(particle.replacementColors) - 1)] : particle.colorTrack->values[key];
            return Row(time, color.x, color.y, color.z);
        });
        style.alphaKeys = AddKeys(rows, *particle.alphaTrack, [&](float time, uint32_t key) { return Row(time, particle.alphaTrack->values[key].value, 0.0f, 0.0f); });
        style.sizeKeys = AddKeys(rows, *particle.scaleTrack, [&](float time, uint32_t key) {
            const C2Vector& size = particle.scaleTrack->values[key];
            return Row(time, size.x, size.y, 0.0f);
        });

        const auto addCells = [&rows](const ModelLifeTrack<uint16_t>& track) {
            return track.times.size() ? AddKeys(rows, track, [&](float time, uint32_t key) { return Row(time, track.values[key], 0.0f, 0.0f); }) : 0;
        };
        style.headKeys = addCells(*particle.headCellTrack);
        style.tailKeys = addCells(*particle.tailCellTrack);
    }

    const auto head = std::bit_cast<std::array<ParticleRowGpu, GXVK_STYLE_ROWS>>(style);
    std::copy(head.begin(), head.end(), rows.begin());
    return rows;
}

/// The colour of the fog under each blend: one that leaves what is behind as it is, which has its own fog.
static uint32_t GetFog(uint32_t blend) {
    switch (blend) {
        case GxBlend_Add:
        case GxBlend_NoAlphaAdd: return GXVK_PARTICLES_FOG_BLACK;
        case GxBlend_Mod: return GXVK_PARTICLES_FOG_WHITE;
        case GxBlend_Mod2x: return GXVK_PARTICLES_FOG_GRAY;
        default: return GXVK_PARTICLES_FOG_LIGHT;
    }
}

static uint32_t GetEmitterFlags(const CParticleMat& material, bool fog) {
    // The game never lights what multiplies the picture.
    const bool multiplies = material.blendMode == GxBlend_Mod || material.blendMode == GxBlend_Mod2x;
    uint32_t flags = 0;
    flags |= material.flags & CParticleMat::FLAGS::LIT && !multiplies ? GXVK_PARTICLES_LIT : 0;
    flags |= (material.flags & CParticleMat::FLAGS::FOGGED && fog ? GetFog(material.blendMode) : GXVK_PARTICLES_FOG_NONE) << GXVK_PARTICLES_FOG_SHIFT;
    flags |= material.blendMode == GxBlend_Add ? GXVK_PARTICLES_ADDS : 0;
    return flags;
}

/// The alpha a pixel needs, 0 to 255, rounded as CShaderEffect::SetAlphaRef does.
static uint32_t GetAlphaTest(uint32_t blend, float alpha) {
    switch (blend) {
        case GxBlend_Opaque: return 0;
        case GxBlend_AlphaKey: return static_cast<uint32_t>(CMath::fint_(std::clamp(alpha * ALPHA_KEY * 255.0f, 0.0f, 255.0f)));
        default: return 1;
    }
}

GxVk::ParticleEmitterGpu ParticleRecords::MakeEmitter(const CParticleEmitter2& emitter, const CParticleEmitter2::ParticleXform& xform, const Setting& setting) {
    const CParticleMat& material = emitter.m_particle.material;
    // In the space of a model the axes have its scale, which a tilted particle does not take from them.
    const bool scaled = emitter.m_flags & RUNTIME_FLAGS::LOCAL_SPACE && std::fabs(emitter.m_xformScale) >= SMALLEST_SCALE;
    GxVk::ParticleEmitterGpu record = {};
    SetRows(record.toView, xform.m_particle);
    record.firstParticle = setting.firstParticle;
    record.style = setting.style;
    record.light = setting.light;
    record.flags = GetEmitterFlags(material, setting.fog);
    record.texture = setting.texture;
    record.planeScale = scaled ? 1.0f / emitter.m_xformScale : 1.0f;
    record.life = emitter.m_particle.life;
    record.alphaScale = emitter.m_alphaScale;
    record.sizeScale = emitter.m_flags & RUNTIME_FLAGS::TRANSFORM_SCALE ? emitter.m_xformScale : 1.0f;
    record.alphaTest = GetAlphaTest(material.blendMode, setting.alpha);
    return record;
}

ParticleCommand ParticleRecords::MakeCommand(const CParticleEmitter2& emitter, uint32_t emitterNumber) {
    ParticleCommand command;
    command.indexCount = emitter.GetDrawnParticles() * emitter.m_indicesPerParticle;
    command.firstInstance = emitterNumber;
    return command;
}

WorldPipeline ParticleRecords::MakePipeline(const CParticleMat& material, bool fades) {
    WorldPipeline pipeline;
    pipeline.formula = GXVK_FORMULA_PARTICLES;
    pipeline.blend = static_cast<EGxBlend>(material.blendMode);
    pipeline.culling = 0;
    pipeline.depthWrite = material.flags & CParticleMat::FLAGS::DEPTH_WRITE;

    if (fades && (pipeline.blend == GxBlend_Opaque || pipeline.blend == GxBlend_AlphaKey)) {
        pipeline.blend = GxBlend_Alpha;
    }

    return pipeline;
}

bool ParticleRecords::JoinPipelines(WorldPipeline& pipeline, const WorldPipeline& other, bool joins) {
    // Without a change when it cannot be joined.
    const auto join = [](WorldPipeline pipeline) {
        if (pipeline.blend == GxBlend_Alpha || pipeline.blend == GxBlend_Add) {
            pipeline.formula = GXVK_FORMULA_PARTICLES_JOINED;
            pipeline.blend = GxBlend_Alpha;
        }

        return pipeline;
    };

    if (pipeline == other) {
        return true;
    }

    if (!joins || join(pipeline) != join(other)) {
        return false;
    }

    pipeline = join(pipeline);
    return true;
}

void ParticleRecords::PreparePipelines(WorldRenderer& renderer) {
    const auto pipelineOf = [](EGxBlend blend) { return MakePipeline({ static_cast<uint32_t>(blend), CParticleMat::FLAGS::NONE }, false); };

    // Those CM2Model gives its emitters. What depends on the flags is a state of the draw.
    for (const EGxBlend blend : { GxBlend_Opaque, GxBlend_AlphaKey, GxBlend_Alpha, GxBlend_Add, GxBlend_NoAlphaAdd, GxBlend_Mod, GxBlend_Mod2x }) {
        renderer.PreparePipeline(pipelineOf(blend));
    }

    WorldPipeline joined = pipelineOf(GxBlend_Alpha);

    if (JoinPipelines(joined, pipelineOf(GxBlend_Add), renderer.JoinsParticles())) {
        renderer.PreparePipeline(joined);
    }
}
