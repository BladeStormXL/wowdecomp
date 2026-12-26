#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/world/terrain/FogHeights.h"

struct CGxBuf;
struct CGxPool;

class FVBBList {
    public:
    struct Block {
        TSLink<Block> m_link;
        uint32_t m_lastUsedFrame;
        CGxBuf* m_buf;
        Block** m_owner;
        /// What FarGround made of it: whether its colours are those of the fogs, those of a few of its places, and the lowest and the highest
        /// of its vertices, whose colours come last; and the heights at which these fogs change.
        bool m_isFogged;
        std::array<C3Vector, 11> m_looks;
        uint32_t m_lowest;
        uint32_t m_highest;
        FogHeights m_heights;
    };

    CGxPool* m_pool;
    uint32_t m_blockSize;
    TSExplicitList<Block, offsetof(Block, m_link)> m_blocks;
    TSExplicitList<Block, offsetof(Block, m_link)> m_usedBlocks;

    void Destroy();
    void Initialize(EGxPoolTarget target, EGxPoolUsage usage, uint32_t itemSize, uint32_t itemCount, uint32_t blockCount);
    void Release(Block* block);
    void AcquireBlock(Block** owner);
    Block* AllocBlock(Block** owner);
};
