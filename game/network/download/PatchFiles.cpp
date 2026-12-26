#include <cstdint>
#include "game/network/download/PatchFiles.h"
#include "engine/base/Sort.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"

static int32_t CompareStrings(const void* a, const void* b, void* context) {
    return -SStrCmpI(*static_cast<char* const*>(a), *static_cast<char* const*>(b), STORM_MAX_STR);
}

int32_t PatchFiles::EnumPatchArchives(OS_FILE_DATA& data, void* param) {
    PatchFiles* files = static_cast<PatchFiles*>(param);

    char path[260];
    SStrPrintf(path, sizeof(path), "%s%s", files->m_directory, data.fileName);

    char** slot = files->m_files.New();
    *slot = SStrDupA(path, __FILE__, __LINE__);

    return 0;
}

PatchFiles::PatchFiles(const char* locale, bool flag) {
    PATCHARCHIVESPEC specs[13] = {
        { 0, 0, false, "Data\\", PATCH_ARCHIVE_PATTERN },
        { 0, 0, false, "Data\\%s\\", PATCH_LOCALE_ARCHIVE_PATTERN },
        // The patches of this client alone: another client of the same data does not look there. The greatest path
        // wins: these win over those of Data, and over those of a locale but for zhCN and zhTW.
        { 0, 0, false, "Data\\x64\\", PATCH_ARCHIVE_PATTERN },
        { 1, 0, false, "Data\\", "patch.MPQ" },
        { 1, 0, false, "Data\\%s\\", "patch-%s.MPQ" },
        { 1, 1, false, "Data\\", "patch-4.MPQ" },
        { 1, 1, false, "Data\\%s\\", "patch-%s-4.MPQ" },
        { 1, 1, false, "Data\\", "patch-3.MPQ" },
        { 1, 1, false, "Data\\%s\\", "patch-%s-3.MPQ" },
        { 1, 1, false, "..\\Data\\", "patch-2.MPQ" },
        { 1, 1, false, "..\\Data\\%s\\", "patch-%s-2.MPQ" },
        { 1, 1, false, "..\\Data\\", "patch.MPQ" },
        { 1, 1, false, "..\\Data\\%s\\", "patch-%s.MPQ" },
    };

    char directory[256];
    char pattern[256];
    char installed[256];

    this->m_directory = directory;
    const char* installPath = GetInstallLocationString();
    int32_t wanted = flag;

    for (int32_t pass = 0; pass <= 1; pass++) {
        for (uint32_t i = 0; i < sizeof(specs) / sizeof(specs[0]); i++) {
            PATCHARCHIVESPEC& spec = specs[i];

            if (spec.m_pass != pass || spec.m_flag != wanted) {
                continue;
            }

            SStrPrintf(directory, sizeof(directory), spec.m_directory, locale);
            SStrPrintf(pattern, sizeof(pattern), spec.m_pattern, locale);

            if (spec.m_useInstallPath && *installPath) {
                SStrPrintf(installed, sizeof(installed), "%s%s", installPath, directory);
                SStrCopy(directory, installed, sizeof(directory));
            }

            OsFileList(this->m_directory, pattern, PatchFiles::EnumPatchArchives, this, 0);
        }

        if (pass == 0) {
            quicksort(this->m_files.Ptr(), this->m_files.Count(), sizeof(char*), CompareStrings, nullptr);
        }
    }
}

PatchFiles::~PatchFiles() {
    for (uint32_t i = 0; i < this->m_files.Count(); i++) {
        if (this->m_files[i]) {
            SMemFree(this->m_files[i], __FILE__, __LINE__, 0);
        }
    }
}
