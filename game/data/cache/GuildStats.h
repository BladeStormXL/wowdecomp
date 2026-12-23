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

    int32_t m_id;
    char m_name [96];
    char m_rankNames [MAX_GUILD_RANKS][64];
    int32_t m_emblemStyle;
    int32_t m_emblemColor;
    int32_t m_borderStyle;
    int32_t m_borderColor;
    int32_t m_background;
    int32_t m_numRanks;

    void Pack(CDataStore* msg);
    void Unpack(CDataStore* msg);
};

// The name of a rank sent by the server; a rank the guild cannot have has an empty name.
inline const char* GuildRankName(const GuildStats_C* stats, uint32_t rank) {
    return rank < MAX_GUILD_RANKS ? stats->m_rankNames[rank] : "";
}

#endif
