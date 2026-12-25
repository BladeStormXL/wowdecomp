#include "engine/graphics/device/vulkan/FileParticleRendererVulkan.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <iterator>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/vulkan/BuildingRendererVulkan.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/ScreenPassRendererVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

using namespace GxVk;

namespace {

namespace Modern = ModernPrograms;

// The files of the particle programs, and the entry of each that is drawn with: the list of fogs and the full light, then the soft
// edge for what is blended and the alpha key for what is cut out. Which entries the newer clients take for an emitter is not known.
constexpr std::string_view VERTEX_THREE = "particle_color_t4";
constexpr std::string_view VERTEX_ONE = "particle_color_t2";
constexpr std::string_view PIXEL_THREE = "particle_3colortex_3alphatex";
constexpr std::string_view PIXEL_ONE = "particle_mod";
constexpr uint32_t PIXEL_THREE_ENTRY = 32;
constexpr uint32_t PIXEL_ONE_ENTRY = 16;
constexpr uint32_t PIXEL_THREE_SOFT = 4;
constexpr uint32_t PIXEL_ONE_SOFT = 2;
constexpr uint32_t PIXEL_THREE_KEY = 2;
constexpr uint32_t PIXEL_ONE_KEY = 1;

constexpr size_t ROW = 16;
/// The block of the pixel stage is the surface block of a model, with these rows of its own.
constexpr size_t PIXEL_BLOCK_BYTES = Modern::ModelSurfaceBytes(1);
constexpr size_t TEXTURES_ROW = 7;
constexpr size_t COLOUR_SCALE_ROW = 8;
constexpr size_t LIGHT_ROW = 20;
/// The block of the vertex stage: two transforms of three rows, which the quads in view space leave as they are.
constexpr size_t VERTEX_BLOCK_BYTES = 18 * ROW;
constexpr size_t FIRST_TRANSFORM_ROW = 12;
constexpr size_t SECOND_TRANSFORM_ROW = 15;
/// The register of the vertex stage that reads the first fog of the scene block.
constexpr size_t VERTEX_SCENE_REGISTER = 3;
constexpr size_t PART_ALIGNMENT = 64;
constexpr uint32_t MOST_RECORDS = 8 * FileParticleRendererVulkan::MOST_DRAWS;
constexpr uint32_t SETS = 16;
constexpr VkDeviceSize FIRST_BYTES = 1024 * 1024;
constexpr VkDeviceSize MOST_BYTES = 256 * 1024 * 1024;

constexpr size_t Aligned(size_t bytes) {
    return (bytes + PART_ALIGNMENT - 1) & ~(PART_ALIGNMENT - 1);
}

constexpr size_t DRAW_BYTES = Aligned(PIXEL_BLOCK_BYTES) + Aligned(VERTEX_BLOCK_BYTES);

static_assert(Modern::RECORDS_SET == GXVK_RECORDS_SET && Modern::RECORDS_BINDING == GXVK_PIXEL_RECORDS_BINDING && Modern::VERTEX_RECORDS_BINDING == GXVK_VERTEX_RECORDS_BINDING);
static_assert(PIXEL_BLOCK_BYTES >= (LIGHT_ROW + 4) * ROW);
static_assert(VERTEX_SCENE_REGISTER < Modern::RECORD_BLOCK_ADDRESSES);

Modern::ModelQuality QualityOf(const Modern::BuildingQuality& quality) {
    Modern::ModelQuality models;
    models.shadows = quality.shadows;
    // A particle is blended: the passes over the screen do not know it, so it reads no mask of theirs.
    models.occlusion = false;
    models.localLights = quality.localLights;
    models.lightCells = quality.lightCells;
    models.fullLight = quality.fullLight;
    models.fogs = quality.fogs;
    models.fogGrid = quality.fogGrid;
    models.reflections = quality.reflections;
    models.layers = quality.layers;
    // The entries are chosen here (FindChoice).
    models.softEdges = false;
    return models;
}

/// Whether an edge can be soft: the program lowers the alpha there, and the colour of what is added times it. The colour of
/// AddedOver stays whole, so its edge would be as hard.
bool HasSoftEdge(Modern::ModelBlend blend) {
    return blend == Modern::ModelBlend::Blended || blend == Modern::ModelBlend::AddedWhole || blend == Modern::ModelBlend::Added;
}

/// Whether an emitter writes its depth: what is not blended, but while it fades.
bool WritesDepth(const FileParticleDraw& draw) {
    return draw.blend <= Modern::ModelBlend::CutOut && !draw.fades;
}

/// What the library is told of an emitter, to have the rows and the registers that a model and a particle read alike.
Modern::ModelMaterial MaterialOf(const FileParticleDraw& draw, uint32_t picture) {
    Modern::ModelMaterial material;
    material.textureCount = 1;
    material.blend = draw.blend;
    material.unlit = draw.unlit;
    material.unfogged = draw.unfogged;
    material.writesDepth = WritesDepth(draw);
    material.pictures[0] = picture;
    material.clampU[0] = draw.clampU;
    material.clampV[0] = draw.clampV;
    return material;
}

void WriteRow(std::span<std::byte> block, size_t row, const std::array<float, 4>& values) {
    memcpy(block.data() + row * ROW, values.data(), sizeof(values));
}

} // namespace

FileParticleRendererVulkan::FileParticleRendererVulkan(CGxDeviceVulkan& device)
    : m_device(device), m_pixelRecords(Modern::RECORD_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Particle pixel records"), m_vertexRecords(Modern::RECORD_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Particle vertex records") {}

FileParticleRendererVulkan::~FileParticleRendererVulkan() {
    this->Destroy();
}

void FileParticleRendererVulkan::Create() {
    this->m_maker.Create(this->m_device.m_pipelines);
    this->m_created = true;
}

void FileParticleRendererVulkan::Destroy() {
    if (!this->m_created) {
        return;
    }

    Context& context = this->m_device.m_vk;
    this->m_maker.Destroy();
    vkDestroyDescriptorPool(context.m_device, this->m_pool, nullptr);
    context.DestroyBuffer(this->m_blocks);
    context.DestroyBuffer(this->m_vertices);
    this->m_pixelRecords.Destroy(context);
    this->m_vertexRecords.Destroy(context);
    this->m_pool = VK_NULL_HANDLE;
    this->m_sets.clear();
    this->m_pairs.clear();
    this->m_choices.clear();
    this->m_targetsSeen.clear();
    this->m_drawn.clear();
    this->m_set = VK_NULL_HANDLE;
    this->m_submission = 0;
    this->m_blocksUsed = this->m_verticesUsed = 0;
    this->m_isUsed = false;
    this->m_unusedSince.reset();
    this->m_hasNone = false;
    this->m_created = false;
}

void FileParticleRendererVulkan::ReleaseMemory() {
    Frames& frames = this->m_device.m_frames;
    // What was recorded reads them until its submission has run.
    frames.Retire(this->m_blocks);
    frames.Retire(this->m_vertices);
    this->m_pixelRecords.Retire(frames);
    this->m_vertexRecords.Retire(frames);

    // The sets name what is gone: each is written again before it is bound.
    for (Set& set : this->m_sets) {
        set.pixelRecords = set.vertexRecords = VK_NULL_HANDLE;
    }

    this->m_blocksUsed = this->m_verticesUsed = 0;
    this->m_drawn = {};
    this->m_set = VK_NULL_HANDLE;
    this->m_unusedSince.reset();
}

bool FileParticleRendererVulkan::HoldsMemory() const {
    return this->m_blocks.handle || this->m_vertices.handle || this->m_pixelRecords.Capacity() || this->m_vertexRecords.Capacity();
}

void FileParticleRendererVulkan::Update() {
    constexpr std::chrono::seconds KEEP_UNUSED(10);

    if (!this->m_created) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();

    if (this->m_isUsed || !this->HoldsMemory()) {
        this->m_isUsed = false;
        this->m_unusedSince.reset();
    } else if (!this->m_unusedSince) {
        this->m_unusedSince = now;
    } else if (now - *this->m_unusedSince >= KEEP_UNUSED) {
        this->ReleaseMemory();
    }
}

bool FileParticleRendererVulkan::HasPrograms() {
    return this->m_created && this->m_device.m_context && this->m_device.m_translated && (!this->m_hasNone || this->m_device.m_frames.Current() >= this->m_askedIn + ASK_EVERY);
}

FileParticleRenderer::State FileParticleRendererVulkan::Find(const FileParticleDraw& draw) {
    if (!this->m_created || !this->m_device.m_context) {
        return State::Refused;
    }

    VkPipeline pipeline = VK_NULL_HANDLE;
    return this->FindPipeline(draw, this->m_device.m_world->CurrentFormats(), this->m_device.m_screenPasses->FindViewDepth().picture != 0, pipeline);
}

FileParticleRenderer::State FileParticleRendererVulkan::FindPipeline(const FileParticleDraw& draw, const TargetFormats& targets, bool hasViewDepth, VkPipeline& pipeline) {
    const bool isSoft = hasViewDepth && HasSoftEdge(draw.blend);
    Choice choice = this->FindChoice(draw, targets, isSoft);

    // A hard edge until the soft one is there. It is asked for all the same: a view without a depth must not wait for it.
    if (isSoft) {
        const Choice hard = this->FindChoice(draw, targets, false);
        choice = choice.state == State::Ready || hard.state == State::Refused ? choice : hard;
    }

    if (choice.state != State::Ready) {
        return choice.state;
    }

    WorldTables& tables = this->m_device.m_world->Tables();

    for (uint32_t texture = 0; texture < (draw.threeTextures ? 3u : 1u); texture++) {
        if (!tables.TextureSlot(draw.textures[texture] & GXVK_TEXTURE_NUMBER_MASK)) {
            return State::Loading;
        }
    }

    pipeline = choice.pipeline;
    return State::Ready;
}

FileParticleRendererVulkan::Choice FileParticleRendererVulkan::FindChoice(const FileParticleDraw& draw, const TargetFormats& targets, bool isSoft) {
    auto seen = std::ranges::find(this->m_targetsSeen, targets);

    if (seen == this->m_targetsSeen.end()) {
        this->m_targetsSeen.push_back(targets);
        seen = this->m_targetsSeen.end() - 1;
    }

    const bool isMixed = draw.fades && draw.blend <= Modern::ModelBlend::CutOut;
    const uint64_t key = static_cast<uint64_t>(draw.threeTextures) | static_cast<uint64_t>(draw.blend) << 1 | static_cast<uint64_t>(isMixed) << 7 | static_cast<uint64_t>(isSoft) << 8 | static_cast<uint64_t>(seen - this->m_targetsSeen.begin()) << 9;
    auto found = std::ranges::find(this->m_choices, key, &Choice::key);

    if (found == this->m_choices.end()) {
        this->m_choices.push_back({ key });
        found = this->m_choices.end() - 1;
    }

    Choice& choice = *found;
    const uint64_t now = this->m_device.m_frames.Current();
    const bool wasRefused = choice.state == State::Refused;

    if (choice.state == State::Ready || (choice.isAsked && choice.askedIn == now) || (wasRefused && now < choice.askedIn + ASK_EVERY)) {
        return choice;
    }

    choice.isAsked = true;
    choice.askedIn = now;
    const bool isKeyed = draw.blend == Modern::ModelBlend::CutOut;
    const uint32_t entry = draw.threeTextures ? PIXEL_THREE_ENTRY + (isSoft ? PIXEL_THREE_SOFT : 0) + (isKeyed ? PIXEL_THREE_KEY : 0) : PIXEL_ONE_ENTRY + (isSoft ? PIXEL_ONE_SOFT : 0) + (isKeyed ? PIXEL_ONE_KEY : 0);
    Modern::ProgramPair names;
    names.vertex = { draw.threeTextures ? VERTEX_THREE : VERTEX_ONE, 0, Modern::Stage::Vertex };
    names.pixel = { draw.threeTextures ? PIXEL_THREE : PIXEL_ONE, entry, Modern::Stage::Pixel };
    auto pair = std::ranges::find(this->m_pairs, names, &Pair::names);

    if (pair == this->m_pairs.end()) {
        this->m_pairs.push_back({ names });
        pair = this->m_pairs.end() - 1;
    }

    // Programs on their way are looked for again, and refused ones when a refused kind is asked again.
    if (pair->found.state == FoundPrograms::State::Later || (wasRefused && pair->found.state == FoundPrograms::State::Never)) {
        pair->found = FindPlayerPrograms(*this->m_device.m_translated, this->m_maker, names);
    }

    bool isRefused = pair->found.state == FoundPrograms::State::Never;

    if (pair->found.state == FoundPrograms::State::Ready) {
        PipelineDesc desc;
        desc.vertex = pair->found.vertex;
        desc.pixel = pair->found.pixel;
        desc.records = true;
        desc.attributeCount = 6;
        desc.attributes[0] = { 0, 0, offsetof(FileParticleVertex, position), VK_FORMAT_R32G32B32_SFLOAT };
        desc.attributes[1] = { 1, 0, offsetof(FileParticleVertex, colour), VK_FORMAT_R32G32B32A32_SFLOAT };
        desc.attributes[2] = { 2, 0, offsetof(FileParticleVertex, tile), VK_FORMAT_R32G32_SFLOAT };
        desc.attributes[3] = { 3, 0, offsetof(FileParticleVertex, cut), VK_FORMAT_R32G32_SFLOAT };
        desc.attributes[4] = { 4, 0, offsetof(FileParticleVertex, second), VK_FORMAT_R32G32_SFLOAT };
        desc.attributes[5] = { 5, 0, offsetof(FileParticleVertex, third), VK_FORMAT_R32G32_SFLOAT };
        desc.SetTargets(targets);
        desc.blend = isMixed || draw.blend >= Modern::ModelBlend::Blended;

        // The blend of an emitter, read as the numbers of a material.
        switch (isMixed ? Modern::ModelBlend::Blended : draw.blend) {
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

        choice.pipeline = this->m_maker.Get(desc, &isRefused);
    }

    choice.state = choice.pipeline ? State::Ready : isRefused ? State::Refused : State::Loading;

    // One that is refused with a soft edge is drawn with a hard one.
    if (choice.state == State::Refused && !isSoft && !this->m_said) {
        this->m_said = true;
        CGxDevice::Log("Vulkan: some particles of the newer models are left out. The first kind: %u textures and blend %u, its programs are missing or refused", draw.threeTextures ? 3u : 1u, static_cast<uint32_t>(draw.blend));
    }

    this->m_askedIn = now;
    // The programs of one texture may be missing without those of three.
    const auto isAsked = [&](std::string_view container) { return std::ranges::any_of(this->m_pairs, [&](const Pair& one) { return one.names.pixel.container == container; }); };
    this->m_hasNone = isAsked(PIXEL_ONE) && isAsked(PIXEL_THREE) && std::ranges::all_of(this->m_pairs, [](const Pair& one) { return one.found.state == FoundPrograms::State::Never; });
    return choice;
}

VkDescriptorSet FileParticleRendererVulkan::FindSet(const SceneOfPicture& scene) {
    Frames& frames = this->m_device.m_frames;
    Set* free = nullptr;

    if (!this->m_pool) {
        constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(SETS);
        VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pool.maxSets = SETS;
        pool.poolSizeCount = static_cast<uint32_t>(SIZES.size());
        pool.pPoolSizes = SIZES.data();

        if (!Check(vkCreateDescriptorPool(this->m_device.m_vk.m_device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
            return VK_NULL_HANDLE;
        }
    }

    for (Set& set : this->m_sets) {
        if (set.pixelRecords == this->m_pixelRecords.Memory().handle && set.vertexRecords == this->m_vertexRecords.Memory().handle && set.lamps == scene.lamps && set.lampCells == scene.lampCells && set.memory == scene.memory
            && set.pixelRecords) {
            set.usedIn = this->m_submission;
            return set.set;
        }

        // One that no submission under way was drawn with.
        if (set.usedIn != this->m_submission && frames.Done(set.usedIn) && (!free || set.usedIn < free->usedIn)) {
            free = &set;
        }
    }

    if (!free) {
        if (this->m_sets.size() == SETS) {
            return VK_NULL_HANDLE;
        }

        const VkDescriptorSetLayout setLayout = this->m_device.m_bindless.RecordsSetLayout();
        VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        info.descriptorPool = this->m_pool;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &setLayout;
        VkDescriptorSet set = VK_NULL_HANDLE;

        if (!Check(vkAllocateDescriptorSets(this->m_device.m_vk.m_device, &info, &set), "vkAllocateDescriptorSets")) {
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

    vkUpdateDescriptorSets(this->m_device.m_vk.m_device, static_cast<uint32_t>(std::size(writes)), writes, 0, nullptr);
    free->pixelRecords = buffers[0].buffer;
    free->vertexRecords = buffers[1].buffer;
    free->lamps = scene.lamps;
    free->lampCells = scene.lampCells;
    free->memory = scene.memory;
    free->usedIn = this->m_submission;
    return free->set;
}

std::span<std::byte> FileParticleRendererVulkan::Allocate(Buffer& buffer, VkDeviceSize& used, VkBufferUsageFlags usage, const char* name, size_t bytes, VkDeviceSize* offset) {
    Frames& frames = this->m_device.m_frames;

    if (!buffer.handle || used + bytes > buffer.size) {
        if (bytes > MOST_BYTES) {
            return {};
        }

        const VkDeviceSize wanted = std::min(std::max<VkDeviceSize>({ FIRST_BYTES, buffer.size * 2, bytes }), MOST_BYTES);

        // What was recorded reads the old memory until the submission has run.
        if (buffer.handle) {
            frames.Retire(buffer);
            buffer = {};
        }

        buffer = this->m_device.m_vk.CreateBuffer(wanted, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, name);
        used = 0;

        if (!buffer.handle) {
            return {};
        }
    }

    if (!this->m_waited) {
        this->m_waited = true;
        WaitForDraws(frames.Uploads());
    }

    const std::span<uint8_t> memory = CopyTo(frames, frames.Uploads(), buffer, used, static_cast<uint32_t>(bytes));

    if (memory.empty()) {
        return {};
    }

    *offset = used;
    used += bytes;
    this->m_counts.bytes += bytes;
    return std::as_writable_bytes(memory);
}

uint32_t FileParticleRendererVulkan::Prepare(const FileParticleView& view) {
    JOBS_ASSERT_SERIAL();
    WorldRendererVulkan& world = *this->m_device.m_world;
    Frames& frames = this->m_device.m_frames;
    const uint32_t asked = static_cast<uint32_t>(view.draws.size());
    const uint32_t count = std::min(asked, MOST_DRAWS);
    this->m_drawn.assign(count, {});
    this->m_counts = {};
    this->m_set = VK_NULL_HANDLE;
    this->m_begins = true;
    const SceneOfPicture* const scene = this->m_created && this->m_device.m_context && world.CanRecord() ? this->m_device.m_buildings->Buildings().Scene() : nullptr;

    if (!scene || !count || view.vertices.empty()) {
        this->m_counts.notReady = asked;
        return 0;
    }

    this->m_counts.notReady = asked - count;

    if (this->m_submission != frames.Current()) {
        this->m_submission = frames.Current();
        this->m_nextRecord = 1;
        this->m_waited = false;
        this->m_blocksUsed = this->m_verticesUsed = 0;
    }

    this->m_isUsed = true;
    this->m_targets = world.CurrentFormats();
    this->m_quality = QualityOf(scene->quality);
    this->m_frame = scene->frame;
    this->m_frame.frame.fogs = view.frame.frame.fogs;
    this->m_frame.groupFogs = view.frame.groupFogs;
    WorldTables& tables = world.Tables();
    const ScreenPassRendererVulkan::ViewDepth depth = this->m_device.m_screenPasses->FindViewDepth();
    this->m_frame.viewDepth = depth.picture;
    this->m_frame.nearestSampler = depth.picture ? depth.sampler : this->m_frame.nearestSampler;

    // Which are drawn, before anything is written: the records of a pass are one copy.
    uint32_t wanted = 0;

    for (uint32_t i = 0; i < count; i++) {
        const State state = this->FindPipeline(view.draws[i], this->m_targets, depth.picture != 0, this->m_drawn[i].pipeline);
        this->m_counts.loading += state == State::Loading;
        this->m_counts.refused += state == State::Refused;
        wanted += state == State::Ready;
    }

    if (!wanted) {
        return 0;
    }

    // The scene of the buildings is made ready in the next frames too, even when no building is drawn.
    this->m_device.m_buildings->ShareScene();
    Context& context = this->m_device.m_vk;
    const uint32_t first = this->m_nextRecord;
    const VkBuffer pixelsBefore = this->m_pixelRecords.Memory().handle;
    const VkBuffer verticesBefore = this->m_vertexRecords.Memory().handle;
    const bool hasRoom = first + wanted <= MOST_RECORDS && this->m_pixelRecords.Reserve(context, frames, first + wanted, MOST_RECORDS) && this->m_vertexRecords.Reserve(context, frames, first + wanted, MOST_RECORDS);
    // A buffer that has grown is another one, and a later one may be given the handle of one that is gone: no set is known to name
    // the records any more.
    if (pixelsBefore != this->m_pixelRecords.Memory().handle || verticesBefore != this->m_vertexRecords.Memory().handle) {
        for (Set& set : this->m_sets) {
            set.pixelRecords = set.vertexRecords = VK_NULL_HANDLE;
        }
    }

    VkDeviceSize blocksAt = 0;
    VkDeviceSize verticesAt = 0;
    const size_t sceneBytes = Aligned(Modern::MODEL_SCENE_BYTES);
    const std::span<std::byte> blocks = hasRoom ? this->Allocate(this->m_blocks, this->m_blocksUsed, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Particle blocks", sceneBytes + wanted * DRAW_BYTES, &blocksAt) : std::span<std::byte>();
    const std::span<std::byte> vertices = blocks.empty() ? std::span<std::byte>() : this->Allocate(this->m_vertices, this->m_verticesUsed, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, "Particle vertices", view.vertices.size_bytes(), &verticesAt);
    const std::span<uint8_t> pixelRecords = vertices.empty() ? std::span<uint8_t>() : this->m_pixelRecords.Write(frames, first, wanted * Modern::RECORD_BYTES);
    const std::span<uint8_t> vertexRecords = pixelRecords.empty() ? std::span<uint8_t>() : this->m_vertexRecords.Write(frames, first, wanted * Modern::RECORD_BYTES);
    this->m_set = vertexRecords.empty() ? VK_NULL_HANDLE : this->FindSet(*scene);

    if (!this->m_set || !Modern::FillModelScene(this->m_frame, blocks.first(Modern::MODEL_SCENE_BYTES))) {
        this->m_set = VK_NULL_HANDLE;
        this->m_counts.notReady += wanted;
        this->m_frame.frame.fogs = {};
        this->m_frame.groupFogs = {};
        return 0;
    }

    memset(blocks.data() + Modern::MODEL_SCENE_BYTES, 0, blocks.size() - Modern::MODEL_SCENE_BYTES);
    memcpy(vertices.data(), view.vertices.data(), view.vertices.size_bytes());
    this->m_nextRecord += wanted;
    this->m_counts.bytes += 2 * static_cast<uint64_t>(wanted) * Modern::RECORD_BYTES;
    const VkDeviceAddress blocksAddress = this->m_blocks.address + blocksAt;
    const uint32_t firstVertex = static_cast<uint32_t>(verticesAt / sizeof(FileParticleVertex));
    const uint32_t samplers[] = { this->m_frame.frame.layerSampler, this->m_frame.clampUSampler, this->m_frame.clampVSampler, this->m_frame.clampBothSampler };
    uint32_t record = 0;

    for (uint32_t i = 0; i < count; i++) {
        Drawn& drawn = this->m_drawn[i];

        if (!drawn.pipeline) {
            continue;
        }

        const FileParticleDraw& draw = view.draws[i];
        const size_t at = sceneBytes + record * DRAW_BYTES;
        const std::span<std::byte> pixelBlock = blocks.subspan(at, PIXEL_BLOCK_BYTES);
        const std::span<std::byte> vertexBlock = blocks.subspan(at + Aligned(PIXEL_BLOCK_BYTES), VERTEX_BLOCK_BYTES);
        const std::span<std::byte> pixelRecord = std::as_writable_bytes(pixelRecords.subspan(static_cast<size_t>(record) * Modern::RECORD_BYTES, Modern::RECORD_BYTES));
        const std::span<std::byte> vertexRecord = std::as_writable_bytes(vertexRecords.subspan(static_cast<size_t>(record) * Modern::RECORD_BYTES, Modern::RECORD_BYTES));
        // A register the program does not read still names a slot that holds a picture.
        std::array<uint32_t, 3> pictures = { this->m_frame.black, this->m_frame.black, this->m_frame.black };

        for (uint32_t texture = 0; texture < (draw.threeTextures ? 3u : 1u); texture++) {
            pictures[texture] = tables.TextureSlot(draw.textures[texture] & GXVK_TEXTURE_NUMBER_MASK);
        }

        const Modern::ModelMaterial material = MaterialOf(draw, pictures[0]);
        Modern::ModelState state;
        state.inRoom = draw.inRoom;
        Modern::ModelPlacement copy;
        copy.bonesToView = true;
        copy.light = draw.light;
        std::array<std::byte, Modern::MODEL_LIGHT_BYTES> light;
        Modern::ModelPixelBlocks pixel;
        pixel.surface = blocksAddress + at;
        pixel.material = pixel.surface;
        pixel.glow = scene->unread;
        pixel.cells = scene->cells;
        pixel.scene = blocksAddress;
        pixel.screen = scene->screen;
        pixel.extraLight = scene->extraLight;
        pixel.light = scene->light;
        pixel.shadows = scene->shadows;
        pixel.unread = scene->unread;
        Modern::ModelVertexBlocks vertex;
        vertex.places = blocksAddress + at + Aligned(PIXEL_BLOCK_BYTES);
        vertex.edgeFade = vertex.places;
        vertex.projection = scene->projection;
        vertex.unread = scene->unread;
        const bool isWritten = Modern::FillModelSurface(this->m_frame, material, state, this->m_quality, { &copy, 1 }, pixelBlock) && Modern::FillModelLight(this->m_frame, copy, light)
            && Modern::FillModelPixelRecord(this->m_frame, material, this->m_quality, pixel, pixelRecord) && Modern::FillModelVertexRecord(this->m_frame, vertex, vertexRecord);

        if (!isWritten) {
            // The records stay empty: nothing is drawn with them.
            memset(pixelRecord.data(), 0, pixelRecord.size());
            memset(vertexRecord.data(), 0, vertexRecord.size());
            drawn.pipeline = VK_NULL_HANDLE;
            this->m_counts.notReady++;
            record++;
            continue;
        }

        // What a particle reads where a model reads something else: how its textures are multiplied, the factor of its colour,
        // and the light of the frame for one that is lit.
        WriteRow(pixelBlock, TEXTURES_ROW, { static_cast<float>(draw.doubled), 0.0f, 1.0f, 0.0f });
        WriteRow(pixelBlock, COLOUR_SCALE_ROW, { draw.colourScale, draw.colourScale, 0.0f, 0.0f });
        constexpr size_t LIGHT_ROWS[] = { 0, 2, 1, 6 };

        for (size_t row = 0; row < std::size(LIGHT_ROWS); row++) {
            memcpy(pixelBlock.data() + (LIGHT_ROW + row) * ROW, light.data() + LIGHT_ROWS[row] * ROW, ROW);
        }

        constexpr float IDENTITY[12] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
        memcpy(vertexBlock.data() + FIRST_TRANSFORM_ROW * ROW, IDENTITY, sizeof(IDENTITY));
        memcpy(vertexBlock.data() + SECOND_TRANSFORM_ROW * ROW, IDENTITY, sizeof(IDENTITY));

        // The pictures of the emitter and their samplers: the first by its own wrap, the layers repeat.
        const uint32_t ownSamplers[] = { samplers[(draw.clampU ? 1 : 0) | (draw.clampV ? 2 : 0)], samplers[0], samplers[0] };
        memcpy(pixelRecord.data() + (Modern::RECORD_BLOCK_ADDRESSES * 8 + Modern::RECORD_FIRST_IMAGE_WORD * 4), pictures.data(), sizeof(pictures));
        memcpy(pixelRecord.data() + (Modern::RECORD_BLOCK_ADDRESSES * 8 + Modern::RECORD_FIRST_SAMPLER_WORD * 4), ownSamplers, sizeof(ownSamplers));
        // The vertex stage works the fog out from the first fog of the scene block.
        const uint64_t sceneAddress = blocksAddress;
        memcpy(vertexRecord.data() + VERTEX_SCENE_REGISTER * 8, &sceneAddress, sizeof(sceneAddress));

        drawn = { drawn.pipeline, first + record, firstVertex + draw.firstVertex, draw.vertexCount, WritesDepth(draw) };
        this->m_counts.drawn++;
        record++;
    }

    // They are the caller's.
    this->m_frame.frame.fogs = {};
    this->m_frame.groupFogs = {};
    return this->m_counts.drawn;
}

bool FileParticleRendererVulkan::CanDraw(uint32_t draw) const {
    return draw < this->m_drawn.size() && this->m_drawn[draw].pipeline && this->m_set && this->m_device.m_context && this->m_submission == this->m_device.m_frames.Current()
        && this->m_targets == this->m_device.m_world->CurrentFormats();
}

void FileParticleRendererVulkan::Draw(uint32_t draw) {
    JOBS_ASSERT_SERIAL();

    if (!this->CanDraw(draw)) {
        return;
    }

    const Drawn& drawn = this->m_drawn[draw];
    const VkCommandBuffer commands = this->m_device.m_frames.Commands();
    WorldPipeline states;
    states.culling = 0;
    states.depthTest = true;
    states.depthWrite = drawn.writesDepth;

    if (!this->m_device.m_world->BeginStates(commands, states)) {
        return;
    }

    if (this->m_begins) {
        this->m_begins = false;
        this->m_bound = VK_NULL_HANDLE;
        constexpr VkDeviceSize OFFSET = 0;
        constexpr VkDeviceSize STRIDE = sizeof(FileParticleVertex);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_device.m_bindless.RecordsLayout(), GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
        vkCmdBindVertexBuffers2(commands, 0, 1, &this->m_vertices.handle, &OFFSET, nullptr, &STRIDE);
        // The next draw of anything else binds its own.
        CGxDeviceVulkan::DrawState& state = *this->m_device.m_drawState;
        CGxDeviceVulkan::DrawState::Bound& bound = state.bound;
        bound.pipeline = VK_NULL_HANDLE;
        std::ranges::fill(bound.vertexBuffers, VkBuffer(VK_NULL_HANDLE));
        bound.indexBuffer = VK_NULL_HANDLE;
        bound.world = {};
        state.pushMin = 0;
        state.pushMax = sizeof(Push);
    }

    if (this->m_bound != drawn.pipeline) {
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, drawn.pipeline);
        this->m_bound = drawn.pipeline;
    }

    vkCmdPushConstants(commands, this->m_device.m_bindless.RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(drawn.record), &drawn.record);
    vkCmdDraw(commands, drawn.vertexCount, 1, drawn.firstVertex, 0);

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
    GxPerfAdd(GxPerf_Primitives, drawn.vertexCount / 3);
#endif
}
