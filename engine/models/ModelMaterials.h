#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/models/ModelFormulas.h"

/**
 * What a batch of a file asks for, and which of the file's textures it reads.
 */
struct ModelBatchSurface {
    /// For a texture past the end of the file's.
    static constexpr uint32_t MISSING = UINT32_MAX;

    /// Its words and its influences are not read.
    ModelSurface surface;
    /// The place of each texture in ModelData::textures, or MISSING.
    uint32_t textures[2] = { MISSING, MISSING };
    /// FindSharedSurfaces.
    uint64_t shared = 0;
};

/**
 * What an element is drawn with by our own programs.
 */
struct ModelMaterial {
    /// 0 for a batch without a formula: the programs of the game draw it, unless it is leftOut.
    MaterialNumber number;
    /// Nothing draws it: the effect of a newer file no formula has, which the programs of the game must not be given either. Whoever draws
    /// must ask it of every batch, goes past one that has it, and counts it (WorldRenderer::CountWithoutProgram). It is also for the batches that
    /// are transparent or project their texture: these go to the programs of the game without CM2Model::GetMaterial being called.
    bool leftOut = false;
    ModelProgram program;
    /// The rows of the parameters: GXVK_MODEL_ROWS, then two for each texture whose coordinates move.
    uint32_t rows = 0;
    bool moves[2] = {};
};

/**
 * The records of a file for the models whose textures are the same: ModelMaterials.
 */
class ModelMaterialSet {
    friend class ModelMaterials;

    /// Those the records are made of, in the order of ModelMaterials::Textures.
    std::vector<uint32_t> m_words;
    /// One for each record of the file.
    std::vector<MaterialNumber> m_numbers;
    uint32_t m_users = 0;
};

/**
 * The materials of a file of models.
 *
 * The batches that ask for the same share a record. The models whose textures are the same, however they came to them, share a set
 * of records, which lives as long as one of them holds it.
 *
 * Acquire and Release are for the main thread. A set never changes once it is made, so any thread may read one that is held.
 */
class ModelMaterials {
    public:
    /**
     * Makes no record yet: a file no model of which is drawn has none.
     */
    explicit ModelMaterials(std::span<const ModelBatchSurface> batches);
    /// Every set has been released.
    ~ModelMaterials();
    ModelMaterials(const ModelMaterials&) = delete;
    ModelMaterials& operator=(const ModelMaterials&) = delete;

    /**
     * The places in the file of the textures the records name, each once. Those only a particle or a ribbon has are not there.
     */
    std::span<const uint32_t> Textures() const {
        return this->m_textures;
    }

    /**
     * Finds the set of a model by what its textures are, and makes it when no other model has it.
     *
     * @param words  one for each of Textures, with the wrap the file asks for; 0 for one the model has nothing for
     * @return null without room. Else to be given back to Release
     */
    const ModelMaterialSet* Acquire(WorldRenderer& renderer, std::span<const uint32_t> words);
    /**
     * @param renderer  null when it is gone, with its records
     */
    void Release(WorldRenderer* renderer, const ModelMaterialSet* set);

    /**
     * @param batch  in the skin of the file
     * @param boneInfluences  of the section that is drawn: one made of several has the most of them
     */
    ModelMaterial Find(const ModelMaterialSet& set, uint32_t batch, uint32_t boneInfluences) const;

    /// The surfaces a batch shares with others of the file, a bit each.
    uint64_t SharedSurfaces(uint32_t batch) const {
        return this->m_batches[batch].shared;
    }

    /// Whether any batch does.
    bool SharesSurfaces() const {
        return this->m_sharesSurfaces;
    }

    /// Whether Acquire would give this set for these words.
    static bool Matches(const ModelMaterialSet& set, std::span<const uint32_t> words) {
        return std::ranges::equal(set.m_words, words);
    }

    /// How many of the batches nothing draws: ModelMaterial::leftOut.
    uint32_t LeftOut() const {
        return static_cast<uint32_t>(std::ranges::count(this->m_batches, true, &Batch::leftOut));
    }

    size_t SetCount() const {
        return this->m_sets.size();
    }

    private:
    static constexpr uint32_t NO_RECORD = UINT32_MAX;

    struct Batch {
        uint32_t record = NO_RECORD;
        bool leftOut = false;
        ModelProgram program;
        uint64_t shared = 0;
    };

    /// MaterialGpu, without what the formulas of the models do not read.
    struct Record {
        uint32_t flags = 0;
        /// The place of each texture in m_textures, from 1; 0 for one that is missing.
        uint32_t textures[2] = {};

        bool operator==(const Record&) const = default;
    };

    std::vector<Batch> m_batches;
    std::vector<Record> m_records;
    std::vector<uint32_t> m_textures;
    std::vector<std::unique_ptr<ModelMaterialSet>> m_sets;
    bool m_sharesSurfaces = false;
};
