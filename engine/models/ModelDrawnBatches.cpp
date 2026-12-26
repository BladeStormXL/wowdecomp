#include "engine/models/ModelDrawnBatches.h"
#include <algorithm>
#include "engine/models/Types.h"

namespace {

constexpr uint16_t LEFT_OUT = ModelBatch::EFFECT_BY_NUMBER;
constexpr uint16_t MOD2X_NA_ALPHA = ModelBatch::EFFECT_BY_NUMBER | 1;
constexpr uint16_t ADD_ALPHA = ModelBatch::EFFECT_BY_NUMBER | 2;
constexpr uint16_t ADD_ALPHA_ALPHA = ModelBatch::EFFECT_BY_NUMBER | 3;
constexpr uint16_t MOD2X_NA_SPHERE = M2COMBINER_OPAQUE << 4 | M2COMBINER_ENVMAP | M2COMBINER_MOD2X_NA;

/// A batch while the ones around it are looked at.
struct Candidate {
    ModelBatch batch;
    std::vector<ModelTextureStage> stages;
};

/**
 * Walks the batches of a skin and draws together those the stock client does.
 *
 * Two shapes are looked for from the first layer of a section on, each step in the batch that follows: a sphere map in the batch
 * itself, then its alpha; and a surface alone, then a sphere map over it, then its alpha.
 */
class Merge {
    public:
    Merge(const ModelData& model, std::vector<Candidate>& candidates) : m_model(model), m_candidates(candidates) {}

    void Run() {
        for (size_t i = 0; i < this->m_candidates.size(); i++) {
            // A batch with the material of the one before follows it, whatever it becomes.
            if (!this->Follows(i)) {
                this->Look(this->m_candidates[i]);
            }
        }

        for (size_t i = 1; i < this->m_candidates.size(); i++) {
            if (this->Follows(i)) {
                Follow(this->m_candidates[i], this->m_candidates[i - 1]);
            }
        }

        for (Candidate& candidate : this->m_candidates) {
            SetCoordinates(candidate);
        }
    }

    private:
    enum class Sphere { NONE, IN_BATCH, DONE };
    enum class Layers { NONE, SURFACE, SPHERE, DONE };

    bool Follows(size_t i) const {
        return i && this->m_candidates[i].batch.material == this->m_candidates[i - 1].batch.material;
    }

    void Look(Candidate& candidate) {
        ModelBatch& batch = candidate.batch;
        const uint16_t blend = this->m_model.materials[batch.material].blend;

        if (!batch.layer) {
            this->m_sphere = Sphere::NONE;
            this->m_layers = Layers::NONE;
            this->m_first = &candidate;
        }

        if (this->m_sphere == Sphere::IN_BATCH) {
            if (this->IsAlphaOfFirst(candidate)) {
                batch.effect = LEFT_OUT;
                this->m_first->batch.effect = MOD2X_NA_ALPHA;
                this->m_sphere = Sphere::DONE;
                return;
            }

            this->m_sphere = Sphere::NONE;
        }

        if (this->m_sphere == Sphere::NONE && blend == M2BLEND_OPAQUE && HasDoublingSphere(candidate)) {
            this->m_sphere = Sphere::IN_BATCH;
        }

        if (this->m_layers == Layers::SURFACE) {
            if (this->IsSphereOverFirst(candidate)) {
                Candidate& first = *this->m_first;
                first.batch.effect = blend == M2BLEND_ADD ? ADD_ALPHA : MOD2X_NA_SPHERE;
                first.stages.resize(1);
                first.stages.push_back(candidate.stages[0]);
                batch.effect = LEFT_OUT;
                this->m_layers = Layers::SPHERE;
                return;
            }

            this->m_layers = Layers::NONE;
        } else if (this->m_layers == Layers::SPHERE) {
            if (this->IsAlphaOfFirst(candidate)) {
                uint16_t& effect = this->m_first->batch.effect;
                effect = effect == ADD_ALPHA ? ADD_ALPHA_ALPHA : MOD2X_NA_ALPHA;
                batch.effect = LEFT_OUT;
                this->m_layers = Layers::DONE;
                return;
            }

            this->m_layers = Layers::NONE;
        }

        if (this->m_layers == Layers::NONE && blend == M2BLEND_OPAQUE && candidate.stages.size() == 1 && !candidate.stages[0].coordinates) {
            this->m_layers = Layers::SURFACE;
        }
    }

    static bool HasDoublingSphere(const Candidate& candidate) {
        const uint16_t second = candidate.batch.effect & ModelBatch::EFFECT_COMBINER_MASK;
        return candidate.stages.size() == 2 && (second == M2COMBINER_MOD2X || second == M2COMBINER_MOD2X_NA) && !candidate.stages[0].coordinates
            && candidate.stages[1].coordinates == ModelTextureStage::ENVIRONMENT;
    }

    /// Whether it has one texture and is as opaque as the first one. A skin may start past its first layer: there is then no first one.
    bool GoesWithFirst(const Candidate& candidate) const {
        return this->m_first && candidate.stages.size() == 1 && !this->m_first->stages.empty() && candidate.stages[0].weight == this->m_first->stages[0].weight;
    }

    bool IsSphereOverFirst(const Candidate& candidate) const {
        const uint16_t blend = this->m_model.materials[candidate.batch.material].blend;
        return (blend == M2BLEND_ADD || blend == M2BLEND_MOD2X) && this->GoesWithFirst(candidate) && candidate.stages[0].coordinates == ModelTextureStage::ENVIRONMENT;
    }

    bool IsAlphaOfFirst(const Candidate& candidate) const {
        const ModelFileMaterial& material = this->m_model.materials[candidate.batch.material];
        return (material.blend == M2BLEND_ALPHA || material.blend == M2BLEND_ALPHA_KEY) && this->GoesWithFirst(candidate) && candidate.stages[0].texture == this->m_first->stages[0].texture
            && !((material.flags ^ this->m_model.materials[this->m_first->batch.material].flags) & ModelFileMaterial::F_UNLIT);
    }

    /// Gives a batch the effect and the textures of the one before. Its opacity, which is that of every texture, and with one texture its
    /// coordinates, stay its own.
    static void Follow(Candidate& candidate, const Candidate& before) {
        const std::vector<ModelTextureStage> own = std::move(candidate.stages);
        candidate.batch.effect = before.batch.effect;
        candidate.stages = before.stages;

        if (candidate.stages.empty() || own.empty()) {
            return;
        }

        for (ModelTextureStage& stage : candidate.stages) {
            stage.weight = own[0].weight;
        }

        if (candidate.stages.size() == 1) {
            candidate.stages[0].coordinates = own[0].coordinates;
        }
    }

    /**
     * Gives the textures the coordinates the program of the effect reads (GetModelEffect), which is no longer always the one the
     * batch had in the file.
     */
    static void SetCoordinates(Candidate& candidate) {
        const uint16_t effect = candidate.batch.effect;
        // Those all have Diffuse_T1_Env.
        const bool byNumber = effect & ModelBatch::EFFECT_BY_NUMBER;
        const bool firstSphere = !byNumber && effect & ModelBatch::EFFECT_ENVIRONMENT << 4;
        const bool secondSphere = byNumber || effect & ModelBatch::EFFECT_ENVIRONMENT;
        std::vector<ModelTextureStage>& stages = candidate.stages;

        if (stages.size() == 1 && !byNumber && !firstSphere) {
            // What is laid by the environment lists neither of the two sets, which the client reads as the second one.
            stages[0].coordinates = stages[0].coordinates ? 1 : 0;
        } else if (!stages.empty()) {
            stages[0].coordinates = firstSphere ? ModelTextureStage::ENVIRONMENT : 0;
        }

        if (stages.size() > 1) {
            stages[1].coordinates = secondSphere ? ModelTextureStage::ENVIRONMENT : firstSphere ? 0 : 1;
        }
    }

    const ModelData& m_model;
    std::vector<Candidate>& m_candidates;
    /// The last batch at the first layer: the one that stands for those merged with it.
    Candidate* m_first = nullptr;
    Sphere m_sphere = Sphere::NONE;
    Layers m_layers = Layers::NONE;
};

/// The record of a material among those of one kind.
template <class Record>
const Record* FindRecord(const ModelData& model, std::span<const Record> ModelExtras::*kind, uint16_t material) {
    if (!model.extras) {
        return nullptr;
    }

    const std::span<const Record> records = model.extras->*kind;
    const auto found = std::ranges::find(records, material, &Record::material);
    return found != records.end() ? &*found : nullptr;
}

} // namespace

ModelDrawnBatches FindDrawnBatches(const ModelData& model, const ModelSkin& skin) {
    std::vector<Candidate> candidates;
    candidates.reserve(skin.batches.size());

    for (const ModelBatch& batch : skin.batches) {
        const std::span<const ModelTextureStage> stages = skin.stages.subspan(batch.firstStage, batch.stageCount);
        candidates.push_back({ batch, { stages.begin(), stages.end() } });
    }

    const bool stock = std::ranges::any_of(skin.batches, [](const ModelBatch& batch) { return batch.flags & ModelBatch::F_STOCK_EFFECT; });
    const bool layered = std::ranges::any_of(skin.batches, [](const ModelBatch& batch) { return batch.layer != 0; });

    if (stock && layered && skin.indexCount) {
        Merge(model, candidates).Run();
    }

    ModelDrawnBatches drawn;
    drawn.batches.reserve(candidates.size());
    drawn.stages.reserve(skin.stages.size());

    for (uint32_t i = 0; i < candidates.size(); i++) {
        Candidate& candidate = candidates[i];

        if (candidate.batch.flags & ModelBatch::F_STOCK_EFFECT && candidate.batch.effect == LEFT_OUT) {
            continue;
        }

        candidate.batch.stageCount = static_cast<uint8_t>(candidate.stages.size());
        candidate.batch.firstStage = static_cast<uint32_t>(drawn.stages.size());
        drawn.stages.insert(drawn.stages.end(), candidate.stages.begin(), candidate.stages.end());
        drawn.batches.push_back({ candidate.batch, i, FindRecord(model, &ModelExtras::edgeFades, candidate.batch.material), FindRecord(model, &ModelExtras::depthFades, candidate.batch.material) });
    }

    return drawn;
}

bool CanBeJoined(const ModelDrawnBatches& drawn, const ModelBatch& a, const ModelBatch& b, std::span<const ModelSection> sections) {
    const auto same = [](const ModelTextureStage& x, const ModelTextureStage& y) { return x.texture == y.texture && x.transform == y.transform && x.weight == y.weight && x.coordinates == y.coordinates; };
    // The vertices of such a section cannot name the one bone they follow: it is drawn alone, at that bone.
    const auto alone = [&](const ModelBatch& batch) { return !sections[batch.section].boneInfluences && sections[batch.section].bone >= MODEL_NAMED_BONES; };
    // One that is laid on the ground has the box of its own sheet.
    const bool isDecal = (a.flags | b.flags) & ModelBatch::F_PROJECTED_DECAL;
    return !alone(a) && !alone(b) && !isDecal && a.color == b.color && a.material == b.material && a.effect == b.effect && sections[a.section].boneListPlace == sections[b.section].boneListPlace && std::ranges::equal(drawn.Stages(a), drawn.Stages(b), same);
}
