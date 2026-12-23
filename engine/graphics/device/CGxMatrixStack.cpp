#include <cstdint>
#include "engine/graphics/device/CGxMatrixStack.h"

void CGxMatrixStack::Identity() {
    if (this->m_flags[this->m_level] & F_Identity) {
        return;
    }

    C44Matrix& m = this->m_mtx[this->m_level];
    m.Identity();

    this->m_dirty = 1;
    this->m_flags[this->m_level] = F_Identity;
}

CGxMatrixStack::CGxMatrixStack() {
    this->m_level = 0;
    this->m_dirty = 0;
    this->m_flags[0] = F_Identity;
    this->m_flags[1] = 0;
    this->m_flags[2] = 0;
    this->m_flags[3] = 0;
}
