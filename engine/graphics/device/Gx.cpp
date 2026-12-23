#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include "engine/graphics/device/gpu-resources/Buffer.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/Gx.h"
#include "engine/math/cmath.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/storm/storm.h"

static const uint32_t s_texelSize[GxTexFormats_Last] = { 0, 4, 4, 2, 2, 2, 2, 4, 4, 2, 4, 4, 4, 4 };

static const int32_t s_vertexAttribOffset[GxVertexBufferFormats_Last][GxVAs_Last] = {
    { 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, 12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, 12, 24, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, 12, -1, -1, 24, -1, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, 12, 24, -1, 28, -1, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, 12, -1, -1, 24, 32, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, 12, 24, -1, 28, 36, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, -1, 12, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, -1, 12, -1, 16, -1, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, -1, 12, -1, 16, 24, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, -1, -1, -1, 12, -1, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, -1, -1, -1, 12, 20, -1, -1, -1, -1, -1, -1 },
    { 0, 12, 16, 20, -1, -1, 32, 40, -1, -1, -1, -1, -1, -1 },
    { 0, -1, -1, 12, 24, 28, 32, 40, -1, -1, -1, -1, -1, -1 }
};

static BlitFormat s_blitFormats[GxTexFormats_Last] = {
    BlitFormat_Unknown, BlitFormat_Abgr8888, BlitFormat_Argb8888, BlitFormat_Argb4444, BlitFormat_Argb1555,
    BlitFormat_Rgb565, BlitFormat_Dxt1, BlitFormat_Dxt3, BlitFormat_Dxt5, BlitFormat_Uv88, BlitFormat_Gr1616F,
    BlitFormat_R32F, BlitFormat_D24X8, BlitFormat_Bc5
};

static uint32_t s_vertexSize[GxVertexBufferFormats_Last] = { 12, 24, 28, 32, 36, 40, 44, 16, 24, 32, 20, 28, 48, 48 };

static uint32_t s_maxFPSBk;

static EGxPrim s_lockPrimType;

static uint32_t s_maxFPS;

static uint32_t s_lockIndexCount;

static uint32_t s_lockVertexCount;

static bool s_drawListBusy;

static TSGrowableArray<void (*)()> s_destroyCallbacks;

static TSGrowableArray<GxDrawListEntry> s_drawLists[GxuCats_Last];

static void DrawListPreprocessB2F(GxDrawListEntry* entry, const C3Vector& viewPos) {
    entry->m_depth = entry->m_item->GetDepth(viewPos);
}

static int DrawListSorterB2F(const void* a, const void* b) {
    float depthA = static_cast<const GxDrawListEntry*>(a)->m_depth;
    float depthB = static_cast<const GxDrawListEntry*>(b)->m_depth;

    if (depthB < depthA) {
        return -1;
    }

    return depthB > depthA;
}

static void DrawListPreprocessVtxStream(GxDrawListEntry* entry, const C3Vector& viewPos) {
    entry->m_vtxStream = entry->m_item->GetVtxStream();
}

static int DrawListSorterVtxStream(const void* a, const void* b) {
    uint32_t streamA = static_cast<const GxDrawListEntry*>(a)->m_vtxStream;
    uint32_t streamB = static_cast<const GxDrawListEntry*>(b)->m_vtxStream;

    if (streamB > streamA) {
        return -1;
    }

    return streamB < streamA;
}

static void (*s_drawListPreprocess[GxuSorts_Last])(GxDrawListEntry*, const C3Vector&) = { DrawListPreprocessB2F, DrawListPreprocessVtxStream };

static int (*s_drawListSorters[GxuSorts_Last])(const void*, const void*) = { DrawListSorterB2F, DrawListSorterVtxStream };

uint32_t GxVertexSize(EGxVertexBufferFormat format) {
    return s_vertexSize[format];
}

int32_t GxAdapterID(uint16_t& vendorID, uint16_t& deviceID, uint32_t& driverVersionHi, uint32_t& driverVersionLow) {
    return CGxDevice::DeviceAdapterID(vendorID, deviceID, driverVersionHi, driverVersionLow);
}

int32_t GxAdapterInfer(uint16_t& deviceID) {
    return CGxDevice::DeviceAdapterInfer(deviceID);
}

int32_t GxAdapterMonitorModes(TSGrowableArray<CGxMonitorMode>& modes) {
    return CGxDevice::AdapterMonitorModes(modes);
}

int32_t GxAdapterDesktopMode(CGxMonitorMode& mode) {
    return CGxDevice::AdapterDesktopMode(mode);
}

uint32_t GxVertexAttribOffset(EGxVertexBufferFormat format, EGxVertexAttrib attrib) {
    return s_vertexAttribOffset[format][attrib];
}

int32_t GxVertexHasAttrib(EGxVertexBufferFormat format, EGxVertexAttrib attrib) {
    return s_vertexAttribOffset[format][attrib] != -1;
}

CGxDevice* CreateGxDevice(GxWindowProc windowProc, const CGxFormat& format) {
    g_theGxDevicePtr = CreateCGxDeviceVulkan();
    STORM_ASSERT(g_theGxDevicePtr);

    if (g_theGxDevicePtr->DeviceCreate(windowProc, format)) {
        return g_theGxDevicePtr;
    }

    if (g_theGxDevicePtr) {
        delete g_theGxDevicePtr;
    }

    return nullptr;
}

uint32_t GxCalcTexelStrideInBytes(EGxTexFormat format, uint32_t width) {
    if (!GxTexIsCompressed(format)) {
        return s_texelSize[format] * width;
    }

    return s_texelSize[format] * ((width + 3) & ~3u);
}

void GxXformSetProjection(const C44Matrix& matrix) {
    g_theGxDevicePtr->XformSetProjection(matrix);
}

void GxXformSetView(const C44Matrix& matrix) {
    g_theGxDevicePtr->XformSetView(matrix);
}

void GxXformViewport(float& minX, float& maxX, float& minY, float& maxY, float& minZ, float& maxZ) {
    minX = g_theGxDevicePtr->m_viewport.x.l;
    maxX = g_theGxDevicePtr->m_viewport.x.h;
    minY = g_theGxDevicePtr->m_viewport.y.l;
    maxY = g_theGxDevicePtr->m_viewport.y.h;
    minZ = g_theGxDevicePtr->m_viewport.z.l;
    maxZ = g_theGxDevicePtr->m_viewport.z.h;
}

void GxXformView(C44Matrix& matrix) {
    CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[GxXform_View];
    matrix = stack.m_mtx[stack.m_level];
}

void GxXformViewProjNativeTranspose(C44Matrix& matrix) {
    CGxDevice* device = g_theGxDevicePtr;
    C44Matrix view;
    C44Matrix proj;

    view = device->m_xforms[GxXform_View].m_mtx[device->m_xforms[GxXform_View].m_level];
    GxXformProjNative(proj);

    matrix = (view * proj).Transpose();
}

void GxShaderConstantsSet(EGxShTarget target, uint32_t index, const float* constants, uint32_t count) {
    if (constants) {
        g_theGxDevicePtr->ShaderConstantsSet(target, index, constants, count);
    }
}

char* GxBufLock(CGxBuf* buf) {
    STORM_ASSERT(buf);
    return g_theGxDevicePtr->BufLock(buf);
}

void GxBufUnlock(CGxBuf* buf, uint32_t size) {
    STORM_ASSERT(buf);
    g_theGxDevicePtr->BufUnlock(buf, size);
    buf->m_hasData = 1;
}

void GxDraw(CGxBatch* batch, int32_t count) {
    STORM_ASSERT(batch->m_count > 0);
    g_theGxDevicePtr->Draw(batch, count);
}

void GxCapsWindowSizeInScreenCoords(CRect& rect) {
    g_theGxDevicePtr->CapsWindowSizeInScreenCoords(rect);
}

void GxXformProjection(C44Matrix& matrix) {
    matrix = g_theGxDevicePtr->m_projection;
}

void GxXformPush(EGxXform xf) {
    g_theGxDevicePtr->XformPush(xf);
}

void GxXformPop(EGxXform xf) {
    CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[xf];
    stack.m_dirty = 1;

    if (stack.m_level) {
        stack.m_level--;
    }
}

void GxXformTranslate(EGxXform xf, const C3Vector& move) {
    CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[xf];
    stack.m_dirty = 1;
    stack.m_flags[stack.m_level] &= ~CGxMatrixStack::F_Identity;
    stack.m_mtx[stack.m_level].Translate(move);
}

void GxXformScale(EGxXform xf, const C3Vector& scale) {
    CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[xf];
    stack.m_dirty = 1;
    stack.m_flags[stack.m_level] &= ~CGxMatrixStack::F_Identity;
    stack.m_mtx[stack.m_level].Scale(scale);
}

int32_t GxHasContext() {
    return g_theGxDevicePtr ? g_theGxDevicePtr->CapsHasContext(-1) : 0;
}

int32_t GxIsWindowVisible() {
    return g_theGxDevicePtr ? g_theGxDevicePtr->CapsIsWindowVisible(-1) : 0;
}

int32_t GxMasterEnable(EGxMasterEnables state) {
    STORM_ASSERT(state < GxMasterEnables_Last);
    return g_theGxDevicePtr->MasterEnable(state);
}

void GxMasterEnableSet(EGxMasterEnables state, BOOL enable) {
    STORM_ASSERT(state < GxMasterEnables_Last);
    g_theGxDevicePtr->MasterEnableSet(state, enable);
}

void GxSceneClear(uint32_t mask, CImVector color) {
    g_theGxDevicePtr->SceneClear(mask, color);
}

void GxTexDestroy(CGxTex* texId) {
    g_theGxDevicePtr->TexDestroy(texId);
}

int32_t GxTexCopy(CGxTex* dest, const C2iVector& destPos, const C2iVector& sourcePos, const C2iVector& size, uint32_t level, uint32_t plane) {
    if (dest && dest->m_flags.m_renderTarget && (dest->m_target != GxTex_CubeMap || plane < 6)) {
        return g_theGxDevicePtr->TexCopy(dest, destPos, sourcePos, size, level, plane);
    }

    SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    return 0;
}

int32_t GxTexReusable(CGxTex* texId) {
    return texId && texId->m_char5D && texId->m_depth == 0 && !texId->m_flags.m_generateMipMaps && !texId->m_flags.m_renderTarget && texId->m_target == GxTex_2d && texId->m_format <= GxTex_Dxt5;
}

int32_t GxTexReusable(CGxTexParms& parms) {
    return parms.depth == 0 && !parms.flags.m_generateMipMaps && !parms.flags.m_renderTarget && parms.target == GxTex_2d && parms.format <= GxTex_Dxt5;
}

void GxQueryCreate(CGxQuery*& query, EGxQueryType type) {
    if (type < 1) {
        g_theGxDevicePtr->QueryCreate(query, type);
    } else {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    }
}

void GxQueryDestroy(CGxQuery*& query) {
    if (query) {
        g_theGxDevicePtr->QueryDestroy(query);
    } else {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    }
}

void GxSetMaxFPS(uint32_t maxFPS) {
    s_maxFPS = maxFPS;
}

uint32_t GxGetMaxFPS() {
    return s_maxFPS;
}

void GxSetMaxFPSBk(uint32_t maxFPSBk) {
    s_maxFPSBk = maxFPSBk;
}

uint32_t GxGetMaxFPSBk() {
    return s_maxFPSBk;
}

BlitFormat GxGetBlitFormat(EGxTexFormat format) {
    return s_blitFormats[format];
}

void CGxDevice::XformSetViewport(float minX, float maxX, float minY, float maxY, float minZ, float maxZ) {
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only (12213, inlined into GxXformSetViewport).
    CMath::checkfloats(&minX, 1, "CGxDevice::XformSetViewport: minX", -9.9999996e24f, 9.9999996e24f);
    CMath::checkfloats(&maxX, 1, "CGxDevice::XformSetViewport: maxX", -9.9999996e24f, 9.9999996e24f);
    CMath::checkfloats(&minY, 1, "CGxDevice::XformSetViewport: minY", -9.9999996e24f, 9.9999996e24f);
    CMath::checkfloats(&maxY, 1, "CGxDevice::XformSetViewport: maxY", -9.9999996e24f, 9.9999996e24f);
    CMath::checkfloats(&minZ, 1, "CGxDevice::XformSetViewport: minZ", -9.9999996e24f, 9.9999996e24f);
    CMath::checkfloats(&maxZ, 1, "CGxDevice::XformSetViewport: maxZ", -9.9999996e24f, 9.9999996e24f);
#endif

    if (minX == this->m_viewport.x.l && maxX == this->m_viewport.x.h && minY == this->m_viewport.y.l && maxY == this->m_viewport.y.h && minZ == this->m_viewport.z.l && maxZ == this->m_viewport.z.h) {
        return;
    }

    this->m_viewportDirty = 1;
    this->m_viewport.x.l = minX;
    this->m_viewport.x.h = maxX;
    this->m_viewport.y.l = minY;
    this->m_viewport.y.h = maxY;
    this->m_viewport.z.l = minZ;
    this->m_viewport.z.h = maxZ;
}

void GxBufData(CGxBuf* buf, const void* data, uint32_t size, uint32_t offset) {
    if (!size) {
        size = buf->m_itemSize * buf->m_itemCount;
    }

    g_theGxDevicePtr->BufData(buf, data, size, offset);
    buf->m_hasData = 1;
}

void GxDrawLockedElements() {
    if (!s_lockVertexCount) {
        return;
    }

    CGxBatch batch;
    batch.m_primType = s_lockPrimType;
    batch.m_start = 0;
    batch.m_count = s_lockIndexCount;
    batch.m_minIndex = 0;
    batch.m_maxIndex = static_cast<uint16_t>(s_lockVertexCount - 1);
    g_theGxDevicePtr->Draw(&batch, 1);
}

void GxXformSetViewport(float minX, float maxX, float minY, float maxY, float minZ, float maxZ) {
    float cleanMinX = minX > 0.0f ? minX : 0.0f;
    float cleanMaxX = maxX < 1.0f ? maxX : 1.0f;
    float cleanMinY = minY > 0.0f ? minY : 0.0f;
    float cleanMaxY = maxY < 1.0f ? maxY : 1.0f;

    if (!(cleanMinX < cleanMaxX)) {
        DebugLog("\"%s\", %s = %g, %s = %g", "cleanMinX < cleanMaxX", "minX", minX, "maxX", maxX);
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (!(cleanMinY < cleanMaxY)) {
        DebugLog("\"%s\", %s = %g, %s = %g", "cleanMinY < cleanMaxY", "minY", minY, "maxY", maxY);
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (!(minZ <= maxZ)) {
        DebugLog("\"%s\", %s = %g, %s = %g", "minZ <= maxZ", "minZ", minZ, "maxZ", maxZ);
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (!(minZ >= 0.0f)) {
        DebugLog("\"%s\", %s = %g", "minZ >= 0.0f", "minZ", minZ);
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    if (!(maxZ <= 1.0f)) {
        DebugLog("\"%s\", %s = %g", "maxZ <= 1.0f", "maxZ", maxZ);
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    g_theGxDevicePtr->XformSetViewport(cleanMinX, cleanMaxX, cleanMinY, cleanMaxY, minZ, maxZ);
}

void GxXformViewProj(C44Matrix& matrix) {
    CGxDevice* device = g_theGxDevicePtr;
    C44Matrix view;
    C44Matrix proj;

    view = device->m_xforms[GxXform_View].m_mtx[device->m_xforms[GxXform_View].m_level];
    proj = device->m_projection;
    matrix = view * proj;
}

CGxBuf* GxBufStream(EGxPoolTarget target, uint32_t itemSize, uint32_t itemCount) {
    return g_theGxDevicePtr->BufStream(target, itemSize, itemCount);
}

void GxXformPush(EGxXform xf, const C44Matrix& matrix) {
    g_theGxDevicePtr->XformPushAndSet(xf, matrix);
}

void GxTexSetCannotUpdate(CGxTex* texId) {
    g_theGxDevicePtr->TexSetCannotUpdate(texId);
}

void GxTexSetUserData(CGxTex* texId, GxTexUserFunc userFunc, void* userArg) {
    g_theGxDevicePtr->TexSetUserData(texId, userFunc, userArg);
}

void GxTexParameters(const CGxTex* texId, CGxTexParms& parms) {
    g_theGxDevicePtr->TexParameters(texId, parms);
}

void GxTexSetDataFormat(CGxTex* texId, EGxTexFormat dataFormat) {
    g_theGxDevicePtr->TexSetDataFormat(texId, dataFormat);
}

void GxPrimIndexPtr(uint32_t indexCount, const uint16_t* indices) {
    CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Index, sizeof(uint16_t), indexCount);
    g_theGxDevicePtr->BufData(buf, indices, buf->m_itemSize * buf->m_itemCount, 0);
    buf->m_hasData = 1;
    g_theGxDevicePtr->PrimIndexPtr(buf);
}

void GxTexUpdate(CGxTex* texId, int32_t minX, int32_t minY, int32_t maxX, int32_t maxY, BOOL immediate) {
    CiRect rect;
    rect.minY = minY;
    rect.minX = minX;
    rect.maxY = maxY;
    rect.maxX = maxX;
    g_theGxDevicePtr->TexMarkForUpdate(texId, rect, immediate);
}

void GxPrimLockIndexPtr(EGxPrim primType, uint32_t indexCount, const uint16_t* indices) {
    s_lockPrimType = primType;
    s_lockIndexCount = indexCount;

    CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Index, sizeof(uint16_t), indexCount);
    g_theGxDevicePtr->BufData(buf, indices, buf->m_itemSize * buf->m_itemCount, 0);
    buf->m_hasData = 1;
    g_theGxDevicePtr->PrimIndexPtr(buf);
}

void GxTexUpdate(CGxTex* texId, CiRect& updateRect, BOOL immediate) {
    g_theGxDevicePtr->TexMarkForUpdate(texId, updateRect, immediate);
}

int32_t GxTexCreate(uint32_t width, uint32_t height, EGxTexFormat format, CGxTexFlags flags, void* userArg, GxTexUserFunc userFunc, CGxTex*& texId) {
    texId = nullptr;

    if (width > g_theGxDevicePtr->Caps().m_texMaxSize[GxTex_2d] || height > g_theGxDevicePtr->Caps().m_texMaxSize[GxTex_2d] || (width & (width - 1)) || (height & (height - 1)) || format > GxTexFormats_Last) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    if (flags.m_generateMipMaps && (!g_theGxDevicePtr->Caps().m_generateMipMaps || GxTexIsCompressed(format))) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    if ((flags.m_filter == GxTex_Anisotropic && !g_theGxDevicePtr->Caps().m_texFilterAnisotropic) || !userFunc || width < 8 || height < 8) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return g_theGxDevicePtr->TexCreate(GxTex_2d, width, height, 0, format, format, flags, userArg, userFunc, "Unknown", texId);
}

int32_t GxTexCreate(EGxTexTarget target, uint32_t width, uint32_t height, uint32_t depth, EGxTexFormat format, EGxTexFormat dataFormat, CGxTexFlags flags, void* userArg, GxTexUserFunc userFunc, const char* name, CGxTex*& texId) {
    texId = nullptr;

    if (target > GxTexTargets_Last || g_theGxDevicePtr->Caps().m_texTarget[target] != 1 || width < 8 || height < 8 || width > g_theGxDevicePtr->Caps().m_texMaxSize[target] || height > g_theGxDevicePtr->Caps().m_texMaxSize[target]) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    if (target == GxTex_Rectangle) {
        if (flags.m_filter > GxTex_Linear) {
            SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
            return 0;
        }
    } else if (target != GxTex_NonPow2) {
        if ((width & (width - 1)) || (height & (height - 1))) {
            SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
            return 0;
        }
    }

    if (format > GxTexFormats_Last || (flags.m_generateMipMaps && (!g_theGxDevicePtr->Caps().m_generateMipMaps || GxTexIsCompressed(format))) || (flags.m_filter == GxTex_Anisotropic && !g_theGxDevicePtr->Caps().m_texFilterAnisotropic) || dataFormat > GxTexFormats_Last || !userFunc) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return g_theGxDevicePtr->TexCreate(target, width, height, depth, format, dataFormat, flags, userArg, userFunc, name, texId);
}

int32_t GxTexCreate(const CGxTexParms& parms, CGxTex*& texId) {
    return GxTexCreate(parms.target, parms.width, parms.height, parms.depth, parms.format, parms.dataFormat, parms.flags, parms.userArg, parms.userFunc, "", texId);
}

void GxPrimVertexPtr(CGxBuf* buf, EGxVertexBufferFormat format) {
    const VertexBufDesc& desc = Buffer::s_vertexBufDesc[format];
    g_theGxDevicePtr->PrimVertexFormat(buf, desc.attribs, desc.attribCount);
    g_theGxDevicePtr->PrimVertexMask(desc.mask);
    g_theGxDevicePtr->PrimVertexPtr(buf, format);
}

void GxPrimVertexPtr(uint32_t vertexCount, const C3Vector* pos, uint32_t posStride, const C3Vector* normal, uint32_t normalStride, const CImVector* color, uint32_t colorStride, const C2Vector* tex0, uint32_t tex0Stride, const C2Vector* tex1, uint32_t tex1Stride) {
    EGxVertexBufferFormat format = GxVBF_PN;

    if (pos) {
        if (normal) {
            if (color) {
                if (!tex0 && !tex1) {
                    format = GxVBF_PNC;
                } else if (tex0 && !tex1) {
                    format = GxVBF_PNCT;
                } else if (tex0 && tex1) {
                    format = GxVBF_PNCT2;
                } else {
                    STORM_ASSERT(!"GxPrimVertexPtr(): unhandled vertex format");
                }
            } else {
                if (!tex0 && !tex1) {
                    format = GxVBF_PN;
                } else if (tex0 && !tex1) {
                    format = GxVBF_PNT;
                } else if (tex0 && tex1) {
                    format = GxVBF_PNT2;
                } else {
                    STORM_ASSERT(!"GxPrimVertexPtr(): unhandled vertex format");
                }
            }
        } else if (color) {
            if (tex0) {
                format = tex1 ? GxVBF_PCT2 : GxVBF_PCT;
            } else if (!tex1) {
                format = GxVBF_PC;
            } else {
                STORM_ASSERT(!"GxPrimVertexPtr(): unhandled vertex format");
            }
        } else if (tex0) {
            format = tex1 ? GxVBF_PT2 : GxVBF_PT;
        } else if (!tex1) {
            format = GxVBF_P;
        } else {
            STORM_ASSERT(!"GxPrimVertexPtr(): unhandled vertex format");
        }
    } else {
        STORM_ASSERT(!"GxPrimVertexPtr(): unhandled vertex format");
    }

    uint32_t vertexSize = s_vertexSize[format];
    CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, vertexSize, vertexCount);
    char* data = g_theGxDevicePtr->BufLock(buf);

    C3Vector emptyNormal;
    C2Vector emptyTex1;
    C2Vector emptyTex0;
    CImVector emptyColor;

    char* posDst = data + s_vertexAttribOffset[format][GxVA_Position];
    char* normalDst = normal ? data + s_vertexAttribOffset[format][GxVA_Normal] : reinterpret_cast<char*>(&emptyNormal);
    uint32_t normalDstStride = normal ? vertexSize : 0;
    char* colorDst = color ? data + s_vertexAttribOffset[format][GxVA_Color0] : reinterpret_cast<char*>(&emptyColor);
    uint32_t colorDstStride = color ? vertexSize : 0;
    char* tex0Dst = tex0 ? data + s_vertexAttribOffset[format][GxVA_TexCoord0] : reinterpret_cast<char*>(&emptyTex0);
    uint32_t tex0DstStride = tex0 ? vertexSize : 0;
    char* tex1Dst = tex1 ? data + s_vertexAttribOffset[format][GxVA_TexCoord1] : reinterpret_cast<char*>(&emptyTex1);
    uint32_t tex1DstStride = tex1 ? vertexSize : 0;

    if (!normal) {
        normal = &emptyNormal;
        normalStride = 0;
    }

    if (!color) {
        color = &emptyColor;
        colorStride = 0;
    }

    if (!tex0) {
        tex0 = &emptyTex0;
        tex0Stride = 0;
    }

    if (!tex1) {
        tex1 = &emptyTex1;
        tex1Stride = 0;
    }

    for (uint32_t i = 0; i < vertexCount; i++) {
        *reinterpret_cast<C3Vector*>(posDst) = *pos;
        pos = reinterpret_cast<const C3Vector*>(reinterpret_cast<const char*>(pos) + posStride);
        posDst += vertexSize;

        *reinterpret_cast<C3Vector*>(normalDst) = *normal;
        normal = reinterpret_cast<const C3Vector*>(reinterpret_cast<const char*>(normal) + normalStride);
        normalDst += normalDstStride;

        CImVector c;

        if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
            c.b = color->r;
            c.g = color->g;
            c.r = color->b;
            c.a = color->a;
        } else {
            c = *color;
        }

        *reinterpret_cast<CImVector*>(colorDst) = c;
        color = reinterpret_cast<const CImVector*>(reinterpret_cast<const char*>(color) + colorStride);
        colorDst += colorDstStride;

        *reinterpret_cast<C2Vector*>(tex0Dst) = *tex0;
        tex0Dst += tex0DstStride;
        tex0 = reinterpret_cast<const C2Vector*>(reinterpret_cast<const char*>(tex0) + tex0Stride);

        *reinterpret_cast<C2Vector*>(tex1Dst) = *tex1;
        tex1 = reinterpret_cast<const C2Vector*>(reinterpret_cast<const char*>(tex1) + tex1Stride);
        tex1Dst += tex1DstStride;
    }

    g_theGxDevicePtr->BufUnlock(buf, vertexCount * vertexSize);
    buf->m_hasData = 1;

    const VertexBufDesc& desc = Buffer::s_vertexBufDesc[format];
    g_theGxDevicePtr->PrimVertexFormat(buf, desc.attribs, desc.attribCount);
    g_theGxDevicePtr->PrimVertexMask(desc.mask);
    g_theGxDevicePtr->PrimVertexPtr(buf, format);
}

void GxPrimLockVertexPtrs(uint32_t vertexCount, const C3Vector* pos, uint32_t posStride, const C3Vector* normal, uint32_t normalStride, const CImVector* color, uint32_t colorStride, const uint8_t* bone, uint32_t boneStride, const C2Vector* tex0, uint32_t tex0Stride, const C2Vector* tex1, uint32_t tex1Stride) {
    s_lockVertexCount = vertexCount;
    GxPrimVertexPtr(vertexCount, pos, posStride, normal, normalStride, color, colorStride, tex0, tex0Stride, tex1, tex1Stride);
}

void GxRsSet(EGxRenderState which, void* value) {
    STORM_ASSERT(which < GxRenderStates_Last);
    g_theGxDevicePtr->RsSet(which, value);
}

void GxRsSet(EGxRenderState which, int32_t value) {
    STORM_ASSERT(which < GxRenderStates_Last);

    if (!g_theGxDevicePtr->m_context) {
        return;
    }

    CGxAppRenderState& state = g_theGxDevicePtr->m_appRenderStates[which];

    if (state.mValue.m_data.p != reinterpret_cast<void*>(static_cast<intptr_t>(value))) {
        g_theGxDevicePtr->IRsDirty(which);
        state.mValue.m_data.p = reinterpret_cast<void*>(static_cast<intptr_t>(value));
    }
}

void GxRsDefault(EGxRenderState which) {
    if (which != GxRs_AlphaRef) {
        STORM_ASSERT(!"GxRsDefault(): inappropriate render state set");
        return;
    }

    if (!g_theGxDevicePtr->m_context) {
        return;
    }

    int32_t value = CGxDevice::s_alphaRef[g_theGxDevicePtr->m_appRenderStates[GxRs_BlendingMode].mValue.m_data.i[0]];
    CGxAppRenderState& state = g_theGxDevicePtr->m_appRenderStates[GxRs_AlphaRef];

    if (state.mValue.m_data.i[0] != value) {
        g_theGxDevicePtr->IRsDirty(GxRs_AlphaRef);
        state.mValue.m_data.i[0] = value;
    }
}

void GxRsSet(EGxRenderState which, float value) {
    STORM_ASSERT(which < GxRenderStates_Last);

    if (!g_theGxDevicePtr->m_context) {
        return;
    }

    CGxAppRenderState& state = g_theGxDevicePtr->m_appRenderStates[which];

    if (value != state.mValue.m_data.f[0]) {
        g_theGxDevicePtr->IRsDirty(which);
        state.mValue.m_data.f[0] = value;
    }
}

void GxTexSetFlags(CGxTex* texId, CGxTexFlags flags) {
    g_theGxDevicePtr->TexSetFlags(texId, flags);
}

void GxTexSetWrap(CGxTex* texId, EGxTexWrapMode wrapU, EGxTexWrapMode wrapV) {
    g_theGxDevicePtr->TexSetWrap(texId, wrapU, wrapV);
}

void GxLogOpen() {
    CGxDevice::LogOpen();
}

void GxLogClose() {
    CGxDevice::LogClose();
}

void GxLog(const char* format, ...) {
    va_list args;
    va_start(args, format);
    CGxDevice::Log(format, args);
    va_end(args);
}

void GxLogCrashInfo(char* buffer, uint32_t size) {
    if (!g_theGxDevicePtr) {
        return;
    }

    SStrPack(buffer, "\r\n----------------------------------------\r\n", STORM_MAX_STR);
    SStrPack(buffer, "               GxInfo\r\n", STORM_MAX_STR);
    SStrPack(buffer, "----------------------------------------\r\n", STORM_MAX_STR);
    SStrPack(buffer, "GxApi: Vulkan\r\n", size);
    g_theGxDevicePtr->LogCrashInfo(buffer, size);
    SStrPack(buffer, "\r\n", size);
}

void GxBufDestroy(CGxBuf* buf) {
    if (buf && buf != g_theGxDevicePtr->BufStream(buf->m_pool->m_target, 0, 0)) {
        g_theGxDevicePtr->BufDestroy(buf);
    }
}

void GxFormatColor(CImVector& color) {
    if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
        CImVector formatted;
        formatted.b = color.r;
        formatted.g = color.g;
        formatted.r = color.b;
        formatted.a = color.a;
        color = formatted;
    }
}

void GxRenderTargetSet(EGxBuffer buffer, CGxTex* texture, uint32_t plane) {
    STORM_ASSERT((texture ? texture->m_flags.m_renderTarget : 1));
    GxRsSet(GxRs_ScissorTest, 0);
    g_theGxDevicePtr->DeviceSetRenderTarget(buffer, texture, plane);
}

void GxLightSet(uint32_t whichLight, const CGxLight& lightInfo, const C3Vector& pos, BOOL enable) {
    STORM_ASSERT(whichLight < 4);
    STORM_ASSERT(lightInfo.m_flags & CGxLight::F_ENABLED);
    g_theGxDevicePtr->LightSet(whichLight, lightInfo, pos);
    g_theGxDevicePtr->LightEnable(whichLight, enable);
}

void GxLightEnable(uint32_t whichLight, BOOL enable) {
    STORM_ASSERT(whichLight < 4);
    g_theGxDevicePtr->LightEnable(whichLight, enable);
}

void GxXformSet(EGxXform xf, const C44Matrix& matrix) {
    CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[xf];
    stack.m_dirty = 1;
    stack.m_flags[stack.m_level] &= ~CGxMatrixStack::F_Identity;
    stack.m_mtx[stack.m_level] = matrix;
}

void GxReadPixels(CiRect& rect, TSGrowableArray<CImVector>& pixels) {
    g_theGxDevicePtr->DeviceReadPixels(rect, pixels);
}

int32_t GxTexStretch(CGxTex* dest, const CiRect* destRect, const CiRect* sourceRect, uint32_t level, uint32_t face) {
    if (dest && dest->m_flags.m_renderTarget && (dest->m_target != GxTex_CubeMap || face < 6)) {
        return g_theGxDevicePtr->TexStretch(dest, destRect, sourceRect, level, face);
    }

    SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    return 0;
}

bool GxQueryBegin(CGxQuery* query) {
    if (query) {
        return g_theGxDevicePtr->QueryBegin(query);
    }

    SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    return false;
}

bool GxQueryEnd(CGxQuery* query) {
    if (query) {
        return g_theGxDevicePtr->QueryEnd(query);
    }

    SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    return false;
}

bool GxQueryGetParam(CGxQuery* query, EGxQueryParam param, uint32_t* data) {
    if (query && param < GxQueryParams_Last && data) {
        return g_theGxDevicePtr->QueryGetParam(query, param, *data);
    }

    SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    return false;
}

bool GxQueryGetData(CGxQuery* query, uint32_t* data) {
    if (query && data) {
        return g_theGxDevicePtr->QueryGetData(query, *data);
    }

    SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    return false;
}

void GxDrawLockedElements(EGxPrim primType, uint32_t indexCount, const uint16_t* indices) {
    if (!s_lockVertexCount) {
        return;
    }

    GxPrimIndexPtr(indexCount, indices);

    CGxBatch batch;
    batch.m_primType = primType;
    batch.m_start = 0;
    batch.m_count = indexCount;
    batch.m_minIndex = 0;
    batch.m_maxIndex = static_cast<uint16_t>(s_lockVertexCount - 1);
    g_theGxDevicePtr->Draw(&batch, 1);
}

static void GxuPreprocessDrawList(EGxuDrawListCategory category, EGxuDrawListSorting sorting, const C3Vector& viewPos) {
    for (uint32_t i = 0; i < s_drawLists[category].Count(); i++) {
        s_drawListPreprocess[sorting](&s_drawLists[category][i], viewPos);
    }
}

void GxuSortDrawList(EGxuDrawListCategory category, EGxuDrawListSorting sorting, const C3Vector& viewPos) {
    GxuPreprocessDrawList(category, sorting, viewPos);
    qsort(s_drawLists[category].Ptr(), s_drawLists[category].Count(), sizeof(GxDrawListEntry), s_drawListSorters[sorting]);
}

void GxuClearDrawList(EGxuDrawListCategory category) {
    s_drawListBusy = true;

    for (uint32_t i = 0; i < s_drawLists[category].Count(); i++) {
        s_drawLists[category][i].m_item->Discard();
    }

    s_drawLists[category].SetCount(0);
    s_drawListBusy = false;
}

void GxuFlushDrawList(EGxuDrawListCategory category, const C3Vector& viewPos) {
    GxuDrawListState* current = nullptr;

    for (uint32_t i = 0; i < s_drawLists[category].Count(); i++) {
        GxuDrawListItem* item = s_drawLists[category][i].m_item;
        GxuDrawListState* state = item->GetState();

        if (state && state != current) {
            if (current) {
                current->End();
            }

            state->Begin();
            current = state;
        }

        item->Draw(viewPos);
    }

    if (current) {
        current->End();
    }

    GxuClearDrawList(category);
}

void GxScenePresent() {
    C3Vector viewPos(0.0f, 0.0f, 0.0f);
    GxuFlushDrawList(GxuCat_2, viewPos);
    g_theGxDevicePtr->ScenePresent();
}

void GxDevDestroy(CGxDevice* device) {
    if (!device) {
        return;
    }

    for (uint32_t i = 0; i < GxuCats_Last; i++) {
        GxuClearDrawList(static_cast<EGxuDrawListCategory>(i));
    }

    for (uint32_t i = 0; i < s_destroyCallbacks.Count(); i++) {
        s_destroyCallbacks[i]();
    }

    s_destroyCallbacks.Clear();

    if (device != g_theGxDevicePtr) {
        DebugLog("devicePtr == g_theGxDevicePtr");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    g_theGxDevicePtr->DeviceDestroy();
    delete g_theGxDevicePtr;
    g_theGxDevicePtr = nullptr;
}

void GxPrimUnlockVertexPtrs() {
}

GxDrawListEntry::GxDrawListEntry() {
    this->m_item = nullptr;
    this->m_depth = 0.0f;
    this->m_vtxStream = 0;
}

CImVector GxSwizzleColor(const CImVector& color) {
    CImVector result;

    if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
        result.b = color.r;
        result.g = color.g;
        result.r = color.b;
        result.a = color.a;
    } else {
        result = color;
    }

    return result;
}
