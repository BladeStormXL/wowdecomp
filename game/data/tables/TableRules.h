#pragma once

#include <span>
#include "engine/formats/tables/Table.h"
#include "game/data/tables/LightRows.h"

/**
 * The rules by which a table takes the rows of its newer file, where "every id the table lacks" is not the whole of
 * it. They read rows and nothing else, so a check can apply them to files of its own.
 */
namespace TableRules {

/**
 * Light: a row of the newer file joins only on a map the 3.3.5 file has no light on. On the maps of the 3.3.5 file
 * its lights stay the lights: a sphere of another set of data in the middle of one of them would change it.
 */
inline Formats::TableRule<LightRow> Light() {
    Formats::TableRule<LightRow> rule;
    rule.accept = [](const LightRow& row, Formats::SourceKind kind, std::span<const LightRow> held, std::span<const Formats::SourceKind> kinds) {
        if (kind == Formats::SourceKind::Stock) {
            return true;
        }
        for (size_t i = 0; i < held.size(); ++i) {
            if (kinds[i] == Formats::SourceKind::Stock && held[i].map == row.map) {
                return false;
            }
        }
        return true;
    };
    return rule;
}

/**
 * The newer row wins an id both files have, and takes from the 3.3.5 row the members its file has no column for.
 */
template <class Row>
Formats::TableRule<Row> NewerWins() {
    Formats::TableRule<Row> rule;
    rule.modernWins = true;
    return rule;
}

} // namespace TableRules
