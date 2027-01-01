#pragma once
// Pinball Illusions' memory, as its program sees it: one flat address space, and every address in this engine an offset from the
// program's image base (so the main program is 0 to 0x46480 and a table's program T00n.BPC is at 0x822000). The routines of the
// original are written again as functions over this (docs/illusions.md, "The rewrite"); a function names the address it
// comes from, and the referee compares the memory it leaves with the original's, byte for byte.
#include <cstddef>
#include <functional>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <map>
#include <utility>
#include <vector>

#include "core/Types.h"

namespace encore::illusions {

/// Where the program's image starts in the machine's linear memory; the video memory (64 KB at 0xa0000) is below it.
constexpr u32 kImageBase = 0x100000;
constexpr u32 kVideoBase = 0xa0000, kVideoEnd = 0xb0000;

/// The processor's registers a routine takes and leaves, in the order of the x86 (eax, ecx, edx, ebx, esp, ebp, esi, edi) and the flags.
struct Regs {
  enum { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };
  u32 r[8]{};
  u32 flags = 2;
  u32 esSel = 0;  ///< the selector in es, for the extender's services that read or give one (an interrupt handler's)
  u32 esBase = 0, dsBase = 0, fsBase = 0, gsBase = 0;  ///< the segments' linear bases, for a routine that reaches through them
  u32& eax() { return r[EAX]; }
  u32& ecx() { return r[ECX]; }
  u32& edx() { return r[EDX]; }
  u32& ebx() { return r[EBX]; }
  u32& ebp() { return r[EBP]; }
  u32& esi() { return r[ESI]; }
  u32& edi() { return r[EDI]; }
  /// The low 16 bits of a register (a `mov ax, ...`): the rest is kept.
  void setLow16(int reg, u32 v) { r[reg] = (r[reg] & 0xffff0000u) | (v & 0xffffu); }
  void setLow8(int reg, u32 v) { r[reg] = (r[reg] & 0xffffff00u) | (v & 0xffu); }
  /// The flags after a logical instruction (and, or, xor, test) on a result of `bits` bits: carry and overflow clear.
  void logicFlags(u32 result, int bits = 32) {
    const u32 mask = bits == 32 ? 0xffffffffu : (1u << bits) - 1;
    result &= mask;
    u32 f = flags & ~0x8c5u;
    if (result == 0) f |= 0x40;
    if (result >> (bits - 1) & 1) f |= 0x80;
    int ones = 0;
    for (int i = 0; i < 8; i++) ones += result >> i & 1;
    if ((ones & 1) == 0) f |= 4;
    flags = f;
  }
};

/// The x86 flags a routine's callers branch on.
enum Flag : u32 { CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, OF = 0x800 };

/// The address space: `size` bytes from `base`. Reads and writes outside it are a mistake and throw. With `log` set, every byte written is
/// listed in it with the value it had (the referee uses that to see what a routine of ours has touched, and to put it back).
class Space {
 public:
  /// Where each ball (the object's address) was when the last frame drew it: the frame draws the balls before it moves them, so the picture is a step behind
  /// the object's place (IllusionsGame::drawHdSprites).
  std::map<u32, std::pair<int, int>> ballDrawn;

  Space(u8* base, std::size_t size) : base_(base), size_(size) {}

  u8 b(u32 at) const { reads(at, 1); return base_[check(at, 1)]; }
  u16 w(u32 at) const { reads(at, 2); u16 v; std::memcpy(&v, base_ + check(at, 2), 2); return v; }
  u32 d(u32 at) const { reads(at, 4); u32 v; std::memcpy(&v, base_ + check(at, 4), 4); return v; }
  i8 sb(u32 at) const { return static_cast<i8>(b(at)); }
  i16 sw(u32 at) const { return static_cast<i16>(w(at)); }
  i32 sd(u32 at) const { return static_cast<i32>(d(at)); }

  void setB(u32 at, u8 v) { writes(at, 1); note(at, 1); base_[check(at, 1)] = v; }
  void setW(u32 at, u16 v) { writes(at, 2); note(at, 2); std::memcpy(base_ + check(at, 2), &v, 2); }
  void setD(u32 at, u32 v) { writes(at, 4); note(at, 4); std::memcpy(base_ + check(at, 4), &v, 4); }

  std::vector<std::pair<u32, u8>>* log = nullptr;

  /// Calls the routine at `entry` (an offset from the image base) with these registers: ours if it has been written again, else the original's,
  /// which the referee runs (`host`; the finished engine has none, because by then every routine is ours). Returns what it leaves in `regs`.
  void call(u32 entry, Regs& regs);
  std::function<void(u32, Regs&)> host;
  /// A development aid: asked before every call (the native start-up stops at an entry with it).
  std::function<void(u32)> beforeCall;
  /// The DOS extender's services (int 92h, 93h and 94h: memory, selectors, files of the library), with the registers the program gives them (strings are
  /// offsets of the program's memory); what they leave comes back in `regs`, and the carry in its flags.
  std::function<void(u8, Regs&)> interrupt;
  /// The selector a segment register holds now (0 es, 1 cs, 2 ss, 3 ds, 4 fs, 5 gs), for the words of the program's memory that keep them.
  std::function<u32(int)> segmentSelector;

  /// Segments and the video card, for the routines that draw. A selector the program keeps (a word in its data) gives a linear base; a linear
  /// address is the image's (from kImageBase) or the video memory's, which the card sees through its registers (the map mask).
  std::function<u32(u16)> selector;
  std::function<void(u32, u8)> videoWrite;
  std::function<u8(u32)> videoRead;
  u64 kicks = 0;  ///< the bumpers' kicks that threw a ball (for the hands)
  std::function<void(u16, u32)> portOut;
  std::function<u32(u16)> portIn;
  u32 base(u16 sel) const { if (!selector) throw std::runtime_error("illusions: no segments"); return selector(sel); }
  u8 lb(u32 linear) const {
    if (linear >= kVideoBase && linear < kVideoEnd) return videoRead ? videoRead(linear - kVideoBase) : 0;
    return b(linear - kImageBase);
  }
  void setLB(u32 linear, u8 v) {
    if (linear >= kVideoBase && linear < kVideoEnd) { if (videoWrite) videoWrite(linear - kVideoBase, v); return; }
    setB(linear - kImageBase, v);
  }

  /// A development aid (tools/oracle/illusions-native, ENCORE_TOUCH): which bytes the engine reads before it has written them, so that
  /// what a start-up must provide is known. 0 untouched, 1 read first, 2 written first.
  std::vector<u8> touched;
  void trackTouches() { touched.assign(size_, 0); }

 private:
  void reads(u32 at, u32 n) const {
    if (touched.empty() || at + n > size_) return;
    for (u32 i = 0; i < n; i++) if (!touched[at + i]) const_cast<u8&>(touched[at + i]) = 1;
  }
  void writes(u32 at, u32 n) {
    if (touched.empty() || at + n > size_) return;
    for (u32 i = 0; i < n; i++) if (!touched[at + i]) touched[at + i] = 2;
  }
  std::size_t check(u32 at, std::size_t n) const {
    if (at + n > size_ || at + n < at) throw std::out_of_range("illusions: address outside the space");
    return at;
  }
  void note(u32 at, int n) { if (log && at + static_cast<u32>(n) <= size_) for (int i = 0; i < n; i++) log->push_back({at + static_cast<u32>(i), base_[at + static_cast<u32>(i)]}); }
  u8* base_;
  std::size_t size_;
};

}  // namespace encore::illusions
