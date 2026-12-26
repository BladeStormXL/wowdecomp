#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/Context.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/Pipelines.h"
#include "engine/graphics/device/vulkan/Swapchain.h"
#include "engine/graphics/device/shader-translator/Interface.h"

class BendingRendererVulkan;
class BuildingRendererVulkan;
class EdgeSmoothingRendererVulkan;
class ModelRendererVulkan;
class FileParticleRendererVulkan;
class FarGroundRendererVulkan;
class GroundRendererVulkan;
class ScreenPassRendererVulkan;
class ScreenFogRendererVulkan;
class SkyRendererVulkan;
class GrassRendererVulkan;
class WaterRendererVulkan;
class WorldRendererVulkan;

namespace GxVk {

class ScreenPasses;
class TranslatedPrograms;

} // namespace GxVk

/**
 * The client's graphics device on Vulkan 1.3.
 *
 * It draws into its own back buffer (m_color, m_depth), which it copies to the window's image when a frame is presented:
 * the client reads its back buffer, and copies from it, in the middle of a frame.
 *
 * Its code is split by subject: CGxDeviceVulkan.cpp (life cycle, caps, shaders, presentation), Window.cpp, Buffers.cpp,
 * Textures.cpp, Targets.cpp (render targets, passes, copies, read back), Queries.cpp, State.cpp (render states),
 * Fixed.cpp (fixed function), Draw.cpp and WorldRendererVulkan.cpp (the draws of our own programs).
 */
class CGxDeviceVulkan : public CGxDevice {
    public:
    /// What a CGxTex has on the GPU (CGxTex::m_apiSpecificData).
    struct Texture {
        GxVk::Image image;
        /// Its slot in the bindless images.
        uint32_t slot = 0;
        /// Its word for Push::stages with its current flags; 0 when the flags changed since.
        uint32_t stageWord = 0;
        /// The last submission a draw sampled it in, or drew into it. Not told for the draws that name it by its number.
        uint64_t lastUse = 0;
        CGxTex* owner = nullptr;
        /// What its image takes, unless it is a target; the block of TextureBlock it is in, or null, and its place there.
        VkDeviceSize bytes = 0;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        uint32_t place = 0;
        /// Its mips are made from mip 0 each time it changes.
        bool generateMips = false;
    };

    /// Where a buffer's data is for the next draw.
    struct BufferPlace {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceSize offset = 0;
    };

    /// What a CGxBuf has on the GPU (CGxBuf::m_apiSpecific).
    struct BufferData {
        BufferPlace place;
        /// The last submission a draw read it in.
        uint64_t lastUse = 0;
        /// Where the CPU writes it; null when it has to go through a staging copy.
        uint8_t* mapped = nullptr;
        /// The staging memory between a lock and its unlock.
        GxVk::Slice staging;
        /// Its range of a block; null for a buffer of a stream pool.
        struct BufferBlock* block = nullptr;
        VmaVirtualAllocation range = VK_NULL_HANDLE;
        uint32_t capacity = 0;
        uint32_t itemSize = 0;
    };

    /// One attachment of the current pass.
    struct Target {
        GxVk::Image* image = nullptr;
        uint32_t layer = 0;
    };

    /// The targets draws go to, as DeviceSetRenderTarget left them.
    struct Targets {
        Target color;
        Target depth;
        uint32_t width = 0;
        uint32_t height = 0;
        /// The colour target is the back buffer: viewports and scissors count from the bottom.
        bool backBuffer = true;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    };

    /// How far ICreateDevice got: what IDestroyDevice has to destroy.
    enum CreateStage : uint32_t {
        CreateStage_None = 0,
        CreateStage_Context,
        CreateStage_Frames,
        CreateStage_Bindless,
        CreateStage_Pipelines,
        CreateStage_Swapchain,
        CreateStage_BackBuffer,
        CreateStage_BufferState,
        CreateStage_TextureState,
        CreateStage_QueryState,
        CreateStage_DrawState,
        CreateStage_World,
        CreateStage_Done,
    };

    HWND m_hwnd = nullptr;
    ATOM m_hwndClass = 0;
    int32_t m_ownhwnd = 0;
    CreateStage m_createStage = CreateStage_None;
    uint64_t m_videoMemoryCheckedNs = 0;
    /// A block of Context::m_textureMemory, and the textures in it.
    struct TextureBlock {
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkDeviceSize used = 0;
        std::vector<CGxTex*> textures;
    };

    /// Those that have a texture, and the bytes of the textures that are in none.
    std::vector<TextureBlock> m_textureBlocks;
    VkDeviceSize m_texturesOutside = 0;
    /// The block of memory whose textures are being moved to others.
    VkDeviceMemory m_emptiedBlock = VK_NULL_HANDLE;
    /// The device was lost this many times in a row, each less than a minute after the one before.
    uint32_t m_losses = 0;
    uint64_t m_lastLoss = 0;
    /// What the back buffer was made for; its size is the window's.
    CGxFormat m_backBufferFormat;
    /// It was made for EdgeSmoothingRendererVulkan::WantsWritablePicture.
    bool m_isColorWritable = false;

    GxVk::Context m_vk;
    GxVk::Frames m_frames;
    GxVk::Bindless m_bindless;
    GxVk::Pipelines m_pipelines;
    GxVk::Swapchain m_swapchain;

    /// The back buffer; with multisampling, m_resolved is its single sampled copy.
    GxVk::Image m_color;
    GxVk::Image m_depth;
    GxVk::Image m_resolved;
    Targets m_targets;
    /// Rendering is open on the draws' command buffer.
    bool m_inPass = false;
    /// DeviceSetDepthSlopeBias.
    float m_depthSlopeBias = 0.0f;
    /**
     * The prepass of the passes over the screen. While it is open IPassBegin opens a rendering into its two pictures, with the depth of
     * the targets or one of its own, in place of the pass of the targets.
     */
    struct Prepass {
        GxVk::ScreenPasses* passes = nullptr;
        /// Its pictures were cleared: a rendering that is opened again keeps what was drawn.
        bool begun = false;
    };
    Prepass m_prepass;
    /// Ends the pass of the targets, whose clears are done. Until IPrepassClose the draws go into the prepass.
    void IPrepassOpen(GxVk::ScreenPasses& passes);
    /// The pictures of the prepass can be read. The next draw opens the pass of the targets again.
    void IPrepassClose();
    /// What the pipelines of the prepass are made for, with the targets of now.
    GxVk::TargetFormats IPrepassFormats(const GxVk::ScreenPasses& passes) const;
    /// Not null: IPassBegin gives the pass of the targets the distance along the view of these passes as its second picture.
    GxVk::ScreenPasses* m_depthBeside = nullptr;
    /// Until IDepthBesideClose what is drawn writes the distance along the view too, over what the prepass left there: with pipelines that
    /// have its format as their second one. The targets have the size of the passes and one sample.
    void IDepthBesideOpen(GxVk::ScreenPasses& passes);
    void IDepthBesideClose();

    CGxDeviceVulkan();
    ~CGxDeviceVulkan() override;

    // CGxDeviceVulkan.cpp
    int32_t DeviceCreate(GxWindowProc windowProc, const CGxFormat& format) override;
    int32_t DeviceCreate(void* window, const CGxFormat& format) override;
    void DeviceDestroy() override;
    int32_t DeviceSetFormat(const CGxFormat& format) override;
    void DeviceSetGamma(float gamma) override;
    void DeviceSetGamma(const CGxGammaRamp& ramp) override;
    void DeviceOverride(EGxOverride override, uint32_t value) override;
    void LogCrashInfo(char* buffer, uint32_t size) override;
    void ScenePresent() override;
    void ShaderCreate(CGxShader** shaders, EGxShTarget target, const char* path, const char* name, uint32_t permutations) override;
    void ShaderDestroy(CGxShader*& shader) override;
    void IShaderReload(CGxShader* shader, const char* path, const char* name) override;
    void IShaderCreate(CGxShader* shader) override;
    int32_t ICreateDevice(const CGxFormat& format);
    void IDestroyDevice();
    /**
     * Makes a lost device again, on the same window, and has the game fill its textures, buffers and render targets again.
     * When it cannot be done, tells the player and ends the client.
     */
    void IRestoreDevice();
    void ISetCaps(const CGxFormat& format);
    /** The formats of ISetCaps, as the GPU has them. */
    void ISetFormatCaps();
    void ISceneBegin();
    /**
     * Once a second, and more often while it is short, compares the video memory in use with what Windows lets the client have
     * (m_videoMemory).
     */
    void ICheckVideoMemory();
    /**
     * Chooses a block of memory to empty when the textures leave more than a block's worth unused while memory is short.
     */
    void ICheckTextureBlocks();
    /**
     * Moves textures out of the block being emptied, a few MB for each frame. It goes back to the driver with the last one.
     */
    void IEmptyTextureBlock();
    /**
     * Changes the format of a device that exists: the window and the back buffer follow, everything else stays.
     */
    bool IChangeFormat(CGxFormat& format);
    /**
     * Makes the back buffer again when the window's size or the format asks for another one.
     *
     * @return false when there is none: the device has no context until one is made
     */
    bool IUpdateBackBuffer();

    // Window.cpp
    void* DeviceWindow() override;
    int32_t DeviceWM(EGxWM wm, uintptr_t param1, uintptr_t param2) override;
    void CapsWindowSize(CRect& dst) override;
    void CapsWindowSizeInScreenCoords(CRect& dst) override;
    void ICursorCreate(const CGxFormat& format) override;
    void ICursorDestroy() override;
    void ICursorDraw() override;
    void CursorSetVisible(BOOL visible) override;
    void CursorUnlock(uint32_t x, uint32_t y) override;
    int32_t ICreateWindow(CGxFormat& format);
    void IDestroyWindow();
    void ISetWindowFocus(int32_t focus);
    /**
     * Gives the window the style, the place and the size of another format.
     */
    void IUpdateWindow(CGxFormat& format);
    /**
     * Full screen: sets the display mode of the format when it is not the desktop's, and covers the monitor.
     */
    void IEnterFullScreen();
    /**
     * Gives the desktop its display mode, its gamma and its pointer back.
     *
     * @param minimize  minimize the window when it was at another resolution than the desktop's
     */
    void ILeaveFullScreen(bool minimize);
    /// Sets m_gammaRamp on the monitor in full screen, or the system's ramp back.
    void IApplyGamma(bool enable);
    /// Shows the hardware cursor now when the pointer is over the window.
    void ICursorShow();
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

    // Buffers.cpp
    void PoolSizeSet(CGxPool* pool, uint32_t size) override;
    void PoolDestroy(CGxPool* pool) override;
    void BufDestroy(CGxBuf*& buf) override;
    char* BufLock(CGxBuf* buf) override;
    int32_t BufUnlock(CGxBuf* buf, uint32_t size) override;
    void BufData(CGxBuf* buf, const void* data, uint32_t size, uint32_t offset) override;
    /**
     * Where the data of a buffer is for a draw recorded now, and marks it used by the current submission.
     *
     * The offset is a multiple of the buffer's item size.
     *
     * @return a null buffer when nothing was ever written to it: there is nothing to draw
     */
    BufferPlace IBufPlace(CGxBuf* buf) {
        BufferData* data = static_cast<BufferData*>(buf->m_apiSpecific);

        if (!data) {
            return {};
        }

        data->lastUse = this->m_frames.Current();
        return data->place;
    }
    void IReleasePools();
    char* IBufLock(CGxBuf* buf);
    void IBufUnlock(CGxBuf* buf, uint32_t size);
    char* IBufLockStream(CGxBuf* buf);
    bool IBufAllocate(CGxBuf* buf);
    void IBufFree(BufferData* data);
    void IPoolRelease(CGxPool* pool);

    // Textures.cpp
    void ITexMarkAsUpdated(CGxTex* texId) override;
    void ITexChanged(CGxTex* texId) override;
    void DeviceSetBaseMipLevel(uint32_t baseMipLevel) override;
    void TexDestroy(CGxTex* texId) override;
    void TexSetCacheSize(uint32_t size) override;
    bool TexSetDroppedLevels(CGxTex* texId, uint32_t dropped) override;
    uint32_t TexIdleTime(const CGxTex* texId) override;
    /**
     * The texture of a CGxTex, created and filled when it has to be, and ready to be sampled by a draw recorded now.
     */
    Texture* ITexture(CGxTex* texId);
    /**
     * The word of Push::stages of a texture for a draw recorded now. Its slot is 0 for null and for a texture that has
     * nothing to sample.
     */
    uint32_t ITexStageWord(CGxTex* texId);
    /// The slot of the sampler of a filter of the game, made the first time.
    uint32_t ISampler(EGxTexFilter filter, bool wrapU, bool wrapV, uint32_t maxAnisotropy, bool compare);
    void IReleaseTextures();
    void ITexCreate(CGxTex* texId);
    /**
     * Creates a texture's image when it has none.
     *
     * @return its data, or null when it could not be created
     */
    Texture* ITexReady(CGxTex* texId);
    /**
     * @return false when there was no memory for a part of the texels
     */
    bool ITexUpload(CGxTex* texId);
    void ITexRelease(CGxTex* texId);
    /**
     * A texture has got an image: counts what it takes (GxVideoMemory::textures), in the block it is in.
     */
    void ITexPlaced(CGxTex* texId);
    /**
     * Its image is about to go.
     */
    void ITexTaken(Texture& texture);
    /**
     * Gives a texture another image, with texels, in place of the one it has. The draws already recorded keep the old one.
     */
    void ITexReplaceImage(CGxTex* texId, const GxVk::Image& image);
    /**
     * Moves a texture to another block of memory that is in use already.
     *
     * @return false when none has room for it
     */
    bool ITexMove(CGxTex* texId);
    /**
     * Records the copy of the last levels of a texture, as many as the image has, into it, and gives it to the texture. It comes after
     * the draws recorded so far, as the texels of the texture may.
     */
    void ITexCopyInto(CGxTex* texId, GxVk::Image& image);
    void ITexForceRecreation();
    /**
     * Has the stages a texture is bound to ask for its word again: it got another one, or it became a target or stopped
     * being one.
     */
    void ITexRebind(CGxTex* texId);
    /**
     * Makes the mips of an image from its mip 0 when it wants them, and leaves it ready to be sampled.
     */
    void ITexFinish(VkCommandBuffer commands, Texture& texture);
    /**
     * Fills an image with zeros, or with the farthest depth.
     */
    static void IImageClear(VkCommandBuffer commands, GxVk::Image& image);

    // Targets.cpp
    void DeviceSetRenderTarget(EGxBuffer buffer, CGxTex* gxTex, uint32_t plane) override;
    void DeviceSaveDepthSurface() override;
    void DeviceRestoreDepthSurface() override;
    void DeviceResolveDepthBuffer(CGxTex* texture) override;
    void DeviceCopyTex(CGxTex* source, uint32_t sourcePlane, CGxTex* dest, uint32_t destPlane) override;
    void DeviceCopyDepth(CGxTex* source, CGxTex* dest, const DepthCopy* copies, uint32_t count) override;
    void DeviceSetDepthSlopeBias(float texels) override;
    int32_t TexCopy(CGxTex* dest, const C2iVector& destPos, const C2iVector& sourcePos, const C2iVector& size, uint32_t level, uint32_t plane) override;
    int32_t TexStretch(CGxTex* dest, const CiRect* destRect, const CiRect* sourceRect, uint32_t level, uint32_t face) override;
    void DeviceReadPixels(CiRect& rect, TSGrowableArray<CImVector>& pixels) override;
    void DeviceReadDepths(CiRect& rect, TSGrowableArray<float>& depths) override;
    void SceneClear(uint32_t mask, CImVector color) override;
    bool ICreateBackBuffer(const CGxFormat& format);
    void IDestroyBackBuffer();
    /**
     * Opens rendering on the current targets when it is not. State set on the command buffer stays.
     */
    void IPassBegin();
    /**
     * Closes rendering: before a copy, a barrier or a change of target.
     */
    void IPassEnd();
    /**
     * The back buffer with one sample, resolved when it has several, outside a pass and ready to be copied from.
     */
    GxVk::Image& IBackBufferSource();
    /**
     * The texture an image belongs to; null for the device's own images.
     */
    Texture* ITargetTexture(GxVk::Image* image);
    bool ITargetIsCurrent(const GxVk::Image& image) const;
    void ITargetsSet(const Targets& targets);
    /**
     * Sets the targets from the textures the game asked for (m_textureTarget).
     */
    void ITargetsUpdate();
    /**
     * Forgets a texture that goes away while it is a target.
     */
    void ITargetForget(CGxTex* texId);
    bool ITargetDepthReserve(uint32_t width, uint32_t height);
    int32_t ICopyToTexture(GxVk::Image& source, const VkRect2D& sourceRect, Texture& dest, const VkRect2D& destRect, uint32_t level, uint32_t layer, uint32_t sourceLayer);

    // Queries.cpp
    void QueryCreate(CGxQuery*& query, EGxQueryType type) override;
    void QueryDestroy(CGxQuery*& query) override;
    bool QueryBegin(CGxQuery* query) override;
    bool QueryEnd(CGxQuery* query) override;
    bool QueryGetParam(CGxQuery* query, EGxQueryParam param, uint32_t& data) override;
    bool QueryGetData(CGxQuery* query, uint32_t& data) override;
    void IReleaseQueries();
    /// Around the end and the start of rendering, for a query under way.
    void IQueryPassEnd();
    void IQueryPassBegin();

    // State.cpp
    void IRsSendToHw(EGxRenderState which) override;
    void XformSetProjection(const C44Matrix& matrix) override;
    void XformSetView(const C44Matrix& matrix) override;
    /**
     * Forgets what the command buffer has bound: a new one was opened, so every dynamic state is set again.
     */
    void IStateInvalidate();
    /**
     * Lets go of what a shader's first draw made of its code (CGxShader::apiSpecific), before the code changes or goes.
     */
    void IShaderRelease(CGxShader* shader);
    void IReleaseShaders();
    /**
     * Has the permutations of a name that was just loaded prepared, as far as those of other names were drawn.
     */
    void IPrepareShaders(EGxShTarget target, const char* name, uint32_t permutations);
    /**
     * Between two frames: takes the pipelines the threads made, and tells them what the back buffer is.
     */
    void ISyncPipelines();
    /**
     * Records everything the next draw needs. False when it cannot be drawn (a refused program or pipeline).
     */
    bool IStateSync(EGxPrim primType, bool indexed);
    void ISetTexGen(uint32_t tmu, int32_t texGen);
    void ISyncTargets();
    void ISyncArea();
    void ISyncViewport(VkCommandBuffer commands);
    void ISyncPrograms();
    void ISyncLayout();
    void ISyncTextures();
    bool ISyncRegisters(uint32_t stage, uint32_t rows);
    bool ISyncBoneRegisters();
    bool ISyncVertexBuffers(VkCommandBuffer commands);
    void ISyncDynamicStates(VkCommandBuffer commands, VkPrimitiveTopology topology);
    VkViewport IViewport();
    VkRect2D IScissor();

    // Fixed.cpp
    void ISyncFixedTransforms();
    /**
     * Finds the fixed function programs of the draw and puts them in the pipeline's description.
     */
    void ISyncFixedPrograms();
    bool ISyncFixedVertex();
    bool ISyncFixedPixel();

    // Draw.cpp
    void Draw(CGxBatch* batch, int32_t count) override;
    bool PlaceBones(GxBonePlace& place, const C44Matrix* bones, uint32_t count) override;
    void PlaceBonesEarly(GxBonePlace& place, const C44Matrix* bones, uint32_t count) override;
    void DrawBones(CGxBatch* batch, const uint32_t* firstBones, uint32_t instances) override;
    WorldRenderer* World() override;
    GroundRenderer* Ground() override;
    FarGroundRenderer* FarGround() override;
    BuildingRenderer* Buildings() override;
    ScreenPassRenderer* ScreenPasses() override;
    ScreenFogRenderer* ScreenFog() override;
    EdgeSmoothingRenderer* EdgeSmoothing() override;
    ModelRenderer* Models() override;
    FileParticleRenderer* FileParticles() override;
    BendingRenderer* Bending() override;
    SkyRenderer* Sky() override;
    GrassRenderer* Grass() override;
    WaterRenderer* Water() override;
    void WorldFilterSet(EGxTexFilter filter, uint32_t maxAnisotropy) override;

    /// The state of each subject's file, private to it.
    struct WindowState;
    struct BufferState;
    struct TextureState;
    struct TargetState;
    struct QueryState;
    struct DrawState;

    /**
     * The programs the game loads as the numbered permutations of a name. Names with as many permutations number them the same
     * way (lights, fog, shadows): what is drawn with one of them will be with the others.
     */
    struct ProgramKinds {
        struct Use {
            uint32_t permutations;
            uint32_t permutation;
            uint32_t variant;

            bool operator==(const Use&) const = default;
        };

        /// The names, with their number of permutations: the game loads each once, whatever becomes of the GPU's device.
        std::vector<std::pair<std::string, uint32_t>> names;
        /// What was drawn with this device, whatever the name.
        std::vector<Use> uses;
    };

    /// The pixel programs, then the vertex programs.
    ProgramKinds m_programKinds[2];
    WindowState* m_windowState = nullptr;
    BufferState* m_bufferState = nullptr;
    TextureState* m_textureState = nullptr;
    TargetState* m_targetState = nullptr;
    QueryState* m_queryState = nullptr;
    DrawState* m_drawState = nullptr;
    /// They outlive the GPU's device. Those of the player's files, for all that is drawn with them.
    std::shared_ptr<GxVk::TranslatedPrograms> m_translated;
    std::unique_ptr<WorldRendererVulkan> m_world;
    std::unique_ptr<GroundRendererVulkan> m_ground;
    std::unique_ptr<FarGroundRendererVulkan> m_farGround;
    std::unique_ptr<BuildingRendererVulkan> m_buildings;
    std::unique_ptr<ScreenPassRendererVulkan> m_screenPasses;
    std::unique_ptr<ScreenFogRendererVulkan> m_screenFog;
    std::unique_ptr<EdgeSmoothingRendererVulkan> m_smoothing;
    std::unique_ptr<ModelRendererVulkan> m_models;
    std::unique_ptr<FileParticleRendererVulkan> m_fileParticles;
    std::unique_ptr<BendingRendererVulkan> m_bending;
    std::unique_ptr<SkyRendererVulkan> m_sky;
    std::unique_ptr<GrassRendererVulkan> m_grass;
    std::unique_ptr<WaterRendererVulkan> m_water;

    // Each subject's state is made after the device exists and destroyed before it goes, GPU idle.
    bool ICreateBufferState();
    void IDestroyBufferState();
    bool ICreateTextureState();
    void IDestroyTextureState();
    bool ICreateQueryState();
    void IDestroyQueryState();
    bool ICreateDrawState();
    void IDestroyDrawState();
};

CGxDevice* CreateCGxDeviceVulkan();
