#include "engine/graphics/device/vulkan/Grass.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <Shaders/GrassBegin.h>
#include <Shaders/GrassCount.h>
#include <Shaders/GrassPlace.h>
#include <Shaders/GrassTest.h>
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

constexpr uint32_t NONE = GrassRenderer::NONE;
/// The origin of the places is at multiples of this, and moves when the eye is farther than this from it.
constexpr float ORIGIN_STEP = 256.0f;
/// The picture of the lamps follows the eye by this many texels.
constexpr float LAMP_STEP_TEXELS = 16.0f;
/// Blocks start at multiples of this.
constexpr VkDeviceSize BLOCK_ALIGNMENT = 64;
constexpr uint32_t WORK_BYTES = 16;
constexpr uint32_t SETS = 8;
constexpr uint32_t GROUND_INDICES = Modern::GRASS_CELLS * Modern::GRASS_CELLS * 4 * 3;
/// Records of a view: the two steps of the lamps, then the models in the order of their draws.
constexpr uint32_t LAMP_GROUND_RECORD = 0;
constexpr uint32_t LAMPS_RECORD = 1;
constexpr uint32_t FIRST_PLANT_RECORD = 2;
constexpr VkFormat DEPTH_FORMAT = VK_FORMAT_D32_SFLOAT;

/** A vertex of the ground seen from above. The places are those of the world: a texel of the picture is far larger than their steps. */
struct GroundVertex {
    float place[3];
    int8_t normal[4];
};

static_assert(sizeof(GroundVertex) == 16);
static_assert(sizeof(GrassPlantGpu) == Modern::GRASS_INSTANCE_BYTES && sizeof(GrassDrawGpu) == sizeof(VkDrawIndexedIndirectCommand));
static_assert(Modern::RECORD_NUMBER_PUSH_OFFSET == 0);
static_assert(Bindless::INSTANCE_BINDING != Bindless::ZERO_BINDING);

VkFormat FormatOf(Modern::PictureFormat format) {
    switch (format) {
        case Modern::PictureFormat::R32Float:
            return VK_FORMAT_R32_SFLOAT;

        case Modern::PictureFormat::RGBA8:
            return VK_FORMAT_R8G8B8A8_UNORM;

        default:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
    }
}

/// What the uploads wrote, for all that comes after it.
void ShowWrites(VkCommandBuffer commands) {
    VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

/// The places the two lists of the lamps have in the second step, and those they have in the set of the records.
constexpr uint32_t LAMP_BINDINGS[][2] = { { Modern::GRASS_LAMPS_BINDING, Bindless::LAMPS_BINDING }, { Modern::GRASS_LAMP_CELLS_BINDING, Bindless::LAMP_CELLS_BINDING } };

/// Moves what a module reads in the set of the records from one binding to another.
std::vector<uint32_t> MoveBindings(std::span<const uint32_t> spirv) {
    constexpr size_t HEADER_WORDS = 5;
    constexpr uint32_t DECORATE = 71;
    constexpr uint32_t BINDING = 33;
    constexpr uint32_t DESCRIPTOR_SET = 34;
    std::vector<uint32_t> words(spirv.begin(), spirv.end());
    std::vector<uint32_t> inSet;

    const auto walk = [&words](uint32_t decoration, const auto& each) {
        for (size_t at = HEADER_WORDS; at < words.size();) {
            const uint32_t length = std::max(words[at] >> 16, 1u);

            if ((words[at] & 0xFFFF) == DECORATE && length == 4 && at + length <= words.size() && words[at + 2] == decoration) {
                each(words[at + 1], words[at + 3]);
            }

            at += length;
        }
    };

    walk(DESCRIPTOR_SET, [&inSet](uint32_t variable, uint32_t set) {
        if (set == GXVK_RECORDS_SET) {
            inSet.push_back(variable);
        }
    });
    walk(BINDING, [&inSet](uint32_t variable, uint32_t& binding) {
        const auto move = std::ranges::find(LAMP_BINDINGS, binding, [](const uint32_t (&pair)[2]) { return pair[0]; });

        if (move != std::end(LAMP_BINDINGS) && std::ranges::find(inSet, variable) != inSet.end()) {
            binding = (*move)[1];
        }
    });
    return words;
}

/// The sides of a view, for places in the space of the matrix.
void FillSides(const Modern::Matrix& toView, const Modern::Matrix& toClip, GrassSightGpu& sight) {
    // out[i] = row of the place * column i.
    float clip[4][4];

    for (uint32_t row = 0; row < 4; row++) {
        for (uint32_t column = 0; column < 4; column++) {
            clip[row][column] = 0.0f;

            for (uint32_t i = 0; i < 4; i++) {
                clip[row][column] += toView.m[row * 4 + i] * toClip.m[i * 4 + column];
            }
        }
    }

    constexpr float SIGNS[5][2] = { { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f }, { 0.0f, 0.0f } };

    for (uint32_t side = 0; side < 5; side++) {
        for (uint32_t row = 0; row < 4; row++) {
            sight.sides[side][row] = clip[row][3] + SIGNS[side][0] * clip[row][0] + SIGNS[side][1] * clip[row][1];
        }

        const float length = std::hypot(sight.sides[side][0], sight.sides[side][1], sight.sides[side][2]);

        for (float& number : sight.sides[side]) {
            number = length > 0.0f ? number / length : 0.0f;
        }
    }
}

template<typename Record>
void Append(std::vector<std::byte>& to, std::span<const Record> records) {
    const std::span<const std::byte> bytes = std::as_bytes(records);
    to.insert(to.end(), bytes.begin(), bytes.end());
    to.resize((to.size() + WORK_BYTES - 1) / WORK_BYTES * WORK_BYTES);
}

} // namespace

Grass::Grass()
    : m_plants(Modern::GRASS_INSTANCE_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Grass plants"),
      m_ground(Modern::GRASS_CHUNK_VERTICES * sizeof(GroundVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, "Grass ground"),
      m_vertices(Modern::GRASS_VERTEX_BYTES, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, "Grass vertices"),
      m_indices(sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, "Grass indices"),
      m_work(WORK_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Grass choice"),
      m_drawn(Modern::GRASS_INSTANCE_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, "Grass in sight"),
      m_draws(sizeof(GrassDrawGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, "Grass draws"),
      m_pixelRecords(Modern::RECORD_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Grass pixel records"),
      m_vertexRecords(Modern::RECORD_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "Grass vertex records") {}

void Grass::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_pipelines = &pipelines;
    this->m_programs = std::move(programs);
    this->m_maker.Create(pipelines);
    this->m_plantRuns.Create(1, MOST_PLANTS - 1);
    this->m_groundRuns.Create(1, MOST_CHUNKS - 1);
}

void Grass::Destroy() {
    if (!this->m_context) {
        return;
    }

    this->m_maker.Destroy();
    vkDestroyDescriptorPool(this->m_context->m_device, this->m_pool, nullptr);

    for (CardArray* const array : { &this->m_plants, &this->m_ground, &this->m_vertices, &this->m_indices, &this->m_work, &this->m_drawn, &this->m_draws, &this->m_pixelRecords, &this->m_vertexRecords }) {
        array->Destroy(*this->m_context);
    }

    for (Image& image : this->m_pictures) {
        this->m_context->DestroyImage(image);
    }

    this->m_context->DestroyImage(this->m_pictureDepth);
    this->m_pictureSlots = {};
    this->m_lampsKept = {};
    this->m_pool = VK_NULL_HANDLE;
    this->m_sets.clear();
    this->m_made.clear();
    this->m_lampWords.clear();
    this->m_cullers = {};
    this->m_models.clear();
    this->m_chunks.clear();
    this->m_freeChunks.clear();
    this->m_chunkCount = this->m_vertexCount = this->m_indexCount = 0;
    this->m_plantRuns = {};
    this->m_groundRuns = {};
    this->m_input.clear();
    this->m_isChosen = this->m_isReady = this->m_isUsed = this->m_isRefused = this->m_isFull = false;
    this->m_unusedSince.reset();
    this->m_submission = 0;
    this->m_programs.reset();
    this->m_memory++;
    this->m_context = nullptr;
}

bool Grass::HasMemory() const {
    return !this->m_models.empty() || this->m_plants.Capacity() || this->m_pixelRecords.Capacity() || this->m_pictures[0].handle;
}

void Grass::ReleasePictures() {
    for (uint32_t i = 0; i < Modern::GRASS_PICTURES; i++) {
        if (this->m_pictures[i].handle) {
            this->m_bindless->RemoveImage(this->m_pictureSlots[i]);
            this->m_frames->Retire(this->m_pictures[i]);
        }

        this->m_pictureSlots[i] = 0;
        this->m_pictures[i] = {};
    }

    if (this->m_pictureDepth.handle) {
        this->m_frames->Retire(this->m_pictureDepth);
        this->m_pictureDepth = {};
    }

    this->m_lampsKept = {};
}

void Grass::ForgetSets() {
    for (Set& set : this->m_sets) {
        set.made = {};
    }
}

void Grass::ReleaseMemory() {
    for (CardArray* const array : { &this->m_plants, &this->m_ground, &this->m_vertices, &this->m_indices, &this->m_work, &this->m_drawn, &this->m_draws, &this->m_pixelRecords, &this->m_vertexRecords }) {
        if (array->Capacity()) {
            array->Retire(*this->m_frames);
        }
    }

    this->ReleasePictures();

    this->ForgetSets();
    this->m_models = {};
    this->m_chunks = {};
    this->m_freeChunks = {};
    this->m_slicesOf = {};
    this->m_chunkRecords = {};
    this->m_sliceRecords = {};
    this->m_blockRecords = {};
    this->m_modelRecords = {};
    this->m_nextInput = {};
    this->m_input = {};
    this->m_chunkCount = this->m_vertexCount = this->m_indexCount = 0;
    // The numbers start again: nothing of the old memory is written any more.
    this->m_plantRuns = {};
    this->m_groundRuns = {};
    this->m_plantRuns.Create(1, MOST_PLANTS - 1);
    this->m_groundRuns.Create(1, MOST_CHUNKS - 1);
    this->m_isChosen = this->m_isReady = false;
    this->m_unusedSince.reset();
    this->m_memory++;
}

void Grass::Clear() {
    if (this->m_context && this->HasMemory()) {
        this->ReleaseMemory();
    }
}

void Grass::Update(std::chrono::steady_clock::time_point now) {
    const auto isOver = [now](bool& isUsed, std::optional<std::chrono::steady_clock::time_point>& since) {
        constexpr std::chrono::seconds KEEP_UNUSED(10);

        if (isUsed) {
            isUsed = false;
            since.reset();
        } else if (!since) {
            since = now;
        }

        return since && now - *since >= KEEP_UNUSED;
    };

    if (!this->m_context) {
        return;
    }

    if (isOver(this->m_usesLamps, this->m_noLampSince) && this->m_pictures[0].handle) {
        this->ReleasePictures();
    }

    if (isOver(this->m_isUsed, this->m_unusedSince) && this->HasMemory()) {
        this->ReleaseMemory();
    }
}

void Grass::WaitOnce() {
    if (this->m_submission != this->m_frames->Current()) {
        this->m_submission = this->m_frames->Current();
        this->m_waited = false;
        this->m_isReady = false;
    }

    if (!this->m_waited) {
        this->m_waited = true;
        WaitForDraws(this->m_frames->Uploads());
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The programs
// ---------------------------------------------------------------------------------------------------------------

std::optional<std::span<const uint32_t>> Grass::FindLampWords(const Modern::ProgramName& name) {
    if (this->m_lampWords.empty()) {
        const auto words = this->m_programs->Find(name);

        if (!words || words->empty()) {
            return words;
        }

        this->m_lampWords = MoveBindings(*words);
    }

    return std::span<const uint32_t>(this->m_lampWords);
}

VkPipeline Grass::FindPipeline(Work work, const Modern::ProgramPair& names, const TargetFormats& targets, bool& isRefused) {
    auto made = std::ranges::find_if(this->m_made, [&](const Made& one) { return one.names == names && one.targets == targets; });

    if (made == this->m_made.end()) {
        this->m_made.push_back({ names, targets });
        made = this->m_made.end() - 1;
    }

    if (made->found.state == FoundPrograms::State::Later && work != Work::Lamps) {
        made->found = FindPlayerPrograms(*this->m_programs, this->m_maker, names);
    } else if (made->found.state == FoundPrograms::State::Later) {
        // Both are asked for before one of them is looked at.
        const auto vertexWords = this->m_programs->Find(names.vertex);
        const auto pixelWords = this->FindLampWords(names.pixel);
        const auto find = [this](const std::optional<std::span<const uint32_t>>& words) -> std::optional<const Program*> {
            return !words ? std::nullopt : words->empty() ? std::optional<const Program*>(nullptr) : this->m_maker.GetProgram(*words);
        };
        const std::optional<const Program*> vertex = find(vertexWords);
        const std::optional<const Program*> pixel = find(pixelWords);

        if ((vertex && !*vertex) || (pixel && !*pixel)) {
            made->found = {};
        } else if (vertex && pixel) {
            made->found = { FoundPrograms::State::Ready, *vertex, *pixel };
        }
    }

    made->isRefused |= made->found.state == FoundPrograms::State::Never;
    isRefused = made->isRefused;

    if (made->found.state != FoundPrograms::State::Ready || made->isRefused) {
        return VK_NULL_HANDLE;
    }

    PipelineDesc desc;
    desc.vertex = made->found.vertex;
    desc.pixel = made->found.pixel;
    desc.records = true;
    desc.SetTargets(targets);
    const auto add = [&desc](uint32_t location, uint32_t binding, size_t offset, VkFormat format) {
        desc.attributes[desc.attributeCount++] = { static_cast<uint8_t>(location), static_cast<uint8_t>(binding), static_cast<uint16_t>(offset), format };
    };

    if (work == Work::LampGround) {
        add(Modern::GRASS_LAMP_GROUND_PLACE_LOCATION, 0, offsetof(GroundVertex, place), VK_FORMAT_R32G32B32_SFLOAT);
        add(Modern::GRASS_LAMP_GROUND_NORMAL_LOCATION, 0, offsetof(GroundVertex, normal), VK_FORMAT_R8G8B8A8_SNORM);
    } else if (work == Work::Lamps) {
        add(Modern::GRASS_LAMP_RECTANGLE_PLACE_LOCATION, 0, 0, VK_FORMAT_R32G32B32_SFLOAT);
        add(Modern::GRASS_LAMP_RECTANGLE_SQUARE_LOCATION, 0, 3 * sizeof(float), VK_FORMAT_R32G32_SFLOAT);
        add(Modern::GRASS_LAMP_RECTANGLE_TEXEL_LOCATION, 0, 5 * sizeof(float), VK_FORMAT_R32G32_SFLOAT);
    } else {
        using Modern::GrassInstance;
        using Modern::GrassVertex;
        constexpr uint32_t COPY = Bindless::INSTANCE_BINDING;
        add(0, 0, offsetof(GrassVertex, place), VK_FORMAT_R32G32B32_SFLOAT);
        add(1, 0, offsetof(GrassVertex, texture), VK_FORMAT_R32G32_SFLOAT);
        add(2, 0, offsetof(GrassVertex, sways), VK_FORMAT_R32G32_SFLOAT);
        add(3, 0, offsetof(GrassVertex, second), VK_FORMAT_R32G32_SFLOAT);
        add(Modern::GRASS_PLACE_LOCATION, COPY, offsetof(GrassInstance, place), VK_FORMAT_R32G32B32_SFLOAT);
        add(Modern::GRASS_NORMAL_LOCATION, COPY, offsetof(GrassInstance, normal), VK_FORMAT_R8G8B8A8_UNORM);
        add(Modern::GRASS_COLOUR_LOCATION, COPY, offsetof(GrassInstance, colour), VK_FORMAT_R8G8B8A8_UNORM);
        add(Modern::GRASS_COLOUR_AGAIN_LOCATION, COPY, offsetof(GrassInstance, colour), VK_FORMAT_R8G8B8A8_UNORM);
        add(Modern::GRASS_TURN_LOCATION, COPY, offsetof(GrassInstance, axis), VK_FORMAT_R8G8B8A8_UNORM);
        add(Modern::GRASS_SIZE_LOCATION, COPY, offsetof(GrassInstance, size), VK_FORMAT_R8G8B8A8_UNORM);
    }

    const VkPipeline pipeline = this->m_maker.Get(desc, &made->isRefused);
    isRefused = made->isRefused;
    return pipeline;
}

bool Grass::FindCullers(std::array<VkPipeline, 4>& cullers) {
    struct Source {
        const uint32_t* words;
        size_t bytes;
        const char* entry;
    };

    constexpr Source SOURCES[] = {
        { Shaders::GrassTest, sizeof(Shaders::GrassTest), "GrassTest" },
        { Shaders::GrassCount, sizeof(Shaders::GrassCount), "GrassCount" },
        { Shaders::GrassBegin, sizeof(Shaders::GrassBegin), "GrassBegin" },
        { Shaders::GrassPlace, sizeof(Shaders::GrassPlace), "GrassPlace" },
    };
    bool isReady = true;

    for (uint32_t i = 0; i < cullers.size(); i++) {
        if (!this->m_cullers[i]) {
            this->m_cullers[i] = this->m_pipelines->GetProgram(SOURCES[i].words, SOURCES[i].bytes, SOURCES[i].entry, nullptr, 0);
        }

        cullers[i] = this->m_cullers[i] ? this->m_maker.GetCompute(this->m_cullers[i]) : VK_NULL_HANDLE;
        isReady &= cullers[i] != VK_NULL_HANDLE;
    }

    return isReady;
}

/// What the two steps of the lamps are drawn into.
static TargetFormats LampTargets(bool isGround) {
    TargetFormats targets;
    targets.color = isGround ? VK_FORMAT_R32_SFLOAT : VK_FORMAT_R16G16B16A16_SFLOAT;
    targets.more[0] = isGround ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_UNDEFINED;
    targets.depth = isGround ? DEPTH_FORMAT : VK_FORMAT_UNDEFINED;
    return targets;
}

bool Grass::HasPrograms(const Modern::GrassSettings& settings, const TargetFormats& targets) {
    this->m_isRefused = false;

    if (!this->m_context || !this->m_programs || !Modern::HasGrass(settings)) {
        return false;
    }

    bool isRefused = false;
    const VkPipeline plants = this->FindPipeline(Work::Plants, Modern::ChooseGrassPrograms(settings, { false, false }, this->m_ways), targets, isRefused);

    // Without the programs of the plants nothing else is of use.
    if (isRefused) {
        this->m_isRefused = true;
        return false;
    }

    std::array<VkPipeline, 4> cullers;
    bool isReady = this->FindCullers(cullers) && plants;

    if (settings.lamps) {
        // The plan of a first frame makes both steps.
        Modern::GrassLampInputs inputs;
        inputs.lampLists = true;
        const Modern::GrassLampPlan plan = Modern::PlanGrassLamps(settings, {}, {}, inputs, {});

        for (uint32_t i = 0; i < plan.drawCount; i++) {
            const bool isGround = plan.draws[i].step == Modern::GrassLampStep::Ground;
            const VkPipeline pipeline = this->FindPipeline(isGround ? Work::LampGround : Work::Lamps, plan.draws[i].programs, LampTargets(isGround), isRefused);
            isReady &= pipeline || isRefused;
        }
    }

    return isReady;
}

// ---------------------------------------------------------------------------------------------------------------
// What is kept
// ---------------------------------------------------------------------------------------------------------------

uint32_t Grass::AddModel(const GrassModel& model) {
    const uint32_t vertices = static_cast<uint32_t>(model.vertices.size());
    const uint32_t indices = static_cast<uint32_t>(model.indices.size() / 3 * 3);
    constexpr uint32_t MOST_NUMBERS = 1u << 22;

    this->m_isFull = false;

    if (!this->m_context || !vertices || !indices || std::ranges::any_of(model.indices, [vertices](uint16_t index) { return index >= vertices; })) {
        return NONE;
    }

    if (this->m_models.size() == MOST_MODELS) {
        return this->Fill();
    }

    this->WaitOnce();
    // The indices of the ground from above are the first ones.
    const uint32_t firstIndex = std::max(this->m_indexCount, GROUND_INDICES);

    if (!this->m_vertices.Reserve(*this->m_context, *this->m_frames, this->m_vertexCount + vertices, MOST_NUMBERS)
        || !this->m_indices.Reserve(*this->m_context, *this->m_frames, firstIndex + indices + 1, MOST_NUMBERS)) {
        return this->Fill();
    }

    if (!this->m_indexCount) {
        const std::span<uint8_t> to = this->m_indices.Write(*this->m_frames, 0, GROUND_INDICES * sizeof(uint16_t));

        if (to.empty()) {
            return this->Fill();
        }

        std::array<uint16_t, GROUND_INDICES> ground;
        uint32_t at = 0;

        for (uint32_t row = 0; row < Modern::GRASS_CELLS; row++) {
            for (uint32_t column = 0; column < Modern::GRASS_CELLS; column++) {
                const uint32_t corner = row * 17 + column;
                const uint32_t around[5] = { corner, corner + 1, corner + 18, corner + 17, corner };

                for (uint32_t side = 0; side < 4; side++) {
                    ground[at++] = static_cast<uint16_t>(corner + 9);
                    ground[at++] = static_cast<uint16_t>(around[side]);
                    ground[at++] = static_cast<uint16_t>(around[side + 1]);
                }
            }
        }

        memcpy(to.data(), ground.data(), sizeof(ground));
        this->m_indexCount = GROUND_INDICES;
    }

    const std::span<uint8_t> toVertices = this->m_vertices.Write(*this->m_frames, this->m_vertexCount, vertices * sizeof(Modern::GrassVertex));
    const std::span<uint8_t> toIndices = this->m_indices.Write(*this->m_frames, firstIndex, indices * sizeof(uint16_t));

    if (toVertices.empty() || toIndices.empty()) {
        return this->Fill();
    }

    memcpy(toVertices.data(), model.vertices.data(), toVertices.size());
    memcpy(toIndices.data(), model.indices.data(), toIndices.size());

    Model& made = this->m_models.emplace_back();
    made.firstVertex = this->m_vertexCount;
    made.firstIndex = firstIndex;
    made.indexCount = indices;
    made.isOneSided = model.isOneSided;

    for (const Modern::GrassVertex& vertex : model.vertices) {
        made.reach = std::max(made.reach, std::hypot(vertex.place[0], vertex.place[1], vertex.place[2]));
    }

    this->m_vertexCount += vertices;
    // A copy starts at a multiple of 4 bytes.
    this->m_indexCount = (firstIndex + indices + 1) & ~1u;
    return static_cast<uint32_t>(this->m_models.size() - 1);
}

uint32_t Grass::AddChunk(const GrassChunkPlants& given) {
    const uint32_t plants = static_cast<uint32_t>(given.plants.size());

    this->m_isFull = false;

    if (!this->m_context || !plants) {
        return NONE;
    }

    this->WaitOnce();
    Chunk chunk;
    chunk.corner = given.corner;
    chunk.density = given.density;
    chunk.plantCount = plants;

    for (const Modern::GrassRun& run : given.runs) {
        if (run.model < this->m_models.size() && run.first <= plants && run.count <= plants - run.first) {
            chunk.runs.push_back(run);
        }
    }

    chunk.firstPlant = this->m_plantRuns.Take(plants, *this->m_frames);

    if (!chunk.firstPlant) {
        return this->Fill();
    }

    const std::span<uint8_t> to = this->m_plants.Reserve(*this->m_context, *this->m_frames, chunk.firstPlant + plants, MOST_PLANTS)
        ? this->m_plants.Write(*this->m_frames, chunk.firstPlant, plants * sizeof(Modern::GrassInstance)) : std::span<uint8_t>();

    if (to.empty()) {
        this->m_plantRuns.Return(chunk.firstPlant, plants);
        return this->Fill();
    }

    memcpy(to.data(), given.plants.data(), to.size());

    if (given.heights.size() >= Modern::GRASS_CHUNK_VERTICES && given.normals.size() >= 3 * Modern::GRASS_CHUNK_VERTICES) {
        chunk.ground = this->m_groundRuns.Take(1, *this->m_frames);
        const std::span<uint8_t> ground = chunk.ground && this->m_ground.Reserve(*this->m_context, *this->m_frames, chunk.ground + 1, MOST_CHUNKS)
            ? this->m_ground.Write(*this->m_frames, chunk.ground, Modern::GRASS_CHUNK_VERTICES * sizeof(GroundVertex)) : std::span<uint8_t>();

        if (ground.empty() && chunk.ground) {
            this->m_groundRuns.Return(chunk.ground, 1);
            chunk.ground = 0;
        }

        std::array<GroundVertex, Modern::GRASS_CHUNK_VERTICES> vertices = {};

        for (uint32_t i = 0; i < vertices.size() && chunk.ground; i++) {
            const uint32_t place = i % 17;
            const float half = place < 9 ? 0.0f : 0.5f;
            const float down = static_cast<float>(i / 17) + half;
            const float across = static_cast<float>(place < 9 ? place : place - 9) + half;
            vertices[i] = { { given.corner.x - down * Modern::GRASS_CELL_SIDE, given.corner.y - across * Modern::GRASS_CELL_SIDE, given.corner.z + given.heights[i] },
                { given.normals[i * 3], given.normals[i * 3 + 1], given.normals[i * 3 + 2], 0 } };
        }

        if (chunk.ground) {
            memcpy(ground.data(), vertices.data(), sizeof(vertices));
            this->m_groundStamp++;
        }
    }

    uint32_t number = static_cast<uint32_t>(this->m_chunks.size());

    if (!this->m_freeChunks.empty()) {
        number = this->m_freeChunks.back();
        this->m_freeChunks.pop_back();
        this->m_chunks[number] = std::move(chunk);
    } else {
        this->m_chunks.push_back(std::move(chunk));
    }

    this->m_chunkCount++;
    return number;
}

void Grass::RemoveChunk(uint32_t number) {
    if (!this->m_context || number >= this->m_chunks.size() || !this->m_chunks[number].firstPlant) {
        return;
    }

    Chunk& chunk = this->m_chunks[number];
    this->m_plantRuns.Free(chunk.firstPlant, chunk.plantCount, *this->m_frames);

    if (chunk.ground) {
        this->m_groundRuns.Free(chunk.ground, 1, *this->m_frames);
        this->m_groundStamp++;
    }

    chunk = {};
    this->m_freeChunks.push_back(number);
    this->m_chunkCount--;
    // Its room may be given to other plants, which the same places in the lists would name.
    this->m_isChosen = false;
}

// ---------------------------------------------------------------------------------------------------------------
// A view
// ---------------------------------------------------------------------------------------------------------------

void Grass::MoveOrigin(const Modern::Vector3& eye) {
    const auto isFar = [](float a, float b) { return !(std::fabs(a - b) <= ORIGIN_STEP); };

    if (isFar(eye.x, this->m_origin.x) || isFar(eye.y, this->m_origin.y) || isFar(eye.z, this->m_origin.z)) {
        const auto nearest = [](float at) { return std::isfinite(at) ? std::round(at / ORIGIN_STEP) * ORIGIN_STEP : 0.0f; };
        this->m_origin = { nearest(eye.x), nearest(eye.y), nearest(eye.z) };
    }
}

bool Grass::Choose(const GrassPass& pass, const std::array<VkPipeline, 4>& cullers) {
    const Modern::SceneFrame& frame = pass.scene->frame;
    const auto from = [this](const Modern::Vector3& place) { return Modern::Vector3{ place.x - this->m_origin.x, place.y - this->m_origin.y, place.z - this->m_origin.z }; };
    this->m_slicesOf.resize(this->m_models.size());

    for (std::vector<Slice>& slices : this->m_slicesOf) {
        slices.clear();
    }

    std::vector<GrassChunkGpu>& chunks = this->m_chunkRecords;
    chunks.clear();

    for (const GrassChunkDrawn& drawn : pass.view.chunks) {
        if (drawn.chunk >= this->m_chunks.size() || !this->m_chunks[drawn.chunk].firstPlant) {
            continue;
        }

        const Chunk& chunk = this->m_chunks[drawn.chunk];
        const Modern::Vector3 corner = from(chunk.corner);
        const uint32_t number = static_cast<uint32_t>(chunks.size());
        chunks.push_back({ { corner.x, corner.y, corner.z }, 0 });

        for (const Modern::GrassRun& run : chunk.runs) {
            const bool hasPicture = run.model < pass.pictures.size() && pass.pictures[run.model];
            const uint32_t count = hasPicture ? Modern::GrassCount(run, { chunk.density }, drawn.density) : 0;

            for (uint32_t done = 0; done < count; done += GXVK_GRASS_SLICE) {
                this->m_slicesOf[run.model].push_back({ chunk.firstPlant + run.first + done, std::min(count - done, static_cast<uint32_t>(GXVK_GRASS_SLICE)), number });
            }
        }
    }

    // The draws of the models that agree on the culling follow each other.
    this->m_modelsDrawn.clear();
    this->m_parts.clear();

    for (const bool isOneSided : { false, true }) {
        const uint32_t first = static_cast<uint32_t>(this->m_modelsDrawn.size());

        for (uint32_t model = 0; model < this->m_models.size(); model++) {
            if (!this->m_slicesOf[model].empty() && this->m_models[model].isOneSided == isOneSided) {
                this->m_modelsDrawn.push_back(model);
            }
        }

        if (this->m_modelsDrawn.size() > first) {
            this->m_parts.push_back({ first, static_cast<uint32_t>(this->m_modelsDrawn.size()) - first, isOneSided });
        }
    }

    std::vector<GrassSliceGpu>& slices = this->m_sliceRecords;
    std::vector<GrassBlockGpu>& blocks = this->m_blockRecords;
    std::vector<GrassModelGpu>& models = this->m_modelRecords;
    slices.clear();
    blocks.clear();
    models.clear();
    uint32_t plants = 0;

    for (uint32_t number = 0; number < this->m_modelsDrawn.size(); number++) {
        const Model& model = this->m_models[this->m_modelsDrawn[number]];
        const std::vector<Slice>& ofModel = this->m_slicesOf[this->m_modelsDrawn[number]];
        GrassModelGpu& record = models.emplace_back(GrassModelGpu{});
        record.reach = model.reach * (pass.view.values.plantScale > 0.0f ? pass.view.values.plantScale : 1.0f);
        record.firstBlock = static_cast<uint32_t>(blocks.size());
        record.first = plants;
        record.indexCount = model.indexCount;
        record.firstIndex = model.firstIndex;
        record.firstVertex = static_cast<int32_t>(model.firstVertex);

        for (size_t i = 0; i < ofModel.size(); i++) {
            if (i % GXVK_GRASS_BLOCK == 0) {
                GrassBlockGpu& block = blocks.emplace_back(GrassBlockGpu{});
                block.firstSlice = static_cast<uint32_t>(slices.size());
                block.model = number;
            }

            blocks.back().sliceCount++;
            slices.push_back({ ofModel[i].first, ofModel[i].count, ofModel[i].chunk, static_cast<uint32_t>(blocks.size() - 1) });
            plants += ofModel[i].count;
        }

        record.blockCount = static_cast<uint32_t>(blocks.size()) - record.firstBlock;
    }

    this->m_plantsGiven = plants;

    if (slices.empty()) {
        this->m_isChosen = false;
        return true;
    }

    const Modern::Vector3 eye = from(frame.frame.origin);
    GrassSightGpu sight = {};
    Modern::Matrix toView = frame.frame.groundToView;

    for (uint32_t i = 0; i < 4; i++) {
        toView.m[12 + i] -= eye.x * toView.m[i] + eye.y * toView.m[4 + i] + eye.z * toView.m[8 + i];
    }

    FillSides(toView, frame.frame.viewToClip, sight);
    sight.eye[0] = eye.x;
    sight.eye[1] = eye.y;
    sight.eye[2] = eye.z;
    sight.farthest = Modern::GrassFadeEnd(pass.view.settings);

    std::vector<std::byte>& input = this->m_nextInput;
    input.clear();
    std::array<VkDeviceSize, 5> places;
    Append<GrassSliceGpu>(input, slices);
    places[0] = input.size();
    Append<GrassBlockGpu>(input, blocks);
    places[1] = input.size();
    Append<GrassChunkGpu>(input, chunks);
    places[2] = input.size();
    Append<GrassModelGpu>(input, models);
    places[3] = input.size();
    Append<GrassSightGpu>(input, std::span(&sight, 1));
    places[4] = input.size();

    if (this->m_isChosen && input == this->m_input) {
        return true;
    }

    this->m_isChosen = false;
    const uint32_t workItems = static_cast<uint32_t>((places[4] + slices.size() * sizeof(GrassMaskGpu) + WORK_BYTES - 1) / WORK_BYTES);
    constexpr uint32_t MOST_WORK = MOST_PLANTS;

    if (!this->m_work.Reserve(*this->m_context, *this->m_frames, workItems, MOST_WORK) || !this->m_drawn.Reserve(*this->m_context, *this->m_frames, plants, MOST_PLANTS)
        || !this->m_draws.Reserve(*this->m_context, *this->m_frames, static_cast<uint32_t>(models.size()), MOST_MODELS)) {
        return false;
    }

    const std::span<uint8_t> to = this->m_work.Write(*this->m_frames, 0, static_cast<uint32_t>(input.size()));

    if (to.empty()) {
        return false;
    }

    memcpy(to.data(), input.data(), input.size());
    std::swap(this->m_input, input);

    const VkDeviceAddress work = this->m_work.Memory().address;
    GrassCullPush push = {};
    push.plants.address = this->m_plants.Memory().address;
    push.slices.address = work;
    push.blocks.address = work + places[0];
    push.chunks.address = work + places[1];
    push.models.address = work + places[2];
    push.sight.address = work + places[3];
    push.masks.address = work + places[4];
    push.drawn.address = this->m_drawn.Memory().address;
    push.draws.address = this->m_draws.Memory().address;

    const VkCommandBuffer uploads = this->m_frames->Uploads();
    const uint32_t sliceCount = static_cast<uint32_t>(slices.size());
    const uint32_t blockCount = static_cast<uint32_t>(blocks.size());
    const uint32_t modelCount = static_cast<uint32_t>(models.size());
    // How many items a group of each program takes.
    const uint32_t ends[4][2] = { { sliceCount, 1 }, { blockCount, 64 }, { modelCount, 64 }, { sliceCount, 1 } };
    const uint32_t mostGroups = this->m_context->m_properties.limits.maxComputeWorkGroupCount[0];

    for (uint32_t i = 0; i < cullers.size(); i++) {
        WaitForWrites(uploads);
        vkCmdBindPipeline(uploads, VK_PIPELINE_BIND_POINT_COMPUTE, cullers[i]);
        push.end = ends[i][0];

        for (push.first = 0; push.first < push.end;) {
            const uint32_t groups = std::min((push.end - push.first + ends[i][1] - 1) / ends[i][1], mostGroups);
            vkCmdPushConstants(uploads, this->m_bindless->Layout(), Bindless::PUSH_STAGES, 0, sizeof(push), &push);
            vkCmdDispatch(uploads, groups, 1, 1);
            push.first += groups * ends[i][1];
        }
    }

    this->m_isChosen = true;
    this->m_counts.cullings++;
    return true;
}

bool Grass::MakeCommon() {
    if (this->m_pool) {
        return true;
    }

    constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(SETS);
    VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pool.maxSets = SETS;
    pool.poolSizeCount = static_cast<uint32_t>(SIZES.size());
    pool.pPoolSizes = SIZES.data();
    return Check(vkCreateDescriptorPool(this->m_context->m_device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool");
}

VkDescriptorSet Grass::FindSet(const SceneOfPicture& scene) {
    const Set::Made made = { this->m_pixelRecords.Memory().handle, this->m_vertexRecords.Memory().handle, scene.lamps, scene.lampCells, scene.memory };
    Set* free = nullptr;

    for (Set& set : this->m_sets) {
        if (set.made == made) {
            set.usedIn = this->m_submission;
            return set.set;
        }

        if (set.usedIn != this->m_submission && this->m_frames->Done(set.usedIn) && (!free || set.usedIn < free->usedIn)) {
            free = &set;
        }
    }

    if (!free) {
        const VkDescriptorSetLayout setLayout = this->m_bindless->RecordsSetLayout();
        VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        info.descriptorPool = this->m_pool;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &setLayout;
        VkDescriptorSet set = VK_NULL_HANDLE;

        if (this->m_sets.size() == SETS || !Check(vkAllocateDescriptorSets(this->m_context->m_device, &info, &set), "vkAllocateDescriptorSets")) {
            return VK_NULL_HANDLE;
        }

        free = &this->m_sets.emplace_back();
        free->set = set;
    }

    constexpr uint32_t BINDINGS[] = { GXVK_PIXEL_RECORDS_BINDING, GXVK_VERTEX_RECORDS_BINDING, Bindless::LAMPS_BINDING, Bindless::LAMP_CELLS_BINDING };
    const VkDescriptorBufferInfo buffers[] = { { made.pixelRecords, 0, VK_WHOLE_SIZE }, { made.vertexRecords, 0, VK_WHOLE_SIZE }, { made.lamps, 0, VK_WHOLE_SIZE } };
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

bool Grass::MakePictures(const Modern::GrassSettings& settings) {
    std::array<Modern::GrassPictureDescription, Modern::GRASS_PICTURES> wanted;

    if (Modern::DescribeGrassPictures(settings, wanted) != wanted.size()) {
        return false;
    }

    if (this->m_pictures[0].handle && this->m_pictures[0].width == wanted[0].size) {
        return true;
    }

    if (this->m_picturesRefused) {
        this->m_picturesRefused--;
        return false;
    }

    constexpr uint32_t REFUSED_VIEWS = 600;
    this->ReleasePictures();
    this->m_picturesRefused = REFUSED_VIEWS;

    for (uint32_t i = 0; i < Modern::GRASS_PICTURES; i++) {
        ImageDesc desc;
        desc.format = FormatOf(wanted[i].format);
        desc.width = desc.height = wanted[i].size;
        desc.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        desc.name = "Grass lamps";
        this->m_pictures[i] = this->m_context->CreateImage(desc);

        if (!this->m_pictures[i].handle) {
            this->ReleasePictures();
            return false;
        }

        this->m_pictureSlots[i] = this->m_bindless->AddImage(this->m_pictures[i].view);
    }

    ImageDesc desc;
    desc.format = DEPTH_FORMAT;
    desc.width = desc.height = wanted[0].size;
    desc.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    desc.name = "Grass lamps depth";
    this->m_pictureDepth = this->m_context->CreateImage(desc);

    if (!this->m_pictureDepth.handle) {
        this->ReleasePictures();
        return false;
    }

    this->m_picturesRefused = 0;

    return true;
}

bool Grass::Upload(size_t bytes, std::span<std::byte>& to, VkDeviceAddress& address) {
    const GxVk::Slice slice = this->m_frames->Upload(bytes, BLOCK_ALIGNMENT);
    address = slice.address;
    to = slice.data ? std::as_writable_bytes(std::span(slice.data, bytes)) : std::span<std::byte>();
    return slice.data != nullptr;
}

bool Grass::FillRecords(const GrassPass& pass, const Modern::GrassLampPlan& plan, const Modern::GrassSlots& slots) {
    const SceneOfPicture& scene = *pass.scene;
    const uint32_t models = static_cast<uint32_t>(this->m_modelsDrawn.size());
    const uint32_t count = FIRST_PLANT_RECORD + models;

    const uint32_t before[] = { this->m_pixelRecords.Capacity(), this->m_vertexRecords.Capacity() };
    const bool hasRoom = this->m_pixelRecords.Reserve(*this->m_context, *this->m_frames, count, FIRST_PLANT_RECORD + MOST_MODELS)
        && this->m_vertexRecords.Reserve(*this->m_context, *this->m_frames, count, FIRST_PLANT_RECORD + MOST_MODELS);

    if (before[0] != this->m_pixelRecords.Capacity() || before[1] != this->m_vertexRecords.Capacity()) {
        this->ForgetSets();
    }

    if (!hasRoom) {
        return false;
    }

    const std::span<std::byte> pixelRecords = std::as_writable_bytes(this->m_pixelRecords.Write(*this->m_frames, 0, count * Modern::RECORD_BYTES));
    const std::span<std::byte> vertexRecords = std::as_writable_bytes(this->m_vertexRecords.Write(*this->m_frames, 0, count * Modern::RECORD_BYTES));
    const auto record = [](std::span<std::byte> records, uint32_t number) { return records.subspan(static_cast<size_t>(number) * Modern::RECORD_BYTES, Modern::RECORD_BYTES); };

    if (pixelRecords.empty() || vertexRecords.empty()) {
        return false;
    }

    std::fill_n(pixelRecords.data(), static_cast<size_t>(FIRST_PLANT_RECORD) * Modern::RECORD_BYTES, std::byte());
    std::fill_n(vertexRecords.data(), static_cast<size_t>(FIRST_PLANT_RECORD) * Modern::RECORD_BYTES, std::byte());

    // The pixels work in the space of the view: they take the frame as it is, with the fogs, which are the caller's.
    Modern::SceneFrame frame = scene.frame;
    frame.frame.fogs = pass.view.frame.frame.fogs;
    frame.groupFogs = pass.view.frame.groupFogs;
    // The places are relative to the origin of the plants.
    Modern::SceneFrame placed = this->PlacedFrame(scene);
    const Modern::Vector3 corner;
    Modern::GrassMoment moment = pass.view.moment;
    const Modern::Vector3 eye = { scene.frame.frame.origin.x - this->m_origin.x, scene.frame.frame.origin.y - this->m_origin.y, scene.frame.frame.origin.z - this->m_origin.z };
    moment.pusher = { moment.pusher.x + eye.x, moment.pusher.y + eye.y, moment.pusher.z + eye.z };

    std::span<std::byte> places;
    std::span<std::byte> fade;
    std::span<std::byte> surface;
    std::span<std::byte> fogChoice;
    std::span<std::byte> sceneBlock;
    Modern::GrassVertexBlocks vertex;
    Modern::GrassPixelBlocks pixel;
    vertex.projection = scene.projection;
    vertex.unread = scene.unread;
    pixel.screen = scene.screen;
    pixel.extraLight = scene.extraLight;
    pixel.light = scene.light;
    pixel.sunShadows = scene.shadows;
    pixel.unread = scene.unread;

    if (!this->Upload(Modern::GRASS_PLACES_BYTES, places, vertex.places) || !this->Upload(Modern::GRASS_FADE_BYTES, fade, vertex.fade) || !this->Upload(Modern::GRASS_SURFACE_BYTES, surface, pixel.surface)
        || !this->Upload(Modern::GRASS_FOG_CHOICE_BYTES, fogChoice, pixel.fogChoice) || !this->Upload(Modern::MODEL_SCENE_BYTES, sceneBlock, pixel.scene)) {
        return false;
    }

    // The sun reaches a plant no more than the alpha of its colour says, which is 0 in a shadow the map file holds. The library has no such
    // choice yet: this is the row its program reads.
    constexpr float BAKED_SHADOW[] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static_assert(sizeof(BAKED_SHADOW) == Modern::GRASS_SURFACE_BYTES);
    std::ranges::copy(std::as_bytes(std::span(BAKED_SHADOW)), surface.begin());

    bool isFilled = Modern::FillGrassPlaces(placed, corner, plan, pass.view.values, moment, places) && Modern::FillGrassFade(pass.view.settings, fade)
        && Modern::FillGrassFogChoice(frame, { false, false }, fogChoice) && Modern::FillModelScene(frame, sceneBlock);

    for (uint32_t i = 0; i < models && isFilled; i++) {
        isFilled = Modern::FillGrassPixelRecord(frame, slots, plan, pixel, pass.pictures[this->m_modelsDrawn[i]], record(pixelRecords, FIRST_PLANT_RECORD + i))
            && Modern::FillGrassVertexRecord(vertex, record(vertexRecords, FIRST_PLANT_RECORD + i));
    }

    for (uint32_t i = 0; i < plan.drawCount && isFilled; i++) {
        const Modern::GrassLampDraw& draw = plan.draws[i];
        const bool isGround = draw.step == Modern::GrassLampStep::Ground;
        const uint32_t number = isGround ? LAMP_GROUND_RECORD : LAMPS_RECORD;
        std::span<std::byte> block;
        VkDeviceAddress address = 0;

        // The vertices of the ground hold places of the world.
        Modern::Matrix toGround;
        toGround.m[12] = -this->m_origin.x;
        toGround.m[13] = -this->m_origin.y;
        toGround.m[14] = -this->m_origin.z;
        isFilled = this->Upload(isGround ? Modern::GRASS_LAMP_GROUND_BYTES : Modern::GRASS_LAMP_VIEW_BYTES, block, address)
            && (isGround ? Modern::FillGrassLampGround(plan, toGround, block) : Modern::FillGrassLampView(placed, plan, block))
            && Modern::FillGrassLampVertexRecord(draw, address, scene.unread, record(vertexRecords, number))
            && Modern::FillGrassLampPixelRecord(placed, slots, draw, address, scene.cells, scene.unread, record(pixelRecords, number));
    }

    return isFilled;
}

Modern::SceneFrame Grass::PlacedFrame(const SceneOfPicture& scene) const {
    Modern::SceneFrame placed = scene.frame;
    Modern::Matrix& view = placed.frame.groundToView;
    const double x = static_cast<double>(scene.frame.frame.origin.x) - this->m_origin.x;
    const double y = static_cast<double>(scene.frame.frame.origin.y) - this->m_origin.y;
    const double z = static_cast<double>(scene.frame.frame.origin.z) - this->m_origin.z;

    for (uint32_t i = 0; i < 4; i++) {
        view.m[12 + i] = static_cast<float>(view.m[12 + i] - (x * view.m[i] + y * view.m[4 + i] + z * view.m[8 + i]));
    }

    placed.frame.origin = this->m_origin;
    // The rows of the cells of the lamps are counted from the bottom of the screen, by programs whose clip space has y up.
    placed.frame.viewToClip = TurnOver(placed.frame.viewToClip);
    return placed;
}

bool Grass::DrawLamps(const GrassPass& pass, const Modern::GrassLampPlan& plan, const std::array<VkPipeline, 2>& pipelines) {
    if (!plan.drawCount) {
        return true;
    }

    const VkCommandBuffer commands = this->m_frames->Uploads();
    const float size = static_cast<float>(plan.size);
    // Up is up in what these programs draw.
    const VkViewport viewport = { 0.0f, size, size, -size, 0.0f, 1.0f };
    const float blend[4] = {};
    const GxVk::Slice slice = this->m_frames->Upload(Modern::GRASS_LAMP_RECTANGLE_BYTES, BLOCK_ALIGNMENT);

    if (!slice.data || !Modern::FillGrassLampRectangle(plan, std::as_writable_bytes(std::span(slice.data, Modern::GRASS_LAMP_RECTANGLE_BYTES)))) {
        return false;
    }

    this->m_bindless->Bind(commands);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_bindless->RecordsLayout(), GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetCullMode(commands, VK_CULL_MODE_NONE);
    vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    vkCmdSetDepthCompareOp(commands, VK_COMPARE_OP_LESS_OR_EQUAL);
    vkCmdSetDepthBiasEnable(commands, VK_FALSE);
    vkCmdSetDepthBias(commands, 0.0f, 0.0f, 0.0f);
    vkCmdSetBlendConstants(commands, blend);

    for (uint32_t i = 0; i < plan.drawCount; i++) {
        const Modern::GrassLampDraw& draw = plan.draws[i];
        const bool isGround = draw.step == Modern::GrassLampStep::Ground;
        VkRenderingAttachmentInfo colors[2] = {};

        for (uint32_t target = 0; target < draw.targetCount; target++) {
            Image& image = this->m_pictures[static_cast<uint32_t>(draw.targets[target])];
            Transition(commands, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            colors[target].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            colors[target].imageView = image.targetViews[0];
            colors[target].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colors[target].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            colors[target].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        }

        VkRenderingAttachmentInfo depth = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };

        if (isGround) {
            Transition(commands, this->m_pictureDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
            depth.imageView = this->m_pictureDepth.targetViews[0];
            depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            depth.clearValue.depthStencil = { 1.0f, 0 };
        }

        VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendering.renderArea.extent = { plan.size, plan.size };
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = draw.targetCount;
        rendering.pColorAttachments = colors;
        rendering.pDepthAttachment = isGround ? &depth : nullptr;
        vkCmdBeginRendering(commands, &rendering);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[isGround ? 0 : 1]);
        vkCmdSetScissor(commands, 0, 1, &rendering.renderArea);
        vkCmdSetDepthTestEnable(commands, isGround);
        vkCmdSetDepthWriteEnable(commands, isGround);
        const uint32_t record = isGround ? LAMP_GROUND_RECORD : LAMPS_RECORD;
        vkCmdPushConstants(commands, this->m_bindless->RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(record), &record);

        if (isGround) {
            const VkDeviceSize offset = 0;
            const VkDeviceSize stride = sizeof(GroundVertex);
            vkCmdBindVertexBuffers2(commands, 0, 1, &this->m_ground.Memory().handle, &offset, nullptr, &stride);
            vkCmdBindIndexBuffer(commands, this->m_indices.Memory().handle, 0, VK_INDEX_TYPE_UINT16);

            for (const Chunk& chunk : this->m_chunks) {
                const Modern::Vector3 corner = { chunk.corner.x - this->m_origin.x, chunk.corner.y - this->m_origin.y, chunk.corner.z - this->m_origin.z };

                if (chunk.ground && Modern::GrassLampSquareTouches(plan, corner)) {
                    vkCmdDrawIndexed(commands, GROUND_INDICES, 1, 0, static_cast<int32_t>(chunk.ground * Modern::GRASS_CHUNK_VERTICES), 0);
                }
            }

            this->m_counts.lampGrounds++;
        } else {
            const VkDeviceSize stride = Modern::GRASS_LAMP_RECTANGLE_VERTEX_BYTES;
            vkCmdBindVertexBuffers2(commands, 0, 1, &slice.buffer, &slice.offset, nullptr, &stride);
            vkCmdDraw(commands, Modern::GRASS_LAMP_RECTANGLE_VERTICES, 1, 0, 0);
            this->m_counts.lampPictures++;
        }

        vkCmdEndRendering(commands);

        for (uint32_t target = 0; target < draw.targetCount; target++) {
            Transition(commands, this->m_pictures[static_cast<uint32_t>(draw.targets[target])], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
    }

    return true;
}

bool Grass::Prepare(const GrassPass& pass, const TargetFormats& targets) {
    this->m_counts.draws = this->m_counts.plants = 0;
    this->m_isFull = false;

    if (!this->m_context || !this->m_programs || !pass.scene || (this->m_submission == this->m_frames->Current() && this->m_isReady)) {
        return false;
    }

    this->m_isUsed = true;
    this->m_isReady = false;
    this->m_parts.clear();
    this->m_ways = pass.scene->ways;
    this->m_ways.shadowMaps &= pass.scene->quality.shadows;
    std::array<VkPipeline, 4> cullers;
    bool isRefused = false;
    this->m_writesDepth = targets.more[0] != VK_FORMAT_UNDEFINED;
    this->m_pipeline = this->FindPipeline(Work::Plants, Modern::ChooseGrassPrograms(pass.view.settings, { this->m_writesDepth, false }, this->m_ways), targets, isRefused);

    // Those with the depth are on their way, or refused: the plants are drawn without it.
    if (!this->m_pipeline && this->m_writesDepth) {
        TargetFormats colour = targets;
        colour.more = {};
        this->m_writesDepth = false;
        this->m_pipeline = this->FindPipeline(Work::Plants, Modern::ChooseGrassPrograms(pass.view.settings, { false, false }, this->m_ways), colour, isRefused);
    }

    if (!this->m_pipeline || !this->FindCullers(cullers)) {
        return false;
    }

    if (!this->MakeCommon()) {
        this->Fill();
        return false;
    }

    this->WaitOnce();
    this->MoveOrigin(pass.scene->frame.frame.origin);

    if (!this->Choose(pass, cullers)) {
        this->Fill();
        return false;
    }

    if (this->m_modelsDrawn.empty()) {
        this->m_isReady = true;
        return true;
    }

    Modern::GrassLampPlan plan;
    std::array<VkPipeline, 2> lampPipelines = {};
    const Modern::SceneFrame placed = this->PlacedFrame(*pass.scene);

    if (pass.view.hasLamps && pass.scene->quality.localLights && pass.view.settings.lamps) {
        Modern::GrassValues values = pass.view.values;
        Modern::GrassLampInputs inputs;
        inputs.eye = { pass.scene->frame.frame.origin.x - this->m_origin.x, pass.scene->frame.frame.origin.y - this->m_origin.y, pass.scene->frame.frame.origin.z - this->m_origin.z };
        this->m_usesLamps = true;
        inputs.lampLists = this->MakePictures(pass.view.settings);
        inputs.lampStamp = pass.view.lampStamp;
        inputs.groundStamp = this->m_groundStamp;
        values.lampSpan = 0.0f;
        values.lampCentreStep = inputs.lampLists ? LAMP_STEP_TEXELS * 2.0f * Modern::GrassFadeEnd(pass.view.settings) / static_cast<float>(this->m_pictures[0].width) : 0.0f;
        plan = Modern::PlanGrassLamps(pass.view.settings, placed, values, inputs, this->m_lampsKept);
        bool isLate = false;

        for (uint32_t i = 0; i < plan.drawCount; i++) {
            const bool isGround = plan.draws[i].step == Modern::GrassLampStep::Ground;
            VkPipeline& pipeline = lampPipelines[isGround ? 0 : 1];
            pipeline = this->FindPipeline(isGround ? Work::LampGround : Work::Lamps, plan.draws[i].programs, LampTargets(isGround), isRefused);
            isLate |= !pipeline;
        }

        // Refused for good, or on their way: the plants have the light of the sun and of the sky alone.
        if (isLate) {
            plan = {};
            this->m_lampsKept = {};
        }
    }

    const Modern::GrassSlots slots = { this->m_pictureSlots[2], this->m_pictureSlots[0], this->m_pictureSlots[1] };

    if (!this->FillRecords(pass, plan, slots)) {
        this->Fill();
        return false;
    }

    this->m_set = this->FindSet(*pass.scene);

    if (!this->m_set) {
        return false;
    }

    ShowWrites(this->m_frames->Uploads());

    if (!this->DrawLamps(pass, plan, lampPipelines)) {
        this->m_lampsKept = {};
        return false;
    }

    this->m_lampsKept = plan.kept;
    this->m_counts.draws = static_cast<uint32_t>(this->m_modelsDrawn.size());
    this->m_counts.plants = this->m_plantsGiven;
    this->m_isReady = true;
    return true;
}

void Grass::Draw(VkCommandBuffer commands, uint32_t number) {
    if (!this->CanDraw() || number >= this->m_parts.size()) {
        return;
    }

    const Part& part = this->m_parts[number];
    const VkPipelineLayout layout = this->m_bindless->RecordsLayout();
    const VkBuffer buffers[] = { this->m_vertices.Memory().handle, this->m_drawn.Memory().handle };
    const VkDeviceSize strides[] = { Modern::GRASS_VERTEX_BYTES, Modern::GRASS_INSTANCE_BYTES };
    const VkDeviceSize offset = 0;
    constexpr uint32_t COMMAND_BYTES = sizeof(VkDrawIndexedIndirectCommand);
    const uint32_t most = this->m_context->m_properties.limits.maxDrawIndirectCount;
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_pipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
    vkCmdBindVertexBuffers2(commands, 0, 1, &buffers[0], &offset, nullptr, &strides[0]);
    vkCmdBindVertexBuffers2(commands, Bindless::INSTANCE_BINDING, 1, &buffers[1], &offset, nullptr, &strides[1]);
    vkCmdBindIndexBuffer(commands, this->m_indices.Memory().handle, 0, VK_INDEX_TYPE_UINT16);

    for (uint32_t done = 0; done < part.count;) {
        const uint32_t count = std::min(part.count - done, most);
        // The number of a draw in its call is added to it.
        const uint32_t record = FIRST_PLANT_RECORD + part.first + done;
        vkCmdPushConstants(commands, layout, Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(record), &record);
        vkCmdDrawIndexedIndirect(commands, this->m_draws.Memory().handle, static_cast<VkDeviceSize>(part.first + done) * COMMAND_BYTES, count, COMMAND_BYTES);
        done += count;
    }
}

GrassCounts Grass::Counts() const {
    GrassCounts counts = this->m_counts;
    counts.writesDepth = this->m_writesDepth;
    counts.chunks = this->m_chunkCount;
    counts.models = static_cast<uint32_t>(this->m_models.size());

    for (const CardArray* const array : { &this->m_plants, &this->m_ground, &this->m_vertices, &this->m_indices, &this->m_work, &this->m_drawn, &this->m_draws, &this->m_pixelRecords, &this->m_vertexRecords }) {
        counts.bytes += array->Memory().size;
    }

    for (const Image& image : this->m_pictures) {
        counts.bytes += static_cast<uint64_t>(image.width) * image.height * (image.format == VK_FORMAT_R16G16B16A16_SFLOAT ? 8 : 4) * (image.handle != VK_NULL_HANDLE);
    }

    counts.bytes += static_cast<uint64_t>(this->m_pictureDepth.width) * this->m_pictureDepth.height * 4 * (this->m_pictureDepth.handle != VK_NULL_HANDLE);
    return counts;
}

} // namespace GxVk
