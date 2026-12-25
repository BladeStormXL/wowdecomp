#pragma once

#include <cstdint>

/**
 * Reads every model of the open archives with the readers of the client's own structures (engine/models/data): the
 * model, every skin, the skeleton of a file of its own, the keys of every sequence that has a file, the sets of
 * bones. Prints the counts, the chunks met and each refusal with its reason.
 *
 * Each stock model is also read as the client reads it today, and the two readings are compared member by member
 * and list by list; for one model in eight the value of every track is asked at several times from both, and must
 * have the same bits.
 *
 * model-reads.txt, in the run folder, has a line for each model and each skeleton, with a number made of all that was
 * read of its files. Two builds whose readers give the same write the same file.
 *
 * Then, for damagedSeconds, reads copies of the files damaged in memory: a reader must refuse or accept each one
 * without reading outside it, and what it accepts must be safe to use. Each copy ends where a page that cannot be
 * read starts.
 *
 * @param kinds            1: the stock models; 2: the newer ones; 3: both. With 8 added, every model is then read
 *                         again by as many threads as the processor has, all at once, and each must give what one
 *                         thread gave
 * @param samplesFolder    when not null, the files kept for the damaged copies are written there, for a program
 *                         that links the readers alone
 * @return         false for a chunk no reader knows, a difference with the client's reading that has no reason, or
 *                 a damaged copy that was accepted and is not safe
 */
bool ModelsCheck(uint32_t damagedSeconds, uint32_t kinds, const char* samplesFolder = nullptr);
