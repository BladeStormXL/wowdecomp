#ifndef WOW_SOURCE_GAME_DECLINEDWORDS_H
#define WOW_SOURCE_GAME_DECLINEDWORDS_H

#include <cstdint>
#include "engine/storm/stpl.h"

struct DECLINEDWORD : public TSHashObject<DECLINEDWORD, HASHKEY_CONSTSTR> {
    int32_t m_wordId;
    int32_t m_caseIndex;
};

void DeclinedWordsDestroy();
void DeclinedWordsInitialize();

#endif
