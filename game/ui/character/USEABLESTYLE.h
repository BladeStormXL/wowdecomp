#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

class BarberShopStyleRec;

struct STYLEREC : public TSLinkedNode<STYLEREC> {
    const BarberShopStyleRec* m_rec;
};

struct USEABLESTYLE : public TSHashObject<USEABLESTYLE, HASHKEY_NONE> {
    public:
    TSList<STYLEREC, TSGetLink<STYLEREC>> m_styles;
    uint32_t unused_0024[3];

    ~USEABLESTYLE();
};
