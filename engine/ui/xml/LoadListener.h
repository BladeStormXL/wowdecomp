#pragma once

#include <cstddef>
#include <cstdint>

class CStatus;
class FrameScript_Object;
class XMLNode;

/**
 * The places of the load of the interface files where another part of the client may listen or have its say. As long as
 * nobody asked, each is one test of a global that stays zero.
 */
namespace LoadListener {
    enum Moment : uint32_t {
        BEFORE_LEVEL = 1, // the element, or a template it inherits, is about to be loaded into the object
        AFTER_LEVEL = 2,  // it is loaded, the part of the class of the object included
        OBJECT_WHOLE = 3, // every level is loaded; its OnLoad has not run
    };

    /** Set once and for good by who listens; called only while `g_elements` is set, or for a number it gave. */
    struct Elements {
        /** The number of an object, 0 when it can have none. */
        uint64_t (*number)(FrameScript_Object* object);
        /** False once the object of a number is destroyed. */
        bool (*alive)(uint64_t number);
        /** Tells a moment of the object of a number. False when the object is destroyed: nothing of it may be used. */
        bool (*tell)(Moment moment, uint64_t number, XMLNode* node, CStatus* status);
    };

    extern bool g_elements;
    extern Elements g_calls;
    /** A file is parsed and nothing of it is loaded: its tree may be changed. */
    extern void (*g_parsed)(const char* file, XMLNode* root);
    /** A script file is read and not compiled: another source, in a block of SMemAlloc the caller frees, or null. */
    extern char* (*g_source)(const char* file, const char* text, size_t size, size_t* otherSize);

    /** An object while it is loaded: what runs at a moment may destroy it, and a method then has to leave. */
    class Life {
        public:
        explicit Life(FrameScript_Object* object) : m_number(g_elements ? g_calls.number(object) : 0) {
        }

        bool Gone() const {
            return this->m_number && !g_calls.alive(this->m_number);
        }

        private:
        uint64_t m_number;
    };

    /** Loads one level into the object: its element, or a template. False when the object was destroyed meanwhile. */
    template <class T>
    bool Level(T* object, XMLNode* node, CStatus* status) {
        if (!g_elements) {
            object->LoadXML(node, status);
            return true;
        }

        uint64_t number = g_calls.number(object);

        if (!g_calls.tell(BEFORE_LEVEL, number, node, status)) {
            return false;
        }

        object->LoadXML(node, status);
        return g_calls.tell(AFTER_LEVEL, number, node, status);
    }

    /** The object is whole. False when it was destroyed. */
    inline bool Whole(FrameScript_Object* object, XMLNode* node, CStatus* status) {
        return !g_elements || g_calls.tell(OBJECT_WHOLE, g_calls.number(object), node, status);
    }
}
