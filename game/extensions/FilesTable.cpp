#include "game/extensions/Common.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "game/ecs/Ecs.h"
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

// The table "files": a file of the client read whole as it is stored, whether it is there, the resolver of the
// names the client asks for, and the provider of files that are in no archive. Nothing here changes the bytes of a file.

namespace ExtensionTables {
    // The calling thread asks for the names as they are while this lives.
    struct RawNames {
        bool m_set;
        bool m_before;

        explicit RawNames(bool raw) : m_set(raw), m_before(raw ? SFile::SetRawNames(true) : false) {}

        ~RawNames() {
            if (this->m_set) {
                SFile::SetRawNames(this->m_before);
            }
        }
    };

    struct OpenFile {
        SFileImpl* m_file = nullptr;

        ~OpenFile() {
            if (this->m_file) {
                SFileCloseFile(this->m_file);
            }
        }
    };

    // The calls of `read` and `exists` that are running, on any thread: the client waits for them before it closes
    // its archives.
    static std::atomic<int> s_running;

    struct Running {
        Running() {
            s_running.fetch_add(1);
        }

        ~Running() {
            s_running.fetch_sub(1);
        }
    };

    static int ApiRead(const char* name, uint32_t flags, uint32_t maxSize, void (*write)(void* user, const void* bytes, uint32_t size), void* user) {
        Running running;

        if (!name || !*name || !write || !Serving()) {
            return EXT_FILE_NOT_FOUND;
        }

        std::vector<uint8_t> bytes;

        {
            RawNames raw((flags & EXT_FILE_RAW) != 0);
            OpenFile open;

            if (!SFile::OpenEx(nullptr, name, 0, &open.m_file) || !open.m_file) {
                return EXT_FILE_NOT_FOUND;
            }

            uint32_t sizeHigh = 0;
            uint32_t size = SFileGetFileSize(open.m_file, &sizeHigh);

            if (sizeHigh || size == 0xFFFFFFFF) {
                return EXT_FILE_NOT_READ;
            }

            if (size > maxSize) {
                return EXT_FILE_TOO_LARGE;
            }

            if (!size) {
                return EXT_FILE_OK;
            }

            bytes.resize(size);
            uint32_t read = 0;

            if (!SFileReadFile(open.m_file, bytes.data(), size, &read, nullptr, 0) || read != size) {
                return EXT_FILE_NOT_READ;
            }
        }

        // The file is closed and the names are back to usual: `write` may ask for other files.
        write(user, bytes.data(), static_cast<uint32_t>(bytes.size()));
        return EXT_FILE_OK;
    }

    static int ApiExists(const char* name, uint32_t flags) {
        Running running;

        if (!name || !*name || !Serving()) {
            return 0;
        }

        RawNames raw((flags & EXT_FILE_RAW) != 0);
        return SFile::FileExists(name) != 0;
    }

    static int32_t (*s_resolver)(const char* name, char* other, uint32_t size);

    // The DLL answers with an int, the file layer wants an int32_t.
    static int32_t Resolve(const char* name, char* other, uint32_t size) {
        return s_resolver(name, other, size);
    }

    static void ApiSetResolver(ext_file_resolver fn) {
        if (!OnMainThread()) {
            return;
        }

        if (fn) {
            // The old one is out of use before the new one is in place.
            SFile::SetNameResolver(nullptr);
            s_resolver = fn;
            SFile::SetNameResolver(Resolve);
        } else {
            SFile::SetNameResolver(nullptr);
            s_resolver = nullptr;
        }
    }

    static void ApiSetProvider(ext_file_provider fn) {
        if (OnMainThread()) {
            SFile::SetFileProvider(fn);
        }
    }

    void FilesForget() {
        StopServing();

        // A call counted before the tables stopped may still be in a file or in the `write` of the DLL: the client
        // waits for it before the archives close and the DLL goes, five seconds at most, as for the log function.
        // One that comes later finds the tables stopped.
        auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);

        while (s_running.load() > 0) {
            if (std::chrono::steady_clock::now() > limit) {
                Ecs::ExtensionHostKeepLoaded("the extension host is still inside a read of a file on another thread: left loaded");
                break;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        SFile::SetFileProvider(nullptr);
        SFile::SetNameResolver(nullptr);
        s_resolver = nullptr;
    }

    const ext_files_api g_files = {
        sizeof(ext_files_api),
        EXT_FILES_VERSION,
        ApiRead,
        ApiExists,
        ApiSetResolver,
        ApiSetProvider,
    };
}
