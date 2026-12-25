#include <algorithm>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <typeinfo>
#include <vector>
#include "engine/ui/xml/FrameXML.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/ui/frames/CLayoutFrame.h"
#include "engine/ui/widgets/CSimpleButton.h"
#include "engine/ui/widgets/CSimpleCheckbox.h"
#include "engine/ui/widgets/CSimpleColorSelect.h"
#include "engine/ui/widgets/CSimpleEditBox.h"
#include "engine/ui/regions/CSimpleFont.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/widgets/CSimpleHTML.h"
#include "engine/ui/widgets/CSimpleMessageFrame.h"
#include "engine/ui/widgets/CSimpleMessageScrollFrame.h"
#include "engine/ui/widgets/CSimpleModel.h"
#include "engine/ui/widgets/CSimpleMovieFrame.h"
#include "engine/ui/widgets/CSimpleScrollFrame.h"
#include "engine/ui/widgets/CSimpleSlider.h"
#include "engine/ui/widgets/CSimpleStatusBar.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/LoadListener.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/storm/storm.h"
#include "engine/storm/crypto/MD5.h"
#include "third-party/lua-5.1/src/lua.h"

namespace LoadListener {
    bool g_elements;
    bool g_loads;
    Elements g_calls;
    void (*g_parsed)(const char* file, XMLNode* root);
}

static CFrameXMLStatus s_frameXMLStatus;

static uint32_t s_progressTotal;

static uint32_t s_progressFiles;

static void* s_progressParam;

static void (*s_progressCallback)(float progress, void* param);

static int32_t s_debugLevel;

static TSHashTable<HashedNode, HASHKEY_STRI> s_virtualNodes;

/**
 * The nodes that are busy, the outermost first. A null one stands for the load that is counted: there is one at most,
 * and the templates of that load lie after it.
 */
static std::vector<HashedNode*> s_busyNodes;

/** The number of the object of the load that is counted; 0 as long as it is not made. */
static uint64_t s_loadNumber;

static TSHashTable<FrameFactoryNode, HASHKEY_STRI> s_factories;

XMLTree* FrameXML_LoadXML(const char* filename, MD5_CTX* md5, CStatus* status) {
    void* data;
    uint32_t size;

    if (!SFile::ReadFile(nullptr, filename, &data, &size, 0, 1, nullptr)) {
        status->Add(STATUS_ERROR, "Couldn't open %s", filename);
        return nullptr;
    }

    MD5Update(md5, static_cast<const uint8_t*>(data), size);

    XMLTree* tree = XMLTree_Load(static_cast<const char*>(data), size);

    if (!tree) {
        status->Add(STATUS_ERROR, "Couldn't parse XML in %s", filename);
    }

    SFile::Unload(data);

    return tree;
}

void FrameXML_SetDebugLevel(int32_t level) {
    s_debugLevel = level;
}

int32_t FrameXML_GetDebugLevel() {
    return s_debugLevel;
}

int32_t FrameXML_GuessNumFiles(const char* toc) {
    int32_t count = 0;
    const char* p = toc;
    STORM_ASSERT(p);

    while (*p) {
        while (*p == '\r' || *p == '\n') {
            p++;
        }

        char c = *p;

        if (!c) {
            break;
        }

        if (c != '#') {
            count++;
        }

        while (c != '\r' && c != '\n') {
            c = *++p;

            if (!c) {
                return count;
            }
        }
    }

    return count;
}

CSimpleFrame* Create_SimpleCheckButton(CSimpleFrame* parent) {
    void* data = CSimpleCheckbox::Alloc(sizeof(CSimpleCheckbox));
    return data ? new (data) CSimpleCheckbox(parent) : nullptr;
}

CSimpleFrame* Create_SimpleEditBox(CSimpleFrame* parent) {
    void* data = CSimpleEditBox::Alloc(sizeof(CSimpleEditBox));
    return data ? new (data) CSimpleEditBox(parent) : nullptr;
}

CSimpleFrame* Create_SimpleMessageFrame(CSimpleFrame* parent) {
    void* data = CSimpleMessageFrame::Alloc(sizeof(CSimpleMessageFrame));
    return data ? new (data) CSimpleMessageFrame(parent) : nullptr;
}

CSimpleFrame* Create_SimpleModel(CSimpleFrame* parent) {
    void* data = CSimpleModel::Alloc(sizeof(CSimpleModel));
    return data ? new (data) CSimpleModel(parent) : nullptr;
}

CSimpleFrame* Create_SimpleScrollFrame(CSimpleFrame* parent) {
    void* data = CSimpleScrollFrame::Alloc(sizeof(CSimpleScrollFrame));
    return data ? new (data) CSimpleScrollFrame(parent) : nullptr;
}

CSimpleFrame* Create_SimpleScrollingMessageFrame(CSimpleFrame* parent) {
    void* data = CSimpleMessageScrollFrame::Alloc(sizeof(CSimpleMessageScrollFrame));
    return data ? new (data) CSimpleMessageScrollFrame(parent, 8) : nullptr;
}

CSimpleFrame* Create_SimpleSlider(CSimpleFrame* parent) {
    void* data = CSimpleSlider::Alloc(sizeof(CSimpleSlider));
    return data ? new (data) CSimpleSlider(parent) : nullptr;
}

CSimpleFrame* Create_SimpleHTML(CSimpleFrame* parent) {
    void* data = CSimpleHTML::Alloc(sizeof(CSimpleHTML));
    return data ? new (data) CSimpleHTML(parent) : nullptr;
}

CSimpleFrame* Create_SimpleStatusBar(CSimpleFrame* parent) {
    void* data = CSimpleStatusBar::Alloc(sizeof(CSimpleStatusBar));
    return data ? new (data) CSimpleStatusBar(parent) : nullptr;
}

CSimpleFrame* Create_SimpleColorSelect(CSimpleFrame* parent) {
    void* data = CSimpleColorSelect::Alloc(sizeof(CSimpleColorSelect));
    return data ? new (data) CSimpleColorSelect(parent) : nullptr;
}

CSimpleFrame* Create_SimpleMovieFrame(CSimpleFrame* parent) {
    void* data = CSimpleMovieFrame::Alloc(sizeof(CSimpleMovieFrame));
    return data ? new (data) CSimpleMovieFrame(parent) : nullptr;
}

void FrameXML_RegisterLoadProgressCallback(void (*callback)(float progress, void* param), void* param, uint32_t total) {
    s_progressCallback = callback;
    s_progressParam = param;
    s_progressFiles = 0;
    s_progressTotal = total;
}

CSimpleFrame* Create_SimpleButton(CSimpleFrame* parent) {
    void* data = CSimpleButton::Alloc(sizeof(CSimpleButton));
    return data ? new (data) CSimpleButton(parent) : nullptr;
}

inline void* CSimpleFrame::Alloc(size_t bytes) {
    STORM_ASSERT(bytes <= s_simpleFrameHeap.BytesPerData());
    return s_simpleFrameHeap.GetData(0, typeid(CSimpleFrame).name(), SLOG_OBJECT);
}

CSimpleFrame* Create_SimpleFrame(CSimpleFrame* parent) {
    void* data = CSimpleFrame::Alloc(sizeof(CSimpleFrame));
    return data ? new (data) CSimpleFrame(parent) : nullptr;
}

HashedNode::~HashedNode() {
    STORM_ASSERT(!this->busy);

    if (this->node) {
        delete this->node;
    }

    if (this->replacement) {
        delete this->replacement;
    }
}

/**
 * Releases the busy nodes down to `depth`, the innermost first. The load that is counted goes with them when it lies
 * above: a script error jumped over it, and it is told as over.
 */
static void ReleaseHashNodes(int32_t depth) {
    XMLNode* replaced = nullptr;
    bool jumped = false;

    while (s_busyNodes.size() > static_cast<size_t>(depth)) {
        HashedNode* hashed = s_busyNodes.back();
        s_busyNodes.pop_back();

        if (!hashed) {
            jumped = true;
            continue;
        }

        hashed->busy = false;

        if (hashed->replacement) {
            hashed->node->m_next = replaced;
            replaced = hashed->node;
            hashed->node = hashed->replacement;
            hashed->taint = nullptr;
            hashed->replacement = nullptr;
        }
    }

    lua_hostdepth = static_cast<int32_t>(s_busyNodes.size());

    // Last, once all is in place: a node gives its compiled script back to the Lua. It deletes the next one too.
    delete replaced;

    if (jumped) {
        uint64_t number = s_loadNumber;
        s_loadNumber = 0;

        // A load jumped over before its object was made is the load of nothing.
        if (number) {
            LoadListener::g_calls.ended(number, true);
        }
    }
}

bool LoadListener::BeginLoad() {
    if (std::find(s_busyNodes.begin(), s_busyNodes.end(), nullptr) != s_busyNodes.end()) {
        return false;
    }

    s_loadNumber = 0;
    s_busyNodes.push_back(nullptr);
    // A script error that jumps over the end of the load is followed by the release of what is held.
    lua_hostdepth = static_cast<int32_t>(s_busyNodes.size());
    lua_hostunwind = ReleaseHashNodes;
    return true;
}

void LoadListener::LoadOf(FrameScript_Object* object) {
    s_loadNumber = g_calls.number(object);
}

void LoadListener::EndLoad() {
    for (size_t depth = s_busyNodes.size(); depth > 0; depth--) {
        if (!s_busyNodes[depth - 1]) {
            // What the load still holds goes first, then the load itself: it is over before anybody is told, so that
            // what is made from there on is a load of its own.
            ReleaseHashNodes(static_cast<int32_t>(depth));
            s_busyNodes.pop_back();
            lua_hostdepth = static_cast<int32_t>(s_busyNodes.size());
            uint64_t number = s_loadNumber;
            s_loadNumber = 0;

            if (number) {
                g_calls.ended(number, false);
            }

            return;
        }
    }
}

bool FrameXML_BusyNodeTaint(const XMLNode* node, const char*& taint) {
    for (size_t depth = s_busyNodes.size(); depth > 0; depth--) {
        const HashedNode* hashed = s_busyNodes[depth - 1];

        if (hashed && hashed->node == node) {
            taint = hashed->taint;
            return true;
        }
    }

    return false;
}

void FrameXML_FreeHashNodes() {
    // No template is being loaded, so no definition waits for the end of a load either.
    STORM_ASSERT(s_busyNodes.empty());
    s_busyNodes.clear();
    lua_hostdepth = 0;
    s_virtualNodes.InternalClear(0);
}

void FrameXML_ClearFactories() {
    s_factories.InternalClear(0);
    XMLTree_Cleanup();
}

XMLNode* FrameXML_AcquireHashNode(const char* name, const char*& taint, bool& locked) {
    HashedNode* hashed = s_virtualNodes.Ptr(name);

    if (!hashed) {
        return nullptr;
    }

    locked = hashed->busy;
    taint = hashed->taint;

    if (!locked) {
        hashed->busy = true;
        s_busyNodes.push_back(hashed);
        // A script error that jumps over the release is followed by this one.
        lua_hostdepth = static_cast<int32_t>(s_busyNodes.size());
        lua_hostunwind = ReleaseHashNodes;
    }

    return hashed->node;
}

void FrameXML_ReleaseHashNode(const char* name) {
    HashedNode* hashnode = s_virtualNodes.Ptr(name);
    STORM_ASSERT(hashnode);

    for (size_t depth = s_busyNodes.size(); depth > 0; depth--) {
        if (s_busyNodes[depth - 1] == hashnode) {
            ReleaseHashNodes(static_cast<int32_t>(depth - 1));
            break;
        }
    }
}

void CFrameXMLStatus::Add(STATUS_TYPE severity, const char* format, ...) {
    char buffer[512];

    va_list args;
    va_start(args, format);
    SStrVPrintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    DebugLog(buffer);
}

CSimpleFrame* FrameXML_CreateFrame(XMLNode* node, CSimpleFrame* parent, CStatus* status) {
    if (s_debugLevel > 0) {
        const char* frameName = node->GetAttributeByName("name");

        if (frameName && *frameName) {
            status->Add(STATUS_INFO, "-- Creating %s named %s", node->m_name.m_str, frameName);
        } else {
            status->Add(STATUS_INFO, "-- Creating unnamed %s", node->m_name.m_str);
        }
    }

    FrameFactoryNode* factory = s_factories.Ptr(node->m_name.m_str);

    if (!factory) {
        status->Add(STATUS_WARNING, "Unknown frame type: %s", node->m_name.m_str);
        return nullptr;
    }

    const char* parentName = node->GetAttributeByName("parent");

    if (!parentName) {
        XMLNode* current = node;

        do {
            const char* inherits = current->GetAttributeByName("inherits");

            if (!inherits || !*inherits) {
                break;
            }

            char inheritName[1024];

            do {
                SStrTokenize(&inherits, inheritName, sizeof(inheritName), " ,", nullptr);

                if (!inheritName[0]) {
                    break;
                }

                const char* taint;
                bool locked;
                current = FrameXML_AcquireHashNode(inheritName, taint, locked);

                if (current && !locked) {
                    parentName = current->GetAttributeByName("parent");
                    FrameXML_ReleaseHashNode(inheritName);
                }
            } while (inheritName[0]);

            if (parentName) {
                break;
            }
        } while (current);
    }

    if (parentName && *parentName) {
        if (!CSimpleFrame::s_objectType) {
            CSimpleFrame::s_objectType = ++FrameScript_Object::s_objectTypes;
        }

        parent = static_cast<CSimpleFrame*>(CScriptObject::GetScriptObjectByName(parentName, CSimpleFrame::s_objectType));

        if (!parent) {
            status->Add(STATUS_WARNING, "Couldn't find frame parent: %s", parentName);
        }
    }

    CSimpleFrame* frame = factory->m_factory(parent);

    if (!frame) {
        status->Add(STATUS_WARNING, "Unable to create frame type: %s", node->m_name.m_str);
        return nullptr;
    }

    if (factory->m_unique) {
        s_factories.Delete(factory);
    }

    LoadListener::Outermost load(frame);
    frame->PreLoadXML(node, status);

    if (!LoadListener::Level(frame, node, status)) {
        return nullptr;
    }

    frame->PostLoadXML(node, status);

    return frame;
}

void FrameXML_StoreHashNode(XMLNode* node, const char* name, const char* taint, CStatus* status) {
    HashedNode* hashed = s_virtualNodes.Ptr(name);

    if (hashed) {
        if (!hashed->taint || taint || hashed->replacement) {
            status->Add(STATUS_WARNING, "Virtual object named %s already exists", name);
            return;
        }

        // The nodes of one that is being loaded are read up to the end of the load.
        if (hashed->busy) {
            hashed->replacement = node;
        } else {
            delete hashed->node;
        }
    } else {
        hashed = s_virtualNodes.New(name, 0, 0);
    }

    if (!hashed->replacement) {
        hashed->node = node;
        hashed->taint = taint;
    }

    node->Detach();

    if (s_debugLevel > 0) {
        status->Add(STATUS_INFO, "-- Added virtual frame %s", name);
    }
}

int32_t FrameXML_RegisterFactory(const char* name, CSimpleFrame* (*factory)(CSimpleFrame* parent), bool unique) {
    if (s_factories.Ptr(name)) {
        return 0;
    }

    FrameFactoryNode* node = s_factories.New(name, 0, 0);
    node->m_factory = factory;
    node->m_unique = unique;

    return 1;
}

int32_t FrameXML_RegisterDefault() {
    FrameXML_RegisterFactory("Button", Create_SimpleButton, false);
    FrameXML_RegisterFactory("CheckButton", Create_SimpleCheckButton, false);
    FrameXML_RegisterFactory("EditBox", Create_SimpleEditBox, false);
    FrameXML_RegisterFactory("Frame", Create_SimpleFrame, false);
    FrameXML_RegisterFactory("MessageFrame", Create_SimpleMessageFrame, false);
    FrameXML_RegisterFactory("Model", Create_SimpleModel, false);
    FrameXML_RegisterFactory("ScrollFrame", Create_SimpleScrollFrame, false);
    FrameXML_RegisterFactory("ScrollingMessageFrame", Create_SimpleScrollingMessageFrame, false);
    FrameXML_RegisterFactory("Slider", Create_SimpleSlider, false);
    FrameXML_RegisterFactory("SimpleHTML", Create_SimpleHTML, false);
    FrameXML_RegisterFactory("StatusBar", Create_SimpleStatusBar, false);
    FrameXML_RegisterFactory("ColorSelect", Create_SimpleColorSelect, false);
    FrameXML_RegisterFactory("MovieFrame", Create_SimpleMovieFrame, false);

    return 1;
}

int32_t FrameXML_ProcessFile(const char* filename, const char* wrapper, MD5_CTX* md5, CStatus* status) {
    char cleanPath[260];

    if (SStrStr(filename, "..")) {
        SStrCopy(cleanPath, filename, sizeof(cleanPath));

        for (char* dots = SStrStr(cleanPath, ".."); dots; dots = SStrStr(cleanPath, "..")) {
            char before = dots[-1];

            if (before != '\\' && before != '/') {
                break;
            }

            char after = dots[2];

            if (after != '\\' && after != '/') {
                break;
            }

            char* dir = dots - 2;

            while (dir >= cleanPath && *dir != '\\' && *dir != '/') {
                dir--;
            }

            SStrCopy(dir + 1, dots + 3, STORM_MAX_STR);
        }

        filename = cleanPath;
    }

    const char* extension = SStrChrR(const_cast<char*>(filename), '.');

    if (extension && !SStrCmpI(extension, ".lua", STORM_MAX_STR)) {
        return FrameScript_ExecuteFile(filename, wrapper, md5, status);
    }

    XMLTree* tree = FrameXML_LoadXML(filename, md5, status);

    if (!tree) {
        return 0;
    }

    if (LoadListener::g_parsed) {
        LoadListener::g_parsed(filename, XMLTree_GetRoot(tree));
    }

    CStatus fileStatus;
    XMLNode* child = XMLTree_GetRoot(tree)->m_child;

    if (child) {
        XMLNode* next;

        do {
            next = child->m_next;

            if (!SStrCmpI(child->m_name.m_str, "Include", STORM_MAX_STR)) {
                const char* file = child->GetAttributeByName("file");

                if (file) {
                    char includePath[260];
                    const char* slash = SStrChrR(const_cast<char*>(filename), '\\');

                    if (slash) {
                        size_t length = slash - filename + 1;

                        if (length < sizeof(includePath)) {
                            SStrCopy(includePath, filename, sizeof(includePath));
                            includePath[length] = '\0';
                            SStrPack(includePath, file, sizeof(includePath));
                        }
                    } else {
                        SStrCopy(includePath, file, sizeof(includePath));
                    }

                    FrameXML_ProcessFile(includePath, wrapper, md5, &fileStatus);
                } else {
                    fileStatus.Add(STATUS_ERROR, "Element 'Include' without file attribute");
                }
            } else if (!SStrCmpI(child->m_name.m_str, "Script", STORM_MAX_STR)) {
                const char* file = child->GetAttributeByName("file");

                if (file) {
                    char scriptPath[260];
                    const char* slash = SStrChrR(const_cast<char*>(filename), '\\');

                    if (slash) {
                        size_t length = slash - filename + 1;

                        if (length < sizeof(scriptPath)) {
                            SStrCopy(scriptPath, filename, sizeof(scriptPath));
                            scriptPath[length] = '\0';
                            SStrPack(scriptPath, file, sizeof(scriptPath));
                        }
                    } else {
                        SStrCopy(scriptPath, file, sizeof(scriptPath));
                    }

                    FrameScript_ExecuteFile(scriptPath, wrapper, md5, &fileStatus);
                }

                const char* body = child->m_body;

                if (body && *body) {
                    char scriptName[271];
                    SStrPrintf(scriptName, sizeof(scriptName), "%s:<Scripts>", filename);
                    FrameScript_Execute(body, scriptName, lua_tainted);
                }
            } else if (!SStrCmpI(child->m_name.m_str, "Font", STORM_MAX_STR)) {
                const char* fontName = child->GetAttributeByName("name");

                if (fontName && *fontName) {
                    CSimpleFont* font = CSimpleFont::GetFont(fontName, 1);
                    font->LoadXML(child, status);
                } else {
                    fileStatus.Add(STATUS_WARNING, "Unnamed font node at top level");
                }
            } else {
                const char* isVirtual = child->GetAttributeByName("virtual");

                if (isVirtual && !SStrCmpI(isVirtual, "true", STORM_MAX_STR)) {
                    const char* virtualName = child->GetAttributeByName("name");

                    if (virtualName && *virtualName) {
                        FrameXML_StoreHashNode(child, virtualName, lua_tainted, &fileStatus);
                    } else {
                        fileStatus.Add(STATUS_WARNING, "Unnamed virtual node at top level");
                    }
                } else {
                    FrameXML_CreateFrame(child, nullptr, &fileStatus);
                    CLayoutFrame::ResizePending();
                }
            }

            child = next;
        } while (next);
    }

    XMLTree_Free(tree);

    if (s_debugLevel > 0 || fileStatus.m_highestSeverity > STATUS_INFO) {
        fileStatus.Prepend(STATUS_INFO, "++ Loading file %s", filename);
    }

    status->Add(fileStatus);

    return 1;
}

int32_t FrameXML_CreateFrames(const char* tocFile, const char* wrapper, MD5_CTX* md5, CStatus* status) {
    if (!status) {
        status = &s_frameXMLStatus;
    }

    char tocPath[260];
    memset(tocPath, 0, sizeof(tocPath));

    const char* slash = SStrChrR(const_cast<char*>(tocFile), '\\');

    if (slash) {
        size_t length = slash - tocFile + 1;

        if (length < sizeof(tocPath) - 1) {
            SStrCopy(tocPath, tocFile, length + 1);
            tocPath[length] = '\0';
        }
    }

    void* data;
    uint32_t size;

    if (!SFile::ReadFile(nullptr, tocFile, &data, &size, 1, 1, nullptr)) {
        status->Add(STATUS_ERROR, "Couldn't open %s", tocFile);
        return 0;
    }

    MD5Update(md5, static_cast<const uint8_t*>(data), size);

    const char* text = static_cast<const char*>(data);

    if (static_cast<uint8_t>(text[0]) == 0xEF && static_cast<uint8_t>(text[1]) == 0xBB && static_cast<uint8_t>(text[2]) == 0xBF) {
        text += 3;
    }

    CStatus tocStatus;
    char line[1024];

    do {
        SStrTokenize(&text, line, sizeof(line), "\r\n", nullptr);

        if (!line[0]) {
            break;
        }

        if (line[0] != '#') {
            char path[260];
            SStrCopy(path, tocPath, sizeof(path));
            SStrPack(path, line, sizeof(path));

            size_t length = SStrLen(path);
            char* end = &path[length];

            if (path[length - 1] == ' ') {
                do {
                    if (end <= path) {
                        break;
                    }

                    end--;
                } while (end[-1] == ' ');
            }

            *end = '\0';

            FrameXML_ProcessFile(path, wrapper, md5, &tocStatus);

            if (s_progressCallback && s_progressFiles < s_progressTotal) {
                s_progressFiles++;
                s_progressCallback(static_cast<float>(s_progressFiles) / static_cast<float>(s_progressTotal), s_progressParam);
            }
        }
    } while (line[0]);

    XMLTree_Cleanup();
    SFile::Unload(data);

    if (s_debugLevel > 0 || tocStatus.m_highestSeverity > STATUS_INFO) {
        tocStatus.Prepend(STATUS_INFO, "** Loading table of contents %s", tocFile);
    }

    status->Add(tocStatus);

    return 1;
}
