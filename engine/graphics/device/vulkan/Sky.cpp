#include "engine/graphics/device/vulkan/Sky.h"
#include <algorithm>
#include <cstring>
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

/// Records of a stage: the views of a submission share them.
constexpr uint32_t MOST_RECORDS = 64;
constexpr VkDeviceSize RECORDS_OF_STAGE = MOST_RECORDS * Modern::RECORD_BYTES;
/// Blocks and streams start at multiples of this.
constexpr VkDeviceSize BLOCK_ALIGNMENT = 64;
/// How wide and how high the pattern of the dither is.
constexpr uint32_t PATTERN_SIZE = 128;

static_assert(Modern::RECORDS_SET == GXVK_RECORDS_SET && Modern::RECORDS_BINDING == GXVK_PIXEL_RECORDS_BINDING && Modern::VERTEX_RECORDS_BINDING == GXVK_VERTEX_RECORDS_BINDING);
// The largest alignment a device may ask of the offset of a storage buffer.
static_assert(RECORDS_OF_STAGE % 256 == 0);

constexpr VkDeviceSize Aligned(VkDeviceSize bytes) {
    return (bytes + BLOCK_ALIGNMENT - 1) & ~(BLOCK_ALIGNMENT - 1);
}

bool SameShape(const Modern::SkyShape& a, const Modern::SkyShape& b) {
    return a.domeSegments == b.domeSegments && a.cloudSegments == b.cloudSegments && a.eye == b.eye;
}

} // namespace

void Sky::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_programs = std::move(programs);
    this->m_maker.Create(pipelines);
}

void Sky::Destroy() {
    if (!this->m_context) {
        return;
    }

    this->m_maker.Destroy();
    vkDestroyDescriptorPool(this->m_context->m_device, this->m_pool, nullptr);
    this->m_context->DestroyBuffer(this->m_kept);
    this->m_context->DestroyBuffer(this->m_records);
    this->m_context->DestroyImage(this->m_pattern);
    this->m_pool = VK_NULL_HANDLE;
    this->m_set = VK_NULL_HANDLE;
    this->m_patternSlot = this->m_repeatSampler = this->m_clampSampler = 0;
    this->m_made.clear();
    this->m_domePrograms = { FoundPrograms::State::Later };
    this->m_cloudHeights.clear();
    this->m_drawn = {};
    this->m_submission = 0;
    this->m_programs.reset();
    this->m_context = nullptr;
}

void Sky::WaitOnce() {
    if (!this->m_waited) {
        this->m_waited = true;
        WaitForDraws(this->m_frames->Uploads());
    }
}

VkPipeline Sky::FindPipeline(const Modern::SkyStep& step, const TargetFormats& targets) {
    auto made = std::ranges::find_if(this->m_made, [&](const Made& one) { return one.names == step.programs && one.part == step.part && one.targets == targets; });

    if (made == this->m_made.end()) {
        this->m_made.push_back({ step.programs, step.part, targets });
        made = this->m_made.end() - 1;
    }

    if (made->pipeline || made->isRefused) {
        return made->pipeline;
    }

    if (made->found.state == FoundPrograms::State::Later) {
        made->found = FindPlayerPrograms(*this->m_programs, this->m_maker, step.programs);
        made->isRefused = made->found.state == FoundPrograms::State::Never;
    }

    if (made->found.state != FoundPrograms::State::Ready) {
        return VK_NULL_HANDLE;
    }

    PipelineDesc desc;
    desc.vertex = made->found.vertex;
    desc.pixel = made->found.pixel;
    desc.records = true;
    desc.SetTargets(targets);
    desc.attributes[0] = { 0, 0, 0, VK_FORMAT_R32G32B32_SFLOAT };
    desc.attributeCount = 2;

    if (step.part == Modern::SkyPart::Planet) {
        desc.attributes[1] = { 1, 0, 3 * sizeof(float), VK_FORMAT_R32G32B32A32_SFLOAT };
        desc.attributes[2] = { 2, 0, 7 * sizeof(float), VK_FORMAT_R32G32_SFLOAT };
        desc.attributeCount = 3;
    } else {
        desc.attributes[1] = { 1, 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT };
    }

    if (step.part == Modern::SkyPart::Clouds) {
        desc.attributes[2] = { 2, 1, Modern::SKY_COLOUR_BYTES, VK_FORMAT_R32G32_SFLOAT };
        desc.attributeCount = 3;
    }

    if (step.blend == Modern::SkyBlend::Alpha) {
        desc.blend = true;
        desc.source = VK_BLEND_FACTOR_SRC_ALPHA;
        desc.destination = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    }

    made->pipeline = this->m_maker.Get(desc, &made->isRefused);
    return made->pipeline;
}

bool Sky::MakeMeshes(const SkyMeshes& meshes) {
    if (this->m_kept.handle && SameShape(meshes.shape, this->m_shape) && meshes.domeHeights == this->m_domeHeights && std::ranges::equal(meshes.cloudHeights, this->m_cloudHeights)) {
        return true;
    }

    const Modern::SkyShape& shape = meshes.shape;
    const uint32_t cloudRows = static_cast<uint32_t>(meshes.cloudHeights.size());

    // The makers below look at the rest.
    if (shape.domeSegments > Modern::SKY_MOST_SEGMENTS || shape.cloudSegments > Modern::SKY_MOST_SEGMENTS || cloudRows > Modern::SKY_MOST_CLOUD_ROWS) {
        return false;
    }

    std::array<Mesh*, 4> all = { &this->m_dome, &this->m_band, &this->m_clouds, &this->m_planet };
    this->m_dome = { 0, 0, Modern::SkyDomeVertices(shape), Modern::SkyDomeIndices(shape) };
    this->m_band = { 0, 0, Modern::SkyBandVertices(shape), Modern::SkyBandIndices(shape) };
    this->m_clouds = cloudRows >= 2 ? Mesh{ 0, 0, Modern::SkyCloudVertices(shape, cloudRows), Modern::SkyCloudIndices(shape, cloudRows) } : Mesh();
    // The places of a planet are of a view: its indices alone are kept.
    this->m_planet = { 0, 0, 0, static_cast<uint32_t>(Modern::SKY_PLANET_INDICES.size()) };
    VkDeviceSize bytes = 0;

    for (Mesh* const mesh : all) {
        mesh->places = bytes;
        mesh->indices = bytes + Aligned(mesh->vertexCount * sizeof(Modern::Vector3));
        bytes = mesh->indices + Aligned(mesh->indexCount * sizeof(uint16_t));
    }

    std::vector<std::vector<Modern::Vector3>> places;
    std::vector<std::vector<uint16_t>> indices;

    for (const Mesh* const mesh : all) {
        places.emplace_back(mesh->vertexCount);
        indices.emplace_back(mesh->indexCount);
    }

    if (!Modern::MakeSkyDome(shape, meshes.domeHeights, places[0], indices[0]) || !Modern::MakeSkyBand(shape, places[1], indices[1])
        || (cloudRows >= 2 && !Modern::MakeSkyClouds(shape, meshes.cloudHeights, places[2], indices[2]))) {
        return false;
    }

    std::ranges::copy(Modern::SKY_PLANET_INDICES, indices[3].begin());
    Buffer buffer = this->m_context->CreateBuffer(bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Sky meshes");
    const std::span<uint8_t> to = buffer.handle ? CopyTo(*this->m_frames, this->m_frames->Uploads(), buffer, 0, static_cast<uint32_t>(bytes)) : std::span<uint8_t>();

    if (to.empty()) {
        this->m_context->DestroyBuffer(buffer);
        return false;
    }

    for (size_t i = 0; i < all.size(); i++) {
        if (!places[i].empty()) {
            memcpy(to.data() + all[i]->places, places[i].data(), places[i].size() * sizeof(Modern::Vector3));
        }

        if (!indices[i].empty()) {
            memcpy(to.data() + all[i]->indices, indices[i].data(), indices[i].size() * sizeof(uint16_t));
        }
    }

    if (this->m_kept.handle) {
        this->m_frames->Retire(this->m_kept);
    }

    this->m_kept = buffer;
    this->m_shape = shape;
    this->m_domeHeights = meshes.domeHeights;
    this->m_cloudHeights.assign(meshes.cloudHeights.begin(), meshes.cloudHeights.end());
    return true;
}

bool Sky::MakeRecords() {
    if (this->m_set) {
        return true;
    }

    if (!this->m_records.handle) {
        this->m_records = this->m_context->CreateBuffer(2 * RECORDS_OF_STAGE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Sky records");

        if (!this->m_records.handle) {
            return false;
        }
    }

    if (!this->m_pool) {
        constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(1);
        VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pool.maxSets = 1;
        pool.poolSizeCount = static_cast<uint32_t>(SIZES.size());
        pool.pPoolSizes = SIZES.data();

        if (!Check(vkCreateDescriptorPool(this->m_context->m_device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
            this->m_pool = VK_NULL_HANDLE;
            return false;
        }
    }

    const VkDescriptorSetLayout setLayout = this->m_bindless->RecordsSetLayout();
    VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    info.descriptorPool = this->m_pool;
    info.descriptorSetCount = 1;
    info.pSetLayouts = &setLayout;

    if (!Check(vkAllocateDescriptorSets(this->m_context->m_device, &info, &this->m_set), "vkAllocateDescriptorSets")) {
        this->m_set = VK_NULL_HANDLE;
        return false;
    }

    // The programs of the sky read no lamp: the bindings of these stay as they are.
    const VkDescriptorBufferInfo buffers[2] = { { this->m_records.handle, 0, RECORDS_OF_STAGE }, { this->m_records.handle, RECORDS_OF_STAGE, RECORDS_OF_STAGE } };
    constexpr uint32_t BINDINGS[2] = { GXVK_PIXEL_RECORDS_BINDING, GXVK_VERTEX_RECORDS_BINDING };
    VkWriteDescriptorSet writes[2] = {};

    for (uint32_t i = 0; i < 2; i++) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = this->m_set;
        writes[i].dstBinding = BINDINGS[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo = &buffers[i];
    }

    vkUpdateDescriptorSets(this->m_context->m_device, 2, writes, 0, nullptr);
    return true;
}

bool Sky::MakePattern() {
    if (this->m_patternSlot) {
        return true;
    }

    if (!this->m_pattern.handle) {
        ImageDesc desc;
        desc.format = VK_FORMAT_R8G8B8A8_UNORM;
        desc.width = desc.height = PATTERN_SIZE;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        desc.name = "Sky dither";
        this->m_pattern = this->m_context->CreateImage(desc);
    }

    const Slice slice = this->m_pattern.handle ? this->m_frames->Upload(PATTERN_SIZE * PATTERN_SIZE * 4, 16) : Slice();

    if (!slice.data) {
        return false;
    }

    // Steps by two numbers without a common measure: the values are spread evenly in every small square of texels, and no row or
    // column of a table shows.
    constexpr double ACROSS = 0.7548776662466927;
    constexpr double DOWN = 0.5698402909980532;

    for (uint32_t y = 0; y < PATTERN_SIZE; y++) {
        for (uint32_t x = 0; x < PATTERN_SIZE; x++) {
            const double sum = x * ACROSS + y * DOWN;
            const double part = sum - static_cast<double>(static_cast<uint32_t>(sum));
            const uint8_t value = static_cast<uint8_t>(part * 255.0 + 0.5);
            const uint8_t texel[4] = { value, value, value, 255 };
            memcpy(slice.data + (y * PATTERN_SIZE + x) * sizeof(texel), texel, sizeof(texel));
        }
    }

    const VkCommandBuffer uploads = this->m_frames->Uploads();
    VkBufferImageCopy region = {};
    region.bufferOffset = slice.offset;
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { PATTERN_SIZE, PATTERN_SIZE, 1 };
    Transition(uploads, this->m_pattern, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdCopyBufferToImage(uploads, slice.buffer, this->m_pattern.handle, this->m_pattern.layout, 1, &region);
    Transition(uploads, this->m_pattern, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    this->m_patternSlot = this->m_bindless->AddImage(this->m_pattern.view);
    return this->m_patternSlot != 0;
}

bool Sky::HasPrograms() {
    if (this->m_context && this->m_programs && this->m_domePrograms.state == FoundPrograms::State::Later) {
        this->m_domePrograms = FindPlayerPrograms(*this->m_programs, this->m_maker, Modern::SkyPrograms(Modern::SkyPart::Dome, false));
    }

    return this->m_domePrograms.state == FoundPrograms::State::Ready;
}

bool Sky::Prepare(const SkyPass& pass, const TargetFormats& targets) {
    this->m_drawn = {};

    if (!this->m_context || !this->m_programs) {
        return false;
    }

    if (this->m_submission != this->m_frames->Current()) {
        this->m_submission = this->m_frames->Current();
        // 0 stands for no record.
        this->m_nextRecord = 1;
        this->m_waited = false;
    }

    const Modern::SkyPlan& plan = pass.picture.plan;
    const std::span<const Modern::SkyStep> steps = std::span(plan.steps).first(plan.stepCount);
    uint32_t wanted = 0;
    bool isReady = true;

    // All are asked for, whatever becomes of the first.
    for (uint32_t i = 0; i < steps.size(); i++) {
        if (!steps[i].programs.vertex.container.empty()) {
            this->m_drawn[i].pipeline = this->FindPipeline(steps[i], targets);
            isReady &= this->m_drawn[i].pipeline != VK_NULL_HANDLE;
            wanted++;
        }
    }

    if (!wanted) {
        return true;
    }

    isReady = isReady && this->m_nextRecord + wanted <= MOST_RECORDS && this->MakeMeshes(pass.picture.meshes) && this->MakeRecords() && this->MakePattern();

    if (!isReady) {
        this->m_drawn = {};
        return false;
    }

    if (!this->m_repeatSampler) {
        SamplerDesc sampler;
        this->m_clampSampler = this->m_bindless->Sampler(sampler);
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        this->m_repeatSampler = this->m_bindless->Sampler(sampler);
    }

    Modern::SkySlots slots;
    slots.black = Bindless::BLACK_SLOT;
    slots.dither = this->m_patternSlot;
    slots.clouds = pass.clouds;
    slots.repeatSampler = this->m_repeatSampler;
    slots.clampSampler = this->m_clampSampler;
    constexpr VkDeviceSize DOME_AT = Aligned(Modern::SKY_VIEW_BYTES);
    constexpr VkDeviceSize CLOUDS_AT = DOME_AT + Aligned(Modern::SKY_DOME_PIXEL_BYTES);
    constexpr VkDeviceSize PLANETS_AT = CLOUDS_AT + Aligned(Modern::SKY_CLOUD_PIXEL_BYTES);
    constexpr VkDeviceSize ZEROS_AT = PLANETS_AT + Aligned(Modern::SKY_PLANET_PIXEL_BYTES);
    const Slice slice = this->m_frames->Upload(ZEROS_AT + Modern::SKY_ZERO_BYTES, BLOCK_ALIGNMENT);
    const Modern::SkyLight& light = pass.picture.inputs.light;
    const Modern::SkySettings& settings = pass.picture.settings;

    if (!slice.data) {
        this->m_drawn = {};
        return false;
    }

    const std::span<std::byte> to = std::as_writable_bytes(std::span(slice.data, ZEROS_AT + Modern::SKY_ZERO_BYTES));
    const Modern::SkyBlocks blocks = { slice.address, slice.address + DOME_AT, slice.address + CLOUDS_AT, slice.address + PLANETS_AT, slice.address + ZEROS_AT };
    std::ranges::fill(to.subspan(ZEROS_AT), std::byte(0));
    isReady = Modern::FillSkyView(pass.view, to.first(Modern::SKY_VIEW_BYTES)) && Modern::FillSkyDomePixel(settings, light, to.subspan(DOME_AT, Modern::SKY_DOME_PIXEL_BYTES))
        && Modern::FillSkyCloudPixel(settings, light, to.subspan(CLOUDS_AT, Modern::SKY_CLOUD_PIXEL_BYTES)) && Modern::FillSkyPlanetPixel(light, to.subspan(PLANETS_AT, Modern::SKY_PLANET_PIXEL_BYTES));

    const uint32_t bytes = wanted * static_cast<uint32_t>(Modern::RECORD_BYTES);
    const VkDeviceSize at = this->m_nextRecord * Modern::RECORD_BYTES;
    this->WaitOnce();
    const std::span<uint8_t> pixelRecords = CopyTo(*this->m_frames, this->m_frames->Uploads(), this->m_records, at, bytes);
    const std::span<uint8_t> vertexRecords = CopyTo(*this->m_frames, this->m_frames->Uploads(), this->m_records, RECORDS_OF_STAGE + at, bytes);
    isReady = isReady && !pixelRecords.empty() && !vertexRecords.empty();
    size_t record = 0;

    for (uint32_t i = 0; isReady && i < steps.size(); i++) {
        if (steps[i].programs.vertex.container.empty()) {
            continue;
        }

        this->m_drawn[i].record = this->m_nextRecord++;
        isReady = this->FillStep(pass, steps[i], slots, blocks, std::as_writable_bytes(pixelRecords.subspan(record, Modern::RECORD_BYTES)), std::as_writable_bytes(vertexRecords.subspan(record, Modern::RECORD_BYTES)), this->m_drawn[i]);
        record += Modern::RECORD_BYTES;
    }

    if (!isReady) {
        this->m_drawn = {};
    }

    return isReady;
}

bool Sky::FillStep(const SkyPass& pass, const Modern::SkyStep& step, const Modern::SkySlots& slots, const Modern::SkyBlocks& blocks, std::span<std::byte> pixelRecord, std::span<std::byte> vertexRecord, Drawn& drawn) {
    const SkyPicture& picture = pass.picture;
    const Modern::SkyLight& light = picture.inputs.light;
    const Modern::SkyShape& shape = this->m_shape;
    const bool isPlanet = step.part == Modern::SkyPart::Planet;
    const bool isClouds = step.part == Modern::SkyPart::Clouds;
    const Mesh& mesh = isPlanet ? this->m_planet : isClouds ? this->m_clouds : step.part == Modern::SkyPart::FogBand ? this->m_band : this->m_dome;
    Modern::SkyPlanet planet;

    if (isPlanet) {
        planet = picture.inputs.planets[step.index];
        planet.layered = false;
        planet.pictures = { pass.planets[step.index] };
    }

    // A slot of 0 is a white picture: a white square, or a white sky.
    if ((isPlanet && !pass.planets[step.index]) || (isClouds && !pass.clouds)) {
        return false;
    }

    const VkDeviceSize stride = isPlanet ? Modern::SKY_PLANET_VERTEX_BYTES : isClouds ? Modern::SKY_CLOUD_VERTEX_BYTES : Modern::SKY_COLOUR_BYTES;
    const VkDeviceSize bytes = stride * (isPlanet ? Modern::SKY_PLANET_VERTICES : mesh.vertexCount);
    const Slice stream = this->m_frames->Upload(bytes, BLOCK_ALIGNMENT);

    if (!stream.data) {
        return false;
    }

    const std::span<std::byte> to = std::as_writable_bytes(std::span(stream.data, bytes));
    bool isFilled = false;

    if (isPlanet) {
        isFilled = Modern::FillSkyPlanetVertices(planet, step.alpha, light.linear, to);
    } else if (isClouds) {
        isFilled = Modern::FillSkyCloudVertices(shape, light, picture.cloudRings, picture.cloudDrift, to);
    } else if (step.part == Modern::SkyPart::FogBand) {
        isFilled = Modern::FillSkyBandColours(shape, light, step.alpha, to);
    } else {
        isFilled = Modern::FillSkyDomeColours(shape, light, to);
        const size_t count = isFilled ? std::min<size_t>(picture.ringColours.size(), Modern::SKY_DOME_RINGS * shape.domeSegments) : 0;

        // The first vertex is the top. The opacity stays.
        for (size_t i = 0; i < count; i++) {
            std::memcpy(to.data() + (1 + i) * Modern::SKY_COLOUR_BYTES, &picture.ringColours[i], sizeof(Modern::Vector3));
        }
    }

    if (!isFilled || !Modern::FillSkyPixelRecord(step.part, slots, blocks, isPlanet ? &planet : nullptr, pixelRecord) || !Modern::FillSkyVertexRecord(step.part, blocks.view, blocks.zeros, vertexRecord)) {
        return false;
    }

    drawn.indexCount = mesh.indexCount;
    drawn.indices = mesh.indices;

    if (isPlanet) {
        drawn.streamCount = 1;
        drawn.buffers = { stream.buffer };
        drawn.offsets = { stream.offset };
        drawn.strides = { stride };
    } else {
        drawn.streamCount = 2;
        drawn.buffers = { this->m_kept.handle, stream.buffer };
        drawn.offsets = { mesh.places, stream.offset };
        drawn.strides = { sizeof(Modern::Vector3), stride };
    }

    return true;
}

bool Sky::CanDraw(uint32_t step) const {
    return this->m_frames && step < this->m_drawn.size() && this->m_drawn[step].record && this->m_submission == this->m_frames->Current();
}

void Sky::Draw(VkCommandBuffer commands, uint32_t step) {
    if (!this->CanDraw(step)) {
        return;
    }

    const Drawn& drawn = this->m_drawn[step];
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, drawn.pipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_bindless->RecordsLayout(), GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
    vkCmdBindVertexBuffers2(commands, 0, drawn.streamCount, drawn.buffers.data(), drawn.offsets.data(), nullptr, drawn.strides.data());
    vkCmdBindIndexBuffer(commands, this->m_kept.handle, drawn.indices, VK_INDEX_TYPE_UINT16);
    vkCmdPushConstants(commands, this->m_bindless->RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(drawn.record), &drawn.record);
    vkCmdDrawIndexed(commands, drawn.indexCount, 1, 0, 0, 0);
}

} // namespace GxVk
