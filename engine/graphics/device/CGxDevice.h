#pragma once

#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/gpu-resources/CGxShader.h"
#include "engine/graphics/device/EmergencyMem.h"
#include "engine/graphics/device/gpu-resources/Types.h"
#include "engine/graphics/device/CGxFormat.h"
#include "engine/graphics/device/CGxGammaRamp.h"
#include "engine/graphics/device/CGxLight.h"
#include "engine/graphics/device/CGxMatrixStack.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"
#include "engine/storm/Types.h"
#include "engine/math/C2iVector.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/c4vector.h"
#include "engine/math/geometry/CBoundingBox.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CiRect.h"
#include "engine/math/geometry/CRect.h"

struct CGxAppRenderState;
struct CGxBuf;
struct CGxPool;
struct tagRECT;
class CGxQuery;
class CGxStateBom;
class CGxTex;
class CImVector;
class BuildingRenderer;
class ModelRenderer;
class BendingRenderer;
class FileParticleRenderer;
class FarGroundRenderer;
class GroundRenderer;
class ScreenPassRenderer;
class ScreenFogRenderer;
class EdgeSmoothingRenderer;
class SkyRenderer;
class GrassRenderer;
class WaterRenderer;
class WorldRenderer;

class ShadowConstants {
    public:
    float constants[256 * 4];
    uint32_t dirtyMax;
    uint32_t dirtyMin;
};

class CGxStateBom {
    public:
    union {
        int32_t i[3];
        uint32_t u[3];
        float f[3];
        void* p;
    } m_data;
    int32_t m_filler;
};

struct CGxPushedRenderState {
    EGxRenderState mWhich;
    CGxStateBom mValue;
    uint32_t mStackDepth;
};

struct CGxAppRenderState {
    CGxStateBom mValue;
    uint32_t mStackDepth;
    BOOL mDirty;
};

using GxDeviceCallback = void (__fastcall*)();

/**
 * How much video memory is in use, looked at once a second, and more often while it is short.
 */
struct GxVideoMemory {
    uint64_t used = 0;
    /// What the system lets the client have.
    uint64_t budget = 0;
    /// The part of what is used that is the memory of the textures, blocks of it for the most part, and what the textures fill of that.
    uint64_t textureBlocks = 0;
    uint64_t textures = 0;
    uint64_t textureBlockSize = 0;
    /// How many textures lack levels, as it is now.
    uint32_t lacking = 0;
    /// How many times it was looked at.
    uint32_t looks = 0;
    /// The milliseconds during which frames were made, at the last look.
    uint32_t clock = 0;
    /// How many targets the memory of the card did not take, since the client started.
    uint32_t targetsOffCard = 0;
    /// There is little left: what the picture does without is not kept.
    bool isShort = false;
    /// The window has the focus: without it the budget may be low for as long as another program is in front.
    bool hasFocus = false;
};

class CGxDevice {
    public:
    struct TextureTarget {
        CGxTex* m_texture;
        uint32_t m_plane;
        void* m_apiSpecific;
    };

    /// A rectangle of DeviceCopyDepth, in texels.
    struct DepthCopy {
        int32_t sourceX;
        int32_t sourceY;
        int32_t destX;
        int32_t destY;
        uint32_t width;
        uint32_t height;
    };

    private:
    TSGrowableArray<CGxPushedRenderState> m_pushedStates;
    TSGrowableArray<uint32_t> m_stackOffsets;

    public:
    TSGrowableArray<EGxRenderState> m_dirtyStates;
    EGxPrim m_primType;
    BOOL m_indexLocked;
    int32_t m_vertexLocked;
    BOOL m_inBeginEnd;
    C3Vector m_primVertex;
    C2Vector m_primTexCoord [8];
    C3Vector m_primNormal;
    CImVector m_primColor;
    TSGrowableArray<C3Vector> m_primVertexArray;
    TSGrowableArray<C2Vector> m_primTexCoordArray [8];
    TSGrowableArray<C3Vector> m_primNormalArray;
    TSGrowableArray<CImVector> m_primColorArray;
    TSGrowableArray<uint16_t> m_primIndexArray;
    uint32_t m_primMask;
    CRect m_defWindowRect;
    CRect m_curWindowRect;
    TSGrowableArray<GxDeviceCallback> m_textureRecreationCallbacks;
    CGxFormat m_format;
    CGxCaps m_caps;
    uint32_t m_baseMipLevel;
    CGxGammaRamp m_gammaRamp;
    CGxGammaRamp m_systemGammaRamp;
    GxWindowProc m_windowProc;
    int32_t m_context;
    int32_t m_intF5C;
    int32_t m_windowVisible;
    int32_t m_windowFocus;
    int32_t m_frameCount;
    int32_t m_viewportDirty;
    CBoundingBox m_viewport;
    C44Matrix m_projection;
    C44Matrix m_projNative;
    CGxMatrixStack m_xforms [GxXforms_Last];
    CGxMatrixStack m_texGen [8];
    uint32_t m_clipPlaneMask;
    C4Plane m_clipPlane [6];
    int32_t m_scissorRectDirty;
    CRect m_scissorRect;
    CGxApiLight m_lights [4];
    TSHashTable<CGxShader, HASHKEY_STRI> m_shaderList [6];
    uint32_t m_appMasterEnables;
    uint32_t m_hwMasterEnables;
    TSList<CGxPool> m_poolList;
    TSList<CGxBuf> m_bufList;
    CGxBuf* m_bufLocked [2];
    CGxPool* m_vertexPool;
    CGxPool* m_indexPool;
    CGxBuf* m_streamBufs [2];
    CGxVertexAttrib m_primVertexFormatAttrib [14];
    CGxBuf* m_primVertexFormatBuf [14];
    uint32_t m_primVertexMask;
    uint32_t m_primVertexDirty;
    EGxVertexBufferFormat m_primVertexFormat;
    CGxBuf* m_primVertexBuf;
    uint32_t m_primVertexSize;
    CGxBuf* m_primIndexBuf;
    int32_t m_primIndexDirty;
    EmergencyMem m_emergencyMem [2];
    TSFixedArray<CGxAppRenderState> m_appRenderStates;
    TSFixedArray<CGxStateBom> m_hwRenderStates;
    TSExplicitList<CGxTex, offsetof(CGxTex, m_link)> m_textures;
    CGxDevice::TextureTarget m_textureTarget [2];
    TSExplicitList<CGxQuery, offsetof(CGxQuery, m_link)> m_queryList;
    int32_t m_scrShotClick;
    uint32_t m_scrShotWidth;
    uint32_t m_scrShotHeight;
    TSGrowableArray<CImVector> m_scrShotPixels;
    int32_t m_cursorVisible;
    int32_t m_hwCursor;
    uint32_t m_cursorHotspotX;
    uint32_t m_cursorHotspotY;
    uint32_t m_cursor [1024];
    CGxTex* m_cursorTexture;
    float m_cursorDepth;
    GxVideoMemory m_videoMemory;

    protected:
    virtual void ITexMarkAsUpdated(CGxTex* texId);
    /// A texture with a number (CGxTex::m_number) is to be updated.
    virtual void ITexChanged(CGxTex* texId);
    public:
    virtual void IRsSendToHw(EGxRenderState which) = 0;
    virtual void ICursorCreate(const CGxFormat& format);
    virtual void ICursorDestroy();
    virtual void ICursorDraw();
    virtual void NotifyOnTextureRecreation();
    virtual ~CGxDevice();
    virtual int32_t DeviceCreate(GxWindowProc windowProc, const CGxFormat& format);
    virtual int32_t DeviceCreate(void* window, const CGxFormat& format);
    virtual void DeviceDestroy();
    virtual int32_t DeviceSetFormat(const CGxFormat& format);
    virtual void DeviceSetBaseMipLevel(uint32_t baseMipLevel);
    virtual void DeviceSetGamma(float gamma);
    virtual void DeviceSetGamma(const CGxGammaRamp& ramp);
    virtual void* DeviceWindow() = 0;
    virtual void DeviceTakeScreenShot();
    virtual void DeviceReadScreenShot(uint32_t& w, uint32_t& h, const CImVector*& pixels);
    virtual void DeviceReadPixels(CiRect& rect, TSGrowableArray<CImVector>& pixels) = 0;
    virtual void DeviceReadDepths(CiRect& rect, TSGrowableArray<float>& depths) = 0;
    virtual int32_t DeviceWM(EGxWM wm, uintptr_t param1, uintptr_t param2) = 0;
    virtual void DeviceSetRenderTarget(EGxBuffer buffer, CGxTex* gxTex, uint32_t plane);
    virtual void DeviceSaveDepthSurface();
    virtual void DeviceRestoreDepthSurface();
    virtual void DeviceResolveDepthBuffer(CGxTex* texture);
    virtual void DeviceCopyTex(CGxTex* source, uint32_t sourcePlane, CGxTex* dest, uint32_t destPlane);
    /**
     * Copies rectangles of a depth texture into another one of the same format, texel for texel. Neither may be a render
     * target.
     */
    virtual void DeviceCopyDepth(CGxTex* source, CGxTex* dest, const DepthCopy* copies, uint32_t count);
    /**
     * The depth bias by slope of the draws from now on, for the draws into a shadow map: what is added to a depth, times how
     * much the depth changes from one texel of the target to the next. 0 for none, which every other draw wants.
     */
    virtual void DeviceSetDepthSlopeBias(float texels);
    virtual void DeviceOverride(EGxOverride override, uint32_t value);
    virtual void AddTextureRecreationCallback(GxDeviceCallback callback);
    virtual void RemoveTextureRecreationCallback(GxDeviceCallback callback);
    virtual void CapsWindowSize(CRect& dst) = 0;
    virtual void CapsWindowSizeInScreenCoords(CRect& dst) = 0;
    virtual void LogCrashInfo(char* buffer, uint32_t size);
    virtual void ScenePresent();
    virtual void SceneClear(uint32_t mask, CImVector color);
    virtual void XformSetProjection(const C44Matrix& matrix);
    virtual void XformSetView(const C44Matrix& matrix);
    virtual void Draw(CGxBatch* batch, int32_t count);
    /**
     * Copies a model's bones for the GPU, unless their place is still good, and gives their place. A place is good until the
     * bones change, which the model says, and at most until the end of the frame, whatever is submitted in between. The number
     * of its first bone stays good until then for the draws and the records that have it, even once the bones have changed.
     *
     * @return false when there is no memory for them
     */
    virtual bool PlaceBones(GxBonePlace& place, const C44Matrix* bones, uint32_t count);
    /**
     * Copies the bones of a model whose place is no longer good, before the draw asks for them. The jobs that animate the
     * models call it, several at once, while nothing else uses the device. Without room it does nothing: PlaceBones makes
     * some.
     */
    virtual void PlaceBonesEarly(GxBonePlace& place, const C44Matrix* bones, uint32_t count);
    /**
     * Draws an indexed batch once for each of several models, in their order. The vertex program finds the bones of each
     * where they were placed, instead of in c31 and above; a vertex names a bone by its number in the model.
     *
     * @param firstBones  for each model, the number of the bone the program takes for bone 0: GxBonePlace::first, or a later
     *                    one for a program that reads one bone without an index
     */
    virtual void DrawBones(CGxBatch* batch, const uint32_t* firstBones, uint32_t instances);
    /**
     * What draws the world with our own programs (WorldRenderer.h), in the frames of this device. It is there as long as the
     * device object. Null when the device has none.
     */
    virtual WorldRenderer* World();
    /// What draws the ground of the newer maps (GroundRenderer.h), as World.
    virtual GroundRenderer* Ground();
    /// What draws that ground from far (FarGroundRenderer.h), as World.
    virtual FarGroundRenderer* FarGround();
    /// What draws the newer buildings with the programs of the player's files (BuildingRenderer.h), as World.
    virtual BuildingRenderer* Buildings();
    /// What draws the passes over the screen that these programs read (ScreenPassRenderer.h), as World.
    virtual ScreenPassRenderer* ScreenPasses();
    /// What draws the lit fog with the programs of the player's files (ScreenFogRenderer.h), as World.
    virtual ScreenFogRenderer* ScreenFog();
    /// What smooths the edges of the back buffer with these programs (EdgeSmoothingRenderer.h), as World.
    virtual EdgeSmoothingRenderer* EdgeSmoothing();
    /// What draws the newer models with the programs of the player's files (ModelRenderer.h), as World.
    virtual ModelRenderer* Models();
    /// What draws the particles of the newer models with the programs of the player's files (FileParticleRenderer.h), as World.
    virtual FileParticleRenderer* FileParticles();
    /// What bends the picture of the world behind the particles that ask for it (BendingRenderer.h), as World.
    virtual BendingRenderer* Bending();
    /// What draws the sky with the programs of the player's files (SkyRenderer.h), as World.
    virtual SkyRenderer* Sky();
    /// What draws the plants of the ground with the programs of the player's files (GrassRenderer.h), as World.
    virtual GrassRenderer* Grass();
    /// What draws the water with the programs of the player's files (WaterRenderer.h), as World.
    virtual WaterRenderer* Water();
    /**
     * How the textures of the world are sampled where our own programs draw them: the player's setting, in place of the flags
     * each texture was made with.
     */
    virtual void WorldFilterSet(EGxTexFilter filter, uint32_t maxAnisotropy);
    virtual void PrimBegin(EGxPrim primType);
    virtual void PrimDrawElements();
    virtual void PrimVertex(const C3Vector& v);
    virtual void PrimTexCoord(uint32_t tmu, const C2Vector& t);
    virtual void PrimNormal(const C3Vector& n);
    virtual void PrimColor(const CImVector& c);
    virtual void PrimPointSize(float s);
    virtual void PrimLineWidth(float w);
    virtual void MasterEnableSet(EGxMasterEnables state, BOOL enable);
    virtual void PoolSizeSet(CGxPool* pool, uint32_t size) = 0;
    virtual void PoolDestroy(CGxPool* pool);
    virtual char* BufLock(CGxBuf* buf);
    virtual int32_t BufUnlock(CGxBuf* buf, uint32_t size);
    virtual void BufData(CGxBuf* buf, const void* data, uint32_t size, uint32_t offset);
    virtual int32_t TexCreate(EGxTexTarget target, uint32_t width, uint32_t height, uint32_t depth, EGxTexFormat format, EGxTexFormat dataFormat, CGxTexFlags flags, void* userArg, GxTexUserFunc userFunc, const char* name, CGxTex*& texId);
    virtual void TexDestroy(CGxTex* texId);
    virtual int32_t TexCopy(CGxTex* dest, const C2iVector& destPos, const C2iVector& sourcePos, const C2iVector& size, uint32_t level, uint32_t plane) = 0;
    virtual int32_t TexStretch(CGxTex* dest, const CiRect* destRect, const CiRect* sourceRect, uint32_t level, uint32_t face) = 0;
    virtual void TexSetCacheSize(uint32_t size);
    /**
     * Gives a texture an image without its largest levels, or with them again. Between two frames, or while its own function has its
     * texels ready. What the texture is stays the same for all who hold it: its size, its number and its CGxTex.
     *
     * The levels that stay are copied by the card. When it gets more than it has, all of them are asked from its function.
     *
     * @return false when nothing changed: the texture has no image yet, or there is no memory for another
     */
    virtual bool TexSetDroppedLevels(CGxTex* texId, uint32_t dropped);
    /// Tells how many levels the image of a texture lacks, or will when it is made. TexSetDroppedLevels does it itself.
    void TexCountDropped(CGxTex* texId, uint32_t dropped);
    /// For how many milliseconds of GxVideoMemory::clock no draw has used a texture, to about a second.
    virtual uint32_t TexIdleTime(const CGxTex* texId);
    virtual void QueryCreate(CGxQuery*& query, EGxQueryType type);
    virtual void QueryDestroy(CGxQuery*& query);
    virtual bool QueryBegin(CGxQuery* query) = 0;
    virtual bool QueryEnd(CGxQuery* query) = 0;
    virtual bool QueryGetParam(CGxQuery* query, EGxQueryParam param, uint32_t& data) = 0;
    virtual bool QueryGetData(CGxQuery* query, uint32_t& data) = 0;
    virtual void ShaderCreate(CGxShader** shaders, EGxShTarget target, const char* path, const char* name, uint32_t permutations);
    virtual void ShaderDestroy(CGxShader*& shader);
    virtual void ShaderConstantsSet(EGxShTarget target, uint32_t index, const float* constants, uint32_t count);
    virtual void IShaderReload(CGxShader* shader, const char* path, const char* name) = 0;
    virtual void IShaderCreate(CGxShader* shader) = 0;
    virtual void CursorSetVisible(BOOL visible);
    virtual uint32_t* CursorLock();
    virtual void CursorUnlock(uint32_t x, uint32_t y);

    static C2iVector s_clientAdjust;
    static const char* s_pixelShaderTargetNames[GxShPS_Last];
    static const char* s_vertexShaderTargetNames[GxShVS_Last];
    static C3Vector s_pointScaleAttenuation;
    static ShadowConstants s_shadowConstants[2];
    static uint32_t s_alphaRef[12];
    static const uint32_t s_texFormatBlockSize[GxTexFormats_Last];
    static const uint32_t s_texFormatBytesPerBlock[GxTexFormats_Last];
    /// Any thread may write to the log.
    static std::atomic<uint32_t> m_logBytes;

    static int32_t AdapterDesktopMode(CGxMonitorMode& mode);
    static int32_t AdapterFormats(TSGrowableArray<CGxFormat>& formats);
    static int32_t AdapterMonitorModes(TSGrowableArray<CGxMonitorMode>& modes);
    static int32_t AdjustWindowRectToWorkArea(float aspectRatio, C2iVector* adjust, tagRECT* rect);
    static int32_t DeviceAdapterID(uint16_t& vendorID, uint16_t& deviceID, uint32_t& driverVersionHi, uint32_t& driverVersionLo);
    static int32_t DeviceAdapterInfer(uint16_t& deviceID);
    static void ClampRectBottom(CiRect& windowRect);
    static void ClampRectBottomByAspect(CiRect& windowRect);
    static void ClampRectLeftByAspect(CiRect& windowRect);
    static void ClampRectRightByAspect(CiRect& windowRect);
    static void ClampRectTopByAspect(CiRect& windowRect);
    static void Log(const char* format, ...);
    static void Log(const char* format, va_list args);
    static void LogClose();
    static void LogOpen();
    static void ClampRectLeft(CiRect& windowRect);
    static void ClampRectRight(CiRect& windowRect);
    static void ClampRectTop(CiRect& windowRect);
    static void ICursorUpdate(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);

    CGxDevice();
    CGxBuf* BufCreate(CGxPool* pool, uint32_t itemSize, uint32_t itemCount, uint32_t index);
    virtual void BufDestroy(CGxBuf*& buf); // (port) virtual: the Vulkan device keeps data for each buffer
    void DeviceCreatePools();
    void DeviceCreateStreamBufs();
    void IShaderLoad(CGxShader** shaders, EGxShTarget target, const char* path, const char* name, uint32_t permutations);
    CGxPool* PoolCreate(EGxPoolTarget target, EGxPoolUsage usage, int32_t size, EGxPoolHintBits hint, const char* name);
    CGxBuf* BufStream(EGxPoolTarget target, uint32_t itemSize, uint32_t itemCount);
    void BufSizeSet(CGxBuf* buf, uint32_t itemSize, uint32_t itemCount);
    CGxCaps& Caps();
    int32_t CapsHasContext(int32_t context);
    int32_t CapsIsWindowVisible(BOOL visible);
    int32_t CapsWindowHasFocus(int32_t focus);
    void Log(const CGxCaps& caps) const;
    void Log(const CGxFormat& format) const;
    void IRsDirty(EGxRenderState which);
    void RsPop();
    void RsInit();
    void RsPush();
    uint32_t RsStackOffset() const { return this->m_stackOffsets.Count(); } // (inferred)
    void RsSet(EGxRenderState which, void* value);
    void RsSet(EGxRenderState which, int32_t value);
    void RsSet(EGxRenderState which, float value);
    void RsSet(EGxRenderState which, const C3Vector& value);
    void TexSetFlags(CGxTex* texId, CGxTexFlags flags);
    void TexSetWrap(CGxTex* texId, EGxTexWrapMode wrapU, EGxTexWrapMode wrapV);
    void ClipPlaneSet(uint32_t index, const C4Plane& plane);
    void CursorSetDepth(float depth);
    uint32_t DeviceBaseMipLevel();
    void DeviceClearScreenShot();
    void DeviceGamma(CGxGammaRamp& ramp);
    void DeviceGetRenderTarget(EGxBuffer buffer, CGxTex*& texture);
    void GetSurveyModeInfo(uint32_t& desktopWidth, uint32_t& desktopHeight, uint32_t& desktopBpp, uint32_t& width, uint32_t& height, uint32_t& bpp);
    void InitLights();
    uint32_t ITexBitsSize(CGxTex* texId, uint32_t width, uint32_t height);
    void ITexWHDStartEnd(CGxTex* texId, uint32_t& width, uint32_t& height, uint32_t& baseMip, uint32_t& mipCount);
    void Light(uint32_t whichLight, CGxLight& lightInfo);
    void LightEnable(uint32_t whichLight, BOOL enable);
    void LightSet(uint32_t whichLight, const CGxLight& lightInfo, const C3Vector& cameraPos);
    int32_t MasterEnable(EGxMasterEnables state);
    uint32_t PrimCalcCount(EGxPrim primType, uint32_t indexCount);
    void PrimIndexPtr(CGxBuf* buf);
    void PrimVertexFormat(CGxBuf* buf, const CGxVertexAttrib* attribs, uint32_t count);
    void PrimVertexMask(uint32_t mask);
    void PrimVertexPtr(CGxBuf* buf, EGxVertexBufferFormat format);
    void SetScissor(const CRect& rect);
    void ShaderConstantsClear();
    float* ShaderConstantsLock(EGxShTarget target);
    void ShaderConstantsUnlock(EGxShTarget target, uint32_t index, uint32_t count);
    int32_t TexCanUpdate(CGxTex* texId);
    int32_t TexIsReadyNow(CGxTex* texId);
    void TexMarkForUpdate(CGxTex* texId, const CiRect& updateRect, BOOL immediate);
    void TexParameters(const CGxTex* texId, CGxTexParms& parms);
    void TexSetCannotUpdate(CGxTex* texId);
    void TexSetDataFormat(CGxTex* texId, EGxTexFormat dataFormat);
    void TexSetUserData(CGxTex* texId, GxTexUserFunc userFunc, void* userArg);
    void WaitForFPSCap();
    void XformPush(EGxXform xf);
    void XformPushAndSet(EGxXform xf, const C44Matrix& matrix);
    void XformSetViewport(float minX, float maxX, float minY, float maxY, float minZ, float maxZ);

    protected:
    void ClampRectToWindow(CiRect& rect);
    void IRsForceUpdate();
    void IRsForceUpdate(EGxRenderState ndx_);
    void IRsSync(BOOL force);
    const CRect& DeviceCurWindow();
    const CRect& DeviceDefWindow();
    void DeviceScreenShot();
    void DeviceSetCurWindow(const CRect& rect);
    void DeviceSetDefWindow(const CRect& rect);
    int32_t IDevIsWindowed();
    BOOL NeedsUpdate(uint32_t app, uint32_t hw, uint32_t appDisables, uint32_t hwDisables, uint32_t flagPos, int32_t& enable);

    private:
    void IRsInit();

    protected:
    static HSLOG m_log;
    static const uint32_t s_texFormatBitDepth[GxTexFormats_Last];
};

extern CGxDevice* g_theGxDevicePtr;

// Inlined helper (name inferred from GxXformViewProjNativeTranspose): the native projection.
inline void GxXformProjNative(C44Matrix& matrix) {
    matrix = g_theGxDevicePtr->m_projNative;
}
extern const char* s_formatToInt[CGxFormat::Formats_Last];
