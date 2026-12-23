#include "game/ecs/Host.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <windows.h>

// The one optional DLL that loads the extensions: found next to the executable, given the functions of Ecs.h as the
// table of ext_host_api.h, told the stages of the life of the client, and taken away whole when it does not start.

namespace Ecs {
    // A table of the client the DLL may ask for by name.
    struct Subject {
        std::string name;
        uint32_t version;
        const void* table;
        void (*forget)();
    };

    static HMODULE s_module;
    static void (*s_stop)();
    static ext_host_call_fn s_call;
    static ext_host_stage_fn s_stage;
    static uint32_t s_lastStage;
    static std::vector<const ext_api*> s_open; // what the DLL opened and did not close
    static std::vector<Subject> s_subjects;

    // ---- The functions of the table

    static const ext_api* ApiOpen(const char* name) {
        const ext_api* table = OnMainThread() ? Open(name) : nullptr;

        if (table) {
            s_open.push_back(table);
        }

        return table;
    }

    static void ApiClose(const ext_api* table) {
        if (!OnMainThread()) {
            return;
        }

        // Only what it opened: a table of somebody else is not its to close.
        auto found = std::find(s_open.begin(), s_open.end(), table);

        if (found != s_open.end()) {
            s_open.erase(found);
            Close(table);
        }
    }

    static int32_t ApiIsRunning(const ext_api* table) {
        return IsRunning(table);
    }

    // The function of the DLL answers with an int32_t, the host wants a bool.
    static bool Call(const ext_api* table, void (*thunk)(void* data), void* data) {
        return s_call(table, thunk, data) != 0;
    }

    static void ApiSetCall(ext_host_call_fn call) {
        if (OnMainThread()) {
            s_call = call;
            SetCall(call ? Call : nullptr);
        }
    }

    static void ApiSetLog(ext_host_log_fn log) {
        if (OnMainThread()) {
            SetLog(log);
        }
    }

    static void ApiSetFrame(ext_host_frame_fn frame) {
        if (OnMainThread()) {
            SetFrame(frame);
        }
    }

    static int32_t ApiInHostCode() {
        return InHostCode();
    }

    static void ApiSetStage(ext_host_stage_fn stage) {
        if (OnMainThread()) {
            s_stage = stage;
        }
    }

    // Null for every name as long as nothing calls ExtensionHostPublish: the first tables are published by the client
    // before it loads the DLL.
    static const void* ApiGet(const char* name, uint32_t version) {
        if (!name || !OnMainThread()) {
            return nullptr;
        }

        for (const Subject& subject : s_subjects) {
            if (subject.version == version && subject.name == name) {
                return subject.table;
            }
        }

        return nullptr;
    }

    static const ext_host_api s_api = {
        sizeof(ext_host_api),
        EXT_HOST_ABI,
        ApiOpen,
        ApiClose,
        ApiIsRunning,
        ApiSetCall,
        ApiSetLog,
        ApiSetFrame,
        ApiInHostCode,
        ApiSetStage,
        ApiGet,
    };

    // ---- For the client

    void ExtensionHostPublish(const char* name, uint32_t version, const void* table, void (*forget)()) {
        if (!name || !*name) {
            return;
        }

        for (Subject& subject : s_subjects) {
            if (subject.version == version && subject.name == name) {
                subject.table = table;
                subject.forget = forget;
                return;
            }
        }

        s_subjects.push_back({ name, version, table, forget });
    }

    void ExtensionHostLog(int32_t level, const char* text) {
        HostLog(level, text);
    }

    // Why the code of the DLL must stay, as a table said while it forgot; null when none did.
    static const char* s_keepLoaded;

    void ExtensionHostKeepLoaded(const char* why) {
        s_keepLoaded = why;
    }

    // The tables of the client drop what the DLL gave them and answer nothing from here on.
    static void Forget() {
        for (const Subject& subject : s_subjects) {
            if (subject.forget) {
                subject.forget();
            }
        }
    }

    // Leaves nothing of the DLL behind: the host calls into it no more, its tables are gone, then its code. A thread
    // of an extension may still be inside its log function: its code stays until that call has returned, and for good
    // when it does not return in five seconds. False then.
    static bool Release() {
        bool idle = true;

        // While its code is still there.
        s_keepLoaded = nullptr;
        Forget();

        if (s_host) {
            SetCall(nullptr);
            SetLog(nullptr);
            SetFrame(nullptr);

            for (const ext_api* table : s_open) {
                Close(table);
            }

            idle = LogCallsEnd(5000);
        }

        s_open.clear();
        s_call = nullptr;
        s_stage = nullptr;
        s_stop = nullptr;

        if (!idle) {
            HostLog(EXT_LOG_ERROR, "the extension host is still inside its log function on another thread: left loaded");
        } else if (s_keepLoaded) {
            HostLog(EXT_LOG_ERROR, s_keepLoaded);
            idle = false;
        } else {
            FreeLibrary(s_module);
        }

        s_module = nullptr;
        return idle;
    }

    static std::string FileName(const wchar_t* path) {
        const wchar_t* name = path;

        for (const wchar_t* at = path; *at; at++) {
            if (*at == L'\\' || *at == L'/') {
                name = at + 1;
            }
        }

        char text[260] = "";
        WideCharToMultiByte(CP_UTF8, 0, name, -1, text, sizeof(text) - 1, nullptr, nullptr);
        return text;
    }

    static void LogNotLoaded(const wchar_t* path, DWORD error) {
        char reason[256] = "";
        DWORD length = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), reason, sizeof(reason), nullptr);

        while (length && (reason[length - 1] == '\r' || reason[length - 1] == '\n' || reason[length - 1] == ' ')) {
            reason[--length] = 0;
        }

        std::string name = FileName(path);
        std::string text = reason;

        // Windows leaves the place of the file name open in some of its sentences.
        for (size_t at = text.find("%1"); at != std::string::npos; at = text.find("%1", at + name.size())) {
            text.replace(at, 2, name);
        }

        char line[512];

        if (length) {
            snprintf(line, sizeof(line), "%s is not loaded: Windows error %lu, %s", name.c_str(), error, text.c_str());
        } else {
            snprintf(line, sizeof(line), "%s is not loaded: Windows error %lu", name.c_str(), error);
        }

        HostLog(EXT_LOG_ERROR, line);
    }

    // The path made whole ("." and ".." resolved, one kind of separator), and when it is too long for the plain form, in
    // the form that has no limit, which Windows takes as it is written.
    static std::wstring LongForm(const wchar_t* path) {
        std::wstring full = path;

        if (!full.compare(0, 4, L"\\\\?\\")) {
            return full;
        }

        DWORD size = GetFullPathNameW(path, 0, nullptr, nullptr);

        if (size) {
            std::wstring whole(size, L'\0');
            DWORD length = GetFullPathNameW(path, size, &whole[0], nullptr);

            if (length && length < size) {
                whole.resize(length);
                full = whole;
            }
        }

        if (full.size() < 248) {
            return full;
        }

        if (!full.compare(0, 2, L"\\\\")) {
            return L"\\\\?\\UNC" + full.substr(1);
        }

        return L"\\\\?\\" + full;
    }

    bool ExtensionHostLoadFile(const wchar_t* file) {
        Initialize();

        if (s_module || !file || !OnMainThread()) {
            return false;
        }

        std::wstring full = LongForm(file);
        const wchar_t* path = full.c_str();

        // Absent is the usual case and says nothing. Only a file that is not in its folder is absent: a folder that is
        // not there, a path that cannot be read or a right that is missing is said.
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
            DWORD error = GetLastError();

            if (error != ERROR_FILE_NOT_FOUND) {
                LogNotLoaded(path, error);
            }

            return false;
        }

        // Its own imports come from its folder, the folder of the executable and the system, never from the current
        // folder or the PATH. A file that is no DLL must not open a message box.
        UINT mode = SetErrorMode(SEM_FAILCRITICALERRORS);
        HMODULE module = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        DWORD error = GetLastError();
        SetErrorMode(mode);

        if (!module) {
            LogNotLoaded(path, error);
            return false;
        }

        auto start = reinterpret_cast<int32_t (*)(const ext_host_api*)>(reinterpret_cast<void*>(GetProcAddress(module, "ext_host_start")));
        s_module = module;
        s_stop = reinterpret_cast<void (*)()>(reinterpret_cast<void*>(GetProcAddress(module, "ext_host_stop")));

        char line[512];

        if (!start) {
            snprintf(line, sizeof(line), "%s has no ext_host_start: %s", FileName(path).c_str(), Release() ? "unloaded" : "not used");
            HostLog(EXT_LOG_ERROR, line);
            return false;
        }

        // Not guarded: a fault in there is a fault of the client.
        if (!start(&s_api)) {
            snprintf(line, sizeof(line), "%s did not start (ext_host_start returned 0): %s", FileName(path).c_str(), Release() ? "unloaded" : "not used");
            HostLog(EXT_LOG_ERROR, line);
            return false;
        }

        return true;
    }

    void ExtensionHostLoad() {
        std::wstring path(MAX_PATH, L'\0');

        for (;;) {
            DWORD length = GetModuleFileNameW(nullptr, &path[0], static_cast<DWORD>(path.size()));

            if (!length) {
                return;
            }

            if (length < path.size()) {
                path.resize(length);
                break;
            }

            if (path.size() >= 32768) {
                return;
            }

            path.resize(path.size() * 2);
        }

        size_t slash = path.find_last_of(L"\\/");

        if (slash == std::wstring::npos) {
            return;
        }

        path.resize(slash + 1);
        path += L"ExtensionHost.dll";
        ExtensionHostLoadFile(path.c_str());
    }

    void ExtensionHostStage(uint32_t stage) {
        if (!OnMainThread() || stage <= s_lastStage) {
            return;
        }

        s_lastStage = stage;

        if (s_stage) {
            s_stage(stage);
        }

        // What `get` returned has worked for the last time: the interface and the archives go right after.
        if (stage == EXT_HOST_STAGE_CLOSING && s_module) {
            Forget();
        }
    }

    void ExtensionHostStop() {
        // The end of the client: the stages start again, for a program that makes several worlds in a row.
        s_lastStage = 0;

        if (!s_module) {
            return;
        }

        if (s_stop) {
            s_stop();
        }

        Release();
    }
}
