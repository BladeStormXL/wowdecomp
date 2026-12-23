#pragma once

#include <cstddef>
#include <cstdint>

class XMLNode;

class CKBIterator {
    public:
    XMLNode* m_node;
    int32_t m_index;

    void GoToFirst();
    void GoToNext();
    void GoTo(int32_t index);
    void GoToFirstChild();
    void GoToChild(const char* name);
};
