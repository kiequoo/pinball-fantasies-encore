// The ball and the things that move with it: Pinball Illusions' routines of the main program (ILLUSION.386), written again.
// Each function says the address it comes from (an offset from the image base, as in re/illusions listings).
#include "engine/illusions/Routines.h"

namespace encore::illusions {
namespace {

// 16482: adds up a list: for each of ecx entries four bytes apart from [ebx+2], al gains the byte and ax two more
// (the width of a run and its edges); leaves the sum in ax, ebx past the list and ecx at nought.
void sumRuns(Space& m, Regs& r) {
  u32 ax = r.eax() & 0xffff;
  while (r.ecx() != 0) {
    u32 al = (ax & 0xff) + m.b(r.ebx() + 2);
    u32 ah = ((ax >> 8) & 0xff) + (al >> 8);  // adc ah, 0
    ax = ((ah & 0xff) << 8) | (al & 0xff);
    ax = (ax + 2) & 0xffff;
    r.ebx() += 4;
    r.ecx()--;
  }
  r.eax() = (r.eax() & 0xffff0000) | ax;
}

// What 12864 and the second half of 1237c share: the ball (x in ax, y in dx) against a one-bit-a-pixel bitmap at esi whose rows are `pitch`
// bytes apart: it takes 17 rows of 32 bits from the bitmap, ands each with that row of the ball's shape (the 17 dwords at 12bdc),
// shifts them to their place, and keeps each row's result, byte-swapped, at 25fc9 + 4 a row, and the or of them all at 12819.
void ballAgainstRows(Space& m, Regs& r, u32 pitch) {
  const u32 y = r.edx() & 0xffff;
  const u16 x7 = static_cast<u16>(r.eax() - 7);
  r.setLow16(Regs::ECX, x7);
  r.setLow16(Regs::EBX, pitch);
  const u32 product = y * pitch;
  const u8 shift = static_cast<u8>(8 - (x7 & 7));
  r.setLow16(Regs::ECX, shift);
  const u16 column = static_cast<u16>(static_cast<i16>(x7) >> 3);
  r.setLow16(Regs::EDX, column);
  r.eax() = static_cast<u16>(static_cast<u16>(product) + column);
  r.esi() += r.eax();
  m.setD(0x12819, 0);
  u32 any = 0;
  for (u32 k = 0; k < 17; k++) {
    const u32 row = r.esi() + pitch * k;
    u32 eax = m.d(0x12bdc + 4 * k) << shift;
    const u16 hi = m.w(row), lo = m.w(row + 2);
    r.ebx() = static_cast<u32>(static_cast<u16>(hi << 8 | hi >> 8)) << 16 | static_cast<u16>(lo << 8 | lo >> 8);
    eax &= r.ebx();
    eax >>= shift;
    any = m.d(0x12819) | eax;
    m.setD(0x12819, any);
    eax = (eax >> 24) | (eax >> 8 & 0xff00) | (eax << 8 & 0xff0000) | (eax << 24);  // byte-swapped
    m.setD(0x25fc9 + 4 * k, eax);
    r.eax() = eax;
  }
}

// 12864: the ball against the table's own bitmap (the object's [+0x54] holds it; 42 bytes a row, 336 pixels).
void ballAgainstBitmap(Space& m, Regs& r) { ballAgainstRows(m, r, 0x2a); }

// 29a5a: an object that has left the playfield is put back at the top (its place kept within its screen's range) and made ready again.
void ballBackToStart(Space& m, Regs& r);
// 2c467: the object takes the six dwords the world keeps at +0x28be as its own at +0x50, and is marked changed.
void objectTakesWorldSix(Space& m, Regs& r) {
  const u32 world = m.d(0x14);
  r.esi() = world;
  const u32 object = m.d(0x10);
  r.ebp() = object;
  u32 v = 0;
  for (u32 i = 0; i < 6; i++) { v = m.d(world + 0x28be + 4 * i); m.setD(object + 0x50 + 4 * i, v); }
  r.edi() = v;
  m.setB(object + 8, 0xff);
}
void ballBackToStart(Space& m, Regs& r) {
  const u32 o = m.d(0x10);
  r.esi() = o;
  m.setW(o + 0x12, static_cast<u16>((m.w(o + 0x12) & 7) + 0x11c));
  u32 edi = static_cast<u32>(m.w(o + 0x12)) << 10;
  m.setD(o + 0x1e, edi);
  m.setW(o + 0x14, static_cast<u16>((m.w(o + 0x14) & 7) + 0x1fe));
  edi = (edi & 0xffff0000u) | m.w(o + 0x14);
  edi <<= 10;
  m.setD(0x20, edi);
  m.setD(o + 0x22, edi);
  r.edi() = edi;
  m.setD(o + 0xe, (m.d(o + 0xe) & 0x00ff00ffu) + 0x02000200u);
  m.setB(o + 1, 0);
  objectTakesWorldSix(m, r);
}

// 1237c: does the ball (the object at [0x10]) meet anything: whatever lies in the table's regions (a list of 0x1f7-byte records at
// the world's +0x28fe, each with a rectangle, a layer to match and a small bitmap of its own), or else the table's own bitmap.
// Zero flag set: it does. (A ball below the table's lower end is put back at the start.)
void ballMeets(Space& m, Regs& r) {
  const u32 object = m.d(0x10), world = m.d(0x14);
  r.ebx() = object;
  r.esi() = world;
  u16 ax = m.w(object + 0x12);
  if (static_cast<i16>(ax) < 0) ax = 0;
  u16 dx = m.w(object + 0x14);
  if (static_cast<i16>(dx) < 0) dx = 0;
  ax = static_cast<u16>(ax + m.w(world + 0xd4a));
  dx = static_cast<u16>(dx + m.w(world + 0xd4c));
  r.setLow16(Regs::EAX, ax);
  r.setLow16(Regs::EDX, dx);
  auto finish = [&](bool hit) {
    if (hit) { r.eax() = 0; r.flags = (r.flags & ~0x8c5u) | 0x44; }
    else { r.setLow8(Regs::EAX, (r.eax() & 0xff) | 1); r.logicFlags(r.eax() & 0xff, 8); }
  };
  if (static_cast<i16>(dx) > 0x258) {  // 12858
    m.setB(object + 9, 0xff);
    ballBackToStart(m, r);
    finish(false);
    return;
  }
  u32 edi = m.d(world + 0x28fe);
  for (;; edi += 0x1f7) {
    if (m.b(edi) == 0) {  // 1281d: no region has it: the table's own bitmap
      r.esi() = m.d(m.d(0x10) + 0x54);
      ballAgainstBitmap(m, r);
      m.setD(0x18, 0x12844);
      finish(m.d(0x12819) != 0);
      return;
    }
    const i32 which = m.sw(edi + 0x1a);
    const u32 rect = which < 0 ? edi + which * 8 + 0x1f2 : edi + which * 8 + 0xf2;
    r.esi() = rect;
    if (static_cast<i16>(ax) < m.sw(rect) || static_cast<i16>(dx) < m.sw(rect + 2) || static_cast<i16>(ax) > m.sw(rect + 4) ||
        static_cast<i16>(dx) > m.sw(rect + 6))
      continue;
    m.setB(edi + 0x1f6, 0xff);
    if (m.d(object + 0x54) != m.d(edi + 0x1c)) continue;
    m.setW(0x12815, ax);
    m.setW(0x12817, dx);
    i32 ebx = which;
    u16 frame = static_cast<u16>(static_cast<u16>(ebx) + m.w(edi + 6));
    if (static_cast<i16>(frame) < 0) frame = static_cast<u16>(frame + 0x78);
    if (static_cast<i16>(frame) >= 0x78) frame = static_cast<u16>(frame - 0x78);
    if (ebx < 0) ebx = -ebx - 1;
    const u32 bitmap = (static_cast<u32>(m.w(edi + static_cast<u32>(ebx) * 2 + 0xb0)) << 4) + m.d(edi + 0x28);
    u16 x = static_cast<u16>(m.w(0x12815) - m.w(edi + 2)), y = static_cast<u16>(m.w(0x12817) - m.w(edi + 4));
    const u32 offsets = 0x14e4e + static_cast<u32>(frame) * 4;
    u32 low = (x & 0xff) + m.b(offsets);
    x = static_cast<u16>(((x >> 8) + (low >> 8)) << 8 | (low & 0xff));
    low = (y & 0xff) + m.b(offsets + 1);
    y = static_cast<u16>(((y >> 8) + (low >> 8)) << 8 | (low & 0xff));
    x = static_cast<u16>(x + 0x20);
    y = static_cast<u16>(y + 0x20);
    r.esi() = bitmap;
    r.setLow16(Regs::EAX, x);
    r.setLow16(Regs::EDX, y);
    ballAgainstRows(m, r, 0x10);
    m.setD(0x18, 0x12844);
    finish(m.d(0x12819) != 0);
    return;
  }
}

}  // namespace

void addBallRoutines(std::vector<Routine>& into) {
  into.push_back({0x1237c, "ballMeets", ballMeets, (1u << Regs::EAX) | kFlagsOut, 0, 333});
  into.push_back({0x29a5a, "ballBackToStart", ballBackToStart, 0xff & ~(1u << Regs::ESP), 0, 36});
  into.push_back({0x2c467, "objectTakesWorldSix", objectTakesWorldSix, 0xff & ~(1u << Regs::ESP), 0, 16});
  into.push_back({0x12864, "ballAgainstBitmap", ballAgainstBitmap, 0xff & ~(1u << Regs::ESP), 0, 255});
  into.push_back({0x16482, "sumRuns", sumRuns, (1u << Regs::EAX) | (1u << Regs::EBX) | (1u << Regs::ECX), 0, 324});
}

}  // namespace encore::illusions
