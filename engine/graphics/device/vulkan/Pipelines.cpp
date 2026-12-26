#include "engine/graphics/device/vulkan/Pipelines.h"
#include <algorithm>
#include <chrono>
#include <iterator>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/StateTables.h"
#include "engine/graphics/device/vulkan/WholeFile.h"

namespace GxVk {

uint64_t Pipelines::Hash(const void* data, size_t bytes) {
    return ankerl::unordered_dense::detail::hash_bytes(data, bytes);
}

static uint64_t Hash(const void* data, size_t bytes) {
    return Pipelines::Hash(data, bytes);
}

uint64_t Pipelines::HashProgram(uint64_t words, std::string_view entry, std::span<const uint32_t> constants) {
    const uint64_t parts[3] = { words, Hash(entry.data(), entry.size()), Hash(constants.data(), constants.size_bytes()) };
    return Hash(parts, sizeof(parts));
}

/**
 * What a pipeline is made for, without a byte that does not change it: hashed as raw memory, up to its last attribute.
 *
 * Blending and the vertex layout sit apart at the end, so that a device that sets them dynamically can leave them out.
 */
struct PipelineKey {
    uint32_t vertex = 0;
    uint32_t pixel = 0;
    uint32_t colorFormat = 0;
    uint32_t depthFormat = 0;
    uint8_t topologyClass = 0;
    uint8_t polygonMode = 0;
    uint8_t samples = 0;
    uint8_t blend = 0;
    uint8_t source = 0;
    uint8_t destination = 0;
    uint8_t writeMask = 0;
    uint8_t attributeCount = 0;
    uint32_t moreColors[MORE_COLOR_TARGETS] = {};
    VertexAttribute attributes[GXVK_INPUTS];

    size_t Bytes() const { return offsetof(PipelineKey, attributes) + this->attributeCount * sizeof(VertexAttribute); }
};

static_assert(sizeof(VertexAttribute) == 8);
static_assert(offsetof(PipelineKey, attributes) == 24 + sizeof(uint32_t) * MORE_COLOR_TARGETS);

/// Set in PipelineKey::samples when every sample is at the centre of its pixel. The greatest count is 64.
static constexpr uint8_t KEY_WHOLE_PIXELS = 0x80;

/// Set in PipelineKey::topologyClass for PipelineDesc::records.
static constexpr uint8_t KEY_RECORDS = 0x80;

/// The pipeline fixes only the class of the topology; the topology within it is dynamic.
static uint8_t TopologyClass(VkPrimitiveTopology topology) {
    switch (topology) {
        case VK_PRIMITIVE_TOPOLOGY_POINT_LIST:
            return 0;
        case VK_PRIMITIVE_TOPOLOGY_LINE_LIST:
        case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP:
            return 1;
        default:
            return 2;
    }
}

static bool WholePixels(const PipelineDesc& desc, const Features& features) {
    return desc.wholePixels && desc.samples != VK_SAMPLE_COUNT_1_BIT && (features.movableSamples & desc.samples);
}

bool PipelineDesc::operator==(const PipelineDesc& other) const {
    // Every field has its name here, or this does not compile: a new one has several places, see the comment of PipelineDesc.
    const auto& [vertex, pixel, records, attributeCount, attributes, topology, polygonMode, samples, wholePixels, colorFormat, moreColors, depthFormat, blend, source, destination, writeMask] = other;
    return this->vertex == vertex && this->pixel == pixel && this->records == records && this->attributeCount == attributeCount && this->topology == topology && this->polygonMode == polygonMode && this->samples == samples
        && this->wholePixels == wholePixels && this->colorFormat == colorFormat && this->moreColors == moreColors && this->depthFormat == depthFormat && this->blend == blend && this->source == source && this->destination == destination
        && this->writeMask == writeMask && std::equal(this->attributes, this->attributes + this->attributeCount, attributes);
}

void PipelineDesc::SetTargets(const TargetFormats& targets) {
    this->colorFormat = targets.color;
    this->moreColors = targets.more;
    this->depthFormat = targets.depth;
    this->samples = targets.samples;
}

/**
 * The stage an entry point is of, 0 when the module has no such entry point.
 */
static VkShaderStageFlags EntryStage(const uint32_t* spirv, size_t words, const char* entry) {
    for (size_t at = 5; at < words && spirv[at] >> 16; at += spirv[at] >> 16) {
        const uint32_t* op = spirv + at;
        const size_t length = op[0] >> 16;

        if (static_cast<spv::Op>(op[0] & 0xFFFF) != spv::Op::OpEntryPoint || length < 4 || at + length > words) {
            continue;
        }

        const size_t characters = strlen(entry) + 1;

        if (characters > (length - 3) * sizeof(uint32_t) || memcmp(op + 3, entry, characters) != 0) {
            continue;
        }

        switch (static_cast<spv::ExecutionModel>(op[1])) {
            case spv::ExecutionModel::Vertex:
                return VK_SHADER_STAGE_VERTEX_BIT;
            case spv::ExecutionModel::Fragment:
                return VK_SHADER_STAGE_FRAGMENT_BIT;
            case spv::ExecutionModel::GLCompute:
                return VK_SHADER_STAGE_COMPUTE_BIT;
            default:
                return 0;
        }
    }

    return 0;
}

uint32_t VertexInputs(const uint32_t* spirv, size_t words, const char* entry, uint32_t integers[2]) {
    integers[0] = integers[1] = 0;

    if (words < 5) {
        return 0;
    }

    struct Id {
        spv::Op op = spv::Op::OpNop;
        /// The type a pointer, vector, array or variable is made of; the sign of an integer type; a constant's value.
        uint32_t base = 0;
        /// The elements of an array type.
        uint32_t count = 1;
        uint32_t location = UINT32_MAX;
    };

    // The most a module may have: a damaged one could ask for any memory.
    constexpr uint32_t MOST_IDS = 0x3FFFFF;
    const uint32_t bound = spirv[3];

    if (bound > MOST_IDS) {
        return 0;
    }

    std::vector<Id> ids(bound);
    std::vector<uint32_t> variables;

    for (size_t at = 5; at < words;) {
        const uint32_t* op = spirv + at;
        const uint32_t length = op[0] >> 16;
        const spv::Op code = static_cast<spv::Op>(op[0] & 0xFFFF);

        // Types and variables come before the first function.
        if (!length || at + length > words || code == spv::Op::OpFunction) {
            break;
        }

        at += length;

        // None of those looked at here is shorter.
        if (length < 4) {
            continue;
        }

        if (code == spv::Op::OpEntryPoint && static_cast<spv::ExecutionModel>(op[1]) == spv::ExecutionModel::Vertex) {
            // Its end is in the instruction, or it is no name.
            const std::string_view characters(static_cast<const char*>(static_cast<const void*>(op + 3)), (length - 3) * sizeof(uint32_t));
            const size_t end = characters.find('\0');

            if (end != std::string_view::npos && characters.substr(0, end) == entry) {
                variables.assign(op + 3 + end / 4 + 1, op + length);
            }
        } else if (code == spv::Op::OpDecorate && op[1] < bound && static_cast<spv::Decoration>(op[2]) == spv::Decoration::Location) {
            ids[op[1]].location = op[3];
        } else if ((code == spv::Op::OpTypeInt || code == spv::Op::OpTypePointer) && op[1] < bound) {
            ids[op[1]].op = code;
            ids[op[1]].base = op[3];
        } else if (code == spv::Op::OpConstant && op[2] < bound) {
            ids[op[2]].base = op[3];
        } else if (code == spv::Op::OpTypeArray && op[1] < bound && op[3] < bound) {
            ids[op[1]].op = code;
            ids[op[1]].base = op[2];
            ids[op[1]].count = ids[op[3]].base;
        } else if (code == spv::Op::OpTypeVector && op[1] < bound) {
            ids[op[1]].op = code;
            ids[op[1]].base = op[2];
        } else if (code == spv::Op::OpVariable && op[2] < bound && static_cast<spv::StorageClass>(op[3]) == spv::StorageClass::Input) {
            ids[op[2]].op = code;
            ids[op[2]].base = op[1];
        }
    }

    uint32_t inputs = 0;

    for (uint32_t id : variables) {
        if (id >= bound || ids[id].op != spv::Op::OpVariable || ids[id].location >= GXVK_INPUTS) {
            continue;
        }

        uint32_t count = 1;
        uint32_t type = ids[id].base;
        // An array of vectors behind a pointer is the longest there is: a damaged module may have types that go in circles.
        uint32_t steps = 4;

        while (steps-- && type < bound && (ids[type].op == spv::Op::OpTypePointer || ids[type].op == spv::Op::OpTypeVector || ids[type].op == spv::Op::OpTypeArray)) {
            count *= ids[type].count;
            type = ids[type].base;
        }

        const uint32_t last = std::min(ids[id].location + count, static_cast<uint32_t>(GXVK_INPUTS));
        const uint32_t bits = ((1u << last) - 1) & ~((1u << ids[id].location) - 1);
        inputs |= bits;

        if (type < bound && ids[type].op == spv::Op::OpTypeInt) {
            integers[ids[type].base ? 0 : 1] |= bits;
        }
    }

    return inputs;
}

/// Constant i of a program is word i of its list.
static void Stage(VkPipelineShaderStageCreateInfo& stage, VkSpecializationInfo& specialization, std::vector<VkSpecializationMapEntry>& entries,
                  VkShaderStageFlagBits kind, const Program& program) {
    const uint32_t count = static_cast<uint32_t>(program.constants.size());

    for (uint32_t i = 0; i < count; i++) {
        entries.push_back({ i, i * 4, 4 });
    }

    specialization = { count, entries.data(), count * sizeof(uint32_t), program.constants.data() };
    stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
    stage.stage = kind;
    stage.module = program.module;
    stage.pName = program.entry.c_str();
    stage.pSpecializationInfo = count ? &specialization : nullptr;
}

/**
 * Before the driver's data in the cache's file. A driver trusts the data whose own header is right: damaged data, or data
 * of another version that kept its UUID, can crash it.
 */
struct CacheHeader {
    char magic[8];
    uint64_t bytes;
    uint64_t hash;
    uint32_t driverVersion;
    uint32_t reserved;
};

static_assert(sizeof(CacheHeader) == 32);

static constexpr char s_cacheMagic[8] = { 'G', 'x', 'V', 'k', 'P', 'C', '0', '1' };

/**
 * Reads the driver's data from the cache's file; empty when there is none, or none that this GPU and driver wrote whole.
 */
static std::vector<uint8_t> ReadCache(const Context& context, const std::string& file) {
    std::vector<uint8_t> data;
    FILE* stream = fopen(file.c_str(), "rb");

    if (!stream) {
        return data;
    }

    fseek(stream, 0, SEEK_END);
    const long size = ftell(stream);
    fseek(stream, 0, SEEK_SET);
    data.resize(size > 0 ? size : 0);
    const bool read = !data.empty() && fread(data.data(), 1, data.size(), stream) == data.size();
    fclose(stream);

    CacheHeader header = {};
    VkPipelineCacheHeaderVersionOne driver = {};

    if (read && data.size() >= sizeof(header) + sizeof(driver)) {
        memcpy(&header, data.data(), sizeof(header));
        memcpy(&driver, data.data() + sizeof(header), sizeof(driver));
    }

    if (memcmp(header.magic, s_cacheMagic, sizeof(s_cacheMagic)) != 0 || header.bytes != data.size() - sizeof(header)
        || header.hash != Hash(data.data() + sizeof(header), header.bytes)) {
        CGxDevice::Log("Vulkan: the pipeline cache %s is damaged or of another version, it starts empty", file.c_str());
        return {};
    }

    if (header.driverVersion != context.m_properties.driverVersion || driver.vendorID != context.m_properties.vendorID
        || driver.deviceID != context.m_properties.deviceID || memcmp(driver.pipelineCacheUUID, context.m_properties.pipelineCacheUUID, VK_UUID_SIZE) != 0) {
        CGxDevice::Log("Vulkan: the pipeline cache %s is another GPU's or driver's, it starts empty", file.c_str());
        return {};
    }

    data.erase(data.begin(), data.begin() + sizeof(header));
    return data;
}

static void WriteCache(const Context& context, VkPipelineCache cache, const std::string& file) {
    size_t size = 0;

    if (!Check(vkGetPipelineCacheData(context.m_device, cache, &size, nullptr), "vkGetPipelineCacheData") || !size) {
        return;
    }

    CacheHeader header = {};
    std::vector<uint8_t> data(sizeof(header) + size);

    if (vkGetPipelineCacheData(context.m_device, cache, &size, data.data() + sizeof(header)) != VK_SUCCESS) {
        return;
    }

    memcpy(header.magic, s_cacheMagic, sizeof(s_cacheMagic));
    header.bytes = size;
    header.hash = Hash(data.data() + sizeof(header), size);
    header.driverVersion = context.m_properties.driverVersion;
    memcpy(data.data(), &header, sizeof(header));
    const size_t folder = file.find_last_of("\\/");

    if (folder != std::string::npos) {
        CreateDirectoryA(file.substr(0, folder).c_str(), nullptr);
    }

    if (!WriteWholeFile(file, data.data(), sizeof(header) + size)) {
        CGxDevice::Log("Vulkan: the pipeline cache %s could not be written", file.c_str());
    }
}

bool Pipelines::Create(Context& context, Bindless& bindless, const char* cacheFile) {
    this->m_context = &context;
    this->m_bindless = &bindless;
    this->m_cacheFile = cacheFile ? cacheFile : "";
    std::vector<uint8_t> data;

    if (!this->m_cacheFile.empty()) {
        data = ReadCache(context, this->m_cacheFile);
    }

    VkPipelineCacheCreateInfo info = { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    info.initialDataSize = data.size();
    info.pInitialData = data.data();
    VkResult result = vkCreatePipelineCache(context.m_device, &info, nullptr, &this->m_cache);

    if (result != VK_SUCCESS && info.initialDataSize) {
        info.initialDataSize = 0;
        info.pInitialData = nullptr;
        result = vkCreatePipelineCache(context.m_device, &info, nullptr, &this->m_cache);
    }

    if (!Check(result, "vkCreatePipelineCache")) {
        this->m_cache = VK_NULL_HANDLE;
        this->Destroy();
        return false;
    }

    this->m_pipelines.reserve(1024);
    return true;
}

void Pipelines::Destroy() {
    if (!this->m_context) {
        return;
    }

    const VkDevice device = this->m_context->m_device;
    vkDeviceWaitIdle(device);

    if (this->m_cache && this->m_created && !this->m_cacheFile.empty()) {
        WriteCache(*this->m_context, this->m_cache, this->m_cacheFile);
    }

    for (const auto* pipelines : { &this->m_pipelines, &this->m_computePipelines }) {
        for (const auto& [key, pipeline] : *pipelines) {
            vkDestroyPipeline(device, pipeline, nullptr);
        }
    }

    for (Program* program : this->m_programs) {
        vkDestroyShaderModule(device, program->module, nullptr);
        delete program;
    }

    if (this->m_cache) {
        vkDestroyPipelineCache(device, this->m_cache, nullptr);
    }

    this->m_context = nullptr;
    this->m_bindless = nullptr;
    this->m_cache = VK_NULL_HANDLE;
    this->m_cacheFile.clear();
    this->m_programs.clear();
    this->m_programsByHash.clear();
    this->m_pipelines.clear();
    this->m_computePipelines.clear();
    this->m_last = {};
    this->m_lastPipeline = VK_NULL_HANDLE;
    this->m_created = 0;
    this->m_createdMs = 0.0;
}

const Program* Pipelines::GetProgram(const uint32_t* spirv, size_t bytes, const char* entry, const uint32_t* constants, uint32_t constantCount) {
    const uint64_t words = Hash(spirv, bytes);
    const uint64_t hash = HashProgram(words, entry, { constants, constantCount });
    std::unique_lock lock(this->m_programsMutex);
    auto found = this->m_programsByHash.find(hash);

    if (found != this->m_programsByHash.end()) {
        return found->second;
    }

    // The driver takes milliseconds for a large one: nobody waits for that of another thread.
    lock.unlock();
    VkShaderModuleCreateInfo info = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    info.codeSize = bytes;
    info.pCode = spirv;
    VkShaderModule module = VK_NULL_HANDLE;
#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: WOW_VK_SALT writes its number in the word of the generator, which changes nothing a program does. The driver then
    // knows none of the programs, as at the first start on a computer.
    std::vector<uint32_t> salted;

    if (const char* const salt = getenv("WOW_VK_SALT"); salt && bytes >= 3 * sizeof(uint32_t)) {
        salted.assign(spirv, spirv + bytes / sizeof(uint32_t));
        salted[2] = static_cast<uint32_t>(strtoul(salt, nullptr, 10));
        info.pCode = salted.data();
    }
#endif

    const bool isMade = Check(vkCreateShaderModule(this->m_context->m_device, &info, nullptr, &module), "vkCreateShaderModule");
    lock.lock();
    found = this->m_programsByHash.find(hash);

    // Another thread was asked for the same one meanwhile.
    if (found != this->m_programsByHash.end()) {
        vkDestroyShaderModule(this->m_context->m_device, module, nullptr);
        return found->second;
    }

    // A refused module is remembered too: it would be refused again.
    if (!isMade) {
        this->m_programsByHash.emplace(hash, nullptr);
        return nullptr;
    }

    Program* program = new Program();
    this->m_programs.push_back(program);
    program->id = static_cast<uint32_t>(this->m_programs.size());
    program->module = module;
    program->entry = entry;
    program->constants.assign(constants, constants + constantCount);
    program->hash = hash;
    program->words = words;
    program->stage = EntryStage(spirv, bytes / 4, entry);
    program->inputs = VertexInputs(spirv, bytes / 4, entry, program->integerInputs);
    this->m_programsByHash.emplace(hash, program);
    return program;
}

/// The colour formats the client draws to. The driver is not to be asked about a number that is no format.
static constexpr VkFormat COLOR_FORMATS[] = { VK_FORMAT_UNDEFINED, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8_SNORM, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R16_SFLOAT,
    VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_B10G11R11_UFLOAT_PACK32 };

bool Pipelines::CanMake(const PipelineDesc& desc) const {
    const Context& context = *this->m_context;

    if (!desc.vertex || desc.vertex->stage != VK_SHADER_STAGE_VERTEX_BIT || (desc.pixel && desc.pixel->stage != VK_SHADER_STAGE_FRAGMENT_BIT)
        || std::ranges::find(COLOR_FORMATS, desc.colorFormat) == std::end(COLOR_FORMATS)
        || std::ranges::any_of(desc.moreColors, [](VkFormat format) { return std::ranges::find(COLOR_FORMATS, format) == std::end(COLOR_FORMATS); })
        || (desc.colorFormat == VK_FORMAT_UNDEFINED && desc.moreColors[0] != VK_FORMAT_UNDEFINED)) {
        return false;
    }

    uint32_t locations = 0;

    for (const VertexAttribute& attribute : std::span(desc.attributes, desc.attributeCount)) {
        const uint32_t location = 1u << attribute.location;

        if ((locations & location) || attribute.offset > context.m_properties.limits.maxVertexInputAttributeOffset
            || std::ranges::find(ATTRIBUTE_FORMATS, attribute.format) == std::end(ATTRIBUTE_FORMATS)) {
            return false;
        }

        locations |= location;
    }

    const auto properties = [&context](VkFormat format) {
        VkFormatProperties found = {};
        vkGetPhysicalDeviceFormatProperties(context.m_physicalDevice, format, &found);
        return found;
    };
    const VkFormatFeatureFlags target = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | (desc.blend ? VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT : 0);
    const auto readsSecondColor = [](VkBlendFactor factor) { return factor >= VK_BLEND_FACTOR_SRC1_COLOR; };
    bool can = context.Samples(desc.samples) == desc.samples && (desc.depthFormat == VK_FORMAT_UNDEFINED || desc.depthFormat == context.m_depthFormat)
        && (desc.colorFormat == VK_FORMAT_UNDEFINED || (properties(desc.colorFormat).optimalTilingFeatures & target) == target)
        && std::ranges::all_of(desc.moreColors, [&](VkFormat format) { return format == VK_FORMAT_UNDEFINED || (properties(format).optimalTilingFeatures & target) == target; })
        && (this->HasDualSourceBlend() || !(readsSecondColor(desc.source) || readsSecondColor(desc.destination)));

    for (uint32_t i = 0; i < desc.attributeCount; i++) {
        can = can && (properties(desc.attributes[i].format).bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT);
    }

    return can;
}

uint64_t Pipelines::Key(const PipelineDesc& desc) const {
    PipelineKey key;
    key.vertex = desc.vertex->id;
    key.pixel = desc.pixel ? desc.pixel->id : 0;
    key.colorFormat = desc.colorFormat;
    key.depthFormat = desc.depthFormat;
    std::ranges::copy(desc.moreColors, key.moreColors);
    key.topologyClass = static_cast<uint8_t>(TopologyClass(desc.topology) | (desc.records ? KEY_RECORDS : 0));
    key.polygonMode = this->m_context->m_features.fillModeNonSolid ? desc.polygonMode : VK_POLYGON_MODE_FILL;
    key.samples = static_cast<uint8_t>(desc.samples | (WholePixels(desc, this->m_context->m_features) ? KEY_WHOLE_PIXELS : 0));

    // What a draw without a colour target or without blending leaves in these fields does not make another pipeline.
    if (desc.colorFormat != VK_FORMAT_UNDEFINED) {
        key.writeMask = static_cast<uint8_t>(desc.writeMask);
        key.blend = desc.blend;
        key.source = desc.blend ? desc.source : 0;
        key.destination = desc.blend ? desc.destination : 0;
    }

    for (uint32_t i = 0; i < desc.attributeCount; i++) {
        if (desc.vertex->inputs & (1u << desc.attributes[i].location)) {
            key.attributes[key.attributeCount++] = desc.attributes[i];
        }
    }

    return Hash(&key, key.Bytes());
}

VkPipeline Pipelines::Get(const PipelineDesc& desc) {
    if (this->m_last.vertex && desc == this->m_last) {
        return this->m_lastPipeline;
    }

    auto found = this->m_pipelines.find(this->Key(desc));

    if (found == this->m_pipelines.end()) {
        this->Add(desc, this->Make(desc));
        found = this->m_pipelines.find(this->Key(desc));

        if (found == this->m_pipelines.end()) {
            return VK_NULL_HANDLE;
        }
    }

    this->m_last = desc;
    this->m_lastPipeline = found->second;
    return this->m_lastPipeline;
}

bool Pipelines::Has(const PipelineDesc& desc) const {
    return this->m_pipelines.contains(this->Key(desc));
}

void Pipelines::Add(const PipelineDesc& desc, const Made& made) {
    this->m_createdMs += made.milliseconds;

    if (LacksMemory(made.result)) {
        Check(made.result, "vkCreateGraphicsPipelines");
        return;
    }

    // A refused one is remembered too.
    if (!this->m_pipelines.emplace(this->Key(desc), made.pipeline).second) {
        vkDestroyPipeline(this->m_context->m_device, made.pipeline, nullptr);
    } else if (Check(made.result, "vkCreateGraphicsPipelines")) {
        this->m_created++;
    } else {
        CGxDevice::Log("Vulkan: no pipeline for programs %016llx and %016llx: their draws are left out, or plainer", static_cast<unsigned long long>(desc.vertex->hash),
            static_cast<unsigned long long>(desc.pixel ? desc.pixel->hash : 0));
    }
}

/**
 * The description of a pipeline as Vulkan takes it. It points into itself: it stays where it was made.
 */
struct GraphicsInfo {
    VkPipelineShaderStageCreateInfo stages[2];
    VkSpecializationInfo specializations[2];
    std::vector<VkSpecializationMapEntry> entries[2];
    VkVertexInputBindingDescription bindings[Bindless::INSTANCE_BINDING + 1];
    VkVertexInputAttributeDescription attributes[GXVK_INPUTS * 2];
    VkPipelineVertexInputStateCreateInfo vertexInput = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    VkPipelineInputAssemblyStateCreateInfo inputAssembly = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    VkPipelineViewportStateCreateInfo viewport = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    VkPipelineRasterizationStateCreateInfo raster = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    VkPipelineMultisampleStateCreateInfo multisample = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    VkSampleLocationEXT centers[VK_SAMPLE_COUNT_64_BIT];
    VkPipelineSampleLocationsStateCreateInfoEXT locations = { VK_STRUCTURE_TYPE_PIPELINE_SAMPLE_LOCATIONS_STATE_CREATE_INFO_EXT };
    VkPipelineDepthStencilStateCreateInfo depth = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    VkPipelineColorBlendAttachmentState attachments[1 + MORE_COLOR_TARGETS] = {};
    VkPipelineColorBlendStateCreateInfo blend = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    VkPipelineDynamicStateCreateInfo dynamic = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    VkFormat colorFormats[1 + MORE_COLOR_TARGETS];
    VkPipelineRenderingCreateInfo rendering = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    VkGraphicsPipelineCreateInfo info = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };

    GraphicsInfo(const PipelineDesc& desc, const Features& features, VkPipelineLayout layout);
    GraphicsInfo(const GraphicsInfo&) = delete;
    GraphicsInfo& operator=(const GraphicsInfo&) = delete;
};

GraphicsInfo::GraphicsInfo(const PipelineDesc& desc, const Features& features, VkPipelineLayout layout) {
    const bool hasColor = desc.colorFormat != VK_FORMAT_UNDEFINED;
    const uint32_t inputs = desc.vertex ? desc.vertex->inputs : 0;

    if (desc.vertex) {
        Stage(this->stages[0], this->specializations[0], this->entries[0], VK_SHADER_STAGE_VERTEX_BIT, *desc.vertex);
    }

    if (desc.pixel) {
        Stage(this->stages[1], this->specializations[1], this->entries[1], VK_SHADER_STAGE_FRAGMENT_BIT, *desc.pixel);
    }

    // The strides here are placeholders: they are dynamic.
    uint32_t bindingCount = 0;
    uint32_t attributeCount = 0;
    uint32_t usedBindings = 0;
    uint32_t given = 0;

    for (uint32_t i = 0; i < desc.attributeCount; i++) {
        const VertexAttribute& attribute = desc.attributes[i];

        if (!(inputs & (1u << attribute.location))) {
            continue;
        }

        this->attributes[attributeCount++] = { attribute.location, attribute.binding, attribute.format, attribute.offset };
        usedBindings |= 1u << attribute.binding;
        given |= 1u << attribute.location;
    }

    const uint32_t missing = inputs & ~given;

    for (uint32_t location = 0; location < GXVK_INPUTS; location++) {
        const uint32_t bit = 1u << location;

        if (missing & bit) {
            const VkFormat format = (desc.vertex->integerInputs[0] & bit) ? VK_FORMAT_R32G32B32A32_SINT
                : (desc.vertex->integerInputs[1] & bit) ? VK_FORMAT_R32G32B32A32_UINT : VK_FORMAT_R32G32B32A32_SFLOAT;
            this->attributes[attributeCount++] = { location, Bindless::ZERO_BINDING, format, 0 };
            usedBindings |= 1u << Bindless::ZERO_BINDING;
        }
    }

    for (uint32_t binding = 0; binding <= Bindless::INSTANCE_BINDING; binding++) {
        if (usedBindings & (1u << binding)) {
            this->bindings[bindingCount++] = { binding, 0, binding == Bindless::INSTANCE_BINDING ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX };
        }
    }

    this->vertexInput.vertexBindingDescriptionCount = bindingCount;
    this->vertexInput.pVertexBindingDescriptions = this->bindings;
    this->vertexInput.vertexAttributeDescriptionCount = attributeCount;
    this->vertexInput.pVertexAttributeDescriptions = this->attributes;

    this->inputAssembly.topology = desc.topology;

    this->viewport.viewportCount = 1;
    this->viewport.scissorCount = 1;

    this->raster.polygonMode = features.fillModeNonSolid ? desc.polygonMode : VK_POLYGON_MODE_FILL;
    this->raster.lineWidth = 1.0f;
    // Clockwise whatever is culled, as in Direct3D: the vFace of a pixel program depends on it.
    this->raster.frontFace = VK_FRONT_FACE_CLOCKWISE;

    this->multisample.rasterizationSamples = desc.samples;

    // A target of several samples cannot be drawn with one: they are all moved to the centre of the pixel instead.
    if (WholePixels(desc, features)) {
        std::fill(std::begin(this->centers), std::end(this->centers), VkSampleLocationEXT { 0.5f, 0.5f });
        this->locations.sampleLocationsEnable = VK_TRUE;
        this->locations.sampleLocationsInfo = { VK_STRUCTURE_TYPE_SAMPLE_LOCATIONS_INFO_EXT };
        this->locations.sampleLocationsInfo.sampleLocationsPerPixel = desc.samples;
        this->locations.sampleLocationsInfo.sampleLocationGridSize = { 1, 1 };
        this->locations.sampleLocationsInfo.sampleLocationsCount = desc.samples;
        this->locations.sampleLocationsInfo.pSampleLocations = this->centers;
        this->multisample.pNext = &this->locations;
    }

    // One pair of factors for colour and alpha: the client has no separate alpha blending.
    uint32_t colors = hasColor ? 1 : 0;

    while (hasColor && colors <= MORE_COLOR_TARGETS && desc.moreColors[colors - 1] != VK_FORMAT_UNDEFINED) {
        colors++;
    }

    for (uint32_t i = 0; i < colors; i++) {
        VkPipelineColorBlendAttachmentState& attachment = this->attachments[i];
        attachment.blendEnable = desc.blend;
        attachment.srcColorBlendFactor = desc.source;
        attachment.dstColorBlendFactor = desc.destination;
        attachment.colorBlendOp = VK_BLEND_OP_ADD;
        attachment.srcAlphaBlendFactor = desc.source;
        attachment.dstAlphaBlendFactor = desc.destination;
        attachment.alphaBlendOp = VK_BLEND_OP_ADD;
        attachment.colorWriteMask = desc.writeMask;
        this->colorFormats[i] = i ? desc.moreColors[i - 1] : desc.colorFormat;
    }

    this->blend.attachmentCount = colors;
    this->blend.pAttachments = this->attachments;

    static constexpr VkDynamicState DYNAMIC[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_CULL_MODE,
        VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY,
        VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_COMPARE_OP,
        VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_BIAS,
        VK_DYNAMIC_STATE_BLEND_CONSTANTS,
        VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE,
    };
    this->dynamic.dynamicStateCount = static_cast<uint32_t>(sizeof(DYNAMIC) / sizeof(DYNAMIC[0]));
    this->dynamic.pDynamicStates = DYNAMIC;

    this->rendering.colorAttachmentCount = colors;
    this->rendering.pColorAttachmentFormats = this->colorFormats;
    this->rendering.depthAttachmentFormat = desc.depthFormat;
    // The client never uses stencil: the passes attach depth alone.

    this->info.pNext = &this->rendering;
    this->info.stageCount = desc.pixel ? 2 : 1;
    this->info.pStages = this->stages;
    this->info.pVertexInputState = &this->vertexInput;
    this->info.pInputAssemblyState = &this->inputAssembly;
    this->info.pViewportState = &this->viewport;
    this->info.pRasterizationState = &this->raster;
    this->info.pMultisampleState = &this->multisample;
    this->info.pDepthStencilState = &this->depth;
    this->info.pColorBlendState = &this->blend;
    this->info.pDynamicState = &this->dynamic;
    this->info.layout = layout;
}

/**
 * Debug feature: whether the driver is to be without memory for pipelines of a kind. The environment variable WOW_VK_NO_MEMORY has
 * their names, "whole" and "parts".
 */
static bool IsWithoutMemory([[maybe_unused]] const char* kind) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const char* value = getenv("WOW_VK_NO_MEMORY");
    return value && strstr(value, kind);
#else
    return false;
#endif
}

/**
 * Makes the pipeline of a complete create info, and says how long it took.
 */
static Pipelines::Made MakeTimed(VkDevice device, VkPipelineCache cache, const VkGraphicsPipelineCreateInfo& info) {
    Pipelines::Made made;
    const auto start = std::chrono::steady_clock::now();
    made.result = vkCreateGraphicsPipelines(device, cache, 1, &info, nullptr, &made.pipeline);
    made.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return made;
}

VkPipelineLayout Pipelines::LayoutOf(const PipelineDesc& desc) const {
    return desc.records ? this->m_bindless->RecordsLayout() : this->m_bindless->Layout();
}

Pipelines::Made Pipelines::Make(const PipelineDesc& desc) const {
    if (IsWithoutMemory("whole")) {
        return { .result = VK_ERROR_OUT_OF_DEVICE_MEMORY };
    }

    const GraphicsInfo graphics(desc, this->m_context->m_features, this->LayoutOf(desc));
    return MakeTimed(this->m_context->m_device, this->m_cache, graphics.info);
}

Pipelines::Made Pipelines::MakeCached(const PipelineDesc& desc) const {
    if (!this->m_context->m_features.cacheControl) {
        return { VK_NULL_HANDLE, VK_PIPELINE_COMPILE_REQUIRED, 0.0 };
    }

    const GraphicsInfo graphics(desc, this->m_context->m_features, this->LayoutOf(desc));
    VkGraphicsPipelineCreateInfo info = graphics.info;
    info.flags = VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT;
    return MakeTimed(this->m_context->m_device, this->m_cache, info);
}

Pipelines::Made Pipelines::MakePart(const PipelineDesc& desc, PipelinePart part) const {
    if (IsWithoutMemory("parts")) {
        return { .result = VK_ERROR_OUT_OF_DEVICE_MEMORY };
    }

    const GraphicsInfo graphics(desc, this->m_context->m_features, this->LayoutOf(desc));
    VkGraphicsPipelineLibraryCreateInfoEXT library = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT, &graphics.rendering };
    VkGraphicsPipelineCreateInfo info = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &library };
    info.flags = VK_PIPELINE_CREATE_LIBRARY_BIT_KHR;
    info.pDynamicState = graphics.info.pDynamicState;
    info.layout = graphics.info.layout;

    // Nothing of the other parts: a driver was seen to link the vertex layout it was given with the output part, and the samples
    // of a pixel part would have to be those of every output part it is linked with.
    switch (part) {
        case PipelinePart::Input:
            library.flags = VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT;
            info.pVertexInputState = graphics.info.pVertexInputState;
            info.pInputAssemblyState = graphics.info.pInputAssemblyState;
            break;
        case PipelinePart::Vertex:
            library.flags = VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT;
            info.stageCount = 1;
            info.pStages = &graphics.stages[0];
            info.pViewportState = graphics.info.pViewportState;
            info.pRasterizationState = graphics.info.pRasterizationState;
            break;
        case PipelinePart::Pixel:
            library.flags = VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT;
            info.stageCount = 1;
            info.pStages = &graphics.stages[1];
            info.pDepthStencilState = graphics.info.pDepthStencilState;
            break;
        case PipelinePart::Output:
            library.flags = VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT;
            info.pMultisampleState = graphics.info.pMultisampleState;
            info.pColorBlendState = graphics.info.pColorBlendState;
            break;
    }

    return MakeTimed(this->m_context->m_device, this->m_cache, info);
}

Pipelines::Made Pipelines::Link(const PipelineDesc& desc, std::span<const VkPipeline, PIPELINE_PARTS> parts) const {
    VkPipelineLibraryCreateInfoKHR libraries = { VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR };
    libraries.libraryCount = static_cast<uint32_t>(parts.size());
    libraries.pLibraries = parts.data();
    VkGraphicsPipelineCreateInfo info = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &libraries };
    info.layout = this->LayoutOf(desc);
    // Without the cache: a link takes less time than a look into it.
    return MakeTimed(this->m_context->m_device, VK_NULL_HANDLE, info);
}

VkPipeline Pipelines::GetCompute(const Program* program, const ComputeOptions& options) {
    const auto found = this->m_computePipelines.find(program->hash);

    if (found != this->m_computePipelines.end()) {
        return found->second;
    }

    this->AddCompute(program, this->MakeCompute(program, options));
    return this->m_computePipelines.at(program->hash);
}

Pipelines::Made Pipelines::MakeCompute(const Program* program, const ComputeOptions& options) const {
    VkSpecializationInfo specialization;
    std::vector<VkSpecializationMapEntry> entries;
    VkComputePipelineCreateInfo info = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
    Stage(info.stage, specialization, entries, VK_SHADER_STAGE_COMPUTE_BIT, *program);
    info.layout = options.layout ? options.layout : this->m_bindless->Layout();
    VkPipelineRobustnessCreateInfoEXT bounds = { VK_STRUCTURE_TYPE_PIPELINE_ROBUSTNESS_CREATE_INFO_EXT };
    bounds.storageBuffers = VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_ROBUST_BUFFER_ACCESS_EXT;

    if (options.isBounded && this->m_context->m_features.boundedPipelines) {
        info.pNext = &bounds;
    }

    Made made;
    const auto start = std::chrono::steady_clock::now();
    made.result = vkCreateComputePipelines(this->m_context->m_device, this->m_cache, 1, &info, nullptr, &made.pipeline);
    made.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return made;
}

void Pipelines::AddCompute(const Program* program, const Made& made) {
    this->m_createdMs += made.milliseconds;

    // A refused one is remembered too.
    if (!this->m_computePipelines.emplace(program->hash, made.pipeline).second) {
        vkDestroyPipeline(this->m_context->m_device, made.pipeline, nullptr);
    } else if (Check(made.result, "vkCreateComputePipelines")) {
        this->m_created++;
    } else {
        CGxDevice::Log("Vulkan: no compute pipeline for program %016llx", static_cast<unsigned long long>(program->hash));
    }
}

} // namespace GxVk
