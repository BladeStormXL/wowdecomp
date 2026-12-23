#ifndef WOW_SOURCE_OBJECT_GUILDSTATS_H
#define WOW_SOURCE_OBJECT_GUILDSTATS_H

#include <cstddef>
#include <cstdint>

class CDataStore;

// The ranks a guild can have: the size of the tables of ranks, and the count at which no rank is added.
constexpr uint32_t MAX_GUILD_RANKS = 10;

class GuildStats_C {
    public:
    static const uint32_t s_cacheVersion = 1;

    /* 0000 */ int32_t m_id;
    /* 0004 */ char m_name [96];
    /* 0064 */ char m_rankNames [MAX_GUILD_RANKS][64];
    /* 02E4 */ int32_t m_emblemStyle;
    /* 02E8 */ int32_t m_emblemColor;
    /* 02EC */ int32_t m_borderStyle;
    /* 02F0 */ int32_t m_borderColor;
    /* 02F4 */ int32_t m_background;
    /* 02F8 */ int32_t m_numRanks;

    void Pack(CDataStore* msg);
    void Unpack(CDataStore* msg);
};

// The name of a rank sent by the server; a rank the guild cannot have has an empty name.
inline const char* GuildRankName(const GuildStats_C* stats, uint32_t rank) {
    return rank < MAX_GUILD_RANKS ? stats->m_rankNames[rank] : "";
}

#endif
