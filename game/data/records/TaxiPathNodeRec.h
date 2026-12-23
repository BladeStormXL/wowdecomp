#ifndef WOW_SOURCE_DB_REC_TAXIPATHNODEREC_H
#define WOW_SOURCE_DB_REC_TAXIPATHNODEREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// TaxiPathNode.dbc flags tested by the client.
enum TAXI_PATH_NODE_FLAGS : int32_t {
    TAXI_PATH_NODE_FLAG_NONE     = 0x00000000,
    // The path continues on another map from this node.
    TAXI_PATH_NODE_FLAG_TELEPORT = 0x00000001,
    // The transport waits m_delay seconds at this node.
    TAXI_PATH_NODE_FLAG_STOP     = 0x00000002,
};

class TaxiPathNodeRec {
    public:
    int32_t m_ID;
    int32_t m_PathID;
    int32_t m_NodeIndex;
    int32_t m_ContinentID;
    float m_loc [3];
    int32_t m_flags; // TAXI_PATH_NODE_FLAGS
    int32_t m_delay;
    int32_t m_arrivalEventID;
    int32_t m_departureEventID;

    TaxiPathNodeRec();
    ~TaxiPathNodeRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 11;
    }

    static int32_t GetRowSize() {
        return 44;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
