#ifndef TOOLS_FORMAT_CHECK_FILES_H
#define TOOLS_FORMAT_CHECK_FILES_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

/// The bytes of a file; false when it cannot be read.
bool ReadFile(const std::filesystem::path& path, std::vector<std::byte>& bytes);

/// A text in lower case with '\' between folders: how the names of files are compared.
std::string FileKey(std::string_view name);

#endif
