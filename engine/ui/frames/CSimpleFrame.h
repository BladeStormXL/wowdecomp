#ifndef ENGINE_SOURCE_FRAME_CSIMPLEFRAME_H
#define ENGINE_SOURCE_FRAME_CSIMPLEFRAME_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/frames/CRenderBatch.h"
#include "engine/ui/regions/CSimpleRegion.h"
#include "engine/ui/animations/CSimpleAnim.h"
#include "engine/ui/frames/Types.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lua.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/math/C2Vector.h"
#include "engine/storm/stpl.h"
#include "engine/math/geometry/CRect.h"

class CBackdropGenerator;
class CCharEvent;
class CImeEvent;
class CKeyEvent;
class CMouseEvent;
class CSimpleFrame;
class CStatus;
class CSimpleTop;
class CSimpleTitleRegion;
struct SIMPLEFRAMENODE;
struct lua_State;

struct FRAMEATTR : public TSHashObject<FRAMEATTR, HASHKEY_STRI> {
    int32_t m_luaRef;
};

class FrameScriptFunctionRef : public XMLNodeData {
    public:
    int32_t m_function;

    virtual ~FrameScriptFunctionRef();
    virtual void Release();

    FrameScriptFunctionRef(int32_t function);
};

class CSimpleFrame : public CScriptRegion {
    public:
    enum FrameFlags : uint32_t {
        // Current client roles; original enum names are unavailable.
        FRAME_TOPLEVEL = 0x1,
        FRAME_OCCLUDED = 0x10,
        FRAME_MOVABLE = 0x100,
        FRAME_RESIZABLE = 0x200,
        FRAME_DISABLED = 0x400,
        FRAME_DEFER_PROTECTION_QUERY = 0x800,
        FRAME_USER_PLACED = 0x1000,
        FRAME_BEING_SCROLLED = 0x2000,
        FRAME_SCROLL_CHILD = 0x4000,
        FRAME_ALLOW_ATTRIBUTE_CHANGES = 0x8000,
        // Set by button construction; no broader purpose is claimed.
        FRAME_BUTTON_CONSTRUCTION_TAG = 0x10000,
        FRAME_HIDE_SCRIPT_DEPTH = 0x40000,
        FRAME_DONT_SAVE_POSITION = 0x80000,
        FRAME_MOVABLE_OR_RESIZABLE_MASK = 0x300,
    };

    enum INITIALIZED_STATE : uint32_t {
        // STATE_UNKNOWN = 0,
        STATE_INITIALIZED = 1,
        STATE_DELETED = 3,
    };

    private:
    static int32_t s_frameCount;
    static int32_t s_metatable;
    static const char* const s_objectTypeName;
    static CDataAllocator s_simpleFrameHeap;
    static void* Alloc(size_t bytes); // (inferred)
    friend CSimpleFrame* Create_SimpleFrame(CSimpleFrame* parent);

    public:
    static int32_t s_objectType;

    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    bool IsInitialized() const { return m_initialized_state == INITIALIZED_STATE::STATE_INITIALIZED; }
    bool IsVisible() const { return m_isVisible != 0; }
    bool IsDeleted() const { return m_initialized_state == INITIALIZED_STATE::STATE_DELETED; } // (inferred)

    CSimpleTop* m_simpleTop;
    CSimpleFrame* m_hoverFrame;
    CSimpleTitleRegion* m_titleRegion;
    protected:
    INITIALIZED_STATE m_initialized_state;
    public:
    int32_t m_id;
    uint32_t m_frameFlags;
    float m_frameScale;
    uint8_t m_alpha;
    uint8_t m_parentAlpha;
    uint8_t m_animSavedAlpha;
    uint8_t m_animating : 1;
    uint8_t m_animAlpha : 1;
    uint32_t unused_00C0;
    float m_depth;
    float m_parentDepth;
    uint32_t m_ignoreDepth;
    uint32_t m_strata;
    int32_t m_level;
    uint32_t m_eventmask;
    uint32_t m_isShown;
    private:
    uint32_t m_isVisible;
    public:
    CRect m_hitRect;
    CRect m_hitRectInsets;
    CRect m_clampRectInsets;
    uint32_t m_highlightLocked;
    uint32_t m_dragButtons;
    uint32_t m_isMouseDown;
    uint32_t m_isMouseDragging;
    uint32_t m_mouseDragButton;
    C2Vector m_mousePosition;
    private:
    uint32_t m_loading;

    public:
    FrameScript_Object::ScriptIx m_onLoad;
    FrameScript_Object::ScriptIx m_onSizeChanged;
    FrameScript_Object::ScriptIx m_onUpdate;
    FrameScript_Object::ScriptIx m_onShow;
    FrameScript_Object::ScriptIx m_onHide;
    FrameScript_Object::ScriptIx m_onCursorEnter;
    FrameScript_Object::ScriptIx m_onCursorExit;
    FrameScript_Object::ScriptIx m_onMouseDown;
    FrameScript_Object::ScriptIx m_onMouseUp;
    FrameScript_Object::ScriptIx m_onMouseWheel;
    FrameScript_Object::ScriptIx m_onDragStart;
    FrameScript_Object::ScriptIx m_onDragStop;
    FrameScript_Object::ScriptIx m_onReceiveDrag;
    FrameScript_Object::ScriptIx m_onChar;
    FrameScript_Object::ScriptIx m_onKeyDown;
    FrameScript_Object::ScriptIx m_onKeyUp;
    FrameScript_Object::ScriptIx m_onAttributeChanged;
    FrameScript_Object::ScriptIx m_onEnable;
    FrameScript_Object::ScriptIx m_onDisable;
    TSHashTable<FRAMEATTR, HASHKEY_STRI> m_attributes;
    uint32_t m_drawLayerEnabled [NUM_SIMPLEFRAME_DRAWLAYERS];
    CBackdropGenerator* m_backdropGenerator;
    TSExplicitList<CSimpleRegion, offsetof(CSimpleRegion, m_regionLink)> m_regions;
    TSExplicitList<CSimpleRegion, offsetof(CSimpleRegion, m_layerLink)> m_drawLayers [NUM_SIMPLEFRAME_DRAWLAYERS];
    uint32_t m_batchDirty;
    CRenderBatch* m_renderBatch [NUM_SIMPLEFRAME_DRAWLAYERS];
    TSExplicitList<CRenderBatch, offsetof(CRenderBatch, m_renderLink)> m_renderList;
    TSList<SIMPLEFRAMENODE> m_children;
    TSLink<CSimpleFrame> m_framesLink;
    TSLink<CSimpleFrame> m_destroyedLink;
    TSLink<CSimpleFrame> m_strataLink;

    bool IsLoading() const { // (inferred)
        return this->m_loading != 0;
    }

    virtual ~CSimpleFrame();
    virtual int32_t GetScriptMetaTable();
    virtual FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data);
    virtual bool IsA(int32_t type);
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void SetParent(CSimpleFrame* parent);
    virtual bool IsDragging();
    virtual void PreOnAnimUpdate();
    virtual void StopAnimating();
    virtual void AnimActivated(CSimpleAnimGroup* group, int32_t first, BOOL hasAlpha);
    virtual void AnimDeactivated(CSimpleAnimGroup* group, int32_t last);
    virtual void AddAnimTranslation(const C2Vector& translation);
    virtual void AddAnimRotation(FRAMEPOINT origin, const C2Vector& offset, float radians);
    virtual void AddAnimScale(FRAMEPOINT origin, const C2Vector& offset, const C2Vector& scale);
    virtual void AddAnimAlpha(int16_t alpha);
    virtual void PreLoadXML(XMLNode* node, CStatus* status);
    virtual void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse);
    virtual void PostLoadXML(XMLNode* node, CStatus* status);
    virtual void UnregisterRegion(CSimpleRegion* region);
    virtual bool GetBoundsRect(CRect& rect);
    virtual void StoreAnimPosition();
    virtual void ResetAnimPosition();
    virtual void OnLayerShow();
    virtual void OnLayerHide();
    virtual void OnLayerUpdate(float elapsedSec);
    virtual int32_t OnLayerTrackUpdate(const CMouseEvent& evt);
    virtual void OnFrameRender(CRenderBatch* batch, uint32_t layer);
    virtual void OnFrameRender();
    virtual void OnScreenSizeChanged();
    virtual void OnFrameSizeChanged(float w, float h);
    virtual void OnLayerCursorEnter(int32_t motion);
    virtual void OnLayerCursorExit(int32_t motion, BOOL releaseMouse);
    virtual int32_t OnLayerIme(const CImeEvent& evt);
    virtual int32_t OnLayerKeyDownRepeat(const CKeyEvent& evt);
    virtual int32_t OnLayerChar(const CCharEvent& evt);
    virtual int32_t OnLayerKeyDown(const CKeyEvent& evt);
    virtual int32_t OnLayerKeyUp(const CKeyEvent& evt);
    virtual int32_t OnLayerMouseDown(const CMouseEvent& evt, const char* btn);
    virtual int32_t OnLayerMouseUp(const CMouseEvent& evt, const char* btn);
    virtual int32_t OnLayerMouseWheel(const CMouseEvent& evt);
    virtual void OnDragStart(const CMouseEvent& evt);
    virtual void OnDragStop(const CMouseEvent& evt);
    virtual void OnReceiveDrag(const CMouseEvent& evt);
    virtual void LockHighlight(int32_t lock);
    protected:
    virtual int32_t HideThis();
    virtual int32_t ShowThis();
    public:
    virtual bool UpdateScale(bool force);
    virtual void UpdateAlpha();
    virtual bool UpdateDepth(bool force);
    protected:
    virtual void ParentFrame(CSimpleFrame* child);
    virtual void UnparentFrame(CSimpleFrame* child);
    public:
    virtual void LoadXML(XMLNode* node, CStatus* status);
    virtual void PropagateProtectFlagToParent(uint32_t flag);
    virtual int32_t AreChildrenProtected(int32_t& deferred);
    virtual void GetClampRectInsets(float& left, float& right, float& top, float& bottom);
    virtual void OnFrameSizeChanged(const CRect& rect);

    CSimpleFrame(CSimpleFrame* parent);
    void AddFrameRegion(CSimpleRegion* region, uint32_t drawlayer);
    void AllowAttributeChanges(BOOL allow);
    int32_t AttributeChangesAllowed();
    void DisableDrawLayer(uint32_t drawLayer);
    void DisableEvent(CSimpleEventType event);
    int32_t DragBy(float offsetX, float offsetY, FRAMEPOINT point);
    void EnableDrawLayer(uint32_t drawlayer);
    void EnableEvent(CSimpleEventType eventType, int32_t priority);
    bool GetAttribute(const char* name, int32_t& luaRef);
    uint8_t GetEffectiveAlpha();
    int32_t GetHitRect(CRect& rect);
    void GetHitRectInsets(float& left, float& right, float& top, float& bottom);
    int32_t Hide();
    protected:
    void RunOnCharScript(const char* text); // (inferred)

    public:
    void LoadXML_Attributes(XMLNode* node, CStatus* status);
    void LoadXML_Layers(XMLNode* node, CStatus* status);
    void LoadXML_Scripts(XMLNode* node, CStatus* status);
    void LoadXMLInheritance(XMLNode* node, CStatus* status);
    int32_t Lower();
    void NotifyDelayedLoad();
    void NotifyDrawLayerChanged(uint32_t drawlayer);
    void NotifyScrollParent();
    void Raise();
    void RegisterForEvents(BOOL reregister);
    void RegisterRegion(CSimpleRegion* region);
    void RemoveFrameRegion(CSimpleRegion* region, uint32_t drawlayer);
    void RunOnAttributeChangedScript(const char* name, int32_t luaRef);
    void RunOnEnterScript(int32_t motion);
    void RunOnKeyUpScript(const char* key);
    void RunOnLeaveScript(int32_t motion);
    void RunOnMouseWheelScript(int32_t delta);
    void RunOnSizeChangedScript(float width, float height);
    void SetAttribute(const char* name, int32_t luaRef);
    void SetBackdrop(CBackdropGenerator* backdrop);
    void SetBeingScrolled(int32_t scrolled, int32_t scrollChild);
    void SetClampRectInsets(float left, float right, float top, float bottom);
    void SetFrameAlpha(uint8_t alpha);
    bool SetFrameDepth(float depth, bool force);
    void SetFrameFlag(uint32_t flag, int32_t on);
    void SetFrameLevel(int32_t level, int32_t shiftChildren);
    bool SetFrameScale(float scale, bool force);
    void SetFrameStrata(FRAME_STRATA strata);
    void SetHitRectInsets(float left, float right, float top, float bottom);
    int32_t Show();
    int32_t TestHitRect(const C2Vector& pt);
    void UnregisterForEvents(BOOL reregister);
};

inline void CSimpleFrame::RunOnCharScript(const char* text) {
    STORM_ASSERT(!m_loading);

    if (this->m_onChar.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushstring(L, text);
        this->RunScript(this->m_onChar, 1, nullptr);
    }
}

#endif
