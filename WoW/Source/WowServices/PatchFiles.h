#ifndef WOW_SOURCE_WOWSERVICES_PATCHFILES_H
#define WOW_SOURCE_WOWSERVICES_PATCHFILES_H

#include <cstddef>
#include <cstdint>
#include "Engine/Source/Os/OsFile.h"
#include "Engine/Source/Storm/H/stpl.h"

/**
 * The patch archives of the data folder and of its locale folder, an archive or a folder each. The stock client takes one
 * character after "patch-" (patch-2.MPQ); any name is taken here (patch-World.MPQ). They are sorted by path without
 * case, and a file is read from the greatest path that has it.
 */
#define PATCH_ARCHIVE_PATTERN "patch-*.MPQ"
#define PATCH_LOCALE_ARCHIVE_PATTERN "patch-%s-*.MPQ"

struct PATCHARCHIVESPEC {
    /* 0000 */ int32_t m_pass;
    /* 0004 */ int32_t m_flag;
    /* 0008 */ bool m_useInstallPath;
    /* 000C */ const char* m_directory;
    /* 0010 */ const char* m_pattern;
};

class PatchFiles {
    public:
    /* 0000 */ const char* m_directory;
    /* 0004 */ TSGrowableArray<char*> m_files;

    static int32_t EnumPatchArchives(OS_FILE_DATA& data, void* param);

    PatchFiles(const char* locale, bool flag);
    ~PatchFiles();
};

#endif
