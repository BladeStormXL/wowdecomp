#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/entities/objects/Object_C.h"
#include "engine/math/CImVector.h"
#include "engine/services/Types.h"

class CGPartyPetState;
class CGUnit_C;
class CSimpleTexture;

struct PORTRAITCACHE {
    uint8_t m_dirty;
    uint8_t m_pad[3];
    /// CM2Model::LackedLevels of the unit when it was drawn, and TextureLevelsReturns then.
    uint32_t m_lacked;
    uint32_t m_returns;
    HTEXTURE m_texture;
    TSGrowableArray<CImVector> m_texels;
    PORTRAITCACHE* m_prev;
    PORTRAITCACHE* m_next;

    PORTRAITCACHE();
    ~PORTRAITCACHE();
};

struct PLAYERPORTRAIT : public TSHashObject<PLAYERPORTRAIT, CHashKeyGUID> {
    PORTRAITCACHE cache;
};

struct ITEMPORTRAIT : public TSHashObject<ITEMPORTRAIT, HASHKEY_STR> {
    HTEXTURE texture;
    TSGrowableArray<CImVector> texels;

    ~ITEMPORTRAIT();
};

struct DIRTYFACE : public TSLinkedNode<DIRTYFACE> {
    WOWGUID m_guid;
    uint32_t m_flags;
};

struct UNITPORTRAIT : public TSHashObject<UNITPORTRAIT, HASHKEY_NONE> {
    PORTRAITCACHE cache;
};

int32_t RTAlphaSupported();
void __fastcall UpdateAllPortraits();

void PortraitInitialize();
void PortraitShutdown();
void UpdatePendingPortraits();
void SetPortraitTexture(CSimpleTexture* texture, const char* fileName);
void SetPortraitTexture(CSimpleTexture* texture, uint32_t race, uint32_t sex, WOWGUID guid);
void SetPortraitTexture(CSimpleTexture* texture, uint32_t displayId, CGPartyPetState* petState);
void RenderPortraitTexture(CSimpleTexture* texture, CGUnit_C* unit);

int32_t ReadyModelForUI(CGUnit_C* unit, uint32_t flags);

extern const char* s_sexNames[3];
