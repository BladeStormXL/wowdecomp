#include "Files.h"

#include <cstdio>
#include <memory>

bool ReadFile(const std::filesystem::path& path, std::vector<std::byte>& bytes) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error) {
        return false;
    }
    // The C library reads into any memory: the border where the bytes of a file get their type.
    struct Close {
        void operator()(std::FILE* file) const { std::fclose(file); }
    };
    const std::unique_ptr<std::FILE, Close> file(_wfopen(path.c_str(), L"rb"));
    if (!file) {
        return false;
    }
    bytes.resize(static_cast<size_t>(size));
    return std::fread(bytes.data(), 1, bytes.size(), file.get()) == bytes.size();
}

std::string FileKey(std::string_view name) {
    std::string key(name);
    for (char& letter : key) {
        if (letter >= 'A' && letter <= 'Z') {
            letter = static_cast<char>(letter - 'A' + 'a');
        } else if (letter == '/') {
            letter = '\\';
        }
    }
    return key;
}
