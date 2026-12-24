#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ModernPrograms {

/**
 * How a translated program finds its record among those of a pass.
 */
enum class RecordForm : uint8_t {
    /// One record, bound as a uniform block: the program as the translator gives it. For a pass with one draw.
    Single,
    /// An array of records in a storage buffer; the number of the record is a push constant. For any stage.
    Numbered,
    /// The same array; the number is the push constant plus the index of the draw in an indirect call, so that one call
    /// draws with many records. The vertex stage computes it and hands it to the pixel stage. For these two stages.
    NumberedByDraw,
};

struct RecordsPlace {
    uint32_t set = 0;
    uint32_t binding = 0;
    /// The byte of the record number in the push constants.
    uint32_t pushOffset = 0;
    /// The vertex output and the pixel input that carry the record number, for NumberedByDraw.
    uint32_t location = 0;
};

struct RecordsResult {
    /// False when the program reads no record and has none to hand on: it is left as it is.
    bool changed = false;
    /// The bytes from a record to the next; 0 for a program that reads none.
    uint32_t recordBytes = 0;
};

/**
 * Turns the uniform block at a place into an array of such blocks in a storage buffer, and every read of the block
 * into a read of one record of the array.
 *
 * With NumberedByDraw, what is reached through an array of images or of samplers is marked as not uniform, since two
 * draws of one call may read different slots; what the module marks itself is not marked again. A vertex program
 * hands the number on even when it reads no record.
 *
 * @param module  a module with one entry point, as the translator writes them
 * @return false with the reason in @p reason; the module is then as it was
 */
bool NumberRecords(std::vector<uint32_t>& module, RecordForm form, const RecordsPlace& place, RecordsResult& result, std::string* reason);

/**
 * Whether a module reads the block or the array of records at a place, in any of the forms. A program that reads
 * none may still declare it.
 */
bool ReadsRecords(std::span<const uint32_t> module, const RecordsPlace& place);

} // namespace ModernPrograms
