#ifndef WOW_SOURCE_OBJECT_GAMEOBJECTSTATS_H
#define WOW_SOURCE_OBJECT_GAMEOBJECTSTATS_H

#include <cstddef>
#include <cstdint>

class CDataStore;

class GameObjectStats {
    public:
    static const int32_t NUM_PROP_VALUES = 24;
    // Inferred names: array lengths of the game object cache record.
    static const int32_t NUM_QUEST_ITEMS = 6;
    static const int32_t NUM_NAMES = 4;

    uint32_t m_typeID;
    uint32_t m_displayID;
    char* m_iconName;
    char* m_castBarCaption;
    char* m_closeText;
    uint32_t m_propValue[NUM_PROP_VALUES];
    float m_scale;
    uint32_t m_questItems[NUM_QUEST_ITEMS];
    char* m_name[NUM_NAMES];

    ~GameObjectStats();
    const char* GetName(int32_t index);
    void Pack(CDataStore* msg);
};

#endif
