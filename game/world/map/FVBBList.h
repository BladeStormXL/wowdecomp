#ifndef WOW_SOURCE_WORLDCLIENT_FVBBLIST_H
#define WOW_SOURCE_WORLDCLIENT_FVBBLIST_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"

struct CGxBuf;
struct CGxPool;

class FVBBList {
    public:
    struct Block {
        TSLink<Block> m_link;
        uint32_t m_lastUsedFrame;
        CGxBuf* m_buf;
        Block** m_owner;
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

#endif
