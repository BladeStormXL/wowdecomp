#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_FILE_FILESTACK_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_FILE_FILESTACK_H

#include <cstddef>
#include <cstdint>
#include "engine/blizzard-core/files/Types.h"

namespace System_File {
namespace Stacked {
struct FileParms {
    offset_in_Blizzard::File::Functions_to_System_File::Stacked::FileFunc m_verb;
    char* m_path;
    char* m_newpath;
    Blizzard::File::Stream m_stream;
    Blizzard::File::FileInfo* m_info;
    uint32_t m_extra;
    Blizzard::File::FileInfo m_info2;
    Blizzard::File::FileInfoMask m_has;
    Blizzard::File::FileInfoMask m_want;
    int32_t m_mode;
    void* m_buffer;
    int32_t m_amount;
    uint8_t unused_0064[4];
    int64_t m_pos;
    int32_t m_posMode;
    char* m_cwdbuf;
    int32_t m_cwdbuflen;
    bool m_recursive;
    bool m_makeCanonical;
    uint8_t unused_007E[2];
    void* m_cookie;
    Blizzard::File::ProcessDirCallback m_dircallback;
    bool m_sorted;
    bool m_overwrite;
    bool m_grantEveryone;
    bool m_zeroFillAll;
    bool m_supportsSparseFiles;
    uint8_t unused_008D[3];
};
}
}

#endif
