#include <algorithm>
#include <cstdint>
#include <iterator>
#include <new>
#include <vector>
#include <windows.h>
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/vulkan/BendingRendererVulkan.h"
#include "engine/graphics/device/vulkan/BuildingRendererVulkan.h"
#include "engine/graphics/device/vulkan/EdgeSmoothingRendererVulkan.h"
#include "engine/graphics/device/vulkan/FarGroundRendererVulkan.h"
#include "engine/graphics/device/vulkan/FileParticleRendererVulkan.h"
#include "engine/graphics/device/vulkan/ModelRendererVulkan.h"
#include "engine/graphics/device/vulkan/GameFile.h"
#include "engine/graphics/device/vulkan/GroundRendererVulkan.h"
#include "engine/graphics/device/vulkan/Notice.h"
#include "engine/graphics/device/vulkan/PlayerProgramSetup.h"
#include "engine/graphics/device/vulkan/ScreenPassRendererVulkan.h"
#include "engine/graphics/device/vulkan/ScreenFogRendererVulkan.h"
#include "engine/graphics/device/vulkan/SkyRendererVulkan.h"
#include "engine/graphics/device/vulkan/GrassRendererVulkan.h"
#include "engine/graphics/device/vulkan/WaterRendererVulkan.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/platform/OsFile.h"
#include "engine/platform/PreciseSleep.h"
#include "engine/storm/storm.h"

CGxDevice* CreateCGxDeviceVulkan() {
    void* mem = SMemAlloc(sizeof(CGxDeviceVulkan), __FILE__, __LINE__, 0);

    if (!mem) {
        return nullptr;
    }

    return new (mem) CGxDeviceVulkan();
}

CGxDeviceVulkan::CGxDeviceVulkan() : m_translated(std::make_shared<GxVk::TranslatedPrograms>(GxVk::ReadGameFile, GxVk::PLAYER_PROGRAM_FOLDER, GxVk::TranslatedPrograms::Translate(), GxVk::GetPlayerProgramPack())), m_world(std::make_unique<WorldRendererVulkan>(*this)), m_ground(std::make_unique<GroundRendererVulkan>(*this)), m_farGround(std::make_unique<FarGroundRendererVulkan>(*this)), m_buildings(std::make_unique<BuildingRendererVulkan>(*this)), m_screenPasses(std::make_unique<ScreenPassRendererVulkan>(*this)), m_screenFog(std::make_unique<ScreenFogRendererVulkan>(*this)), m_smoothing(std::make_unique<EdgeSmoothingRendererVulkan>(*this)), m_models(std::make_unique<ModelRendererVulkan>(*this)), m_fileParticles(std::make_unique<FileParticleRendererVulkan>(*this)), m_bending(std::make_unique<BendingRendererVulkan>(*this)), m_sky(std::make_unique<SkyRendererVulkan>(*this)), m_grass(std::make_unique<GrassRendererVulkan>(*this)), m_water(std::make_unique<WaterRendererVulkan>(*this)) {
    this->m_caps.m_colorFormat = GxCF_argb;
    this->m_caps.m_buffering = 1;
    this->DeviceCreatePools();
    this->DeviceCreateStreamBufs();
}

CGxDeviceVulkan::~CGxDeviceVulkan() = default;

int32_t CGxDeviceVulkan::DeviceCreate(GxWindowProc windowProc, const CGxFormat& format) {
    this->m_ownhwnd = 1;

    HDC dc = GetDC(nullptr);

    if (GetDeviceGammaRamp(dc, &this->m_systemGammaRamp)) {
        this->m_gammaRamp = this->m_systemGammaRamp;
    }

    ReleaseDC(nullptr, dc);

    if (CGxDevice::DeviceCreate(windowProc, format)) {
        return 1;
    }

    this->DeviceDestroy();
    return 0;
}

int32_t CGxDeviceVulkan::DeviceCreate(void* window, const CGxFormat& format) {
    this->m_ownhwnd = 0;
    this->m_hwnd = static_cast<HWND>(window);
    CGxDevice::DeviceCreate(window, format);

    CGxFormat createFormat = format;

    if (this->ICreateWindow(createFormat) && this->ICreateDevice(createFormat)) {
        return 1;
    }

    this->DeviceDestroy();
    return 0;
}

void CGxDeviceVulkan::DeviceDestroy() {
    CGxDevice::DeviceDestroy();
    GxVk::LogPlayerPrograms(this->m_translated->GetCounts());

    // The desktop gets its display mode back first, whatever happens to the rest.
    if (this->m_windowState) {
        this->ILeaveFullScreen(false);
    }

    this->IDestroyDevice();
    this->IDestroyWindow();
}

int32_t CGxDeviceVulkan::DeviceSetFormat(const CGxFormat& format) {
    CGxDevice::Log("CGxDeviceVulkan::DeviceSetFormat():");
    this->Log(format);

    const bool exists = this->m_createStage == CreateStage_Done;
    CGxFormat createFormat = format;
    this->m_format = format;

    if (exists ? this->IChangeFormat(createFormat) : this->ICreateWindow(createFormat) && this->ICreateDevice(createFormat)) {
        CGxDevice::DeviceSetFormat(createFormat);
        this->ISetWindowFocus(1);
        return 1;
    }

    CGxDevice::Log("CGxDeviceVulkan::DeviceSetFormat(): unable to set format!");

    // A device that exists stays: the next format it is asked for starts from it.
    if (!exists) {
        this->IDestroyDevice();
        this->IDestroyWindow();
    }

    return 0;
}

bool CGxDeviceVulkan::IChangeFormat(CGxFormat& format) {
    const CGxFormat before = this->m_backBufferFormat;

    // The size of the back buffer is the window's, known once the window has been changed. The callbacks for lost
    // textures and render targets are not called: none is lost, and what depends on the window's size reads it each frame.
    this->IUpdateWindow(format);

    if (!this->IUpdateBackBuffer()) {
        return false;
    }

    std::copy(std::begin(format.fixedFunction), std::end(format.fixedFunction), this->m_backBufferFormat.fixedFunction);

    if (!std::equal(std::begin(format.fixedFunction), std::end(format.fixedFunction), before.fixedFunction)) {
        this->ISetCaps(format);
    }

    if (this->m_hwCursor != (format.hwCursor && this->m_caps.m_hwCursor)) {
        this->ICursorDestroy();
        this->ICursorCreate(format);
    }

    return true;
}

bool CGxDeviceVulkan::IUpdateBackBuffer() {
    const CRect& window = this->DeviceDefWindow();
    CGxFormat format = this->m_format;
    format.size.x = static_cast<int32_t>(window.maxX);
    format.size.y = static_cast<int32_t>(window.maxY);

    const bool exists = this->m_createStage >= CreateStage_BackBuffer && this->m_context;

    // A window without a surface keeps the back buffer it had.
    if (exists && (format.size.x <= 0 || format.size.y <= 0)) {
        return true;
    }

    const CGxFormat& made = this->m_backBufferFormat;

    if (exists && format.size.x == made.size.x && format.size.y == made.size.y && format.multisampleCount == made.multisampleCount && format.colorFormat == made.colorFormat && format.depthFormat == made.depthFormat && this->m_isColorWritable == this->m_smoothing->WantsWritablePicture()) {
        return true;
    }

    format.size.x = std::max(format.size.x, 1);
    format.size.y = std::max(format.size.y, 1);

    if (exists) {
        // Retired before the submission: its memory is free for the new one.
        this->IPassEnd();
        this->IDestroyBackBuffer();
        this->m_frames.Finish();
    }

    this->m_backBufferFormat = format;
    this->m_viewportDirty = 1;
    this->m_scissorRectDirty = 1;

    if (!this->ICreateBackBuffer(format)) {
        CGxDevice::Log("CGxDeviceVulkan::IUpdateBackBuffer(): no back buffer of %d x %d, multisample %d", format.size.x, format.size.y, format.multisampleCount);
        this->m_context = 0;
        return false;
    }

    this->m_context = 1;

    if (this->m_createStage >= CreateStage_World) {
        this->m_world->BackBufferChanged();
    }

    // The threads start on the pipelines for it now, not after the first frame.
    this->ISyncPipelines();
    return true;
}

/**
 * Binds what every draw needs to a draws' command buffer that was just opened.
 */
static void OnCommandsBegin(VkCommandBuffer commands, void* param) {
    CGxDeviceVulkan* device = static_cast<CGxDeviceVulkan*>(param);
    device->m_bindless.Bind(commands);

    if (device->m_drawState) {
        device->IStateInvalidate();
    }
}

int32_t CGxDeviceVulkan::ICreateDevice(const CGxFormat& format) {
    if (!this->m_vk.Create()) {
        return 0;
    }

    this->m_createStage = CreateStage_Context;

    if (!this->m_frames.Create(this->m_vk)) {
        return 0;
    }

    this->m_createStage = CreateStage_Frames;

    if (!this->m_bindless.Create(this->m_vk, this->m_frames)) {
        return 0;
    }

    this->m_createStage = CreateStage_Bindless;
    this->m_frames.m_onBegin = OnCommandsBegin;
    this->m_frames.m_onBeginParam = this;

    OsCreateDirectory("Cache", 0);

    if (!this->m_pipelines.Create(this->m_vk, this->m_bindless, "Cache\\VulkanPipelines.bin")) {
        return 0;
    }

    this->m_createStage = CreateStage_Pipelines;

    if (!this->m_swapchain.Create(this->m_vk, this->m_frames, this->m_hwnd)) {
        return 0;
    }

    this->m_createStage = CreateStage_Swapchain;

    // The window gets its last size before the back buffer is made for it.
    this->IEnterFullScreen();

    if (!this->IUpdateBackBuffer()) {
        return 0;
    }

    this->m_createStage = CreateStage_BackBuffer;

    if (!this->ICreateBufferState()) {
        return 0;
    }

    this->m_createStage = CreateStage_BufferState;

    if (!this->ICreateTextureState()) {
        return 0;
    }

    this->m_createStage = CreateStage_TextureState;

    if (!this->ICreateQueryState()) {
        return 0;
    }

    this->m_createStage = CreateStage_QueryState;

    if (!this->ICreateDrawState()) {
        return 0;
    }

    this->m_createStage = CreateStage_DrawState;

    if (!this->m_world->Create()) {
        return 0;
    }

    this->m_ground->Create();
    this->m_farGround->Create();
    this->m_buildings->Create();
    this->m_screenPasses->Create();
    this->m_screenFog->Create();
    this->m_smoothing->Create();
    this->m_models->Create();
    this->m_fileParticles->Create();
    this->m_bending->Create();
    this->m_sky->Create();
    this->m_grass->Create();
    this->m_water->Create();
    this->m_createStage = CreateStage_World;
    this->ISyncPipelines();

    this->ISetCaps(format);
    this->Log(this->m_caps);

    this->IRsForceUpdate();
    this->IRsSync(0);
    this->m_primVertexDirty = 0xFFFFFFFF;
    this->m_primIndexDirty = 0;
    this->InitLights();
    this->ISceneBegin();

    this->ICursorCreate(format);
    this->m_createStage = CreateStage_Done;

    return 1;
}

void CGxDeviceVulkan::IDestroyDevice() {
    const CreateStage stage = this->m_createStage;
    this->m_createStage = CreateStage_None;

    if (stage == CreateStage_None) {
        return;
    }

    if (stage >= CreateStage_BackBuffer) {
        this->IPassEnd();
    }

    if (stage >= CreateStage_Frames) {
        this->m_frames.Finish();
    }

    if (stage >= CreateStage_World) {
        this->m_water->Destroy();
        this->m_grass->Destroy();
        this->m_sky->Destroy();
        this->m_fileParticles->Destroy();
        this->m_bending->Destroy();
        this->m_prepass = {};
        this->m_screenFog->Destroy();
        this->m_screenPasses->Destroy();
        this->m_smoothing->Destroy();
        this->m_models->Destroy();
        this->m_buildings->Destroy();
        this->m_farGround->Destroy();
        this->m_ground->Destroy();
        this->m_world->Destroy();
    }

    if (stage >= CreateStage_DrawState) {
        this->ICursorDestroy();
        this->IReleaseShaders();
        this->IDestroyDrawState();
    }

    if (stage >= CreateStage_QueryState) {
        this->IReleaseQueries();
        this->IDestroyQueryState();
    }

    if (stage >= CreateStage_TextureState) {
        this->IReleaseTextures();
        this->IDestroyTextureState();
    }

    if (stage >= CreateStage_BufferState) {
        this->IReleasePools();
        this->IDestroyBufferState();
    }

    if (stage >= CreateStage_BackBuffer && this->m_context) {
        this->IDestroyBackBuffer();
    }

    this->m_context = 0;

    if (stage >= CreateStage_Swapchain) {
        this->m_swapchain.Destroy();
    }

    if (stage >= CreateStage_Pipelines) {
        this->m_pipelines.Destroy();
    }

    if (stage >= CreateStage_Bindless) {
        this->m_bindless.Destroy();
    }

    if (stage >= CreateStage_Frames) {
        this->m_frames.Destroy();
    }

    this->m_vk.Destroy();
    this->m_emptiedBlock = VK_NULL_HANDLE;
}

void CGxDeviceVulkan::IRestoreDevice() {
    // A game that loses its device over and over is not worth keeping: a draw of its own may be what the GPU hangs on.
    static constexpr uint32_t MAX_LOSSES = 3;
    // Right after a reset, the driver can refuse a device for a while.
    static constexpr uint32_t ATTEMPTS = 10;
    static constexpr uint32_t ATTEMPT_DELAY_MS = 500;

    const uint64_t now = GetTickCount64();
    this->m_losses = now - this->m_lastLoss < 60000 ? this->m_losses + 1 : 1;
    this->m_lastLoss = now;
    CGxDevice::Log("CGxDeviceVulkan::IRestoreDevice(): the device is lost (%u in a row)", this->m_losses);

    // What the game chose its shaders and formats from does not change under it, the overrides of its options included.
    const CGxCaps caps = this->m_caps;
    CGxFormat format = this->m_format;
    std::copy(std::begin(this->m_backBufferFormat.fixedFunction), std::end(this->m_backBufferFormat.fixedFunction), format.fixedFunction);
    bool made = false;

    for (uint32_t i = 0; i < ATTEMPTS && !made && this->m_losses <= MAX_LOSSES; i++) {
        if (i) {
            Sleep(ATTEMPT_DELAY_MS);
        }

        this->IDestroyDevice();
        made = this->ICreateDevice(format) != 0;
    }

    if (!made) {
        CGxDevice::Log("CGxDeviceVulkan::IRestoreDevice(): the device cannot be made again");
        this->ILeaveFullScreen(false);
        ShowWindow(this->m_hwnd, SW_HIDE);
        GxVk::ReportDeviceLost();
        CGxDevice::LogClose();
        // Not exit: the game is running, and its destructors would run under its threads.
        ExitProcess(1);
    }

    this->m_caps = caps;
    // Portraits and shadows are drawn into their textures only when something changes: they are drawn again.
    this->NotifyOnTextureRecreation();
    // A reset of the driver can put the system's ramp back.
    this->IApplyGamma(this->m_windowFocus);
    CGxDevice::Log("CGxDeviceVulkan::IRestoreDevice(): done in %llu ms", static_cast<unsigned long long>(GetTickCount64() - now));
}

void CGxDeviceVulkan::ISetCaps(const CGxFormat& format) {
    const VkPhysicalDeviceLimits& limits = this->m_vk.m_properties.limits;

    // What the shader model 3 cards of the game's time report, and the GPU's own numbers: the game picks its shaders and
    // its render target formats from these.
    this->m_caps.m_numTmus = 8;
    this->m_caps.m_pixelCenterOnEdge = 0;
    this->m_caps.m_texelCenterOnEdge = 1;
    this->m_caps.m_texMaxSize[GxTex_2d] = limits.maxImageDimension2D;
    this->m_caps.m_texMaxSize[GxTex_CubeMap] = limits.maxImageDimensionCube;
    this->m_caps.m_texMaxSize[GxTex_Rectangle] = limits.maxImageDimension2D;
    this->m_caps.m_texMaxSize[GxTex_NonPow2] = limits.maxImageDimension2D;
    this->m_caps.m_maxIndex = limits.maxDrawIndexedIndexValue;
    this->m_caps.m_texFilterTrilinear = 1;
    this->m_caps.m_maxTexAnisotropy = static_cast<uint32_t>(limits.maxSamplerAnisotropy);
    this->m_caps.m_texFilterAnisotropic = this->m_caps.m_maxTexAnisotropy >= 2;
    this->m_caps.m_depthBias = 1;
    this->m_caps.m_numStreams = std::min(limits.maxVertexInputBindings, 16u);
    this->m_caps.m_streamOffset = 0;

    for (uint32_t i = 0; i < GxShTargets_Last; i++) {
        this->m_caps.m_shaderTargets[i] = 0;
        this->m_caps.m_shaderConstants[i] = 0;
    }

    this->m_caps.m_shaderTargets[GxSh_Pixel] = GxShPS_ps_3_0;
    this->m_caps.m_shaderTargets[GxSh_Vertex] = GxShVS_vs_3_0;
    this->m_caps.m_shaderConstants[GxSh_Vertex] = 256;

    if (format.fixedFunction[GxSh_Pixel] != -1 && format.fixedFunction[GxSh_Pixel] <= this->m_caps.m_shaderTargets[GxSh_Pixel]) {
        this->m_caps.m_shaderTargets[GxSh_Pixel] = format.fixedFunction[GxSh_Pixel];
    }

    if (format.fixedFunction[GxSh_Vertex] != -1 && format.fixedFunction[GxSh_Vertex] <= this->m_caps.m_shaderTargets[GxSh_Vertex]) {
        this->m_caps.m_shaderTargets[GxSh_Vertex] = format.fixedFunction[GxSh_Vertex];
    }

    if (this->m_caps.m_shaderTargets[GxSh_Pixel] == GxShPS_ps_3_0 && this->m_caps.m_shaderTargets[GxSh_Vertex] != GxShVS_vs_3_0) {
        this->m_caps.m_shaderTargets[GxSh_Pixel] = GxShPS_ps_2_0;
    }

    this->ISetFormatCaps();

    this->m_caps.m_generateMipMaps = 1;
    this->m_caps.m_colorWrite = 1;
    this->m_caps.m_hwCursor = 1;
    this->m_caps.m_maxClipPlanes = std::min(limits.maxClipDistances, 6u);
    this->m_caps.m_texTarget[GxTex_2d] = 1;
    this->m_caps.m_texTarget[GxTex_CubeMap] = 1;
    this->m_caps.m_texTarget[GxTex_Rectangle] = 0;
    this->m_caps.m_texTarget[GxTex_NonPow2] = 1;
    // Set, it would mean that such textures come with conditions.
    this->m_caps.m_texNonPow2 = 0;
    this->m_caps.m_occlusionQuery = 1;
    this->m_caps.m_pointScaleMax = limits.pointSizeRange[1];
    this->m_caps.m_pointParameters = this->m_caps.m_pointScaleMax > 1.0f;
    this->m_caps.m_pointSprite = this->m_caps.m_pointScaleMax > 1.0f;
    this->m_caps.m_blendFactor = 1;
    this->m_caps.m_shaderAlphaRef = 1;
    this->m_caps.unk_0134 = this->m_caps.m_shaderTargets[GxSh_Pixel] != GxShPS_ps_3_0;
    this->m_caps.unk_0138 = this->m_caps.m_shaderTargets[GxSh_Pixel] != GxShPS_ps_3_0;
}

void CGxDeviceVulkan::DeviceSetGamma(float gamma) {
    CGxDevice::DeviceSetGamma(gamma);
    this->IApplyGamma(this->m_windowFocus);
}

void CGxDeviceVulkan::DeviceSetGamma(const CGxGammaRamp& ramp) {
    CGxDevice::DeviceSetGamma(ramp);
    this->IApplyGamma(this->m_windowFocus);
}

void CGxDeviceVulkan::DeviceOverride(EGxOverride override, uint32_t value) {
    CGxDevice::DeviceOverride(override, value);

    if (override == GxOverride_PixelShader) {
        this->m_caps.m_shaderTargets[GxSh_Pixel] = value;
    } else if (override == GxOverride_TexNonPow2) {
        this->m_caps.m_texNonPow2 = value != 0;
    }
}

void CGxDeviceVulkan::LogCrashInfo(char* buffer, uint32_t size) {
    // Windows gives the display mode back when the process ends, but not the gamma.
    this->IApplyGamma(false);

    if (!this->m_vk.m_instance) {
        return;
    }

    // Called from a crash: no allocation.
    VkPhysicalDevice devices[8];
    uint32_t count = 8;

    if (vkEnumeratePhysicalDevices(this->m_vk.m_instance, &count, devices) < 0) {
        return;
    }

    char line[1024];
    SStrPrintf(line, sizeof(line), "Adapter Count: %d\r\n", count);
    SStrPack(buffer, line, size);

    for (uint32_t i = 0; i < count; i++) {
        VkPhysicalDeviceDriverProperties driver = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
        VkPhysicalDeviceProperties2 properties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
        properties.pNext = &driver;
        vkGetPhysicalDeviceProperties2(devices[i], &properties);

        const VkPhysicalDeviceProperties& adapter = properties.properties;
        SStrPrintf(line, sizeof(line), "\r\nAdapter %d%s:\r\n", i, devices[i] == this->m_vk.m_physicalDevice ? " (primary)" : "");
        SStrPack(buffer, line, size);
        SStrPrintf(line, sizeof(line), "  Driver: %s\r\n", driver.driverName);
        SStrPack(buffer, line, size);
        SStrPrintf(line, sizeof(line), "  Version: %s\r\n", driver.driverInfo);
        SStrPack(buffer, line, size);
        SStrPrintf(line, sizeof(line), "  Description: %s\r\n", adapter.deviceName);
        SStrPack(buffer, line, size);
        SStrPrintf(line, sizeof(line), "  Vulkan: %d.%d.%d\r\n", VK_API_VERSION_MAJOR(adapter.apiVersion), VK_API_VERSION_MINOR(adapter.apiVersion), VK_API_VERSION_PATCH(adapter.apiVersion));
        SStrPack(buffer, line, size);
    }
}

void CGxDeviceVulkan::ISceneBegin() {
    if (this->m_createStage != CreateStage_Done) {
        return;
    }

    // Between two frames: nothing holds a result of the old device.
    if (this->m_frames.Lost()) {
        this->IRestoreDevice();
    }

    if (!this->m_context) {
        this->IUpdateBackBuffer();
    }
}

void CGxDeviceVulkan::ICheckVideoMemory() {
    GxVideoMemory& memory = this->m_videoMemory;
    memory.targetsOffCard = GxVk::Context::TargetsOffCard();
    const uint64_t period = memory.isShort ? 250000000 : 1000000000;
    const uint64_t now = OsGetTimeNs();
    const uint64_t elapsed = now - this->m_videoMemoryCheckedNs;

    if (elapsed < period) {
        return;
    }

    this->m_videoMemoryCheckedNs = now;
    const GxVk::VideoMemoryUse use = this->m_vk.VideoMemoryInUse();
    // Two limits, so that what is given back does not end the shortage that had it given back.
    const bool isShort = use.used > use.budget / 100 * (memory.isShort ? 80 : 90);

    if (isShort != memory.isShort) {
        CGxDevice::Log("Vulkan: video memory is %s: %llu MB in use of the %llu Windows gives", isShort ? "short" : "no longer short", static_cast<unsigned long long>(use.used >> 20),
            static_cast<unsigned long long>(use.budget >> 20));
        memory.isShort = isShort;
    }

    // A device made again has forgotten it.
    this->m_frames.SetShort(isShort);

    memory.used = use.used;
    memory.budget = use.budget;
    memory.textureBlocks = use.textureBlocks + this->m_texturesOutside;
    // The budget of a test is no other program's doing, and its window may never have the focus.
    memory.hasFocus = this->m_windowFocus || use.forced;
    memory.textureBlockSize = this->m_vk.m_textureBlockBytes;
    memory.looks++;
    // A time without frames leaves no texture unused, and a window that is not shown is given frames that draw nothing.
    if (this->m_windowVisible) {
        memory.clock += static_cast<uint32_t>(std::min<uint64_t>(elapsed, 2000000000) / 1000000);
    }

    this->ICheckTextureBlocks();
    this->m_world->MarkTextures(memory.clock);

    if (use.forced) {
        CGxDevice::Log("Vulkan: %u ms, %llu MB in use of %llu, the textures fill %llu of %llu, %llu for uploads", memory.clock, static_cast<unsigned long long>(memory.used >> 20), static_cast<unsigned long long>(memory.budget >> 20),
            static_cast<unsigned long long>(memory.textures >> 20), static_cast<unsigned long long>(memory.textureBlocks >> 20), static_cast<unsigned long long>(use.uploadBlocks >> 20));
    }
}

void CGxDeviceVulkan::ICheckTextureBlocks() {
    const GxVideoMemory& memory = this->m_videoMemory;
    this->m_emptiedBlock = VK_NULL_HANDLE;

    if (!memory.isShort || this->m_textureBlocks.size() < 2) {
        return;
    }

    uint64_t filled = 0;

    for (const TextureBlock& block : this->m_textureBlocks) {
        filled += block.used;
    }

    if (memory.textureBlocks < this->m_texturesOutside + filled + memory.textureBlockSize * 5 / 4) {
        return;
    }

    // The others have to have room for all of it, and some to spare: a texture does not fit in every gap.
    const TextureBlock& least = *std::ranges::min_element(this->m_textureBlocks, {}, &TextureBlock::used);

    if ((this->m_textureBlocks.size() - 1) * memory.textureBlockSize - (filled - least.used) > least.used + least.used / 4) {
        this->m_emptiedBlock = least.memory;
    }
}

void CGxDeviceVulkan::IEmptyTextureBlock() {
    constexpr VkDeviceSize FRAME_BYTES = 4 * 1024 * 1024;

    if (!this->m_emptiedBlock) {
        return;
    }

    const auto block = std::ranges::find(this->m_textureBlocks, this->m_emptiedBlock, &TextureBlock::memory);

    if (block == this->m_textureBlocks.end()) {
        this->m_emptiedBlock = VK_NULL_HANDLE;
        return;
    }

    // A copy: each one that moves leaves the list, which goes with the last of them.
    const std::vector<CGxTex*> textures = block->textures;
    VkDeviceSize moved = 0;

    for (CGxTex* texId : textures) {
        const Texture* texture = static_cast<const Texture*>(texId->m_apiSpecificData);

        if (texture->image.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            continue;
        }

        if (moved >= FRAME_BYTES) {
            return;
        }

        const VkDeviceSize bytes = texture->bytes;

        if (!this->ITexMove(texId)) {
            break;
        }

        moved += bytes;
    }

    this->m_emptiedBlock = VK_NULL_HANDLE;
}

void CGxDeviceVulkan::ITexPlaced(CGxTex* texId) {
    Texture& texture = *static_cast<Texture*>(texId->m_apiSpecificData);

    if (texId->m_flags.m_renderTarget || texId->m_format == GxTex_D24X8) {
        return;
    }

    VmaAllocationInfo place = {};
    vmaGetAllocationInfo(this->m_vk.m_allocator, texture.image.allocation, &place);
    texture.bytes = place.size;
    this->m_videoMemory.textures += place.size;

    if (!texture.image.inTextureMemory) {
        this->m_texturesOutside += place.size;
        return;
    }

    auto block = std::ranges::find(this->m_textureBlocks, place.deviceMemory, &TextureBlock::memory);

    if (block == this->m_textureBlocks.end()) {
        block = this->m_textureBlocks.insert(block, { place.deviceMemory });
    }

    texture.memory = place.deviceMemory;
    texture.place = static_cast<uint32_t>(block->textures.size());
    block->used += place.size;
    block->textures.push_back(texId);
}

void CGxDeviceVulkan::ITexTaken(Texture& texture) {
    this->m_videoMemory.textures -= texture.bytes;

    if (!texture.memory) {
        this->m_texturesOutside -= texture.bytes;
        texture.bytes = 0;
        return;
    }

    const auto block = std::ranges::find(this->m_textureBlocks, texture.memory, &TextureBlock::memory);
    CGxTex* last = block->textures.back();
    static_cast<Texture*>(last->m_apiSpecificData)->place = texture.place;
    block->textures[texture.place] = last;
    block->textures.pop_back();
    block->used -= texture.bytes;
    texture.memory = VK_NULL_HANDLE;
    texture.bytes = 0;

    if (block->textures.empty()) {
        this->m_textureBlocks.erase(block);
    }
}

void CGxDeviceVulkan::ScenePresent() {
    if (this->m_context) {
        this->ICheckVideoMemory();
        this->m_ground->Update();
        this->m_farGround->Update();
        this->m_buildings->Update();
        this->m_screenPasses->Update();
        this->m_screenFog->Update();
        this->m_smoothing->Update();
        this->m_models->Update();
        this->m_fileParticles->Update();
        this->m_bending->Update();
        this->m_grass->Update();
        this->m_water->Update();
        int32_t scrShotClick = this->m_scrShotClick;

        CGxDevice::ScenePresent();
        this->ICursorDraw();

        if (scrShotClick) {
            this->DeviceScreenShot();
        }

        this->IPassEnd();
        this->IEmptyTextureBlock();

        // One frame of lag at most: the GPU has finished the last frame before it is given this one.
        if (this->m_format.fixLag) {
            this->m_frames.Wait(this->m_frames.Current() - 1);
        }

        this->WaitForFPSCap();
        this->m_swapchain.Present(this->IBackBufferSource(), this->m_format.vsync != 0);

        if (this->m_isColorWritable != this->m_smoothing->WantsWritablePicture()) {
            this->IUpdateBackBuffer();
        }
    }

    if (this->m_createStage == CreateStage_Done) {
        this->m_world->EndFrame();
        this->ISyncPipelines();
    }

    this->ISceneBegin();
}

WorldRenderer* CGxDeviceVulkan::World() {
    return this->m_world.get();
}

GroundRenderer* CGxDeviceVulkan::Ground() {
    return this->m_ground.get();
}

FarGroundRenderer* CGxDeviceVulkan::FarGround() {
    return this->m_farGround.get();
}

BuildingRenderer* CGxDeviceVulkan::Buildings() {
    return this->m_buildings.get();
}

ScreenPassRenderer* CGxDeviceVulkan::ScreenPasses() {
    return this->m_screenPasses.get();
}

ScreenFogRenderer* CGxDeviceVulkan::ScreenFog() {
    return this->m_screenFog.get();
}

EdgeSmoothingRenderer* CGxDeviceVulkan::EdgeSmoothing() {
    return this->m_smoothing.get();
}

ModelRenderer* CGxDeviceVulkan::Models() {
    return this->m_models.get();
}

FileParticleRenderer* CGxDeviceVulkan::FileParticles() {
    return this->m_fileParticles.get();
}

BendingRenderer* CGxDeviceVulkan::Bending() {
    return this->m_bending.get();
}

SkyRenderer* CGxDeviceVulkan::Sky() {
    return this->m_sky.get();
}

GrassRenderer* CGxDeviceVulkan::Grass() {
    return this->m_grass.get();
}

WaterRenderer* CGxDeviceVulkan::Water() {
    return this->m_water.get();
}

void CGxDeviceVulkan::WorldFilterSet(EGxTexFilter filter, uint32_t maxAnisotropy) {
    this->m_world->SetTextureFilter(filter, maxAnisotropy);
}

void CGxDeviceVulkan::ShaderCreate(CGxShader** shaders, EGxShTarget target, const char* path, const char* name, uint32_t permutations) {
    CGxDevice::ShaderCreate(shaders, target, path, name, permutations);

    if (permutations == 1 && !shaders[0]->loaded) {
        this->IShaderCreate(shaders[0]);
    }

    this->IPrepareShaders(target, name, permutations);
}

void CGxDeviceVulkan::IShaderCreate(CGxShader* shader) {
    if (shader->target != GxSh_Vertex && shader->target != GxSh_Pixel) {
        return;
    }

    shader->valid = 0;

    if (!this->m_context) {
        return;
    }

    // Its program is translated by the first draw that uses it.
    shader->loaded = 1;
    shader->valid = shader->code.Count() != 0;
}

void CGxDeviceVulkan::ShaderDestroy(CGxShader*& shader) {
    if (shader->refCount == 1) {
        this->IShaderRelease(shader);
        shader->loaded = 0;
    }

    CGxDevice::ShaderDestroy(shader);
}

void CGxDeviceVulkan::IShaderReload(CGxShader* shader, const char* path, const char* name) {
    if (shader->target != GxSh_Vertex && shader->target != GxSh_Pixel) {
        return;
    }

    this->IShaderRelease(shader);
    shader->loaded = 0;
    this->IShaderLoad(&shader, static_cast<EGxShTarget>(shader->target), path, name, 1);
    this->IShaderCreate(shader);
}
