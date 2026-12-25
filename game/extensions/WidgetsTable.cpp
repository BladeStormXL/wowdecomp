#include "game/extensions/Common.h"
#include "engine/base/Coordinate.h"
#include "engine/math/cmath.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/frames/CSimpleRender.h"
#include "engine/ui/regions/CSimpleFont.h"
#include "engine/ui/regions/CSimpleRegion.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/script/FrameScript.h"
#include "third-party/lua-5.1/src/lobject.h"
#include "third-party/lua-5.1/src/lstate.h"
#include "third-party/lua-5.1/src/ltable.h"
#include <vector>

// The table "widgets": numbers that stand for the objects behind the script tables, and what the script methods
// answer about them, read without a script.
//
// An object knows the slot of its number, so that its destructor ends the number with one test and an object nobody
// asked about pays nothing more.

namespace ExtensionTables {
    struct Widget {
        uint64_t number; // 0: the slot is free
        FrameScript_Object* object;
    };

    static std::vector<Widget> s_widgets;
    static std::vector<uint32_t> s_widgetsFree;

    static void End(FrameScript_Object* object) {
        uint32_t slot = object->m_handle - 1;
        object->m_handle = 0;

        if (slot < s_widgets.size() && s_widgets[slot].object == object) {
            s_widgets[slot] = { 0, nullptr };
            s_widgetsFree.push_back(slot);
        }
    }

    static void EndAll() {
        for (Widget& widget : s_widgets) {
            if (widget.object) {
                widget.object->m_handle = 0;
            }
        }

        s_widgets.clear();
        s_widgetsFree.clear();
    }

    // The number of an object, a new one the first time.
    static uint64_t Give(FrameScript_Object* object) {
        if (object->m_handle) {
            return s_widgets[object->m_handle - 1].number;
        }

        size_t slot = s_widgetsFree.empty() ? s_widgets.size() : s_widgetsFree.back();
        uint64_t number = NewNumber(slot);

        if (!number) {
            return 0;
        }

        if (slot == s_widgets.size()) {
            s_widgets.push_back({ number, object });
        } else {
            s_widgetsFree.pop_back();
            s_widgets[slot] = { number, object };
        }

        object->m_handle = static_cast<uint32_t>(slot) + 1;
        return number;
    }

    uint64_t WidgetNumber(FrameScript_Object* object) {
        return object ? Give(object) : 0;
    }

    FrameScript_Object* WidgetObject(uint64_t number) {
        uint32_t slot = NumberSlot(number);
        return number && slot < s_widgets.size() && s_widgets[slot].number == number ? s_widgets[slot].object : nullptr;
    }

    // The object of a number that is still its own; null for every other number, and off the main thread.
    static FrameScript_Object* Find(uint64_t number) {
        if (!number || !OnMainThread() || !FrameScript_GetContext()) {
            return nullptr;
        }

        return WidgetObject(number);
    }

    // ---- What an object is. A font is not a script object as the others are: the two families share only their base.

    static CSimpleFont* Font(FrameScript_Object* object) {
        return object && object->IsA(CSimpleFont::GetObjectType()) ? static_cast<CSimpleFont*>(object) : nullptr;
    }

    static CScriptObject* Object(FrameScript_Object* object) {
        return object && object->IsA(CScriptObject::GetObjectType()) ? static_cast<CScriptObject*>(object) : nullptr;
    }

    static CScriptRegion* Region(FrameScript_Object* object) {
        return object && object->IsA(CScriptRegion::GetObjectType()) ? static_cast<CScriptRegion*>(static_cast<CScriptObject*>(object)) : nullptr;
    }

    static CSimpleFrame* Frame(FrameScript_Object* object) {
        return object && object->IsA(CSimpleFrame::GetObjectType()) ? static_cast<CSimpleFrame*>(static_cast<CScriptObject*>(object)) : nullptr;
    }

    // A texture or a font string: the regions that are drawn.
    static CSimpleRegion* Drawn(FrameScript_Object* object) {
        if (object && (object->IsA(CSimpleTexture::GetObjectType()) || object->IsA(CSimpleFontString::GetObjectType()))) {
            return static_cast<CSimpleRegion*>(static_cast<CScriptObject*>(object));
        }

        return nullptr;
    }

    // ---- The table

    static uint64_t ApiFromScript(void* state, int index) {
        lua_State* L = OfContext(state);

        if (!L || !StackIndex(L, index) || lua_type(L, index) != LUA_TTABLE) {
            return 0;
        }

        // Read in the table itself: no value is pushed, so no taint moves and no metamethod has a say.
        const Table* table = static_cast<const Table*>(lua_topointer(L, index));
        const TValue* value = luaH_getnum(const_cast<Table*>(table), 0);

        if (!ttislightuserdata(value) || !pvalue(value)) {
            return 0;
        }

        FrameScript_Object* object = static_cast<FrameScript_Object*>(pvalue(value));
        return Object(object) || Font(object) ? Give(object) : 0;
    }

    struct Push {
        FrameScript_Object* object;
        int ref;
        bool done;
    };

    // An object nobody asked the table of has none yet: it is made on the context, as for any script.
    static void TableBody(lua_State* context, void* user) {
        Push* push = static_cast<Push*>(user);

        if (lua_checkstack(context, 4)) {
            push->ref = push->object->GetLuaObjectRef();
            push->done = true;
        }
    }

    static void PushBody(lua_State* L, void* user) {
        Push* push = static_cast<Push*>(user);

        if (lua_checkstack(L, 1)) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, push->ref);
            push->done = true;
        }
    }

    static int ApiPush(void* state, uint64_t widget) {
        lua_State* L = OfContext(state);
        FrameScript_Object* object = Find(widget);

        if (!L || !object) {
            return 0;
        }

        Taint found = TaintNow();
        lua_State* context = FrameScript_GetContext();
        int top = lua_gettop(L);
        int contextTop = lua_gettop(context);
        Push push = { object, LUA_NOREF, false };
        bool made = Guarded(context, TableBody, &push) && push.done;
        push.done = false;

        if (!made || !Guarded(L, PushBody, &push) || !push.done) {
            // The memory ran out in the middle: stacks and taint as found.
            lua_settop(context, contextTop);
            lua_settop(L, top);
            TaintSet(found);
            return 0;
        }

        return 1;
    }

    static int ApiAlive(uint64_t widget) {
        return Find(widget) != nullptr;
    }

    static const char* ApiType(uint64_t widget) {
        FrameScript_Object* found = Find(widget);

        if (CSimpleFont* font = Font(found)) {
            return font->GetObjectTypeName();
        }

        CScriptObject* object = Object(found);
        return object ? object->GetObjectTypeName() : nullptr;
    }

    static int ApiIsType(uint64_t widget, const char* type) {
        FrameScript_Object* found = Find(widget);

        if (!type) {
            return 0;
        }

        if (CSimpleFont* font = Font(found)) {
            return font->IsA(type);
        }

        CScriptObject* object = Object(found);
        return object && object->IsA(type);
    }

    static const char* ApiName(uint64_t widget) {
        FrameScript_Object* object = Find(widget);
        const char* name = object ? object->GetName() : nullptr;
        return name && *name ? name : nullptr;
    }

    static uint64_t ApiParent(uint64_t widget) {
        CScriptObject* object = Object(Find(widget));
        CScriptObject* parent = object ? object->GetScriptObjectParent() : nullptr;
        return parent ? Give(parent) : 0;
    }

    static int ApiShown(uint64_t widget) {
        FrameScript_Object* object = Find(widget);

        if (CSimpleFrame* frame = Frame(object)) {
            return frame->m_isShown != 0;
        }

        CSimpleRegion* region = Drawn(object);
        return region && region->m_shown;
    }

    static int ApiVisible(uint64_t widget) {
        FrameScript_Object* object = Find(widget);

        if (CSimpleFrame* frame = Frame(object)) {
            return frame->IsVisible();
        }

        CSimpleRegion* region = Drawn(object);
        return region && region->m_visible;
    }

    static void ResizeBody(lua_State*, void* user) {
        static_cast<CScriptRegion*>(user)->Resize(1);
    }

    static int ApiRect(uint64_t widget, float* left, float* bottom, float* width, float* height) {
        CScriptRegion* region = Region(Find(widget));

        if (!region) {
            return 0;
        }

        if (region->IsResizePending()) {
            // The layout runs the scripts of the frames whose size changes: they may destroy anything, this region
            // included, and they run with their own taint. The client prepares each of these calls outside any
            // protected call, where a step of the collector could run a finalizer that raises: the collector is
            // stopped for the layout, and what the memory running out would raise is caught.
            Taint found = TaintNow();
            Guarded(FrameScript_GetContext(), ResizeBody, region);
            TaintSet(found);
            AsideKeep();
            region = Region(Find(widget));

            if (!region) {
                return 0;
            }
        }

        CRect rect = { 0.0f, 0.0f, 0.0f, 0.0f };

        if (!region->GetRect(&rect)) {
            return 0;
        }

        // The very operations of GetRect, in their order: the answers are the same to the last bit.
        float scale = 1.0f / region->m_layoutScale;

        if (left) {
            *left = DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * scale * rect.minX);
        }

        if (bottom) {
            *bottom = DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * scale * rect.minY);
        }

        if (width) {
            float size = rect.maxX - rect.minX;
            *width = DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * scale * size);
        }

        if (height) {
            float size = rect.maxY - rect.minY;
            *height = DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * scale * size);
        }

        return 1;
    }

    static float ApiScale(uint64_t widget) {
        CSimpleFrame* frame = Frame(Find(widget));
        return frame ? frame->m_layoutScale : 0.0f;
    }

    static float ApiAlpha(uint64_t widget) {
        FrameScript_Object* object = Find(widget);

        if (CSimpleFrame* frame = Frame(object)) {
            return static_cast<float>(frame->m_alpha / 255.0);
        }

        if (CSimpleRegion* region = Drawn(object)) {
            CImVector color;
            region->GetVertexColor(color);
            return color.a * ONE_OVER_255;
        }

        CSimpleFont* font = Font(object);
        return font ? font->m_color.a * 0.00392156f : 0.0f;
    }

    void WidgetsContextClosed() {
        EndAll();
    }

    void WidgetsForget() {
        StopServing();
        EndAll();
    }

    void WidgetsPublish() {
        FrameScript_Object::s_handleEnd = End;
    }

    const ext_widgets_api g_widgets = {
        sizeof(ext_widgets_api),
        EXT_WIDGETS_VERSION,
        ApiFromScript,
        ApiPush,
        ApiAlive,
        ApiType,
        ApiIsType,
        ApiName,
        ApiParent,
        ApiShown,
        ApiVisible,
        ApiRect,
        ApiScale,
        ApiAlpha,
    };
}
