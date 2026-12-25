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
#include "engine/base/SIMD.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/formats/layouts/ModelChunks.h"
#include "engine/formats/names/FileNames.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelBatchSurfaces.h"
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

/// A stock model and one of its skins in the structures of the file, as the client has them once the skin is loaded.
class ClientSkin {
    public:
    ClientSkin() : m_shared(new CM2Shared(nullptr)) {
        // It starts with empty ones, which are not ours to free.
        this->m_shared->m_data = nullptr;
        this->m_shared->m_skinData = nullptr;
    }
    ~ClientSkin() {
        this->Free();
        // The object of the client is left as it is: its destructor expects a cache.
    }
    ClientSkin(const ClientSkin&) = delete;
    ClientSkin& operator=(const ClientSkin&) = delete;

    /// The loading of the skin changes the lists of the model: each skin starts from the bytes of the file.
    bool Load(Bytes model, Bytes skin) {
        this->Free();
        void* const memory = SIMD::AllocA16(static_cast<uint32_t>(model.size()), __FILE__, __LINE__);
        memcpy(memory, model.data(), model.size());
        this->m_shared->m_data = static_cast<M2Data*>(memory);
        this->m_shared->m_fileSize = static_cast<uint32_t>(model.size());

        if (model.size() < sizeof(M2Data) || skin.size() < sizeof(M2SkinProfile) || !M2Init(static_cast<uint8_t*>(memory), static_cast<uint32_t>(model.size()), *this->m_shared->m_data)) {
            return false;
        }

        // As the client does once it has read the model, before its skin.
        for (M2Material& material : std::span(this->m_shared->m_data->materials.Data(), this->m_shared->m_data->materials.count)) {
            if (material.m_blendMode >= M2BLEND_MOD) {
                material.m_flags |= M2Material::FLAGS::UNLIT;
            }
        }

        this->m_skin.assign(skin.begin(), skin.end());
        M2SkinProfile* const profile = static_cast<M2SkinProfile*>(static_cast<void*>(this->m_skin.data()));
        const auto place = [&](auto& array, size_t stride) {
            if (array.offset > skin.size() || array.offset + stride * array.count > skin.size()) {
                return false;
            }

            array.Relocate(this->m_skin.data());
            return true;
        };

        if (!place(profile->vertices, 2) || !place(profile->indices, 2) || !place(profile->bones, 4) || !place(profile->skinSections, sizeof(M2SkinSection)) || !place(profile->batches, sizeof(M2Batch))) {
            return false;
        }

        this->m_shared->m_skinData = profile;
        this->m_shared->SubstituteSimpleShaders();
        this->m_shared->SubstituteSpecializedShaders();
        return true;
    }

    const M2Data& Data() const {
        return *this->m_shared->m_data;
    }

    const M2SkinProfile& Skin() const {
        return *this->m_shared->m_skinData;
    }

    private:
    void Free() {
        if (this->m_shared->m_data) {
            SIMD::FreeA16(this->m_shared->m_data);
        }

        this->m_shared->m_data = nullptr;
        this->m_shared->m_skinData = nullptr;
    }

    CM2Shared* m_shared;
    std::vector<std::byte> m_skin;
};

/// ModelTextureStage::coordinates of a texture, by the program of vertices CM2Shared::GetEffect names for the batch.
uint8_t ClientCoordinates(const M2Data& data, const M2Batch& batch, uint32_t texture) {
    const bool special = batch.m_shader & M2Batch::SHADER_ID::SPECIAL;
    const bool spheres[2] = { !special && batch.m_shader & M2COMBINER_ENVMAP << 4, special || batch.m_shader & M2COMBINER_ENVMAP };

    if (batch.m_textureCount == 1 && !special) {
        // Diffuse_Env, Diffuse_T1 or Diffuse_T2.
        return spheres[0] ? ModelTextureStage::ENVIRONMENT : data.textureCoordCombos[batch.m_textureCoordComboIndex] ? 1 : 0;
    }

    // Diffuse_T1_T2, Diffuse_T1_Env, Diffuse_Env_Env, and Diffuse_Env_T2, which reads the first set for its second texture.
    return spheres[texture] ? ModelTextureStage::ENVIRONMENT : texture && !spheres[0] ? 1 : 0;
}

/// Whether the client draws the parts of two batches as one, by the places of the lists their file names.
bool ClientJoins(const M2SkinProfile& skin, const M2Batch& a, const M2Batch& b) {
    return a.m_colorIndex == b.m_colorIndex && a.m_materialIndex == b.m_materialIndex && a.m_textureComboIndex == b.m_textureComboIndex && a.m_textureWeightComboIndex == b.m_textureWeightComboIndex
        && a.m_textureTransformComboIndex == b.m_textureTransformComboIndex && skin.skinSections[a.m_skinSectionIndex].boneComboIndex == skin.skinSections[b.m_skinSectionIndex].boneComboIndex;
}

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
    void Compare(const std::string& name, const ModelData& model, const ModelSkin& skin, const ModelDrawnBatches& drawn, const std::vector<ModelBatchSurface>& surfaces);
    void WriteDigest(const std::string& name, const ModelSkin& skin, const ModelDrawnBatches& drawn, const std::vector<ModelBatchSurface>& surfaces);
    void CountNewer(const std::string& name, const ModelData& model, const ModelDrawnBatches& drawn, const std::vector<ModelBatchSurface>& surfaces);
    void CountEdgeFades(const std::string& name, const ModelData& model, const ModelDrawnBatches& drawn);

    struct CloseFile {
        void operator()(FILE* file) const {
            fclose(file);
        }
    };

    /// A line for each skin: what its batches are drawn with.
    std::unique_ptr<FILE, CloseFile> m_batches;
    Formats::FileNames m_names;
    std::map<uint32_t, std::unique_ptr<SkeletonData>> m_skeletons;
    ClientSkin m_client;
    Counts m_differences;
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
    uint64_t m_stockMerged = 0;
    uint64_t m_stockFollowers = 0;
    uint64_t m_stockJoins = 0;
    uint64_t m_stockWithoutFormula = 0;
    uint32_t m_newerModels = 0;
    uint32_t m_newerSkins = 0;
    uint32_t m_skinsWithoutName = 0;
    uint64_t m_newerBatches = 0;
    uint64_t m_newerWithFormula = 0;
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

void Check::Compare(const std::string& name, const ModelData& model, const ModelSkin& skin, const ModelDrawnBatches& drawn, const std::vector<ModelBatchSurface>& surfaces) {
    const M2Data& data = m_client.Data();
    const M2SkinProfile& old = m_client.Skin();
    const std::vector<ModelBatchSurface> oldSurfaces = FindBatchSurfaces(data, old);
    const auto same = [&](bool condition, const char* what) {
        if (!condition) {
            m_differences.Add(what, name);
        }

        return condition;
    };
    size_t next = 0;
    uint32_t material = UINT32_MAX;

    for (uint32_t i = 0; i < old.batches.count; i++) {
        const M2Batch& batch = old.batches[i];
        const bool follows = batch.m_materialIndex == material;
        material = batch.m_materialIndex;
        m_stockBatches++;

        // CM2Shared::GetEffect gives it no program.
        if (batch.m_shader == M2Batch::SHADER_ID::SPECIAL_COMBINED) {
            m_stockMerged++;
            continue;
        }

        if (!same(next < drawn.batches.size() && drawn.batches[next].place == i, "which batches are drawn, and their order")) {
            return;
        }

        const ModelBatch& mine = drawn.batches[next].batch;
        const std::span<const ModelTextureStage> stages = drawn.Stages(mine);
        const ModelBatchSurface& surface = surfaces[next];
        const ModelBatchSurface& oldSurface = oldSurfaces[i];
        next++;
        m_stockDrawn++;
        m_stockFollowers += follows;
        same(mine.effect == batch.m_shader && mine.flags & ModelBatch::F_STOCK_EFFECT, "the effect");
        same(mine.section == batch.m_skinSectionIndex && mine.layer == batch.m_materialLayer && mine.priority == batch.m_priorityPlane, "the section, the layer or the priority");
        same(mine.color == (batch.m_colorIndex < data.colors.count ? batch.m_colorIndex : ModelBatch::NONE), "the colour");
        const M2Material& oldMaterial = data.materials[batch.m_materialIndex];
        same(model.materials[mine.material].blend == static_cast<uint16_t>(oldMaterial.m_blendMode) && model.materials[mine.material].flags == static_cast<uint16_t>(oldMaterial.m_flags), "the material");

        if (!same(stages.size() == batch.m_textureCount, "the count of textures")) {
            continue;
        }

        for (uint32_t j = 0; j < stages.size(); j++) {
            const uint16_t texture = data.textureCombos[batch.m_textureComboIndex + j];
            const uint16_t transform = data.textureTransformCombos[batch.m_textureTransformComboIndex + j];
            same(stages[j].texture == texture, "a texture");
            same(stages[j].wrap == (texture < data.textures.count ? data.textures[texture].m_flags & 3 : 0), "a wrap");
            same(stages[j].transform == (transform < data.textureTransforms.count ? transform : ModelTextureStage::NONE), "a transform");
            // The game has one for the whole batch.
            const uint16_t weight = data.textureWeightCombos[batch.m_textureWeightComboIndex];
            same(stages[j].weight == (weight < data.textureWeights.count ? weight : ModelTextureStage::NONE), j ? "the opacity on a later texture" : "the opacity");
            same(j > 1 || stages[j].coordinates == ClientCoordinates(data, batch, j), j ? "the coordinates of a later texture" : "the coordinates of the first texture");
        }

        same(surface.shared == oldSurface.shared, "the surfaces it shares");
        same(surface.textures[0] == oldSurface.textures[0] && surface.textures[1] == oldSurface.textures[1], "the textures of the material");
        GxVk::MaterialGpu record = {};
        GxVk::MaterialGpu oldRecord = {};
        // Any two words: which of them the formula reads is compared.
        ModelSurface asked = surface.surface;
        ModelSurface oldAsked = oldSurface.surface;
        asked.boneInfluences = oldAsked.boneInfluences = skin.sections[mine.section].boneInfluences;
        asked.textures[0] = oldAsked.textures[0] = 1;
        asked.textures[1] = oldAsked.textures[1] = 2;
        const std::optional<ModelProgram> program = SetModelMaterial(record, asked);
        const std::optional<ModelProgram> oldProgram = SetModelMaterial(oldRecord, oldAsked);
        m_stockWithoutFormula += !program;

        if (same(program.has_value() == oldProgram.has_value(), "whether it has a formula") && program) {
            same(program->formula == oldProgram->formula, "the formula");
            same(program->unread == oldProgram->unread, "what is left unread");
            same(!memcmp(&record, &oldRecord, sizeof(record)), "the record of the material");
        }
    }

    if (!same(next == drawn.batches.size(), "how many batches are drawn")) {
        return;
    }

    for (const ModelDrawnBatch& a : drawn.batches) {
        for (const ModelDrawnBatch& b : drawn.batches) {
            const bool joins = CanBeJoined(drawn, a.batch, b.batch, skin.sections);
            const bool clientJoins = ClientJoins(old, old.batches[a.place], old.batches[b.place]);
            m_stockJoins += clientJoins && a.place < b.place;
            same(joins || !clientJoins, "two parts the client draws as one, which are drawn apart");
            same(clientJoins || !joins, "two parts the client draws apart, which are drawn as one");
        }
    }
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
        m_newerBatches++;
        m_modelWhole = m_modelWhole && formula;
        char text[64];
        snprintf(text, sizeof(text), "%u 0x%04X%s", batch.stageCount, batch.effect, formula ? "" : " without a formula");
        m_modelEffects[text]++;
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

    if (!m_client.Load(modelFile, file)) {
        m_differences.Add("a skin the client refuses", name);
        return;
    }

    this->Compare(name, model, *skin, drawn, surfaces);
}

bool Check::Run(uint32_t kinds) {
    this->LoadNames();
    m_batches.reset(fopen("model-batches.txt", "wb"));

    if (!m_batches) {
        printf("cannot write model-batches.txt\n");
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

        if (kinds & 4) {
            for (const auto& [text, count] : m_modelEffects) {
                printf("effect\t%s\t%s\t%u\n", name.c_str(), text.c_str(), count);
            }
        }

        m_modelEffects.clear();
    }

    m_batches.reset();

    if (kinds & 1) {
        printf("stock: %u models, %u skins, %llu batches: %llu drawn, %llu merged into another, %llu drawn that follow the one before, %llu without a formula, %llu pairs the client may draw as one\n", m_stockModels, m_stockSkins,
            static_cast<unsigned long long>(m_stockBatches), static_cast<unsigned long long>(m_stockDrawn), static_cast<unsigned long long>(m_stockMerged), static_cast<unsigned long long>(m_stockFollowers),
            static_cast<unsigned long long>(m_stockWithoutFormula), static_cast<unsigned long long>(m_stockJoins));
        printf("differences with what the client draws today: %zu kinds\n", m_differences.found.size());
        m_differences.Print();
    }

    if (kinds & 2) {
        printf("newer: %u models, %u skins (%u without a name), %llu batches, %llu with a formula; every batch has one in %u models\n", m_newerModels, m_newerSkins, m_skinsWithoutName,
            static_cast<unsigned long long>(m_newerBatches), static_cast<unsigned long long>(m_newerWithFormula), m_newerWholeModels);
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
    // Nothing compared is nothing proved.
    const bool found = (!(kinds & 1) || m_stockModels) && (!(kinds & 2) || m_newerModels);

    if (!found) {
        puts("no model of a kind that was asked for");
    }

    fflush(stdout);
    return found && m_differences.found.empty() && m_refused.found.empty();
}

} // namespace

bool ModelBatchesCheck(uint32_t kinds) {
    return Check().Run(kinds);
}
