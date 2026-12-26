#include "engine/graphics/device/vulkan/Models.h"
#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstring>
#include <iterator>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/modern-programs/Decal.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"
#include "engine/math/C44Matrix.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

/// The blocks start at multiples of this.
constexpr size_t PART_ALIGNMENT = 64;
/// The memory of the blocks is filled by parts of this size, each one copy for the card.
constexpr size_t SEGMENT_BYTES = 1024 * 1024;
constexpr VkDeviceSize FIRST_BLOCKS_BYTES = 4 * SEGMENT_BYTES;
constexpr VkDeviceSize MOST_BLOCKS_BYTES = 256 * SEGMENT_BYTES;
/// Passes of all pictures of a submission.
constexpr uint32_t MOST_RECORDS = 8 * Models::MOST_ITEMS;
constexpr uint32_t SETS = 32;

/** What stands for what the vertices do not have, read again for each of them. */
struct ConstantsGpu {
    uint8_t bones[4] = {};
    uint32_t white = 0xFFFFFFFF;
    float coordinates[2] = {};
    /// The mesh of every decal.
    Modern::DecalBoxVertex box[Modern::DECAL_BOX_VERTICES] = {};
    uint16_t boxIndices[Modern::DECAL_BOX_INDICES] = {};
};

constexpr uint32_t FIRST_BOX_INDEX = offsetof(ConstantsGpu, boxIndices) / sizeof(uint16_t);
static_assert(offsetof(ConstantsGpu, boxIndices) % sizeof(uint16_t) == 0);

constexpr size_t Aligned(size_t bytes) {
    return (bytes + PART_ALIGNMENT - 1) & ~(PART_ALIGNMENT - 1);
}

static_assert(Modern::RECORDS_SET == GXVK_RECORDS_SET && Modern::RECORDS_BINDING == GXVK_PIXEL_RECORDS_BINDING && Modern::VERTEX_RECORDS_BINDING == GXVK_VERTEX_RECORDS_BINDING);
static_assert(Modern::RECORD_NUMBER_PUSH_OFFSET == 0);
static_assert(Modern::MODEL_MATRIX_BYTES == 12 * sizeof(float));

Modern::ModelQuality QualityOf(const Modern::BuildingQuality& quality) {
    Modern::ModelQuality models;
    models.shadows = quality.shadows;
    models.occlusion = quality.occlusion;
    models.localLights = quality.localLights;
    models.lightCells = quality.lightCells;
    models.fullLight = quality.fullLight;
    models.fogs = quality.fogs;
    models.fogGrid = quality.fogGrid;
    models.reflections = quality.reflections;
    models.layers = quality.layers;
    // Set by who knows of a picture of the depth of the opaque things.
    models.softEdges = false;
    return models;
}

VertexAttribute AttributeOf(Modern::ModelVertexData data, uint8_t location, bool namesBones) {
    switch (data) {
        case Modern::ModelVertexData::Place:
            return { location, 0, offsetof(ModelVertexGpu, position), VK_FORMAT_R32G32B32_SFLOAT };

        case Modern::ModelVertexData::Weights:
            return { location, 0, offsetof(ModelVertexGpu, weights), VK_FORMAT_R8G8B8A8_UNORM };

        case Modern::ModelVertexData::Bones:
            return namesBones ? VertexAttribute{ location, 0, offsetof(ModelVertexGpu, bones), VK_FORMAT_R8G8B8A8_UINT } : VertexAttribute{ location, 1, offsetof(ConstantsGpu, bones), VK_FORMAT_R8G8B8A8_UINT };

        case Modern::ModelVertexData::Normal:
            return { location, 0, offsetof(ModelVertexGpu, normal), VK_FORMAT_R32G32B32_SFLOAT };

        case Modern::ModelVertexData::Colour:
            return { location, 1, offsetof(ConstantsGpu, white), VK_FORMAT_R8G8B8A8_UNORM };

        case Modern::ModelVertexData::Coordinates1:
            return { location, 0, offsetof(ModelVertexGpu, coordinates[0]), VK_FORMAT_R32G32_SFLOAT };

        case Modern::ModelVertexData::Coordinates2:
            return { location, 0, offsetof(ModelVertexGpu, coordinates[1]), VK_FORMAT_R32G32_SFLOAT };

        case Modern::ModelVertexData::Coordinates3:
            break;
    }

    return { location, 1, offsetof(ConstantsGpu, coordinates), VK_FORMAT_R32G32_SFLOAT };
}

Modern::Matrix Values(const C44Matrix& matrix) {
    Modern::Matrix values;
    std::copy_n(&matrix.a0, values.m.size(), values.m.begin());
    return values;
}

} // namespace

Models::Models() : m_pixelRecords(Modern::RECORD_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Model pixel records"), m_vertexRecords(Modern::RECORD_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Model vertex records") {}

Models::~Models() {
    this->Destroy();
}

void Models::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_pipelines = &pipelines;
    this->m_programs = std::move(programs);
    this->m_maker.Create(pipelines);
    // What the buildings are given today, until the first pass says it.
    this->m_quality = QualityOf({});
    this->m_quality.occlusion = false;
    this->m_quality.fogGrid = false;
    this->m_ways = { ModernPrograms::LightSource::Cells, true };
}

void Models::Destroy() {
    if (!this->m_context) {
        return;
    }

    this->m_maker.Destroy();
    vkDestroyDescriptorPool(this->m_context->m_device, this->m_pool, nullptr);

    for (Image* const image : { &this->m_white, &this->m_greyTwice, &this->m_linearGreyTwice }) {
        this->m_context->DestroyImage(*image);
    }

    this->m_context->DestroyBuffer(this->m_constants);
    this->m_context->DestroyBuffer(this->m_blocks);
    this->m_pixelRecords.Destroy(*this->m_context);
    this->m_vertexRecords.Destroy(*this->m_context);
    this->m_pool = VK_NULL_HANDLE;
    this->m_whiteSlot = this->m_greyTwiceSlot = this->m_linearGreyTwiceSlot = 0;
    this->m_sets.clear();
    this->m_pairs.clear();
    this->m_choices.clear();
    this->m_targetsSeen.clear();
    this->m_drawn.clear();
    this->m_segment = {};
    this->m_scene = nullptr;
    this->m_submission = this->m_refusedIn = 0;
    this->m_blocksUsed = 0;
    this->m_isUsed = false;
    this->m_unusedSince.reset();
    this->m_programs.reset();
    this->m_hasNone = false;
    this->m_context = nullptr;
}

void Models::WaitOnce() {
    if (!this->m_waited) {
        this->m_waited = true;
        WaitForDraws(this->m_frames->Uploads());
    }
}

bool Models::MakeFlatPictures() {
    struct Flat {
        Image& image;
        uint32_t& slot;
        const char* name;
        VkClearColorValue value;
    };

    // Their doubles are 1: before the way to linear light, and after it for the colours and before it for the alpha.
    constexpr float GREY = 0.5f;
    constexpr float LINEAR_GREY = 0.7297401f;
    constexpr float LINEAR_ALPHA = 0.2176376f;
    const Flat flats[] = {
        { this->m_white, this->m_whiteSlot, "Model white", { { 1.0f, 1.0f, 1.0f, 1.0f } } },
        { this->m_greyTwice, this->m_greyTwiceSlot, "Model grey", { { GREY, GREY, GREY, GREY } } },
        { this->m_linearGreyTwice, this->m_linearGreyTwiceSlot, "Model linear grey", { { LINEAR_GREY, LINEAR_GREY, LINEAR_GREY, LINEAR_ALPHA } } },
    };

    for (const Flat& flat : flats) {
        if (flat.image.handle) {
            continue;
        }

        ImageDesc desc;
        desc.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        desc.name = flat.name;
        flat.image = this->m_context->CreateImage(desc);

        if (!flat.image.handle) {
            return false;
        }

        const VkCommandBuffer uploads = this->m_frames->Uploads();
        const VkImageSubresourceRange all = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        Transition(uploads, flat.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdClearColorImage(uploads, flat.image.handle, flat.image.layout, &flat.value, 1, &all);
        Transition(uploads, flat.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        flat.slot = this->m_bindless->AddImage(flat.image.view);
    }

    return true;
}

bool Models::MakeCommon() {
    if (this->m_pool) {
        return true;
    }

    if (!this->MakeFlatPictures()) {
        return false;
    }

    if (!this->m_constants.handle) {
        this->m_constants = this->m_context->CreateBuffer(sizeof(ConstantsGpu), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Model constants");
        this->WaitOnce();
        const std::span<uint8_t> to = this->m_constants.handle ? CopyTo(*this->m_frames, this->m_frames->Uploads(), this->m_constants, 0, sizeof(ConstantsGpu)) : std::span<uint8_t>();

        if (to.empty()) {
            this->m_context->DestroyBuffer(this->m_constants);
            return false;
        }

        ConstantsGpu constants;
        std::ranges::copy(Modern::DecalBoxVertices(), constants.box);
        std::ranges::copy(Modern::DecalBoxIndices(), constants.boxIndices);
        memcpy(to.data(), &constants, sizeof(constants));
    }

    constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(SETS);
    VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pool.maxSets = SETS;
    pool.poolSizeCount = static_cast<uint32_t>(SIZES.size());
    pool.pPoolSizes = SIZES.data();
    return Check(vkCreateDescriptorPool(this->m_context->m_device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool");
}

VkDescriptorSet Models::FindSet(const SceneOfPicture& scene) {
    const Set::Made made = { this->m_pixelRecords.Memory().handle, this->m_vertexRecords.Memory().handle, scene.lamps, scene.lampCells, scene.memory };
    Set* free = nullptr;

    for (Set& set : this->m_sets) {
        if (set.made == made) {
            set.usedIn = this->m_submission;
            return set.set;
        }

        // One that no submission under way was drawn with.
        if (set.usedIn != this->m_submission && this->m_frames->Done(set.usedIn) && (!free || set.usedIn < free->usedIn)) {
            free = &set;
        }
    }

    if (!free) {
        if (this->m_sets.size() == SETS) {
            return VK_NULL_HANDLE;
        }

        const VkDescriptorSetLayout setLayout = this->m_bindless->RecordsSetLayout();
        VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        info.descriptorPool = this->m_pool;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &setLayout;
        VkDescriptorSet set = VK_NULL_HANDLE;

        if (!Check(vkAllocateDescriptorSets(this->m_context->m_device, &info, &set), "vkAllocateDescriptorSets")) {
            return VK_NULL_HANDLE;
        }

        free = &this->m_sets.emplace_back();
        free->set = set;
    }

    const VkDescriptorBufferInfo buffers[] = { { this->m_pixelRecords.Memory().handle, 0, VK_WHOLE_SIZE }, { this->m_vertexRecords.Memory().handle, 0, VK_WHOLE_SIZE }, { scene.lamps, 0, VK_WHOLE_SIZE } };
    constexpr uint32_t BINDINGS[] = { GXVK_PIXEL_RECORDS_BINDING, GXVK_VERTEX_RECORDS_BINDING, Bindless::LAMPS_BINDING, Bindless::LAMP_CELLS_BINDING };
    VkWriteDescriptorSet writes[std::size(BINDINGS)] = {};

    for (uint32_t i = 0; i < std::size(BINDINGS); i++) {
        const bool isBuffer = i < std::size(buffers);
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = free->set;
        writes[i].dstBinding = BINDINGS[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = isBuffer ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
        writes[i].pBufferInfo = isBuffer ? &buffers[i] : nullptr;
        writes[i].pTexelBufferView = isBuffer ? nullptr : &scene.lampCells;
    }

    vkUpdateDescriptorSets(this->m_context->m_device, static_cast<uint32_t>(std::size(writes)), writes, 0, nullptr);
    free->made = made;
    free->usedIn = this->m_submission;
    return free->set;
}

void Models::SetQuality(const Modern::BuildingQuality& ofBuildings, const Modern::SceneWays& ways, bool softEdges) {
    Modern::ModelQuality quality = QualityOf(ofBuildings);
    quality.softEdges = softEdges;

    // What finds its lights by cells reads no mask: the occlusion of the buildings' scene chooses nothing here.
    if (ways.lights == Modern::LightSource::Cells) {
        quality.occlusion = false;
    }

    // The grid of the fog chooses no program: its switch is in the blocks.
    Modern::ModelQuality before = this->m_quality;
    before.fogGrid = quality.fogGrid;

    // The programs of a kind are others.
    if (quality != before || ways != this->m_ways) {
        this->m_choices.clear();
    }

    this->m_quality = quality;
    this->m_ways = ways;
}

void Models::Update(std::chrono::steady_clock::time_point now) {
    constexpr std::chrono::seconds KEEP_UNUSED(10);

    if (!this->m_context) {
        return;
    }

    if (this->m_isUsed || (!this->m_blocks.handle && !this->m_pixelRecords.Capacity() && !this->m_vertexRecords.Capacity())) {
        this->m_isUsed = false;
        this->m_unusedSince.reset();
    } else if (!this->m_unusedSince) {
        this->m_unusedSince = now;
    } else if (now - *this->m_unusedSince >= KEEP_UNUSED) {
        this->ReleaseMemory();
    }
}

void Models::ReleaseMemory() {
    // What was recorded reads them until its submission has run.
    this->m_frames->Retire(this->m_blocks);
    this->m_pixelRecords.Retire(*this->m_frames);
    this->m_vertexRecords.Retire(*this->m_frames);

    // The sets name what is gone: each is written again before it is bound.
    for (Set& set : this->m_sets) {
        set.made = {};
    }

    this->m_blocksUsed = 0;
    this->m_segment = {};
    this->m_drawn.clear();
    this->m_scene = nullptr;
    this->m_set = VK_NULL_HANDLE;
    this->m_unusedSince.reset();
}

PipelineDesc Models::Describe(const FoundPrograms& programs, const Modern::ModelKind& kind, bool namesBones, ModelCover cover, const TargetFormats& targets) const {
    PipelineDesc desc;
    desc.vertex = programs.vertex;
    desc.pixel = programs.pixel;
    desc.records = true;
    std::array<Modern::ModelVertexData, Modern::MODEL_MAX_VERTEX_INPUTS> inputs;
    desc.attributeCount = Modern::ListModelVertexInputs(kind, inputs);

    for (uint32_t i = 0; i < desc.attributeCount; i++) {
        desc.attributes[i] = AttributeOf(inputs[i], static_cast<uint8_t>(i), namesBones);
    }

    desc.SetTargets(targets);
    desc.blend = kind.blend >= Modern::ModelBlend::Blended;

    switch (kind.blend) {
        case Modern::ModelBlend::Blended:
            desc.source = VK_BLEND_FACTOR_SRC_ALPHA;
            desc.destination = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            break;

        case Modern::ModelBlend::AddedWhole:
            desc.source = VK_BLEND_FACTOR_ONE;
            desc.destination = VK_BLEND_FACTOR_ONE;
            break;

        case Modern::ModelBlend::Added:
            desc.source = VK_BLEND_FACTOR_SRC_ALPHA;
            desc.destination = VK_BLEND_FACTOR_ONE;
            break;

        case Modern::ModelBlend::Multiplied:
            desc.source = VK_BLEND_FACTOR_DST_COLOR;
            desc.destination = VK_BLEND_FACTOR_ZERO;
            break;

        case Modern::ModelBlend::MultipliedTwice:
            desc.source = VK_BLEND_FACTOR_DST_COLOR;
            desc.destination = VK_BLEND_FACTOR_SRC_COLOR;
            break;

        case Modern::ModelBlend::AddedOver:
            desc.source = VK_BLEND_FACTOR_ONE;
            desc.destination = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            break;

        default:
            break;
    }

    // The programs are those of the whole part, so the depth and the colours are the same: the card does the rest.
    if (!desc.blend && cover == ModelCover::Faded) {
        desc.blend = true;
        desc.source = VK_BLEND_FACTOR_CONSTANT_ALPHA;
        desc.destination = VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
    } else if (cover == ModelCover::DepthOnly) {
        desc.writeMask = 0;
    }

    return desc;
}

Models::Choice::State Models::FindPipeline(const Modern::ModelKind& kind, bool namesBones, ModelCover cover, const TargetFormats& targets, bool ahead, bool asksRefused, VkPipeline& pipeline) {
    Modern::ProgramPair names;

    if (Modern::ChooseModelPrograms(kind, names) != Modern::ModelChoice::Chosen) {
        return Choice::State::OtherShader;
    }

    const FoundPrograms& found = this->FindPrograms(names, asksRefused);
    bool isRefused = found.state == FoundPrograms::State::Never;

    if (found.state == FoundPrograms::State::Ready) {
        pipeline = this->m_maker.Get(this->Describe(found, kind, namesBones, cover, targets), &isRefused, ahead);
    }

    return pipeline ? Choice::State::Ready : isRefused ? Choice::State::Refused : Choice::State::Loading;
}

const FoundPrograms& Models::FindPrograms(const Modern::ProgramPair& names, bool asksRefused) {
    auto pair = std::ranges::find(this->m_pairs, names, &Pair::names);

    if (pair == this->m_pairs.end()) {
        this->m_pairs.push_back({ names });
        pair = this->m_pairs.end() - 1;
    }

    // Programs on their way are looked for again. So are refused ones when a refused kind is asked again, to no other end: the
    // translated programs keep a refusal for the session.
    if (pair->found.state == FoundPrograms::State::Later || (asksRefused && pair->found.state == FoundPrograms::State::Never)) {
        pair->found = FindPlayerPrograms(*this->m_programs, this->m_maker, names);
    }

    return pair->found;
}

uint64_t Models::NumberOf(const TargetFormats& targets) {
    auto seen = std::ranges::find(this->m_targetsSeen, targets);

    if (seen == this->m_targetsSeen.end()) {
        this->m_targetsSeen.push_back(targets);
        seen = this->m_targetsSeen.end() - 1;
    }

    return static_cast<uint64_t>(seen - this->m_targetsSeen.begin());
}

Models::Choice Models::FindDecalChoice(const Modern::ModelMaterial& material, ModelCover cover, const TargetFormats& targets) {
    using State = Choice::State;
    constexpr uint64_t OF_DECAL = 1ull << 62;
    const uint64_t key = static_cast<uint64_t>(material.shader) | static_cast<uint64_t>(std::min<uint32_t>(material.textureCount, 7)) << 17 | static_cast<uint64_t>(material.blend) << 20
        | static_cast<uint64_t>(material.unlit) << 24 | static_cast<uint64_t>(cover) << 32 | this->NumberOf(targets) << 34 | OF_DECAL;
    Choice& choice = this->m_choices[key];
    const uint64_t now = this->m_frames->Current();
    const bool wasRefused = choice.state == State::Refused;

    if (choice.state == State::Ready || choice.state == State::OtherShader || (choice.state != State::Unasked && choice.askedIn == now) || (wasRefused && now < choice.askedIn + ASK_EVERY)) {
        return choice;
    }

    choice.askedIn = now;
    choice.pipeline = VK_NULL_HANDLE;
    const Modern::DecalKind kind = Modern::MakeDecalKind(material, this->m_quality, this->m_ways);
    Modern::ProgramPair names;

    if (Modern::ChooseDecalPrograms(kind, names) != Modern::DecalChoice::Chosen) {
        choice.state = State::OtherShader;
        return choice;
    }

    const FoundPrograms& found = this->FindPrograms(names, wasRefused);
    bool isRefused = found.state == FoundPrograms::State::Never;

    if (found.state == FoundPrograms::State::Ready) {
        // It mixes with what is behind it as the other batches do.
        Modern::ModelKind blended;
        blended.blend = kind.blend;
        PipelineDesc desc = this->Describe(found, blended, false, cover, targets);
        desc.attributeCount = 2;
        desc.attributes[0] = { 0, 0, offsetof(Modern::DecalBoxVertex, place), VK_FORMAT_R32G32B32_SFLOAT };
        desc.attributes[1] = { 1, 0, offsetof(Modern::DecalBoxVertex, normal), VK_FORMAT_R32G32B32_SFLOAT };
        choice.pipeline = this->m_maker.Get(desc, &isRefused, false);
    }

    choice.state = choice.pipeline ? State::Ready : isRefused ? State::Refused : State::Loading;
    return choice;
}

Models::Choice Models::FindChoice(const Modern::ModelMaterial& material, Modern::ModelVertices vertices, bool namesBones, ModelCover cover, const TargetFormats& targets, bool ahead, bool prepass) {
    using State = Choice::State;
    const uint64_t key = static_cast<uint64_t>(material.shader) | static_cast<uint64_t>(std::min<uint32_t>(material.textureCount, 7)) << 17
        | static_cast<uint64_t>(material.blend) << 20 | static_cast<uint64_t>(material.unfogged) << 24 | static_cast<uint64_t>(material.softEdge) << 25 | static_cast<uint64_t>(material.writesDepth) << 26
        | static_cast<uint64_t>(vertices) << 27 | static_cast<uint64_t>(namesBones) << 30 | static_cast<uint64_t>(prepass) << 31 | static_cast<uint64_t>(cover) << 32
        | this->NumberOf(targets) << 34 | static_cast<uint64_t>(this->m_isSky) << 63;
    Choice& choice = this->m_choices[key];
    const uint64_t now = this->m_frames->Current();
    const bool wasRefused = choice.state == State::Refused;

    if ((choice.state == State::Ready && choice.isComplete) || choice.state == State::OtherShader || (choice.state != State::Unasked && choice.askedIn == now)) {
        return choice;
    }

    // What the card refused is asked for again now and then: the programs of a kind may be missing alone.
    if (wasRefused && now < choice.askedIn + ASK_EVERY) {
        return choice;
    }

    choice.askedIn = now;
    Modern::ModelKind kind = Modern::MakeModelKind(material, vertices, this->Quality(), this->m_ways);
    kind.prepass = prepass;
    choice.pipeline = VK_NULL_HANDLE;
    choice.state = this->FindPipeline(kind, namesBones, cover, targets, ahead, wasRefused, choice.pipeline);
    choice.isComplete = true;

    if (!prepass && kind.softEdge && kind.blend >= Modern::ModelBlend::Blended) {
        const bool standsIn = kind.quality.softEdges && choice.state != State::Ready;
        Modern::ModelKind other = kind;
        other.quality.softEdges = !kind.quality.softEdges;
        VkPipeline pipeline = VK_NULL_HANDLE;
        const State state = this->FindPipeline(other, namesBones, cover, targets, ahead || !standsIn, wasRefused, pipeline);
        choice.isComplete = choice.state != State::Loading && state != State::Loading;

        // Without the depth the soft one has nothing to read, so it never stands in for the hard one.
        if (standsIn && (state == State::Ready || state == State::Loading)) {
            choice.state = state;
            choice.pipeline = pipeline;
        }
    }

    // What is blended is in no prepass, and its colours are drawn all the same.
    if (!prepass && choice.state == State::OtherShader) {
        this->Say(material, "no programs are known for it");
    } else if (!prepass && choice.state == State::Refused) {
        this->Say(material, "its programs are missing or refused");
    }

    choice.lightIsOfDraw = Modern::ModelLightIsOfDraw(kind);
    this->m_askedIn = now;
    this->m_hasNone = !this->m_pairs.empty() && std::ranges::all_of(this->m_pairs, [](const Pair& pair) { return pair.found.state == FoundPrograms::State::Never; });
    return choice;
}

void Models::Say(const Modern::ModelMaterial& material, const char* why) {
    if (!this->m_said) {
        this->m_said = true;
        CGxDevice::Log("Vulkan: some models are drawn as before, or left out. The first kind: shader 0x%04X with %u textures and blend %u, %s", material.shader, material.textureCount, static_cast<uint32_t>(material.blend), why);
    }
}

ModelRenderer::Kind Models::FindKind(const Modern::ModelMaterial& material, Modern::ModelVertices vertices, bool namesBones, ModelCover cover, const TargetFormats& targets) {
    if (!this->m_context || !this->m_programs) {
        return ModelRenderer::Kind::Never;
    }

    switch (this->FindChoice(material, vertices, namesBones, cover, targets).state) {
        case Choice::State::Ready:
            return ModelRenderer::Kind::Ready;

        case Choice::State::Loading:
            return ModelRenderer::Kind::Later;

        default:
            return ModelRenderer::Kind::Never;
    }
}

ModelRenderer::Kind Models::FindDecalKind(const Modern::ModelMaterial& material, const TargetFormats& targets) {
    using State = Choice::State;

    if (!this->m_context || !this->m_programs) {
        return ModelRenderer::Kind::Never;
    }

    const State whole = this->FindDecalChoice(material, ModelCover::Whole, targets).state;
    const State faded = material.blend > Modern::ModelBlend::CutOut ? whole : this->FindDecalChoice(material, ModelCover::Faded, targets).state;

    if (whole == State::Ready && faded == State::Ready) {
        return ModelRenderer::Kind::Ready;
    }

    const auto comes = [](State state) { return state == State::Ready || state == State::Loading; };
    return comes(whole) && comes(faded) ? ModelRenderer::Kind::Later : ModelRenderer::Kind::Never;
}

void Models::AskFaded(const Modern::ModelMaterial& material, Modern::ModelVertices vertices, bool namesBones, const TargetFormats& targets) {
    if (this->m_context && this->m_programs) {
        this->FindChoice(material, vertices, namesBones, ModelCover::DepthOnly, targets, true);
        this->FindChoice(material, vertices, namesBones, ModelCover::Faded, targets, true);
    }
}

std::span<std::byte> Models::Allocate(size_t bytes, VkDeviceAddress& address) {
    const size_t size = Aligned(bytes);

    if (this->m_segment.memory.size() - this->m_segment.used < size) {
        const size_t segment = std::max(size, SEGMENT_BYTES);

        if (!this->m_blocks.handle || this->m_blocksUsed + segment > this->m_blocks.size) {
            const VkDeviceSize wanted = std::max<VkDeviceSize>({ FIRST_BLOCKS_BYTES, this->m_blocks.size * 2, segment });

            if (wanted > MOST_BLOCKS_BYTES || this->m_refusedIn == this->m_submission) {
                return {};
            }

            // What was recorded reads the old memory until the submission has run.
            if (this->m_blocks.handle) {
                this->m_frames->Retire(this->m_blocks);
                this->m_blocks = {};
            }

            this->m_blocks = this->m_context->CreateBuffer(wanted, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Model blocks");
            this->m_blocksUsed = 0;

            if (!this->m_blocks.handle) {
                this->m_refusedIn = this->m_submission;
                return {};
            }
        }

        this->WaitOnce();
        const std::span<uint8_t> memory = CopyTo(*this->m_frames, this->m_frames->Uploads(), this->m_blocks, this->m_blocksUsed, static_cast<uint32_t>(segment));

        if (memory.empty()) {
            this->m_refusedIn = this->m_submission;
            return {};
        }

        // What of it stays unused is copied as it is.
        this->m_segment = { memory, this->m_blocks.address + this->m_blocksUsed, 0 };
        this->m_blocksUsed += segment;
        this->m_written += segment;
    }

    address = this->m_segment.address + this->m_segment.used;
    const std::span<std::byte> to = std::as_writable_bytes(this->m_segment.memory.subspan(this->m_segment.used, bytes));
    this->m_segment.used += size;
    return to;
}

VkDeviceAddress Models::WritePlaces(const ModelPass& pass, const ModelItem& item) {
    // What the block holds of a state: the batches of a model that agree on it share their bones.
    const Modern::ModelState& state = pass.states[item.state];
    const float numbers[] = { state.colour.x, state.colour.y, state.colour.z, state.alpha, state.transforms[0].rowU.x, state.transforms[0].rowU.y, state.transforms[0].rowV.x, state.transforms[0].rowV.y,
        state.transforms[0].move.x, state.transforms[0].move.y, state.transforms[1].rowU.x, state.transforms[1].rowU.y, state.transforms[1].rowV.x, state.transforms[1].rowV.y, state.transforms[1].move.x,
        state.transforms[1].move.y };
    PlacesKey key;
    key.words[0] = item.run;
    key.words[1] = state.inRoom;
    std::ranges::transform(numbers, key.words.begin() + 2, [](float number) { return std::bit_cast<uint32_t>(number); });
    const auto found = this->m_placesOf.find(key);

    if (found != this->m_placesOf.end()) {
        return found->second;
    }

    const ModelRun& run = pass.runs[item.run];
    const std::span<const Modern::ModelPlacement> copies = pass.places.subspan(run.firstCopy, run.copyCount);
    const size_t bytes = Modern::ModelPlacesBytes(run.copyCount, run.bonesOfCopy);
    VkDeviceAddress address = 0;
    const std::span<std::byte> to = Allocate(bytes, address);

    if (to.empty() || !Modern::FillModelPlacesWithoutBones(this->m_frame, state, copies, run.bonesOfCopy, to)) {
        return 0;
    }

    for (uint32_t copy = 0; copy < run.copyCount; copy++) {
        const C44Matrix* const bones = pass.bones[run.firstCopy + copy];
        std::byte* const rows = to.data() + Modern::ModelBonesAt(copy, run.bonesOfCopy);

        for (uint32_t bone = 0; bone < run.bonesOfCopy; bone++) {
            const C44Matrix& matrix = bones[bone];
            const float values[12] = { matrix.a0, matrix.b0, matrix.c0, matrix.d0, matrix.a1, matrix.b1, matrix.c1, matrix.d1, matrix.a2, matrix.b2, matrix.c2, matrix.d2 };
            memcpy(rows + bone * sizeof(values), values, sizeof(values));
        }
    }

    this->m_placesOf.emplace(key, address);
    return address;
}

bool Models::WriteItem(const ModelPass& pass, const ModelItem& item, const Choice& choice, std::span<std::byte> pixelRecord, std::span<std::byte> vertexRecord) {
    const SceneOfPicture& scene = *this->m_scene;
    const Modern::ModelMaterial& material = pass.materials[item.material];
    const Modern::ModelState& state = pass.states[item.state];
    const ModelRun& run = pass.runs[item.run];
    const std::span<const Modern::ModelPlacement> copies = pass.places.subspan(run.firstCopy, run.copyCount);
    Modern::ModelPixelBlocks pixel;
    Modern::ModelVertexBlocks vertex;
    vertex.places = this->WritePlaces(pass, item);

    if (!vertex.places) {
        return false;
    }

    VkDeviceAddress& materialBlocks = this->m_materialOf[item.material];

    if (!materialBlocks) {
        const std::span<std::byte> to = this->Allocate(PART_ALIGNMENT + Modern::MODEL_EDGE_FADE_BYTES, materialBlocks);

        if (to.empty() || !Modern::FillModelMaterial(material, this->Quality(), to.first(Modern::MODEL_MATERIAL_BYTES)) || !Modern::FillModelEdgeFade(material, to.subspan(PART_ALIGNMENT, Modern::MODEL_EDGE_FADE_BYTES))) {
            materialBlocks = 0;
            return false;
        }
    }

    const std::span<std::byte> surface = this->Allocate(Modern::ModelSurfaceBytes(copies.size()), pixel.surface);
    // What fades is drawn once the fog lies over the screen, and has to read the grid by itself as what writes no depth does.
    Modern::ModelState ofSurface = state;
    ofSurface.afterScreenFog = item.cover == ModelCover::Faded || state.drawnShare < 1.0f;

    if (surface.empty() || !Modern::FillModelSurface(this->m_frame, material, ofSurface, this->Quality(), copies, surface)) {
        return false;
    }

    pixel.light = scene.light;

    // These programs take the light of the first copy for all of them, from a block of its own.
    if (choice.lightIsOfDraw && (copies[0].light || copies[0].highlight.x != 0.0f || copies[0].highlight.y != 0.0f || copies[0].highlight.z != 0.0f)) {
        const std::span<std::byte> light = this->Allocate(Modern::MODEL_LIGHT_BYTES, pixel.light);

        if (light.empty() || !Modern::FillModelLight(this->m_frame, copies[0], light)) {
            return false;
        }
    }

    pixel.material = materialBlocks;
    pixel.glow = scene.unread;
    pixel.cells = item.bearsLamp && scene.bearerCells ? scene.bearerCells : scene.cells;
    pixel.scene = this->m_sceneBlock;
    pixel.screen = scene.screen;
    pixel.extraLight = scene.extraLight;
    pixel.shadows = scene.shadows;
    pixel.unread = scene.unread;
    vertex.edgeFade = materialBlocks + PART_ALIGNMENT;
    vertex.projection = this->m_projection;
    vertex.unread = scene.unread;
    const uint32_t light = this->m_frame.frame.light0;
    this->m_frame.frame.light0 = item.bearsLamp && pass.bearerLight ? pass.bearerLight : light;
    const bool isFilled = Modern::FillModelPixelRecord(this->m_frame, material, this->Quality(), pixel, pixelRecord);
    this->m_frame.frame.light0 = light;
    return isFilled && Modern::FillModelVertexRecord(this->m_frame, vertex, vertexRecord);
}

bool Models::WriteDecal(const ModelPass& pass, const ModelItem& item, std::span<std::byte> pixelRecord, std::span<std::byte> vertexRecord) {
    const SceneOfPicture& scene = *this->m_scene;
    const Modern::ModelMaterial& material = pass.materials[item.material];
    const Modern::ModelState& state = pass.states[item.state];
    const uint32_t first = pass.runs[item.run].firstCopy;
    const Modern::ModelPlacement& copy = pass.places[first];
    const Modern::DecalState decal;
    Modern::ModelQuality quality = this->m_quality;
    // It lies on what the edge would fade against.
    quality.softEdges = false;
    // The bone leads to the view at once: the box is placed in a frame whose ground is the view.
    Modern::ModelPlacement placed = copy;
    placed.bonesToView = false;
    placed.toGround = Values(*pass.bones[first]);
    Modern::SceneFrame ofView = this->m_frame;
    ofView.frame.groundToView = {};
    Modern::DecalBlocks blocks;
    const std::span<std::byte> surface = this->Allocate(Modern::DECAL_SURFACE_BYTES, blocks.surface);
    const std::span<std::byte> sheet = this->Allocate(Modern::DECAL_SHEET_BYTES, blocks.sheet);
    const std::span<std::byte> box = this->Allocate(Modern::DECAL_BOX_BYTES, blocks.box);

    if (surface.empty() || sheet.empty() || box.empty() || !Modern::FillDecalSurface(this->m_frame, material, state, decal, quality, copy, surface) || !Modern::FillDecalSheet(ofView, material, state, decal, *item.decal, placed, sheet)
        || !Modern::FillDecalBox(ofView, state, decal, *item.decal, placed, box)) {
        return false;
    }

    blocks.light = scene.light;

    if (copy.light || copy.highlight.x != 0.0f || copy.highlight.y != 0.0f || copy.highlight.z != 0.0f) {
        const std::span<std::byte> light = this->Allocate(Modern::MODEL_LIGHT_BYTES, blocks.light);

        if (light.empty() || !Modern::FillModelLight(this->m_frame, copy, light)) {
            return false;
        }
    }

    blocks.scene = this->m_sceneBlock;
    blocks.screen = scene.screen;
    blocks.extraLight = scene.extraLight;
    blocks.projection = this->m_projection;
    blocks.unread = scene.unread;
    return Modern::FillDecalPixelRecord(this->m_frame, material, Modern::MakeDecalKind(material, quality, this->m_ways), pass.normals, blocks, pixelRecord) && Modern::FillDecalVertexRecord(this->m_frame, blocks, vertexRecord);
}

uint32_t Models::Prepare(const ModelPass& pass, const TargetFormats& targets, std::span<const ModelItem> items) {
    this->m_drawn.assign(items.size(), {});
    this->m_leftOut = {};
    this->m_scene = nullptr;
    this->m_set = VK_NULL_HANDLE;
    const uint32_t count = static_cast<uint32_t>(items.size());

    if (!this->m_context || !this->m_programs || !pass.scene || items.empty()) {
        this->m_leftOut.noRoom = count;
        return 0;
    }

    if (this->m_submission != this->m_frames->Current()) {
        this->m_submission = this->m_frames->Current();
        this->m_nextRecord = 1;
        this->m_waited = false;
        this->m_blocksUsed = 0;
        // The passes of a submission fill the same part one after the other.
        this->m_segment = {};
        this->m_writtenBefore = this->m_written;
        this->m_written = 0;
    }

    this->m_isUsed = true;
    this->m_placesOf.clear();
    this->m_materialOf.assign(pass.materials.size(), 0);

    if (count > MOST_ITEMS || this->m_refusedIn == this->m_submission || !this->MakeCommon()) {
        this->m_refusedIn = this->m_submission;
        this->m_leftOut.noRoom = count;
        return 0;
    }

    const SceneOfPicture& scene = *pass.scene;
    this->SetQuality(scene.quality, scene.ways, pass.softEdges);
    this->m_frame = scene.frame;

    if (pass.sky) {
        this->m_frame = Modern::MakeSkyBoxFrame(this->m_frame, *pass.sky);
    }

    const bool readsDepth = pass.softEdges || pass.normals;
    this->m_frame.viewDepth = readsDepth ? pass.viewDepth : 0;
    this->m_frame.nearestSampler = readsDepth ? pass.nearestSampler : this->m_frame.nearestSampler;
    this->m_frame.frame.fogs = pass.sky ? std::span<const Modern::Fog>() : pass.fogs;
    this->m_frame.groupFogs = pass.sky ? std::span<const Modern::Fog>() : pass.groupFogs;
    this->m_frame.white = this->m_whiteSlot;
    this->m_frame.greyTwice = this->m_frame.frame.light.linear ? this->m_linearGreyTwiceSlot : this->m_greyTwiceSlot;

    // Which are drawn, before anything is written: the records of a pass are one copy.
    std::vector<Choice> choices(count);
    uint32_t wanted = 0;

    for (uint32_t i = 0; i < count; i++) {
        const ModelItem& item = items[i];
        Choice& choice = choices[i];
        const Modern::ModelMaterial& material = pass.materials[item.material];

        // A depth without its colours, or one whose colours let what is behind through, would hide what is behind.
        const bool isLeftOut = pass.prepass && (!pass.colours || item.cover != ModelCover::Whole || pass.states[item.state].drawnShare < 1.0f);

        if (isLeftOut || (item.decal && (!pass.normals || !pass.viewDepth))) {
            choice.state = Choice::State::OtherShader;
        } else if (item.decal) {
            choice = this->FindDecalChoice(material, item.cover, targets);
        } else {
            choice = this->FindChoice(material, item.vertices, item.namesBones, item.cover, targets, false, pass.prepass);
        }

        if (pass.prepass && choice.state == Choice::State::Ready && this->FindChoice(material, item.vertices, item.namesBones, ModelCover::Whole, *pass.colours).state != Choice::State::Ready) {
            choice.state = Choice::State::OtherShader;
        }

        if (choice.state != Choice::State::Ready) {
            (choice.state == Choice::State::Loading ? this->m_leftOut.loading : choice.state == Choice::State::Refused ? this->m_leftOut.refused : this->m_leftOut.otherShader)++;
            choice.pipeline = VK_NULL_HANDLE;
        } else if (!item.hasPictures) {
            this->m_leftOut.noPictures++;
            choice.pipeline = VK_NULL_HANDLE;
        } else if ((!item.decal && (!item.vertexBuffer || !item.indices)) || !pass.runs[item.run].copyCount) {
            this->m_leftOut.noRoom++;
            choice.pipeline = VK_NULL_HANDLE;
        } else {
            wanted++;
        }
    }

    const uint32_t first = this->m_nextRecord;
    const auto pixelsBefore = this->m_pixelRecords.Memory().handle;
    const auto verticesBefore = this->m_vertexRecords.Memory().handle;
    const bool hasRoom = wanted && first + wanted <= MOST_RECORDS && this->m_pixelRecords.Reserve(*this->m_context, *this->m_frames, first + wanted, MOST_RECORDS)
        && this->m_vertexRecords.Reserve(*this->m_context, *this->m_frames, first + wanted, MOST_RECORDS);
    std::span<uint8_t> pixelRecords;
    std::span<uint8_t> vertexRecords;

    // A buffer that has grown is another one, and a later one may be given the handle of one that is gone: no set is known to name
    // the records any more.
    if (pixelsBefore != this->m_pixelRecords.Memory().handle || verticesBefore != this->m_vertexRecords.Memory().handle) {
        for (Set& set : this->m_sets) {
            set.made = {};
        }
    }

    if (hasRoom) {
        this->WaitOnce();
        pixelRecords = this->m_pixelRecords.Write(*this->m_frames, first, wanted * Modern::RECORD_BYTES);
        vertexRecords = this->m_vertexRecords.Write(*this->m_frames, first, wanted * Modern::RECORD_BYTES);
        this->m_set = !pixelRecords.empty() && !vertexRecords.empty() ? this->FindSet(scene) : VK_NULL_HANDLE;
    }

    const std::span<std::byte> sceneBlock = this->m_set ? this->Allocate(Modern::MODEL_SCENE_BYTES, this->m_sceneBlock) : std::span<std::byte>();

    std::span<std::byte> projection;
    this->m_projection = scene.projection;

    // Its depth is another than that of the world.
    if (pass.sky && !sceneBlock.empty()) {
        projection = this->Allocate(Modern::PROJECTION_BYTES, this->m_projection);
    }

    if (sceneBlock.empty() || !Modern::FillModelScene(this->m_frame, sceneBlock) || (pass.sky && (projection.empty() || !Modern::FillProjection(this->m_frame, projection)))) {
        this->m_leftOut.noRoom += wanted;
        this->m_frame.frame.fogs = {};
        this->m_frame.groupFogs = {};
        return 0;
    }

    this->m_scene = &scene;
    this->m_nextRecord += wanted;
    this->m_written += 2 * static_cast<VkDeviceSize>(wanted) * Modern::RECORD_BYTES;
    uint32_t drawn = 0;
    uint32_t record = 0;

    for (uint32_t i = 0; i < count; i++) {
        if (!choices[i].pipeline) {
            continue;
        }

        const ModelItem& item = items[i];
        const size_t at = static_cast<size_t>(record) * Modern::RECORD_BYTES;
        const uint32_t number = first + record++;
        const std::span<std::byte> pixelRecord = std::as_writable_bytes(pixelRecords.subspan(at, Modern::RECORD_BYTES));
        const std::span<std::byte> vertexRecord = std::as_writable_bytes(vertexRecords.subspan(at, Modern::RECORD_BYTES));
        const bool isWritten = item.decal ? this->WriteDecal(pass, item, pixelRecord, vertexRecord) : this->WriteItem(pass, item, choices[i], pixelRecord, vertexRecord);

        if (!isWritten) {
            // The record stays as it is: nothing is drawn with it.
            memset(pixelRecords.data() + at, 0, Modern::RECORD_BYTES);
            memset(vertexRecords.data() + at, 0, Modern::RECORD_BYTES);
            this->m_leftOut.noRoom++;
            continue;
        }

        const float shown = item.cover == ModelCover::Faded ? item.shown : -1.0f;

        if (item.decal) {
            const VkBuffer box = this->m_constants.handle;
            this->m_drawn[i] = { choices[i].pipeline, number, 1, box, offsetof(ConstantsGpu, box), box, FIRST_BOX_INDEX, Modern::DECAL_BOX_INDICES, sizeof(Modern::DecalBoxVertex), shown };
        } else {
            this->m_drawn[i] = { choices[i].pipeline, number, pass.runs[item.run].copyCount, item.vertexBuffer, item.vertexOffset, item.indices, item.firstIndex, item.indexCount, sizeof(ModelVertexGpu), shown };
        }

        drawn++;
    }

    // They are the caller's.
    this->m_frame.frame.fogs = {};
    this->m_frame.groupFogs = {};
    return drawn;
}

bool Models::CanDraw(uint32_t item) const {
    return item < this->m_drawn.size() && this->m_drawn[item].pipeline && this->m_set && this->m_submission == this->m_frames->Current();
}

void Models::Begin(VkCommandBuffer commands) {
    this->m_bound = {};
    constexpr VkDeviceSize OFFSET = 0;
    constexpr VkDeviceSize STRIDE = 0;
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_bindless->RecordsLayout(), GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
    vkCmdBindVertexBuffers2(commands, 1, 1, &this->m_constants.handle, &OFFSET, nullptr, &STRIDE);
}

void Models::Draw(VkCommandBuffer commands, uint32_t item) {
    if (!this->CanDraw(item)) {
        return;
    }

    const Drawn& drawn = this->m_drawn[item];

    if (this->m_bound.pipeline != drawn.pipeline) {
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, drawn.pipeline);
    }

    if (this->m_bound.vertexBuffer != drawn.vertexBuffer || this->m_bound.vertexOffset != drawn.vertexOffset) {
        const VkDeviceSize stride = drawn.stride;
        vkCmdBindVertexBuffers2(commands, 0, 1, &drawn.vertexBuffer, &drawn.vertexOffset, nullptr, &stride);
    }

    if (this->m_bound.indices != drawn.indices) {
        vkCmdBindIndexBuffer(commands, drawn.indices, 0, VK_INDEX_TYPE_UINT16);
    }

    if (drawn.shown >= 0.0f && this->m_bound.shown != drawn.shown) {
        const float shown[4] = { drawn.shown, drawn.shown, drawn.shown, drawn.shown };
        vkCmdSetBlendConstants(commands, shown);
    }

    vkCmdPushConstants(commands, this->m_bindless->RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(drawn.number), &drawn.number);
    vkCmdDrawIndexed(commands, drawn.indexCount, drawn.copies, drawn.firstIndex, 0, 0);
    this->m_bound = drawn;
}

Models::Use Models::InUse() const {
    Use use;
    use.bytes = this->m_pixelRecords.Memory().size + this->m_vertexRecords.Memory().size + this->m_constants.size + this->m_blocks.size;
    use.written = this->m_submission == (this->m_frames ? this->m_frames->Current() : 0) ? this->m_written : this->m_writtenBefore;
    use.pipelinesWaiting = this->m_maker.Waiting();
    use.kinds = static_cast<uint32_t>(this->m_choices.size());
    return use;
}

} // namespace GxVk
