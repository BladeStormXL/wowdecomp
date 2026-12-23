#include <algorithm>
#include <cstdint>
#include <iterator>
#include <new>
#include <vector>
#include <windows.h>
#include "Engine/Source/Gx/CGxDeviceVulkan/CGxDeviceVulkan.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Os/OsFile.h"
#include "Engine/Source/Storm/H/storm.h"

CGxDevice* CreateCGxDeviceVulkan() {
    void* mem = SMemAlloc(sizeof(CGxDeviceVulkan), __FILE__, __LINE__, 0);

    if (!mem) {
        return nullptr;
    }

    return new (mem) CGxDeviceVulkan();
}

CGxDeviceVulkan::CGxDeviceVulkan() {
    this->m_api = GxApi_Vulkan;
    this->m_caps.m_colorFormat = GxCF_argb;
    this->m_caps.m_buffering = 1;
    this->DeviceCreatePools();
    this->DeviceCreateStreamBufs();
}

CGxDeviceVulkan::~CGxDeviceVulkan() {
}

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

    // The desktop gets its display mode back first, whatever happens to the rest.
    if (this->m_windowState) {
        this->ILeaveFullScreen(false);
    }

    this->IDestroyDevice();
    this->IDestroyWindow();
}

void CGxDeviceVulkan::DeviceEvictResources() {
    // Direct3D drops the video memory copy of its managed resources here. There is one copy of each on Vulkan.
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

    if (exists && format.size.x == made.size.x && format.size.y == made.size.y && format.multisampleCount == made.multisampleCount && format.colorFormat == made.colorFormat && format.depthFormat == made.depthFormat) {
        return true;
    }

    format.size.x = std::max(format.size.x, 1);
    format.size.y = std::max(format.size.y, 1);

    if (exists) {
        this->IPassEnd();
        this->m_frames.Finish();
        this->IDestroyBackBuffer();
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

    this->ISetCaps(format);
    this->Log(this->m_caps);

    this->IRsForceUpdate();
    this->IRsSync(0);
    this->m_primVertexDirty = 0xFFFFFFFF;
    this->m_primIndexDirty = 0;
    this->InitLights();
    this->ISceneBegin();

    this->ICursorCreate(format);
    this->ShaderCreate(CGxDevice::s_uiVertexShader, GxSh_Vertex, "Shaders\\Vertex", "UI", 2);
    this->ShaderCreate(&CGxDevice::s_uiPixelShader, GxSh_Pixel, "Shaders\\Pixel", "UI", 1);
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

    if (stage >= CreateStage_DrawState) {
        for (uint32_t i = 0; i < 2; i++) {
            if (CGxDevice::s_uiVertexShader[i]) {
                this->ShaderDestroy(CGxDevice::s_uiVertexShader[i]);
            }
        }

        if (CGxDevice::s_uiPixelShader) {
            this->ShaderDestroy(CGxDevice::s_uiPixelShader);
        }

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

    for (uint32_t i = 0; i < GxTexFormats_Last; i++) {
        this->m_caps.m_texFmt[i] = i != GxTex_Unknown;
        this->m_caps.m_rttFormat[i] = 0;
    }

    this->m_caps.m_rttFormat[GxTex_Argb8888] = 1;
    this->m_caps.m_rttFormat[GxTex_Rgb565] = 1;
    this->m_caps.m_rttFormat[GxTex_Gr1616F] = 1;
    this->m_caps.m_rttFormat[GxTex_R32F] = 1;
    this->m_caps.m_rttFormat[GxTex_D24X8] = 1;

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
    this->m_caps.m_stereoAvailable = 0;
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
    if (!this->m_context && (this->m_createStage != CreateStage_Done || !this->IUpdateBackBuffer())) {
        return;
    }

    this->ShaderConstantsClear();
}

void CGxDeviceVulkan::ScenePresent() {
    if (this->m_context) {
        int32_t scrShotClick = this->m_scrShotClick;

        CGxDevice::ScenePresent();
        this->ICursorDraw();

        if (scrShotClick) {
            this->DeviceScreenShot();
        }

        this->IPassEnd();

        // One frame of lag at most: the GPU has finished the last frame before it is given this one.
        if (this->m_format.fixLag) {
            this->m_frames.Wait(this->m_frames.Current() - 1);
        }

        this->WaitForFPSCap();
        this->m_swapchain.Present(this->IBackBufferSource(), this->m_format.vsync != 0);
    }

    this->ISceneBegin();
}

void CGxDeviceVulkan::ShaderCreate(CGxShader** shaders, EGxShTarget target, const char* path, const char* name, uint32_t permutations) {
    CGxDevice::ShaderCreate(shaders, target, path, name, permutations);

    if (permutations == 1 && !shaders[0]->loaded) {
        this->IShaderCreate(shaders[0]);
    }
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

void CGxDeviceVulkan::StereoSetConvergence(float convergence) {
}

float CGxDeviceVulkan::StereoGetConvergence() {
    return 1.0f;
}

void CGxDeviceVulkan::StereoSetSeparation(float separation) {
}

float CGxDeviceVulkan::StereoGetSeparation() {
    return 25.0f;
}

bool CGxDeviceVulkan::StereoEnabled() {
    return false;
}

void CGxDeviceVulkan::DeviceUnk81(uint32_t a, uint32_t b) {
}

void CGxDeviceVulkan::DeviceUnk82() {
}

void CGxDeviceVulkan::DeviceUnk83(uint32_t a, uint32_t b) {
}
