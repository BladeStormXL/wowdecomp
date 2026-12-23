#include <cstdint>
#include "engine/platform/Path.h"
#include "engine/storm/storm.h"

uint32_t OsPathGetRootChars(const char* path) {
    uint32_t length = SStrLen(path);

    if (length < 2) {
        return 0;
    }

    if (path[1] == ':') {
        return (path[2] == '\\') + 2;
    }

    if (path[0] != '\\' || path[1] != '\\') {
        return 0;
    }

    const char* p = path + 2;

    for (int32_t i = 2; i; i--) {
        if (p) {
            p = SStrChr(p, '\\') + 1;
        }
    }

    if (p) {
        return static_cast<uint32_t>(p - path);
    }

    return length;
}

uint32_t GetExecutablePathUTF8(char* path, uint32_t size) {
    return GetModuleFileNameUTF8(nullptr, path, size);
}

char* IOsPathFindExtension(char* path, int32_t offset) {
    char* extension = nullptr;

    while (true) {
        switch (*path) {
            case '\0':
                return extension ? extension : path;

            case '.':
                extension = path + offset;
                path++;
                break;

            case '/':
            case '\\':
                extension = nullptr;
                path++;
                break;

            default:
                path++;
                break;
        }
    }
}

char* OsPathFindExtensionWithoutDot(char* path) {
    return IOsPathFindExtension(path, 1);
}

void OsBuildFontFilePath(const char* fontName, char* path, uint32_t size) {
    SStrPrintf(path, size, "%s\\%s", "Fonts", fontName);
}

void OsPathStripFilename(char* path) {
    char* filename = path;

    for (char* p = path; *p; p++) {
        if (*p == '/' || *p == '\\') {
            filename = p + 1;
        }
    }

    if (filename != path) {
        char* root = path + OsPathGetRootChars(path);

        if (filename >= root) {
            *filename = '\0';
        } else {
            *root = '\0';
        }
    }
}

void OsGetExePath(char* path, uint32_t size) {
    GetModuleFileNameUTF8(nullptr, path, size);
    OsPathStripFilename(path);
}
