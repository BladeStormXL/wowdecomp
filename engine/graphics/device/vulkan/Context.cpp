#include "engine/graphics/device/vulkan/Context.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/Releases.h"
#include "engine/graphics/device/world-programs/Formulas.h"

namespace GxVk {

static constexpr uint32_t API_VERSION = VK_API_VERSION_1_3;
static constexpr VkDeviceSize LARGE_BAR_BYTES = 256ull * 1024 * 1024;
/// A program reads whole float4 through the address of a buffer, and the bones are written so through its mapping.
static constexpr VkDeviceSize BUFFER_ALIGNMENT = 16;
/// Smaller targets share memory blocks, like the textures.
static constexpr uint32_t DEDICATED_PIXELS = 512 * 512;
/// The most memory taken at once for small textures and for the other small objects. A block goes back to the driver once it is empty,
/// which smaller ones are sooner. What is larger than half a block has memory of its own.
static constexpr VkDeviceSize TEXTURE_BLOCK_BYTES = 16ull * 1024 * 1024;
static constexpr VkDeviceSize BLOCK_BYTES = 32ull * 1024 * 1024;
static constexpr char VALIDATION_LAYER[] = "VK_LAYER_KHRONOS_validation";

static const char* ResultName(VkResult result) {
    switch (result) {
        case VK_SUCCESS: return "VK_SUCCESS";
        case VK_NOT_READY: return "VK_NOT_READY";
        case VK_TIMEOUT: return "VK_TIMEOUT";
        case VK_INCOMPLETE: return "VK_INCOMPLETE";
        case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
        case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
        case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
        case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
        case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
        case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
        case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
        case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
        case VK_ERROR_FRAGMENTED_POOL: return "VK_ERROR_FRAGMENTED_POOL";
        case VK_ERROR_OUT_OF_POOL_MEMORY: return "VK_ERROR_OUT_OF_POOL_MEMORY";
        case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
        case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
        case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
        case VK_ERROR_INVALID_SHADER_NV: return "VK_ERROR_INVALID_SHADER_NV";
        default: return nullptr;
    }
}

bool Check(VkResult result, const char* call) {
    if (result >= VK_SUCCESS) {
        return true;
    }

    const char* name = ResultName(result);

    if (name) {
        CGxDevice::Log("Vulkan: %s failed: %s", call, name);
    } else {
        CGxDevice::Log("Vulkan: %s failed: %d", call, static_cast<int32_t>(result));
    }

    return false;
}

static VKAPI_ATTR VkBool32 VKAPI_CALL OnValidation(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
                                                   const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    const char* kind = (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "error" : "warning";
    const char* message = data && data->pMessage ? data->pMessage : "?";
    // The graphics log formats into 2048 bytes and does not end what is cut: messages are kept under that.
    CGxDevice::Log("Vulkan validation %s: %.1900s", kind, message);
    OutputDebugStringA("Vulkan validation: ");
    OutputDebugStringA(message);
    OutputDebugStringA("\n");
    return VK_FALSE;
}

static bool Has(const std::vector<VkExtensionProperties>& extensions, const char* name) {
    return std::any_of(extensions.begin(), extensions.end(), [name](const VkExtensionProperties& e) { return strcmp(e.extensionName, name) == 0; });
}

static bool LoadLoader() {
    if (!vkGetInstanceProcAddr && volkInitialize() != VK_SUCCESS) {
        CGxDevice::Log("Vulkan: no loader on this machine (vulkan-1.dll)");
        return false;
    }

    // A loader older than 1.1 refuses an instance that asks for 1.3.
    if (volkGetInstanceVersion() < API_VERSION) {
        CGxDevice::Log("Vulkan: the loader is older than 1.3");
        return false;
    }

    return true;
}

/**
 * The largest heap of the GPU's own: a card has a second one, small, for what the processor writes.
 */
static uint32_t VideoHeap(const VkPhysicalDeviceMemoryProperties& memory) {
    uint32_t largest = 0;

    for (uint32_t i = 0; i < memory.memoryHeapCount; i++) {
        const bool better = !(memory.memoryHeaps[largest].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) || memory.memoryHeaps[i].size > memory.memoryHeaps[largest].size;

        if ((memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && better) {
            largest = i;
        }
    }

    return largest;
}

static uint64_t VideoMemory(const VkPhysicalDeviceMemoryProperties& memory) {
    return memory.memoryHeaps[VideoHeap(memory)].size;
}

/**
 * A GPU of the machine, and where it stands in the order of choice.
 */
struct Candidate {
    VkPhysicalDevice handle;
    VkPhysicalDeviceProperties properties;
    uint64_t videoMemory;

    /// The kind counts before the memory: a software GPU, and an integrated one, report the machine's memory as theirs.
    uint32_t Rank() const {
        switch (this->properties.deviceType) {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return 0;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 1;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return 2;
            case VK_PHYSICAL_DEVICE_TYPE_CPU: return 4;
            default: return 3;
        }
    }

    bool operator<(const Candidate& other) const {
        return this->Rank() != other.Rank() ? this->Rank() < other.Rank() : this->videoMemory > other.videoMemory;
    }
};

/**
 * The GPUs of an instance, the best one first. The functions are parameters: the adapter queries use an instance of
 * their own, and must leave volk's pointers to the device's one.
 */
static std::vector<Candidate> Candidates(VkInstance instance, PFN_vkEnumeratePhysicalDevices enumerate, PFN_vkGetPhysicalDeviceProperties getProperties,
                                         PFN_vkGetPhysicalDeviceMemoryProperties getMemory) {
    uint32_t count = 0;
    enumerate(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    enumerate(instance, &count, devices.data());
    devices.resize(count);
    std::vector<Candidate> candidates;

    for (VkPhysicalDevice device : devices) {
        Candidate candidate = { device };
        VkPhysicalDeviceMemoryProperties memory;
        getProperties(device, &candidate.properties);
        getMemory(device, &memory);
        candidate.videoMemory = VideoMemory(memory);
        candidates.push_back(candidate);
    }

    std::stable_sort(candidates.begin(), candidates.end());
    return candidates;
}

/**
 * The feature structures of a device, chained: asked of the GPU, then given to vkCreateDevice with what is kept.
 */
struct FeatureChain {
    VkPhysicalDeviceFeatures2 core = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    VkPhysicalDeviceVulkan11Features v11 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES };
    VkPhysicalDeviceVulkan12Features v12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    VkPhysicalDeviceVulkan13Features v13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    VkPhysicalDeviceExtendedDynamicState3FeaturesEXT dynamic3 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT };
    VkPhysicalDeviceVertexInputDynamicStateFeaturesEXT vertexInput = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_INPUT_DYNAMIC_STATE_FEATURES_EXT };
    VkPhysicalDeviceMeshShaderFeaturesEXT mesh = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT };
    VkPhysicalDeviceDepthBiasControlFeaturesEXT depthBias = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_BIAS_CONTROL_FEATURES_EXT };
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT pipelineParts = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT };
    VkPhysicalDevicePipelineRobustnessFeaturesEXT bounds = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT };

    void Link(bool hasDynamic3, bool hasVertexInput, bool hasMesh, bool hasDepthBias, bool hasPipelineParts, bool hasBounds) {
        void** next = &this->core.pNext;
        auto add = [&next](auto& features) {
            *next = &features;
            next = &features.pNext;
        };

        add(this->v11);
        add(this->v12);
        add(this->v13);

        if (hasDynamic3) {
            add(this->dynamic3);
        }

        if (hasVertexInput) {
            add(this->vertexInput);
        }

        if (hasMesh) {
            add(this->mesh);
        }

        if (hasDepthBias) {
            add(this->depthBias);
        }

        if (hasPipelineParts) {
            add(this->pipelineParts);
        }

        if (hasBounds) {
            add(this->bounds);
        }

        *next = nullptr;
    }
};

/**
 * Debug feature: what an environment variable asks for, to try on one machine what another GPU would have. Empty without one.
 */
static std::string Forced(const char* variable) {
    char value[256] = {};
#ifdef WOWDECOMP_DEBUG_FEATURES
    const DWORD length = GetEnvironmentVariableA(variable, value, sizeof(value));
    value[length < sizeof(value) ? length : 0] = 0;
#endif
    return value;
}

/**
 * The best format of depth and stencil the GPU can both draw into and read: a shadow map is read with linear comparisons, or
 * by the nearest texel on a GPU that filters none of the formats. The one the game was made with comes first; AMD has none of
 * 24 bits.
 *
 * WOW_VK_DEPTH (D24, D32 or D16; debug features) leaves one of them, and DepthFilter in WOW_VK_WITHOUT none that is filtered.
 *
 * @param filtered  gets whether the format can be read with a linear filter
 * @return VK_FORMAT_UNDEFINED when the GPU has none
 */
static VkFormat ChooseDepthFormat(VkPhysicalDevice device, bool& filtered) {
    static const struct {
        VkFormat format;
        const char* name;
    } FORMATS[] = {
        { VK_FORMAT_D24_UNORM_S8_UINT, "D24" },
        { VK_FORMAT_D32_SFLOAT_S8_UINT, "D32" },
        { VK_FORMAT_D16_UNORM_S8_UINT, "D16" },
    };
    constexpr VkFormatFeatureFlags USES = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT
        | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    const std::string forced = Forced("WOW_VK_DEPTH");
    const bool noFilter = Forced("WOW_VK_WITHOUT").find("DepthFilter") != std::string::npos;

    for (VkFormatFeatureFlags filter : std::initializer_list<VkFormatFeatureFlags>{ VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT, 0 }) {
        if (filter && noFilter) {
            continue;
        }

        for (const auto& candidate : FORMATS) {
            VkFormatProperties properties = {};
            vkGetPhysicalDeviceFormatProperties(device, candidate.format, &properties);

            if ((properties.optimalTilingFeatures & (USES | filter)) == (USES | filter) && (forced.empty() || forced == candidate.name)) {
                filtered = filter != 0;
                return candidate.format;
            }
        }
    }

    return VK_FORMAT_UNDEFINED;
}

/**
 * A GPU that has what the client requires, and what a device on it is made with.
 */
struct Selection {
    uint32_t queueFamily = 0;
    std::vector<const char*> extensions;
    FeatureChain enabled;
    Features features;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    bool depthFiltered = false;
    bool memoryBudget = false;
};

/**
 * Whether a GPU that makes pipelines in parts links them without a compilation.
 */
static bool LinksFast(VkPhysicalDevice device) {
    VkPhysicalDeviceGraphicsPipelineLibraryPropertiesEXT parts = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_PROPERTIES_EXT };
    VkPhysicalDeviceProperties2 properties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &parts };
    vkGetPhysicalDeviceProperties2(device, &properties);
    return parts.graphicsPipelineLibraryFastLinking;
}

/**
 * Checks a GPU against the requirements and prepares its device. @p missing gets the first thing it lacks.
 */
static bool Select(const Candidate& candidate, bool surfaceQueries, Selection& selection, const char*& missing) {
    if (candidate.properties.apiVersion < API_VERSION) {
        missing = "Vulkan 1.3";
        return false;
    }

    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(candidate.handle, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(candidate.handle, &count, families.data());
    constexpr VkQueueFlags QUEUE_FLAGS = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    uint32_t family = 0;

    while (family < count && ((families[family].queueFlags & QUEUE_FLAGS) != QUEUE_FLAGS || !vkGetPhysicalDeviceWin32PresentationSupportKHR(candidate.handle, family))) {
        family++;
    }

    if (family == count) {
        missing = "a graphics, compute and present queue";
        return false;
    }

    selection.queueFamily = family;
    selection.depthFormat = ChooseDepthFormat(candidate.handle, selection.depthFiltered);

    if (selection.depthFormat == VK_FORMAT_UNDEFINED) {
        missing = "depth buffer with a stencil";
        return false;
    }

    // The game's programs may give the size of a point and cut by planes; ours give neither.
    constexpr uint32_t GIVEN = 4 + std::max(4 * GXVK_VARYINGS + 1 + GXVK_CLIP_PLANES, 4 * GXVK_WORLD_LOCATIONS);
    constexpr uint32_t TAKEN = 4 + 4 * std::max(GXVK_VARYINGS, GXVK_WORLD_LOCATIONS);

    if (candidate.properties.limits.maxVertexOutputComponents < GIVEN || candidate.properties.limits.maxFragmentInputComponents < TAKEN) {
        missing = "room for what the pixels take from the vertices";
        return false;
    }

    // Two of the types the game declares its vertices with: without them the skinned models would not draw right.
    for (VkFormat format : { VK_FORMAT_R8G8B8A8_USCALED, VK_FORMAT_R16G16_SSCALED }) {
        VkFormatProperties properties = {};
        vkGetPhysicalDeviceFormatProperties(candidate.handle, format, &properties);

        if (!(properties.bufferFeatures & VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT)) {
            missing = "scaled vertex formats";
            return false;
        }
    }

    vkEnumerateDeviceExtensionProperties(candidate.handle, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> extensions(count);
    vkEnumerateDeviceExtensionProperties(candidate.handle, nullptr, &count, extensions.data());
    extensions.resize(count);
    // Debug feature: the names of the extensions and of the required features the GPU is to be without, or DualSourceBlend, CacheControl,
    // DynamicImageIndexing, StorageWithoutFormat or robustBufferAccess, whatever stands between them.
    const std::string without = Forced("WOW_VK_WITHOUT");
    std::erase_if(extensions, [&without](const VkExtensionProperties& extension) { return without.find(extension.extensionName) != std::string::npos; });

    if (!Has(extensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
        missing = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        return false;
    }

    const bool hasDynamic3 = Has(extensions, VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME);
    const bool hasVertexInput = Has(extensions, VK_EXT_VERTEX_INPUT_DYNAMIC_STATE_EXTENSION_NAME);
    const bool hasMesh = Has(extensions, VK_EXT_MESH_SHADER_EXTENSION_NAME);
    const bool hasDepthBias = Has(extensions, VK_EXT_DEPTH_BIAS_CONTROL_EXTENSION_NAME);
    const bool hasPipelineParts = Has(extensions, VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME) && Has(extensions, VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME);
    const bool hasBounds = Has(extensions, VK_EXT_PIPELINE_ROBUSTNESS_EXTENSION_NAME);
    FeatureChain offered;
    offered.Link(hasDynamic3, hasVertexInput, hasMesh, hasDepthBias, hasPipelineParts, hasBounds);
    vkGetPhysicalDeviceFeatures2(candidate.handle, &offered.core);

    FeatureChain& enabled = selection.enabled;
    missing = nullptr;

    // Enables a required feature; the name of the first one the GPU lacks stays in missing.
#define REQUIRE(part, feature)                                                                              \
    enabled.part.feature = VK_TRUE;                                                                         \
    if (!missing && (!offered.part.feature || without.find(#feature) != std::string::npos)) {               \
        missing = #feature;                                                                                 \
    }

    REQUIRE(core.features, multiDrawIndirect)
    REQUIRE(core.features, drawIndirectFirstInstance)
    REQUIRE(core.features, textureCompressionBC)
    REQUIRE(core.features, samplerAnisotropy)
    REQUIRE(core.features, shaderClipDistance)
    REQUIRE(core.features, independentBlend)
    REQUIRE(core.features, occlusionQueryPrecise)
    REQUIRE(core.features, sampleRateShading)
    REQUIRE(core.features, fragmentStoresAndAtomics)
    REQUIRE(v11, shaderDrawParameters)
    REQUIRE(v12, bufferDeviceAddress)
    REQUIRE(v12, timelineSemaphore)
    REQUIRE(v12, scalarBlockLayout)
    REQUIRE(v12, hostQueryReset)
    REQUIRE(v12, descriptorIndexing)
    REQUIRE(v12, runtimeDescriptorArray)
    REQUIRE(v12, descriptorBindingPartiallyBound)
    REQUIRE(v12, descriptorBindingSampledImageUpdateAfterBind)
    REQUIRE(v12, descriptorBindingUpdateUnusedWhilePending)
    REQUIRE(v12, shaderSampledImageArrayNonUniformIndexing)
    REQUIRE(v12, vulkanMemoryModel)
    REQUIRE(v13, dynamicRendering)
    REQUIRE(v13, synchronization2)
    REQUIRE(v13, maintenance4)
    REQUIRE(v13, shaderDemoteToHelperInvocation)
    REQUIRE(v13, robustImageAccess)
#undef REQUIRE

    if (missing) {
        return false;
    }

    Features& features = selection.features;
    enabled.core.features.depthClamp = offered.core.features.depthClamp;
    enabled.core.features.fillModeNonSolid = offered.core.features.fillModeNonSolid;
    features.dualSourceBlend = offered.core.features.dualSrcBlend && candidate.properties.limits.maxFragmentDualSrcAttachments && without.find("DualSourceBlend") == std::string::npos;
    enabled.core.features.dualSrcBlend = features.dualSourceBlend;
    enabled.v12.drawIndirectCount = offered.v12.drawIndirectCount;
    features.dynamicImageIndexing = offered.core.features.shaderSampledImageArrayDynamicIndexing && without.find("DynamicImageIndexing") == std::string::npos;
    enabled.core.features.shaderSampledImageArrayDynamicIndexing = features.dynamicImageIndexing;
    features.fillModeNonSolid = offered.core.features.fillModeNonSolid;
    features.storageWithoutFormat = offered.core.features.shaderStorageImageReadWithoutFormat && offered.core.features.shaderStorageImageWriteWithoutFormat && without.find("StorageWithoutFormat") == std::string::npos;
    enabled.core.features.shaderStorageImageReadWithoutFormat = features.storageWithoutFormat;
    enabled.core.features.shaderStorageImageWriteWithoutFormat = features.storageWithoutFormat;
    features.boundedPipelines = hasBounds && offered.bounds.pipelineRobustness;
    features.boundedBuffers = !features.boundedPipelines && features.storageWithoutFormat && offered.core.features.robustBufferAccess && without.find("robustBufferAccess") == std::string::npos;
    enabled.core.features.robustBufferAccess = features.boundedBuffers;
    features.drawIndirectCount = offered.v12.drawIndirectCount;
    features.cacheControl = offered.v13.pipelineCreationCacheControl && without.find("CacheControl") == std::string::npos;
    enabled.v13.pipelineCreationCacheControl = features.cacheControl;
    features.dynamicBlend = hasDynamic3 && offered.dynamic3.extendedDynamicState3ColorBlendEnable && offered.dynamic3.extendedDynamicState3ColorBlendEquation
        && offered.dynamic3.extendedDynamicState3ColorWriteMask;
    features.dynamicVertexInput = hasVertexInput && offered.vertexInput.vertexInputDynamicState;
    features.meshShader = hasMesh && offered.mesh.meshShader;
    features.exactDepthBias = hasDepthBias && offered.depthBias.depthBiasControl && offered.depthBias.depthBiasExact && offered.depthBias.leastRepresentableValueForceUnormRepresentation;
    features.pipelineParts = hasPipelineParts && offered.pipelineParts.graphicsPipelineLibrary && LinksFast(candidate.handle);
    selection.memoryBudget = Has(extensions, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
    selection.extensions = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

    if (Has(extensions, VK_EXT_SAMPLE_LOCATIONS_EXTENSION_NAME)) {
        VkPhysicalDeviceSampleLocationsPropertiesEXT locations = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SAMPLE_LOCATIONS_PROPERTIES_EXT };
        VkPhysicalDeviceProperties2 properties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &locations };
        vkGetPhysicalDeviceProperties2(candidate.handle, &properties);
        // They change within a pass: a driver that cannot do that is taken as one without the extension.
        features.movableSamples = locations.variableSampleLocations ? locations.sampleLocationSampleCounts : 0;
        selection.extensions.push_back(VK_EXT_SAMPLE_LOCATIONS_EXTENSION_NAME);
    }

    if (features.dynamicBlend) {
        enabled.dynamic3.extendedDynamicState3ColorBlendEnable = VK_TRUE;
        enabled.dynamic3.extendedDynamicState3ColorBlendEquation = VK_TRUE;
        enabled.dynamic3.extendedDynamicState3ColorWriteMask = VK_TRUE;
        selection.extensions.push_back(VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME);
    }

    if (features.dynamicVertexInput) {
        enabled.vertexInput.vertexInputDynamicState = VK_TRUE;
        selection.extensions.push_back(VK_EXT_VERTEX_INPUT_DYNAMIC_STATE_EXTENSION_NAME);
    }

    if (features.meshShader) {
        enabled.mesh.meshShader = VK_TRUE;
        enabled.mesh.taskShader = offered.mesh.taskShader;
        selection.extensions.push_back(VK_EXT_MESH_SHADER_EXTENSION_NAME);
    }

    if (features.exactDepthBias) {
        enabled.depthBias.depthBiasControl = VK_TRUE;
        enabled.depthBias.depthBiasExact = VK_TRUE;
        enabled.depthBias.leastRepresentableValueForceUnormRepresentation = VK_TRUE;
        selection.extensions.push_back(VK_EXT_DEPTH_BIAS_CONTROL_EXTENSION_NAME);
    }

    if (features.pipelineParts) {
        enabled.pipelineParts.graphicsPipelineLibrary = VK_TRUE;
        selection.extensions.push_back(VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME);
        selection.extensions.push_back(VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME);
    }

    if (features.boundedPipelines) {
        enabled.bounds.pipelineRobustness = VK_TRUE;
        selection.extensions.push_back(VK_EXT_PIPELINE_ROBUSTNESS_EXTENSION_NAME);
    }

    if (selection.memoryBudget) {
        selection.extensions.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
    }

    // It builds on an extension of the instance.
    features.sharedScreen = surfaceQueries && Has(extensions, VK_EXT_FULL_SCREEN_EXCLUSIVE_EXTENSION_NAME);

    if (features.sharedScreen) {
        selection.extensions.push_back(VK_EXT_FULL_SCREEN_EXCLUSIVE_EXTENSION_NAME);
    }

    enabled.Link(features.dynamicBlend, features.dynamicVertexInput, features.meshShader, features.exactDepthBias, features.pipelineParts, features.boundedPipelines);
    return true;
}

bool Context::CreateInstance() {
    if (!LoadLoader()) {
        return false;
    }

    char value[8] = {};
    bool validation = GetEnvironmentVariableA("WOW_VK_VALIDATION", value, sizeof(value)) && strcmp(value, "1") == 0;

    if (validation) {
        uint32_t count = 0;
        vkEnumerateInstanceLayerProperties(&count, nullptr);
        std::vector<VkLayerProperties> layers(count);
        vkEnumerateInstanceLayerProperties(&count, layers.data());
        validation = std::any_of(layers.begin(), layers.end(), [](const VkLayerProperties& layer) { return strcmp(layer.layerName, VALIDATION_LAYER) == 0; });
        CGxDevice::Log(validation ? "Vulkan: validation is on" : "Vulkan: validation asked, but its layer is not installed");
    }

    std::vector<const char*> extensions = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME };
    const char* layers[] = { VALIDATION_LAYER };
    uint32_t known = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &known, nullptr);
    std::vector<VkExtensionProperties> instanceExtensions(known);
    vkEnumerateInstanceExtensionProperties(nullptr, &known, instanceExtensions.data());

    this->m_surfaceQueries = Has(instanceExtensions, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);

    if (this->m_surfaceQueries) {
        extensions.push_back(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
    }

    if (validation) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    VkDebugUtilsMessengerCreateInfoEXT messenger = { VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
    messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    messenger.pfnUserCallback = &OnValidation;

    VkApplicationInfo application = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    application.pApplicationName = "World of Warcraft";
    application.apiVersion = API_VERSION;
    VkInstanceCreateInfo instanceInfo = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    instanceInfo.pNext = validation ? &messenger : nullptr;
    instanceInfo.pApplicationInfo = &application;
    instanceInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    instanceInfo.ppEnabledExtensionNames = extensions.data();
    instanceInfo.enabledLayerCount = validation ? 1 : 0;
    instanceInfo.ppEnabledLayerNames = layers;

    if (!Check(vkCreateInstance(&instanceInfo, nullptr, &this->m_instance), "vkCreateInstance")) {
        this->m_instance = VK_NULL_HANDLE;
        return false;
    }

    volkLoadInstanceOnly(this->m_instance);

    if (validation) {
        Check(vkCreateDebugUtilsMessengerEXT(this->m_instance, &messenger, nullptr, &this->m_messenger), "vkCreateDebugUtilsMessengerEXT");
    }

    return true;
}

bool Context::ChooseGpu(Selection& selection) {
    const std::string forced = Forced("WOW_VK_GPU");

    for (const Candidate& candidate : Candidates(this->m_instance, vkEnumeratePhysicalDevices, vkGetPhysicalDeviceProperties, vkGetPhysicalDeviceMemoryProperties)) {
        const char* missing = nullptr;
        selection = Selection();

        if (!strstr(candidate.properties.deviceName, forced.c_str())) {
            continue;
        }

        if (Select(candidate, this->m_surfaceQueries, selection, missing)) {
            this->m_physicalDevice = candidate.handle;
            this->m_properties = candidate.properties;

            // Debug feature: the largest side of an image of a smaller card.
            if (const std::string side = Forced("WOW_VK_MAX_IMAGE"); !side.empty()) {
                VkPhysicalDeviceLimits& limits = this->m_properties.limits;
                limits.maxImageDimension2D = std::min(limits.maxImageDimension2D, static_cast<uint32_t>(strtoul(side.c_str(), nullptr, 10)));
                limits.maxImageDimensionCube = std::min(limits.maxImageDimensionCube, limits.maxImageDimension2D);
            }

            break;
        }

        CGxDevice::Log("Vulkan: %s is left out: it has no %s", candidate.properties.deviceName, missing);
    }

    if (!this->m_physicalDevice) {
        CGxDevice::Log("Vulkan: no GPU has what the client requires");
        return false;
    }

    return true;
}

bool Context::Supported() {
    Context context;
    Selection selection;
    const bool supported = context.CreateInstance() && context.ChooseGpu(selection);
    context.Destroy();
    return supported;
}

/**
 * All the kinds of resources a stage reads count together: the samplers are on that count too, and the few buffers that are bound
 * beside the images.
 */
static uint32_t MaxImageSlots(const VkPhysicalDeviceVulkan12Properties& limits) {
    constexpr uint32_t OTHERS = 1024 + 64;
    const uint32_t resources = limits.maxPerStageUpdateAfterBindResources;
    uint32_t slots = std::min({ limits.maxDescriptorSetUpdateAfterBindSampledImages, limits.maxPerStageDescriptorUpdateAfterBindSampledImages, resources - std::min(resources, OTHERS) });

    if (const std::string smaller = Forced("WOW_VK_IMAGE_SLOTS"); !smaller.empty()) {
        slots = std::min(slots, static_cast<uint32_t>(strtoul(smaller.c_str(), nullptr, 10)));
    }

    return slots;
}

bool Context::Create() {
    Selection selection;

    if (!this->CreateInstance() || !this->ChooseGpu(selection)) {
        this->Destroy();
        return false;
    }

    this->m_features = selection.features;
    this->m_queueFamily = selection.queueFamily;
    vkGetPhysicalDeviceMemoryProperties(this->m_physicalDevice, &this->m_memory);
    VkPhysicalDeviceVulkan13Properties v13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_PROPERTIES };
    VkPhysicalDeviceVulkan12Properties v12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES, &v13 };
    VkPhysicalDeviceProperties2 properties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &v12 };
    vkGetPhysicalDeviceProperties2(this->m_physicalDevice, &properties);
    this->m_maxBufferBytes = v13.maxBufferSize;
    this->m_maxImageSlots = MaxImageSlots(v12);

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    queue.queueFamilyIndex = this->m_queueFamily;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    VkDeviceCreateInfo deviceInfo = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    deviceInfo.pNext = &selection.enabled.core;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queue;
    deviceInfo.enabledExtensionCount = static_cast<uint32_t>(selection.extensions.size());
    deviceInfo.ppEnabledExtensionNames = selection.extensions.data();

    if (!Check(vkCreateDevice(this->m_physicalDevice, &deviceInfo, nullptr, &this->m_device), "vkCreateDevice")) {
        this->m_device = VK_NULL_HANDLE;
        this->Destroy();
        return false;
    }

    // From here every device function skips the loader.
    volkLoadDevice(this->m_device);
    vkGetDeviceQueue(this->m_device, this->m_queueFamily, 0, &this->m_queue);

    VmaVulkanFunctions functions = {};
    functions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    functions.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo allocator = {};
    allocator.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    allocator.flags |= selection.memoryBudget ? VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT : 0;
    allocator.physicalDevice = this->m_physicalDevice;
    allocator.device = this->m_device;
    allocator.instance = this->m_instance;
    allocator.vulkanApiVersion = API_VERSION;
    allocator.pVulkanFunctions = &functions;
    allocator.preferredLargeHeapBlockSize = BLOCK_BYTES;
    std::array<VkDeviceSize, VK_MAX_MEMORY_HEAPS> limits;
    limits.fill(VK_WHOLE_SIZE);

    if (const std::string heap = Forced("WOW_VK_HEAP"); !heap.empty()) {
        for (uint32_t i = 0; i < this->m_memory.memoryHeapCount; i++) {
            limits[i] = this->m_memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT ? strtoull(heap.c_str(), nullptr, 10) << 20 : VK_WHOLE_SIZE;
        }

        allocator.pHeapSizeLimit = limits.data();
    }

    if (!Check(vmaCreateAllocator(&allocator, &this->m_allocator), "vmaCreateAllocator")) {
        this->m_allocator = VK_NULL_HANDLE;
        this->Destroy();
        return false;
    }

    this->CreateTextureMemory();
    constexpr VkMemoryPropertyFlags MAPPED_VIDEO = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    for (uint32_t i = 0; i < this->m_memory.memoryTypeCount; i++) {
        const VkMemoryType& type = this->m_memory.memoryTypes[i];

        if ((type.propertyFlags & MAPPED_VIDEO) == MAPPED_VIDEO && this->m_memory.memoryHeaps[type.heapIndex].size > LARGE_BAR_BYTES) {
            this->m_features.mappedVideoMemory = true;
        }
    }

    this->m_depthFormat = selection.depthFormat;
    this->m_depthFiltered = selection.depthFiltered;
    this->m_depthSteps = selection.depthFormat == VK_FORMAT_D16_UNORM_S8_UINT ? 65536.0f : 16777216.0f;

    CGxDevice::Log("Vulkan: %s, API %u.%u.%u, driver %08x, %llu MB of video memory", this->m_properties.deviceName, VK_API_VERSION_MAJOR(this->m_properties.apiVersion),
        VK_API_VERSION_MINOR(this->m_properties.apiVersion), VK_API_VERSION_PATCH(this->m_properties.apiVersion), this->m_properties.driverVersion,
        static_cast<unsigned long long>(VideoMemory(this->m_memory) >> 20));
    CGxDevice::Log("Vulkan: dynamic blend %d, dynamic vertex input %d, mapped video memory %d, mesh shader %d, indirect count %d, depth of %d bits, filtered %d, exact depth bias %d, dual source blend %d, pipelines in parts %d, dynamic image indexing %d, images without a format %d, bounds of buffers %s, %u image slots",
        this->m_features.dynamicBlend, this->m_features.dynamicVertexInput, this->m_features.mappedVideoMemory, this->m_features.meshShader,
        this->m_features.drawIndirectCount, this->m_depthFormat == VK_FORMAT_D24_UNORM_S8_UINT ? 24 : this->m_depthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT ? 32 : 16, this->m_depthFiltered,
        this->m_features.exactDepthBias, this->m_features.dualSourceBlend, this->m_features.pipelineParts, this->m_features.dynamicImageIndexing, this->m_features.storageWithoutFormat,
        this->m_features.boundedPipelines ? "by pipeline" : this->m_features.boundedBuffers ? "everywhere" : "none", this->m_maxImageSlots);
    return true;
}

void Context::CreateTextureMemory() {
    VkImageCreateInfo image = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = VK_FORMAT_BC3_UNORM_BLOCK;
    image.extent = { 256, 256, 1 };
    image.mipLevels = 1;
    image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo allocation = {};
    allocation.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VmaPoolCreateInfo pool = {};
    // A small card still has 64 of them.
    pool.blockSize = std::min(TEXTURE_BLOCK_BYTES, std::bit_floor(VideoMemory(this->m_memory) / 64));

    if (!Check(vmaFindMemoryTypeIndexForImageInfo(this->m_allocator, &image, &allocation, &pool.memoryTypeIndex), "vmaFindMemoryTypeIndexForImageInfo")
        || !Check(vmaCreatePool(this->m_allocator, &pool, &this->m_textureMemory), "vmaCreatePool")) {
        this->m_textureMemory = VK_NULL_HANDLE;
    }

    this->m_textureBlockBytes = this->m_textureMemory ? pool.blockSize : 0;
}

void Context::Destroy() {
    for (const VmaPool pool : { this->m_textureMemory, this->m_uploadMemory }) {
        if (pool) {
            vmaDestroyPool(this->m_allocator, pool);
        }
    }

    if (this->m_allocator) {
        vmaDestroyAllocator(this->m_allocator);
    }

    if (this->m_device) {
        vkDestroyDevice(this->m_device, nullptr);
    }

    if (this->m_messenger) {
        vkDestroyDebugUtilsMessengerEXT(this->m_instance, this->m_messenger, nullptr);
    }

    if (this->m_instance) {
        vkDestroyInstance(this->m_instance, nullptr);
    }

    *this = Context();
}

template<typename Function>
VkResult Context::Allocate(VmaAllocationCreateInfo& allocation, bool onCard, Function&& create, bool* wasRefused) {
    const VkMemoryPropertyFlags required = allocation.requiredFlags;
    allocation.requiredFlags |= onCard ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : 0;
    VkResult result = create();

    if ((result == VK_ERROR_OUT_OF_DEVICE_MEMORY || result == VK_ERROR_OUT_OF_HOST_MEMORY) && this->m_releases && this->m_releases->Finish()) {
        result = create();
    }

    if (result != VK_SUCCESS && onCard) {
        if (wasRefused) {
            *wasRefused = true;
        }

        allocation.requiredFlags = required;
        result = create();

        if (result == VK_SUCCESS && !this->m_toldSystemMemory) {
            this->m_toldSystemMemory = true;
            CGxDevice::Log("Vulkan: video memory is full, some of the picture is kept in the system's and is slower to draw");
        }
    }

    return result;
}

Buffer Context::CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, BufferMemory memory, const char* name) {
    if (this->Refuses(name)) {
        return {};
    }

    VkBufferCreateInfo info = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    info.size = std::max<VkDeviceSize>(size, 1);
    info.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    VmaAllocationCreateInfo allocation = {};
    allocation.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    if (memory == BufferMemory::Upload || memory == BufferMemory::UploadBlock) {
        allocation.usage = this->m_features.mappedVideoMemory ? VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE : VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        allocation.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
        allocation.requiredFlags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    } else if (memory == BufferMemory::Readback) {
        allocation.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        allocation.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
        allocation.requiredFlags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    }

    if (memory == BufferMemory::UploadBlock) {
        if (!this->m_uploadMemory) {
            VmaPoolCreateInfo pool = {};
            pool.blockSize = info.size * 2;

            if (!Check(vmaFindMemoryTypeIndexForBufferInfo(this->m_allocator, &info, &allocation, &pool.memoryTypeIndex), "vmaFindMemoryTypeIndexForBufferInfo")
                || !Check(vmaCreatePool(this->m_allocator, &pool, &this->m_uploadMemory), "vmaCreatePool")) {
                this->m_uploadMemory = VK_NULL_HANDLE;
            }
        }
    } else if (info.size >= BLOCK_BYTES / 4) {
        // It would fill a block with another or two: its memory goes back to the driver with it.
        allocation.flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    }

    Buffer buffer;
    VmaAllocationInfo allocated = {};

    const auto create = [&] {
        allocation.pool = memory == BufferMemory::UploadBlock ? this->m_uploadMemory : VK_NULL_HANDLE;
        const VkResult result = vmaCreateBufferWithAlignment(this->m_allocator, &info, &allocation, BUFFER_ALIGNMENT, &buffer.handle, &buffer.allocation, &allocated);

        if (result == VK_SUCCESS || !allocation.pool) {
            return result;
        }

        allocation.pool = VK_NULL_HANDLE;
        return vmaCreateBufferWithAlignment(this->m_allocator, &info, &allocation, BUFFER_ALIGNMENT, &buffer.handle, &buffer.allocation, &allocated);
    };

    if (info.size > this->m_maxBufferBytes || !Check(this->Allocate(allocation, allocation.usage == VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE, create), "vmaCreateBuffer")) {
        CGxDevice::Log("Vulkan: no buffer of %llu bytes (%s)", static_cast<unsigned long long>(size), name ? name : "?");
        return Buffer();
    }

    buffer.size = info.size;
    buffer.mapped = static_cast<uint8_t*>(allocated.pMappedData);
    VkBufferDeviceAddressInfo address = { VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
    address.buffer = buffer.handle;
    buffer.address = vkGetBufferDeviceAddress(this->m_device, &address);
    this->Name(VK_OBJECT_TYPE_BUFFER, reinterpret_cast<uint64_t>(buffer.handle), name);
    return buffer;
}

void Context::DestroyBuffer(Buffer& buffer) {
    if (buffer.handle) {
        vmaDestroyBuffer(this->m_allocator, buffer.handle, buffer.allocation);
    }

    buffer = Buffer();
}

static VkImageAspectFlags AspectOf(VkFormat format) {
    switch (format) {
        case VK_FORMAT_D16_UNORM:
        case VK_FORMAT_X8_D24_UNORM_PACK32:
        case VK_FORMAT_D32_SFLOAT:
            return VK_IMAGE_ASPECT_DEPTH_BIT;
        case VK_FORMAT_D16_UNORM_S8_UINT:
        case VK_FORMAT_D24_UNORM_S8_UINT:
        case VK_FORMAT_D32_SFLOAT_S8_UINT:
            return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        default:
            return VK_IMAGE_ASPECT_COLOR_BIT;
    }
}

/**
 * The channels a format does not have read as 1, as with Direct3D 9. Vulkan gives 0 for green and blue.
 */
static VkComponentMapping SampledChannels(VkFormat format) {
    VkComponentMapping channels = {};

    switch (format) {
        case VK_FORMAT_R32_SFLOAT:
            channels.g = VK_COMPONENT_SWIZZLE_ONE;
            [[fallthrough]];
        case VK_FORMAT_R8G8_SNORM:
        case VK_FORMAT_R16G16_SFLOAT:
        case VK_FORMAT_BC5_UNORM_BLOCK:
            channels.b = VK_COMPONENT_SWIZZLE_ONE;
            break;
        default:
            break;
    }

    return channels;
}

static VkFormat SrgbTwin(VkFormat format) {
    switch (format) {
        case VK_FORMAT_B8G8R8A8_UNORM:
            return VK_FORMAT_B8G8R8A8_SRGB;
        case VK_FORMAT_R8G8B8A8_UNORM:
            return VK_FORMAT_R8G8B8A8_SRGB;
        default:
            return VK_FORMAT_UNDEFINED;
    }
}

/// What Context::TargetsOffCard gives.
static std::atomic<uint32_t> s_targetsOffCard = 0;

uint32_t Context::TargetsOffCard() {
    return s_targetsOffCard;
}

/**
 * Debug feature: whether a target is refused for its size, as by a card without the memory for it. The environment variable
 * WOW_VK_REFUSE_SIDE has the smallest side that is refused, in texels.
 */
static bool RefusesSide([[maybe_unused]] uint32_t side) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const char* value = getenv("WOW_VK_REFUSE_SIDE");
    return value && *value && side >= strtoul(value, nullptr, 10);
#else
    return false;
#endif
}

Image Context::CreateImage(const ImageDesc& desc) {
    if (this->Refuses(desc.name)) {
        return {};
    }

    constexpr VkImageUsageFlags TARGET = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

    if ((desc.usage & TARGET) && RefusesSide(std::max(desc.width, desc.height))) {
        s_targetsOffCard++;
        return {};
    }

    static std::atomic<uint64_t> s_images = 0;
    Image image;
    image.number = ++s_images;
    image.format = desc.format;
    image.width = desc.width;
    image.height = desc.height;
    image.mips = desc.mips;
    image.layers = desc.cube ? 6 : desc.layers;
    image.samples = desc.samples;
    image.aspect = AspectOf(desc.format);

    VkImageCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    info.flags = desc.cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;

    // Asked of the depth a pipeline with moved samples is used with (PipelineDesc::wholePixels).
    if (desc.samples != VK_SAMPLE_COUNT_1_BIT && (desc.usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) && (this->m_features.movableSamples & desc.samples)) {
        info.flags |= VK_IMAGE_CREATE_SAMPLE_LOCATIONS_COMPATIBLE_DEPTH_BIT_EXT;
    }

    // The two formats are listed, so that the driver keeps the image compressed.
    const VkFormat formats[2] = { desc.format, desc.linearResolve ? SrgbTwin(desc.format) : VK_FORMAT_UNDEFINED };
    VkImageFormatListCreateInfo formatList = { VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO };
    formatList.viewFormatCount = 2;
    formatList.pViewFormats = formats;

    if (formats[1] != VK_FORMAT_UNDEFINED) {
        info.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
        info.pNext = &formatList;
    }

    info.imageType = desc.volume ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    info.format = desc.format;
    info.extent = { desc.width, desc.height, desc.volume ? desc.depth : 1 };
    info.mipLevels = desc.mips;
    info.arrayLayers = image.layers;
    info.samples = desc.samples;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = desc.usage;
    VmaAllocationCreateInfo allocation = {};
    allocation.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    // Drivers compress a large target better in memory of its own.
    const bool dedicated = (desc.usage & TARGET) && desc.width * desc.height >= DEDICATED_PIXELS;
    allocation.flags = dedicated ? VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT : 0;
    allocation.flags |= desc.inUsedBlock ? VMA_ALLOCATION_CREATE_NEVER_ALLOCATE_BIT : 0;
    const auto create = [&] {
        allocation.pool = desc.texture ? this->m_textureMemory : VK_NULL_HANDLE;
        VkResult result = vmaCreateImage(this->m_allocator, &info, &allocation, &image.handle, &image.allocation, nullptr);
        image.inTextureMemory = result == VK_SUCCESS && allocation.pool;

        if (result != VK_SUCCESS && allocation.pool && !desc.inUsedBlock) {
            // Larger than a block, or of a format that needs another kind of memory.
            allocation.pool = VK_NULL_HANDLE;
            result = vmaCreateImage(this->m_allocator, &info, &allocation, &image.handle, &image.allocation, nullptr);
        }

        return result;
    };
    bool wasRefused = false;

    if (desc.inUsedBlock) {
        if (create() != VK_SUCCESS) {
            return Image();
        }
    } else if (!Check(this->Allocate(allocation, true, create, &wasRefused), "vmaCreateImage")) {
        s_targetsOffCard += (desc.usage & TARGET) ? 1 : 0;
        CGxDevice::Log("Vulkan: no image of %ux%u, format %d (%s)", desc.width, desc.height, static_cast<int32_t>(desc.format), desc.name ? desc.name : "?");
        return Image();
    }

    s_targetsOffCard += wasRefused && (desc.usage & TARGET) ? 1 : 0;
    this->Name(VK_OBJECT_TYPE_IMAGE, reinterpret_cast<uint64_t>(image.handle), desc.name);
    VkImageViewCreateInfo view = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    view.image = image.handle;
    view.format = desc.format;
    bool complete = true;

    if (desc.usage & (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT)) {
        view.viewType = desc.volume ? VK_IMAGE_VIEW_TYPE_3D : desc.cube ? VK_IMAGE_VIEW_TYPE_CUBE : image.layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
        view.subresourceRange = { image.aspect & ~static_cast<VkImageAspectFlags>(VK_IMAGE_ASPECT_STENCIL_BIT), 0, image.mips, 0, image.layers };

        // A storage image is written through its view, which may not move the channels.
        if (!(desc.usage & VK_IMAGE_USAGE_STORAGE_BIT)) {
            view.components = SampledChannels(desc.format);
        }

        complete = Check(vkCreateImageView(this->m_device, &view, nullptr, &image.view), "vkCreateImageView");
        view.components = {};
    }

    if (desc.usage & TARGET) {
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;

        for (uint32_t layer = 0; layer < image.layers && complete; layer++) {
            view.subresourceRange = { image.aspect, 0, 1, layer, 1 };
            complete = Check(vkCreateImageView(this->m_device, &view, nullptr, &image.targetViews[layer]), "vkCreateImageView");
        }
    }

    if (formats[1] != VK_FORMAT_UNDEFINED && complete) {
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = formats[1];
        view.subresourceRange = { image.aspect, 0, 1, 0, 1 };
        complete = Check(vkCreateImageView(this->m_device, &view, nullptr, &image.srgbView), "vkCreateImageView");
    }

    if (!complete) {
        this->DestroyImage(image);
    }

    return image;
}

void Context::DestroyImage(Image& image) {
    if (image.view) {
        vkDestroyImageView(this->m_device, image.view, nullptr);
    }

    if (image.srgbView) {
        vkDestroyImageView(this->m_device, image.srgbView, nullptr);
    }

    for (VkImageView view : image.targetViews) {
        if (view) {
            vkDestroyImageView(this->m_device, view, nullptr);
        }
    }

    if (image.handle) {
        vmaDestroyImage(this->m_allocator, image.handle, image.allocation);
    }

    image = Image();
}

VideoMemoryUse Context::VideoMemoryInUse() {
    const uint32_t heap = VideoHeap(this->m_memory);
    VmaBudget budgets[VK_MAX_MEMORY_HEAPS] = {};
    // The allocator asks the driver again at each new number, and otherwise adds up its own allocations.
    vmaSetCurrentFrameIndex(this->m_allocator, ++this->m_budgetNumber);
    vmaGetHeapBudgets(this->m_allocator, budgets);
    const std::string forced = Forced("WOW_VK_BUDGET");
    VideoMemoryUse use = { budgets[heap].usage, forced.empty() ? budgets[heap].budget : strtoull(forced.c_str(), nullptr, 10) << 20, 0, 0, !forced.empty() };

    const auto bytes = [this](VmaPool pool) -> uint64_t {
        VmaStatistics blocks = {};

        if (pool) {
            vmaGetPoolStatistics(this->m_allocator, pool, &blocks);
        }

        return blocks.blockBytes;
    };
    use.textureBlocks = bytes(this->m_textureMemory);
    use.uploadBlocks = bytes(this->m_uploadMemory);

    return use;
}

VkSampleCountFlagBits Context::Samples(uint32_t count) const {
    const VkPhysicalDeviceLimits& limits = this->m_properties.limits;
    const VkSampleCountFlags supported = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts & limits.framebufferStencilSampleCounts;

    for (uint32_t samples = VK_SAMPLE_COUNT_64_BIT; samples > VK_SAMPLE_COUNT_1_BIT; samples >>= 1) {
        if (samples <= count && (supported & samples)) {
            return static_cast<VkSampleCountFlagBits>(samples);
        }
    }

    return VK_SAMPLE_COUNT_1_BIT;
}

VkFormatFeatureFlags Context::ImageFeatures(VkFormat format, const char* name) const {
    VkFormatProperties properties = {};

    if (format != VK_FORMAT_UNDEFINED && Forced("WOW_VK_WITHOUT").find(name) == std::string::npos) {
        vkGetPhysicalDeviceFormatProperties(this->m_physicalDevice, format, &properties);
    }

    return properties.optimalTilingFeatures;
}

void Context::Name(VkObjectType type, uint64_t handle, const char* name) const {
    if (!this->m_messenger || !name) {
        return;
    }

    VkDebugUtilsObjectNameInfoEXT info = { VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT };
    info.objectType = type;
    info.objectHandle = handle;
    info.pObjectName = name;
    vkSetDebugUtilsObjectNameEXT(this->m_device, &info);
}

bool Context::EnumerateAdapters(std::vector<VkPhysicalDeviceProperties>& adapters) {
    adapters.clear();

    if (!LoadLoader()) {
        return false;
    }

    VkApplicationInfo application = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    application.apiVersion = API_VERSION;
    VkInstanceCreateInfo info = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    info.pApplicationInfo = &application;
    VkInstance instance = VK_NULL_HANDLE;

    if (!Check(vkCreateInstance(&info, nullptr, &instance), "vkCreateInstance")) {
        return false;
    }

    // volk's own pointers stay those of the device's instance, should there be one.
    const auto load = [instance](const char* name) { return vkGetInstanceProcAddr(instance, name); };
    const std::vector<Candidate> candidates = Candidates(instance, reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(load("vkEnumeratePhysicalDevices")),
        reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(load("vkGetPhysicalDeviceProperties")),
        reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(load("vkGetPhysicalDeviceMemoryProperties")));

    for (const Candidate& candidate : candidates) {
        adapters.push_back(candidate.properties);
    }

    reinterpret_cast<PFN_vkDestroyInstance>(load("vkDestroyInstance"))(instance, nullptr);
    return !adapters.empty();
}

} // namespace GxVk
