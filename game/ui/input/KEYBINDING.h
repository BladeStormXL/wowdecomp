#ifndef WOW_SOURCE_UI_KEYBINDING_H
#define WOW_SOURCE_UI_KEYBINDING_H

#include <cstddef>
#include <cstdint>
#include "engine/base/RCString.h"
#include "engine/storm/stpl.h"

class HASHKEY_STRI;
struct KEYBINDING;

struct KEYBINDINGDATA {
    int32_t m_index;
    RCString m_command;
};

struct KEYBINDING : public TSHashObject<KEYBINDING, HASHKEY_STRI> {
    // Reconstructed name.
    enum FLAGS : uint32_t {
        NONE = 0x0,
        // Bound from BINDING_SET_DEFAULT; SaveBindings skips it.
        DEFAULT = 0x1,
    };

    uint32_t flags; // FLAGS
    KEYBINDINGDATA data [4];

    KEYBINDING();
    KEYBINDING& operator=(const KEYBINDING& source);
};

#endif
