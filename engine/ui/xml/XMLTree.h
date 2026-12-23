#ifndef ENGINE_SOURCE_FRAMEXML_XMLTREE_H
#define ENGINE_SOURCE_FRAMEXML_XMLTREE_H

#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/base/RCString.h"
#include "engine/storm/stpl.h"

class CXMLAttribute;
class XMLNode;
class XMLNodeData;
struct XMLTree;

struct POSITION {
    uint32_t m_lineNumber;
    uint32_t m_columnNumber;
};

class CXMLAttribute {
    public:
    RCString m_name;
    RCString m_value;
};

class XMLNodeData {
    public:
    virtual ~XMLNodeData();
    virtual void Release();
};

class XMLNode {
    public:
    XMLNodeData* m_userData;
    XMLNode* m_parent;
    XMLNode* m_child;
    RCString m_name;
    char* m_body;
    uint32_t m_bodyLen;
    TSGrowableArray<CXMLAttribute> m_attributes;
    uint32_t m_offset;
    XMLNode* m_next;

    static CDataAllocator s_XMLNodeHeap;

    static void* operator new(size_t bytes) noexcept;
    static void operator delete(void* ptr);

    XMLNode(XMLNode* parent, const char* string);
    ~XMLNode();
    void Detach();
    const char* GetAttributeByName(const char* name);
    XMLNode* GetChildByName(const char* name);
    void Init(XMLNode* parent, const char* name);
    void Recycle();
    void SetAttribute(const char* name, const char* value);
};

struct XMLTree {
    XMLNode* m_root;
    XMLNode* m_current;
};

void XMLTree_Cleanup();
void XMLTree_Free(XMLTree* tree);
XMLNode* XMLTree_GetRoot(XMLTree* tree);
XMLTree* XMLTree_Load(const char* data, uint32_t size);

#endif
