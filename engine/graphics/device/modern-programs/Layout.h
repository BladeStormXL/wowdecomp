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
constexpr uint32_t BUFFERS_FIRST_BINDING = 1;
/// The buffers end before the records of the vertex stage: registers t0 to t198.
constexpr uint32_t BUFFER_REGISTERS = VERTEX_RECORDS_BINDING - BUFFERS_FIRST_BINDING;

/// Set 3: what a program writes, one binding a register of space 0; the counter of a buffer that has one is this much further.
constexpr uint32_t WRITTEN_SET = 3;
constexpr uint32_t COUNTERS_FIRST_BINDING = 64;
/// The registers a program may write: u0 to u63, so that no counter lands on the binding of a register.
constexpr uint32_t WRITTEN_REGISTERS = COUNTERS_FIRST_BINDING;

/**
 * A record: what one draw gives a stage. 576 bytes, the same under every layout rule.
 *
 *     byte   0  the address of the constant block of register b0 to b15, 8 bytes each
 *     byte 128  unused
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

/// The byte of the push constants that holds the number of a draw's first record, 4 bytes.
constexpr uint32_t RECORD_NUMBER_PUSH_OFFSET = 0;
/// The location on which the vertex stage hands the record number to the pixel stage.
constexpr uint32_t RECORD_NUMBER_LOCATION = 0;

} // namespace ModernPrograms
