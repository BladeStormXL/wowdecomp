#include "game/ui/input/KEYBINDING.h"
#include <cstring>

KEYBINDING::KEYBINDING() : flags(0) {
    memset(this->data, 0, sizeof(this->data));
}

KEYBINDING& KEYBINDING::operator=(const KEYBINDING& source) {
    this->flags = source.flags;

    for (int32_t i = 0; i < 4; i++) {
        this->data[i].m_index = source.data[i].m_index;
        this->data[i].m_command.Copy(source.data[i].m_command);
    }

    return *this;
}
