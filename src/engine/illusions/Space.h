#pragma once
// Pinball Illusions' memory, as its program sees it: one flat address space, and every address in this engine an offset from the
// program's image base (so the main program is 0 to 0x46480 and a table's program T00n.BPC is at 0x822000). The routines of the
// original are written again as functions over this (docs/illusions.md, "The rewrite"); a function names the address it
// comes from, and the referee compares the memory it leaves with the original's, byte for byte.
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

#include "core/Types.h"

namespace encore::illusions {

/// The processor's registers a routine takes and leaves, in the order of the x86 (eax, ecx, edx, ebx, esp, ebp, esi, edi) and the flags.
struct Regs {
  enum { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };
  u32 r[8]{};
  u32 flags = 2;
  u32& eax() { return r[EAX]; }
  u32& ecx() { return r[ECX]; }
  u32& edx() { return r[EDX]; }
  u32& ebx() { return r[EBX]; }
  u32& ebp() { return r[EBP]; }
  u32& esi() { return r[ESI]; }
  u32& edi() { return r[EDI]; }
};

/// The x86 flags a routine's callers branch on.
enum Flag : u32 { CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, OF = 0x800 };

/// The address space: `size` bytes from `base`. Reads and writes outside it are a mistake and throw. With `log` set, every byte written is
/// listed in it with the value it had (the referee uses that to see what a routine of ours has touched, and to put it back).
class Space {
 public:
  Space(u8* base, std::size_t size) : base_(base), size_(size) {}

  u8 b(u32 at) const { return base_[check(at, 1)]; }
  u16 w(u32 at) const { u16 v; std::memcpy(&v, base_ + check(at, 2), 2); return v; }
  u32 d(u32 at) const { u32 v; std::memcpy(&v, base_ + check(at, 4), 4); return v; }
  i8 sb(u32 at) const { return static_cast<i8>(b(at)); }
  i16 sw(u32 at) const { return static_cast<i16>(w(at)); }
  i32 sd(u32 at) const { return static_cast<i32>(d(at)); }

  void setB(u32 at, u8 v) { note(at, 1); base_[check(at, 1)] = v; }
  void setW(u32 at, u16 v) { note(at, 2); std::memcpy(base_ + check(at, 2), &v, 2); }
  void setD(u32 at, u32 v) { note(at, 4); std::memcpy(base_ + check(at, 4), &v, 4); }

  std::vector<std::pair<u32, u8>>* log = nullptr;

 private:
  std::size_t check(u32 at, std::size_t n) const {
    if (at + n > size_ || at + n < at) throw std::out_of_range("illusions: address outside the space");
    return at;
  }
  void note(u32 at, int n) { if (log && at + static_cast<u32>(n) <= size_) for (int i = 0; i < n; i++) log->push_back({at + static_cast<u32>(i), base_[at + static_cast<u32>(i)]}); }
  u8* base_;
  std::size_t size_;
};

}  // namespace encore::illusions
