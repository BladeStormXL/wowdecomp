#include "engine/models/ModelMaterials.h"
#include <algorithm>
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/storm/storm.h"

/// @return the place of a value, which is added when there is none
template <class T>
static uint32_t FindOrAdd(std::vector<T>& values, const T& value) {
    const auto found = std::ranges::find(values, value);
    const uint32_t place = static_cast<uint32_t>(found - values.begin());

    if (found == values.end()) {
        values.push_back(value);
    }

    return place;
}

ModelMaterials::ModelMaterials(std::span<const ModelBatchSurface> batches) {
    this->m_batches.reserve(batches.size());

    for (const ModelBatchSurface& given : batches) {
        ModelSurface surface = given.surface;
        surface.boneInfluences = 4;

        // In place of the words. Those a batch does not read are not looked for.
        for (uint32_t i = 0; i < 2; i++) {
            surface.textures[i] = i + 1;
        }

        GxVk::MaterialGpu material = {};
        const std::optional<ModelProgram> program = SetModelMaterial(material, surface);
        Batch& batch = this->m_batches.emplace_back();
        batch.shared = given.shared;
        this->m_sharesSurfaces |= given.shared != 0;

        if (!program) {
            batch.leftOut = surface.newer;
            continue;
        }

        Record record = { material.flags };

        for (uint32_t i = 0; i < 2; i++) {
            const uint32_t texture = material.textures[i] ? given.textures[i] : ModelBatchSurface::MISSING;
            record.textures[i] = texture == ModelBatchSurface::MISSING ? 0 : FindOrAdd(this->m_textures, texture) + 1;
        }

        batch.record = FindOrAdd(this->m_records, record);
        batch.program = *program;
    }

    this->m_batches.shrink_to_fit();
    this->m_records.shrink_to_fit();
    this->m_textures.shrink_to_fit();
}

ModelMaterials::~ModelMaterials() {
    STORM_ASSERT(this->m_sets.empty());
}

const ModelMaterialSet* ModelMaterials::Acquire(WorldRenderer& renderer, std::span<const uint32_t> words) {
    STORM_ASSERT(words.size() == this->m_textures.size());

    const auto found = std::ranges::find_if(this->m_sets, [words](const std::unique_ptr<ModelMaterialSet>& set) { return Matches(*set, words); });

    if (found != this->m_sets.end()) {
        (*found)->m_users++;
        return found->get();
    }

    std::unique_ptr<ModelMaterialSet> set = std::make_unique<ModelMaterialSet>();
    set->m_words.assign(words.begin(), words.end());
    set->m_numbers.reserve(this->m_records.size());

    for (const Record& record : this->m_records) {
        GxVk::MaterialGpu material = {};
        material.flags = record.flags;

        for (uint32_t i = 0; i < 2; i++) {
            material.textures[i] = record.textures[i] ? words[record.textures[i] - 1] : 0;
        }

        const MaterialNumber number = renderer.CreateMaterial(material);

        if (!number.value) {
            for (const MaterialNumber made : set->m_numbers) {
                renderer.DestroyMaterial(made);
            }

            return nullptr;
        }

        set->m_numbers.push_back(number);
    }

    set->m_users = 1;
    return this->m_sets.emplace_back(std::move(set)).get();
}

void ModelMaterials::Release(WorldRenderer* renderer, const ModelMaterialSet* set) {
    const auto found = std::ranges::find_if(this->m_sets, [set](const std::unique_ptr<ModelMaterialSet>& held) { return held.get() == set; });
    STORM_ASSERT(found != this->m_sets.end());

    if (--(*found)->m_users) {
        return;
    }

    if (renderer) {
        for (const MaterialNumber number : set->m_numbers) {
            renderer->DestroyMaterial(number);
        }
    }

    std::swap(*found, this->m_sets.back());
    this->m_sets.pop_back();
}

ModelMaterial ModelMaterials::Find(const ModelMaterialSet& set, uint32_t batch, uint32_t boneInfluences) const {
    const Batch& wanted = this->m_batches[batch];
    ModelMaterial material;

    if (wanted.record == NO_RECORD) {
        material.leftOut = wanted.leftOut;
        return material;
    }

    const uint32_t coordinates = this->m_records[wanted.record].flags >> GXVK_MODEL_COORDINATES_SHIFT;
    material.number = set.m_numbers[wanted.record];
    material.program = wanted.program;
    material.program.unread |= FindUnreadBones(boneInfluences);
    material.rows = GXVK_MODEL_ROWS;

    for (uint32_t i = 0; i < 2; i++) {
        material.moves[i] = coordinates >> i * GXVK_MODEL_COORDINATES_BITS & GXVK_MODEL_COORDINATES_MOVED;
        material.rows += material.moves[i] ? 2 : 0;
    }

    return material;
}
