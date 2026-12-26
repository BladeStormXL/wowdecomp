#include <array>
#include <cstdint>
#include <vector>
#include "game/data/dbc/DBClient.h"

// For each class of item, its subclasses by their number.
static std::array<std::vector<const ItemSubClassRec*>, ITEM_CLASS::NUM_ITEM_CLASSES> s_itemSubClasses;

const ItemSubClassRec* SDBItemSubclassGetSubClassRec(ITEM_CLASS classID, uint32_t subClassID) {
    const uint32_t classIndex = static_cast<uint32_t>(classID);

    if (classIndex >= s_itemSubClasses.size() || subClassID >= s_itemSubClasses[classIndex].size()) {
        return nullptr;
    }

    return s_itemSubClasses[classIndex][subClassID];
}

void SDBItemSubclassInitialize() {
    s_itemSubClasses = {};

    for (const ItemSubClassRec& rec : g_itemSubClassDB.Rows()) {
        const uint32_t classIndex = static_cast<uint32_t>(rec.m_classID);

        if (classIndex >= s_itemSubClasses.size() || rec.m_subClassID < 0 || rec.m_subClassID == INT32_MAX) {
            continue;
        }

        std::vector<const ItemSubClassRec*>& subClasses = s_itemSubClasses[classIndex];

        if (subClasses.size() <= static_cast<size_t>(rec.m_subClassID)) {
            subClasses.resize(static_cast<size_t>(rec.m_subClassID) + 1);
        }

        subClasses[static_cast<size_t>(rec.m_subClassID)] = &rec;
    }
}
