// The table "xml": interface files loaded by the client itself, with its frames and its regions, on a graphics device that
// draws nothing.
#include <windows.h>
#include <chrono>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>
#include "engine/base/Status.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/storm/crypto/MD5.h"
#include "engine/storm/storm.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "engine/ui/frames/SimpleFrameScript.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/FrameXML.h"
#include "engine/ui/xml/LoadListener.h"
#include "engine/ui/xml/XMLTree.h"
#include "third-party/lua-5.1/src/ldo.h"
#include "third-party/lua-5.1/src/lstate.h"
#include "tools/ext-tables-test/Checks.h"
#include "tools/ext-tables-test/Scripts.h"

using ExtensionTables::Taint;
using ExtensionTables::TaintNow;
using ExtensionTables::TaintSet;

static const ext_xml_api& s_xml = ExtensionTables::g_xml;
static const ext_widgets_api& s_widgets = ExtensionTables::g_widgets;
static const ext_lua_api& s_lua = ExtensionTables::g_lua;

// ---- The device

struct SilentDevice : CGxDevice {
    // Every device makes plain textures: the client counts on having one of each it asks for.
    SilentDevice() {
        this->m_caps.m_texTarget[GxTex_2d] = 1;
        this->m_caps.m_texMaxSize[GxTex_2d] = 1024;
    }

    void IRsSendToHw(EGxRenderState) override {}
    void* DeviceWindow() override { return nullptr; }
    void DeviceReadPixels(CiRect&, TSGrowableArray<CImVector>&) override {}
    void DeviceReadDepths(CiRect&, TSGrowableArray<float>&) override {}
    int32_t DeviceWM(EGxWM, uintptr_t, uintptr_t) override { return 0; }
    void CapsWindowSize(CRect& rect) override { rect = { 0.0f, 0.0f, 768.0f, 1024.0f }; }
    void CapsWindowSizeInScreenCoords(CRect& rect) override { this->CapsWindowSize(rect); }
    void PoolSizeSet(CGxPool*, uint32_t) override {}
    int32_t TexCopy(CGxTex*, const C2iVector&, const C2iVector&, const C2iVector&, uint32_t, uint32_t) override { return 0; }
    int32_t TexStretch(CGxTex*, const CiRect*, const CiRect*, uint32_t, uint32_t) override { return 0; }
    bool QueryBegin(CGxQuery*) override { return false; }
    bool QueryEnd(CGxQuery*) override { return false; }
    bool QueryGetParam(CGxQuery*, EGxQueryParam, uint32_t&) override { return false; }
    bool QueryGetData(CGxQuery*, uint32_t&) override { return false; }
    void ShaderCreate(CGxShader**, EGxShTarget, const char*, const char*, uint32_t) override {}
    void IShaderReload(CGxShader*, const char*, const char*) override {}
    void IShaderCreate(CGxShader*) override {}
};

// ---- The files

static const char* const s_archive = "archive.MPQ\\";

struct Sum {
    uint8_t bytes[16];

    bool operator==(const Sum& other) const {
        return !memcmp(this->bytes, other.bytes, sizeof(this->bytes));
    }
};

// Loads a file as the client does, as its own code or as the one of an addon.
static Sum LoadFile(const char* name, const char* taint = nullptr) {
    MD5_CTX md5;
    MD5Init(&md5);
    CStatus status;
    Taint found = TaintNow();
    // The files of an addon get its name and its table, which lies on the stack.
    lua_State* L = FrameScript_GetContext();
    int top = lua_gettop(L);
    lua_newtable(L);
    TaintSet({ taint, 0, 0 });
    CHECK(FrameXML_ProcessFile(name, taint, &md5, &status) == 1);
    CHECK(SameTaint(TaintNow(), { taint, 0, 0 }) && lua_gettop(L) == top + 1);
    TaintSet(found);
    lua_settop(L, top);
    Sum sum;
    MD5Final(sum.bytes, &md5);
    return sum;
}

static Sum LoadText(const char* name, const std::string& text, const char* taint = nullptr) {
    WriteFile(std::string(s_archive) + name, text.c_str());
    return LoadFile(name, taint);
}

static Sum LoadUi(const std::string& elements, const char* taint = nullptr) {
    return LoadText("Interface\\Xml\\Case.xml", "<Ui>" + elements + "</Ui>", taint);
}

// ---- The functions given to the table

static std::function<void(const char* file, ext_xml_node* root)> s_onParsed;
static std::function<void(uint32_t moment, uint64_t widget, const ext_xml_node* node)> s_onElement;
static std::function<int(const char* file, const char* text, size_t size, const char** other, size_t* otherSize)> s_onSource;

static void OnParsed(const char* file, ext_xml_node* root) {
    s_onParsed(file, root);
}

static void OnElement(uint32_t moment, uint64_t widget, const ext_xml_node* node) {
    s_onElement(moment, widget, node);
}

static int OnSource(const char* file, const char* text, size_t size, const char** other, size_t* otherSize) {
    return s_onSource(file, text, size, other, otherSize);
}

static void SetParsed(std::function<void(const char*, ext_xml_node*)> fn) {
    s_onParsed = std::move(fn);
    s_xml.set_parsed(OnParsed);
}

static void SetElement(std::function<void(uint32_t, uint64_t, const ext_xml_node*)> fn) {
    s_onElement = std::move(fn);
    s_xml.set_element(OnElement);
}

static void SetSource(std::function<int(const char*, const char*, size_t, const char**, size_t*)> fn) {
    s_onSource = std::move(fn);
    s_xml.set_source(OnSource);
}

static void SetNothing() {
    s_xml.set_parsed(nullptr);
    s_xml.set_element(nullptr);
    s_xml.set_source(nullptr);
}

// A node and all under it: Name{key=value}'text'(children).
static std::string Text(const ext_xml_node* node) {
    std::string text = s_xml.name(node);
    const char* key;
    const char* value;

    for (uint32_t index = 0; s_xml.attribute_at(node, index, &key, &value); index++) {
        text += (index ? "," : "{") + std::string(key) + "=" + value;
    }

    if (s_xml.attribute_at(node, 0, nullptr, nullptr)) {
        text += "}";
    }

    if (const char* body = s_xml.text(node)) {
        text += "'" + std::string(body) + "'";
    }

    if (ext_xml_node* child = s_xml.first_child(node)) {
        text += "(";

        for (; child; child = s_xml.next(child)) {
            CHECK(s_xml.parent(child) == node);
            text += Text(child) + (s_xml.next(child) ? " " : "");
        }

        text += ")";
    }

    return text;
}

static ext_xml_node* Child(const ext_xml_node* node, uint32_t index) {
    ext_xml_node* child = s_xml.first_child(node);

    for (; child && index; index--) {
        child = s_xml.next(child);
    }

    return child;
}

// ---- What the scripts of the cases tell

static std::vector<std::string> s_seen;

static int Note(lua_State* L) {
    s_seen.push_back(lua_tostring(L, 1));
    return 0;
}

static std::string Seen() {
    std::string text;

    for (const std::string& line : s_seen) {
        text += line + "\n";
    }

    s_seen.clear();
    return text;
}

// Notes the moments as "moment type widget:element", the widget by its name.
static void NoteElement(uint32_t moment, uint64_t widget, const ext_xml_node* node) {
    const char* name = s_widgets.name(widget);
    const char* element = node ? s_xml.attribute(node, "name") : nullptr;
    static const char* const s_moments[] = { "?", "before", "after", "whole" };
    s_seen.push_back(std::string(s_moments[moment <= 3 ? moment : 0]) + " " + s_widgets.type(widget) + " " + (name ? name : "-") + " : " + (node ? s_xml.name(node) : "null") + " " + (element ? element : "-"));
    // A tree is read there and never changed.
    CHECK(s_widgets.alive(widget) == 1);

    if (node) {
        ext_xml_node* changed = const_cast<ext_xml_node*>(node);
        CHECK(!s_xml.set_name(changed, "Other") && !s_xml.set_text(changed, "other") && !s_xml.set_attribute(changed, "name", "Other") && !s_xml.add(changed, nullptr, "Other"));
        CHECK(!s_xml.copy(node, changed, nullptr) && !s_xml.remove(changed) && !s_xml.move(changed, changed, nullptr));
    }
}

static bool Expect(const std::string& seen, const std::string& expected) {
    if (seen != expected) {
        printf("---- seen\n%s---- expected\n%s----\n", seen.c_str(), expected.c_str());
    }

    return seen == expected;
}

// ---- The tree

static void TreeCases() {
    Case("xml: a file read and parsed is shown whole, and read");
    {
        std::vector<std::string> files;
        std::string tree;
        bool read = false;
        SetParsed([&](const char* file, ext_xml_node* root) {
            files.push_back(file);
            tree += Text(root) + "\n";

            if (read) {
                return;
            }

            read = true;

            CHECK(!strcmp(s_xml.name(root), "Ui") && !s_xml.parent(root) && !s_xml.next(root) && !s_xml.text(root));
            ext_xml_node* script = s_xml.first_child(root);
            // Keys without case; the order of the file; nothing past the last.
            CHECK(!strcmp(s_xml.attribute(script, "SOME"), "one") && !strcmp(s_xml.attribute(script, "other"), "two") && !s_xml.attribute(script, "none") && !s_xml.attribute(script, nullptr));
            const char* key = "kept";
            const char* value = "kept";
            CHECK(s_xml.attribute_at(script, 1, &key, nullptr) == 1 && !strcmp(key, "Other") && s_xml.attribute_at(script, 1, nullptr, &value) == 1 && !strcmp(value, "two"));
            key = value = nullptr;
            CHECK(s_xml.attribute_at(script, 2, &key, &value) == 0 && !key && !value && s_xml.attribute_at(script, UINT32_MAX, &key, &value) == 0);
            CHECK(!strcmp(s_xml.text(script), "X_BODY = 1"));
            CHECK(!s_xml.name(nullptr) && !s_xml.text(nullptr) && !s_xml.attribute(nullptr, "a") && !s_xml.attribute_at(nullptr, 0, &key, &value) && !s_xml.parent(nullptr) && !s_xml.first_child(nullptr) && !s_xml.next(nullptr));
            // Before the first element.
            CHECK(Number("X_BODY") == -12345);
        });
        WriteFile("archive.MPQ\\Interface\\Xml\\Inner.xml", "<Ui><Script>X_INNER = X_BODY + 1</Script></Ui>");
        LoadUi("<Script Some=\"one\" Other=\"two\">X_BODY = 1</Script><Include file=\"Inner.xml\"/>");
        CHECK(files.size() == 2 && files[0] == "Interface\\Xml\\Case.xml" && files[1] == "Interface\\Xml\\Inner.xml");
        CHECK(Expect(tree, "Ui(Script{Some=one,Other=two}'X_BODY = 1' Include{file=Inner.xml})\nUi(Script'X_INNER = X_BODY + 1')\n"));
        CHECK(Number("X_BODY") == 1 && Number("X_INNER") == 2);

        // The files of a table of contents, those of an addon too, and no script file.
        files.clear();
        WriteFile("archive.MPQ\\Interface\\Xml\\List.toc", "Inner.xml\r\nPlain.lua\r\nCase.xml\r\n");
        WriteFile("archive.MPQ\\Interface\\Xml\\Plain.lua", "X_PLAIN = 1");
        MD5_CTX md5;
        MD5Init(&md5);
        CStatus status;
        Taint found = TaintNow();
        lua_newtable(FrameScript_GetContext());
        TaintSet({ "AddonX", 0, 0 });
        FrameXML_CreateFrames("Interface\\Xml\\List.toc", "AddonX", &md5, &status);
        TaintSet(found);
        lua_settop(FrameScript_GetContext(), -2);
        CHECK(files.size() == 3 && files[0] == "Interface\\Xml\\Inner.xml" && files[1] == "Interface\\Xml\\Case.xml" && files[2] == "Interface\\Xml\\Inner.xml" && Number("X_PLAIN") == 1);

        // A file that is not there, and one that does not parse: nothing to show.
        files.clear();
        FrameXML_ProcessFile("Interface\\Xml\\None.xml", nullptr, &md5, &status);
        WriteFile("archive.MPQ\\Interface\\Xml\\Bad.xml", "<Ui><Frame></Ui>");
        FrameXML_ProcessFile("Interface\\Xml\\Bad.xml", nullptr, &md5, &status);
        CHECK(files.empty());
    }

    Case("xml: every change of a tree, and what the client makes of it");
    {
        SetParsed([&](const char*, ext_xml_node* root) {
            ext_xml_node* one = Child(root, 0);
            ext_xml_node* two = Child(root, 1);
            ext_xml_node* three = Child(root, 2);
            CHECK(Text(root) == "Ui(Script{id=1}'X_A = 1' Remark{a=1,b=2}(Leaf Other) Script'X_C = 1')");

            // set_name
            CHECK(s_xml.set_name(two, "Changed") == 1 && !strcmp(s_xml.name(two), "Changed"));
            // set_text
            CHECK(s_xml.set_text(one, "X_A = 2") == 1 && !strcmp(s_xml.text(one), "X_A = 2"));
            CHECK(s_xml.set_text(two, "text") == 1 && s_xml.set_text(two, "") == 1 && !s_xml.text(two) && s_xml.set_text(two, "again") == 1 && s_xml.set_text(two, nullptr) == 1 && !s_xml.text(two) && s_xml.set_text(two, nullptr) == 1);
            // Its own text.
            CHECK(s_xml.set_text(one, s_xml.text(one)) == 1 && !strcmp(s_xml.text(one), "X_A = 2"));
            CHECK(s_xml.set_text(one, s_xml.text(one) + 2) == 1 && !strcmp(s_xml.text(one), "A = 2") && s_xml.set_text(one, "X_A = 2") == 1);
            // set_attribute: replaced without regard to case, added last, taken away.
            CHECK(s_xml.set_attribute(two, "A", "3") == 1 && s_xml.set_attribute(two, "c", "") == 1 && !strcmp(s_xml.attribute(two, "c"), ""));
            CHECK(Text(two) == "Changed{a=3,b=2,c=}(Leaf Other)");
            CHECK(s_xml.set_attribute(two, "B", nullptr) == 1 && s_xml.set_attribute(two, "none", nullptr) == 1 && Text(two) == "Changed{a=3,c=}(Leaf Other)");
            CHECK(s_xml.set_attribute(two, "a", nullptr) == 1 && s_xml.set_attribute(two, "c", nullptr) == 1 && Text(two) == "Changed(Leaf Other)" && s_xml.set_attribute(two, "d", "4") == 1);
            // add
            ext_xml_node* last = s_xml.add(two, nullptr, "Last");
            ext_xml_node* first = s_xml.add(two, Child(two, 0), "First");
            ext_xml_node* middle = s_xml.add(two, Child(two, 2), "Middle");
            CHECK(last && first && middle && Text(two) == "Changed{d=4}(First Leaf Middle Other Last)" && s_xml.parent(middle) == two);
            CHECK(s_xml.add(last, nullptr, "Deep") && Text(last) == "Last(Deep)");
            // copy: whole, apart from what it was made of; under itself too.
            ext_xml_node* copy = s_xml.copy(two, root, one);
            CHECK(copy && Child(root, 0) == copy && Text(copy) == Text(two) && s_xml.set_name(Child(copy, 1), "Mine") && !strcmp(s_xml.name(Child(two, 1)), "Leaf"));
            ext_xml_node* inside = s_xml.copy(last, last, nullptr);
            CHECK(inside && Text(last) == "Last(Deep Last(Deep))");
            // move: to another parent, among the same children, before itself, last.
            CHECK(s_xml.move(first, last, inside) == 1 && Text(last) == "Last(Deep First Last(Deep))" && s_xml.parent(first) == last);
            CHECK(s_xml.move(middle, two, Child(two, 0)) == 1 && Text(two) == "Changed{d=4}(Middle Leaf Other Last(Deep First Last(Deep)))");
            CHECK(s_xml.move(middle, two, middle) == 1 && s_xml.move(middle, two, s_xml.next(middle)) == 1 && Child(two, 0) == middle);
            CHECK(s_xml.move(middle, two, nullptr) == 1 && Child(two, 3) == middle && !s_xml.next(middle));
            // The third script runs before the first.
            CHECK(s_xml.move(three, root, one) == 1);
            ext_xml_node* script = s_xml.add(root, nullptr, "Script");
            CHECK(s_xml.set_text(script, "X_ADDED = X_A + X_C; X_TAINT = ClientTaint()") == 1);
            // remove
            CHECK(s_xml.remove(copy) == 1 && s_xml.remove(two) == 1);
            CHECK(Text(root) == "Ui(Script'X_C = 1' Script{id=1}'X_A = 2' Script'X_ADDED = X_A + X_C; X_TAINT = ClientTaint()')");
        });
        std::string file = "<Script id=\"1\">X_A = 1</Script><Remark a=\"1\" b=\"2\"><Leaf/><Other/></Remark><Script>X_C = 1</Script>";
        LoadUi(file);
        CHECK(Number("X_A") == 2 && Number("X_ADDED") == 3 && String("X_TAINT") == "none");
        // What is added runs with the taint of the file.
        LoadUi(file, "AddonX");
        CHECK(String("X_TAINT") == "AddonX");
    }

    Case("xml: every refusal, with the tree as it was");
    {
        ext_xml_node* outer = nullptr;
        ext_xml_node* outerChild = nullptr;
        int calls = 0;
        SetParsed([&](const char*, ext_xml_node* root) {
            calls++;
            ext_xml_node* one = Child(root, 0);
            ext_xml_node* leaf = Child(one, 0);
            std::string before = Text(root);

            if (calls == 2) {
                // A file loaded from inside the call: the tree of the outer one is read, and not changed.
                CHECK(Text(outer) == "Ui(One{a=1}(Leaf Other) Two)");
                CHECK(!s_xml.set_name(outerChild, "N") && !s_xml.set_text(outerChild, "t") && !s_xml.set_attribute(outerChild, "k", "v") && !s_xml.add(outer, nullptr, "N") && !s_xml.remove(outerChild));
                CHECK(!s_xml.copy(outerChild, root, nullptr) && !s_xml.copy(one, outer, nullptr) && !s_xml.move(outerChild, root, nullptr) && !s_xml.move(one, outer, nullptr) && !s_xml.move(one, root, outerChild) && !s_xml.add(root, outerChild, "N"));
                CHECK(Text(outer) == "Ui(One{a=1}(Leaf Other) Two)" && Text(root) == before);
                return;
            }

            outer = root;
            outerChild = one;
            CHECK(!s_xml.set_name(one, "") && !s_xml.set_name(one, nullptr) && !s_xml.set_name(nullptr, "N"));
            CHECK(!s_xml.set_text(nullptr, "t") && !s_xml.set_attribute(nullptr, "k", "v") && !s_xml.set_attribute(one, "", "v") && !s_xml.set_attribute(one, nullptr, "v"));
            CHECK(!s_xml.add(nullptr, nullptr, "N") && !s_xml.add(root, nullptr, "") && !s_xml.add(root, nullptr, nullptr) && !s_xml.add(root, leaf, "N") && !s_xml.add(one, one, "N"));
            CHECK(!s_xml.copy(nullptr, root, nullptr) && !s_xml.copy(one, nullptr, nullptr) && !s_xml.copy(one, root, leaf));
            // Under itself, the root, a place that is none.
            CHECK(!s_xml.move(one, one, nullptr) && !s_xml.move(one, leaf, nullptr) && !s_xml.move(root, one, nullptr) && !s_xml.move(root, root, nullptr) && !s_xml.move(leaf, root, leaf) && !s_xml.move(leaf, nullptr, nullptr) && !s_xml.move(nullptr, root, nullptr));
            CHECK(!s_xml.remove(root) && !s_xml.remove(nullptr));
            CHECK(Text(root) == before);
            LoadText("Interface\\Xml\\Nested.xml", "<Ui><Three><Leaf/></Three></Ui>");
            CHECK(calls == 2);
            // The call of the outer file is the one that runs again.
            CHECK(s_xml.set_attribute(one, "b", "2") == 1 && s_xml.set_attribute(one, "b", nullptr) == 1 && Text(root) == before);
        });
        LoadUi("<One a=\"1\"><Leaf/><Other/></One><Two/>");
        CHECK(calls == 2);
        // Outside every call a node is not looked at.
        CHECK(!s_xml.name(outer) && !s_xml.text(outer) && !s_xml.attribute(outer, "a") && !s_xml.attribute_at(outer, 0, nullptr, nullptr) && !s_xml.parent(outerChild) && !s_xml.first_child(outer) && !s_xml.next(outerChild));
        CHECK(!s_xml.set_name(outer, "N") && !s_xml.set_text(outer, "t") && !s_xml.set_attribute(outer, "k", "v") && !s_xml.add(outer, nullptr, "N") && !s_xml.copy(outerChild, outer, nullptr) && !s_xml.move(outerChild, outer, nullptr) && !s_xml.remove(outerChild) && !s_xml.load_template(1, "XNone"));
    }

    Case("xml: a node taken out is read until the end of the call");
    {
        SetParsed([&](const char*, ext_xml_node* root) {
            ext_xml_node* one = Child(root, 0);
            ext_xml_node* leaf = Child(one, 0);
            CHECK(s_xml.remove(leaf) == 1 && s_xml.remove(one) == 1);

            // What is made afterwards does not take its place.
            for (int i = 0; i < 200; i++) {
                CHECK(s_xml.set_text(s_xml.add(root, nullptr, "Filler"), "filler") == 1);
            }

            CHECK(Text(one) == "One{a=1}'text'(Other)" && Text(leaf) == "Leaf{b=2}" && !s_xml.parent(one) && !s_xml.next(one) && !s_xml.parent(leaf) && !s_xml.next(leaf));
            // Read, and no more: it does not come back.
            CHECK(!s_xml.remove(one) && !s_xml.set_name(one, "N") && !s_xml.set_name(Child(one, 0), "N") && !s_xml.set_text(one, "t") && !s_xml.set_attribute(one, "k", "v") && !s_xml.add(one, nullptr, "N"));
            CHECK(!s_xml.move(one, root, nullptr) && !s_xml.copy(one, root, nullptr) && !s_xml.move(Child(root, 0), one, nullptr) && !s_xml.move(Child(one, 0), root, nullptr));
        });
        LoadUi("<One a=\"1\">text<Leaf b=\"2\"/><Other/></One>");
        // The nodes are used again by the next file: the function is gone, and nothing shows.
        SetNothing();
        LoadUi("<Script>X_AFTER = 1</Script>");
        CHECK(Number("X_AFTER") == 1);
    }

    Case("xml: a copy does not carry what the client keeps on an element");
    {
        // The scripts of a template are compiled once and kept on their element.
        LoadUi("<Frame name=\"XKeptT\" virtual=\"true\"><Scripts><OnLoad>XmlNote('one ' .. ClientTaint())</OnLoad></Scripts></Frame><Frame name=\"XKept\" inherits=\"XKeptT\"/>");
        CHECK(Expect(Seen(), "one none\n"));
        const char* taint = nullptr;
        bool locked = false;
        XMLNode* node = FrameXML_AcquireHashNode("XKeptT", taint, locked);
        FrameXML_ReleaseHashNode("XKeptT");
        XMLNode* script = node ? node->m_child->m_child : nullptr;
        CHECK(script && script->m_userData);
        XMLNode* copy = node->Clone();
        CHECK(!copy->m_child->m_child->m_userData && !strcmp(copy->m_child->m_child->m_body, script->m_body) && copy->m_child->m_child->m_body != script->m_body);
        copy->Recycle();
        CHECK(script->m_userData);
        Run("CreateFrame('Frame', 'XKept2', nil, 'XKeptT')");
        CHECK(Expect(Seen(), "one none\n"));
    }
}

// ---- The moments

static const char* const s_templates =
    "<Texture name=\"XTexT\" virtual=\"true\"><Size><AbsDimension x=\"8\" y=\"4\"/></Size></Texture>"
    "<Texture name=\"XTexU\" virtual=\"true\" inherits=\"XTexT\"/>"
    "<FontString name=\"XTextT\" virtual=\"true\" nonspacewrap=\"true\"/>"
    "<AnimationGroup name=\"XGroupT\" virtual=\"true\"><Alpha name=\"$parentAlpha\" change=\"1\" duration=\"1\"><Scripts><OnLoad>XmlNote('load ' .. self:GetName())</OnLoad></Scripts></Alpha><Scripts><OnLoad>XmlNote('load ' .. self:GetName())</OnLoad></Scripts></AnimationGroup>"
    "<Alpha name=\"XAlphaT\" virtual=\"true\" change=\"0.5\" duration=\"2\"><Scripts><OnLoad>XmlNote('load ' .. self:GetName())</OnLoad></Scripts></Alpha>"
    "<Translation name=\"XMoveT\" virtual=\"true\" offsetX=\"3\" duration=\"4\"/>"
    "<Frame name=\"XFrameT\" virtual=\"true\"><Layers><Layer level=\"ARTWORK\"><Texture name=\"$parentTex\" inherits=\"XTexU\"/><FontString name=\"$parentText\"/></Layer></Layers>"
    "<Scripts><OnLoad>XmlNote('load ' .. self:GetName())</OnLoad></Scripts></Frame>";

static void MomentCases() {
    Case("xml: the moments of what an interface file makes, and their order");
    {
        SetElement(NoteElement);
        LoadUi(s_templates);
        // A template is kept, not made.
        CHECK(Seen().empty());
        LoadUi("<Frame name=\"XOne\" inherits=\"XFrameT\"><TitleRegion/>"
               "<Animations><AnimationGroup name=\"$parentGroup\"><Animation name=\"$parentAny\"/><Scale name=\"$parentScale\"/><Path name=\"$parentPath\"/><Rotation name=\"$parentTurn\"/><Alpha name=\"$parentFade\" inherits=\"XAlphaT\"/><Translation name=\"$parentMove\" inherits=\"XMoveT\"/></AnimationGroup></Animations>"
               "<Frames><Button name=\"$parentButton\"><NormalTexture name=\"$parentNormal\" inherits=\"XTexT\"/><ButtonText name=\"$parentText\"/></Button></Frames></Frame>");
        CHECK(Expect(Seen(),
            "before Frame XOne : Frame XOne\n"
            "before Frame XOne : Frame XFrameT\n"
            "before Texture XOneTex : Texture $parentTex\n"
            "before Texture XOneTex : Texture XTexU\n"
            "before Texture XOneTex : Texture XTexT\n"
            "after Texture XOneTex : Texture XTexT\n"
            "after Texture XOneTex : Texture XTexU\n"
            "after Texture XOneTex : Texture $parentTex\n"
            "whole Texture XOneTex : Texture $parentTex\n"
            "before FontString XOneText : FontString $parentText\n"
            "after FontString XOneText : FontString $parentText\n"
            "whole FontString XOneText : FontString $parentText\n"
            "after Frame XOne : Frame XFrameT\n"
            "before AnimationGroup XOneGroup : AnimationGroup $parentGroup\n"
            "before Animation XOneGroupAny : Animation $parentAny\n"
            "after Animation XOneGroupAny : Animation $parentAny\n"
            "before Scale XOneGroupScale : Scale $parentScale\n"
            "after Scale XOneGroupScale : Scale $parentScale\n"
            "before Path XOneGroupPath : Path $parentPath\n"
            "after Path XOneGroupPath : Path $parentPath\n"
            "before Rotation XOneGroupTurn : Rotation $parentTurn\n"
            "after Rotation XOneGroupTurn : Rotation $parentTurn\n"
            "before Alpha XOneGroupFade : Alpha $parentFade\n"
            "before Alpha XOneGroupFade : Alpha XAlphaT\n"
            "after Alpha XOneGroupFade : Alpha XAlphaT\n"
            "after Alpha XOneGroupFade : Alpha $parentFade\n"
            "before Translation XOneGroupMove : Translation $parentMove\n"
            "before Translation XOneGroupMove : Translation XMoveT\n"
            "after Translation XOneGroupMove : Translation XMoveT\n"
            "after Translation XOneGroupMove : Translation $parentMove\n"
            "after AnimationGroup XOneGroup : AnimationGroup $parentGroup\n"
            "whole Animation XOneGroupAny : null -\n"
            "whole Scale XOneGroupScale : null -\n"
            "whole Path XOneGroupPath : null -\n"
            "whole Rotation XOneGroupTurn : null -\n"
            "whole Alpha XOneGroupFade : null -\n"
            "load XOneGroupFade\n"
            "whole Translation XOneGroupMove : null -\n"
            "whole AnimationGroup XOneGroup : AnimationGroup $parentGroup\n"
            "before Region - : TitleRegion -\n"
            "after Region - : TitleRegion -\n"
            "whole Region - : TitleRegion -\n"
            "after Frame XOne : Frame XOne\n"
            "before Button XOneButton : Button $parentButton\n"
            "before Texture XOneButtonNormal : NormalTexture $parentNormal\n"
            "before Texture XOneButtonNormal : Texture XTexT\n"
            "after Texture XOneButtonNormal : Texture XTexT\n"
            "after Texture XOneButtonNormal : NormalTexture $parentNormal\n"
            "whole Texture XOneButtonNormal : NormalTexture $parentNormal\n"
            "before FontString XOneButtonText : ButtonText $parentText\n"
            "after FontString XOneButtonText : ButtonText $parentText\n"
            "whole FontString XOneButtonText : ButtonText $parentText\n"
            "after Button XOneButton : Button $parentButton\n"
            "whole Button XOneButton : Button $parentButton\n"
            "whole Frame XOne : Frame XOne\n"
            "load XOne\n"));
    }

    Case("xml: AFTER comes once the class of the object has read its part");
    {
        std::string text;
        SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
            // The value of a slider is of its own class, its size of the region.
            uint64_t slider = WidgetOfGlobal("XSlider");
            CHECK(slider == widget);
            Run("local low, high = XSlider:GetMinMaxValues(); X_SLIDER = XSlider:GetWidth() .. ' ' .. low .. ' ' .. high");
            text += std::to_string(moment) + ": " + String("X_SLIDER") + "\n";
        });
        LoadUi("<Slider name=\"XSlider\" minValue=\"3\" maxValue=\"9\"><Size><AbsDimension x=\"8\" y=\"4\"/></Size></Slider>");
        printf("%s", text.c_str());
        CHECK(text.rfind("1: 0 ", 0) == 0 && text.find("2: 8 3 9\n3: 8 3 9\n") != std::string::npos);
    }

    Case("xml: the moments of what a script makes from a template");
    {
        SetElement(NoteElement);
        Run("X_F = CreateFrame('Frame', 'XTwo', nil, 'XFrameT')");
        CHECK(Expect(Seen(),
            "before Frame XTwo : Frame XTwo\n"
            "before Frame XTwo : Frame XFrameT\n"
            "before Texture XTwoTex : Texture $parentTex\n"
            "before Texture XTwoTex : Texture XTexU\n"
            "before Texture XTwoTex : Texture XTexT\n"
            "after Texture XTwoTex : Texture XTexT\n"
            "after Texture XTwoTex : Texture XTexU\n"
            "after Texture XTwoTex : Texture $parentTex\n"
            "whole Texture XTwoTex : Texture $parentTex\n"
            "before FontString XTwoText : FontString $parentText\n"
            "after FontString XTwoText : FontString $parentText\n"
            "whole FontString XTwoText : FontString $parentText\n"
            "after Frame XTwo : Frame XFrameT\n"
            "after Frame XTwo : Frame XTwo\n"
            "whole Frame XTwo : Frame XTwo\n"
            "load XTwo\n"));
        Run("X_TEX = X_F:CreateTexture('XTex2', 'ARTWORK', 'XTexU'); X_WIDTH = X_TEX:GetWidth()");
        CHECK(Expect(Seen(),
            "before Texture XTex2 : Texture XTexU\n"
            "before Texture XTex2 : Texture XTexT\n"
            "after Texture XTex2 : Texture XTexT\n"
            "after Texture XTex2 : Texture XTexU\n"
            "whole Texture XTex2 : Texture XTexU\n"));
        CHECK(Number("X_WIDTH") > 7.99 && Number("X_WIDTH") < 8.01);
        Run("X_TEXT = X_F:CreateFontString('XText2', 'ARTWORK', 'XTextT')");
        CHECK(Expect(Seen(), "before FontString XText2 : FontString XTextT\nafter FontString XText2 : FontString XTextT\nwhole FontString XText2 : FontString XTextT\n"));
        Run("X_GROUP = X_F:CreateAnimationGroup('XGroup2', 'XGroupT')");
        CHECK(Expect(Seen(),
            "before AnimationGroup XGroup2 : AnimationGroup XGroupT\n"
            "before Alpha XGroup2Alpha : Alpha $parentAlpha\n"
            "after Alpha XGroup2Alpha : Alpha $parentAlpha\n"
            "after AnimationGroup XGroup2 : AnimationGroup XGroupT\n"
            "whole Alpha XGroup2Alpha : null -\n"
            "load XGroup2Alpha\n"
            "whole AnimationGroup XGroup2 : AnimationGroup XGroupT\n"
            "load XGroup2\n"));
        Run("X_ANIM = X_GROUP:CreateAnimation('Alpha', 'XAnim2', 'XAlphaT')");
        CHECK(Expect(Seen(), "before Alpha XAnim2 : Alpha XAlphaT\nafter Alpha XAnim2 : Alpha XAlphaT\nwhole Alpha XAnim2 : Alpha XAlphaT\nload XAnim2\n"));
        // Without a template nothing is loaded, but for a frame.
        Run("X_F:CreateTexture('XTex3'); X_F:CreateFontString('XText3'); X_F:CreateAnimationGroup('XGroup3'):CreateAnimation('Alpha', 'XAnim3')");
        CHECK(Seen().empty());
        Run("CreateFrame('Frame', 'XThree')");
        CHECK(Expect(Seen(), "before Frame XThree : Frame XThree\nafter Frame XThree : Frame XThree\nwhole Frame XThree : Frame XThree\n"));
        // Taken away: nobody is told, and the client makes the same.
        SetNothing();
        Run("CreateFrame('Frame', 'XFour', nil, 'XFrameT'); X_SAME = tostring(XFourTex:GetWidth() == XTwoTex:GetWidth())");
        CHECK(Expect(Seen(), "load XFour\n") && String("X_SAME") == "true");
    }

    Case("xml: a function removed by its own call, and one put in its place");
    {
        int first = 0;
        int second = 0;
        SetElement([&](uint32_t, uint64_t, const ext_xml_node* node) {
            first++;
            s_xml.set_element(nullptr);
            CHECK(!strcmp(s_xml.name(node), "Frame"));
        });
        Run("CreateFrame('Frame', 'XOnce')");
        CHECK(first == 1);
        SetElement([&](uint32_t moment, uint64_t, const ext_xml_node*) {
            second += static_cast<int>(moment);
        });
        Run("CreateFrame('Frame', 'XTwice')");
        CHECK(first == 1 && second == 6);
        SetNothing();
    }

    Case("xml: an object destroyed by a script of the function");
    {
        // A button destroys the texture it had when it gets another one.
        const char* source = "XDrop = CreateFrame('Button', 'XDrop')";
        Run(source);

        for (uint32_t when = EXT_XML_BEFORE; when <= EXT_XML_WHOLE; when++) {
            uint64_t dead = 0;
            SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node* node) {
                if (dead) {
                    NoteElement(moment, widget, node);
                    return;
                }

                if (moment == when && !strcmp(s_widgets.type(widget), "Texture")) {
                    dead = widget;
                    Run("XDrop:SetNormalTexture(XDead); XDrop:SetNormalTexture(XDrop:CreateTexture())");
                    CHECK(!s_widgets.alive(widget) && !s_xml.load_template(widget, "XTexT"));
                }
            });
            Run("X_MADE = 'none'; X_MADE = type(XDrop:CreateTexture('XDead', 'ARTWORK', 'XTexU'))");
            CHECK(dead && String("X_MADE") == "nil");
            CHECK(Seen().empty());
            // Its templates are free, and what follows is made as before.
            SetNothing();
            Run("X_WIDTH = XDrop:CreateTexture('XAlive', 'ARTWORK', 'XTexU'):GetWidth()");
            CHECK(Number("X_WIDTH") > 7.99);

            // In a file: the texture goes, the rest of the frame is there.
            dead = 0;
            SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
                if (!dead && moment == when && !strcmp(s_widgets.type(widget), "Texture")) {
                    dead = widget;
                    Run("XDrop:SetNormalTexture(XDead); XDrop:SetNormalTexture(XDrop:CreateTexture())");
                    CHECK(!s_widgets.alive(widget));
                }
            });
            LoadUi("<Frame><Layers><Layer level=\"ARTWORK\"><Texture name=\"XDead\" inherits=\"XTexU\"/><Texture name=\"XNext" + std::to_string(when) + "\" inherits=\"XTexU\"/></Layer></Layers></Frame>");
            CHECK(dead && WidgetOfGlobal(("XNext" + std::to_string(when)).c_str()));
            // The normal texture of a button.
            dead = 0;
            LoadUi("<Button name=\"XOwner" + std::to_string(when) + "\"><NormalTexture name=\"XDead\" inherits=\"XTexU\"/><HighlightTexture name=\"XHigh" + std::to_string(when) + "\" inherits=\"XTexU\"/></Button>");
            CHECK(dead && WidgetOfGlobal(("XHigh" + std::to_string(when)).c_str()));

            for (const char* element : { "<Button><HighlightTexture name=\"XDead\" inherits=\"XTexU\"/></Button>", "<Button><PushedTexture name=\"XDead\" inherits=\"XTexU\"/></Button>", "<CheckButton><CheckedTexture name=\"XDead\" inherits=\"XTexU\"/></CheckButton>", "<Slider><ThumbTexture name=\"XDead\" inherits=\"XTexU\"/></Slider>", "<StatusBar><BarTexture name=\"XDead\" inherits=\"XTexU\"/></StatusBar>", "<ColorSelect><ColorWheelTexture name=\"XDead\" inherits=\"XTexU\"/><ColorValueThumbTexture name=\"XValue\" inherits=\"XTexU\"/></ColorSelect>" }) {
                dead = 0;
                LoadUi(element);
                CHECK(dead);
            }

            SetNothing();
        }

        CHECK(Number("ERRS") == -12345);
        // A text destroyed the same way.
        SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
            if (moment == EXT_XML_AFTER && !strcmp(s_widgets.type(widget), "FontString") && s_widgets.name(widget) && !strcmp(s_widgets.name(widget), "XDeadText")) {
                Run("XDrop:SetFontString(XDeadText); XDrop:SetFontString(XDrop:CreateFontString())");
                CHECK(!s_widgets.alive(widget));
            }
        });
        Run("X_MADE = type(XDrop:CreateFontString('XDeadText', 'ARTWORK', 'XTextT'))");
        CHECK(String("X_MADE") == "nil");
        LoadUi("<Button><ButtonText name=\"XDeadText\"/></Button><Frame><Layers><Layer><FontString name=\"XDeadText\"/></Layer></Layers></Frame>");
        SetNothing();
        CHECK(Number("ERRS") == -12345);
    }
}

// The node of a template that is in place, with its taint, and whether it is being loaded.
struct Template {
    XMLNode* node = nullptr;
    const char* taint = nullptr;
    bool locked = false;

    explicit Template(const char* name) {
        this->node = FrameXML_AcquireHashNode(name, this->taint, this->locked);

        if (this->node && !this->locked) {
            FrameXML_ReleaseHashNode(name);
        }
    }
};

// What takes the memory of an object destroyed: the next one of its kind. The load must leave it alone.
static void DestroyedCases() {
    Case("xml: a texture destroyed in its own animations, a group between two of them");
    {
        for (const char* type : { "AnimationGroup", "Alpha" }) {
            for (uint32_t when = EXT_XML_BEFORE; when <= EXT_XML_WHOLE; when++) {
                bool done = false;
                int after = 0;
                SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
                    after += done && strcmp(s_widgets.type(widget), "Frame") != 0;

                    if (!done && moment == when && !strcmp(s_widgets.type(widget), type)) {
                        done = true;
                        Run("local dead = XDeadIn[0]; XDrop:SetNormalTexture(XDeadIn); XDrop:SetNormalTexture(XDrop:CreateTexture()); X_HEIR = XDrop:CreateTexture(); X_SAME = tostring(dead == X_HEIR[0])");
                    }
                });
                LoadUi("<Frame><Layers><Layer><Texture name=\"XDeadIn\" hidden=\"true\"><Animations><AnimationGroup><Alpha change=\"1\"/><Alpha change=\"1\"/></AnimationGroup><AnimationGroup/></Animations></Texture></Layer></Layers></Frame>");
                SetNothing();
                Run("X_R = tostring(X_HEIR:IsShown())");
                // Nothing more of the texture is told, and nothing of its element is given to the other one.
                CHECK(done && String("X_SAME") == "true" && after == 0 && String("X_R") == "1");
            }
        }

        CHECK(Number("ERRS") == -12345);
    }

    Case("xml: the text of a button destroyed after its load");
    {
        bool done = false;
        SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
            if (!done && moment == EXT_XML_BEFORE && s_widgets.name(widget) && !strcmp(s_widgets.name(widget), "XBareTex")) {
                done = true;
                Run("local dead = XBareText[0]; XDrop:SetFontString(XBareText); XDrop:SetFontString(XDrop:CreateFontString()); X_HEIR = XDrop:CreateFontString(); X_SAME = tostring(dead == X_HEIR[0])");
            }
        });
        LoadUi("<Button name=\"XBare\"><ButtonText name=\"XBareText\"/><NormalTexture name=\"XBareTex\"/></Button>");
        SetNothing();
        Run("X_R = type(XBare:GetFontString()) .. type(XBare:GetNormalTexture())");
        CHECK(done && String("X_SAME") == "true" && String("X_R") == "niltable");
        CHECK(Number("ERRS") == -12345);
    }

    Case("xml: a texture replaced during its load, the other one kept");
    {
        struct Place { const char* frame; const char* element; const char* methods; };

        for (const Place& place : { Place{ "Button", "NormalTexture", "NormalTexture" }, Place{ "Button", "PushedTexture", "PushedTexture" }, Place{ "Button", "DisabledTexture", "DisabledTexture" }, Place{ "Button", "HighlightTexture", "HighlightTexture" }, Place{ "CheckButton", "CheckedTexture", "CheckedTexture" }, Place{ "CheckButton", "DisabledCheckedTexture", "DisabledCheckedTexture" }, Place{ "Slider", "ThumbTexture", "ThumbTexture" }, Place{ "StatusBar", "BarTexture", "StatusBarTexture" }, Place{ "ColorSelect", "ColorWheelTexture", "ColorWheelTexture" }, Place{ "ColorSelect", "ColorWheelThumbTexture", "ColorWheelThumbTexture" }, Place{ "ColorSelect", "ColorValueTexture", "ColorValueTexture" }, Place{ "ColorSelect", "ColorValueThumbTexture", "ColorValueThumbTexture" } }) {
            for (uint32_t when = EXT_XML_BEFORE; when <= EXT_XML_WHOLE; when++) {
                uint64_t dead = 0;
                uint64_t other = 0;
                std::string set = std::string("XKeeper:Set") + place.methods;
                // The first object of a name keeps it.
                Run("XKeeper, XKeeperOld = nil, nil");
                SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
                    if (!dead && moment == when && !strcmp(s_widgets.type(widget), "Texture")) {
                        dead = widget;
                        Run(set + "(XKeeperOld); X_NEW = XKeeper:CreateTexture(); " + set + "(X_NEW)");
                        other = WidgetOfGlobal("X_NEW");
                    }
                });
                LoadUi(std::string("<") + place.frame + " name=\"XKeeper\"><" + place.element + " name=\"XKeeperOld\"/></" + place.frame + ">");
                SetNothing();
                Run(std::string("X_R = tostring(XKeeper:Get") + place.methods + "() == X_NEW)");

                if (s_widgets.alive(dead) || !s_widgets.alive(other) || String("X_R") != "true") {
                    printf("    %s %s, moment %u: %s\n", place.frame, place.element, when, String("X_R").c_str());
                }

                CHECK(dead && !s_widgets.alive(dead) && s_widgets.alive(other) && String("X_R") == "true");
            }
        }

        CHECK(Number("ERRS") == -12345);
    }
}

// ---- A template while it is loaded

static std::function<void()> s_inside;

static int Inside(lua_State*) {
    s_inside();
    return 0;
}

static void DefineOther(const char* elements, const char* taint) {
    LoadText("Interface\\Xml\\Other.xml", std::string("<Ui>") + elements + "</Ui>", taint);
}

static void BusyCases() {
    FrameScript_RegisterFunction("XmlInside", Inside);

    Case("xml: a template of an addon that the client defines while it is loaded");
    {
        LoadUi("<Frame name=\"XSwap\" virtual=\"true\"><Frames><Frame name=\"XSwapA\"><Scripts><OnLoad>XmlInside()</OnLoad></Scripts></Frame><Frame name=\"XSwapB\"/></Frames></Frame>", "AddonW");
        XMLNode* old = Template("XSwap").node;
        int calls = 0;
        s_inside = [&] {
            calls++;
            DefineOther("<Frame name=\"XSwap\" virtual=\"true\"><Frames><Frame name=\"XSwapNew\"/></Frames></Frame>", nullptr);
            // The one that is loaded stays, and no later one takes the place of the one that waits.
            CHECK(Template("XSwap").node == old && Template("XSwap").locked);
            DefineOther("<Frame name=\"XSwap\" virtual=\"true\"><Frames><Frame name=\"XSwapThird\"/></Frames></Frame>", nullptr);
            DefineOther("<Frame name=\"XSwap\" virtual=\"true\"><Frames><Frame name=\"XSwapThird\"/></Frames></Frame>", "AddonZ");
            CHECK(Template("XSwap").node == old && Template("XSwap").locked);
        };
        Run("CreateFrame('Frame', 'XSwapUser', nil, 'XSwap'); X_R = type(XSwapA) .. type(XSwapB) .. type(XSwapNew)");
        CHECK(calls == 1 && String("X_R") == "tabletablenil");
        Template found("XSwap");
        CHECK(found.node && found.node != old && !found.taint && !found.locked);
        Run("CreateFrame('Frame', 'XSwapUser2', nil, 'XSwap'); X_R = type(XSwapNew) .. type(XSwapThird); X_R2 = tostring(issecurevariable('XSwapNew'))");
        CHECK(calls == 1 && String("X_R") == "tablenil" && String("X_R2") == "1");
        // One of an addon takes the place of none, loaded or not.
        XMLNode* kept = found.node;
        DefineOther("<Frame name=\"XSwap\" virtual=\"true\"/>", "AddonW");
        DefineOther("<Frame name=\"XSwap\" virtual=\"true\"/>", nullptr);
        CHECK(Template("XSwap").node == kept);
        CHECK(Number("ERRS") == -12345);
    }

    Case("xml: a script error that jumps over the load of a template leaves none locked");
    {
        // The script of the first group makes the table of the texture refuse the key of the second one.
        const char* refuse = "<AnimationGroup><Scripts><OnLoad>XmlInside(); local t = self:GetParent(); setmetatable(t, { __newindex = function() error('no key') end, __index = getmetatable(t).__index })</OnLoad></Scripts></AnimationGroup><AnimationGroup parentKey=\"x_key\"/>";
        LoadUi(std::string("<Texture name=\"XBadIn\" virtual=\"true\"><Animations>") + refuse + "</Animations></Texture>", "AddonW");
        LoadUi("<Texture name=\"XBadOut\" virtual=\"true\" inherits=\"XBadIn\"/>");
        XMLNode* old = Template("XBadIn").node;
        s_inside = [] { CHECK(Template("XBadIn").locked && Template("XBadOut").locked); };

        // The client alone, a script that catches it.
        for (int run = 0; run < 2; run++) {
            Run("local ok, message = pcall(X_F.CreateTexture, X_F, nil, 'ARTWORK', 'XBadOut'); X_R = tostring(ok) .. ' ' .. tostring(message)");
            CHECK(String("X_R").find("false") == 0 && String("X_R").find("no key") != std::string::npos);
            CHECK(!Template("XBadIn").locked && !Template("XBadOut").locked && !lua_hostdepth);
        }

        // One more template: the outer ones of the load that goes on stay locked.
        int result = -1;
        SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
            if (result == -1 && moment == EXT_XML_AFTER) {
                result = -2;
                result = s_xml.load_template(widget, "XBadOut");
                CHECK(!Template("XBadIn").locked && !Template("XBadOut").locked && Template("XHidden").locked && lua_hostdepth == 1);
            }
        });
        Run("X_T = X_F:CreateTexture(nil, 'ARTWORK', 'XHidden'); X_R = type(X_T)");
        SetNothing();
        CHECK(result == 0 && String("X_R") == "table" && Number("ERRS") == 1 && !Template("XHidden").locked && !lua_hostdepth);
        Run("ERRS, ERR = nil, nil");

        // Caught by a script inside the load of another one.
        LoadUi("<Texture name=\"XRound2\" virtual=\"true\"><Animations><AnimationGroup><Scripts><OnLoad>X_OK = pcall(X_F.CreateTexture, X_F, nil, 'ARTWORK', 'XBadOut'); X_OK2, X_R = pcall(X_F.CreateTexture, X_F, nil, 'ARTWORK', 'XRound2')</OnLoad></Scripts></AnimationGroup></Animations></Texture>");
        Run("X_T = type(X_F:CreateTexture(nil, 'ARTWORK', 'XRound2'))");
        CHECK(String("X_T") == "table" && String("X_R").find("Recursively inherited node \"XRound2\"") != std::string::npos);
        CHECK(!Template("XRound2").locked && !Template("XBadOut").locked && !Template("XBadIn").locked);

        // And one that waited is put in place all the same.
        s_inside = [&] {
            DefineOther("<Texture name=\"XBadIn\" virtual=\"true\" hidden=\"true\"/>", nullptr);
            CHECK(Template("XBadIn").node == old);
        };
        Run("X_OK = tostring(pcall(X_F.CreateTexture, X_F, nil, 'ARTWORK', 'XBadOut'))");
        Template found("XBadIn");
        CHECK(String("X_OK") == "false" && found.node != old && !found.taint && !found.locked);
        Run("X_R = tostring(X_F:CreateTexture(nil, 'ARTWORK', 'XBadOut'):IsShown())");
        CHECK(String("X_R") == "nil" && Number("ERRS") == -12345);
        Seen();
    }
}

// ---- One more template

static uint64_t s_target;
static const char* s_template;
static int s_loaded;

// Called by a script: load_template with a finalizer due, the collector running as while any script runs.
static int LoadFromScript(lua_State*) {
    Armed("load_template from a script", "GcCount()", [] {
        s_loaded = s_xml.load_template(s_target, s_template);
    });
    return 0;
}

// Calls load_template once, at `when` of the widget named `name`, and answers what it answered.
static int LoadAt(uint32_t when, const char* name, const char* templateName, const std::function<void()>& make) {
    int result = -1;
    SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node* node) {
        NoteElement(moment, widget, node);
        const char* widgetName = s_widgets.name(widget);

        if (result == -1 && moment == when && widgetName && !strcmp(widgetName, name)) {
            result = -2;
            Taint taint = TaintNow();
            int top = lua_gettop(FrameScript_GetContext());
            result = s_xml.load_template(widget, templateName);
            CHECK(SameTaint(taint, TaintNow()) && lua_gettop(FrameScript_GetContext()) == top && G(FrameScript_GetContext())->GCthreshold == MAX_LUMEM);
            // Free again: not marked as being loaded.
            const char* ignored;
            bool locked = false;

            if (result && FrameXML_AcquireHashNode(templateName, ignored, locked)) {
                FrameXML_ReleaseHashNode(templateName);
                CHECK(!locked);
            }
        }
    });
    make();
    SetNothing();
    return result;
}

static void TemplateCases() {
    Case("xml: one more template on a texture, a text, a group and an animation");
    {
        LoadUi("<Texture name=\"XWide\" virtual=\"true\"><Size><AbsDimension x=\"64\" y=\"4\"/></Size></Texture>"
               "<Texture name=\"XHidden\" virtual=\"true\" hidden=\"true\"/>"
               "<FontString name=\"XTall\" virtual=\"true\"><Size><AbsDimension x=\"8\" y=\"32\"/></Size></FontString>"
               "<AnimationGroup name=\"XLoop\" virtual=\"true\" looping=\"REPEAT\"><Rotation name=\"$parentTurn\" degrees=\"90\" duration=\"3\"/></AnimationGroup>"
               "<Alpha name=\"XSlow\" virtual=\"true\" change=\"1\" duration=\"9\"/>");
        auto texture = [] { Run("X_T = X_F:CreateTexture('XA', 'ARTWORK', 'XTexU'); X_R = floor(X_T:GetWidth() + 0.5) .. tostring(X_T:IsShown())"); };
        Run("floor = function(v) return v - v % 1 end");
        CHECK(LoadAt(EXT_XML_BEFORE, "XA", "XHidden", texture) == 1);
        // Its own moments, inside the call of the one that asked, and before the rest of the level it was asked in.
        CHECK(Expect(Seen(),
            "before Texture XA : Texture XTexU\n"
            "before Texture XA : Texture XHidden\n"
            "after Texture XA : Texture XHidden\n"
            "before Texture XA : Texture XTexT\n"
            "after Texture XA : Texture XTexT\n"
            "after Texture XA : Texture XTexU\n"
            "whole Texture XA : Texture XTexU\n"));
        CHECK(String("X_R") == "8nil");
        // Before: the level that follows wins. After: the template does.
        CHECK(LoadAt(EXT_XML_BEFORE, "XA", "XWide", texture) == 1 && String("X_R") == "81");
        CHECK(LoadAt(EXT_XML_AFTER, "XA", "XWide", texture) == 1);
        Seen();
        // The first AFTER is the one of the template XTexT, which is all that sets a size.
        CHECK(String("X_R") == "641");
        CHECK(LoadAt(EXT_XML_AFTER, "XB", "XTall", [] { Run("X_T = X_F:CreateFontString('XB', 'ARTWORK', 'XTextT'); X_R = floor(X_T:GetHeight() + 0.5)"); }) == 1 && Number("X_R") == 32);
        CHECK(LoadAt(EXT_XML_AFTER, "XC", "XLoop", [] { Run("X_G = X_F:CreateAnimationGroup('XC', 'XGroupT'); X_R = X_G:GetLooping() .. X_G:GetDuration() .. type(XCTurn)"); }) == 1);
        CHECK(Expect(Seen(),
            "before FontString XB : FontString XTextT\n"
            "after FontString XB : FontString XTextT\n"
            "before FontString XB : FontString XTall\n"
            "after FontString XB : FontString XTall\n"
            "whole FontString XB : FontString XTextT\n"
            "before AnimationGroup XC : AnimationGroup XGroupT\n"
            "before Alpha XCAlpha : Alpha $parentAlpha\n"
            "after Alpha XCAlpha : Alpha $parentAlpha\n"
            "after AnimationGroup XC : AnimationGroup XGroupT\n"
            "before AnimationGroup XC : AnimationGroup XLoop\n"
            "before Rotation XCTurn : Rotation $parentTurn\n"
            "after Rotation XCTurn : Rotation $parentTurn\n"
            "after AnimationGroup XC : AnimationGroup XLoop\n"
            "whole Alpha XCAlpha : null -\n"
            "load XCAlpha\n"
            "whole Rotation XCTurn : null -\n"
            "whole AnimationGroup XC : AnimationGroup XGroupT\n"
            "load XC\n"));
        printf("    group: %s\n", String("X_R").c_str());
        CHECK(String("X_R") == "REPEAT4table");
        CHECK(LoadAt(EXT_XML_AFTER, "XD", "XSlow", [] { Run("X_A = X_G:CreateAnimation('Alpha', 'XD', 'XAlphaT'); X_R = X_A:GetDuration() .. ' ' .. X_A:GetChange()"); }) == 1 && String("X_R") == "9 1");
        // From an interface file, on an animation of a group.
        CHECK(LoadAt(EXT_XML_AFTER, "XE", "XSlow", [] { LoadUi("<Frame><Animations><AnimationGroup><Alpha name=\"XE\" duration=\"1\"/></AnimationGroup></Animations></Frame>"); }) == 1);
        Run("X_R = XE:GetDuration()");
        CHECK(Number("X_R") == 9);
        Seen();
    }

    Case("xml: one more template, nested and refused");
    {
        auto texture = [] { Run("X_T = X_F:CreateTexture('XA', 'ARTWORK', 'XTexU')"); };
        // Asked again from the moments of the one asked: a chain, then a circle.
        std::string answers;
        SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node* node) {
            const char* element = s_xml.attribute(node, "name");

            if (moment == EXT_XML_AFTER && !strcmp(element, "XTexU")) {
                answers += "wide " + std::to_string(s_xml.load_template(widget, "XWide")) + "\n";
            } else if (moment == EXT_XML_BEFORE && !strcmp(element, "XWide")) {
                answers += "hidden " + std::to_string(s_xml.load_template(widget, "XHidden")) + "\n";
                answers += "wide in wide " + std::to_string(s_xml.load_template(widget, "XWide")) + "\n";
            } else if (moment == EXT_XML_AFTER && !strcmp(element, "XHidden")) {
                answers += "circle " + std::to_string(s_xml.load_template(widget, "XWide")) + "\n";
                answers += "itself " + std::to_string(s_xml.load_template(widget, "XHidden")) + "\n";
                answers += "outer " + std::to_string(s_xml.load_template(widget, "XTexU")) + "\n";
                answers += "free " + std::to_string(s_xml.load_template(widget, "XTexT")) + "\n";
            }
        });
        Run("X_T = X_F:CreateTexture('XA', 'ARTWORK', 'XTexU'); X_R = floor(X_T:GetWidth() + 0.5) .. tostring(X_T:IsShown())");
        SetNothing();
        CHECK(Expect(answers, "circle 0\nitself 0\nouter 0\nfree 1\nhidden 1\nwide in wide 0\nwide 1\n"));
        CHECK(String("X_R") == "64nil");

        // By way of another: XRound inherits XRoundIn, whose moment asks for XRound.
        LoadUi("<Texture name=\"XRoundIn\" virtual=\"true\"/><Texture name=\"XRound\" virtual=\"true\" inherits=\"XRoundIn\"/>");
        int round = -1;
        SetElement([&](uint32_t, uint64_t widget, const ext_xml_node* node) {
            if (round == -1 && !strcmp(s_xml.attribute(node, "name"), "XRoundIn")) {
                round = s_xml.load_template(widget, "XRound");
            }
        });
        Run("X_F:CreateTexture(nil, 'ARTWORK', 'XRound')");
        SetNothing();
        CHECK(round == 0);

        CHECK(LoadAt(EXT_XML_AFTER, "XA", "XNowhere", texture) == 0);
        CHECK(LoadAt(EXT_XML_AFTER, "XA", "", texture) == 0);
        CHECK(LoadAt(EXT_XML_AFTER, "XA", nullptr, texture) == 0);
        // No two names.
        CHECK(LoadAt(EXT_XML_AFTER, "XA", "XWide,XHidden", texture) == 0);
        CHECK(LoadAt(EXT_XML_WHOLE, "XA", "XWide", texture) == 0);
        CHECK(LoadAt(EXT_XML_BEFORE, "XF", "XFrameT", [] { Run("CreateFrame('Frame', 'XF')"); }) == 0);
        CHECK(LoadAt(EXT_XML_AFTER, "XF", "XFrameT", [] { Run("CreateFrame('Frame', 'XF')"); }) == 0);
        Seen();

        // Another widget than the one of the moment, the moment of an outer one while an inner one runs, a dead number.
        uint64_t group = 0;
        int others = 0;
        uint64_t other = WidgetOfGlobal("X_TEX");
        SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
            CHECK(!s_xml.load_template(other, "XWide") && !s_xml.load_template(0, "XWide") && !s_xml.load_template(widget + 1, "XWide"));

            if (!strcmp(s_widgets.type(widget), "AnimationGroup") && moment == EXT_XML_BEFORE) {
                group = widget;
            } else if (group && !strcmp(s_widgets.type(widget), "Alpha")) {
                others++;
                CHECK(!s_xml.load_template(group, "XLoop"));
            }
        });
        Run("X_F:CreateAnimationGroup('XG', 'XGroupT')");
        SetNothing();
        CHECK(others == 3);
        // In set_parsed and in set_source.
        int refused = 0;
        SetParsed([&](const char*, ext_xml_node*) { refused += !s_xml.load_template(other, "XWide"); });
        SetSource([&](const char*, const char*, size_t, const char**, size_t*) { refused += !s_xml.load_template(other, "XWide"); return 0; });
        LoadUi("<Script file=\"Plain.lua\"/>");
        SetNothing();
        CHECK(refused == 2 && !s_xml.load_template(other, "XWide"));
        Seen();
    }

    Case("xml: the taint of one more template");
    {
        // The group of a texture names itself in the globals and runs its script while the level is loaded.
        const char* element = "<Texture name=\"%s\" virtual=\"true\"><Animations><AnimationGroup name=\"$parentIn\"><Scripts><OnLoad>XmlNote(ClientTaint())</OnLoad></Scripts></AnimationGroup></Animations></Texture>";
        char clean[600];
        char tainted[600];
        snprintf(clean, sizeof(clean), element, "XClean");
        snprintf(tainted, sizeof(tainted), element, "XTainted");
        LoadUi(clean);
        LoadUi(tainted, "AddonT");
        Seen();
        struct Pair { const char* source; const char* name; const char* seen; };
        int number = 0;

        for (const Pair& pair : { Pair{ nullptr, "XClean", "none" }, Pair{ nullptr, "XTainted", "AddonT" }, Pair{ "AddonS", "XClean", "AddonS" }, Pair{ "AddonS", "XTainted", "AddonT" } }) {
            for (uint32_t when : { EXT_XML_BEFORE, EXT_XML_AFTER }) {
                std::string name = "XK" + std::to_string(number++);
                std::string told;
                int result = LoadAt(when, name.c_str(), pair.name, [&] {
                    Run("X_T = X_F:CreateTexture('" + name + "', 'ARTWORK', 'XHidden'); X_AFTERWARDS = ClientTaint()", pair.source);
                });
                Seen();
                Run("local secure, by = issecurevariable('" + name + "In'); X_R = tostring(secure) .. ' ' .. tostring(by)");
                printf("    %s, template of %s, moment %u: %s, afterwards %s\n", pair.source ? pair.source : "the client", !strcmp(pair.name, "XClean") ? "the client" : "AddonT", when, String("X_R").c_str(), String("X_AFTERWARDS").c_str());
                CHECK(result == 1 && String("X_R") == (!strcmp(pair.seen, "none") ? std::string("1 nil") : std::string("nil ") + pair.seen));
                CHECK(String("X_AFTERWARDS") == (pair.source ? pair.source : "none"));
            }
        }

        // The script of the template runs with that taint, and its code is of the taint of its file.
        for (const Pair& pair : { Pair{ nullptr, "XClean", "none\n" }, Pair{ nullptr, "XTainted", "AddonT\n" }, Pair{ "AddonS", "XTainted", "AddonT\n" } }) {
            std::string name = "XL" + std::to_string(number++);
            int asked = 0;
            SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
                CHECK(!lua_tainted);

                if (!asked++) {
                    CHECK(moment == EXT_XML_BEFORE && s_xml.load_template(widget, pair.name) == 1);
                }
            });
            Run("X_F:CreateTexture('" + name + "', 'ARTWORK', 'XHidden')", pair.source);
            SetNothing();
            CHECK(Expect(Seen(), pair.seen));
        }

        // A level that reads what an addon wrote is tainted from there on, as with `inherits`.
        Run("function X_FN() end", "AddonR");
        LoadUi("<Texture name=\"XRise\" virtual=\"true\"><Animations><AnimationGroup name=\"$parentIn\"><Scripts><OnLoad function=\"X_FN\"/></Scripts></AnimationGroup><AnimationGroup name=\"$parentOn\"/></Animations></Texture>");
        Run("X_F:CreateTexture('XInherits', 'ARTWORK', 'XRise')");
        Run("X_R = tostring(issecurevariable('XInheritsIn')) .. ' ' .. tostring(select(2, issecurevariable('XInheritsOn')))");
        std::string inherits = String("X_R");
        CHECK(LoadAt(EXT_XML_BEFORE, "XLoads", "XRise", [] { Run("X_F:CreateTexture('XLoads', 'ARTWORK', 'XHidden'); X_AFTERWARDS = ClientTaint()"); }) == 1);
        Run("X_R = tostring(issecurevariable('XLoadsIn')) .. ' ' .. tostring(select(2, issecurevariable('XLoadsOn')))");
        printf("    inherited: %s, loaded: %s, afterwards %s\n", inherits.c_str(), String("X_R").c_str(), String("X_AFTERWARDS").c_str());
        CHECK(String("X_R") == inherits && inherits == "1 AddonR" && String("X_AFTERWARDS") == "none");

        // Under a template of an addon the taint of the moment is the one of that template.
        LoadUi("<Frame name=\"XFrameA\" virtual=\"true\"><Layers><Layer><Texture name=\"$parentTex\"/></Layer></Layers></Frame>", "AddonF");
        CHECK(LoadAt(EXT_XML_AFTER, "XMTex", "XClean", [] { Run("CreateFrame('Frame', 'XM', nil, 'XFrameA')"); }) == 1);
        Run("local secure, by = issecurevariable('XMTexIn'); X_R = tostring(secure) .. ' ' .. tostring(by)");
        CHECK(String("X_R") == "nil AddonF");
        Seen();

        // Asked by a script of an addon that the function runs: its taint.
        FrameScript_RegisterFunction("XmlLoad", LoadFromScript);
        Run("function X_ASK() XmlLoad() end", "AddonQ");
        Run("function X_OWN() XmlLoad() end");

        for (const char* ask : { "X_ASK", "X_OWN" }) {
            uint64_t kept = KeepGlobal(ask);
            std::string name = std::string("XN") + ask;
            s_loaded = -1;
            s_template = "XClean";
            SetElement([&](uint32_t, uint64_t widget, const ext_xml_node*) {
                if (s_loaded == -1) {
                    s_loaded = 0;
                    s_target = widget;
                    CHECK(s_lua.call_function(kept, nullptr, nullptr) == 1);
                    CHECK(!lua_tainted);
                }
            });
            Run("X_F:CreateTexture('" + name + "', 'ARTWORK', 'XHidden')");
            SetNothing();
            s_lua.drop_function(kept);
            Run("local secure, by = issecurevariable('" + name + "In'); X_R = tostring(secure) .. ' ' .. tostring(by)");
            printf("    asked by %s: %d, %s\n", ask, s_loaded, String("X_R").c_str());
            CHECK(s_loaded == 1 && String("X_R") == (!strcmp(ask, "X_ASK") ? "nil AddonQ" : "1 nil"));
        }

        CHECK(Number("ERRS") == -12345);
        Seen();
    }

    Case("xml: an error and no memory while one more template is loaded");
    {
        LoadUi("<Texture name=\"XRaise\" virtual=\"true\"><Animations><AnimationGroup parentKey=\"x_key\"/></Animations></Texture>");
        // The table of the texture refuses a new key: the error leaves the load of the level.
        int result = -1;
        SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
            if (result == -1 && moment == EXT_XML_AFTER) {
                result = -2;
                Run("setmetatable(XRaised, { __newindex = function() error('no key') end, __index = getmetatable(XRaised).__index })");
                Taint taint = TaintNow();
                int top = lua_gettop(FrameScript_GetContext());
                result = s_xml.load_template(widget, "XRaise");
                CHECK(SameTaint(taint, TaintNow()) && lua_gettop(FrameScript_GetContext()) == top);
                // Its own mark is taken back.
                CHECK(s_xml.load_template(widget, "XWide") == 1);
            }
        });
        Run("X_T = X_F:CreateTexture('XRaised', 'ARTWORK', 'XHidden'); X_R = X_T:GetWidth()");
        SetNothing();
        printf("    %d, %s\n", result, String("ERR").c_str());
        CHECK(result == 0 && Number("ERRS") == 1 && String("ERR").find("no key") != std::string::npos && Number("X_R") > 63.9);
        Run("ERRS, ERR = nil, nil");

        const char* ignored;
        bool locked = true;
        FrameXML_AcquireHashNode("XRaise", ignored, locked);
        FrameXML_ReleaseHashNode("XRaise");
        CHECK(!locked);

        // Without memory nothing is raised, and the client goes on once there is some.
        int calls = 0;
        SetElement([&](uint32_t moment, uint64_t widget, const ext_xml_node*) {
            if (moment == EXT_XML_AFTER && !calls++) {
                Taint taint = TaintNow();
                int top = lua_gettop(FrameScript_GetContext());
                MemoryOut();
                result = s_xml.load_template(widget, "XClean");
                MemoryBack();
                CHECK(SameTaint(taint, TaintNow()) && lua_gettop(FrameScript_GetContext()) == top);
            }
        });
        Run("X_T = X_F:CreateTexture('XPoor', 'ARTWORK', 'XHidden'); X_R = type(X_T)");
        SetNothing();
        CHECK(calls == 1 && result == 0 && String("X_R") == "table");
        locked = true;
        FrameXML_AcquireHashNode("XClean", ignored, locked);
        FrameXML_ReleaseHashNode("XClean");
        CHECK(!locked);
        CHECK(Number("ERRS") == -12345);
        Seen();
    }
}

// ---- The scripts

static void SourceCases() {
    Case("xml: another source for a script file");
    {
        std::vector<std::string> files;
        std::string given;
        SetSource([&](const char* file, const char* text, size_t size, const char** other, size_t* otherSize) {
            files.push_back(std::string(file) + "=" + std::string(text, size));

            if (given.empty()) {
                return 0;
            }

            // Written over once the function returned: it was copied.
            *other = given.data();
            *otherSize = given.size();
            return 1;
        });
        std::string list = "<Script file=\"Code.lua\"/><Script>X_INLINE = 1</Script><Include file=\"Code.lua\"/>";
        WriteFile("archive.MPQ\\Interface\\Xml\\Code.lua", "X_CODE = (X_CODE or 0) + 1; X_TAINT = ClientTaint()");
        Sum plain = LoadUi(list);
        CHECK(files.size() == 2 && files[0] == "Interface\\Xml\\Code.lua=X_CODE = (X_CODE or 0) + 1; X_TAINT = ClientTaint()" && files[1] == files[0]);
        CHECK(Number("X_CODE") == 2 && Number("X_INLINE") == 1);
        // Another one: the name, the taint and the checksum are those of the file.
        given = "X_CODE = 'other'; X_TAINT = ClientTaint(); local ok, message = pcall(error, 'here', 2); X_WHERE = select(2, pcall(function() error('here') end))";
        Sum changed = LoadUi(list);
        CHECK(plain == changed && String("X_CODE") == "other" && String("X_TAINT") == "none");
        printf("    %s\n", String("X_WHERE").c_str());
        CHECK(String("X_WHERE") == "Interface\\Xml\\Code.lua:1: here");
        LoadUi(list, "AddonX");
        CHECK(String("X_TAINT") == "AddonX");
        // Zeros in it, and one that does not compile: the error of a file.
        given = std::string("X_CODE = #'a\0b'", 15);
        LoadUi(list);
        CHECK(Number("X_CODE") == 3);
        // Nonzero without a source, and a source with 0: the file.
        SetSource([](const char*, const char*, size_t, const char** other, size_t*) { *other = nullptr; return 1; });
        LoadUi(list);
        CHECK(Number("X_CODE") == 5);
        SetSource([](const char*, const char*, size_t, const char** other, size_t* size) { *other = "X_CODE = 'never'"; *size = 16; return 0; });
        LoadUi(list);
        CHECK(Number("X_CODE") == 7);
        // An empty one.
        SetSource([](const char*, const char*, size_t, const char** other, size_t* size) { *other = ""; *size = 0; return 1; });
        LoadUi(list);
        CHECK(Number("X_CODE") == 7);
        SetNothing();
        LoadUi(list);
        CHECK(Number("X_CODE") == 9);
    }

    Case("xml: what the scripts saved is never shown");
    {
        CreateDirectoryA("archive.MPQ\\WTF", nullptr);
        CreateDirectoryA("archive.MPQ\\WTF\\Account", nullptr);
        WriteFile("archive.MPQ\\WTF\\Account\\Saved.lua", "X_SAVED = (X_SAVED or 0) + 1");
        WriteFile("archive.MPQ\\WTF\\Saved.lua", "X_SAVED = (X_SAVED or 0) + 1");
        std::vector<std::string> files;
        SetSource([&](const char* file, const char*, size_t, const char** other, size_t* size) {
            files.push_back(file);
            *other = "X_CHANGED = 1";
            *size = 13;
            return 1;
        });
        MD5_CTX md5;
        MD5Init(&md5);
        CStatus status;
        FrameScript_ExecuteFile("WTF\\Account\\Saved.lua", nullptr, &md5, &status);
        FrameScript_ExecuteFile("wtf\\account\\saved.LUA", nullptr, &md5, &status);
        CHECK(Number("X_SAVED") == 2 && files.empty());
        // Every way to write that place: the test of the name alone, as most are no file of an archive.
        size_t size = 0;
        std::string folder(MAX_PATH, 0);
        folder.resize(GetCurrentDirectoryA(MAX_PATH, folder.data()));

        for (const std::string& name : { std::string("WTF\\Saved.lua"), std::string("wtf/Saved.lua"), std::string(".\\WTF\\Saved.lua"), std::string("./././wTf//Saved.lua"), std::string("Interface\\..\\WTF\\Saved.lua"), std::string("Interface\\Xml\\..\\..\\WTF\\Saved.lua"), std::string("WTF.\\Saved.lua"), std::string("WTF \\Saved.lua"), std::string("WTF. .\\Saved.lua"), std::string("WTF::$INDEX_ALLOCATION\\Saved.lua"), std::string("\\Games\\WTF\\Saved.lua"), folder + "\\WTF\\Saved.lua", folder + "/x/../WTF/Saved.lua", std::string("..\\Game\\WTF\\Saved.lua"), std::string("C:WTF\\Saved.lua"), std::string("\\\\?\\C:\\Game\\WTF\\Saved.lua"), std::string("WTF"), std::string("...\\WTF\\Saved.lua") }) {
            char* other = LoadListener::g_source(name.c_str(), "x", 1, &size);

            if (other || !files.empty()) {
                printf("    shown: %s\n", name.c_str());
            }

            CHECK(!other && files.empty());
        }

        for (const char* name : { "Interface\\WTF\\Code.lua", "Interface\\AddOns\\WTF\\Code.lua", "WTF2\\Code.lua", "XWTF\\Code.lua", "WTF\\..\\Interface\\Code.lua", "Interface\\Code.lua" }) {
            files.clear();
            char* other = LoadListener::g_source(name, "x", 1, &size);
            CHECK(other && size == 13 && !strcmp(other, "X_CHANGED = 1") && files.size() == 1);

            if (other) {
                SMemFree(other, __FILE__, __LINE__, 0);
            }
        }

        SetNothing();
        CHECK(Number("X_CHANGED") == -12345);
    }
}

// ---- What a call leaves as found

static lua_State* s_outer;
static lua_State* s_raise;
static int s_reached;

static void CallCases() {
    Case("xml: the functions run as the code of the client, and the taint is put back");
    {
        int calls = 0;
        auto clean = [&] {
            calls++;
            CHECK(!lua_tainted && !lua_taintexpected && !lua_taintedclosure);
            CHECK(G(FrameScript_GetContext())->GCthreshold == MAX_LUMEM);
            // What is written is clean, and what is left on the stack goes.
            Run("X_WRITTEN = 1");
            lua_pushstring(FrameScript_GetContext(), "left");
        };
        SetParsed([&](const char*, ext_xml_node*) { clean(); });
        SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { clean(); });
        SetSource([&](const char*, const char*, size_t, const char**, size_t*) { clean(); return 0; });
        int top = lua_gettop(FrameScript_GetContext());
        // LoadFile looks at the taint of the file after each load.
        LoadUi("<Script file=\"Plain.lua\"/><Frame name=\"XQ\"><Scripts><OnLoad>X_TAINT = ClientTaint()</OnLoad></Scripts></Frame>", "AddonX");
        CHECK(calls == 5 && String("X_TAINT") == "AddonX" && lua_gettop(FrameScript_GetContext()) == top);
        Run("X_R = tostring(issecurevariable('X_WRITTEN')) .. tostring(issecurevariable('XQ'))");
        CHECK(String("X_R") == "1nil");
        // A script of an addon that makes one.
        calls = 0;
        Run("CreateFrame('Frame', 'XR'); X_TAINT = ClientTaint(); X_WRITTEN = 2", "AddonY");
        CHECK(calls == 3 && String("X_TAINT") == "AddonY");
        // The code of the client is not tainted by them.
        Run("CreateFrame('Frame', 'XS'); X_TAINT = ClientTaint(); X_R = tostring(issecurevariable('XS'))");
        CHECK(calls == 6 && String("X_TAINT") == "none" && String("X_R") == "1");
        SetNothing();
    }

    Case("xml: a finalizer of an addon that is due runs in none of the calls");
    {
        auto push = [] {
            lua_State* L = FrameScript_GetContext();

            for (int i = 0; i < 50; i++) {
                lua_pushfstring(L, "made in the call %d", i);
                lua_settop(L, -2);
            }
        };
        XMLTree* tree = XMLTree_Load("<Ui><One/></Ui>", 15);
        SetParsed([&](const char*, ext_xml_node*) { push(); });
        SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { push(); });
        SetSource([&](const char*, const char*, size_t, const char**, size_t*) { push(); return 0; });
        uint64_t frame = WidgetOfGlobal("X_F");
        Armed("a function of set_parsed", "GcCount()", [&] { LoadListener::g_parsed("a.xml", XMLTree_GetRoot(tree)); });
        Armed("a function of set_element", "GcCount()", [&] { CHECK(LoadListener::g_calls.tell(LoadListener::BEFORE_LEVEL, frame, XMLTree_GetRoot(tree), nullptr)); });
        Armed("a function of set_source", "GcCount()", [&] { size_t size; CHECK(!LoadListener::g_source("a.lua", "x", 1, &size)); });
        // One that lets an error out: it stops there, the client says so and goes on.
        ClearLog();
        auto raise = [] { luaL_error(FrameScript_GetContext(), "out of the function"); };
        SetParsed([&](const char*, ext_xml_node*) { raise(); });
        SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { raise(); });
        SetSource([&](const char*, const char*, size_t, const char**, size_t*) { raise(); return 1; });
        Armed("an error out of the one of set_parsed", "GcCount()", [&] { LoadListener::g_parsed("a.xml", XMLTree_GetRoot(tree)); });
        Armed("an error out of the one of set_element", "GcCount()", [&] { CHECK(LoadListener::g_calls.tell(LoadListener::BEFORE_LEVEL, frame, XMLTree_GetRoot(tree), nullptr)); });
        Armed("an error out of the one of set_source", "GcCount()", [&] { size_t size; CHECK(!LoadListener::g_source("a.lua", "x", 1, &size)); });
        PrintLog("xml: ");
        CHECK(Logged("xml: a script error left the function of set_parsed: ") == 1 && Logged("xml: a script error left the function of set_element: ") == 1 && Logged("xml: a script error left the function of set_source: ") == 1 && Logged("out of the function") == 3);
        // No call runs any more.
        SetNothing();
        CHECK(!ExtensionTables::g_xmlCall && !s_xml.name(static_cast<ext_xml_node*>(static_cast<void*>(XMLTree_GetRoot(tree)))));
        XMLTree_Free(tree);

        // The whole load of a file with such functions, from a script of an addon that catches its errors.
        SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { raise(); });
        Run("local f = CreateFrame('Frame', 'XV', nil, 'XFrameT'); X_R = type(f) .. ' ' .. ClientTaint()", "AddonY");
        SetNothing();
        CHECK(Expect(Seen(), "load XV\n") && String("X_R") == "table AddonY" && Number("ERRS") == -12345);
    }

    Case("xml: a script error raised on a coroutine in the functions");
    {
        // The client told by a script that runs in a coroutine, itself resumed by another one: each of the three states
        // may raise, from the function or from a script it called there.
        FrameScript_RegisterFunction("XmlOuter", [](lua_State* L) { s_outer = L; return 0; });
        FrameScript_RegisterFunction("XmlRaise", [](lua_State*) { luaL_error(s_raise, "out of the function"); return 0; });
        FrameScript_RegisterFunction("XmlInner", [](lua_State* L) {
            XMLTree* tree = XMLTree_Load("<Ui><One/></Ui>", 15);
            XMLNode* root = XMLTree_GetRoot(tree);
            uint64_t frame = WidgetOfGlobal("X_F");
            lua_State* states[] = { FrameScript_GetContext(), s_outer, L };
            CHECK(states[0] != states[1] && states[1] != states[2] && states[0] != states[2]);

            for (lua_State* state : states) {
                for (lua_State* caller : { static_cast<lua_State*>(nullptr), states[0], states[1], states[2] }) {
                    for (int which = 0; which < 3; which++) {
                        struct Now { ptrdiff_t frame; int top; lua_longjmp* handler; ptrdiff_t errfunc; int calls; };
                        Now before[3];

                        for (int i = 0; i < 3; i++) {
                            before[i] = { saveci(states[i], states[i]->ci), lua_gettop(states[i]), states[i]->errorJmp, states[i]->errfunc, states[i]->nCcalls };
                        }

                        Taint taint = TaintNow();
                        lua_Protected* calls = luaD_protected;
                        s_raise = state;
                        auto raise = [&] {
                            lua_pushstring(L, "left");

                            if (caller) {
                                lua_getglobal(caller, "X_RAISE");
                                lua_call(caller, 0, 0);
                            }

                            luaL_error(state, "out of the function");
                        };
                        SetParsed([&](const char*, ext_xml_node*) { raise(); });
                        SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { raise(); });
                        SetSource([&](const char*, const char*, size_t, const char**, size_t*) { raise(); return 1; });
                        size_t size;

                        if (which == 0) {
                            LoadListener::g_parsed("a.xml", root);
                        } else if (which == 1) {
                            CHECK(LoadListener::g_calls.tell(LoadListener::BEFORE_LEVEL, frame, root, nullptr));
                        } else {
                            CHECK(!LoadListener::g_source("a.lua", "x", 1, &size));
                        }

                        s_reached++;

                        for (int i = 0; i < 3; i++) {
                            CHECK(saveci(states[i], states[i]->ci) == before[i].frame && lua_gettop(states[i]) == before[i].top && states[i]->errorJmp == before[i].handler && states[i]->errfunc == before[i].errfunc && states[i]->nCcalls == before[i].calls);
                        }

                        CHECK(SameTaint(taint, TaintNow()) && luaD_protected == calls && !ExtensionTables::g_xmlCall && !ExtensionTables::AsideActive());
                        SetNothing();
                    }
                }
            }

            XMLTree_Free(tree);
            return 0;
        });
        Run("function X_RAISE() local kept = {}; local function deep(n) if n == 0 then XmlRaise() else deep(n - 1); kept[n] = n end end; deep(20) end");
        ClearLog();
        s_reached = 0;
        // The error handler of a script around it is not told.
        Run("X_HANDLED = 0; X_AT = ''\n"
            "local inner = coroutine.create(function(a) local b = a + 1; local ok = xpcall(XmlInner, function(e) X_HANDLED = X_HANDLED + 1; return e end); X_AT = X_AT .. tostring(ok) .. b; coroutine.yield(b); X_AT = X_AT .. a; return 'end' end)\n"
            "local outer = coroutine.create(function() XmlOuter(); local r = tostring(select(2, coroutine.resume(inner, 1))); X_AT = X_AT .. r; r = tostring(select(2, coroutine.resume(inner))); X_AT = X_AT .. r; return 'over' end)\n"
            "local r = tostring(select(2, coroutine.resume(outer))); X_AT = X_AT .. r .. coroutine.status(outer) .. coroutine.status(inner)");
        printf("    %d errors caught, the scripts: %s\n", s_reached, String("X_AT").c_str());
        CHECK(s_reached == 36 && Logged("out of the function") == 36 && Logged("xml: a script error left the function of ") == 36);
        CHECK(String("X_AT") == "true221endoverdeaddead" && Number("X_HANDLED") == 0 && Number("ERRS") == -12345);

        // A closure over the locals of a script the error jumped over keeps their values: raised past the coroutine it
        // ran on, then on that coroutine.
        FrameScript_RegisterFunction("XmlJumped", [](lua_State* L) {
            s_raise = lua_toboolean(L, 1) ? FrameScript_GetContext() : L;
            SetElement([&](uint32_t, uint64_t, const ext_xml_node*) {
                lua_getglobal(L, "X_CLOSE");
                lua_call(L, 0, 0);
            });
            CHECK(LoadListener::g_calls.tell(LoadListener::BEFORE_LEVEL, WidgetOfGlobal("X_F"), nullptr, nullptr));
            SetNothing();
            return 0;
        });
        Run("function X_CLOSE() local a, b, c = 'a', 'b', 'c'; X_GET = function() return a .. b .. c end; XmlRaise() end");

        for (const char* past : { "true", "false" }) {
            Run(std::string("X_GET = nil; X_R = select(2, coroutine.resume(coroutine.create(function() XmlJumped(") + past + "); local x, y, z, u, v, w = 1, 2, 3, 4, 5, 6; return X_GET() .. x .. y .. z .. u .. v .. w end)))");
            CHECK(String("X_R") == "abc123456");
        }

        // A whole object made in a coroutine, with functions that raise on it.
        SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { luaL_error(s_outer, "out of the function"); });
        Run("X_R = select(2, coroutine.resume(coroutine.create(function() XmlOuter(); local t = X_F:CreateTexture(nil, 'ARTWORK', 'XTexU'); return type(t) .. floor(t:GetWidth() + 0.5) end)))");
        SetNothing();
        CHECK(String("X_R") == "table8" && !lua_hostdepth);
    }

    Case("xml: no memory in the functions");
    {
        XMLTree* tree = XMLTree_Load("<Ui><One/></Ui>", 15);
        uint64_t frame = WidgetOfGlobal("X_F");
        int reached = 0;
        auto poor = [&] {
            MemoryOut();
            reached++;
            lua_newtable(FrameScript_GetContext());
            reached += 100;
        };
        ClearLog();
        SetParsed([&](const char*, ext_xml_node*) { poor(); });
        SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { poor(); });
        SetSource([&](const char*, const char*, size_t, const char**, size_t*) { poor(); return 1; });
        LoadListener::g_parsed("a.xml", XMLTree_GetRoot(tree));
        MemoryBack();
        CHECK(LoadListener::g_calls.tell(LoadListener::BEFORE_LEVEL, frame, XMLTree_GetRoot(tree), nullptr));
        MemoryBack();
        size_t size;
        CHECK(!LoadListener::g_source("a.lua", "x", 1, &size));
        MemoryBack();
        CHECK(reached == 3 && Logged("xml: a script error left the function of ") == 3);
        SetNothing();

        // And with no memory before the call: the tree is read and changed all the same, nothing of Lua is needed.
        SetParsed([&](const char*, ext_xml_node* root) { CHECK(s_xml.add(root, nullptr, "Two") && Text(root) == "Ui(One Two)"); });
        SetElement([&](uint32_t, uint64_t, const ext_xml_node* node) { CHECK(Text(node) == "Ui(One Two)"); reached = 0; });
        MemoryOut();
        LoadListener::g_parsed("a.xml", XMLTree_GetRoot(tree));
        CHECK(LoadListener::g_calls.tell(LoadListener::BEFORE_LEVEL, frame, XMLTree_GetRoot(tree), nullptr) && reached == 0);
        MemoryBack();
        SetNothing();
        XMLTree_Free(tree);
    }
}

static void ThreadCases() {
    Case("xml: another thread changes nothing and reads nothing");
    {
        int elements = 0;
        SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { elements++; });
        SetSource([&](const char*, const char*, size_t, const char**, size_t*) { elements += 10; return 0; });
        SetParsed([&](const char*, ext_xml_node* root) {
            elements += 100;
            std::thread([&] {
                SetNothing();
                CHECK(!s_xml.name(root) && !s_xml.text(root) && !s_xml.attribute(root, "a") && !s_xml.attribute_at(root, 0, nullptr, nullptr) && !s_xml.parent(root) && !s_xml.first_child(root) && !s_xml.next(root));
                CHECK(!s_xml.set_name(root, "N") && !s_xml.set_text(root, "t") && !s_xml.set_attribute(root, "k", "v") && !s_xml.add(root, nullptr, "N") && !s_xml.copy(root, root, nullptr) && !s_xml.move(root, root, nullptr) && !s_xml.remove(root) && !s_xml.load_template(1, "XWide"));
            }).join();
        });
        LoadUi("<Script file=\"Plain.lua\"/><Frame/>");
        CHECK(elements == 113);
        SetNothing();
    }
}

// ---- What it costs

static void Measure(const char* name, double& best) {
    auto start = std::chrono::steady_clock::now();
    LoadFile(name);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    best = ms < best ? ms : best;
}

static void CostCases() {
    Case("xml: cost of the functions on a file of 2000 frames");
    {
        std::string text = "<Ui>";

        for (int i = 0; i < 2000; i++) {
            text += "<Frame inherits=\"XPlainT\"/>";
        }

        LoadUi("<Frame name=\"XPlainT\" virtual=\"true\"><Layers><Layer level=\"ARTWORK\"><Texture inherits=\"XTexU\"/><Texture inherits=\"XTexT\"/><FontString/></Layer></Layers></Frame>");
        WriteFile("archive.MPQ\\Interface\\Xml\\Large.xml", (text + "</Ui>").c_str());
        double none = 1e9;
        double listening = 1e9;
        int told = 0;

        // One after the other: the more frames there are, the longer one more takes.
        for (int run = 0; run < 5; run++) {
            SetNothing();
            Measure("Interface\\Xml\\Large.xml", none);
            SetElement([&](uint32_t, uint64_t, const ext_xml_node*) { told++; });
            SetParsed([](const char*, ext_xml_node*) {});
            Measure("Interface\\Xml\\Large.xml", listening);
        }

        SetNothing();
        printf("    no function %.2f ms, functions that listen %.2f ms, %d moments a load (best of 5)\n", none, listening, told / 5);
        CHECK(told == 5 * 2000 * (5 + 7 + 5 + 3));
    }
}

void XmlCases() {
    CreateDirectoryA("archive.MPQ\\Interface\\Xml", nullptr);
    CGxDevice* device = g_theGxDevicePtr;
    SilentDevice* silent = new SilentDevice();
    g_theGxDevicePtr = silent;
    CSimpleTop* top = new (__FILE__, __LINE__) CSimpleTop();
    RegisterSimpleFrameScriptMethods();
    FrameXML_RegisterDefault();
    FrameScript_RegisterFunction("XmlNote", Note);
    FrameScript_RegisterFunction("ClientTaint", ClientTaint);
    FrameScript_RegisterFunction("GcCount", ClientGcCount);
    Run("ERRS, ERR = nil, nil");
    CHECK(s_xml.struct_size == 152 && s_xml.version == 1);

    TreeCases();
    MomentCases();
    DestroyedCases();
    TemplateCases();
    BusyCases();
    SourceCases();
    CallCases();
    ThreadCases();
    CostCases();

    SetNothing();
    Run("ERRS, ERR = nil, nil");
    delete top;
    FrameXML_FreeHashNodes();
    FrameXML_ClearFactories();
    g_theGxDevicePtr = device;
}
