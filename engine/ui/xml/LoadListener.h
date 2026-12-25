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
        BASE_LEVEL = 4,   // inside a level of a frame or a region: what every region reads of it is loaded, no more
    };

    /**
     * Set once and for good by who listens; called only while `g_elements` or `g_loads` is set, or for a number it
     * gave.
     */
    struct Elements {
        /** The number of an object, 0 when it can have none. */
        uint64_t (*number)(FrameScript_Object* object);
        /** False once the object of a number is destroyed. */
        bool (*alive)(uint64_t number);
        /** Tells a moment of the object of a number. False when the object is destroyed: nothing of it may be used. */
        bool (*tell)(Moment moment, uint64_t number, XMLNode* node, CStatus* status);
        /** The load that was counted for the object of a number is over. `jumped`: a script error went past it. */
        void (*ended)(uint64_t number, bool jumped);
    };

    extern bool g_elements;
    /** Set while somebody asks for the end of each load that begins while no other runs. */
    extern bool g_loads;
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

    /** What every region reads of a level is loaded into the object. False when the object was destroyed. */
    inline bool Base(FrameScript_Object* object, XMLNode* node, CStatus* status) {
        return !g_elements || g_calls.tell(BASE_LEVEL, g_calls.number(object), node, status);
    }

    /** Loads one level into an object that reads no more of it than every region does. False when it was destroyed. */
    template <class T>
    bool BaseLevel(T* object, XMLNode* node, CStatus* status) {
        if (!g_elements) {
            object->LoadXML(node, status);
            return true;
        }

        uint64_t number = g_calls.number(object);

        if (!g_calls.tell(BEFORE_LEVEL, number, node, status)) {
            return false;
        }

        object->LoadXML(node, status);
        return g_calls.tell(BASE_LEVEL, number, node, status) && g_calls.tell(AFTER_LEVEL, number, node, status);
    }

    /** The object is whole. False when it was destroyed. */
    inline bool Whole(FrameScript_Object* object, XMLNode* node, CStatus* status) {
        return !g_elements || g_calls.tell(OBJECT_WHOLE, g_calls.number(object), node, status);
    }

    /** Counts a load from here on, when none is counted. False when one is: this one runs inside it. */
    bool BeginLoad();
    /** The object of the load that is counted, once it is made. */
    void LoadOf(FrameScript_Object* object);
    /** The load that is counted is over, and is told so. */
    void EndLoad();

    /**
     * The load of an object, from before its first level to after its OnLoad. The one that begins while no other
     * runs is counted among what the client holds for the Lua, with the templates that are being loaded. So its end
     * is told once, whatever ends it: here, or where a script error that jumps over this function is caught, since
     * the protected call that catches it gives back all that was held after it was entered.
     */
    class Outermost {
        public:
        /** `wanted`: false for what loads nothing, such as an object a script makes without a template. */
        explicit Outermost(bool wanted) : m_counted(wanted && g_loads && BeginLoad()) {
        }

        explicit Outermost(FrameScript_Object* object) : Outermost(true) {
            this->Of(object);
        }

        Outermost(const Outermost&) = delete;
        Outermost& operator=(const Outermost&) = delete;

        void Of(FrameScript_Object* object) {
            if (this->m_counted) {
                LoadOf(object);
            }
        }

        ~Outermost() {
            if (this->m_counted) {
                EndLoad();
            }
        }

        private:
        bool m_counted;
    };
}
