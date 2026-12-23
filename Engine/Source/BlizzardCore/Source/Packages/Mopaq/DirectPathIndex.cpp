#include "Engine/Source/BlizzardCore/Source/Packages/Mopaq/DirectPathIndex.h"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include "Engine/Source/BlizzardCore/Source/System/Unicode/Unicode.h"

// A folder that changes is listed again at most this often; in between its files are asked of the disk.
static const uint64_t RELIST_INTERVAL_MS = 250;

/**
 * The hash of a path below the folder, without case and with either separator. False for a path that may reach a file
 * under another name than the listed one: a character outside ASCII, a short name (~), a stream (:), a wildcard, an
 * empty part, or a part that ends with a dot or a space, which the system drops ("." and ".." are such parts).
 */
static bool HashName(const char* name, uint64_t* hash) {
    uint64_t value = 14695981039346656037ull;
    char previous = '\\';

    for (const char* p = name; *p; p++) {
        unsigned char c = static_cast<unsigned char>(*p);

        if (c == '/') {
            c = '\\';
        }

        if (c >= 0x80 || c < 0x20 || strchr("~:*?\"<>|", c)) {
            return false;
        }

        if (c == '\\' && (previous == '\\' || previous == '.' || previous == ' ')) {
            return false;
        }

        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }

        value = (value ^ c) * 1099511628211ull;
        previous = static_cast<char>(c);
    }

    if (previous == '\\' || previous == '.' || previous == ' ') {
        return false;
    }

    *hash = value;
    return true;
}

System_SFile::DirectPathIndex::DirectPathIndex(const char* directory) {
    Blizzard::StringConversion_CodepageToUTF8::ToNative native(directory);
    this->m_directory = native.m_data;

    while (!this->m_directory.empty() && (this->m_directory.back() == '\\' || this->m_directory.back() == '/')) {
        this->m_directory.pop_back();
    }

    size_t separator = this->m_directory.find_last_of("\\/");

    if (separator == std::string::npos) {
        return;
    }

    // With its separator: "C:" alone is not the root of the drive.
    this->m_parent = this->m_directory.substr(0, separator + 1);
    this->m_parentChange = FindFirstChangeNotificationA(this->m_parent.c_str(), FALSE, FILE_NOTIFY_CHANGE_DIR_NAME);

    if (this->m_parentChange == INVALID_HANDLE_VALUE) {
        this->m_parentChange = nullptr;
        return;
    }

    this->Open();
}

System_SFile::DirectPathIndex::~DirectPathIndex() {
    if (this->m_change) {
        FindCloseChangeNotification(this->m_change);
    }

    if (this->m_parentChange) {
        FindCloseChangeNotification(this->m_parentChange);
    }
}

/** Watches the folder now at the path, then lists it. A watch stays on the folder it was opened on, whatever its name becomes. */
void System_SFile::DirectPathIndex::Open() {
    if (this->m_change) {
        FindCloseChangeNotification(this->m_change);
        this->m_change = nullptr;
    }

    this->m_files.clear();
    this->m_listed = false;
    this->m_changed = false;

    uint32_t attributes = GetFileAttributesA(this->m_directory.c_str());

    // A link can be pointed at another folder with no change told: its files are asked of the disk.
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        return;
    }

    // Watched before it is listed: a change made while it is listed is seen.
    this->m_change = FindFirstChangeNotificationA(this->m_directory.c_str(), TRUE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME);

    if (this->m_change == INVALID_HANDLE_VALUE) {
        this->m_change = nullptr;
        return;
    }

    this->List();
}

void System_SFile::DirectPathIndex::List() {
    this->m_files.clear();
    this->m_listed = this->ListFolder(this->m_directory, std::string());
    this->m_listedAt = GetTickCount64();
    this->m_changed = false;

    if (this->m_listed) {
        std::sort(this->m_files.begin(), this->m_files.end());
    } else {
        this->m_files.clear();
    }
}

/** False when the list cannot stand for the folder: it could not be read, or it holds a link to another folder. */
bool System_SFile::DirectPathIndex::ListFolder(const std::string& folder, const std::string& prefix) {
    WIN32_FIND_DATAA data;
    HANDLE find = FindFirstFileExA((folder + "\\*").c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);

    if (find == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool listed = true;

    do {
        if (!strcmp(data.cFileName, ".") || !strcmp(data.cFileName, "..")) {
            continue;
        }

        std::string name = prefix + data.cFileName;
        uint64_t hash;

        // A name the lookups never hash is not asked of the list either.
        if (!HashName(name.c_str(), &hash)) {
            continue;
        }

        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            this->m_files.push_back(hash);
        } else if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            // The changes of the folder it leads to are not told.
            listed = false;
        } else {
            listed = this->ListFolder(folder + "\\" + data.cFileName, name + "\\");
        }
    } while (listed && FindNextFileA(find, &data));

    if (listed && GetLastError() != ERROR_NO_MORE_FILES) {
        listed = false;
    }

    FindClose(find);

    return listed;
}

bool System_SFile::DirectPathIndex::MayHaveFile(const char* name) {
    std::lock_guard<std::mutex> lock(this->m_lock);

    if (!this->m_parentChange) {
        return true;
    }

    if (WaitForSingleObject(this->m_parentChange, 0) != WAIT_TIMEOUT) {
        if (!FindNextChangeNotification(this->m_parentChange)) {
            FindCloseChangeNotification(this->m_parentChange);
            this->m_parentChange = nullptr;

            if (this->m_change) {
                FindCloseChangeNotification(this->m_change);
                this->m_change = nullptr;
            }

            return true;
        }

        this->Open();
    }

    if (!this->m_change) {
        return true;
    }

    if (WaitForSingleObject(this->m_change, 0) != WAIT_TIMEOUT) {
        this->m_changed = true;

        if (!FindNextChangeNotification(this->m_change)) {
            FindCloseChangeNotification(this->m_change);
            this->m_change = nullptr;
            return true;
        }
    }

    if (this->m_changed) {
        if (GetTickCount64() - this->m_listedAt < RELIST_INTERVAL_MS) {
            return true;
        }

        this->List();
    }

    uint64_t hash;

    if (!this->m_listed || !HashName(name, &hash)) {
        return true;
    }

    return std::binary_search(this->m_files.begin(), this->m_files.end(), hash);
}
