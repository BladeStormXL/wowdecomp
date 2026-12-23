#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_FILE_TYPES_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_FILE_TYPES_H

#include <cstddef>
#include <cstdint>
#include <string>
#include "engine/blizzard-core/streaming/Storage.h"
#include "engine/blizzard-core/system/Types.h"

namespace Blizzard { namespace File { struct Filesystem; }}
namespace Blizzard { namespace Streaming { struct StorageEntry; }}
namespace Blizzard { namespace File { struct ProcessDirParms; }}
namespace Blizzard { namespace File { struct StreamRecord; }}
namespace Blizzard { namespace File { struct StreamingInfo; }}
namespace System_File { namespace Stacked { struct FileParms; }}

namespace Blizzard {
namespace File {
typedef int32_t INODE;
}
}

namespace Blizzard {
namespace File {
// FileInfo::m_attributes; named from the Win32 FILE_ATTRIBUTE_* each bit maps
// to in ToNativeAttributes / FromNativeAttributes.
enum ATTRIBUTE : int32_t {
    ATTRIBUTE_READONLY = 0x1,
    ATTRIBUTE_HIDDEN = 0x2,
    ATTRIBUTE_SYSTEM = 0x4,
    ATTRIBUTE_ARCHIVE = 0x8,
    ATTRIBUTE_TEMPORARY = 0x10,
    ATTRIBUTE_NORMAL = 0x20, // also set for any non-directory
    ATTRIBUTE_DIRECTORY = 0x40,
};

// FileInfo::m_existence, as returned by Blizzard::File::Exists; named from the
// GetFileAttributes result that sets each value in System_File::Exists.
enum EXISTENCE : int32_t {
    EXISTENCE_NONE = 0,
    EXISTENCE_FILE = 1,
    EXISTENCE_DIRECTORY = 2,
};

struct FileInfo {
    char* m_path;
    uint32_t unused_0004;
    int64_t m_size;
    int32_t m_attributes; // ATTRIBUTE
    uint8_t unused_0014[4];
    Blizzard::Time::Timestamp m_createTime;
    Blizzard::Time::Timestamp m_modTime;
    Blizzard::Time::Timestamp m_accessTime;
    int32_t m_existence; // EXISTENCE
    bool m_regularFile;
    uint8_t unused_0035[3];
};
}
}

namespace Blizzard {
namespace File {
union FileInfoMask {
    uint8_t unused_0000[4];
    uint32_t m_all;
};
}
}

namespace System_File {
namespace Stacked {
typedef bool (*FileFunc)(Blizzard::File::Filesystem* fs, System_File::Stacked::FileParms* parms);
}
}

namespace Blizzard {
namespace File {
struct Functions {
    System_File::Stacked::FileFunc m_cd;
    System_File::Stacked::FileFunc m_close;
    System_File::Stacked::FileFunc m_create;
    System_File::Stacked::FileFunc m_cwd;
    System_File::Stacked::FileFunc m_dirwalk;
    System_File::Stacked::FileFunc m_exists;
    System_File::Stacked::FileFunc m_flush;
    System_File::Stacked::FileFunc m_getfileinfo;
    System_File::Stacked::FileFunc m_getfreespace;
    System_File::Stacked::FileFunc m_getpos;
    System_File::Stacked::FileFunc m_getrootchars;
    System_File::Stacked::FileFunc m_isabspath;
    System_File::Stacked::FileFunc m_isreadonly;
    System_File::Stacked::FileFunc m_makeabspath;
    System_File::Stacked::FileFunc m_mkdir;
    System_File::Stacked::FileFunc m_move;
    System_File::Stacked::FileFunc m_copy;
    System_File::Stacked::FileFunc m_open;
    System_File::Stacked::FileFunc m_read;
    System_File::Stacked::FileFunc m_readp;
    System_File::Stacked::FileFunc m_rmdir;
    System_File::Stacked::FileFunc m_setcachemode;
    System_File::Stacked::FileFunc m_seteof;
    System_File::Stacked::FileFunc m_setfileinfo;
    System_File::Stacked::FileFunc m_setpos;
    System_File::Stacked::FileFunc m_unlink;
    System_File::Stacked::FileFunc m_write;
    System_File::Stacked::FileFunc m_writep;
    System_File::Stacked::FileFunc m_shutdown;
};
}
}

namespace Blizzard {
namespace File {
struct Filesystem {
    Blizzard::File::Filesystem* m_original;
    Blizzard::File::Filesystem* m_next;
    Blizzard::File::Functions m_verbs;
};
}
}

namespace Blizzard {
namespace File {
typedef bool (*ProcessDirCallback_interface)(const Blizzard::File::ProcessDirParms& parms);
}
}

namespace Blizzard {
namespace File {
typedef Blizzard::File::ProcessDirCallback_interface ProcessDirCallback;
}
}

namespace Blizzard {
namespace File {
typedef Blizzard::File::StreamRecord* Stream;
}
}

namespace Blizzard {
namespace File {
struct StreamRecord {
    void* m_fileHandle;
    int32_t m_mode;
    bool m_infoValid;
    uint8_t unused_0009[3];
    uint32_t unused_000C;
    Blizzard::File::FileInfo m_info;
    Blizzard::File::StreamingInfo* m_streaming;
    char* m_pathname;
};
}
}

namespace Blizzard {
namespace File {
struct ProcessDirParms {
    const char* m_pathRoot;
    const char* m_filename;
    void* m_cookie;
    bool m_isDir;
    uint8_t unused_000D[3];
};
}
}


namespace Blizzard {
namespace File {
struct StreamingInfo {
    Blizzard::Streaming::StorageEntry* m_entry;
    std::string m_path;
    Blizzard::File::FileInfo m_info;
};
}
}

namespace offset_in_Blizzard {
namespace File {
namespace Functions_to_System_File {
namespace Stacked {
typedef uintptr_t FileFunc;
}
}
}
}

#endif
