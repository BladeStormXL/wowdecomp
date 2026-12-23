#ifndef WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2DSP_H
#define WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2DSP_H

#include <cstddef>
#include <cstdint>
#include "engine/sound/SoundEngine.h"
#include "engine/storm/stpl.h"
#include "game/sound/Types.h"

class SI2DspNode : public TSLinkedNode<SI2DspNode> {
    public:
    /* 0008 */ SEEffect m_dsp;
    /* 000C */ SI2_DSP_TYPE m_type;

    SI2DspNode();
};

class SI2DspChainHead {
    public:
    /* 0000 */ TSList<SI2DspNode, TSGetLink<SI2DspNode> > m_nodes;
    /* 000C */ SEEffectChain m_channelGroup;
    /* 0010 */ float m_expireTime;

    SI2DspChainHead();
};

struct DSP_CHAIN_HEAD_LOOKUP : public TSHashObject<DSP_CHAIN_HEAD_LOOKUP, HASHKEY_STRI> {
    /* 0018 */ SI2DspChainHead m_chain;
};

#endif
