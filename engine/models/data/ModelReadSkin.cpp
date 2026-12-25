#include <algorithm>
#include "engine/models/data/ModelReadParts.h"

// The reader of a skin: one level of detail of a model, of a stock file or of a newer one.

namespace ModelReading {

namespace {

using namespace Formats::Models;

constexpr size_t AT_VERTICES = 0x04;
constexpr size_t AT_INDICES = 0x0C;
constexpr size_t AT_BONES = 0x14;
constexpr size_t AT_SECTIONS = 0x1C;
constexpr size_t AT_BATCHES = 0x24;
constexpr size_t SHADOW_BATCH_SIZE = 0x0C;
constexpr size_t MODEL_VERTEX_SIZE = 0x30;
constexpr size_t VERTEX_WEIGHTS = 0x0C;
// A stock batch has 1 to 4 textures; the effects of the newer models read up to 6 in the files met.
constexpr uint32_t MAX_STAGES = 8;
/// The effects the stock client has by number, from 1; 0 is a batch that is not drawn.
constexpr uint32_t STOCK_EFFECTS = 3;

/// Gives back to the sink what it made when the skin is refused after it.
struct SinkGuard {
    ModelGeometrySink* sink = nullptr;
    bool asked = false;

    ~SinkGuard() {
        if (sink && asked) {
            sink->Drop();
        }
    }
};

uint16_t Word(Bytes block, ArrayRef list, uint32_t index) {
    return Load<uint16_t>(block, list.offset + static_cast<size_t>(index) * 2);
}

/**
 * The coordinates the programs of the game read for a texture of a stock batch, from its effect as the client computes
 * it. GetModelEffect names the program of the vertices: one texture has Diffuse_Env, or Diffuse_T1 when the model
 * lists 0, or Diffuse_T2. Two have Diffuse_T1_T2, Diffuse_T1_Env, Diffuse_Env_T2 or Diffuse_Env_Env, whatever is listed.
 * Diffuse_Env_T2 reads the first set for its second texture, in spite of its name.
 */
uint8_t StockCoordinates(uint32_t effect, uint32_t textures, uint32_t stage, uint16_t listed) {
    // The effects by number all have Diffuse_T1_Env.
    const bool byNumber = effect & ModelBatch::EFFECT_BY_NUMBER;
    const bool firstEnvironment = !byNumber && effect & ModelBatch::EFFECT_ENVIRONMENT << 4;
    const bool secondEnvironment = byNumber || effect & ModelBatch::EFFECT_ENVIRONMENT;

    if (stage == 0 ? firstEnvironment : stage == 1 && secondEnvironment) {
        return ModelTextureStage::ENVIRONMENT;
    }

    if (textures == 1 && !byNumber) {
        return listed != 0;
    }

    return stage == 1 && !firstEnvironment;
}

} // namespace

std::unique_ptr<ModelSkin> ReadSkinFile(Bytes file, const SkinNeeds& needs, const SkinLayout& layout, const ModelData& model, ModelGeometrySink* sink, ReadReport& report, ModelReadNotes& notes) {
    Source source;
    source.block = file;
    source.format = "skin";
    source.report = &report;

    if (file.size() < SKIN_HEADER_SIZE || Load<uint32_t>(file) != MAGIC_SKIN) {
        source.Refuse("header", "the file is shorter than its header, or does not start with SKIN");
        return nullptr;
    }

    const ArrayRef vertices = LoadArray(file, AT_VERTICES);
    const ArrayRef indices = LoadArray(file, AT_INDICES);
    const ArrayRef bones = LoadArray(file, AT_BONES);
    const ArrayRef sectionsAt = LoadArray(file, AT_SECTIONS);
    const ArrayRef batchesAt = LoadArray(file, AT_BATCHES);
    ArrayRef shadowsAt;

    if (!CheckArray(source, vertices, 2, "vertices") || !CheckArray(source, indices, 2, "indices") || !CheckArray(source, bones, 4, "bones of the vertices")
        || !CheckArray(source, sectionsAt, SKIN_SECTION_SIZE, "sections") || !CheckArray(source, batchesAt, SKIN_BATCH_SIZE, "batches")) {
        return nullptr;
    }

    if (layout.newer) {
        // The newer header has a sixth array. It is there when the first data of the file leaves room for it.
        uint32_t firstData = static_cast<uint32_t>(std::min<size_t>(file.size(), 0xFFFFFFFF));

        for (const ArrayRef array : { vertices, indices, bones, sectionsAt, batchesAt }) {
            if (array.count) {
                firstData = std::min(firstData, array.offset);
            }
        }

        if (firstData >= MODERN_SKIN_HEADER_SIZE && file.size() >= MODERN_SKIN_HEADER_SIZE) {
            shadowsAt = LoadArray(file, SKIN_SHADOW_BATCHES.offset);

            if (!CheckArray(source, shadowsAt, SHADOW_BATCH_SIZE, "shadow batches")) {
                return nullptr;
            }
        }
    }

    if (vertices.count > 0x10000) {
        source.Refuse("vertices", std::to_string(vertices.count) + " vertices: an index names one of 65,536");
        return nullptr;
    }

    if (bones.count < vertices.count) {
        source.Refuse("bones of the vertices", std::to_string(vertices.count) + " vertices and the bones of " + std::to_string(bones.count));
        return nullptr;
    }

    if (sectionsAt.count > 0xFFFF || batchesAt.count > 0xFFFFFF) {
        source.Refuse("sections", std::to_string(sectionsAt.count) + " sections and " + std::to_string(batchesAt.count) + " batches: more than a batch can name");
        return nullptr;
    }

    const Bytes modelBlock = needs.source.block;
    const uint32_t boneCount = model.skeleton->bones.Count();

    // A skin of a newer model counts its vertices from a start in the list of the model, which the skins of the
    // lower levels of detail set past the vertices of the first.
    const uint32_t word = Load<uint32_t>(file, SKIN_VERTEX_START);
    const uint64_t vertexBase = layout.newer ? word : 0;

    for (uint32_t i = 0; i < vertices.count; i++) {
        const uint64_t vertex = vertexBase + Word(file, vertices, i);

        if (vertex >= needs.vertices.count) {
            source.Refuse("vertices", "vertex " + std::to_string(i) + " is the vertex " + std::to_string(vertex) + " of the model, which has " + std::to_string(needs.vertices.count),
                          vertices.offset + static_cast<size_t>(i) * 2);
            return nullptr;
        }
    }

    for (uint32_t i = 0; i < indices.count; i++) {
        const uint16_t index = Word(file, indices, i);

        if (index >= vertices.count) {
            source.Refuse("indices", "index " + std::to_string(i) + " names vertex " + std::to_string(index) + " of " + std::to_string(vertices.count), indices.offset + static_cast<size_t>(i) * 2);
            return nullptr;
        }
    }

    // What the skin keeps is known before it is made: one block of the exact size, with room for the alignment.
    const size_t capacity = sectionsAt.count * sizeof(ModelSection) + batchesAt.count * (sizeof(ModelBatch) + MAX_STAGES * sizeof(ModelTextureStage)) + shadowsAt.count * sizeof(ModelShadowBatch) + 256;
    Arena arena(capacity, capacity);
    auto skin = std::make_unique<ModelSkin>();
    skin->vertexCount = vertices.count;
    (layout.newer ? skin->firstModelVertex : skin->boneCountMax) = word;

    const std::span<ModelSection> sections = arena.Make<ModelSection>(sectionsAt.count);
    uint64_t indexTotal = 0;
    uint64_t vertexTotal = 0;

    for (uint32_t i = 0; i < sectionsAt.count; i++) {
        const size_t at = sectionsAt.offset + static_cast<size_t>(i) * SKIN_SECTION_SIZE;
        ModelSection& section = sections[i];
        const uint16_t level = Load<uint16_t>(file, at + 2);
        section.id = Load<uint16_t>(file, at);
        section.firstVertex = Load<uint16_t>(file, at + 4);
        section.vertexCount = Load<uint16_t>(file, at + 6);
        // Where its indices are in the file, until they are packed below.
        section.firstIndex = Load<uint16_t>(file, at + 8);
        section.indexCount = Load<uint16_t>(file, at + 0xA);
        section.boneCount = Load<uint16_t>(file, at + 0xC);
        section.boneListPlace = Load<uint16_t>(file, at + 0xE);
        section.boneInfluences = Load<uint16_t>(file, at + 0x10);
        section.centerBone = Load<uint16_t>(file, at + 0x12);
        section.center = Load<C3Vector>(file, at + 0x14);
        section.sortCenter = Load<C3Vector>(file, at + 0x20);
        section.sortRadius = Load<float>(file, at + 0x2C);

        if (layout.newer) {
            // The level holds the high bits of the first index.
            section.firstIndex |= static_cast<uint32_t>(level) << 16;
        } else {
            // The stock client reads the first index in 16 bits whatever the level says.
            notes.stockSectionsWithLevel += level != 0;
        }

        if (section.firstVertex + section.vertexCount > vertices.count) {
            source.Refuse("sections", "section " + std::to_string(i) + " has the vertices " + std::to_string(section.firstVertex) + " to " + std::to_string(section.firstVertex + section.vertexCount)
                                          + " of " + std::to_string(vertices.count), at + 4);
            return nullptr;
        }

        if (static_cast<uint64_t>(section.firstIndex) + section.indexCount > indices.count) {
            source.Refuse("sections", "section " + std::to_string(i) + " has " + std::to_string(section.indexCount) + " indices from " + std::to_string(section.firstIndex) + " of "
                                          + std::to_string(indices.count), at + 8);
            return nullptr;
        }

        // A section with more indices than 16 bits count has the low bits of its count here, and the client draws
        // that many: the last triangle may then be cut, and the card leaves it out.
        notes.sectionsNotWholeTriangles += section.indexCount % 3 != 0;

        if (section.boneInfluences > 4) {
            source.Refuse("sections", "section " + std::to_string(i) + " gives a vertex " + std::to_string(section.boneInfluences) + " bones, and a vertex names 4", at + 0x10);
            return nullptr;
        }

        if (!section.boneInfluences) {
            // Its vertices name no bone: all follow the first of its list.
            if (section.boneListPlace >= needs.boneCombos.count) {
                source.Refuse("sections", "section " + std::to_string(i) + " has its list of bones at " + std::to_string(section.boneListPlace) + " of " + std::to_string(needs.boneCombos.count), at + 0xE);
                return nullptr;
            }

            const uint16_t bone = Word(modelBlock, needs.boneCombos, section.boneListPlace);

            if (bone >= boneCount) {
                source.Refuse("sections", "section " + std::to_string(i) + " follows bone " + std::to_string(bone) + " of " + std::to_string(boneCount), at + 0xE);
                return nullptr;
            }

            section.bone = bone;
        }

        if (section.centerBone >= boneCount) {
            // No file of the game has one out of range.
            notes.centerBonesPastEnd++;
            section.centerBone = 0;
        }

        indexTotal += section.indexCount;
        vertexTotal += section.vertexCount;
    }

    // The sections may lie on one another too, and each has its own copy of its indices.
    if (indexTotal > 0xFFFFFFFF || indexTotal * 2 > MemoryCeiling(file.size()) || vertexTotal * 4 > MemoryCeiling(file.size())) {
        source.Refuse("memory", "the sections ask for " + std::to_string(indexTotal) + " indices and " + std::to_string(vertexTotal) + " vertices: more than " + std::to_string(MEMORY_TIMES) + " times the size of the file");
        return nullptr;
    }

    skin->indexCount = static_cast<uint32_t>(indexTotal);
    const std::span<ModelBatch> batches = arena.Make<ModelBatch>(batchesAt.count);
    const std::span<ModelTextureStage> stages = arena.Make<ModelTextureStage>(static_cast<size_t>(batchesAt.count) * MAX_STAGES);
    uint32_t stageCount = 0;

    for (uint32_t i = 0; i < batchesAt.count; i++) {
        const size_t at = batchesAt.offset + static_cast<size_t>(i) * SKIN_BATCH_SIZE;
        ModelBatch& batch = batches[i];
        const uint16_t second = Load<uint16_t>(file, at + 6);
        const uint16_t color = Load<uint16_t>(file, at + 8);
        const uint16_t layer = Load<uint16_t>(file, at + 0xC);
        const uint16_t textures = Load<uint16_t>(file, at + 0xE);
        const uint16_t textureAt = Load<uint16_t>(file, at + 0x10);
        const uint16_t coordAt = Load<uint16_t>(file, at + 0x12);
        const uint16_t weightAt = Load<uint16_t>(file, at + 0x14);
        const uint16_t transformAt = Load<uint16_t>(file, at + 0x16);
        batch.flags = Load<uint8_t>(file, at);
        batch.priority = Load<int8_t>(file, at + 1);
        const uint16_t fileEffect = Load<uint16_t>(file, at + 2);
        batch.effect = fileEffect;
        batch.section = Load<uint16_t>(file, at + 4);
        batch.material = Load<uint16_t>(file, at + 0xA);
        batch.layer = static_cast<uint8_t>(layer);
        batch.firstStage = stageCount;

        if (layout.secondFlags) {
            batch.flags |= (second & 0x2) ? ModelBatch::F_PROJECTED_DECAL : 0;
            batch.flags |= (second & 0x8) ? ModelBatch::F_EDGE_FADE : 0;
            notes.secondFlagsLeftOut += (second & ~0xAu) != 0;
        } else if (layout.newer) {
            notes.secondFlagsLeftOut += second != 0;
        }

        if (batch.section >= sections.size()) {
            source.Refuse("batches", "batch " + std::to_string(i) + " draws section " + std::to_string(batch.section) + " of " + std::to_string(sections.size()), at + 4);
            return nullptr;
        }

        if (batch.material >= model.materials.size()) {
            source.Refuse("batches", "batch " + std::to_string(i) + " has the material " + std::to_string(batch.material) + " of " + std::to_string(model.materials.size()), at + 0xA);
            return nullptr;
        }

        if (layer > 0xFF || textures > (layout.newer ? MAX_STAGES : 4u)) {
            source.Refuse("batches", "batch " + std::to_string(i) + " is the layer " + std::to_string(layer) + " with " + std::to_string(textures) + " textures: more than the client draws", at + 0xC);
            return nullptr;
        }

        if (color != ModelBatch::NONE && color >= model.colors.size()) {
            // The client draws such a batch without a colour.
            notes.colorsPastEnd++;
        } else {
            batch.color = color;
        }

        // A stock file leaves the effect to the client, which computes it when it loads the skin: from the blend
        // of the material and the first set of coordinates, or from the combiners the model lists, where the file
        // gives the place of the first. A newer file holds the value already.
        if (!layout.newer && !(fileEffect & ModelBatch::EFFECT_BY_NUMBER)) {
            const bool opaque = model.materials[batch.material].blend == 0;
            uint32_t packed = 0;

            if (!(model.flags & ModelData::F_OWN_COMBINERS)) {
                if (coordAt >= needs.coordCombos.count) {
                    source.Refuse("batches", "batch " + std::to_string(i) + " reads past the end of the list of coordinates of the model", at + 0x12);
                    return nullptr;
                }

                const uint16_t coordinates = Word(modelBlock, needs.coordCombos, coordAt);
                packed = static_cast<uint32_t>((opaque ? 0u : 1u) | (coordinates > 2 ? ModelBatch::EFFECT_ENVIRONMENT : 0u)) << 4;
                packed |= coordinates == 1 ? ModelBatch::EFFECT_SECOND_COORDINATES : 0u;
            } else {
                uint32_t ops[2] = { 0, 0 };

                if (textures > 2 || static_cast<size_t>(fileEffect) + textures > model.textureCombiners.size() || static_cast<size_t>(coordAt) + textures > needs.coordCombos.count) {
                    source.Refuse("batches", "batch " + std::to_string(i) + " has " + std::to_string(textures) + " textures with their combiners at " + std::to_string(fileEffect) + " of "
                                                 + std::to_string(model.textureCombiners.size()) + ": the client combines two, each with a combiner and coordinates of the model", at + 2);
                    return nullptr;
                }

                for (uint32_t k = 0; k < textures; k++) {
                    const uint16_t coordinates = Word(modelBlock, needs.coordCombos, coordAt + k);
                    ops[k] = k == 0 && opaque ? 0u : model.textureCombiners[fileEffect + k];
                    ops[k] |= coordinates > 2 ? ModelBatch::EFFECT_ENVIRONMENT : 0u;
                    packed |= coordinates == 1 && k + 1 == textures ? ModelBatch::EFFECT_SECOND_COORDINATES : 0u;
                }

                packed |= ops[1] | ops[0] << 4;
            }

            batch.effect = static_cast<uint16_t>(packed);
        }

        if (!layout.newer) {
            batch.flags |= ModelBatch::F_STOCK_EFFECT;

            if (batch.effect & ModelBatch::EFFECT_BY_NUMBER) {
                const uint32_t number = batch.effect & ~ModelBatch::EFFECT_BY_NUMBER;

                if (number > STOCK_EFFECTS) {
                    source.Refuse("batches", "batch " + std::to_string(i) + " has the effect " + std::to_string(number) + ", and the client has " + std::to_string(STOCK_EFFECTS), at + 2);
                    return nullptr;
                }

                notes.stockEffectsByNumber++;
            }
        }

        batch.stageCount = static_cast<uint8_t>(textures);
        notes.batchesOverFourTextures += textures > 4;
        notes.mostTextures = std::max<uint32_t>(notes.mostTextures, textures);

        for (uint32_t k = 0; k < textures; k++) {
            ModelTextureStage& stage = stages[stageCount++];
            // A stock batch has one weight for all its textures. A newer one counts them from its place like its
            // textures and transforms; most newer models list one weight only, and a texture past the list has none.
            const uint32_t weightIndex = layout.newer ? weightAt + k : weightAt;

            // A newer model may list no set of coordinates, or fewer weights than its batches have textures: the
            // stock files always list both.
            const bool coordinatesListed = coordAt + k < needs.coordCombos.count;
            const bool weightListed = weightIndex < needs.weightCombos.count;
            const char* list = textureAt + k >= needs.textureCombos.count ? "textures" : (!coordinatesListed && !layout.newer) ? "coordinates" : (!weightListed && !layout.newer) ? "weights"
                               : transformAt + k >= needs.transformCombos.count ? "transforms" : nullptr;

            if (list) {
                source.Refuse("batches", "batch " + std::to_string(i) + " reads past the end of the list of " + list + " of the model for its texture " + std::to_string(k) + " of " + std::to_string(textures), at + 0x10);
                return nullptr;
            }

            stage.texture = Word(modelBlock, needs.textureCombos, textureAt + k);
            const uint16_t coordinates = coordinatesListed ? Word(modelBlock, needs.coordCombos, coordAt + k) : 0;
            const uint16_t weight = weightListed ? Word(modelBlock, needs.weightCombos, weightIndex) : ModelTextureStage::NONE;
            uint32_t& weightsPastEnd = k ? notes.laterWeightsPastEnd : notes.firstWeightsPastEnd;
            weightsPastEnd += !weightListed;
            const uint16_t transform = Word(modelBlock, needs.transformCombos, transformAt + k);

            if (stage.texture < model.textures.size()) {
                stage.wrap = static_cast<uint8_t>(model.textures[stage.texture].flags & (ModelTexture::F_WRAP_U | ModelTexture::F_WRAP_V));
            } else {
                notes.texturesPastEnd++;
            }

            if (layout.newer) {
                // The newer client does not read the list: the effect names the set of each texture.
                stage.coordinates = ModelTextureStage::BY_EFFECT;
                notes.coordinatesByEffect++;
                notes.newerCoordinatesListed += coordinatesListed;
            } else {
                stage.coordinates = StockCoordinates(batch.effect, textures, k, coordinates);
                notes.coordinatesOdd += stage.coordinates != (coordinates > 2 ? ModelTextureStage::ENVIRONMENT : coordinates);
            }

            if (weight < model.textureWeights.size()) {
                stage.weight = weight;
            } else {
                weightsPastEnd += weightListed && weight != ModelTextureStage::NONE;
            }

            if (transform < model.textureTransforms.size()) {
                stage.transform = transform;
            } else {
                notes.transformsPastEnd += transform != ModelTextureStage::NONE;
            }
        }
    }

    const std::span<ModelShadowBatch> shadows = arena.Make<ModelShadowBatch>(shadowsAt.count);

    for (uint32_t i = 0; i < shadowsAt.count; i++) {
        const size_t at = shadowsAt.offset + static_cast<size_t>(i) * SHADOW_BATCH_SIZE;
        ModelShadowBatch& shadow = shadows[i];
        shadow.flags = Load<uint8_t>(file, at);
        shadow.flags2 = Load<uint8_t>(file, at + 1);
        shadow.unknown = Load<uint16_t>(file, at + 2);
        shadow.section = Load<uint16_t>(file, at + 4);
        shadow.texture = Load<uint16_t>(file, at + 6);
        shadow.color = Load<uint16_t>(file, at + 8);
        shadow.weight = Load<uint16_t>(file, at + 0xA);

        if (shadow.section >= sections.size()) {
            source.Refuse("shadow batches", "shadow batch " + std::to_string(i) + " draws section " + std::to_string(shadow.section) + " of " + std::to_string(sections.size()), at + 4);
            return nullptr;
        }
    }

    // The bones of the vertices: a skin names a bone by its place in the list of its section, the vertex handed
    // over by its number in the model. The checks run with or without a sink.
    SinkGuard guard{ sink };
    std::span<ModelVertex> outVertices;
    std::span<uint16_t> outIndices;

    if (sink) {
        guard.asked = true;
        outVertices = sink->MakeVertices(vertices.count);
        outIndices = sink->MakeIndices(skin->indexCount);

        if (outVertices.size() != vertices.count || outIndices.size() != skin->indexCount) {
            source.Refuse("geometry", "no memory for " + std::to_string(vertices.count) + " vertices and " + std::to_string(skin->indexCount) + " indices");
            return nullptr;
        }

        for (uint32_t j = 0; j < vertices.count; j++) {
            memcpy(&outVertices[j], modelBlock.data() + needs.vertices.offset + static_cast<size_t>(vertexBase + Word(file, vertices, j)) * MODEL_VERTEX_SIZE, sizeof(ModelVertex));
            // A vertex outside every section is drawn by none; it names bone 0.
            memset(outVertices[j].bones, 0, sizeof(outVertices[j].bones));
        }
    }

    uint32_t packed = 0;

    for (uint32_t i = 0; i < sections.size(); i++) {
        ModelSection& section = sections[i];

        for (uint32_t j = section.firstVertex; j < section.firstVertex + section.vertexCount; j++) {
            const size_t vertexAt = needs.vertices.offset + static_cast<size_t>(vertexBase + Word(file, vertices, j)) * MODEL_VERTEX_SIZE;

            for (uint32_t k = 0; k < 4; k++) {
                const uint32_t place = section.boneListPlace + Load<uint8_t>(file, bones.offset + static_cast<size_t>(j) * 4 + k);
                const uint8_t weight = Load<uint8_t>(modelBlock, vertexAt + VERTEX_WEIGHTS + k);
                const uint8_t own = Load<uint8_t>(modelBlock, vertexAt + VERTEX_WEIGHTS + 4 + k);
                uint16_t bone = 0;

                if (place < needs.boneCombos.count) {
                    bone = Word(modelBlock, needs.boneCombos, place);
                } else {
                    notes.bonesPastPalette++;
                }

                const bool moves = weight && section.boneInfluences;

                // The bone they all follow, for who draws them by the bones they name.
                if (!section.boneInfluences) {
                    bone = section.bone;
                }

                if (bone >= boneCount || bone >= MODEL_NAMED_BONES) {
                    if (moves) {
                        source.Refuse("bones of the vertices", "vertex " + std::to_string(j) + " has a weight on bone " + std::to_string(bone) + " of " + std::to_string(boneCount)
                                                                   + ": no bone of the model, or one past the first 256", bones.offset + static_cast<size_t>(j) * 4 + k);
                        return nullptr;
                    }

                    // Nothing moves by it, but who draws reads the four bones without a look at the weights.
                    notes.idleBonesPastEnd += boneCount != 0;
                    bone = 0;
                }

                notes.vertexBonesDiffer += moves && own != bone;

                if (sink) {
                    outVertices[j].bones[k] = static_cast<uint8_t>(bone);
                }
            }
        }

        // The indices are packed section after section, as the client sends them.
        if (sink) {
            memcpy(outIndices.data() + packed, file.data() + indices.offset + static_cast<size_t>(section.firstIndex) * 2, static_cast<size_t>(section.indexCount) * 2);
        }

        section.firstIndex = packed;
        packed += section.indexCount;
    }

    if (arena.Spilled()) {
        source.Refuse("memory", "the skin needs more memory than its counts say");
        return nullptr;
    }

    skin->sections = sections;
    skin->batches = batches;
    skin->stages = stages.first(stageCount);
    skin->shadowBatches = shadows;
    skin->block = arena.Finish();
    notes.blockBytes += skin->block.size;

    if (sink) {
        ModelSkinGeometry geometry;
        geometry.vertices = outVertices;
        geometry.indices = outIndices;
        geometry.sections = skin->sections;
        guard.asked = false;
        sink->Take(*skin, geometry);
    }

    return skin;
}

} // namespace ModelReading
