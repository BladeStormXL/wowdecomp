#include "game/ui/world-overlay/WorldText.h"
#include "engine/math/Color.h"
#include <cmath>
#include <new>
#include <typeinfo>
#include "engine/memory/CDataAllocator.h"
#include "engine/base/Coordinate.h"
#include "engine/base/Handle.h"
#include "engine/base/Status.h"
#include "engine/ui/frames/CLayoutFrame.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/device/gpu-resources/CGxVertexPT.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/Types.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/graphics/fonts/GxuFont.h"
#include "engine/graphics/util/Types.h"
#include "engine/platform/TimeManager.h"
#include "engine/graphics/fonts/TextBlock.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"
#include "engine/math/geometry/CRect.h"
#include "game/entities/effects/WTOBJECT.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/world/camera/Camera.h"
#include "game/ui/world-overlay/SmartScreenRect.h"
#include "game/ui/framework/WorldFrame.h"

struct CRITHEIGHT { // (inferred)
    float startProgress;
    float endProgress;
    float startScale; // (inferred)
    float endScale; // (inferred)
};

static CRITHEIGHT s_critHeights[3] = {
    { 0.0f, 0.1f, 0.1f, 2.0f },
    { 0.1f, 0.2f, 2.0f, 1.0f },
    { 0.2f, 1.0f, 1.0f, 1.0f },
};

static WORLDTEXTTYPE s_worldTextTypes[NUM_WORLDTEXTTYPES] = {
    { 2.0f, 150, 760, 1500, 0.018333333f, 0.018333333f, CImVector(COLOR_WHITE_BGRA) },
    { 2.0f, 150, 90, 1500, 0.018333333f, 0.018333333f, CImVector(COLOR_WHITE_BGRA) },
    { 0.0f, 150, 1000, 1500, 0.0f, 0.027499998f, CImVector(COLOR_WHITE_BGRA) },
    { 2.0f, 150, 1000, 1500, 0.018333333f, 0.018333333f, CImVector(COLOR_WHITE_BGRA) },
    { 0.0f, 500, 2000, 4500, 0.018333333f, 0.018333333f, CImVector(0x8B, 0x00, 0x94, 0x80) },
    { 0.0f, 500, 2000, 4500, 0.018333333f, 0.018333333f, CImVector(0x0A, 0xCA, 0xE0, 0xFF) },
    { 2.0f, 150, 760, 1500, 0.018333333f, 0.018333333f, CImVector(COLOR_GREEN_BGRA) },
    { 0.0f, 150, 1000, 1500, 0.0f, 0.027499998f, CImVector(COLOR_GREEN_BGRA) },
    { 6.0f, 150, 760, 1500, 0.027499998f, 0.027499998f, CImVector(COLOR_WHITE_BGRA) },
    { 6.0f, 150, 760, 1500, 0.027499998f, 0.027499998f, CImVector(COLOR_GREEN_BGRA) },
    { 2.0f, 150, 760, 1500, 0.018333333f, 0.018333333f, CImVector(0x00, 0x99, 0xFF, 0xFF) },
};

static C2Vector s_shadowOffset = C2Vector(0.002f, 0.002f);

static C3Vector s_iconPositions[4] = {
    C3Vector(0.0f, 1.0f, 0.0f),
    C3Vector(1.0f, 1.0f, 0.0f),
    C3Vector(1.0f, 0.0f, 0.0f),
    C3Vector(0.0f, 0.0f, 0.0f),
};

static C2Vector s_iconTexCoords[4] = {
    C2Vector(0.0f, 0.0f),
    C2Vector(1.0f, 0.0f),
    C2Vector(1.0f, 1.0f),
    C2Vector(0.0f, 1.0f),
};

static CGxStringBatch* s_worldTextBatch;

static HTEXTFONT s_worldTextFont;

static HTEXTURE s_pvpRankTextures[15];

static CDataAllocator s_freeStrings(sizeof(WORLDTEXTSTRING), 30);

static TSGrowableArray<SWorldTextIcon> s_worldTextIcons;

static const char* s_pvpRankTextureNames[15] = { "Interface\\PvPRankBadges\\PvPRank01.blp", "Interface\\PvPRankBadges\\PvPRank02.blp", "Interface\\PvPRankBadges\\PvPRank03.blp", "Interface\\PvPRankBadges\\PvPRank04.blp", "Interface\\PvPRankBadges\\PvPRank05.blp", "Interface\\PvPRankBadges\\PvPRank06.blp", "Interface\\PvPRankBadges\\PvPRank07.blp", "Interface\\PvPRankBadges\\PvPRank08.blp", "Interface\\PvPRankBadges\\PvPRank09.blp", "Interface\\PvPRankBadges\\PvPRank10.blp", "Interface\\PvPRankBadges\\PvPRank11.blp", "Interface\\PvPRankBadges\\PvPRank12.blp", "Interface\\PvPRankBadges\\PvPRank13.blp", "Interface\\PvPRankBadges\\PvPRank14.blp", "Interface\\PvPRankBadges\\PvPRank15.blp" };

inline WORLDTEXTSTRING::WORLDTEXTSTRING() {
    this->m_type = NUM_WORLDTEXTTYPES;
    this->halfWidth = 0.0f;
    this->halfHeight = 0.0f;
    this->m_string = nullptr;
    this->fontHeight = -1.0f;
    this->pvpRank = 0;
    this->text[0] = '\0';
}

WORLDTEXTSTRING::~WORLDTEXTSTRING() {
    if (this->m_string) {
        GxuFontDestroyString(this->m_string);
    }
}

uint32_t WorldTextGetType(WORLDTEXTSTRING* text) {
    return text->m_type;
}

float WORLDTEXTSTRING::CalculateAscendOffset(uint32_t elapsed) {
    return static_cast<float>(elapsed) / static_cast<float>(s_worldTextTypes[this->m_type].m_duration) * s_worldTextTypes[this->m_type].m_ascendDistance;
}

float WorldTextGetAscendDistance(uint32_t type) {
    return s_worldTextTypes[type].m_ascendDistance;
}

void WORLDTEXTSTRING::RecreateString() {
    STORM_ASSERT(m_type < NUM_WORLDTEXTTYPES);

    if (this->m_string) {
        GxuFontDestroyString(this->m_string);
    }

    this->m_string = nullptr;

    CGxFont* font = TextBlockGetFontPtr(s_worldTextFont);
    float fontHeight = DDCToNDCHeight(this->fontHeight);

    C2Vector shadow;
    shadow.x = 0.0f;
    shadow.y = 0.0f;
    DDCToNDC(s_shadowOffset.x, s_shadowOffset.y, &shadow.x, &shadow.y);

    float extent;
    GxuFontGetTextExtent(font, this->text, SStrLen(this->text), fontHeight, &extent, shadow.x, 1.0f, 0.0f, 0);
    float textHeight = GxuFontGetWrappedTextHeight(font, this->text, fontHeight, extent, shadow, 1.0f, 0.0f, 0);

    C3Vector position(0.0f, 0.0f, 1.0f);
    GxuFontCreateString(font, this->text, fontHeight, position, extent, textHeight, 0.0f, this->m_string, GxVJ_Bottom, GxHJ_Left, 0, this->color, 0.0f, 1.0f);
    GxuFontAddToBatch(s_worldTextBatch, this->m_string);

    this->halfWidth = extent * 0.5f;
    this->halfHeight = 0.5f * textHeight;
}

void WORLDTEXTSTRING::CalculateNewColor(uint32_t elapsed) {
    const WORLDTEXTTYPE& type = s_worldTextTypes[this->m_type];
    uint32_t duration = type.m_duration;
    float progress = static_cast<float>(elapsed) / static_cast<float>(duration);
    uint8_t alpha = 0xFF;
    uint8_t shadowAlpha = 0x7F;

    if (elapsed < type.m_fadeInTime) {
        alpha = 0xFF;

        uint32_t fadeAlpha = static_cast<uint32_t>(255.0f * progress);

        if (fadeAlpha <= 0xFF) {
            alpha = fadeAlpha;
        }

        uint32_t fadeShadow = static_cast<int32_t>(progress * 127.0f);
        shadowAlpha = fadeShadow > 0x7F ? 0x7F : fadeShadow;
    } else if (elapsed >= type.m_fadeOutStart) {
        uint32_t range = duration - type.m_fadeOutStart;
        float fade = range ? static_cast<float>(elapsed - type.m_fadeOutStart) / static_cast<float>(range) : 0.0f;

        float fadeAlpha = fade * 255.0f;

        if (fadeAlpha > 255.0f) {
            fadeAlpha = 255.0f;
        } else if (fadeAlpha < 0.0f) {
            fadeAlpha = 0.0f;
        }

        alpha = static_cast<int32_t>(255.0f - fadeAlpha);

        float fadeShadow = fade * 127.0f;

        if (fadeShadow > 127.0f) {
            fadeShadow = 127.0f;
        } else if (fadeShadow < 0.0f) {
            fadeShadow = 0.0f;
        }

        shadowAlpha = static_cast<int32_t>(255.0f - fadeShadow);
    }

    CImVector shadowColor;
    shadowColor.b = 0;
    shadowColor.g = 0;
    shadowColor.r = 0;
    this->color.a = alpha;
    shadowColor.a = shadowAlpha;
    GxuFontSetStringColor(this->m_string, this->color);
    GxuFontAddShadow(this->m_string, shadowColor, s_shadowOffset);
}

void WorldTextShutdown() {
    if (s_worldTextFont) {
        HandleClose(reinterpret_cast<HOBJECT>(s_worldTextFont));
    }

    s_freeStrings.Clear(typeid(WORLDTEXTSTRING).name(), SLOG_OBJECT, 1);
    GxuFontDestroyBatch(s_worldTextBatch);

    for (uint32_t i = 0; i < 15; i++) {
        if (s_pvpRankTextures[i]) {
            HandleClose(reinterpret_cast<HOBJECT>(s_pvpRankTextures[i]));
            s_pvpRankTextures[i] = nullptr;
        }
    }
}

void WorldTextDelete(WORLDTEXTSTRING* text) {
    text->~WORLDTEXTSTRING();
    s_freeStrings.PutData(text, nullptr, 0);
}

static void WorldTextSetupOrthoProjection() {
    CBoundingBox viewport = g_theGxDevicePtr->m_viewport;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

    if (!g_theGxDevicePtr->Caps().m_pixelCenterOnEdge) {
        offsetX = -0.5f;
        offsetY = 0.5f;
    }

    CRect window;
    window.minY = 0.0f;
    window.minX = 0.0f;
    window.maxY = 0.0f;
    window.maxX = 0.0f;
    g_theGxDevicePtr->CapsWindowSize(window);

    uint32_t width = static_cast<uint32_t>(window.maxX - window.minX);
    uint32_t height = static_cast<uint32_t>(window.maxY - window.minY);

    C44Matrix ortho;
    float h = static_cast<float>(height);
    float w = static_cast<float>(width);
    GxuXformCreateOrtho(floor(w * viewport.x.l) + offsetX, floor(w * viewport.x.h) + offsetX, floor(h * viewport.y.l) + offsetY, floor(h * viewport.y.h) + offsetY, -1.0f, 1.0f, ortho);
    g_theGxDevicePtr->XformSetProjection(ortho);
}

void WORLDTEXTSTRING::CalculateTextHeight(uint32_t elapsed) {
    const WORLDTEXTTYPE& type = s_worldTextTypes[this->m_type];
    float progress = static_cast<float>(elapsed) / static_cast<float>(type.m_duration);
    float height;

    if (this->m_type == WT_CRIT || this->m_type == WT_CRIT_HEAL) {
        float scale = 1.0f;

        for (uint32_t i = 0; i < 3; i++) {
            STORM_ASSERT(s_critHeights[i].startProgress <= s_critHeights[i].endProgress);

            if (s_critHeights[i].startProgress <= progress && s_critHeights[i].endProgress > progress) {
                scale = (progress - s_critHeights[i].startProgress) / (s_critHeights[i].endProgress - s_critHeights[i].startProgress) * (s_critHeights[i].endScale - s_critHeights[i].startScale) + s_critHeights[i].startScale;
                break;
            }
        }

        height = scale * type.m_endHeight;
    } else {
        height = progress * (type.m_endHeight - type.m_startHeight) + type.m_startHeight;
    }

    if (height <= 0.001f) {
        height = 0.001f;
    }

    if (this->fontHeight != height) {
        this->fontHeight = height;
        this->RecreateString();
    }
}

WORLDTEXTSTRING* WorldTextCreate(uint32_t type, const C3Vector& position, const char* text, const CImVector* color, const int32_t* pvpRank) {
    if (!text || !*text) {
        return nullptr;
    }

    STORM_ASSERT(type < NUM_WORLDTEXTTYPES);

    WORLDTEXTSTRING* string = s_freeStrings.New<WORLDTEXTSTRING>(0);

    if (color) {
        string->color = *color;
    } else {
        string->color = s_worldTextTypes[type].m_color;
    }

    string->position = position;
    string->m_type = static_cast<WORLDTEXT_STYLE>(type);
    string->startTime = OsGetAsyncTimeMs();
    SStrCopy(string->text, text, sizeof(string->text));

    if (type == WT_HONORGAIN && pvpRank) {
        string->pvpRank = *pvpRank;
    }

    return string;
}

bool WORLDTEXTSTRING::Update(uint32_t time) {
    if (static_cast<int32_t>(time - s_worldTextTypes[this->m_type].m_duration - this->startTime) >= 0) {
        return false;
    }

    uint32_t elapsed = time - this->startTime;
    this->CalculateTextHeight(elapsed);

    if (!this->m_string) {
        return true;
    }

    this->CalculateNewColor(elapsed);

    C4Vector position;
    position.x = this->position.x;
    position.y = this->position.y;
    position.z = this->position.z;
    position.w = 1.0f;

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        CGObject_C* transport = ClntObjMgrObjectPtr(camera->m_relativeTo, TYPE_GAMEOBJECT, __FILE__, __LINE__);

        if (transport) {
            position = position * transport->GetMatrix();
        }
    }

    position.z = this->CalculateAscendOffset(elapsed) + position.z;

    CGWorldFrame* worldFrame = CGWorldFrame::GetActive();
    CRect frameRect;
    frameRect.minY = 0.0f;
    frameRect.minX = 0.0f;
    frameRect.maxY = 0.0f;
    frameRect.maxX = 0.0f;

    if (!worldFrame->GetRect(&frameRect)) {
        return false;
    }

    C3Vector screen;
    uint32_t result = 0;
    worldFrame->GetScreenCoordinates(C3Vector(position), &screen, &result);

    if (!(result & CGWorldFrame::SCREEN_BOUNDS_LEFT) || !(result & CGWorldFrame::SCREEN_BOUNDS_RIGHT)) {
        return false;
    }

    screen.x = screen.x + frameRect.minX;
    screen.y = screen.y + frameRect.minY;

    float halfWidth = this->halfWidth;
    float halfHeight = this->halfHeight;

    float maxX = halfWidth < screen.x ? screen.x : halfWidth;
    float x;

    if (NDCToDDCWidth(1.0f) - halfWidth <= maxX) {
        x = NDCToDDCWidth(1.0f) - halfWidth;
    } else {
        x = screen.x > halfWidth ? screen.x : halfWidth;
    }

    float maxY = screen.y > halfHeight ? screen.y : halfHeight;
    float y;

    if (NDCToDDCHeight(1.0f) - halfHeight <= maxY) {
        y = NDCToDDCHeight(1.0f) - halfHeight;
    } else {
        y = screen.y > halfHeight ? screen.y : halfHeight;
    }

    CRect rect;
    rect.minY = this->halfHeight + y;
    rect.minX = x - this->halfWidth;
    rect.maxY = y - this->halfHeight;
    rect.maxX = x + this->halfWidth;
    SmartScreenRectPlace(SRECTGRID_WORLDTEXT, rect);

    C3Vector stringPosition;
    stringPosition.x = DDCToNDCWidth((rect.maxX + rect.minX) * 0.5f) - this->halfWidth;
    stringPosition.y = DDCToNDCHeight((rect.maxY + rect.minY) * 0.5f);
    stringPosition.z = position.z;
    this->screenPosition = stringPosition;
    GxuFontSetStringPosition(this->m_string, stringPosition);

    return true;
}

void WORLDTEXTSTRING::AddIcon() {
    if (this->pvpRank < 5) {
        return;
    }

    uint32_t rank = this->pvpRank - 5;

    if (rank >= 15) {
        return;
    }

    CRect window;
    window.minY = 0.0f;
    window.minX = 0.0f;
    window.maxY = 0.0f;
    window.maxX = 0.0f;
    g_theGxDevicePtr->CapsWindowSize(window);

    float width = window.maxX - window.minX;
    float height = window.maxY - window.minY;

    SWorldTextIcon* icon = s_worldTextIcons.New();
    icon->m_size = this->halfHeight * height + this->halfHeight * height;
    icon->m_texture = s_pvpRankTextures[rank];
    icon->m_position = this->screenPosition;
    icon->m_position.x = icon->m_position.x * width - 40.0f;
    icon->m_position.y = height * icon->m_position.y - (icon->m_size - 32.0f) * 0.5f;
    icon->m_color = this->color;
}

bool WorldTextUpdate(WORLDTEXTSTRING* text, uint32_t time) {
    if (!text) {
        return false;
    }

    return text->Update(time);
}

void WorldTextAddIcon(WORLDTEXTSTRING* text) {
    if (text) {
        text->AddIcon();
    }
}

void WorldTextRenderBatch() {
    GxuFontRenderBatch(s_worldTextBatch);

    if (!s_worldTextIcons.Count()) {
        return;
    }

    C44Matrix projection;
    C44Matrix view;
    projection = g_theGxDevicePtr->m_projection;
    CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
    view = viewStack.m_mtx[viewStack.m_level];

    g_theGxDevicePtr->RsPush();
    g_theGxDevicePtr->RsSet(GxRs_Lighting, 0);
    g_theGxDevicePtr->RsSet(GxRs_Fog, 0);
    g_theGxDevicePtr->RsSet(GxRs_Culling, 0);
    g_theGxDevicePtr->RsSet(GxRs_BlendingMode, GxBlend_Alpha);
    GxRsDefault(GxRs_AlphaRef);

    C44Matrix identity;
    g_theGxDevicePtr->XformSetView(identity);
    WorldTextSetupOrthoProjection();
    g_theGxDevicePtr->RsSet(GxRs_DepthTest, 0);
    g_theGxDevicePtr->RsSet(GxRs_DepthWrite, 0);

    CGxBuf* vertexBuf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, sizeof(CGxVertexPT), 4);
    CGxVertexPT* vertices = reinterpret_cast<CGxVertexPT*>(g_theGxDevicePtr->BufLock(vertexBuf));

    for (uint32_t i = 0; i < 4; i++) {
        vertices[i].p.x = s_iconPositions[i].x * 32.0f;
        vertices[i].p.y = s_iconPositions[i].y * 32.0f;
        vertices[i].p.z = s_iconPositions[i].z * 32.0f;
        vertices[i].tc = s_iconTexCoords[i];
    }

    g_theGxDevicePtr->BufUnlock(vertexBuf, 0);
    vertexBuf->m_hasData = 1;
    GxPrimVertexPtr(vertexBuf, GxVBF_PT);

    CGxBuf* indexBuf = g_theGxDevicePtr->BufStream(GxPoolTarget_Index, sizeof(uint16_t), 6);
    uint16_t* indices = reinterpret_cast<uint16_t*>(g_theGxDevicePtr->BufLock(indexBuf));
    indices[0] = 0;
    indices[1] = 1;
    indices[2] = 3;
    indices[3] = 3;
    indices[4] = 1;
    indices[5] = 2;
    g_theGxDevicePtr->BufUnlock(indexBuf, 0);
    indexBuf->m_hasData = 1;
    g_theGxDevicePtr->PrimIndexPtr(indexBuf);

    g_theGxDevicePtr->XformPush(GxXform_World);

    for (uint32_t i = 0; i < s_worldTextIcons.Count(); i++) {
        SWorldTextIcon& icon = s_worldTextIcons.m_data[i];

        if (TextureGetGxTex(icon.m_texture, 0, nullptr)) {
            continue;
        }

        CImVector color(0xFF, 0xFF, 0xFF, icon.m_color.a);
        g_theGxDevicePtr->RsSet(GxRs_MatDiffuse, *reinterpret_cast<int32_t*>(&color));
        g_theGxDevicePtr->RsSet(GxRs_Texture0, static_cast<void*>(nullptr));

        C44Matrix world;
        world.Translate(icon.m_position);

        GxXformSet(GxXform_World, world);

        CGxBatch batch;
        batch.m_primType = GxPrim_Triangles;
        batch.m_start = 0;
        batch.m_count = 6;
        batch.m_minIndex = 0;
        batch.m_maxIndex = 3;
        g_theGxDevicePtr->Draw(&batch, 1);
    }

    s_worldTextIcons.SetCount(0);

    CGxMatrixStack& popStack = g_theGxDevicePtr->m_xforms[GxXform_World];

    if (popStack.m_level) {
        popStack.m_level--;
    }

    popStack.m_dirty = 1;
    g_theGxDevicePtr->RsPop();
    g_theGxDevicePtr->XformSetView(view);
    g_theGxDevicePtr->XformSetProjection(projection);
}

void WorldTextInitialize() {
    const char* fontName = FrameScript_GetText("DAMAGE_TEXT_FONT", -1, GENDER_NOT_APPLICABLE);
    STORM_ASSERT(fontName && *fontName);

    s_worldTextFont = TextBlockGenerateFont(fontName, 0, DDCToNDCHeight(0.018333333f));
    s_worldTextBatch = GxuFontCreateBatch(false, false);

    CStatus status;

    for (uint32_t i = 0; i < 15; i++) {
        s_pvpRankTextures[i] = TextureCreate(s_pvpRankTextureNames[i], CGxTexFlags(GxTex_Linear, 0, 0, 0, 0, 0, 1, 0, 0, 0), &status, 0);
    }
}
