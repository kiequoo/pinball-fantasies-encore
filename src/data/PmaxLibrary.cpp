#include "data/PmaxLibrary.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace encore {

namespace {

constexpr u64 kMask = 0xffffffffull;
constexpr u64 kTop = 0x80000000ull;
constexpr std::size_t kMaxDictionary = 0x1f3f;
constexpr u16 kNone = 0xffff;

int clz32(u64 x) {
  x &= kMask;
  int n = 0;
  while (n < 32 && !(x & (kTop >> n))) n++;
  return n;
}

/// The stream's bits, most significant first (the stub reads 16-bit words big end first, which is the same order).
class Bits {
 public:
  explicit Bits(ByteView data) : data_(data) {}
  u64 get(int count) {
    u64 value = 0;
    for (int i = 0; i < count; i++) {
      const std::size_t byte = at_ >> 3;
      const u64 bit = byte < data_.size() ? (data_[byte] >> (7 - (at_ & 7))) & 1u : 0;
      value = (value << 1) | bit;
      at_++;
    }
    return value;
  }

 private:
  ByteView data_;
  std::size_t at_ = 0;
};

struct Node {
  u16 parent;
  u8 byte;
  u32 length;
};

std::string lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

u32 le32(const Bytes& d, std::size_t at) {
  return static_cast<u32>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<u32>(d[at + 3]) << 24);
}

}  // namespace

Bytes nlzwUnpack(ByteView stream, std::size_t size) {
  Bits bits(stream);
  Bytes out;
  out.reserve(size + 64);
  u64 low = 0, high = kMask, code = bits.get(32), pending = 0;

  auto count = [&](u64 total) { return ((code - low + 1) * total - 1) / (high - low + 1); };
  auto narrow = [&](u64 symbol, u64 total) {
    const u64 range = high - low + 1;
    const u64 newHigh = (low + (symbol + 1) * range / total - 1) & kMask;
    low = (low + symbol * range / total) & kMask;
    high = newHigh;
  };
  auto shift = [&](int k, bool flip) {
    code = ((code << k) | bits.get(k)) & kMask;
    high = ((high << k) | ((1ull << k) - 1)) & kMask;
    low = (low << k) & kMask;
    if (flip) { code ^= kTop; high ^= kTop; low ^= kTop; }
  };
  auto renormalise = [&]() {
    for (;;) {
      const int lead = clz32(low ^ high);
      if (lead == 0) {  // the top bits differ: take off as many bits as the two are close to a half (low 01.., high 10..)
        const int k = std::min(clz32(((~low) & kMask) << 1), clz32(high << 1));
        if (k) { pending += static_cast<u64>(k); shift(k, true); }
        return;
      }
      if (pending) { shift(1, false); pending = 0; continue; }
      shift(lead, false);
      return;
    }
  };

  std::vector<Node> nodes;
  auto reset = [&]() {
    nodes.clear();
    for (int i = 0; i < 256; i++) nodes.push_back({kNone, static_cast<u8>(i), 1});
  };
  // Appends the string of a code (and returns its first byte).
  auto append = [&](u16 c, bool plusFirst) {
    const std::size_t at = out.size();
    const u32 length = nodes[c].length;
    out.resize(at + length + (plusFirst ? 1 : 0));
    std::size_t pos = at + length;
    for (u16 n = c; n != kNone; n = nodes[n].parent) out[--pos] = nodes[n].byte;
    if (plusFirst) out[at + length] = out[at];
    return out[at];
  };

  reset();
  u64 total = 256;
  while (out.size() < size) {
    u64 c = count(total);
    narrow(c, total);
    renormalise();
    total++;
    out.push_back(static_cast<u8>(c & 0xff));  // the first code after the dictionary is made is a byte
    u16 prev = static_cast<u16>(c);
    for (;;) {
      c = count(total);
      narrow(c, total);
      renormalise();
      total++;
      if (c > nodes.size()) throw std::runtime_error("NLZW: a code the dictionary does not have");
      u8 first;
      if (c == nodes.size()) first = append(prev, true);  // the string that repeats its own first byte
      else first = append(static_cast<u16>(c), false);
      nodes.push_back({prev, first, nodes[prev].length + 1});
      if (out.size() >= size) { out.resize(size); return out; }
      prev = static_cast<u16>(c);
      if (nodes.size() >= kMaxDictionary) break;
    }
    reset();
    total = 256;
  }
  out.resize(size);
  return out;
}

std::optional<PmaxLibrary> PmaxLibrary::open(const std::filesystem::path& where) {
  std::error_code ec;
  const auto path = std::filesystem::is_directory(where, ec) ? where / "ILLUSION.EXE" : where;
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::nullopt;
  Bytes head(0x1000);
  f.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
  if (f.gcount() < 6 || head[0] != 'M' || head[1] != 'Z') return std::nullopt;
  const std::size_t last = static_cast<std::size_t>(head[2] | head[3] << 8), pages = static_cast<std::size_t>(head[4] | head[5] << 8);
  if (pages == 0) return std::nullopt;
  PmaxLibrary lib;
  lib.path_ = path;
  lib.start_ = (pages - 1) * 512 + last;
  f.clear();
  f.seekg(static_cast<std::streamoff>(lib.start_));
  u8 four[4];
  f.read(reinterpret_cast<char*>(four), 4);
  if (!f) return std::nullopt;
  const std::size_t files = static_cast<std::size_t>(four[0] | four[1] << 8), length = static_cast<std::size_t>(four[2] | four[3] << 8);
  if (files == 0 || files > 4000 || length > 1u << 20) return std::nullopt;
  Bytes header(length);
  f.read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(length));
  if (!f) return std::nullopt;
  std::size_t at = 0;
  for (std::size_t i = 0; i < files; i++) {
    Entry e;
    while (at < header.size() && header[at] != 0) {
      const u8 b = header[at++];
      e.name += static_cast<char>(static_cast<u8>((b >> 3) | (b << 5)));  // stored rotated left by 3
    }
    if (at + 13 > header.size()) return std::nullopt;
    e.offset = le32(header, at + 1);
    e.size = le32(header, at + 5);
    e.packed = le32(header, at + 9);
    at += 13;
    lib.entries_.push_back(std::move(e));
  }
  if (at != length) return std::nullopt;
  return lib;
}

const PmaxLibrary::Entry* PmaxLibrary::find(std::string_view name) const {
  const std::string want = lower(name);
  for (const Entry& e : entries_)
    if (lower(e.name) == want) return &e;
  return nullptr;
}

std::optional<Bytes> PmaxLibrary::read(std::string_view name) const {
  const Entry* e = find(name);
  if (!e) return std::nullopt;
  std::ifstream f(path_, std::ios::binary);
  f.seekg(static_cast<std::streamoff>(start_ + e->offset));
  Bytes stored(static_cast<std::size_t>(e->packed) + 4);
  f.read(reinterpret_cast<char*>(stored.data()), static_cast<std::streamsize>(stored.size()));
  if (!f || le32(stored, 0) != e->size) return std::nullopt;
  return nlzwUnpack(ByteView(stored).subspan(4), e->size);
}

}  // namespace encore
