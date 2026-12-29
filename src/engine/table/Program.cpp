#include <cstdlib>
#include <cstdio>
#include "engine/table/Program.h"

#include <algorithm>
#include <array>
#include <cstdio>

namespace encore {
namespace {

struct Maps {
  std::array<std::unordered_map<u16, u16>, 3> data, indexed, codeData, value, target;
  /// Which kinds of place each of Party Land's addresses is, in any table: 1 a variable, 2 a field
  /// of a record or a table's address, 4 a number (Maps.inc names them so).
  std::unordered_map<u16, u8> kinds;
  struct Run {
    u16 first, last, to;
  };
  std::array<std::vector<Run>, 3> code;
};

const Maps& maps() {
  static const Maps m = [] {
    Maps m;
    auto put = [](std::array<std::unordered_map<u16, u16>, 3>& into, u16 a, u16 b, u16 c, u16 d) {
      const u16 to[3] = {b, c, d};
      for (int t = 0; t < 3; ++t)
        if (to[t] != kNone) into[static_cast<std::size_t>(t)][a] = to[t];
    };
#define ENCORE_MAP_DATA(a, b, c, d) put(m.data, a, b, c, d), m.kinds[a] |= 1;
#define ENCORE_MAP_CODE_DATA(a, b, c, d) put(m.codeData, a, b, c, d);
#define ENCORE_MAP_INDEXED(a, b, c, d) put(m.indexed, a, b, c, d), m.kinds[a] |= 2;
#define ENCORE_MAP_VALUE(a, b, c, d) put(m.value, a, b, c, d), m.kinds[a] |= 4;
#define ENCORE_MAP_TARGET(a, b, c, d) put(m.target, a, b, c, d);
#define ENCORE_MAP_CODE(t, a, b, to) m.code[t - 1].push_back({a, b, to});
#include "engine/table/Maps.inc"
#undef ENCORE_MAP_DATA
#undef ENCORE_MAP_CODE_DATA
#undef ENCORE_MAP_INDEXED
#undef ENCORE_MAP_VALUE
#undef ENCORE_MAP_TARGET
#undef ENCORE_MAP_CODE
    return m;
  }();
  return m;
}

/// Where the 1994 release's addresses went in Pinball Fantasies Deluxe (MapsDeluxe.inc), by table.
struct DxMaps {
  std::array<std::unordered_map<u16, u16>, 4> data, indexed, value, codeData, target, seg;
  std::array<std::vector<std::pair<u16, i16>>, 4> shifts;  ///< the variables from an address on have moved this far
  struct Run {
    u16 first, last, to;
  };
  std::array<std::vector<Run>, 4> code;
  struct Layout {
    u16 entryCs = 0, code = 0, shared = 0, frame = 0, data = 0;
  };
  std::array<Layout, 4> layout;
};

const DxMaps& dxMaps() {
  static const DxMaps m = [] {
    DxMaps m;
#define ENCORE_DX_LAYOUT(t, cs, code, shared, frame, data) m.layout[t - 1] = {cs, code, shared, frame, data};
#define ENCORE_DX_SEG(t, a, b) m.seg[t - 1][a] = b;
#define ENCORE_DX_DATA(t, a, b) m.data[t - 1][a] = b;
#define ENCORE_DX_INDEXED(t, a, b) m.indexed[t - 1][a] = b;
#define ENCORE_DX_VALUE(t, a, b) m.value[t - 1][a] = b;
#define ENCORE_DX_SHIFT(t, a, sh) m.shifts[t - 1].push_back({a, sh});
#define ENCORE_DX_CODE_DATA(t, a, b) m.codeData[t - 1][a] = b;
#define ENCORE_DX_TARGET(t, a, b) m.target[t - 1][a] = b;
#define ENCORE_DX_CODE(t, a, b, to) m.code[t - 1].push_back({a, b, to});
#include "engine/table/MapsDeluxe.inc"
#undef ENCORE_DX_LAYOUT
#undef ENCORE_DX_SEG
#undef ENCORE_DX_DATA
#undef ENCORE_DX_INDEXED
#undef ENCORE_DX_VALUE
#undef ENCORE_DX_SHIFT
#undef ENCORE_DX_CODE_DATA
#undef ENCORE_DX_TARGET
#undef ENCORE_DX_CODE
    return m;
  }();
  return m;
}

/// The segments of each program's listing: code, data.
constexpr u16 kCodeSegment = 0x0010;
constexpr u16 kDataSegments[4] = {0x19b5, 0x18cf, 0x1896, 0x164d};

[[noreturn]] void lost(const char* what, u16 a, int table) {
  char b[96];
  std::snprintf(b, sizeof b, "table %d: no place known for Party Land's %s %04x", table + 1, what, a);
  throw DataError(b);
}

}  // namespace

Program::Program(ByteView prg, int table) : table_(table & 3), ds_(0x10000, 0), cs_(0x10000, 0) {
  if (prg.size() < 0x200u || prg[0] != 'M' || prg[1] != 'Z') throw DataError("not a table program");
  // Which build it is: the 1994 release starts in the segment at 0010; Pinball Fantasies Deluxe is
  // linked in another order, and starts where its own listing for the table says.
  const u16 entryCs = rd16le(prg, mz::entrySegment);
  const DxMaps::Layout& dx = dxMaps().layout[static_cast<std::size_t>(table_)];
  if (entryCs == kCodeSegment) {
    build_ = Build::Dos1994;
    codeSegment_ = kCodeSegment;
    dataSegment_ = kDataSegments[table_];
  } else if (entryCs == dx.entryCs) {
    build_ = Build::Gog;
    codeSegment_ = dx.code;
    dataSegment_ = dx.data;
  } else {
    throw DataError("table " + std::to_string(table_ + 1) + ": a build of the program this game does not know");
  }
  const std::size_t header = std::size_t{rd16le(prg, mz::headerParagraphs)} * 16u;
  image_.assign(prg.begin() + static_cast<std::ptrdiff_t>(header), prg.end());
  image_.resize(image_.size() + 0x10000u, 0);
  // As DOS does on loading: every segment value the program carries gets the load segment added.
  const std::size_t relocations = rd16le(prg, mz::relocations), table0 = rd16le(prg, mz::relocationTable);
  for (std::size_t i = 0; i < relocations; ++i) {
    const std::size_t at = std::size_t{rd16le(prg, table0 + i * 4u + 2)} * 16u + rd16le(prg, table0 + i * 4u);
    if (at + 1 >= image_.size()) continue;
    const u16 v = static_cast<u16>((image_[at] | (image_[at + 1] << 8)) + kLoadSegment);
    image_[at] = static_cast<u8>(v);
    image_[at + 1] = static_cast<u8>(v >> 8);
  }
  auto segment = [&](u16 seg, std::vector<u8>& into) {
    const std::size_t from = std::size_t{seg} * 16u;
    if (from >= image_.size()) throw DataError("table program too short");
    const std::size_t n = std::min<std::size_t>(0x10000, image_.size() - from);
    std::copy_n(image_.begin() + static_cast<std::ptrdiff_t>(from), n, into.begin());
  };
  segment(codeSegment_, cs_);
  segment(dataSegment_, ds_);
}

u16 Program::data94(u16 a, u8& kind) const {
  if (table_ == 0) {
    // (the first of the kinds there is: a variable, then a field or a table's address, then a number)
    const auto& k = maps().kinds;
    const auto it = k.find(a);
    kind = it == k.end() ? u8{1} : (it->second & 1) ? u8{1} : (it->second & 2) ? u8{2} : u8{4};
    return a;
  }
  const auto& m = maps();
  const std::size_t t = static_cast<std::size_t>(table_ - 1);
  // as a place by itself, then as a table's address used with a register, then as a number
  if (auto it = m.data[t].find(a); it != m.data[t].end()) return kind = 1, it->second;
  if (auto it = m.indexed[t].find(a); it != m.indexed[t].end()) return kind = 2, it->second;
  if (auto it = m.value[t].find(a); it != m.value[t].end()) return kind = 4, it->second;
  lost("data", a, table_);
}

u16 Program::S(u16 segment) const {
  u16 seg94 = segment;
  if (table_ != 0) {
    const auto& m = maps().value[static_cast<std::size_t>(table_ - 1)];
    const auto it = m.find(segment);
    if (it == m.end()) lost("segment", segment, table_);
    seg94 = it->second;
  }
  if (build_ == Build::Dos1994) return static_cast<u16>(seg94 + kLoadSegment);
  const auto& dx = dxMaps().seg[static_cast<std::size_t>(table_)];
  const auto it = dx.find(seg94);
  if (it == dx.end()) lost("segment (Deluxe)", seg94, table_);
  return static_cast<u16>(it->second + kLoadSegment);
}

u16 Program::ns(u16 native1994) const {
  if (build_ == Build::Dos1994) return static_cast<u16>(native1994 + kLoadSegment);
  const auto& dx = dxMaps().seg[static_cast<std::size_t>(table_)];
  const auto it = dx.find(native1994);
  if (it == dx.end()) lost("segment (Deluxe)", native1994, table_);
  return static_cast<u16>(it->second + kLoadSegment);
}

bool Program::gogSegments(int table, u16 entryCs, u16& code, u16& shared, u16& frame, u16& data) {
  const DxMaps::Layout& l = dxMaps().layout[static_cast<std::size_t>(table & 3)];
  if (entryCs != l.entryCs || entryCs == kCodeSegment) return false;
  code = l.code, shared = l.shared, frame = l.frame, data = l.data;
  return true;
}

u16 Program::data(u16 a) const {
  u8 kind = 1;
  const u16 n = data94(a, kind);
  return nd(n, kind);
}
u16 Program::codeData(u16 a) const { return nc(codeData94(a)); }
u16 Program::F(u16 a) const { return nf(code94(a)); }

// The same address in this build. A small number is a field's offset in a record (a record is
// the same in every build), not a place.
u16 Program::nd(u16 a, u8 kind) const {
  if (build_ == Build::Dos1994) return a;
  const std::size_t t = static_cast<std::size_t>(table_);
  const DxMaps& dx = dxMaps();
  const auto& m = kind == 1 ? dx.data[t] : kind == 2 ? dx.indexed[t] : dx.value[t];
  if (auto it = m.find(a); it != m.end()) return it->second;
  if (a < 0x100 && kind != 1) return a;  // a field's offset in a record, or a small number: the same in every build
  if (kind == 4) lost("number (Deluxe)", a, table_);
  // a place between the ones the line-up names (an element of an array, a byte of a record): it
  // moved as they did, by the last shift at or before it
  i16 shift = 0;
  for (const auto& [from, by] : dx.shifts[t]) {
    if (from > a) break;
    shift = by;
  }
  return static_cast<u16>(a + shift);
}

u16 Program::nc(u16 a) const {
  if (build_ == Build::Dos1994) return a;
  const auto& m = dxMaps().codeData[static_cast<std::size_t>(table_)];
  if (auto it = m.find(a); it != m.end()) return it->second;
  if (a < 0x100) return a;
  // a variable the line-up did not name sits inside code that did line up: it moved with that run
  for (const auto& run : dxMaps().code[static_cast<std::size_t>(table_)])
    if (a >= run.first && a <= run.last) return static_cast<u16>(run.to + (a - run.first));
  if (auto it = dxMaps().value[static_cast<std::size_t>(table_)].find(a); it != dxMaps().value[static_cast<std::size_t>(table_)].end()) return it->second;
  lost("code variable (Deluxe)", a, table_);
}

u16 Program::nf(u16 a) const {
  if (build_ == Build::Dos1994) return a;
  const std::size_t t = static_cast<std::size_t>(table_);
  for (const auto& run : dxMaps().code[t])
    if (a >= run.first && a <= run.last) return static_cast<u16>(run.to + (a - run.first));
  if (auto it = dxMaps().target[t].find(a); it != dxMaps().target[t].end()) return it->second;
  // one kept as a pointer, which an instruction that lines up carries as a number
  if (auto it = dxMaps().data[t].find(a); it != dxMaps().data[t].end()) return it->second;
  lost("routine (Deluxe)", a, table_);
}

u16 Program::codeData94(u16 a) const {
  if (table_ == 0) return a;
  const auto& m = maps().codeData[static_cast<std::size_t>(table_ - 1)];
  if (auto it = m.find(a); it != m.end()) return it->second;
  const auto& values = maps().value[static_cast<std::size_t>(table_ - 1)];
  if (auto it = values.find(a); it != values.end()) return it->second;
  lost("code variable", a, table_);
}

u16 Program::code94(u16 a) const {
  if (table_ == 0) return a;
  for (const auto& run : maps().code[static_cast<std::size_t>(table_ - 1)])
    if (a >= run.first && a <= run.last) return static_cast<u16>(run.to + (a - run.first));
  // not among the instructions that line up: one of the table's own routines, which the
  // engine calls or jumps to from an instruction that does
  const auto& targets = maps().target[static_cast<std::size_t>(table_ - 1)];
  if (auto it = targets.find(a); it != targets.end()) return it->second;
  // or one kept as a pointer, which an instruction that lines up carries as a number
  const auto& values = maps().value[static_cast<std::size_t>(table_ - 1)];
  if (auto it = values.find(a); it != values.end()) return it->second;
  lost("routine", a, table_);
}

bool Program::has(u16 a) const {
  if (table_ == 0) return true;
  const std::size_t t = static_cast<std::size_t>(table_ - 1);
  for (const auto& run : maps().code[t])
    if (a >= run.first && a <= run.last) return true;
  return maps().target[t].contains(a) || maps().value[t].contains(a);
}

u16 Program::partyLandData(u16 native) const {
  if (table_ == 0) return native;
  const auto& m = maps();
  const std::size_t t = static_cast<std::size_t>(table_ - 1);
  for (const auto& [a, b] : m.data[t])
    if (b == native) return a;
  return kNone;
}

void Program::bind(u16 a, std::function<void()> fn) { routines_[F(a)] = std::move(fn); names_[F(a)] = a; }

void Program::call(u16 native) {
  const auto it = routines_.find(native);
  if (it == routines_.end()) {
    char b[80];
    std::snprintf(b, sizeof b, "table %d: the routine at %04x is not written yet", table_ + 1, native);
    throw DataError(b);
  }
  called_.insert(native);
  if (debugWatch < 0) return it->second();
  const u8 before = ds_[static_cast<std::size_t>(debugWatch)];
  it->second();
  if (ds_[static_cast<std::size_t>(debugWatch)] != before)
    std::fprintf(stderr, "[ours] %04x changed from %02x to %02x in the routine at %04x\n", static_cast<unsigned>(debugWatch), before,
                 ds_[static_cast<std::size_t>(debugWatch)], native);
}

std::vector<u16> Program::neverCalled() const {
  std::vector<u16> never;
  for (const auto& [at, fn] : routines_)
    if (!called_.contains(at)) never.push_back(at);
  std::sort(never.begin(), never.end());
  return never;
}

}  // namespace encore
