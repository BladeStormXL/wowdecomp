#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_MOPAQ_DIRECTPATHINDEX_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_PACKAGES_MOPAQ_DIRECTPATHINDEX_H

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace System_SFile {

/**
 * The files of a folder opened as an archive (Data\patch-x.MPQ\ with loose files). Such an archive has no table of names:
 * each file the client looks for is asked of the disk, once for each folder above the archive that has it. The folder is
 * listed when it opens, and again after the system says its tree changed: a file the list has not is not asked of the disk.
 * The list only answers "not there"; a file it has, and every name it cannot answer for, still goes to the disk.
 */
class DirectPathIndex {
    public:
    /** `directory` is the absolute path of the folder, with its last separator. */
    explicit DirectPathIndex(const char* directory);
    ~DirectPathIndex();

    /** False when the folder surely has no file of this name, given from the folder. */
    bool MayHaveFile(const char* name);

    private:
    std::mutex m_lock;
    std::string m_directory;
    // The hashed names of the files, sorted.
    std::vector<uint64_t> m_files;
    void* m_change;
    uint64_t m_listedAt = 0;
    bool m_listed = false;
    bool m_changed = false;

    void List();
    bool ListFolder(const std::string& folder, const std::string& prefix);
};

}

#endif
