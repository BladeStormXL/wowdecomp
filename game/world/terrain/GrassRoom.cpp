#include "game/world/terrain/GrassRoom.h"

#include <algorithm>
#include <cstdint>

bool GrassRoom::IsHeld(uint32_t now) {
    this->m_isHeld = this->m_isHeld && static_cast<int32_t>(now - this->m_heldUntil) < 0;
    this->m_isViewHeld = this->m_isViewHeld && this->m_isHeld;
    return this->m_isHeld;
}

uint32_t GrassRoom::MostPlants(uint32_t inView) const {
    if (!this->m_limit) {
        return MOST_PLANTS;
    }

    // A large view leaves less than a quarter: half of what it leaves is for the others then.
    const uint32_t beside = inView < this->m_limit ? inView + (this->m_limit - inView) / 2 : inView;
    return std::min(std::max(this->m_limit / 4 * 3, beside), MOST_PLANTS);
}

void GrassRoom::RefusePlants(uint32_t now, uint32_t kept, bool isAnyGone) {
    // An empty card that refuses says nothing about how many it has room for.
    this->m_limit = kept ? kept : this->m_limit;

    this->Hold(now, this->m_arePlantsRefused && !isAnyGone);
    this->m_arePlantsRefused = true;
}

void GrassRoom::RefuseView(uint32_t now) {
    this->Hold(now, this->m_isViewRefused);
    this->m_isViewHeld = this->m_isViewRefused = true;
}

void GrassRoom::Shorten(uint32_t now) {
    if (this->m_isHeld && static_cast<int32_t>(this->m_heldUntil - now) > static_cast<int32_t>(SHORT_HOLD)) {
        this->m_heldUntil = now + SHORT_HOLD;
    }
}

void GrassRoom::Accept(uint32_t now, bool isWhole) {
    this->m_isViewRefused = false;

    if (isWhole) {
        this->Shorten(now);
        this->m_heldFor = 0;
        this->m_arePlantsRefused = false;
    }
}

void GrassRoom::Hold(uint32_t now, bool isLong) {
    if (isLong) {
        this->m_heldFor = std::clamp(this->m_heldFor * 2, FIRST_HOLD, LONGEST_HOLD);
    }

    this->m_heldUntil = now + (isLong ? this->m_heldFor : SHORT_HOLD);
    this->m_isHeld = true;
}
