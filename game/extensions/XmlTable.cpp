#include "game/extensions/Common.h"
#include "engine/storm/storm.h"
#include "engine/ui/animations/CSimpleAnim.h"
#include "engine/ui/animations/CSimpleAnimGroup.h"
#include "engine/ui/frames/CSimpleRender.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/FrameXML.h"
#include "engine/ui/xml/LoadListener.h"
#include "engine/ui/xml/XMLTree.h"
#include "game/ecs/Ecs.h"
#include "third-party/lua-5.1/src/ldo.h"
#include "third-party/lua-5.1/src/lstate.h"
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

// The table "xml": the interface files while the client loads them. The tree of a file after its parse, the moments of
// each object made from an element, one more template on an object, another source for a script file.

namespace ExtensionTables {
    struct XmlCall {
        // set_parsed: the tree that may be changed, and what was taken out of it. Null in the other calls.
        XMLNode* root = nullptr;
        std::vector<XMLNode*> removed;
        // set_element: the moment, 0 in the other calls, its object, and what was in place where the client told it.
        uint32_t moment = 0;
        uint64_t widget = 0;
        CStatus* status = nullptr;
        Taint taint = {};
    };

    static void (*s_parsed)(const char* file, ext_xml_node* root);
    static void (*s_element)(uint32_t moment, uint64_t widget, const ext_xml_node* node);
    static int (*s_source)(const char* file, const char* text, size_t size, const char** other, size_t* otherSize);

    // The DLL knows a node by its address only.
    static ext_xml_node* Handle(XMLNode* node) {
        return static_cast<ext_xml_node*>(static_cast<void*>(node));
    }

    // Null outside every call: a node kept from an earlier one is never looked at.
    static XMLNode* Node(ext_xml_node* node) {
        return OnMainThread() && g_xmlCall ? static_cast<XMLNode*>(static_cast<void*>(node)) : nullptr;
    }

    static XMLNode* Node(const ext_xml_node* node) {
        return Node(const_cast<ext_xml_node*>(node));
    }

    // ---- The calls of the DLL

    struct Work {
        XmlCall& call;
        const char* what;
        void (*body)(void* user);
        void* user;
    };

    static void WorkBody(lua_State*, void* user) {
        Work* work = static_cast<Work*>(user);
        work->body(work->user);
    }

    static void WorkAside(void* user) {
        Work* work = static_cast<Work*>(user);
        lua_State* L = FrameScript_GetContext();
        g_xmlCall = &work->call;

        if (!L) {
            work->body(work->user);
            return;
        }

        int top = lua_gettop(L);

        // An error would jump over the load of the file and leave its templates marked as being loaded.
        if (luaD_pcall(L, WorkBody, work, savestack(L, L->top), 0)) {
            const char* text = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "an error without a text";
            std::string line = std::string("xml: a script error left the function of ") + work->what + ": " + text;
            Ecs::ExtensionHostLog(EXT_LOG_ERROR, line.c_str());
        }

        // The loader passes values to the script files by their place on the stack: what the DLL left there goes.
        lua_settop(L, top);
    }

    // Calls the DLL as the code of the client, with `call` as the one that runs.
    static void Tell(XmlCall& call, const char* what, void (*body)(void* user), void* user) {
        Work work = { call, what, body, user };
        RunAside(WorkAside, &work);
    }

    struct ParsedWork {
        const char* file;
        XMLNode* root;
    };

    static void ParsedBody(void* user) {
        ParsedWork* work = static_cast<ParsedWork*>(user);
        s_parsed(work->file, Handle(work->root));
    }

    static void Parsed(const char* file, XMLNode* root) {
        if (!s_parsed || !root || !OnMainThread()) {
            return;
        }

        XmlCall call;
        call.root = root;
        ParsedWork work = { file, root };
        Tell(call, "set_parsed", ParsedBody, &work);

        for (XMLNode* node : call.removed) {
            node->Recycle();
        }
    }

    struct ElementWork {
        uint32_t moment;
        uint64_t widget;
        XMLNode* node;
    };

    static void ElementBody(void* user) {
        ElementWork* work = static_cast<ElementWork*>(user);
        s_element(work->moment, work->widget, Handle(work->node));
    }

    static bool Alive(uint64_t number) {
        return WidgetObject(number) != nullptr;
    }

    static bool Element(LoadListener::Moment moment, uint64_t widget, XMLNode* node, CStatus* status) {
        // An object no number was left for is loaded without a word.
        if (!widget) {
            return true;
        }

        if (!Alive(widget)) {
            return false;
        }

        if (!s_element || !OnMainThread()) {
            return true;
        }

        XmlCall call;
        call.moment = moment;
        call.widget = widget;
        call.status = status;
        call.taint = TaintNow();
        ElementWork work = { moment, widget, node };
        Tell(call, "set_element", ElementBody, &work);
        return Alive(widget);
    }

    // True for a name that leads into the folder WTF: there lies what the scripts of the player saved, and no code. The
    // name is read as the system does: either slash, `.` and `..`, points and spaces at the end of a folder, a stream.
    static bool UnderWtf(const char* file) {
        std::vector<std::string_view> folders;
        std::string_view name = file;
        // Where the name does not start in the folder of the game, any folder of it may be that one.
        bool outside = !name.empty() && (name[0] == '\\' || name[0] == '/' || name.find(':') == 1);

        if (name.find(':') == 1) {
            name.remove_prefix(2);
        }

        for (size_t from = 0; from <= name.size();) {
            size_t end = name.find_first_of("\\/", from);
            end = end == std::string_view::npos ? name.size() : end;
            std::string_view folder = name.substr(from, end - from);
            from = end + 1;

            if (folder == "..") {
                if (folders.empty()) {
                    outside = true;
                } else {
                    folders.pop_back();
                }

                continue;
            }

            bool here = folder.empty() || folder == ".";
            folder = folder.substr(0, folder.find(':', 1));

            while (!folder.empty() && (folder.back() == '.' || folder.back() == ' ')) {
                folder.remove_suffix(1);
            }

            if (!folder.empty()) {
                folders.push_back(folder);
            } else if (!here) {
                // Nothing but points and spaces: it may lead anywhere.
                outside = true;
            }
        }

        for (std::string_view folder : folders) {
            if (folder.size() == 3 && !SStrCmpI(folder.data(), "WTF", 3)) {
                return true;
            }

            if (!outside) {
                return false;
            }
        }

        return false;
    }

    struct SourceWork {
        const char* file;
        const char* text;
        size_t size;
        char* other;
        size_t otherSize;
    };

    static void SourceBody(void* user) {
        SourceWork* work = static_cast<SourceWork*>(user);
        const char* other = nullptr;
        size_t size = 0;

        if (!s_source(work->file, work->text, work->size, &other, &size) || !other) {
            return;
        }

        // Copied now: while it is compiled a finalizer may run, and call the DLL that holds it.
        work->other = static_cast<char*>(SMemAlloc(size + 1, __FILE__, __LINE__, 0));
        memcpy(work->other, other, size);
        work->other[size] = '\0';
        work->otherSize = size;
    }

    static char* Source(const char* file, const char* text, size_t size, size_t* otherSize) {
        if (!s_source || !OnMainThread() || UnderWtf(file)) {
            return nullptr;
        }

        XmlCall call;
        SourceWork work = { file, text, size, nullptr, 0 };
        Tell(call, "set_source", SourceBody, &work);
        *otherSize = work.otherSize;
        return work.other;
    }

    // ---- What the DLL gives

    static void ApiSetParsed(void (*fn)(const char* file, ext_xml_node* root)) {
        if (OnMainThread()) {
            s_parsed = fn;
            LoadListener::g_parsed = fn ? Parsed : nullptr;
        }
    }

    static void ApiSetElement(void (*fn)(uint32_t moment, uint64_t widget, const ext_xml_node* node)) {
        if (OnMainThread()) {
            s_element = fn;
            LoadListener::g_elements = fn != nullptr;
        }
    }

    static void ApiSetSource(int (*fn)(const char* file, const char* text, size_t size, const char** other, size_t* otherSize)) {
        if (OnMainThread()) {
            s_source = fn;
            LoadListener::g_source = fn ? Source : nullptr;
        }
    }

    // ---- The nodes, read

    static const char* ApiName(const ext_xml_node* handle) {
        XMLNode* node = Node(handle);
        return node ? node->m_name.m_str : nullptr;
    }

    static const char* ApiText(const ext_xml_node* handle) {
        XMLNode* node = Node(handle);
        return node ? node->m_body : nullptr;
    }

    static const char* ApiAttribute(const ext_xml_node* handle, const char* key) {
        XMLNode* node = Node(handle);
        return node && key ? node->GetAttributeByName(key) : nullptr;
    }

    static int ApiAttributeAt(const ext_xml_node* handle, uint32_t index, const char** key, const char** value) {
        XMLNode* node = Node(handle);

        if (!node || index >= node->m_attributes.Count()) {
            return 0;
        }

        if (key) {
            *key = node->m_attributes[index].m_name.m_str;
        }

        if (value) {
            *value = node->m_attributes[index].m_value.m_str;
        }

        return 1;
    }

    static ext_xml_node* ApiParent(const ext_xml_node* handle) {
        XMLNode* node = Node(handle);
        return node ? Handle(node->m_parent) : nullptr;
    }

    static ext_xml_node* ApiFirstChild(const ext_xml_node* handle) {
        XMLNode* node = Node(handle);
        return node ? Handle(node->m_child) : nullptr;
    }

    static ext_xml_node* ApiNext(const ext_xml_node* handle) {
        XMLNode* node = Node(handle);
        return node ? Handle(node->m_next) : nullptr;
    }

    // ---- The nodes, changed

    static bool Under(const XMLNode* node, const XMLNode* top) {
        while (node && node != top) {
            node = node->m_parent;
        }

        return node != nullptr;
    }

    // The node when it is of the tree that may be changed.
    static XMLNode* Changed(const ext_xml_node* handle) {
        XMLNode* node = Node(handle);
        return node && g_xmlCall->root && Under(node, g_xmlCall->root) ? node : nullptr;
    }

    // The parent when it is of that tree and `before` null or one of its children.
    static XMLNode* Place(ext_xml_node* parentHandle, ext_xml_node* beforeHandle) {
        XMLNode* parent = Changed(parentHandle);
        XMLNode* before = Node(beforeHandle);
        return parent && (!before || before->m_parent == parent) ? parent : nullptr;
    }

    static int ApiSetName(ext_xml_node* handle, const char* name) {
        XMLNode* node = Changed(handle);

        if (!node || !name || !*name) {
            return 0;
        }

        node->m_name.Copy(name);
        return 1;
    }

    static int ApiSetText(ext_xml_node* handle, const char* text) {
        XMLNode* node = Changed(handle);

        if (!node) {
            return 0;
        }

        node->SetBody(text, text ? static_cast<uint32_t>(strlen(text)) : 0);
        return 1;
    }

    static int ApiSetAttribute(ext_xml_node* handle, const char* key, const char* value) {
        XMLNode* node = Changed(handle);

        if (!node || !key || !*key) {
            return 0;
        }

        if (value) {
            node->SetAttribute(key, value);
        } else {
            node->RemoveAttribute(key);
        }

        return 1;
    }

    static ext_xml_node* ApiAdd(ext_xml_node* parentHandle, ext_xml_node* before, const char* name) {
        XMLNode* parent = Place(parentHandle, before);

        if (!parent || !name || !*name) {
            return nullptr;
        }

        XMLNode* node = XMLNode::Create(parent, name);
        node->Insert(parent, Node(before));
        return Handle(node);
    }

    static ext_xml_node* ApiCopy(const ext_xml_node* handle, ext_xml_node* parentHandle, ext_xml_node* before) {
        XMLNode* source = Changed(handle);
        XMLNode* parent = Place(parentHandle, before);

        if (!source || !parent) {
            return nullptr;
        }

        // Whole before it is put in its place, which may be inside what is copied.
        XMLNode* node = source->Clone();
        node->Insert(parent, Node(before));
        return Handle(node);
    }

    static int ApiMove(ext_xml_node* handle, ext_xml_node* parentHandle, ext_xml_node* beforeHandle) {
        XMLNode* node = Changed(handle);
        XMLNode* parent = Place(parentHandle, beforeHandle);

        // The root is above every place.
        if (!node || !parent || Under(parent, node)) {
            return 0;
        }

        XMLNode* before = Node(beforeHandle);

        // Before itself: where it is.
        if (before != node) {
            node->Detach();
            node->Insert(parent, before);
        }

        return 1;
    }

    static int ApiRemove(ext_xml_node* handle) {
        XMLNode* node = Changed(handle);

        if (!node || node == g_xmlCall->root) {
            return 0;
        }

        node->Detach();
        g_xmlCall->removed.push_back(node);
        return 1;
    }

    // ---- One more template

    struct TemplateWork {
        FrameScript_Object* object;
        XMLNode* node;
        CStatus* status;
        Taint taint;
        bool done;
    };

    static bool Loadable(FrameScript_Object* object) {
        return object && (object->IsA(CSimpleTexture::GetObjectType()) || object->IsA(CSimpleFontString::GetObjectType()) || object->IsA(CSimpleAnimGroup::GetObjectType()) || object->IsA(CSimpleAnim::GetObjectType()));
    }

    static void LevelBody(lua_State*, void* user) {
        TemplateWork* work = static_cast<TemplateWork*>(user);
        CScriptObject* object = static_cast<CScriptObject*>(work->object);

        if (object->IsA(CSimpleTexture::GetObjectType())) {
            work->done = LoadListener::Level(static_cast<CSimpleTexture*>(object), work->node, work->status);
        } else if (object->IsA(CSimpleFontString::GetObjectType())) {
            work->done = LoadListener::Level(static_cast<CSimpleFontString*>(object), work->node, work->status);
        } else if (object->IsA(CSimpleAnimGroup::GetObjectType())) {
            work->done = LoadListener::Level(static_cast<CSimpleAnimGroup*>(object), work->node, work->status);
        } else {
            work->done = LoadListener::Level(static_cast<CSimpleAnim*>(object), work->node, work->status);
        }
    }

    static void TemplateBody(lua_State* L, void* user) {
        TemplateWork* work = static_cast<TemplateWork*>(user);

        if (!lua_checkstack(L, LUA_MINSTACK)) {
            return;
        }

        // The handler is pushed as the code of the client: it may be of an addon, whose taint is not the one of the load.
        lua_rawgeti(L, LUA_REGISTRYINDEX, FrameScript_GetErrorHandlerReference());
        ptrdiff_t handler = savestack(L, L->top - 1);
        TaintSet(work->taint);
        luaD_pcall(L, LevelBody, work, savestack(L, L->top), handler);
    }

    static int ApiLoadTemplate(uint64_t widget, const char* name) {
        lua_State* L = OnMainThread() ? FrameScript_GetContext() : nullptr;
        const XmlCall* call = g_xmlCall;

        if (!L || !call || !name || !*name || call->widget != widget || (call->moment != EXT_XML_BEFORE && call->moment != EXT_XML_AFTER)) {
            return 0;
        }

        FrameScript_Object* object = WidgetObject(widget);

        if (!Loadable(object)) {
            return 0;
        }

        const char* taint = nullptr;
        bool locked = false;
        XMLNode* node = FrameXML_AcquireHashNode(name, taint, locked);

        if (!node || locked) {
            return 0;
        }

        // The taint here is most often the one set aside for the call, which says nothing: the one of the moment does.
        Taint found = TaintNow();
        const char* tag = lua_gctag;
        const char* moment = call->taint.tainted ? call->taint.tainted : found.tainted;
        TemplateWork work = { object, node, call->status, { taint ? taint : moment, call->taint.expected + 1, 0 }, false };
        int top = lua_gettop(L);
        TaintSet({ nullptr, 0, 0 });

        if (taint) {
            lua_gctag = taint;
        }

        Guarded(L, TemplateBody, &work);
        lua_gctag = tag;
        FrameXML_ReleaseHashNode(name);
        lua_settop(L, top);
        TaintSet(found);
        return work.done;
    }

    // ---- The start and the end

    void XmlPublish() {
        LoadListener::g_calls = { WidgetNumber, Alive, Element };
    }

    void XmlForget() {
        StopServing();
        s_parsed = nullptr;
        s_element = nullptr;
        s_source = nullptr;
        LoadListener::g_parsed = nullptr;
        LoadListener::g_elements = false;
        LoadListener::g_source = nullptr;
    }

    const ext_xml_api g_xml = {
        sizeof(ext_xml_api),
        EXT_XML_VERSION,
        ApiSetParsed,
        ApiSetElement,
        ApiSetSource,
        ApiName,
        ApiText,
        ApiAttribute,
        ApiAttributeAt,
        ApiParent,
        ApiFirstChild,
        ApiNext,
        ApiSetName,
        ApiSetText,
        ApiSetAttribute,
        ApiAdd,
        ApiCopy,
        ApiMove,
        ApiRemove,
        ApiLoadTemplate,
    };
}
