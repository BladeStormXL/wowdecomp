#pragma once

#include <span>
#include "engine/formats/tables/Table.h"
#include "game/data/tables/LightRows.h"

/**
 * The rules by which the client puts a table together from its files. They read rows and nothing else, so a check can
 * apply them to files of its own.
 */
namespace TableRules {

/**
 * The rule of every table of the client: for an id both files have the row of the newer file wins, column by column.
 * A column the newer file has comes from it; one it lacks keeps the value of the row of the 3.3.5 file. A row only
 * one file has is the row of that file.
 */
template <class Row>
Formats::TableRule<Row> NewerWins() {
    Formats::TableRule<Row> rule;
    rule.modernWins = true;
    return rule;
}

/** Light: the rule of every table. A light of the newer file counts on every map, those the 3.3.5 file lights too. */
inline Formats::TableRule<LightRow> Light() {
    return NewerWins<LightRow>();
}

} // namespace TableRules
