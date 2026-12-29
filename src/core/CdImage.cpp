#include "core/CdImage.h"

#include <algorithm>
#include <cstring>

#include "core/Log.h"

namespace encore {
namespace {

constexpr std::size_t kUserData = 2048;
constexpr std::size_t kVolumeDescriptor = 16;  ///< the sector the disc's description is in
constexpr std::size_t kMaxDepth = 16;          ///< folders inside folders: a real disc has a few
constexpr std::size_t kMaxFiles = 20000;

/// Where the 2048 bytes of a sector are: in a raw 2352-byte sector after 16 bytes of sync and
/// header (mode 1) or 24 (mode 2, which has 8 bytes of subheader after them), or, in a plain
/// image, from the start.
struct Layout {
  std::size_t sector = kUserData;
  std::size_t skip = 0;
};

bool hasDescriptor(ByteView image, const Layout& l) {
  const std::size_t at = kVolumeDescriptor * l.sector + l.skip;
  return at + 7 <= image.size() && image[at] == 1 && std::memcmp(image.data() + at + 1, "CD001", 5) == 0;
}

bool findLayout(ByteView image, Layout& found) {
  for (const Layout l : {Layout{kUserData, 0}, Layout{2352, 16}, Layout{2352, 24}}) {
    if (hasDescriptor(image, l)) {
      found = l;
      return true;
    }
  }
  return false;
}

struct Reader {
  ByteView image;
  Layout layout;
  std::vector<ZipEntry>* out;
  const std::function<bool(const std::string&, std::size_t)>* wanted;

  /// `length` bytes starting at sector `first`, which must all be on the disc.
  bool read(u32 first, u32 length, Bytes& into) const {
    const std::size_t sectors = (std::size_t{length} + kUserData - 1) / kUserData;
    // (the last of them must be there as a whole, as the disc's own size says)
    if (std::size_t{first} * layout.sector + layout.skip + (sectors ? (sectors - 1) * layout.sector + kUserData : 0) > image.size())
      return false;
    into.clear();
    into.reserve(length);
    for (std::size_t s = 0; s < sectors; ++s) {
      const std::size_t at = (std::size_t{first} + s) * layout.sector + layout.skip;
      const std::size_t n = std::min(kUserData, std::size_t{length} - s * kUserData);
      into.insert(into.end(), image.begin() + static_cast<std::ptrdiff_t>(at),
                  image.begin() + static_cast<std::ptrdiff_t>(at + n));
    }
    return true;
  }

  /// One folder: its records are read, each file is copied and each folder walked in turn.
  bool walk(u32 extent, u32 length, const std::string& path, std::size_t depth) {
    if (depth > kMaxDepth) return false;
    Bytes dir;
    if (!read(extent, length, dir)) return false;
    std::size_t at = 0;
    while (at < dir.size()) {
      const std::size_t size = dir[at];
      if (size == 0) {  // records do not cross a sector: the rest of this one is empty
        at = (at / kUserData + 1) * kUserData;
        continue;
      }
      if (size < 34 || at + size > dir.size()) return false;
      const ByteView rec(dir.data() + at, size);
      at += size;
      const std::size_t nameLen = rec[32];
      if (33 + nameLen > size) return false;
      if (nameLen == 1 && (rec[33] == 0 || rec[33] == 1)) continue;  // "." and ".."
      std::string name(reinterpret_cast<const char*>(rec.data() + 33), nameLen);
      if (const auto version = name.find(';'); version != std::string::npos) name.resize(version);
      if (name.empty()) continue;
      const u32 first = rd32le(rec, 2), bytes = rd32le(rec, 10);
      const std::string full = path.empty() ? name : path + "/" + name;
      if (rec[25] & 2) {  // a folder
        if (!walk(first, bytes, full, depth + 1)) return false;
        continue;
      }
      if (out->size() >= kMaxFiles) return false;
      if (*wanted && !(*wanted)(full, bytes)) continue;
      ZipEntry entry;
      entry.name = full;
      if (!read(first, bytes, entry.data)) {
        log::error(full + ": runs past the end of the disc image");
        return false;
      }
      out->push_back(std::move(entry));
    }
    return true;
  }
};

}  // namespace

bool isCdImage(ByteView image) {
  Layout l;
  return findLayout(image, l);
}

std::vector<ZipEntry> readCdImage(ByteView image, const std::function<bool(const std::string&, std::size_t)>& wanted) {
  Layout layout;
  if (!findLayout(image, layout)) return {};
  // The descriptor's root folder record is at byte 156: where its records are, and how long.
  const std::size_t at = kVolumeDescriptor * layout.sector + layout.skip;
  if (at + 190 > image.size()) return {};
  const ByteView root(image.data() + at + 156, 34);

  std::vector<ZipEntry> files;
  Reader reader{image, layout, &files, &wanted};
  if (!reader.walk(rd32le(root, 2), rd32le(root, 10), "", 0)) {
    log::error("the disc image is damaged or cut short");
    return {};
  }
  return files;
}

}  // namespace encore
