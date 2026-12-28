#pragma once
#include <filesystem>
#include <optional>
#include <string>

#include "core/Types.h"

namespace encore::file {

/// Reads a whole file. Returns nullopt when the file cannot be opened.
std::optional<Bytes> readAll(const std::filesystem::path& path);

/// Writes a whole file atomically (temp file + rename). Returns false on failure.
bool writeAll(const std::filesystem::path& path, ByteView data);

/// Case-insensitive lookup of `name` inside `dir` (the DOS files may be upper or lower case).
std::optional<std::filesystem::path> findCaseInsensitive(const std::filesystem::path& dir, std::string_view name);

/// Whether `name`, a path from an archive or disc, stays inside the folder it is unpacked into:
/// no leading slash, no drive, no backslash, no "." or ".." or empty part, and none of the
/// hidden entries a Mac adds to a zip of its own accord. An archive says where each file goes,
/// so whoever writes it must ask this first.
bool safeRelativePath(const std::string& name);

}  // namespace encore::file
