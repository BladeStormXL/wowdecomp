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
 * Where the data has a newer file it is used: for an id both files have, the id finds the row of the newer file, as
 * that file has it. Nothing of the row of the 3.3.5 file is put into it; that row is kept apart, whole, for who needs
 * what only the 3.3.5 file says. A row only one file has is the row of that file.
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
