#include "engine/formats/layouts/ModelChunks.h"
#include "engine/formats/survey/Survey.h"

namespace Formats {

namespace {

using namespace Models;

constexpr uint32_t TAG_MD21 = Tag("MD21", TagOrder::AsRead);
// A particle emitter: its flags, with the bit of the emitters that take several textures.
constexpr size_t PARTICLE_FLAGS = 0x04;
constexpr uint32_t PARTICLE_FLAG_SEVERAL_TEXTURES = 0x10000000;
// A ribbon: the array of its textures.
constexpr size_t RIBBON_TEXTURES = 0x14;
// A material: flags, then the blend mode, 16 bits each.
constexpr size_t MATERIAL_BLEND = 0x02;
// A batch of a skin: the word of its shader, and the count of its textures.
constexpr size_t BATCH_SHADER = 0x02;
constexpr size_t BATCH_TEXTURE_COUNT = 0x0E;
// The bones of a skeleton file: an array at the start of its chunk. The file of its parent: after eight bytes.
constexpr size_t SKELETON_PARENT_ID = 0x08;

bool Refuse(ReadReport& report, uint32_t chunk, std::string reason) {
    report.chunk = chunk;
    report.reason = std::move(reason);
    return false;
}

/// The count of an array of a block, after checking that its records lie inside the block.
bool Array(Bytes block, const HeaderArray& array, uint32_t recordSize, uint32_t& count, uint32_t& offset, const char* what, uint32_t chunk, ReadReport& report) {
    count = Load<uint32_t>(block, array.offset);
    offset = Load<uint32_t>(block, array.offset + 4);
    if (count != 0 && !Fits(block.size(), offset, static_cast<uint64_t>(count) * recordSize)) {
        return Refuse(report, chunk, std::string(what) + ": the array " + array.name + " (" + std::to_string(count) + " records at " + std::to_string(offset) + ") runs past the end of its block");
    }
    return true;
}

bool SurveyModelBlock(Bytes block, uint32_t chunk, Survey& survey, uint32_t& textures, uint32_t& skinProfiles, ReadReport& report) {
    if (block.size() < HEADER_SIZE || Load<uint32_t>(block) != MAGIC_MD20) {
        return Refuse(report, chunk, "model: the model block is shorter than its header, or does not start with MD20");
    }
    const uint32_t version = Load<uint32_t>(block, HEADER_VERSION);
    if (version != STOCK_VERSION && (version < FIRST_MODERN_VERSION || version > LAST_MODERN_VERSION)) {
        return Refuse(report, chunk, "model: version " + std::to_string(version) + ", and the reader knows 264 and 272 to 274");
    }
    const bool modern = version >= FIRST_MODERN_VERSION;
    uint32_t bones = 0, vertices = 0, particles = 0, ribbons = 0, materials = 0, particlesAt = 0, ribbonsAt = 0, materialsAt = 0;
    for (const HeaderArray& array : HEADER_ARRAYS) {
        uint32_t recordSize = array.recordSize;
        if (array.offset == HEADER_CAMERAS) {
            recordSize = modern ? MODERN_CAMERA_SIZE : STOCK_CAMERA_SIZE;
        } else if (array.offset == HEADER_PARTICLES) {
            recordSize = modern ? MODERN_PARTICLE_SIZE : STOCK_PARTICLE_SIZE;
        }
        uint32_t count = 0, offset = 0;
        if (!Array(block, array, recordSize, count, offset, "model", chunk, report)) {
            return false;
        }
        switch (array.offset) {
            case HEADER_BONES: bones = count; break;
            case HEADER_VERTICES: vertices = count; break;
            case HEADER_TEXTURES: textures = count; break;
            case HEADER_MATERIALS: materials = count, materialsAt = offset; break;
            case HEADER_RIBBONS: ribbons = count, ribbonsAt = offset; break;
            case HEADER_PARTICLES: particles = count, particlesAt = offset; break;
            default: break;
        }
    }
    if ((Load<uint32_t>(block, HEADER_FLAGS) & FLAG_TEXTURE_COMBINER_COMBOS) != 0) {
        uint32_t count = 0, offset = 0;
        if (block.size() < HEADER_SIZE + 8 || !Array(block, HEADER_COMBINER_COMBOS, HEADER_COMBINER_COMBOS.recordSize, count, offset, "model", chunk, report)) {
            return report.Refused() ? false : Refuse(report, chunk, "model: the header ends before its last array");
        }
    }
    skinProfiles = Load<uint32_t>(block, HEADER_SKIN_PROFILES);

    survey[Fact::Models] += 1;
    survey.modelVersions[version] += 1;
    survey[Fact::ModelVertices] += vertices;
    survey[Fact::ModelsOver256Bones] += bones > 256 ? 1 : 0;
    survey[Fact::ModelsOver65535Vertices] += vertices > 65535 ? 1 : 0;
    survey.Raise(Peak::BonesInModel, bones);
    survey.Raise(Peak::VerticesInModel, vertices);
    survey[Fact::Particles] += particles;
    survey[Fact::ModelsWithParticles] += particles != 0 ? 1 : 0;
    survey[Fact::Ribbons] += ribbons;
    survey[Fact::ModelsWithRibbons] += ribbons != 0 ? 1 : 0;
    const uint32_t particleSize = modern ? MODERN_PARTICLE_SIZE : STOCK_PARTICLE_SIZE;
    for (uint32_t i = 0; i < particles; ++i) {
        survey[Fact::ParticlesSeveralTextures] += (Load<uint32_t>(block, particlesAt + static_cast<size_t>(i) * particleSize + PARTICLE_FLAGS) & PARTICLE_FLAG_SEVERAL_TEXTURES) != 0 ? 1 : 0;
    }
    for (uint32_t i = 0; i < ribbons; ++i) {
        survey[Fact::RibbonsSeveralTextures] += Load<uint32_t>(block, ribbonsAt + static_cast<size_t>(i) * RIBBON_SIZE + RIBBON_TEXTURES) > 1 ? 1 : 0;
    }
    for (uint32_t i = 0; i < materials; ++i) {
        survey[Fact::MaterialsBlend7] += Load<uint16_t>(block, materialsAt + static_cast<size_t>(i) * 4 + MATERIAL_BLEND) == 7 ? 1 : 0;
    }
    return true;
}

void UseIds(Bytes data, size_t stride, size_t idAt, UseKind kind, Survey& survey) {
    for (size_t at = 0; at + stride <= data.size(); at += stride) {
        survey.Use(Load<uint32_t>(data, at + idAt), kind);
    }
}

bool SurveyModelFile(Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    uint32_t textures = 0, skinProfiles = 0;
    if (file.size() >= 4 && Load<uint32_t>(file) == MAGIC_MD20) {
        // The stock layout: the model block is the whole file.
        if (!SurveyModelBlock(file, 0, survey, textures, skinProfiles, report)) {
            return false;
        }
        survey[Fact::ModelsWithoutChunks] += 1;
        return true;
    }
    Bytes block, textureIds;
    bool skeleton = false;
    if (!WalkCatalog(file, 0, MODEL, census, report, [&](const Chunk& chunk) {
            switch (chunk.tag) {
                case TAG_MD21: block = chunk.data; break;
                case Tag("TXID", TagOrder::AsRead):
                    textureIds = chunk.data;
                    UseIds(chunk.data, 4, 0, UseKind::Texture, survey);
                    break;
                case Tag("SFID", TagOrder::AsRead): UseIds(chunk.data, 4, 0, UseKind::Skin, survey); break;
                case Tag("AFID", TagOrder::AsRead): UseIds(chunk.data, 8, 4, UseKind::Animation, survey); break;
                case Tag("BFID", TagOrder::AsRead): UseIds(chunk.data, 4, 0, UseKind::BoneSet, survey); break;
                case Tag("GPID", TagOrder::AsRead):
                case Tag("RPID", TagOrder::AsRead): UseIds(chunk.data, 4, 0, UseKind::Model, survey); break;
                case Tag("PFID", TagOrder::AsRead): survey.Use(Load<uint32_t>(chunk.data), UseKind::Physics); break;
                case Tag("SKID", TagOrder::AsRead):
                    skeleton = true;
                    survey.Use(Load<uint32_t>(chunk.data), UseKind::Skeleton);
                    break;
                default: break;
            }
            return true;
        })) {
        return false;
    }
    if (block.empty()) {
        return Refuse(report, TAG_MD21, "model: no model block");
    }
    if (!SurveyModelBlock(block, TAG_MD21, survey, textures, skinProfiles, report)) {
        return false;
    }
    survey[Fact::ModelTextureCountsOff] += !textureIds.empty() && textureIds.size() / 4 != textures ? 1 : 0;
    survey[Fact::ModelsWithSkeleton] += skeleton ? 1 : 0;
    return true;
}

bool SurveySkin(Bytes file, Survey& survey, ReadReport& report) {
    if (file.size() < SKIN_HEADER_SIZE || Load<uint32_t>(file) != MAGIC_SKIN) {
        return Refuse(report, 0, "skin: the file is shorter than its header, or does not start with SKIN");
    }
    uint32_t counts[5] = {}, offsets[5] = {};
    uint32_t firstData = static_cast<uint32_t>(std::min<size_t>(file.size(), 0xFFFFFFFF));
    for (size_t i = 0; i < 5; ++i) {
        if (!Array(file, SKIN_ARRAYS[i], SKIN_ARRAYS[i].recordSize, counts[i], offsets[i], "skin", 0, report)) {
            return false;
        }
        if (counts[i] != 0) {
            firstData = std::min(firstData, offsets[i]);
        }
    }
    // The modern header has a sixth array. It is there when the first data of the file leaves room for it.
    if (firstData >= MODERN_SKIN_HEADER_SIZE && file.size() >= MODERN_SKIN_HEADER_SIZE) {
        uint32_t count = 0, offset = 0;
        if (!Array(file, SKIN_SHADOW_BATCHES, SKIN_SHADOW_BATCHES.recordSize, count, offset, "skin", 0, report)) {
            return false;
        }
    }
    survey[Fact::Skins] += 1;
    survey.Raise(Peak::VerticesInSkin, counts[0]);
    survey.Raise(Peak::IndicesInSkin, counts[1]);
    survey[Fact::SkinsOver65535Indices] += counts[1] > 65535 ? 1 : 0;
    bool highStart = false;
    survey[Fact::Sections] += counts[3];
    for (uint32_t i = 0; i < counts[3]; ++i) {
        const size_t at = offsets[3] + static_cast<size_t>(i) * SKIN_SECTION_SIZE;
        const uint16_t bones = Load<uint16_t>(file, at + SECTION_BONE_COUNT);
        const bool high = Load<uint16_t>(file, at + SECTION_LEVEL) != 0;
        survey[Fact::SectionsOver75Bones] += bones > 75 ? 1 : 0;
        survey[Fact::SectionsStartingHigh] += high ? 1 : 0;
        survey.Raise(Peak::BonesInSection, bones);
        highStart = highStart || high;
    }
    survey[Fact::SkinsWithHighStarts] += highStart ? 1 : 0;
    const uint32_t vertexStart = Load<uint32_t>(file, SKIN_VERTEX_START);
    survey[Fact::SkinsWithVertexStart] += vertexStart != 0 ? 1 : 0;
    survey[Fact::SkinsWithHighVertexStart] += vertexStart > 65535 ? 1 : 0;
    survey[Fact::Batches] += counts[4];
    for (uint32_t i = 0; i < counts[4]; ++i) {
        const size_t at = offsets[4] + static_cast<size_t>(i) * SKIN_BATCH_SIZE;
        const uint16_t batchTextures = Load<uint16_t>(file, at + BATCH_TEXTURE_COUNT);
        survey[Fact::BatchesWithEffect] += (Load<uint16_t>(file, at + BATCH_SHADER) & BATCH_SHADER_EFFECT_FLAG) != 0 ? 1 : 0;
        survey[Fact::BatchesTwoTextures] += batchTextures == 2 ? 1 : 0;
        survey[Fact::BatchesThreeTextures] += batchTextures == 3 ? 1 : 0;
        survey[Fact::BatchesMoreTextures] += batchTextures > 3 ? 1 : 0;
        survey.Raise(Peak::TexturesInBatch, batchTextures);
    }
    return true;
}

bool SurveySkeleton(Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    if (!WalkCatalog(file, 0, SKELETON, census, report, [&](const Chunk& chunk) {
            switch (chunk.tag) {
                case Tag("SKB1", TagOrder::AsRead): {
                    uint32_t count = 0, offset = 0;
                    if (chunk.data.size() < 16 || !Array(chunk.data, { 0, 0x58, "Bones" }, 0x58, count, offset, "skeleton", chunk.tag, report)) {
                        return report.Refused() ? false : Refuse(report, chunk.tag, "skeleton: the chunk of the bones is shorter than its header");
                    }
                    survey.Raise(Peak::BonesInSkeleton, count);
                    break;
                }
                case Tag("SKPD", TagOrder::AsRead): survey.Use(Load<uint32_t>(chunk.data, SKELETON_PARENT_ID), UseKind::Skeleton); break;
                case Tag("AFID", TagOrder::AsRead): UseIds(chunk.data, 8, 4, UseKind::Animation, survey); break;
                case Tag("BFID", TagOrder::AsRead): UseIds(chunk.data, 4, 0, UseKind::BoneSet, survey); break;
                default: break;
            }
            return true;
        })) {
        return false;
    }
    survey[Fact::Skeletons] += 1;
    return true;
}

bool SurveyAnimation(Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    const uint32_t first = file.size() >= 4 ? Load<uint32_t>(file) : 0;
    if (ANIMATION.Find(first) == nullptr) {
        // The stock layout: the keys alone, without a chunk around them.
        survey[Fact::Animations] += 1;
        survey[Fact::AnimationsWithoutChunks] += 1;
        return true;
    }
    if (!WalkCatalog(file, 0, ANIMATION, census, report, [](const Chunk&) { return true; })) {
        return false;
    }
    survey[Fact::Animations] += 1;
    return true;
}

bool SurveyBoneSet(Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    if (file.size() < BONE_FILE_HEADER_SIZE || Load<uint32_t>(file) != 1) {
        return Refuse(report, 0, "bone set: the file does not start with version 1");
    }
    if (!WalkCatalog(file, BONE_FILE_HEADER_SIZE, BONE_SET, census, report, [](const Chunk&) { return true; })) {
        return false;
    }
    survey[Fact::BoneSets] += 1;
    return true;
}

} // namespace

bool SurveyModel(FileKind kind, Bytes file, ChunkCensus& census, Survey& survey, ReadReport& report) {
    switch (kind) {
        case FileKind::Model: return SurveyModelFile(file, census, survey, report);
        case FileKind::Skin: return SurveySkin(file, survey, report);
        case FileKind::Skeleton: return SurveySkeleton(file, census, survey, report);
        case FileKind::Animation: return SurveyAnimation(file, census, survey, report);
        case FileKind::BoneSet: return SurveyBoneSet(file, census, survey, report);
        default: return Refuse(report, 0, "not a file of a model");
    }
}

} // namespace Formats
