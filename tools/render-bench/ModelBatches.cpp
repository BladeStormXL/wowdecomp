#include "tools/render-bench/ModelBatches.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/formats/layouts/ModelChunks.h"
#include "engine/formats/names/FileNames.h"
#include "engine/graphics/device/ModelRenderer.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelBatchSurfaces.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/models/ModelStockShaders.h"
#include "engine/models/data/ModelRead.h"
#include "tools/render-bench/ModelUse.h"
#include "tools/render-bench/Startup.h"

// See ModelBatches.h.

namespace {

bool ReadFile(const std::string& name, std::vector<std::byte>& out) {
    SFileImpl* file = nullptr;

    if (name.empty() || !SFileOpenFile(name.c_str(), &file)) {
        return false;
    }

    out.resize(SFileGetFileSize(file, nullptr));
    const bool read = out.empty() || SFileReadFile(file, out.data(), static_cast<uint32_t>(out.size()), nullptr, nullptr, 0);
    SFileCloseFile(file);
    return read;
}

/// Counts by a text, with the first file of each.
struct Counts {
    std::map<std::string, std::pair<uint64_t, std::string>> found;

    void Add(const std::string& what, const std::string& file) {
        auto& entry = found[what];

        if (!entry.first++) {
            entry.second = file;
        }
    }

    void Print() const {
        for (const auto& [what, entry] : found) {
            printf("  %llu x %s; first: %s\n", static_cast<unsigned long long>(entry.first), what.c_str(), entry.second.c_str());
        }
    }
};

/// What is asked of one effect by the newer models.
struct EffectUse {
    uint32_t models = 0;
    std::string lastModel;
    std::string first;
    uint64_t batches = 0;
    uint64_t withFormula = 0;
    std::map<std::string, uint64_t> blends;
    std::map<std::string, uint64_t> laterWeights;
    std::map<std::string, uint64_t> transforms;
    std::map<std::string, uint64_t> flags;
};

std::string Text(const std::map<std::string, uint64_t>& counts) {
    std::string text;

    for (const auto& [what, count] : counts) {
        text += (text.empty() ? "" : ", ") + what + ": " + std::to_string(count);
    }

    return text;
}

class Check {
    public:
    bool Run(uint32_t kinds);

    private:
    void LoadNames();
    std::unique_ptr<ModelData> Read(const std::string& name, Bytes file, const ModelFileFacts& facts);
    const SkeletonData* SkeletonOf(uint32_t id);
    void Skin(const std::string& name, Bytes modelFile, const ModelData& model, bool stock);
    void WriteDigest(const std::string& name, const ModelSkin& skin, const ModelDrawnBatches& drawn, const std::vector<ModelBatchSurface>& surfaces);
    void CountNewer(const std::string& name, const ModelData& model, const ModelDrawnBatches& drawn, const std::vector<ModelBatchSurface>& surfaces);
    void CountEdgeFades(const std::string& name, const ModelData& model, const ModelDrawnBatches& drawn);
    void CountStockRefusals(const ModelData& model, const ModelDrawnBatches& drawn);

    struct CloseFile {
        void operator()(FILE* file) const {
            fclose(file);
        }
    };

    /// A line for each skin: what its batches are drawn with.
    std::unique_ptr<FILE, CloseFile> m_batches;
    Formats::FileNames m_names;
    std::map<uint32_t, std::unique_ptr<SkeletonData>> m_skeletons;
    Counts m_refused;
    /// Files that are not there, and skins whose number has no name.
    Counts m_missing;
    Counts m_edgeFades;
    std::map<std::array<float, 3>, uint32_t> m_edgeFadeValues;
    const std::string* m_model = nullptr;
    uint32_t m_stockModels = 0;
    uint32_t m_stockSkins = 0;
    uint64_t m_stockBatches = 0;
    uint64_t m_stockDrawn = 0;
    uint64_t m_stockWithoutFormula = 0;
    /// Of the stock models with something the programs of the newer client have nothing for: the models by reason, and those of the model
    /// being read.
    std::map<std::string, std::pair<uint32_t, std::string>> m_stockRefusals;
    std::map<std::string, uint32_t> m_modelRefusals;
    uint32_t m_stockModelsRefused = 0;
    uint32_t m_stockModelsWithoutBatches = 0;
    bool m_modelHasBatches = false;
    /// Of the drawn stock batches: those that are see-through, and those whose material asks to fade near what is behind them.
    uint64_t m_stockSeeThrough = 0;
    uint64_t m_stockSoft = 0;
    std::unique_ptr<FILE, CloseFile> m_refusedModels;
    uint32_t m_newerModels = 0;
    uint32_t m_newerSkins = 0;
    uint32_t m_skinsWithoutName = 0;
    uint64_t m_newerBatches = 0;
    uint64_t m_newerWithFormula = 0;
    /// Those the programs of the game draw too.
    uint64_t m_newerWithProgram = 0;
    uint32_t m_newerWholeModels = 0;
    bool m_modelWhole = true;
    /// The textures and the effects of one model, with their batches.
    std::map<std::string, uint32_t> m_modelEffects;
    /// By the number of textures and ModelBatch::effect.
    std::map<std::pair<uint32_t, uint16_t>, EffectUse> m_effects;
};

void Check::LoadNames() {
    for (const char* table : Formats::FileNames::TABLES) {
        for (const std::string& candidate : Formats::FileNames::Candidates(table)) {
            std::vector<std::byte> file;

            if (ReadFile(candidate, file)) {
                ReadReport report;
                m_names.Add(std::move(file), table, report);
                break;
            }
        }
    }
}

const SkeletonData* Check::SkeletonOf(uint32_t id) {
    const auto [found, added] = m_skeletons.try_emplace(id);

    if (added) {
        std::vector<std::byte> file;
        ReadReport report;

        if (ReadFile(std::string(m_names.Find(id)), file)) {
            found->second = ReadSkeleton(file, report);
        }
    }

    return found->second.get();
}

std::unique_ptr<ModelData> Check::Read(const std::string& name, Bytes file, const ModelFileFacts& facts) {
    ModelReadContext context;
    context.names = &m_names;
    ReadReport report;
    report.file = name;

    if (facts.skeletonFile) {
        context.skeleton = this->SkeletonOf(facts.skeletonFile);

        if (!context.skeleton) {
            m_refused.Add("its skeleton was not read", name);
            return nullptr;
        }
    }

    std::unique_ptr<ModelData> model = ReadModel(file, context, report);

    if (!model) {
        m_refused.Add("a model: " + report.Text(), name);
    }

    return model;
}

void Check::WriteDigest(const std::string& name, const ModelSkin& skin, const ModelDrawnBatches& drawn, const std::vector<ModelBatchSurface>& surfaces) {
    ModelDigest digest;

    for (size_t i = 0; i < drawn.batches.size(); i++) {
        const ModelBatch& batch = drawn.batches[i].batch;
        digest.Add(drawn.batches[i].place);
        digest.Add(batch.section);
        digest.Add(batch.material);
        digest.Add(batch.color);
        digest.Add(batch.priority);
        digest.Add(batch.layer);
        digest.Add(batch.effect);
        digest.Add(batch.flags);

        for (const ModelTextureStage& stage : drawn.Stages(batch)) {
            digest.Add(stage.texture);
            digest.Add(stage.transform);
            digest.Add(stage.weight);
            digest.Add(stage.coordinates);
            digest.Add(stage.wrap);
        }

        digest.Add(surfaces[i].shared);
        digest.Add(surfaces[i].textures[0]);
        digest.Add(surfaces[i].textures[1]);
        ModelSurface asked = surfaces[i].surface;
        asked.boneInfluences = skin.sections[batch.section].boneInfluences;
        // Any two words: the record says which of them the formula reads.
        asked.textures[0] = 1;
        asked.textures[1] = 2;
        GxVk::MaterialGpu record = {};
        const std::optional<ModelProgram> program = SetModelMaterial(record, asked);
        digest.Add(program ? program->formula : UINT32_MAX);
        digest.Add(program ? program->unread : UINT32_MAX);
        digest.Add(std::as_bytes(std::span(&record, 1)));

        for (const ModelDrawnBatch& other : drawn.batches) {
            digest.Add(CanBeJoined(drawn, batch, other.batch, skin.sections));
        }
    }

    if (m_batches) {
        fprintf(m_batches.get(), "%s\t%zu\t%016llx\n", name.c_str(), drawn.batches.size(), static_cast<unsigned long long>(digest.Value()));
    }
}

/// What the second number of a record names: the material of the batches whose edges fade.
void Check::CountEdgeFades(const std::string& name, const ModelData& model, const ModelDrawnBatches& drawn) {
    const std::span<const ModelExtras::EdgeFade> records = model.extras ? model.extras->edgeFades : std::span<const ModelExtras::EdgeFade>();
    std::map<uint16_t, bool> named;

    for (const ModelExtras::EdgeFade& record : records) {
        m_edgeFades.Add(record.unknownC ? "a record whose first number is not 0" : "a record whose first number is 0", name);
        m_edgeFades.Add(record.material < model.materials.size() ? "a record of a material" : "a record past the last material", name);
        m_edgeFadeValues[{ record.wholeCosine, record.goneCosine, record.power }]++;
        named[record.material] = false;
    }

    for (const ModelDrawnBatch& one : drawn.batches) {
        const uint16_t effect = one.batch.effect;
        const bool fades = effect == 0x8013 || effect == 0x8015 || effect == 0x8019 || effect == 0x8021;
        const auto found = named.find(one.batch.material);
        const std::string flagged = one.batch.flags & ModelBatch::F_EDGE_FADE ? ", flagged" : ", not flagged";

        if (found != named.end()) {
            found->second = found->second || fades;
        }

        if (fades || one.batch.flags & ModelBatch::F_EDGE_FADE) {
            m_edgeFades.Add(std::string(fades ? "a batch that fades" : "a batch of another effect") + flagged + (records.empty() ? ", in a model without records" : found != named.end() ? ", its material has a record" : ", its material has none"), name);
        }
    }

    for (const auto& [material, used] : named) {
        m_edgeFades.Add(used ? "a material with a record, and a batch that fades" : "a material with a record, and no batch that fades", name);
    }
}

void Check::CountNewer(const std::string& name, const ModelData& model, const ModelDrawnBatches& drawn, const std::vector<ModelBatchSurface>& surfaces) {
    this->CountEdgeFades(name, model, drawn);

    for (size_t i = 0; i < drawn.batches.size(); i++) {
        const ModelBatch& batch = drawn.batches[i].batch;
        const std::span<const ModelTextureStage> stages = drawn.Stages(batch);
        const ModelFileMaterial& material = model.materials[batch.material];
        EffectUse& use = m_effects[{ batch.stageCount, batch.effect }];

        if (use.lastModel != *m_model) {
            use.lastModel = *m_model;
            use.models++;
        }

        if (!use.batches++) {
            use.first = name;
        }

        use.blends[std::to_string(material.blend)]++;
        std::string moved;
        std::string weights;

        for (size_t j = 0; j < stages.size(); j++) {
            // The first of the same transform, a letter each.
            const auto same = std::ranges::find(stages, stages[j].transform, &ModelTextureStage::transform);
            moved += stages[j].transform != ModelTextureStage::NONE ? static_cast<char>('a' + (same - stages.begin())) : '-';

            if (!j) {
                continue;
            }

            // A weight that is 1 at every key is as none.
            char weight = '-';

            if (stages[j].weight != ModelTextureStage::NONE) {
                weight = '1';
                int16_t value = 0;
                bool any = false;

                for (const ModelKeys<ModelFixed16>& keys : model.textureWeights[stages[j].weight].sequences) {
                    for (const ModelFixed16 key : keys.values) {
                        weight = any && key.value != value ? 'v' : weight == 'v' ? 'v' : key.value == 32767 ? '1' : 'c';
                        value = key.value;
                        any = true;
                    }
                }
            }

            weights += weight;
        }

        use.transforms[moved]++;

        if (!weights.empty()) {
            use.laterWeights[weights]++;
        }

        if (batch.flags & ModelBatch::F_EDGE_FADE) {
            use.flags["edge fade"]++;
        }

        if (batch.flags & ModelBatch::F_PROJECTED_DECAL) {
            use.flags["decal"]++;
        }

        if (material.flags & ModelFileMaterial::F_UNLIT) {
            use.flags["unlit"]++;
        }

        if (material.flags & ~0x1F) {
            char text[32];
            snprintf(text, sizeof(text), "material 0x%X", material.flags & ~0x1F);
            use.flags[text]++;
        }

        GxVk::MaterialGpu record = {};
        const bool formula = SetModelMaterial(record, surfaces[i].surface).has_value();
        use.withFormula += formula;
        m_newerWithFormula += formula;
        const bool program = FindStockEffect(surfaces[i].surface).has_value();
        m_newerWithProgram += program;
        m_newerBatches++;
        m_modelWhole = m_modelWhole && formula;
        // As ModelDraws::leftOut: the formulas are for what hides what is behind it.
        const char* const state = !formula ? " without a formula" : !program && CM2Model::IsBatchTransparent(model, batch, 1.0f) ? " transparent without a program" : "";
        ModernPrograms::ProgramPair programs;
        const bool chosen = ModernPrograms::ChooseModelPrograms(ModernPrograms::MakeModelKind(ModelFilePrograms::MaterialOf(model, drawn, drawn.batches[i]), ModernPrograms::ModelVertices::OneBone, {}, {}), programs)
            == ModernPrograms::ModelChoice::Chosen;
        char text[96];
        snprintf(text, sizeof(text), "%u 0x%04X blend %u%s%s", batch.stageCount, batch.effect, static_cast<uint32_t>(material.blend), state, chosen ? "" : " without programs");
        m_modelEffects[text]++;
    }
}

/// What keeps a stock model from the programs of the newer client: a batch they have nothing for, or its bones.
void Check::CountStockRefusals(const ModelData& model, const ModelDrawnBatches& drawn) {
    static const char* const OPERATIONS[8] = { "Opaque", "Mod", "Decal", "Add", "Mod2x", "Fade", "Mod2x_Na", "Add_Na" };
    m_modelHasBatches = m_modelHasBatches || !drawn.batches.empty();

    if (!model.skeleton || !ModelRenderer::MostCopies(std::max<uint32_t>(model.skeleton->bones.Count(), 1))) {
        m_modelRefusals["too many bones"]++;
    }

    for (const ModelDrawnBatch& one : drawn.batches) {
        const ModelBatch& batch = one.batch;
        ModernPrograms::ProgramPair programs;
        const ModernPrograms::ModelMaterial newer = ModelFilePrograms::MaterialOf(model, drawn, one);
        m_stockSeeThrough += newer.blend >= ModernPrograms::ModelBlend::Blended;
        m_stockSoft += newer.softEdge;
        const ModernPrograms::ModelChoice choice = ModernPrograms::ChooseModelPrograms(ModernPrograms::MakeModelKind(newer, ModernPrograms::ModelVertices::OneBone, {}, {}), programs);

        if (choice == ModernPrograms::ModelChoice::Chosen) {
            continue;
        }

        const uint32_t blend = model.materials[batch.material].blend;
        char text[128];

        if (newer.shader == SHADER_OF_NO_PROGRAM) {
            const char* const second = batch.stageCount > 1 ? OPERATIONS[batch.effect & 7] : "";
            snprintf(text, sizeof(text), "%u textures, %s%s%s, blend %u", batch.stageCount, OPERATIONS[batch.effect >> 4 & 7], *second ? " then " : "", second, blend);
        } else {
            snprintf(text, sizeof(text), "choice %u, %u textures, effect 0x%04X, blend %u", static_cast<uint32_t>(choice), batch.stageCount, batch.effect, blend);
        }

        m_modelRefusals[text]++;
    }
}

void Check::Skin(const std::string& name, Bytes modelFile, const ModelData& model, bool stock) {
    std::vector<std::byte> file;

    if (!ReadFile(name, file)) {
        m_missing.Add(stock ? "a skin of a stock model" : "a skin of a newer model", name);
        return;
    }

    ModelCheckSink sink;
    ReadReport report;
    report.file = name;
    const std::unique_ptr<ModelSkin> skin = ReadModelSkin(file, modelFile, model, &sink, report);

    if (!skin) {
        m_refused.Add("a skin: " + report.Text(), name);
        return;
    }

    const ModelDrawnBatches drawn = FindDrawnBatches(model, *skin);
    const std::vector<ModelBatchSurface> surfaces = FindBatchSurfaces(model, *skin, drawn, sink.geometry);

    this->WriteDigest(name, *skin, drawn, surfaces);

    if (!stock) {
        m_newerSkins++;
        this->CountNewer(name, model, drawn, surfaces);
        return;
    }

    m_stockSkins++;
    m_stockBatches += skin->batches.size();
    m_stockDrawn += drawn.batches.size();
    this->CountStockRefusals(model, drawn);

    for (const ModelBatchSurface& surface : surfaces) {
        GxVk::MaterialGpu record = {};
        m_stockWithoutFormula += !SetModelMaterial(record, surface.surface);
    }
}

bool Check::Run(uint32_t kinds) {
    this->LoadNames();
    m_batches.reset(fopen("model-batches.txt", "wb"));
    m_refusedModels.reset(fopen("model-refused.txt", "wb"));

    if (!m_batches || !m_refusedModels) {
        printf("cannot write model-batches.txt or model-refused.txt\n");
        return false;
    }

    std::vector<std::string> names;
    StartupListFiles(".m2", names);
    names.erase(std::unique(names.begin(), names.end()), names.end());

    for (const std::string& name : names) {
        std::vector<std::byte> file;
        ModelFileFacts facts;
        ReadReport report;

        if (!ReadFile(name, file)) {
            m_missing.Add("a model the list of an archive names, which does not open", name);
            continue;
        }

        if (!ReadModelFacts(file, facts, report)) {
            m_refused.Add("a file that is no model the readers know: " + report.Text(), name);
            continue;
        }

        const bool stock = facts.version == Formats::Models::STOCK_VERSION;

        if (!(kinds & (stock ? 1 : 2))) {
            continue;
        }

        const std::unique_ptr<ModelData> model = this->Read(name, file, facts);

        if (!model) {
            continue;
        }

        m_model = &name;
        m_modelWhole = true;
        (stock ? m_stockModels : m_newerModels)++;

        if (model->skinFiles.empty()) {
            for (uint32_t i = 0; i < model->skinCount; i++) {
                char suffix[16];
                snprintf(suffix, sizeof(suffix), "%02u.skin", i);
                this->Skin(name.substr(0, name.size() - 3) + suffix, file, *model, stock);
            }
        }

        for (const uint32_t id : model->skinFiles) {
            if (!m_names.Find(id).empty()) {
                this->Skin(std::string(m_names.Find(id)), file, *model, stock);
            } else {
                m_skinsWithoutName += id != 0;

                if (id) {
                    m_missing.Add("a skin whose number has no name", name);
                }
            }
        }

        m_newerWholeModels += !stock && m_modelWhole;
        m_stockModelsWithoutBatches += stock && !m_modelHasBatches;
        m_stockModelsRefused += !m_modelRefusals.empty();

        for (const auto& [text, batches] : m_modelRefusals) {
            auto& entry = m_stockRefusals[text];
            entry.second = entry.first++ ? entry.second : name;
            fprintf(m_refusedModels.get(), "%s\t%s\t%u\n", name.c_str(), text.c_str(), batches);
        }

        m_modelRefusals.clear();
        m_modelHasBatches = false;

        if (kinds & 4) {
            for (const auto& [text, count] : m_modelEffects) {
                printf("effect\t%s\t%s\t%u\n", name.c_str(), text.c_str(), count);
            }

            // What a model has beside its batches.
            if (!model->emitters.empty() || !model->ribbons.empty() || !model->lights.empty()) {
                printf("parts\t%s\t%zu\t%zu\t%zu\n", name.c_str(), model->emitters.size(), model->ribbons.size(), model->lights.size());
            }
        }

        m_modelEffects.clear();
    }

    m_batches.reset();
    m_refusedModels.reset();

    if (kinds & 1) {
        printf("stock: %u models, %u skins, %llu batches: %llu drawn, the others merged into them; %llu without a formula\n", m_stockModels, m_stockSkins, static_cast<unsigned long long>(m_stockBatches),
            static_cast<unsigned long long>(m_stockDrawn), static_cast<unsigned long long>(m_stockWithoutFormula));
        printf("stock: %u models the programs of the newer client do not draw whole, %u without a batch; the models of each reason:\n", m_stockModelsRefused, m_stockModelsWithoutBatches);

        for (const auto& [text, entry] : m_stockRefusals) {
            printf("  %u x %s; first: %s\n", entry.first, text.c_str(), entry.second.c_str());
        }

        printf("stock: %llu drawn batches are see-through; %llu drawn batches ask to fade near what is behind them\n", static_cast<unsigned long long>(m_stockSeeThrough), static_cast<unsigned long long>(m_stockSoft));
    }

    if (kinds & 2) {
        printf("newer: %u models, %u skins (%u without a name), %llu batches, %llu with a formula, %llu also with a program of the game; every batch has a formula in %u models\n", m_newerModels, m_newerSkins, m_skinsWithoutName,
            static_cast<unsigned long long>(m_newerBatches), static_cast<unsigned long long>(m_newerWithFormula), static_cast<unsigned long long>(m_newerWithProgram),
            m_newerWholeModels);
        puts("textures|effect|models|batches|with a formula|blends|later weights (- none, 1 always one, c constant, v changes)|transforms (a letter each, the same for the same one)|flags|first");

        for (const auto& [key, use] : m_effects) {
            printf("%u|0x%04X|%u|%llu|%llu|%s|%s|%s|%s|%s\n", key.first, key.second, use.models, static_cast<unsigned long long>(use.batches), static_cast<unsigned long long>(use.withFormula),
                Text(use.blends).c_str(), Text(use.laterWeights).c_str(), Text(use.transforms).c_str(), Text(use.flags).c_str(), use.first.c_str());
        }
    }

    if (kinds & 2) {
        puts("edges that fade");
        m_edgeFades.Print();

        for (const auto& [values, count] : m_edgeFadeValues) {
            printf("  %u x (%g, %g, %g)\n", count, values[0], values[1], values[2]);
        }
    }

    printf("missing: %zu kinds\n", m_missing.found.size());
    m_missing.Print();
    printf("refused: %zu kinds\n", m_refused.found.size());
    m_refused.Print();
    // Nothing read is nothing proved.
    const bool found = (!(kinds & 1) || m_stockModels) && (!(kinds & 2) || m_newerModels);

    if (!found) {
        puts("no model of a kind that was asked for");
    }

    fflush(stdout);
    return found && m_refused.found.empty();
}

} // namespace

bool ModelBatchesCheck(uint32_t kinds) {
    return Check().Run(kinds);
}
