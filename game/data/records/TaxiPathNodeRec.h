#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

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

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TaxiPathNode.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TaxiPathNodeRec::m_ID),
            &TaxiPathNodeRec::m_PathID,
            &TaxiPathNodeRec::m_NodeIndex,
            &TaxiPathNodeRec::m_ContinentID,
            &TaxiPathNodeRec::m_loc,
            &TaxiPathNodeRec::m_flags,
            &TaxiPathNodeRec::m_delay,
            &TaxiPathNodeRec::m_arrivalEventID,
            &TaxiPathNodeRec::m_departureEventID);
    }
};
