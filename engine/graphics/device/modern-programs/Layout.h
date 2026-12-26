#pragma once

// Where a translated program looks for what it reads. Every program is translated against this one layout, so a draw
// binds the same things whatever its programs are.

#include <cstdint>

namespace ModernPrograms {

/// Set 0, shared by all programs: every image at one binding, every sampler at the other, both arrays without a size.
constexpr uint32_t SHARED_SET = 0;
constexpr uint32_t IMAGES_BINDING = 0;
constexpr uint32_t SAMPLERS_BINDING = 1;

/// Set 1: the records of a stage, and after RECORDS_BINDING + 1 the buffers a program reads, one binding a register.
constexpr uint32_t RECORDS_SET = 1;
constexpr uint32_t RECORDS_BINDING = 0;
/// The vertex stage has its own records, so that both stages of a draw bind theirs in the same set.
constexpr uint32_t VERTEX_RECORDS_BINDING = 200;
/// Where the buffers start, for a program that is not told otherwise (TranslateOptions::buffersFirstBinding). They end before
/// the records of the vertex stage: registers t0 to t198 from here.
constexpr uint32_t BUFFERS_FIRST_BINDING = 1;

/// Set 3: what a program writes, one binding a register of space 0; the counter of a buffer that has one is this much further.
constexpr uint32_t WRITTEN_SET = 3;
constexpr uint32_t COUNTERS_FIRST_BINDING = 64;
/// The registers a program may write: u0 to u63, so that no counter lands on the binding of a register.
constexpr uint32_t WRITTEN_REGISTERS = COUNTERS_FIRST_BINDING;

/**
 * A record: what one draw gives a stage. 576 bytes, the same under every layout rule.
 *
 *     byte   0  the address of the constant block of register b0 to b15, 8 bytes each
 *     byte 128  unused, but by the vertex programs translated with the bones apart: four addresses, 8 bytes each (below)
 *     byte 160  unused
 *     byte 256  the slot in the image array of register t0 to t63, 4 bytes each
 *     byte 512  the slot in the sampler array of register s0 to s15, 4 bytes each
 *
 * A program that reads several images from one register reads them from consecutive slots, the first being the
 * record's.
 *
 * Registers of another space than 0, or past those named here, have no place: a program that names one is refused.
 */
constexpr uint32_t RECORD_BYTES = 576;
constexpr uint32_t RECORD_BLOCK_ADDRESSES = 16;
constexpr uint32_t RECORD_WORDS = 112;
constexpr uint32_t RECORD_FIRST_IMAGE_WORD = 32;
constexpr uint32_t RECORD_FIRST_SAMPLER_WORD = 96;
constexpr uint32_t RECORD_IMAGES = 64;
constexpr uint32_t RECORD_SAMPLERS = 16;

/// What a vertex program of a model translated with TranslateOptions::bonesApart reads in the unused part of its record: the
/// address of the bones of the frame, three rows of four floats a bone, and of the first bones of the draw, one 32-bit number
/// a copy; then the same two of the frame before, which the programs that write motion read alone.
constexpr uint32_t RECORD_BONES_BYTE = 128;
constexpr uint32_t RECORD_FIRST_BONES_BYTE = 136;
constexpr uint32_t RECORD_PREVIOUS_BONES_BYTE = 144;
constexpr uint32_t RECORD_PREVIOUS_FIRST_BONES_BYTE = 152;

/// What that option expects of the vertex program of a model: the input that names the bones of a vertex, the block of the
/// places with the rows before its first copy and the row that says how many matrices a copy has, and the block of the places of
/// the frame before, which starts with its first copy.
constexpr uint32_t MODEL_BONES_LOCATION = 2;
constexpr uint32_t MODEL_PLACES_REGISTER = 0;
constexpr uint32_t MODEL_PLACES_HEADER_ROWS = 15;
constexpr uint32_t MODEL_MATRICES_ROW = 12;
constexpr uint32_t MODEL_PREVIOUS_PLACES_REGISTER = 2;
/// The programs that draw one copy alone count none: the row their bones start at, in each of the two blocks.
constexpr uint32_t MODEL_ALONE_BONES_ROW = 15;
constexpr uint32_t MODEL_PREVIOUS_ALONE_BONES_ROW = 3;

/// What TranslateOptions::sunCaster expects of the vertex program that draws a model with bones into a map of the sun: the
/// input that names the bones of a vertex, the block of the places with the rows before its first copy, and the row that says
/// how many matrices a copy has. Its programs that draw one copy alone start their bones at the same row.
constexpr uint32_t SUN_CASTER_BONES_LOCATION = 2;
constexpr uint32_t SUN_CASTER_PLACES_REGISTER = 0;
constexpr uint32_t SUN_CASTER_HEADER_ROWS = 12;
constexpr uint32_t SUN_CASTER_MATRICES_ROW = 11;

/// The byte of the push constants that holds the number of a draw's first record, 4 bytes.
constexpr uint32_t RECORD_NUMBER_PUSH_OFFSET = 0;
/// The location on which the vertex stage hands the record number to the pixel stage.
constexpr uint32_t RECORD_NUMBER_LOCATION = 0;

} // namespace ModernPrograms
