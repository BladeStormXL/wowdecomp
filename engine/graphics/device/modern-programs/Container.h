#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include "engine/graphics/device/modern-programs/Program.h"

namespace ModernPrograms {

/**
 * A file of Direct3D 12 programs: a table of entries, one for each variant of a shader, over a stream cut into
 * blocks that are deflated one by one. Several entries may name the same program; some name none.
 *
 * It reads the bytes it was opened over and keeps nothing else: they must stay as they are while it is used. Once
 * opened, every function may be called from any thread at the same time.
 */
class Container {
    public:
    /// A program larger than this is refused. The largest known one is under 200 KiB.
    static constexpr uint32_t MAX_PROGRAM_BYTES = 16u << 20;

    /**
     * Checks the tables of a file: every offset and size in them is inside the file after it.
     *
     * @return false with the reason in @p reason; the container is then empty
     */
    bool Open(std::span<const std::byte> file, std::string* reason);

    /// How many of its first bytes TablesEnd needs of a file.
    static constexpr uint32_t HEAD_BYTES = 40;

    /**
     * Where the tables of a file end, from its first bytes alone: one past the header, the table of the entries, the table
     * of the blocks and the place the header gives for the first block, whichever is last. A caller that reads a file up to
     * there has all that tells its entries apart. Nothing but the header is read, and nothing is kept.
     *
     * Without the size of the file nothing bounds the end: a damaged head can give one of about 100 GiB. A caller that reads
     * or allocates up to it gives the size of the file, or holds the end to a limit of its own first.
     *
     * @param head       the first HEAD_BYTES of a file at least
     * @param fileBytes  the size of the file, or 0 when it is not known: an end past it is refused
     * @return false with the reason in @p reason, and 0 in @p end: too few bytes, not a container of these programs, or
     *         tables that pass the end of the file
     */
    static bool TablesEnd(std::span<const std::byte> head, uint64_t fileBytes, uint64_t& end, std::string* reason);

    uint32_t EntryCount() const { return this->m_entryCount; }

    /// False for an entry that names no program, and for a number that is no entry.
    bool Present(uint32_t entry) const;

    /**
     * What the file says to tell programs apart: entries with the same bytes here share one program.
     *
     * @return zeros for an entry that is not present
     */
    std::array<std::byte, 16> Identity(uint32_t entry) const;

    /// The stage of the first program of the file, which all its programs have. Unknown for a file without programs.
    Stage ProgramStage() const { return this->m_stage; }

    /**
     * Gives the program of an entry, for ReadProgram or Translate. Only the blocks it lies in are inflated.
     *
     * @return false with the reason in @p reason: no such entry, an entry without a program, or damaged blocks
     */
    bool Program(uint32_t entry, std::vector<std::byte>& program, std::string* reason) const;

    private:
    struct Entry {
        uint32_t offset;
        uint32_t size;
    };

    bool ReadEntry(uint32_t entry, Entry& fields) const;
    bool Check(std::string* reason);

    std::span<const std::byte> m_file;
    uint32_t m_entriesOffset = 0;
    uint32_t m_entryCount = 0;
    uint32_t m_blocksOffset = 0;
    uint32_t m_blockCount = 0;
    uint32_t m_dataOffset = 0;
    Stage m_stage = Stage::Unknown;
};

/**
 * The bytes of a file before its first program: its header and its tables, as Container::TablesEnd counts them. For a caller
 * that has the first bytes of a file and not its size; one that has the size asks Container::TablesEnd, which refuses
 * tables that pass it.
 *
 * @param firstBytes  the first Container::HEAD_BYTES of a file at least; more changes nothing
 * @return 0 for bytes that are no container of these programs, for fewer than Container::HEAD_BYTES of them, and for
 *         numbers no file can have: tables that end past the 4 GiB a container may have at most. Else
 *         Container::HEAD_BYTES at least. Nothing says the file is that long: the caller holds it to the size it reads.
 */
size_t TablesBytes(std::span<const std::byte> firstBytes);

} // namespace ModernPrograms
