#pragma once

#include <cstddef>
#include <cstdint>

namespace Formats {
class FileNames;
}

/**
 * The names of the files that the newer files of the world and of the models name by number.
 *
 * They come from the tables of names of the archives that are open the first time a name is asked for, and are kept
 * for the life of the program. A table that is refused is said once in the console. Data without these tables names
 * nothing: every file then has its fallback name, made from its number. Any thread may ask.
 */
namespace WorldFileNames {

/**
 * Writes the name of a file named by number: the one the tables give, else "fdid\<number>.<extension>".
 *
 * @param extension    without its dot, for the fallback name
 * @return             false when no table names the file, or when the name does not fit: out then has the fallback
 */
bool Find(uint32_t id, const char* extension, char* out, size_t outSize);

/** All of them, for a reader that keeps the names of what it reads. They do not change. */
const Formats::FileNames& All();

} // namespace WorldFileNames
