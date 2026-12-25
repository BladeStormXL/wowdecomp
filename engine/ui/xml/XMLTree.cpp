#include <cstddef>
#include <cstdint>
#include <cstring>
#include <typeinfo>
#include <expat.h>
#include "engine/ui/xml/XMLTree.h"
#include "engine/memory/CDataAllocator.h"
#include "engine/storm/storm.h"

static XML_Parser s_parser;

static XMLNode* s_freeNodes;

CDataAllocator XMLNode::s_XMLNodeHeap(sizeof(XMLNode), 1170);

static void end_element(void* userData, const char* name) {
    XMLTree* tree = static_cast<XMLTree*>(userData);
    tree->m_current = tree->m_current->m_parent;
}

static void handle_body(void* userData, const char* s, int len) {
    XMLNode* node = static_cast<XMLTree*>(userData)->m_current;

    if (!len) {
        return;
    }

    if (!node->m_body) {
        int32_t i = 0;

        while (i < len) {
            char c = s[i];

            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
                break;
            }

            i++;
        }

        if (i >= len) {
            return;
        }
    }

    node->m_body = static_cast<char*>(SMemReAlloc(node->m_body, node->m_bodyLen + len + 1, __FILE__, __LINE__, 0));
    memcpy(&node->m_body[node->m_bodyLen], s, len);
    node->m_bodyLen += len;
    node->m_body[node->m_bodyLen] = '\0';
}

void XMLNode::Detach() {
    if (!this->m_parent) {
        return;
    }

    XMLNode* child = this->m_parent->m_child;

    if (child == this) {
        this->m_parent->m_child = this->m_next;
    } else {
        while (child->m_next != this) {
            child = child->m_next;
        }

        child->m_next = this->m_next;
    }

    this->m_next = nullptr;
    this->m_parent = nullptr;
}

void XMLNode::Init(XMLNode* parent, const char* name) {
    this->m_parent = parent;
    this->m_child = nullptr;
    this->m_name.Copy(name);
    this->m_body = nullptr;
    this->m_bodyLen = 0;

    if (this->m_parent && this->m_parent->m_body) {
        this->m_userData = nullptr;
        this->m_next = nullptr;
        this->m_offset = this->m_parent->m_bodyLen;
    } else {
        this->m_offset = 0;
        this->m_userData = nullptr;
        this->m_next = nullptr;
    }
}

XMLNode* XMLNode::GetChildByName(const char* name) {
    for (XMLNode* child = this->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, name, STORM_MAX_STR)) {
            return child;
        }
    }

    return nullptr;
}

const char* XMLNode::GetAttributeByName(const char* name) {
    uint32_t count = this->m_attributes.Count();

    for (uint32_t i = 0; i < count; i++) {
        if (!SStrCmpI(this->m_attributes[i].m_name.m_str, name, STORM_MAX_STR)) {
            return this->m_attributes[i].m_value.m_str;
        }
    }

    return nullptr;
}

void XMLTree_Cleanup() {
    if (s_parser) {
        XML_ParserFree(s_parser);
        s_parser = nullptr;
    }

    while (s_freeNodes) {
        XMLNode* node = s_freeNodes;
        s_freeNodes = node->m_next;
        node->m_next = nullptr;
        delete node;
    }
}

XMLNode::~XMLNode() {
    if (this->m_userData) {
        delete this->m_userData;
    }

    if (this->m_next) {
        delete this->m_next;
    }

    if (this->m_child) {
        delete this->m_child;
    }

    if (this->m_body) {
        SMemFree(this->m_body, __FILE__, __LINE__, 0);
    }
}

void* XMLNode::operator new(size_t bytes) noexcept {
    STORM_ASSERT(bytes <= XMLNode::s_XMLNodeHeap.BytesPerData());
    return XMLNode::s_XMLNodeHeap.GetData(0, typeid(XMLNode).name(), SLOG_OBJECT);
}

void XMLNode::operator delete(void* ptr) {
    if (ptr) {
        XMLNode::s_XMLNodeHeap.PutData(ptr, nullptr, 0);
    }
}

XMLNode::XMLNode(XMLNode* parent, const char* string) {
    this->Init(parent, string);
}

XMLNode* XMLNode::Create(XMLNode* parent, const char* name) {
    XMLNode* node = s_freeNodes;

    if (!node) {
        return new XMLNode(parent, name);
    }

    s_freeNodes = node->m_next;
    node->Init(parent, name);
    return node;
}

static void begin_element(void* userData, const char* name, const char** atts) {
    XMLTree* tree = static_cast<XMLTree*>(userData);
    XMLNode* node = XMLNode::Create(tree->m_current, name);
    XMLNode* parent = tree->m_current;

    if (parent) {
        XMLNode* child = parent->m_child;

        if (child) {
            while (child->m_next) {
                child = child->m_next;
            }

            child->m_next = node;
        } else {
            parent->m_child = node;
        }
    } else {
        tree->m_root = node;
    }

    tree->m_current = node;

    uint32_t count = 0;

    for (const char** att = atts; *att; att += 2) {
        count++;
    }

    node->m_attributes.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        node->m_attributes[i].m_name.Copy(atts[2 * i]);
        node->m_attributes[i].m_value.Copy(atts[2 * i + 1]);
    }
}

void XMLNode::SetAttribute(const char* name, const char* value) {
    uint32_t count = this->m_attributes.Count();

    for (uint32_t i = 0; i < count; i++) {
        if (!SStrCmpI(name, this->m_attributes[i].m_name.m_str, STORM_MAX_STR)) {
            this->m_attributes[i].m_value.Copy(value);
            return;
        }
    }

    this->m_attributes.SetCount(count + 1);
    this->m_attributes[count].m_name.Copy(name);
    this->m_attributes[count].m_value.Copy(value);
}

void XMLNode::RemoveAttribute(const char* name) {
    uint32_t count = this->m_attributes.Count();
    uint32_t kept = 0;

    for (uint32_t i = 0; i < count; i++) {
        if (!SStrCmpI(name, this->m_attributes[i].m_name.m_str, STORM_MAX_STR)) {
            continue;
        }

        if (kept != i) {
            this->m_attributes[kept].m_name.Copy(this->m_attributes[i].m_name);
            this->m_attributes[kept].m_value.Copy(this->m_attributes[i].m_value);
        }

        kept++;
    }

    this->m_attributes.SetCount(kept);
}

void XMLNode::SetBody(const char* text, uint32_t length) {
    char* body = nullptr;

    // The text may be a part of the body it replaces.
    if (length) {
        body = static_cast<char*>(SMemAlloc(length + 1, __FILE__, __LINE__, 0));
        memcpy(body, text, length);
        body[length] = '\0';
    }

    if (this->m_body) {
        SMemFree(this->m_body, __FILE__, __LINE__, 0);
    }

    this->m_body = body;
    this->m_bodyLen = length;
}

void XMLNode::Insert(XMLNode* parent, XMLNode* before) {
    XMLNode** link = &parent->m_child;

    while (*link && *link != before) {
        link = &(*link)->m_next;
    }

    this->m_parent = parent;
    this->m_next = *link;
    *link = this;
}

static XMLNode* CloneOne(const XMLNode* source, XMLNode* parent) {
    XMLNode* node = XMLNode::Create(nullptr, source->m_name.m_str);
    node->m_parent = parent;
    node->m_offset = source->m_offset;
    node->SetBody(source->m_body, source->m_bodyLen);

    uint32_t count = source->m_attributes.Count();
    node->m_attributes.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        node->m_attributes[i].m_name.Copy(source->m_attributes.m_data[i].m_name);
        node->m_attributes[i].m_value.Copy(source->m_attributes.m_data[i].m_value);
    }

    return node;
}

XMLNode* XMLNode::Clone() const {
    XMLNode* top = CloneOne(this, nullptr);
    const XMLNode* source = this;
    XMLNode* node = top;

    while (true) {
        if (source->m_child) {
            source = source->m_child;
            node->m_child = CloneOne(source, node);
            node = node->m_child;
            continue;
        }

        while (source != this && !source->m_next) {
            source = source->m_parent;
            node = node->m_parent;
        }

        if (source == this) {
            return top;
        }

        source = source->m_next;
        node->m_next = CloneOne(source, node->m_parent);
        node = node->m_next;
    }
}

void XMLNode::Recycle() {
    if (this->m_userData) {
        this->m_userData->Release();
        this->m_userData = nullptr;
    }

    if (this->m_next) {
        this->m_next->Recycle();
        this->m_next = nullptr;
    }

    if (this->m_child) {
        this->m_child->Recycle();
        this->m_child = nullptr;
    }

    if (this->m_body) {
        SMemFree(this->m_body, __FILE__, __LINE__, 0);
        this->m_body = nullptr;
    }

    this->m_attributes.Clear();
    this->m_next = s_freeNodes;
    s_freeNodes = this;
}

void XMLTree_Free(XMLTree* tree) {
    if (tree->m_root) {
        tree->m_root->Recycle();
    }

    SMemFree(tree, __FILE__, __LINE__, 0);
}

XMLTree* XMLTree_Load(const char* data, uint32_t size) {
    XMLTree* tree = static_cast<XMLTree*>(SMemAlloc(sizeof(XMLTree), __FILE__, __LINE__, SMEM_FLAG_ZEROMEMORY));

    if (s_parser) {
        XML_ParserReset(s_parser, nullptr);
    } else {
        s_parser = XML_ParserCreate(nullptr);
    }

    XML_SetElementHandler(s_parser, begin_element, end_element);
    XML_SetCharacterDataHandler(s_parser, handle_body);
    XML_SetUserData(s_parser, tree);

    if (XML_Parse(s_parser, data, size, 1)) {
        return tree;
    }

    XMLTree_Free(tree);

    return nullptr;
}

XMLNode* XMLTree_GetRoot(XMLTree* tree) {
    return tree->m_root;
}

XMLNodeData::~XMLNodeData() = default;

void XMLNodeData::Release() {
}
