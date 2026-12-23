#ifndef ENGINE_SOURCE_BASE_CDATARECYCLER_H
#define ENGINE_SOURCE_BASE_CDATARECYCLER_H

#include <cstdint>

class CDataRecycler {
    public:
    enum : uint32_t {
        eDefaultNodesPerBlock = 16,
    };

    enum : int32_t {
        eDefaultMaxNodes = 0x7FFFFFFF,
    };

    struct Node {
        Node* m_next;
        void* m_data;
        uint32_t m_bytes;
    };

    struct NodeBlock {
        NodeBlock* m_next;
        Node m_nodes[1];
    };

    int32_t m_nodesRecyclable;
    uint32_t m_nodesPerBlock;
    NodeBlock* m_nodeBlockList;
    Node* m_nodeFullList;
    Node* m_nodeEmptyList;

    CDataRecycler(uint32_t nodesPerBlock, int32_t maxNodes);
    virtual ~CDataRecycler();
    virtual void Clear();
    virtual void* AllocData(uint32_t allocBytes, uint32_t* bytes, const char* fileName, int32_t lineNumber);
    virtual void* ReallocData(void* data, uint32_t allocBytes, uint32_t* bytes, const char* fileName, int32_t lineNumber);
    virtual void FreeData(void* data, const char* fileName, int32_t lineNumber);
    void GetData(void*& data, uint32_t& bytes, const char* fileName, int32_t lineNumber);
    void PutData(void* data, uint32_t bytes, const char* fileName, int32_t lineNumber);

    private:
    void Link(void** list, void* item);
    void Link(Node** list, NodeBlock* nodeBlock);
    void* Unlink(void** list);
};

#endif
