#pragma once
// The resource library at the end of Pinball Illusions' ILLUSION.EXE, and its packing (docs/illusions.md).
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Types.h"

namespace encore {

/// Unpacks a stream of the library's own packing, NLZW: an LZW whose codes are written with a 32-bit arithmetic coder. `size`
/// is the unpacked size (the library says it). Throws std::runtime_error on a stream that ends too soon.
Bytes nlzwUnpack(ByteView stream, std::size_t size);

class PmaxLibrary {
 public:
  struct Entry {
    std::string name;  ///< as stored, e.g. "DATA\\S001\\STAGE.M"
    u32 offset = 0;    ///< from the library's start
    u32 size = 0;      ///< unpacked
    u32 packed = 0;    ///< length of the packed stream
  };

  /// Opens ILLUSION.EXE (a file, or a folder that has one). Nullopt if it has no library.
  static std::optional<PmaxLibrary> open(const std::filesystem::path& where);

  const std::vector<Entry>& entries() const { return entries_; }
  /// One file, unpacked. The name is matched with any case and either slash.
  std::optional<Bytes> read(std::string_view name) const;
  const Entry* find(std::string_view name) const;

 private:
  std::filesystem::path path_;
  std::size_t start_ = 0;
  std::vector<Entry> entries_;
};

}  // namespace encore
