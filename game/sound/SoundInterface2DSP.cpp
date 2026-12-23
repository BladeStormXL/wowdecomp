#include <cstddef>
#include <cstdint>
#include <new>
#include "game/sound/SoundInterface2DSP.h"
#include "engine/console/ConsoleVar.h"
#include "engine/sound/SoundEngine.h"
#include "engine/storm/storm.h"
#include "game/data/db/DBClient.h"
#include "game/sound/SoundInterface2.h"
#include "game/app/Client.h"
#include "game/data/Types.h"
#include "game/world/map/MapDefs.h"
#include <cstdio>
#include <cstring>
#include "engine/base/CmdLine.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/event/Event.h"
#include "engine/ui/widgets/CSimpleMovieFrame.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/platform/TimeManager.h"
#include "engine/math/cmath.h"
#include "engine/math/crandom.h"
#include "engine/math/CRange.h"
#include "game/data/records/ResistancesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/sound/voice/ComSatClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/SoundInterface2AdvancedKitProperties.h"
#include "game/sound/SoundInterface2Internal.h"
#include "game/sound/SoundInterface2ZoneSounds.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/world/AreaList.h"
#include "game/world/map/CMap.h"
#include "game/world/World.h"

// STATIC: 0x00B4ADB4
static TSHashTable<DSP_CHAIN_HEAD_LOOKUP, HASHKEY_STRI> s_dspChains;

// STATIC: 0x00B24180
static const char* s_raceFileNames[NUM_PLAYABLE_RACES] = {
    nullptr,
    "Human",    // RACE_HUMAN
    "Orc",      // RACE_ORC
    "Dwarf",    // RACE_DWARF
    "NightElf", // RACE_NIGHT_ELF
    "Scourge",  // RACE_UNDEAD
    "Tauren",   // RACE_TAUREN
    "Gnome",    // RACE_GNOME
    "Troll",    // RACE_TROLL
    "Goblin",   // RACE_GOBLIN
    "BloodElf", // RACE_BLOOD_ELF
    "Draenei",  // RACE_DRAENEI
};


// VERIFY: 4b244940 auto
// OFFSET: 0x004CD9D0
static bool TranslateDspType(SI2_DSP_TYPE type, audio::EffectKind& kind) {
    switch (type) {
        case SI2_DSP_TYPE_PITCHSHIFT:
            kind = audio::EffectKind::PitchShift;
            return true;

        case SI2_DSP_TYPE_HIGHPASS:
            kind = audio::EffectKind::HighPass;
            return true;

        case SI2_DSP_TYPE_LOWPASS:
            kind = audio::EffectKind::LowPass;
            return true;

        case SI2_DSP_TYPE_CHORUS:
            kind = audio::EffectKind::Chorus;
            return true;

        case SI2_DSP_TYPE_ECHO:
            kind = audio::EffectKind::Echo;
            return true;

        default:
            return false;
    }
}

// INLINED
SI2DspNode::SI2DspNode() {
    this->m_dsp = 0;
    this->m_type = SI2_DSP_TYPE_UNINITIALIZED;
}

// INLINED
SI2DspChainHead::SI2DspChainHead() {
    this->m_channelGroup = 0;
    this->m_expireTime = 0.1f;
}

// VERIFY: a83589e1 manual
// OFFSET: 0x004CDA20
void SI2::DK_GetPlayerFilterName(const CGUnit_C* pUnit, char* pszFilterName, uint32_t size) {
    STORM_ASSERT(pUnit);
    STORM_ASSERT(pszFilterName);

    uint8_t race = pUnit->m_unit->raceID;
    SStrPrintf(pszFilterName, size, "Death Knight %s %s", s_raceFileNames[race], pUnit->m_unit->sex ? "Female" : "Male");
}

// VERIFY: 3a7e7c8c manual
// OFFSET: 0x004CDC80
void SI2::DSP_MakeDSPsExpire(float elapsed) {
    for (DSP_CHAIN_HEAD_LOOKUP* head = s_dspChains.m_fulllist.Head(); head; head = s_dspChains.m_fulllist.Next(head)) {
        if (SE2::GetChannelGroupNumChannels(head->m_chain.m_channelGroup)) {
            continue;
        }

        if (head->m_chain.m_expireTime > 0.0f && head->m_chain.m_expireTime - elapsed <= 0.0f) {
            for (SI2DspNode* node = head->m_chain.m_nodes.Head(); node; node = head->m_chain.m_nodes.Next(node)) {
                SE2::EnableDSP(node->m_dsp, false);
            }
        }

        head->m_chain.m_expireTime -= elapsed;

        if (head->m_chain.m_expireTime < 0.0f) {
            head->m_chain.m_expireTime = 0.0f;
        }
    }
}

// VERIFY: 427289d5 manual
// OFFSET: 0x004CDD40
void SI2::DSP_ShutDown() {
    for (DSP_CHAIN_HEAD_LOOKUP* head = s_dspChains.m_fulllist.Head(); head; head = s_dspChains.m_fulllist.Next(head)) {
        for (SI2DspNode* node = head->m_chain.m_nodes.Head(); node; node = head->m_chain.m_nodes.Next(node)) {
            SE2::DspDestroy(node->m_dsp);
            node->m_dsp = 0;
        }

        head->m_chain.m_nodes.Clear();

        if (head->m_chain.m_channelGroup) {
            SE2::DestroyChannelGroup(head->m_chain.m_channelGroup);
            head->m_chain.m_channelGroup = 0;
        }
    }

    s_dspChains.Clear();
}

// VERIFY: 015e69f4 manual
// OFFSET: 0x004CDF70
void SI2::DSP_CreateDsp(const char* pszDspChainName, SI2_DSP_TYPE type, const float* afParams) {
    STORM_ASSERT(pszDspChainName);
    STORM_ASSERT(afParams);

    static const CVar* const s_enableDSPEffects = CVar::Lookup("Sound_EnableDSPEffects");

    if (!s_enableDSPEffects->m_intValue) {
        return;
    }

    DSP_CHAIN_HEAD_LOOKUP* pDSPChainHeadLookup = s_dspChains.Ptr(pszDspChainName);
    STORM_ASSERT(pDSPChainHeadLookup);

    SEEffect dsp = 0;

    if (type != SI2_DSP_TYPE_VOLUME) {
        audio::EffectKind kind;

        if (!TranslateDspType(type, kind)) {
            return;
        }

        // The effect joins its chain as it is made; the one made last is the first a sound goes through.
        dsp = SE2::CreateEffect(pDSPChainHeadLookup->m_chain.m_channelGroup, kind);

        if (!dsp) {
            return;
        }
    }

    SI2DspNode* node = new (SMemAlloc(sizeof(SI2DspNode), __FILE__, __LINE__, 0)) SI2DspNode();
    node->m_dsp = dsp;
    pDSPChainHeadLookup->m_chain.m_nodes.LinkToTail(node);
    node->m_type = type;

    switch (type) {
        case SI2_DSP_TYPE_PITCHSHIFT:
            SE2::SetDspParam(node->m_dsp, 0, afParams[1]);
            SE2::SetDspParam(node->m_dsp, 1, 512.0f);
            break;

        case SI2_DSP_TYPE_HIGHPASS:
        case SI2_DSP_TYPE_LOWPASS:
            SE2::SetDspParam(node->m_dsp, 0, afParams[1]);
            SE2::SetDspParam(node->m_dsp, 1, afParams[2]);
            break;

        case SI2_DSP_TYPE_CHORUS:
            SE2::SetDspParam(node->m_dsp, 0, afParams[1]);
            SE2::SetDspParam(node->m_dsp, 1, afParams[2]);
            SE2::SetDspParam(node->m_dsp, 2, afParams[3]);
            SE2::SetDspParam(node->m_dsp, 3, afParams[4]);
            SE2::SetDspParam(node->m_dsp, 4, afParams[5]);
            SE2::SetDspParam(node->m_dsp, 5, afParams[6]);
            SE2::SetDspParam(node->m_dsp, 6, afParams[7]);
            SE2::SetDspParam(node->m_dsp, 7, afParams[8]);
            break;

        case SI2_DSP_TYPE_ECHO:
            SE2::SetDspParam(node->m_dsp, 0, afParams[1]);
            SE2::SetDspParam(node->m_dsp, 1, afParams[2]);
            SE2::SetDspParam(node->m_dsp, 3, afParams[3]);
            SE2::SetDspParam(node->m_dsp, 4, afParams[4]);
            break;

        case SI2_DSP_TYPE_VOLUME:
            if (afParams[0] > 0.0f) {
                SE2::SetEffectChainVolume(pDSPChainHeadLookup->m_chain.m_channelGroup, afParams[1]);
            }

            break;

        default:
            break;
    }

    if (type != SI2_DSP_TYPE_VOLUME) {
        SE2::BypassDsp(node->m_dsp, 0.0f == afParams[0]);
    }
}

// VERIFY: e4c6f172 manual
// OFFSET: 0x004CE250
void SI2::DSP_AttachCustomDspChain(SESound* pSound, const char* name) {
    STORM_ASSERT(pSound);

    DSP_CHAIN_HEAD_LOOKUP* head = s_dspChains.Ptr(name);

    if (!head) {
        return;
    }

    for (SI2DspNode* node = head->m_chain.m_nodes.Head(); node; node = head->m_chain.m_nodes.Next(node)) {
        SE2::EnableDSP(node->m_dsp, true);
    }

    head->m_chain.m_expireTime = 3.0f;
    SE2::AddSoundToEffectChain(pSound, head->m_chain.m_channelGroup);
}

// VERIFY: 1f3d2404 manual
// OFFSET: 0x004CE7C0
void SI2::DSP_Init() {
    for (int32_t i = 0; i < g_soundFilterDB.GetNumRecords(); i++) {
        SoundFilterRec* pRec = g_soundFilterDB.GetRecordByIndex(i);
        STORM_ASSERT(pRec);

        DSP_CHAIN_HEAD_LOOKUP* pDSPChainHeadLookup = s_dspChains.Ptr(pRec->m_name);

        if (pDSPChainHeadLookup) {
            STORM_ASSERT(pDSPChainHeadLookup == nullptr);
            continue;
        }

        const char* sChannelGroupName = pRec->m_name;
        DSP_CHAIN_HEAD_LOOKUP* head = s_dspChains.New(sChannelGroupName, 0, 0);

        for (SI2DspNode* node = head->m_chain.m_nodes.Head(); node; node = head->m_chain.m_nodes.Next(node)) {
            SE2::DspDestroy(node->m_dsp);
            node->m_dsp = 0;
        }

        head->m_chain.m_nodes.Clear();

        if (!head->m_chain.m_channelGroup) {
            STORM_ASSERT(sChannelGroupName);
            STORM_ASSERT(sChannelGroupName[0]);
            head->m_chain.m_channelGroup = SE2::CreateChannelGroup(sChannelGroupName);
        }
    }

    for (int32_t i = 0; i < g_soundFilterElemDB.GetNumRecords(); i++) {
        SoundFilterElemRec* pFilterElemRec = g_soundFilterElemDB.GetRecordByIndex(i);
        STORM_ASSERT(pFilterElemRec);
        SoundFilterRec* pFilterRec = g_soundFilterDB.GetRecord(pFilterElemRec->m_soundFilterID);
        STORM_ASSERT(pFilterRec);

        SI2::DSP_CreateDsp(pFilterRec->m_name, pFilterElemRec->m_filterType, pFilterElemRec->m_params);
    }

    for (DSP_CHAIN_HEAD_LOOKUP* head = s_dspChains.m_fulllist.Head(); head; head = s_dspChains.m_fulllist.Next(head)) {
        for (SI2DspNode* node = head->m_chain.m_nodes.Head(); node; node = head->m_chain.m_nodes.Next(node)) {
            SE2::EnableDSP(node->m_dsp, false);
        }
    }
}
