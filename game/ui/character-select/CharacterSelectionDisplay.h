#ifndef WOW_SOURCE_GLUE_CHARACTERSELECTIONDISPLAY_H
#define WOW_SOURCE_GLUE_CHARACTERSELECTIONDISPLAY_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/network/connection/RealmConnection.h"

class CCharacterComponent;
class CM2Model;

struct CharacterSelectionDisplay {
    public:
    CHARACTER_INFO m_characterInfo;
    CCharacterComponent* m_component;
    CM2Model* m_petModel;
    float m_petAlpha;
    uint32_t unused_0194;

    static void SetCharacterFacing(float rotation);
    static int32_t SetSelectedCharacterInfo(CHARACTER_INFO* info);

    CharacterSelectionDisplay();
    ~CharacterSelectionDisplay();
};

#endif
