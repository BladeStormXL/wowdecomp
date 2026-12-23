#ifndef WOW_SOURCE_GAME_GAMECLIENT_WORLDTEXT_H
#define WOW_SOURCE_GAME_GAMECLIENT_WORLDTEXT_H

#include <cstddef>
#include <cstdint>
#include "engine/base/Handle.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/services/Types.h"

struct CGxString;

enum WORLDTEXT_STYLE : uint32_t {
    WT_DAMAGE = 0,
    WT_ABSORB = 1,
    WT_CRIT = 2,
    WT_MISS = 3,
    WT_XPGAIN = 4,
    WT_HONORGAIN = 5,
    WT_HEAL = 6,
    WT_CRIT_HEAL = 7,
    WT_BUILDING_DAMAGE = 8,
    WT_BUILDING_HEAL = 9,
    WT_THREAT = 10,
    NUM_WORLDTEXTTYPES = 11,
    WT_ALL = 11, // Deletion selector; not an index into the style table.
};

struct WORLDTEXTTYPE {
    float m_ascendDistance;
    uint32_t m_fadeInTime;
    uint32_t m_fadeOutStart;
    uint32_t m_duration;
    float m_startHeight;
    float m_endHeight;
    CImVector m_color;
};

struct SWorldTextIcon {
    C3Vector m_position;
    float m_size;
    CImVector m_color;
    HTEXTURE m_texture;
};

struct WORLDTEXTSTRING : public CHandleObject {
    WORLDTEXT_STYLE m_type; // NUM_WORLDTEXTTYPES is the initial unset marker; live styles index the table.
    float halfWidth;
    float halfHeight;
    C3Vector position;
    CImVector color;
    uint32_t startTime;
    CGxString* m_string;
    float fontHeight;
    C3Vector screenPosition;
    char text[64];
    int32_t pvpRank;

    ~WORLDTEXTSTRING() override;

    WORLDTEXTSTRING();
    void AddIcon();
    float CalculateAscendOffset(uint32_t elapsed);
    void CalculateNewColor(uint32_t elapsed);
    void CalculateTextHeight(uint32_t elapsed);
    void RecreateString();
    bool Update(uint32_t time);
};

void WorldTextAddIcon(WORLDTEXTSTRING* text);
WORLDTEXTSTRING* WorldTextCreate(uint32_t type, const C3Vector& position, const char* text, const CImVector* color, const int32_t* pvpRank);
void WorldTextDelete(WORLDTEXTSTRING* text);
float WorldTextGetAscendDistance(uint32_t type);
uint32_t WorldTextGetType(WORLDTEXTSTRING* text);
void WorldTextRenderBatch();
bool WorldTextUpdate(WORLDTEXTSTRING* text, uint32_t time);

#endif
