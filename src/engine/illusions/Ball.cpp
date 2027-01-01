// The ball and the things that move with it: Pinball Illusions' routines of the main program (ILLUSION.386), written again.
// Each function says the address it comes from (an offset from the image base, as in re/illusions listings).
#include "engine/illusions/Decimal.h"
#include "engine/illusions/Routines.h"

#include <stdexcept>
#include <vector>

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


// ---------------------------------------------------------------------------------------------------------------------------------
// 10540: one step of an object (the ball) against what it meets. When 1237c says it meets something, the 17 rows of the picture that
// 12864 left at 25fc9 are read as a pattern of contacts: each row's bits add weights to a total ([0x34]), counts ([0x24] [0x28] [0x2c]
// [0x30]), a set of kinds ([0x38]) and the last contact's number ([0x3c]); from them comes the direction the surface faces, the object's
// place is moved out of it, and the contact's kind (a number to 0x1f) picks the routine that acts on it.
// The virtual registers of the original (the low dwords of the data) are kept where it keeps them, so that the memory stays the same.
// ---------------------------------------------------------------------------------------------------------------------------------
struct Step {
  Space& m;
  Regs& r;
  u32 V(u32 o) const { return m.d(o); }
  void S(u32 o, u32 v) { m.setD(o, v); }
  void SW(u32 o, u32 v) { m.setD(o, (m.d(o) & 0xffff0000u) | (v & 0xffff)); }
  void SB(u32 o, u32 v) { m.setD(o, (m.d(o) & 0xffffff00u) | (v & 0xff)); }
  void addW(u32 o, u32 v) { SW(o, m.w(o) + v); }
  u32 be32(u32 at) const { return u32{m.b(at)} << 24 | u32{m.b(at + 1)} << 16 | u32{m.b(at + 2)} << 8 | m.b(at + 3); }
  u32 be16(u32 at) const { return u32{m.b(at)} << 8 | m.b(at + 1); }
  // A contact: weight, the counts it raises (1: [0x24], 2: [0x28], 4: [0x2c], 8: [0x30]), the kind's bit, the contact's number.
  void event(u32 k, u32 counts, u32 bit, u32 id) {
    if (k) addW(0x34, k);
    if (counts & 1) addW(0x24, 1);
    if (counts & 2) addW(0x28, 1);
    if (counts & 4) addW(0x2c, 1);
    if (counts & 8) addW(0x30, 1);
    S(0x38, V(0x38) | 1u << bit);
    S(0x3c, id);
  }
  // The pattern rows' bytes: a row of 32 bits, then its two halves.
  bool dwordPair(u32 k1, u32 c1, u32 b1, u32 id1, u32 k2, u32 c2, u32 b2, u32 id2) {
    const u32 at = V(0);
    u32 ebx = be32(at);
    S(0x20, ebx);
    S(0, at + 4);
    if (ebx == 0) return false;
    const u32 carry = ebx & 1;
    ebx >>= 1;
    S(0x20, ebx);
    if (carry) event(k1, c1, b1, id1);
    if ((V(0x20) & 0xffff) != 0) event(k2, c2, b2, id2);
    return true;
  }
  // 16-bit pair of bytes of the rows: a negative one is one contact, a non-zero low byte another.
  void wordPair(u32 neg, u32 negCounts, u32 negBit, u32 negId, u32 k2, u32 c2, u32 b2, u32 id2, u32 at) {
    const u32 bx = be16(at);
    SW(0x20, bx);
    if (bx == 0) return;
    if (bx & 0x8000) event(neg, negCounts, negBit, negId);
    if ((V(0x20) & 0xff) != 0) event(k2, c2, b2, id2);
  }
  void byteEvent(u32 at, u32 k, u32 c, u32 b, u32 id) {
    SB(0x20, m.b(at));
    if (m.b(at) != 0) event(k, c, b, id);
  }
  // The first and the last row's lookups (two tables of the program's, 10594 and 10674).
  void tableRow(u32 table, u32 bx, u32 which) {
    const u32 idx = bx;
    SW(0x34, m.w(0x34) + m.w(table + idx * 2));
    if (which == 0) {
      SB(0x30, V(0x30) + m.b(table + idx + 0x40));
      SB(0x3c, m.b(table + idx + 0x60));
      SB(0x28, V(0x28) + m.b(table + idx + 0x80));
      SB(0x38, V(0x38) | m.b(table + idx + 0xa0));
      SB(0x24, V(0x24) + m.b(table + idx + 0xc0));
    } else {
      SB(0x28, V(0x28) + m.b(table + idx + 0x40));
      SB(0x3c, m.b(table + idx + 0x60));
      SB(0x30, V(0x30) + m.b(table + idx + 0x80));
      SB(0x38, V(0x38) | m.b(table + idx + 0xa0));
      SB(0x2c, V(0x2c) + m.b(table + idx + 0xc0));
    }
  }

  void flagsFor(u32 v) { r.logicFlags(v); }

  void run() {
    const u32 object = V(0x10);
    r.esi() = object;
    m.setW(object + 0x32, 0);
    m.setB(object + 4, 0);
    m.setB(object + 5, 0);
    ballMeets(m, r);
    const bool hit = (r.flags & ZF) != 0;
    if (!hit) {  // 1055b
      S(0x20, 0xffffffffu);
      r.esi() = 0xffffffffu;
      flagsFor(r.esi());
      return;
    }
    const u32 kinds = V(0x18);  // 1056e
    if (m.d(kinds + 2) >> 5 & 1) {  // 10581
      S(0x20, 0xffffffffu);
      r.ebp() = 0xffffffffu;
      flagsFor(r.ebp());
      return;
    }
    // 10754: read the pattern
    S(0, 0x25fc9);
    for (u32 o : {0x24u, 0x28u, 0x2cu, 0x30u, 0x34u, 0x38u, 0x3cu}) S(o, 0);
    {
      const u32 at = V(0);
      const u32 ebx = be32(at);
      S(0x20, ebx);
      S(0, at + 4);
      if (ebx != 0) {
        S(4, 0x10594);
        const u32 bx = (ebx & 0xffff) >> 6;
        S(0x20, (ebx & 0xffff0000u) | bx);
        tableRow(0x10594, bx, 0);
      }
    }
    do {  // (each "block" below may leave the rest of its group)
      u32 at = V(0);
      u32 ebx = be32(at);
      S(0x20, ebx);
      S(0, at + 4);
      if (ebx != 0) {
        if (ebx >> 4 & 1) event(0x6a9, 1 | 2, 3, 0x25);
        if (V(0x20) >> 5 & 1) event(0x684, 1 | 2, 3, 0x24);
        if (V(0x20) >> 0xb & 1) event(0x57c, 8 | 1, 2, 0x1e);
        if (V(0x20) >> 0xc & 1) event(0x557, 8 | 1, 2, 0x1d);
      }
    } while (false);
    byteEvent(V(0) + 3, 0x6e2, 1 | 2, 3, 0x26);
    byteEvent(V(0) + 2, 0x51e, 8 | 1, 2, 0x1c);
    byteEvent(V(0) + 7, 0x71e, 1 | 2, 3, 0x27);
    byteEvent(V(0) + 6, 0x4e2, 8 | 1, 2, 0x1b);
    S(0, V(0) + 8);
    wordPair(0x4a9, 8 | 1, 2, 0x1a, 0x757, 1 | 2, 3, 0x28, V(0) + 2);
    {  // 10b6f
      const u32 at = V(0) + 6;
      S(0, at + 2);
      wordPair(0x484, 8 | 1, 2, 0x19, 0x77c, 1 | 2, 3, 0x29, at);
    }
    dwordPair(0x7b0, 1 | 2, 3, 0x2a, 0x450, 8 | 1, 2, 0x18);
    dwordPair(0x7d7, 1 | 2, 3, 0x2b, 0x429, 8 | 1, 2, 0x17);
    dwordPair(0, 2 | 4, 0, 0, 0x400, 8 | 1, 2, 0x16);
    dwordPair(0x29, 2 | 4, 0, 1, 0x3d7, 4 | 8, 1, 0x15);
    dwordPair(0x50, 2 | 4, 0, 2, 0x3b0, 4 | 8, 1, 0x14);
    wordPair(0x37c, 4 | 8, 1, 0x13, 0x84, 2 | 4, 0, 3, V(0) + 2);
    {  // 1100a
      const u32 at = V(0) + 6;
      S(0, at + 2);
      wordPair(0x357, 4 | 8, 1, 0x12, 0xa9, 2 | 4, 0, 4, at);
    }
    byteEvent(V(0) + 3, 0xe2, 2 | 4, 0, 5);
    byteEvent(V(0) + 2, 0x31e, 4 | 8, 1, 0x11);
    byteEvent(V(0) + 7, 0x11e, 2 | 4, 0, 6);
    byteEvent(V(0) + 6, 0x2e2, 4 | 8, 1, 0x10);
    {  // 111d9
      const u32 at = V(0) + 8;
      const u32 ebx = be32(at);
      S(0x20, ebx);
      S(0, at + 4);
      if (ebx != 0) {
        if (ebx >> 4 & 1) event(0x157, 2 | 4, 0, 7);
        if (V(0x20) >> 5 & 1) event(0x17c, 2 | 4, 0, 8);
        if (V(0x20) >> 0xb & 1) event(0x284, 4 | 8, 1, 0xe);
        if (V(0x20) >> 0xc & 1) event(0x2a9, 4 | 8, 1, 0xf);
      }
    }
    {  // 1130f
      const u32 ebx = be32(V(0));
      S(0x20, ebx);
      if (ebx != 0) {
        S(4, 0x10674);
        const u32 bx = (ebx & 0xffff) >> 6;
        S(0x20, (ebx & 0xffff0000u) | bx);
        tableRow(0x10674, bx, 1);
      }
    }
    {  // 113c9
      const u32 kind = V(0x38) & 0xff;
      if (kind == 0xb || kind == 9 || kind == 0xd) {
        const u32 esi = V(0x2c);
        const u32 edi = (esi << 11) | (esi >> 21);  // rol 16 then ror 5
        S(0x20, edi);
        S(0x34, V(0x34) + edi);
      }
    }
    // 113f8: the averages, and the direction of the surface from the weight
    addW(0x28, V(0x24));
    addW(0x2c, V(0x28));
    u32 bx = ((V(0x30) & 0xffff) + (V(0x2c) & 0xffff)) & 0xffff;
    bx >>= 1;
    SW(0x30, bx);
    const u32 ecx = V(0x10);
    m.setW(ecx + 0xc, static_cast<u16>(bx));
    u32 esi = V(0x34);
    if (bx == 0 || esi / bx > 0xffff) throw std::runtime_error("illusions: division overflow at 11441");
    const u32 quotient = esi / bx, remainder = esi % bx;
    esi = remainder << 16 | quotient;
    esi = (esi & 0xffff0000u) | ((esi & 0xffff) & 0x7ff);
    S(0x34, esi);
    m.setW(ecx + 0x28, static_cast<u16>(esi));
    const u32 edx = 0x168c9;
    S(0, edx);
    const u32 contact = static_cast<u32>(static_cast<i32>(static_cast<i16>(V(0x3c) & 0xffff)));
    u32 bp = m.w(edx + contact * 4);
    SW(0x20, bp);
    u32 b = m.w(edx + contact * 4 + 2);
    bp = (bp + m.w(ecx + 0x12)) & 0xffff;
    b = (b + m.w(ecx + 0x14)) & 0xffff;
    SW(0x24, b);
    const u32 world = V(0x14);
    bp = (bp + m.w(world + 0xd4a)) & 0xffff;
    SW(0x20, bp);
    m.setW(ecx + 0x2e, static_cast<u16>(bp));
    bool outside = false;
    if (bp & 0x8000) {  // 114ae (not run in the tests)
      b = (b + m.w(world + 0xd4c)) & 0xffff;
      SW(0x24, b);
      m.setW(ecx + 0x30, static_cast<u16>(b));
      S(0x28, 0);
      outside = true;
    } else {
      b = (V(0x24) & 0xffff);
      b = (b + m.w(world + 0xd4c)) & 0xffff;
      SW(0x24, b);
      m.setW(V(0x10) + 0x30, static_cast<u16>(b));
      if (b & 0x8000) { S(0x28, 0); outside = true; }
      else if (b >= 0x258) { S(0x28, 0); outside = true; }
    }
    if (!outside) {
      // 11524: the surface's direction from the angle found, by the object's own table (at its +0x50)
      const u32 table = m.d(V(0x10) + 0x50);
      S(8, table);
      S(0x28, 0x54);
      const u32 step = 0x54;
      u32 v = V(0x20) & 0xffff;
      const i32 row = static_cast<i32>(static_cast<i16>(V(0x24) & 0xffff));
      u32 pick;
      if (v < step) pick = 0;
      else {
        v -= step;
        S(0x20, (V(0x20) & 0xffff0000u) | v);
        if (v < step) pick = 2;
        else {
          v -= step;
          S(0x20, (V(0x20) & 0xffff0000u) | v);
          if (v < step) pick = 4;
          else {
            v -= step;
            S(0x20, (V(0x20) & 0xffff0000u) | v);
            pick = 6;
          }
        }
      }
      const u32 hi = m.b(table + static_cast<u32>(row) * 8 + pick), lo = m.b(table + static_cast<u32>(row) * 8 + pick + 1);
      S(0x28, hi << 8 | lo);
      u32 list = V(8) + V(0x28) * 2 + 0x12c0;
      S(8, list);
      for (;;) {
        list = V(8);
        if ((V(0x20) & 0xff) == m.b(list)) break;
        S(8, list + 2);
      }
      S(0x28, m.b(V(8) + 1));
    }
    // 11668
    const u32 obj = V(0x10);
    m.setW(obj + 0x32, static_cast<u16>(V(0x28)));
    u32 ebp = (V(0x34) & 0xffff) * 0x580 + 0x8000;
    ebp = ebp << 16 | ebp >> 16;
    S(0x34, ebp);
    const u32 sel = static_cast<u32>(static_cast<i32>(static_cast<i16>(ebp & 0xffff)));
    const u32 pointer = V(0);
    u32 dx = m.w(pointer + sel * 4);
    u32 ax = m.w(pointer + sel * 4 + 2);
    dx = (dx + m.w(obj + 0x12)) & 0xffff;
    SW(0x20, dx);
    ax = (ax + m.w(obj + 0x14)) & 0xffff;
    SW(0x24, ax);
    m.setW(obj + 0x2a, static_cast<u16>(dx));
    m.setW(obj + 0x2c, static_cast<u16>(ax));
    // 116e3: which of the table's triggers the object is in
    S(0, m.d(world + 0x2902));
    for (;;) {
      const u32 trig = V(0);
      if (m.w(trig) & 0x8000) break;
      SB(0x3c, m.b(obj + 8));
      bool in = (V(0x3c) & 0xff) == m.b(trig + 0xc);
      if (in) {
        const u32 x = V(0x20) & 0xffff, y = V(0x24) & 0xffff;
        if (x < m.w(trig) || y < m.w(trig + 2) || x > m.w(trig + 4) || y > m.w(trig + 6)) in = false;
      }
      if (in) {
        SW(0x2c, m.w(obj + 0x28));
        const u32 z = m.w(obj + 0x28);
        if (z < m.w(trig + 8) || z > m.w(trig + 0xa)) in = false;
      }
      if (in) {
        const u32 target = m.d(trig + 0xe);
        S(0, target);
        m.setW(target + 0x10, 0);
        break;
      }
      S(0, trig + 0x12);
    }
    // 11771: the kind of contact: what the object's sides are told, and the routine for it
    m.setD(V(0x10) + 0x1a, 0);
    S(0, 0xc33e);
    const i32 kindNo = static_cast<i16>(V(0x28) & 0xffff);
    const u32 rec = 0xc33e + static_cast<u32>(kindNo) * 8;
    const i32 w0 = m.sw(rec), w1 = m.sw(rec + 2), w2 = m.sw(rec + 4), w3 = m.sw(rec + 6);
    S(0x2c, static_cast<u32>(w0));
    S(0x30, static_cast<u32>(w1));
    S(0x34, static_cast<u32>(w2));
    S(0x38, static_cast<u32>(w3));
    const u32 o2 = V(0x10);
    m.setW(o2 + 0x34, static_cast<u16>(w0));
    m.setW(o2 + 0x36, static_cast<u16>(w1));
    m.setW(o2 + 0x38, static_cast<u16>(w2));
    m.setW(o2 + 0x3a, static_cast<u16>(w3));
    const u32 bxk = V(0x28) & 0xffff;
    if (bxk > 0x1f) {  // 11812
      u32 si = V(0x28) & 0xffff;
      si = (si - 0x20) & 0xffff;
      SW(0x28, si);
      m.setW(V(0x10) + 0x6c, static_cast<u16>(si));
      S(0x20, 0);
      r.ebp() = 0;
      flagsFor(0);
      return;
    }
    SW(0x2c, bxk);
    const u32 entry = 0x1183f + static_cast<u32>(m.sw(0x1183f + bxk * 2));
    SW(0x28, static_cast<u32>(m.sw(0x1183f + bxk * 2)));
    Regs call;
    call.eax() = static_cast<u32>(w1);
    call.edx() = (static_cast<u32>(w0) & 0xffff0000u) | bxk;
    call.ebx() = V(0x28);
    call.esi() = static_cast<u32>(w2);
    call.ebp() = static_cast<u32>(w3);
    call.edi() = static_cast<u32>(static_cast<i32>(static_cast<i16>(V(0x28) & 0xffff)));
    call.ecx() = entry;
    call.flags = r.flags;
    m.call(entry, call);
    r.esi() = 0;
    S(0x20, 0);
    flagsFor(0);
  }
};

void ballStep(Space& m, Regs& r) { Step{m, r}.run(); }


// ---------------------------------------------------------------------------------------------------------------------------------
// 12c20: the object's velocity for this step. The velocity (object +0xe, +0x10) is turned by the object's angle (+0x28) with the sine
// and cosine tables at 16d81 and 16981 (a fixed-point multiply), added to the camera's movement (world +0xd42), clamped, bounced off what
// 10540 found (its contact in +0x32, strength in [0x20]), and given back as velocity; at the end the object's speed is added to its
// position-like words (+0x1e, +0x22) when it moves fast (+0xc >= 6).
// ---------------------------------------------------------------------------------------------------------------------------------
struct Velocity {
  Space& m;
  Regs& r;
  u32 eax = 0, ebx = 0, ecx = 0, edx = 0, esi = 0, edi = 0, ebp = 0;
  u32 V(u32 o) const { return m.d(o); }
  void S(u32 o, u32 v) { m.setD(o, v); }
  void SW(u32 o, u32 v) { m.setD(o, (m.d(o) & 0xffff0000u) | (v & 0xffff)); }
  static u32 lo(u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); }
  static i32 sx(u32 x) { return static_cast<i16>(x & 0xffff); }
  static u32 rol(u32 x, int n) { return x << n | x >> (32 - n); }
  static u16 rol16(u32 x, int n) { x &= 0xffff; return static_cast<u16>(x << n | x >> (16 - n)); }
  // The stack is not part of the address space we keep (the original's pushes are the machine's), so what is pushed lives here, and the
  // routines of the original that are called get a stack pointer below it.
  std::vector<u32> stack;
  void push(u32 v) { stack.push_back(v); }
  u32 pop() { const u32 v = stack.back(); stack.pop_back(); return v; }
  void machineRegs(Regs& c) {
    c.eax() = eax; c.ecx() = ecx; c.edx() = edx; c.ebx() = ebx; c.ebp() = ebp; c.esi() = esi; c.edi() = edi;
    c.r[Regs::ESP] = r.r[Regs::ESP] - 4 * static_cast<u32>(stack.size()); c.flags = r.flags;
  }
  void callOriginal(u32 entry) {
    Regs c;
    machineRegs(c);
    m.call(entry, c);
    eax = c.eax(); ecx = c.ecx(); edx = c.edx(); ebx = c.ebx(); ebp = c.ebp(); esi = c.esi(); edi = c.edi(); r.flags = c.flags;
  }
  // a 32/16 signed division as `idiv`: dividend edx:eax, the result's quotient in ax and remainder in dx
  void idiv16(u32 divisor) {
    const i32 whole = static_cast<i32>((edx & 0xffff) << 16 | (eax & 0xffff));
    const i32 d = static_cast<i16>(divisor & 0xffff);
    if (d == 0) throw std::runtime_error("illusions: division by zero");
    const i32 q = whole / d, rem = whole % d;
    if (q > 32767 || q < -32768) throw std::runtime_error("illusions: division overflow");
    eax = lo(eax, static_cast<u32>(q));
    edx = lo(edx, static_cast<u32>(rem));
  }

  void run() {
    const u32 sinT = 0x16d81, cosT = 0x16981;
    S(0, sinT);
    S(4, cosT);
    const u32 obj = V(0x10);
    ecx = static_cast<u32>(sx(m.w(obj + 0xe)));
    edx = static_cast<u32>(sx(m.w(obj + 0x10)));
    const u32 world = V(0x14);
    esi = static_cast<u32>(sx(m.w(world + 0xd42)));
    S(0x28, esi);
    edi = static_cast<u32>(sx(m.w(world + 0xd44)));
    S(0x2c, edi);
    ecx = lo(ecx, ecx + esi);
    S(0x20, ecx);
    edx = lo(edx, edx + edi);
    S(0x24, edx);
    SW(0x30, 0xf001);
    ebp = V(0x30);
    SW(0x34, 0xfff);
    // clamp x to the limits
    if (sx(ecx) > sx(ebp)) {
      esi = V(0x34);
      edi = V(0x20);
      if (!(sx(edi) < sx(esi))) { edi = lo(edi, esi); S(0x20, edi); }
    } else {
      ecx = lo(ecx, ebp);
      S(0x20, ecx);
    }
    esi = V(0x30);
    edi = V(0x24);
    if (sx(edi) > sx(esi)) {
      esi = V(0x34);
      edi = V(0x24);
      if (!(sx(edi) < sx(esi))) { edi = lo(edi, esi); S(0x24, edi); }
    } else {
      edi = lo(edi, esi);
      S(0x24, edi);
    }
    esi = V(0x20);
    SW(0x28, esi);
    ebp = V(0x24);
    SW(0x2c, ebp);
    ecx = V(0x30);
    ecx = lo(ecx, 0x800);
    edx = V(0x10);
    ecx = lo(ecx, ecx - m.w(edx + 0x28));
    ecx = lo(ecx, ecx & 0x7ff);
    S(0x30, ecx);
    eax = static_cast<u32>(sx(ecx));
    esi = static_cast<u32>(sx(esi));
    ebp = V(0);
    edi = static_cast<u32>(sx(m.w(ebp + eax * 2)));
    esi = static_cast<u32>(static_cast<i32>(esi) * static_cast<i32>(edi));
    S(0x20, esi);
    eax = static_cast<u32>(sx(ecx));
    ebx = static_cast<u32>(sx(V(0x24)));
    edx = V(4);
    edi = static_cast<u32>(sx(m.w(edx + eax * 2)));
    ebx = static_cast<u32>(static_cast<i32>(ebx) * static_cast<i32>(edi));
    S(0x24, ebx);
    eax = static_cast<u32>(sx(ecx));
    ebp = static_cast<u32>(sx(V(0x28)));
    edi = static_cast<u32>(sx(m.w(edx + eax * 2)));
    ebp = static_cast<u32>(static_cast<i32>(ebp) * static_cast<i32>(edi));
    S(0x28, ebp);
    eax = static_cast<u32>(sx(ecx));
    esi = static_cast<u32>(sx(V(0x2c)));
    ebx = V(0);
    edi = static_cast<u32>(sx(m.w(ebx + eax * 2)));
    esi = static_cast<u32>(static_cast<i32>(esi) * static_cast<i32>(edi));
    S(0x2c, esi);
    edx = static_cast<u32>(-static_cast<i32>(V(0x24)));
    ebp = V(0x20) + edx;
    ecx = V(0x28) + esi;
    ebp <<= 3;
    ecx <<= 3;
    ebp = rol(ebp, 16);
    S(0x20, ebp);
    ecx = rol(ecx, 16);
    S(0x28, ecx);
    ebx = V(0x10);
    edx = lo(edx, m.w(ebx + 0x1c));
    S(0x24, edx);
    if ((edx & 0xffff) != 0) {
      edx = lo(edx, edx - ebp);
      S(0x24, edx);
      if (edx & 0x8000) { edx = lo(edx, static_cast<u32>(-static_cast<i32>(edx & 0xffff))); S(0x24, edx); }
      esi = V(0x24);
      if ((esi & 0xffff) <= 0xfa0) {
        edi = V(0x10);
        ebp = V(0x28);
        ebp = lo(ebp, ebp + m.w(edi + 0x1a));
        S(0x28, ebp);
        ebx = V(0x20);
        ebx = lo(ebx, ebx + m.w(edi + 0x1c));
        S(0x20, ebx);
      } else {
        esi = V(0x10);
        edi = V(0x20);
        edi = lo(edi, edi + m.w(esi + 0x1c));
        S(0x20, edi);
      }
    }
    // 12e3d
    esi = V(0x10);
    m.setD(esi + 0x1a, 0);
    edi = V(0x20);
    bool skipToEnd = false;  // the jump to 130f9 (no bounce)
    if (sx(edi) > 0) {
      edi = lo(edi, static_cast<u32>(-sx(edi)));
      S(0x20, edi);
      ebp = V(0x28);
      ebx = V(0x24);
      ebx = lo(ebx, ebp);
      ebx = static_cast<u32>(sx(ebx));
      ebx <<= 4;
      eax = ebx;
      edx = ebx >> 16;
      const u32 pushedEdi = edi, pushedEdx = edx;
      i32 dxs = sx(edx);
      if (dxs > 0) dxs = -dxs;
      u32 di = edi;
      i32 dis = sx(di) >> 1;
      dis = static_cast<i16>(dis + 1);
      (void)pushedEdi;
      edx = pushedEdx;
      const bool noDivision = dis >= dxs;
      if (noDivision) {
        S(0x20, 0);
        skipToEnd = true;
      } else {
        // idiv di (di as it was left by the sar and inc: the register `edi` keeps the value of `di`)
        idiv16(edi);  // (the pops put edi back as it was before the sar and the inc)
        edx = (edx << 16) | (eax & 0xffff);
        S(0x24, edx);
        ebx = edx;
        if (ebx & 0x8000) { ebx = lo(ebx, static_cast<u32>(-static_cast<i32>(ebx & 0xffff))); S(0x24, ebx); }
        esi = V(0x10);
        edi = V(0x24);
        if (!(sx(edi) < sx(m.w(esi + 0x34)))) { esi = 0; S(0x20, esi); skipToEnd = true; }
      }
      if (!skipToEnd) {
        esi = V(0x10);
        edi = V(0x20);
        if (!(sx(edi) < sx(m.w(esi + 0x38)))) { S(0x20, 0); skipToEnd = true; }
      }
      if (!skipToEnd) {
        esi = 0;
        edi = V(0x10);
        ebx = lo(esi, 0) | m.b(edi + 4);
        S(0x2c, ebx);
        bool first = false;  // the first of the two blocks (12f16) ran, and goes to 130d9
        if (m.b(edi + 4) != 0) {
          esi = V(0x20);
          if (sx(esi) <= -0x32) {
            first = true;
            esi = lo(esi, esi - 0x157c);
            S(0x20, esi);
            push(edi);
            ebp = V(0xc);
            push(ebp);
            ecx = V(4);
            push(ecx);
            edx = V(0);
            push(edx);
            eax = V(0x28);
            push(eax);
            ebx = V(0x14);
            ecx = m.d(ebx + 0x28d6);
            esi = V(0x2c);
            edi = static_cast<u32>(sx(esi));
            ebp = static_cast<u32>(sx(m.w(ecx + edi * 2 - 2)));
            ecx += ebp;
            S(4, ecx);
            if (m.b(ecx + 1) == 0) {
              m.setB(ecx + 1, 6);
              edx = ecx + 0x16;
              S(0xc, edx);
              callOriginal(0x2fd11);
              esi = V(4);
              edi = m.d(esi + 6);
              S(0x2c, edi);
              if (edi != 0) {
                S(0, edi);
                S(0x2c, esi);
                callOriginal(0x2fe8e);
                esi = V(0x2c);
                S(4, esi);
              }
              esi = V(4);
              edi = m.d(esi + 2);
              S(0x2c, edi);
              if (edi != 0) {
                S(0, edi);
                callOriginal(0x9f2c);
              }
            }
            esi = pop(); S(0x28, esi);
            edi = pop(); S(0, edi);
            ebp = pop(); S(4, ebp);
            ebx = pop(); S(0xc, ebx);
            ecx = pop(); S(0x10, ecx);
          }
        }
        if (!first) {
        esi = 0;
        ebx = m.b(edi + 5);
        S(0x2c, ebx);
        if ((ebx & 0xff) != 0) {
          esi = V(0x20);
          if (sx(esi) <= -0x64) {
            esi = lo(esi, esi - 0xdac);
            S(0x20, esi);
            ebp = V(0x28);
            ebp = lo(ebp, ebp + m.w(edi + 6));
            S(0x28, ebp);
            push(edi);
            ecx = V(0xc);
            push(ecx);
            edx = V(4);
            push(edx);
            eax = V(0);
            push(eax);
            push(ebp);
            ebx = V(0x14);
            eax = m.d(ebx + 0x28da);
            esi = V(0x2c);
            edi = static_cast<u32>(sx(esi));
            ecx = static_cast<u32>(sx(m.w(eax + edi * 2 - 2)));
            eax += ecx;
            S(0, eax);
            m.setB(eax, 0xff);
            if (m.b(eax + 1) == 0) {
              m.setB(eax + 1, 6);
              edx = eax + 0x16;
              S(0xc, edx);
              callOriginal(0x2fd11);
              esi = V(0);
              edi = m.d(esi + 2);
              S(0x2c, edi);
              if (edi != 0) {
                S(0, edi);
                callOriginal(0x9f2c);
              }
            }
            esi = pop(); S(0x28, esi);
            edi = pop(); S(0, edi);
            ebp = pop(); S(4, ebp);
            ebx = pop(); S(0xc, ebx);
            ecx = pop(); S(0x10, ecx);
          }
        }
        }
        // 130d9
        esi = static_cast<u32>(sx(V(0x20)));
        ebp = V(0x10);
        edi = static_cast<u32>(sx(m.w(ebp + 0x36)));
        esi = static_cast<u32>(static_cast<i32>(esi) * static_cast<i32>(edi));
        esi = static_cast<u32>(static_cast<i32>(esi) >> 8);
        S(0x20, esi);
      }
      // 130f9
      esi = V(0x10);
      edi = V(0x34);
      edi = lo(edi, m.w(esi + 0x3a));
      S(0x34, edi);
      esi = V(0x10);
      edi = V(0x2c);
      edi = lo(edi, m.w(esi + 0x26));
      ebp = V(0x28);
      edi = lo(edi, edi - ebp);
      edi = static_cast<u32>(sx(edi));
      edi <<= 8;
      eax = edi;
      edx = edi >> 16;
      ebx = V(0x34);
      idiv16(ebx);
      edx = (edx << 16) | (eax & 0xffff);
      edi = edx;
      SW(0x30, edi);
      edx = V(0x30);
      edi = lo(edi, edi << 2);
      edi = lo(edi, edi + edx);
      edi = lo(edi, static_cast<u32>(sx(edi) >> 3));
      ebp = lo(ebp, ebp + edi);
      S(0x28, ebp);
      m.setW(esi + 0x26, static_cast<u16>(m.w(esi + 0x26) - (edx & 0xffff)));
      edi = lo(edi, ebp);
      S(0x2c, edi);
      if ((ebp & 0xffff) != 0) {
        if (ebp & 0x8000) {
          edi = lo(edi, static_cast<u32>(-sx(edi)));
          edi = lo(edi, rol16(edi, 4));
          edi = lo(edi, edi & 0xf);
          edi = lo(edi, edi + 1);
          S(0x2c, edi);
          ebp = lo(ebp, ebp + edi);
          S(0x28, ebp);
        } else {
          esi = V(0x2c);
          esi = lo(esi, rol16(esi, 4));
          esi = lo(esi, esi & 0xf);
          esi = lo(esi, esi + 1);
          S(0x2c, esi);
          SW(0x28, V(0x28) - esi);
        }
      }
    }
    // 131ba
    esi = V(0x20);
    SW(0x24, esi);
    ebp = V(0x28);
    SW(0x2c, ebp);
    ecx = V(0x10);
    edx = V(0x30);
    edx = lo(edx, m.w(ecx + 0x28));
    S(0x30, edx);
    eax = static_cast<u32>(sx(edx));
    esi = static_cast<u32>(sx(esi));
    ebp = V(0);
    edi = static_cast<u32>(sx(m.w(ebp + eax * 2)));
    esi = static_cast<u32>(static_cast<i32>(esi) * static_cast<i32>(edi));
    S(0x20, esi);
    eax = static_cast<u32>(sx(edx));
    ebx = static_cast<u32>(sx(V(0x28)));
    ecx = V(4);
    edi = static_cast<u32>(sx(m.w(ecx + eax * 2)));
    ebx = static_cast<u32>(static_cast<i32>(ebx) * static_cast<i32>(edi));
    S(0x28, ebx);
    eax = static_cast<u32>(sx(edx));
    ebp = static_cast<u32>(sx(V(0x24)));
    edi = static_cast<u32>(sx(m.w(ecx + eax * 2)));
    ebp = static_cast<u32>(static_cast<i32>(ebp) * static_cast<i32>(edi));
    S(0x24, ebp);
    eax = static_cast<u32>(sx(edx));
    esi = static_cast<u32>(sx(V(0x2c)));
    ebx = V(0);
    edi = static_cast<u32>(sx(m.w(ebx + eax * 2)));
    esi = static_cast<u32>(static_cast<i32>(esi) * static_cast<i32>(edi));
    S(0x2c, esi);
    ecx = static_cast<u32>(-static_cast<i32>(V(0x28)));
    ebp = V(0x20);
    ecx += ebp;
    edx = V(0x24);
    edx += esi;
    ecx = rol(ecx, 16);
    edx = rol(edx, 16);
    ecx = rol(ecx, 1);
    edx = rol(edx, 1);
    ebx = V(0x14);
    edi = ebx + 0xd42;
    eax = static_cast<u32>(sx(m.w(edi)));
    ebp = static_cast<u32>(sx(m.w(edi + 2)));
    ecx = lo(ecx, ecx - eax);
    S(0x28, ecx);
    edx = lo(edx, edx - ebp);
    S(0x24, edx);
    eax = lo(eax, 0xf001);
    S(0x34, eax);
    ebp = lo(ebp, 0xfff);
    S(0x38, ebp);
    if (sx(ecx) > sx(eax)) {
      esi = V(0x38);
      edi = V(0x28);
      if (!(sx(edi) < sx(esi))) { edi = lo(edi, esi); S(0x28, edi); }
    } else {
      ecx = lo(ecx, eax);
      S(0x28, ecx);
    }
    esi = V(0x34);
    edi = V(0x24);
    if (sx(edi) > sx(esi)) {
      esi = V(0x38);
      edi = V(0x24);
      if (!(sx(edi) < sx(esi))) { edi = lo(edi, esi); S(0x24, edi); }
    } else {
      edi = lo(edi, esi);
      S(0x24, edi);
    }
    esi = V(0x28);
    edi = V(0x10);
    m.setW(edi + 0xe, static_cast<u16>(esi));
    ebp = V(0x24);
    m.setW(edi + 0x10, static_cast<u16>(ebp));
    esi = V(0x10);
    if (sx(m.w(esi + 0xc)) < 6) return;
    edi = V(0x30);
    edi = lo(edi, m.w(esi + 0x28));
    S(0x30, edi);
    ebp = V(0x20);
    ebp = lo(ebp, 0xfe00);
    ebx = V(0x24);
    ebx = lo(ebx, ebp);
    ecx = static_cast<u32>(sx(edi));
    ebp = static_cast<u32>(sx(ebp));
    eax = V(0);
    edx = static_cast<u32>(sx(m.w(eax + ecx * 2)));
    ebp = static_cast<u32>(static_cast<i32>(ebp) * static_cast<i32>(edx));
    ecx = static_cast<u32>(sx(edi));
    ebx = static_cast<u32>(sx(ebx));
    esi = V(4);
    edx = static_cast<u32>(sx(m.w(esi + ecx * 2)));
    ebx = static_cast<u32>(static_cast<i32>(ebx) * static_cast<i32>(edx));
    S(0x28, 0xe);
    eax = V(0x28);
    ebp = static_cast<u32>(static_cast<i32>(ebp) >> (eax & 31));
    S(0x20, ebp);
    ecx = V(0x10);
    m.setD(ecx + 0x1e, m.d(ecx + 0x1e) + ebp);
    ebx = static_cast<u32>(static_cast<i32>(ebx) >> (eax & 31));
    S(0x24, ebx);
    ecx = V(0x10);
    m.setD(ecx + 0x22, m.d(ecx + 0x22) + ebx);
  }
};

void ballVelocity(Space& m, Regs& r) { Velocity{m, r}.run(); }


// ---------------------------------------------------------------------------------------------------------------------------------
// 13597: one object of the list meeting another (the ball and a second ball, or a held one): the pair `[0x10]` and `[4]`. They are looked at when neither
// is off (+9) or hidden (+1 bit 7) and they are of the same kind (+8), and are within 17 in each direction of the way they move (+0x12, +0x14, the places
// in whole units), the way they touch is found in a table at 24c19 (rows by the places' difference in y: 13760) and the pair's positions pushed apart
// by it; then the touch is worked out in one of eight ways (the table at 13784 names the code, by the touch's number): the two speeds (+0xe, +0x10 of
// each, shifted down by [0x3c] = 4) are compared the way the sector says, and the new speeds made of the three tables at 17f81, 1b381 and 1e781 (their
// place by the speeds' size, 14493) with signs and sums that depend on the sector (four families of them, two sectors each). The two speeds are then
// moved to the new ones (142ae on) with the sign rule: the old speed's part is taken off if the signs of speed and change are alike, else added.
// Written from the listing; the machine's referee run has not reached it (the second ball), so it is only played, not compared.
// ---------------------------------------------------------------------------------------------------------------------------------
void objectsMeet(Space& m) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto sx = [](u32 x) { return static_cast<u32>(static_cast<i32>(static_cast<i16>(x & 0xffff))); };
  auto lo = [](u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffffu); };
  auto sar = [&](u32 x, u32 cl) {
    const u32 c = cl & 31;
    const i32 v = static_cast<i16>(x & 0xffff);
    return lo(x, static_cast<u32>(c > 15 ? (v < 0 ? -1 : 0) : v >> c));
  };
  u32 esi = V(8);
  const u32 other = m.d(esi);
  S(4, other);
  esi += 4;
  S(8, esi);
  const u32 pushed = esi;
  auto done = [&] { S(8, pushed); };  // 1445c
  const u32 first = V(0x10);
  if (m.b(first + 9) != 0 || (m.b(first + 1) & 0x80)) return done();
  u32 ebx = lo(V(0x20), m.b(first + 8));
  ebx = (V(0x20) & ~0xffu) | m.b(first + 8);
  S(0x20, ebx);
  if (static_cast<u8>(ebx) != m.b(other + 8)) return done();
  S(0x3c, 4);
  esi = sx(m.w(first + 0x12));
  S(0x28, esi);
  S(0x2c, sx(m.w(first + 0x14)));
  ebx = sx(m.w(other + 0x12));
  S(0x34, sx(m.w(other + 0x14)));
  ebx = lo(ebx, ebx - esi);
  S(0x30, ebx);
  const bool dxNegative = static_cast<i16>(ebx) < 0;
  S(0x20, lo(V(0x20), ebx));
  u32 ebp = V(0x20);
  if (dxNegative) { ebp = lo(ebp, 0u - (ebp & 0xffff)); S(0x20, ebp); }
  esi = V(0x20);
  if (static_cast<u16>(esi) > 0x11) return done();
  const u32 edi0 = V(0x2c);
  S(0x34, lo(V(0x34), m.w(0x34) - edi0));
  ebp = V(0x34);
  const bool dyNegative = static_cast<i16>(ebp) < 0;
  esi = lo(esi, ebp);
  S(0x20, esi);
  if (dyNegative) { esi = lo(esi, 0u - (esi & 0xffff)); S(0x20, esi); }
  esi = V(0x20);
  if (static_cast<u16>(esi) > 0x11) return done();
  u32 edi = 0x24c19;
  edi += sx(m.w(0x13760 + sx(V(0x34)) * 2));
  S(0, edi);
  const u32 edx0 = V(0x30);
  esi = lo(esi, m.w(edi + sx(edx0) * 8));
  S(0x20, esi);
  if (static_cast<u16>(esi) == 0) return done();
  const u32 rec = edi + sx(edx0) * 8 + 2;
  S(0x24, sx(m.w(rec)));
  ebp = sx(m.w(rec + 2));
  S(0x28, ebp);
  esi = sx(m.w(rec + 4));
  S(0x2c, esi);
  if (static_cast<u16>(V(0x20)) < 0x10) {
    if (static_cast<i16>(V(0x34)) < 0) {
      const u32 o = V(4);
      m.setD(o + 0x1e, m.d(o + 0x1e) + ebp);
      m.setD(o + 0x22, m.d(o + 0x22) + esi);
    } else {
      const u32 o = V(0x10);
      m.setD(o + 0x1e, m.d(o + 0x1e) - V(0x28));
      m.setD(o + 0x22, m.d(o + 0x22) - V(0x2c));
    }
  }
  esi = V(0x24);
  esi = lo(esi, m.w(0x13784 + sx(esi) * 2));
  S(0x24, esi);
  const u32 target = 0x13784 + sx(esi);
  // The eight ways, by where the original's code for them starts. What they differ in: which test of the speeds makes them stop (on the x or on the y
  // of the speeds, which way), what they do to [0x30] and [0x34] first, and which of the four families makes the new speeds.
  struct Way { u32 entry; bool xTest; int skipWhen; bool negate30; bool copy30; bool negate34; int family; };
  // skipWhen: 0 stop when the second is lower than the first (jl), 1 when greater (jg), 2 when not greater (jle)
  static const Way ways[] = {
      {0x13e9a, true, 1, false, false, true, 3},   // 0
      {0x13d2b, false, 2, false, true, false, 4},  // 1
      {0x138fc, false, 2, true, true, false, 2},   // 2
      {0x13794, true, 0, false, false, true, 1},   // 3
      {0x13a5e, true, 0, false, false, false, 3},  // 4
      {0x13bb3, false, 1, true, true, false, 4},   // 5
      {0x14004, false, 1, false, true, false, 2},  // 6
      {0x1415d, true, 1, false, false, false, 1},  // 7
  };
  const Way* way = nullptr;
  for (const Way& w : ways) if (w.entry == target) way = &w;
  if (!way) throw std::runtime_error("illusions: two objects meet in a way never seen (13597)");
  if (way->negate30 || way->copy30) {
    u32 v = V(0x30);
    if (way->negate30) { v = lo(v, 0u - (v & 0xffff)); S(0x30, v); }
    m.setW(0x34, static_cast<u16>(v));
  }
  if (way->negate34) { const u32 v = V(0x34); S(0x34, lo(v, 0u - (v & 0xffff))); }
  const u32 p1 = V(0x10) + 0xe, p2 = V(4) + 0xe;
  const u32 a = sx(m.w(p1)), b = sx(m.w(p1 + 2)), c = sx(m.w(p2)), d = sx(m.w(p2 + 2));
  const u32 shift = V(0x3c) & 0xff;
  const u32 sa = sar(a, shift), sb = sar(b, shift), sc = sar(c, shift), sd = sar(d, shift);
  bool stop;
  const i16 lowerHigh = static_cast<i16>(way->xTest ? sc : sd), reference = static_cast<i16>(way->xTest ? sa : sb);
  if (way->skipWhen == 0) stop = lowerHigh < reference;
  else if (way->skipWhen == 1) stop = lowerHigh > reference;
  else stop = lowerHigh <= reference;
  if (way->xTest) {  // (what the original has stored by the time it compares)
    S(0x24, b);
    S(0x2c, d);
    S(0x20, sa);
    S(0x28, sc);
  } else {
    S(0x20, a);
    S(0x24, sb);
    S(0x28, c);
    S(0x2c, sd);
  }
  if (stop) return done();
  S(0x20, sa);
  S(0x24, sb);
  S(0x28, sc);
  S(0x2c, sd);
  const u32 offset = m.w(0x14493 + sx(V(0x34)) * 2);
  S(0x38, offset);
  const u32 savedC = V(0xc);
  const u32 A = 0x17f81 + offset, B = 0x1b381 + offset, C = 0x1e781 + offset;
  S(0, A);
  S(8, B);
  S(0xc, C);
  const u32 i20 = sx(V(0x20)), i24 = sx(V(0x24)), i28 = sx(V(0x28)), i2c = sx(V(0x2c));
  auto tA = [&](u32 i) { return static_cast<u32>(m.w(A + i * 2)); };
  auto tB = [&](u32 i) { return static_cast<u32>(m.w(B + i * 2)); };
  auto tC = [&](u32 i) { return static_cast<u32>(m.w(C + i * 2)); };
  u32 n30, n34, n38, n3c;
  switch (way->family) {
    case 1: n30 = tB(i20) + tA(i24); n34 = tA(i20) - tC(i24); n38 = tB(i28) + tA(i2c); n3c = tA(i28) - tC(i2c); break;
    case 2: n30 = tA(i24) - tC(i20); n34 = tA(i20) + tB(i24); n38 = tA(i2c) - tC(i28); n3c = tA(i28) + tB(i2c); break;
    case 3: n30 = tB(i20) - tA(i24); n34 = tC(i24) - tA(i20); n38 = tB(i28) - tA(i2c); n3c = tC(i2c) - tA(i28); break;
    default: n30 = tC(i20) - tA(i24); n34 = tB(i24) - tA(i20); n38 = tC(i28) - tA(i2c); n3c = tB(i2c) - tA(i28); break;
  }
  S(0x30, lo(V(0x30), n30));
  S(0x34, lo(V(0x34), n34));
  S(0x38, lo(V(0x38), n38));
  S(0x3c, lo(V(0x3c), n3c));
  // 142ae: each speed taken to the sum with its change
  auto change = [&](u32 slot, u32 from, u32 by) {
    const u32 v = lo(V(slot), m.w(from));
    S(slot, v);
    const bool vNeg = static_cast<i16>(v) < 0, pNeg = static_cast<i16>(V(by)) < 0;
    const u16 p = static_cast<u16>(V(by));
    m.setW(slot, static_cast<u16>(vNeg == pNeg ? m.w(slot) - p : m.w(slot) + p));
  };
  change(0x20, V(0x10) + 0xe, 0x30);
  change(0x24, V(0x10) + 0x10, 0x34);
  change(0x28, V(4) + 0xe, 0x38);
  change(0x2c, V(4) + 0x10, 0x3c);
  m.setW(0x38, static_cast<u16>(m.w(0x38) + m.w(0x20)));
  m.setW(0x3c, static_cast<u16>(m.w(0x3c) + m.w(0x24)));
  m.setW(V(0x10) + 0xe, m.w(0x38));
  m.setW(V(0x10) + 0x10, m.w(0x3c));
  m.setW(0x30, static_cast<u16>(m.w(0x30) + m.w(0x28)));
  m.setW(0x34, static_cast<u16>(m.w(0x34) + m.w(0x2c)));
  m.setW(V(4) + 0xe, m.w(0x30));
  m.setW(V(4) + 0x10, m.w(0x34));
  S(0xc, savedC);
  done();
}

// ---------------------------------------------------------------------------------------------------------------------------------
// 133bf: moves every object of the world's list (world +0x1046, a word count at +0xd32) by its velocity, in fixed point with the table's
// scale (the word at cb8e), takes its place on the table from the table's own motion (+0x21e6, the byte map at the object's +0x5c, the
// list at world +0x28ee) and lets a counter at +0x26 run down to zero. Objects that meet each other (13597 on) are objectsMeet.
// ---------------------------------------------------------------------------------------------------------------------------------
void ballObjects(Space& m, Regs& r) {
  (void)r;
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto lo = [](u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); };
  auto sx = [](u32 x) { return static_cast<i32>(static_cast<i16>(x & 0xffff)); };
  u32 world = V(0x14);
  u32 di = m.w(world + 0xd32);
  m.setW(world + 0xd34, static_cast<u16>(di));
  if (di == 0) return;
  S(0, world + 0x1046);
  for (;;) {
    u32 esi = V(0);
    const u32 edi = m.d(esi);
    S(0x10, edi);
    esi += 4;
    S(0, esi);
    const u32 pushed = esi;
    if (m.b(edi + 9) == 0 && !(m.b(edi + 1) & 0x80)) {
      u32 ebx = static_cast<u32>(sx(m.w(edi + 0xe)));
      u32 ecx = static_cast<u32>(sx(m.w(edi + 0x10)));
      const u32 scale = m.w(0xcb8e);
      if (scale == 0) throw std::runtime_error("illusions: division by zero at 13431");
      ebx = static_cast<u32>(static_cast<i64>(0x32) * static_cast<i32>(ebx) / static_cast<i64>(scale));
      ecx = static_cast<u32>(static_cast<i64>(0x32) * static_cast<i32>(ecx) / static_cast<i64>(scale));
      ebx = lo(ebx, static_cast<u32>(sx(ebx) >> 1));
      ecx = lo(ecx, static_cast<u32>(sx(ecx) >> 1));
      ebx += m.d(edi + 0x1e);
      ecx += m.d(edi + 0x22);
      S(0x24, ecx);
      m.setD(edi + 0x1e, ebx);
      m.setD(edi + 0x22, ecx);
      u32 esiv = V(0x24);
      ebx = static_cast<u32>(static_cast<i32>(ebx) >> 10);
      esiv = static_cast<u32>(static_cast<i32>(esiv) >> 10);
      m.setW(edi + 0x12, static_cast<u16>(ebx));
      m.setW(edi + 0x14, static_cast<u16>(esiv));
      ebx = lo(ebx, ebx + 8);
      esiv = lo(esiv, esiv + 8);
      S(0x28, 3);
      ebx = lo(ebx, static_cast<u32>(sx(ebx) >> 3));
      esiv = lo(esiv, static_cast<u32>(sx(esiv) >> 3));
      world = V(0x14);
      esiv = lo(esiv, m.w(world + static_cast<u32>(sx(esiv)) * 2 + 0x21e6));
      esiv = lo(esiv, esiv + ebx);
      S(0x24, esiv);
      const u32 map = m.d(edi + 0x5c);
      S(4, map);
      u32 bx = m.b(map + static_cast<u32>(sx(esiv)));
      const u32 list = m.d(world + 0x28ee);
      S(8, list);
      const u32 rec = list + static_cast<u32>(sx(bx)) * 4;
      u32 px = static_cast<u32>(sx(m.w(rec)));
      u32 py = static_cast<u32>(sx(m.w(rec + 2)));
      px = lo(px, px + m.w(world + 0xe40));
      S(0x20, px);
      py = lo(py, py + m.w(world + 0xe3a));
      S(0x24, py);
      const u32 obj = V(0x10);
      m.setW(obj + 0x3c, static_cast<u16>(px));
      m.setW(obj + 0x3e, static_cast<u16>(py));
      if (m.b(obj + 3) == 0) {
        m.setW(obj + 0xe, static_cast<u16>(m.w(obj + 0xe) + px));
        m.setW(obj + 0x10, static_cast<u16>(m.w(obj + 0x10) + py));
      }
      // 1352d: the counter runs down to zero
      const u32 o2 = V(0x10);
      u32 e20 = V(0x20);
      e20 = lo(e20, m.w(o2 + 0x26));
      S(0x20, e20);
      const i32 counter = sx(e20);
      if (counter != 0) {
        const u32 at = o2 + 0x26;
        if (counter > 0) {
          const u16 v = static_cast<u16>(m.w(at) - 1);
          m.setW(at, v);
          if (v & 0x8000) m.setW(at, 0);
        } else {
          const u16 v = static_cast<u16>(m.w(V(0x10) + 0x26) + 1);
          m.setW(V(0x10) + 0x26, v);
          if (!(v & 0x8000)) m.setW(V(0x10) + 0x26, 0);
        }
      }
      // 1356c
      S(8, pushed);
      const u32 w2 = V(0x14);
      m.setW(w2 + 0xd40, m.w(w2 + 0xd34));
      const u16 left = static_cast<u16>(m.w(w2 + 0xd40) - 1);
      m.setW(w2 + 0xd40, left);
      if (left != 0) {
        for (;;) {  // 13597: the pairs of this object with the ones after it
          objectsMeet(m);
          const u32 w4 = V(0x14);
          const u16 more = static_cast<u16>(m.w(w4 + 0xd40) - 1);
          m.setW(w4 + 0xd40, more);
          if (more == 0) break;
        }
      }
    }
    // 14477
    S(0, pushed);
    const u32 w3 = V(0x14);
    const u16 more = static_cast<u16>(m.w(w3 + 0xd34) - 1);
    m.setW(w3 + 0xd34, more);
    if (more == 0) return;
  }
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 144ad: the table's camera and its moving parts, once a step. The scroll speed (world +0xd44, +0xd42) is pushed up or down by the
// keys held (bytes +0xe7f, +0xe7e, +0xefe), kept inside limits, and divided into the offsets +0xd4c and +0xd4a. Then every region of
// the list (world +0x28fe, 0x1f7 bytes each, ended by a zero) is moved by the same rule, as far as the held keys allow (+0x2a7b,
// +0x2a7c). Last, a counter (+0x2a78) of how long the keys have been held counts up and down.
// The branches marked "not run" in the original's coverage (the keys +0xe7e and +0xefe) are written from the listing and not yet checked.
// ---------------------------------------------------------------------------------------------------------------------------------
void ballCamera(Space& m, Regs& r) {
  (void)r;
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto lo = [](u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); };
  auto sx = [](u32 x) { return static_cast<i32>(static_cast<i16>(x & 0xffff)); };
  auto sar16 = [&](u32 x, int n) { return lo(x, static_cast<u32>(sx(x) >> n)); };
  auto lo8 = [](u32 x, u32 v) { return (x & 0xffffff00u) | (v & 0xff); };
  const u32 W = V(0x14);
  auto bts = [&](u32 at, int bit) { const bool old = m.b(at) >> bit & 1; m.setB(at, static_cast<u8>(m.b(at) | 1 << bit)); return old; };
  auto btr = [&](u32 at, int bit) { m.setB(at, static_cast<u8>(m.b(at) & ~(1 << bit))); };
  auto SW = [&](u32 o, u32 v) { S(o, lo(V(o), v)); };
  m.setB(W + 0x2a76, m.b(W + 0x2a76) | 7);
  u32 edi, esi;
  if (m.b(W + 0xe7f) != 0) {
    if (bts(W + 0x2a77, 0)) btr(W + 0x2a76, 0);
    m.setW(W + 0xd44, 0x258);
    edi = lo(V(0x20), m.w(W + 0xd48));
    edi = lo(edi, edi + m.w(W + 0xd44));
    S(0x20, edi);
    m.setW(W + 0xd48, static_cast<u16>(edi));
    if ((edi & 0xffff) >= 0x3e8) {
      m.setW(W + 0xd44, 0);
      m.setW(W + 0xd48, 0x3e8);
      m.setB(W + 0xe7f, 0);
    }
  } else {
    btr(W + 0x2a77, 0);
    m.setW(W + 0xd44, 0xff38);
    edi = lo(V(0x20), m.w(W + 0xd48));
    edi = lo(edi, edi + m.w(W + 0xd44));
    S(0x20, edi);
    m.setW(W + 0xd48, static_cast<u16>(edi));
    if (edi & 0x8000) {
      m.setW(W + 0xd44, 0);
      m.setW(W + 0xd48, 0);
    }
  }
  edi = lo(V(0x20), m.w(W + 0xd48));
  edi = sar16(edi, 6);
  edi = sar16(edi, 2);
  S(0x20, edi);
  m.setW(W + 0xd4c, static_cast<u16>(edi));
  bool sideways = true;  // 14717: the sideways offset is made from the speed (not when the speed is zero and no key is held)
  if (m.b(W + 0xe7e) != 0) {
    if (bts(W + 0x2a77, 1)) btr(W + 0x2a76, 1);
    m.setW(W + 0xd42, 0xfda8);
    edi = lo(V(0x20), m.w(W + 0xd46));
    edi = lo(edi, edi + m.w(W + 0xd42));
    S(0x20, edi);
    m.setW(W + 0xd46, static_cast<u16>(edi));
    if (sx(edi) <= sx(0xfc18)) {
      m.setW(W + 0xd42, 0);
      m.setW(W + 0xd46, 0xfc18);
      m.setB(W + 0xe7e, 0);
    }
  } else if (m.b(W + 0xefe) != 0) {
    if (bts(W + 0x2a77, 2)) btr(W + 0x2a76, 2);
    m.setW(W + 0xd42, 0x258);
    edi = lo(V(0x20), m.w(W + 0xd46));
    edi = lo(edi, edi + m.w(W + 0xd42));
    S(0x20, edi);
    m.setW(W + 0xd46, static_cast<u16>(edi));
    if (!(sx(edi) < 0x3e8)) {
      m.setW(W + 0xd42, 0);
      m.setW(W + 0xd46, 0x3e8);
      m.setB(W + 0xefe, 0);
    }
  } else {
    m.setB(W + 0x2a77, m.b(W + 0x2a77) & 0xf9);
    edi = lo(V(0x20), m.w(W + 0xd46));
    S(0x20, edi);
    if ((edi & 0xffff) == 0) sideways = false;
    else {
      m.setW(W + 0xd42, (edi & 0x8000) ? 0xc8 : 0xff38);
      edi = V(0x20);
      const u32 sum = (edi & 0xffff) + m.w(W + 0xd42);
      edi = lo(edi, sum);
      S(0x20, edi);
      if (sum > 0xffff) {
        m.setW(W + 0xd42, 0);
        m.setW(W + 0xd46, 0);
      }
      esi = V(0x20);
      m.setW(W + 0xd46, static_cast<u16>(esi));
    }
  }
  if (sideways) {
    edi = lo(V(0x20), m.w(W + 0xd46));
    edi = sar16(edi, 6);
    edi = sar16(edi, 2);
    S(0x20, edi);
    m.setW(W + 0xd4a, static_cast<u16>(edi));
  }
  // 1473f: the regions
  S(0, m.d(W + 0x28fe));
  u32 ebx = V(0x24);
  ebx = lo8(ebx, m.b(W + 0xe70));
  ebx = lo8(ebx, ebx | m.b(W + 0xe63));
  m.setB(W + 0x2a7b, static_cast<u8>(ebx));
  ebx = lo8(ebx, m.b(W + 0xe7c));
  ebx = lo8(ebx, ebx | m.b(W + 0xee3));
  S(0x24, ebx);
  m.setB(W + 0x2a7c, static_cast<u8>(ebx));
  const u32 scale = m.w(0xcb8e);
  auto fixed = [&](u32 value) {  // `mov ax,0x32; imul bx; idiv [cb8e]`: ax = 50 * bx / scale
    if (scale == 0) throw std::runtime_error("illusions: division by zero in 144ad");
    const i32 q = 50 * static_cast<i16>(value & 0xffff) / static_cast<i16>(scale);
    if (q > 32767 || q < -32768) throw std::runtime_error("illusions: division overflow in 144ad");
    return static_cast<u32>(q);
  };
  for (;;) {
    u32 rec = V(0);
    ebx = lo8(V(0x20), m.b(rec));
    S(0x20, ebx);
    if ((ebx & 0xff) == 0) break;
    if ((ebx & 0xff) == 3) { S(0, rec + 0x1f7); continue; }
    const bool upper = m.w(rec + 0xa) != 0;  // which of the two key bytes steers this region
    const bool held = m.b(W + 0x2a7f) != 0 && m.b(W + (upper ? 0x2a7b : 0x2a7c)) != 0;
    u32 esi2, edi2;
    if (held) {
      edi2 = rec;
      u32 bx = static_cast<u32>(sx(m.w(rec + 0x10)));
      S(0x20, bx);
      u32 cx = static_cast<u32>(sx(m.w(rec + 0x12)));
      u32 dx = static_cast<u32>(sx(m.w(rec + 0x14)));
      S(0x28, dx);
      u32 ax = static_cast<u32>(sx(m.w(rec + 0x16)));
      S(0x2c, ax);
      esi2 = static_cast<u32>(sx(m.w(rec + 0x18)));
      S(0x30, esi2);
      bx = lo(bx, fixed(bx));
      cx = lo(cx, cx + bx);
      S(0x24, cx);
      if (upper) {
        if (cx & 0x8000) {  // 14838
          u32 si = V(0x28);
          u32 di = V(0x24);
          if (sx(di) > sx(si)) {
            si = V(0x2c);
            SW(0x20, V(0x20) - si);
            di = V(0x20);
            const u32 bp = V(0x30);
            if (!(sx(di) > sx(bp))) { di = lo(di, bp); S(0x20, di); }
            m.setW(rec + 0x10, static_cast<u16>(V(0x20)));
          } else {
            di = lo(di, si);
            S(0x24, di);
            m.setB(W + 0x2a7d, 0xff);
            m.setW(rec + 0x10, 0);
          }
        } else {
          S(0x24, 0xffffffffu);
          m.setW(rec + 0x10, 0);
        }
      } else {
        if (!(cx & 0x8000)) {  // 14a4e
          u32 si = V(0x28);
          u32 di = V(0x24);
          if (sx(di) < sx(si)) {
            si = V(0x2c);
            SW(0x20, V(0x20) + si);
            di = V(0x20);
            const u32 bp = V(0x30);
            if (!(sx(di) < sx(bp))) { di = lo(di, bp); S(0x20, di); }
            m.setW(rec + 0x10, static_cast<u16>(V(0x20)));
          } else {
            di = lo(di, si);
            S(0x24, di);
            m.setB(W + 0x2a7e, 0xff);
            m.setW(rec + 0x10, 0);
          }
        } else {
          S(0x24, 0);
          m.setW(rec + 0x10, 0);
        }
      }
      esi2 = V(0x24);
      m.setW(rec + 0x12, static_cast<u16>(esi2));
      esi2 = sar16(esi2, 6);
      S(0x24, esi2);
      m.setW(rec + 0x1a, static_cast<u16>(esi2));
    } else {
      edi2 = rec + 0xc;
      u32 bp = static_cast<u32>(sx(m.w(edi2)));
      S(0x20, bp);
      u32 bx = static_cast<u32>(sx(m.w(edi2 + 2)));
      S(0x24, bx);
      u32 cx = static_cast<u32>(sx(m.w(edi2 + 4)));
      S(0x28, cx);
      u32 dx = static_cast<u32>(sx(m.w(edi2 + 6)));
      u32 ax = static_cast<u32>(sx(m.w(edi2 + 8)));
      S(0x30, ax);
      dx = lo(dx, dx + cx);
      S(0x2c, dx);
      if (upper) {
        if (!(dx & 0x8000)) {  // 14918 (was "js 14938")
          S(0x2c, 0xffffffffu);
          m.setW(rec + 0x10, 0);
          m.setB(W + 0x2a7d, 0);
        } else {
          u32 si = V(0x30);
          u32 di = V(0x2c);
          if (sx(di) < sx(si)) {
            di = lo(di, si);
            S(0x2c, di);
            m.setW(rec + 0x10, 0);
          } else {
            si = V(0x20);
            SW(0x28, V(0x28) + si);
            di = V(0x28);
            const u32 bp2 = V(0x24);
            if (!(sx(di) < sx(bp2))) { di = lo(di, bp2); S(0x28, di); }
            m.setW(rec + 0x10, static_cast<u16>(V(0x28)));
          }
        }
      } else {
        if (dx & 0x8000) {  // 14b28
          S(0x2c, 0);
          m.setW(rec + 0x10, 0);
          m.setB(W + 0x2a7e, 0);
        } else {
          u32 si = V(0x30);
          u32 di = V(0x2c);
          if (sx(di) > sx(si)) {
            di = lo(di, si);
            S(0x2c, di);
            m.setW(rec + 0x10, 0);
          } else {
            si = V(0x20);
            SW(0x28, V(0x28) - si);
            di = V(0x28);
            const u32 bp2 = V(0x24);
            if (!(sx(di) > sx(bp2))) { di = lo(di, bp2); S(0x28, di); }
            m.setW(rec + 0x10, static_cast<u16>(V(0x28)));
          }
        }
      }
      const u32 off = 0x2c;
      esi2 = V(off);
      m.setW(rec + 0x12, static_cast<u16>(esi2));
      esi2 = sar16(esi2, 6);
      S(off, esi2);
      m.setW(rec + 0x1a, static_cast<u16>(esi2));
    }
    S(0, rec + 0x1f7);
  }
  // 14bd7
  if (m.b(W + 0xfc5) != 0) return;
  ebx = V(0x20);
  ebx = lo8(ebx, m.b(W + 0x2a77));
  ebx = lo8(ebx, ebx & m.b(W + 0x2a76));
  S(0x20, ebx);
  if ((ebx & 0xff) != 0) {
    ebx = lo(ebx, m.w(W + 0xe3e));
    S(0x20, ebx);
    m.setW(W + 0x2a78, static_cast<u16>(m.w(W + 0x2a78) + (ebx & 0xffff)));
    if (m.w(W + 0x2a78) >= 0xc8) m.setB(W + 0x2a75, 0xff);
  }
  if (m.w(W + 0x2a78) != 0) m.setW(W + 0x2a78, static_cast<u16>(m.w(W + 0x2a78) - 1));
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 104a5: when the camera has reached an end of its travel (the bytes at world +0x2a7d and +0x2a7e), tells 9f2c once, with the place of
// the word that says which end (10066 or 1004c). The last values seen are kept in the program's own bytes at 1053e and 1053f.
// ---------------------------------------------------------------------------------------------------------------------------------
void cameraEdges(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto lo8 = [](u32 x, u32 v) { return (x & 0xffffff00u) | (v & 0xff); };
  u32 ebx = lo8(V(0x20), m.b(0x1053e));
  S(0x20, ebx);
  u32 W = V(0x14);
  r.esi() = W;
  auto cmpSigned = [](u32 a, u32 b) { return static_cast<i8>(static_cast<u8>(a - b)) < 0; };  // js after `cmp a, b` on bytes
  if ((ebx & 0xff) != m.b(W + 0x2a7d)) {
    const bool negative = cmpSigned(ebx & 0xff, m.b(W + 0x2a7d));
    r.ebx() = ebx;
    r.edi() = negative ? 0x10066 : 0x1004c;
    S(0, r.edi());
    m.call(0x9f2c, r);
  }
  W = V(0x14);
  r.esi() = W;
  ebx = lo8(ebx, m.b(W + 0x2a7d));
  r.ebx() = ebx;
  m.setB(0x1053e, static_cast<u8>(ebx));
  u32 ecx = V(0x20);
  ecx = lo8(ecx, m.b(0x1053f));
  S(0x20, ecx);
  r.ecx() = ecx;
  if ((ecx & 0xff) != m.b(W + 0x2a7e)) {
    const bool negative = cmpSigned(ecx & 0xff, m.b(W + 0x2a7e));
    r.edi() = negative ? 0x10066 : 0x1004c;
    S(0, r.edi());
    m.call(0x9f2c, r);
  }
  W = V(0x14);
  r.esi() = W;
  ebx = lo8(r.ebx(), m.b(W + 0x2a7e));
  r.ebx() = ebx;
  m.setB(0x1053f, static_cast<u8>(ebx));
}

// 1048b: four camera steps without objects, then the edges.
void ballFrameEmpty(Space& m, Regs& r) {
  for (int i = 0; i < 4; i++) { Regs c; m.call(0x144ad, c); }
  cameraEdges(m, r);
}

// ---------------------------------------------------------------------------------------------------------------------------------
// 1023e: a frame of the table's motion: four passes (the original unrolls them), each moving every live object by its velocity
// (10540 finds what it meets, 12c20 turns that into a new velocity), then the camera (144ad) and the objects themselves (133bf, twice).
// After the first pass, a flag (world +0xfc5) ends the frame early. The routine at 104a5 follows.
// ---------------------------------------------------------------------------------------------------------------------------------
void ballFrame(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = V(0x14);
  S(0xc, W + 0x21e6);
  for (int pass = 1; pass <= 4; pass++) {
    W = V(0x14);
    const u32 count = m.w(W + 0xd32);
    m.setW(W + 0xd34, static_cast<u16>(count));
    if (count == 0) {
      for (int i = 0; i < 5 - pass; i++) { Regs c; m.call(0x144ad, c); }
      cameraEdges(m, r);
      return;
    }
    S(0, W + 0x1046);
    for (;;) {
      u32 at = V(0);
      const u32 obj = m.d(at);
      S(0x10, obj);
      at += 4;
      S(0, at);
      if (m.b(obj + 9) == 0 && !(m.b(obj + 1) & 0x80)) {
        m.setB(obj + 3, 0);
        if (pass == 1) m.setW(obj + 0x6c, 0xffff);
        Regs c;
        m.call(0x10540, c);
        if (!(c.flags & SF)) { Regs d; m.call(0x12c20, d); }
      }
      S(0, at);
      const u32 W2 = V(0x14);
      const u16 left = static_cast<u16>(m.w(W2 + 0xd34) - 1);
      m.setW(W2 + 0xd34, left);
      if (left == 0) break;
    }
    { Regs c; m.call(0x144ad, c); }
    { Regs c; m.call(0x133bf, c); }
    { Regs c; m.call(0x133bf, c); }
    if (pass == 1 && m.b(V(0x14) + 0xfc5) != 0) break;
  }
  cameraEdges(m, r);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2c1da: for every live object, goes through the table's trigger areas (the list at the object's +0x64: a rectangle of four words, a
// kind at +8, and the next entry 0xe on). When the object is inside one, the routine for its kind (a jump table at 2c3dd; these are
// the table's own code, still the original's, called as such) acts on it; the entries of kind 0 and 1 that name a byte (+0xa) are
// cleared when the object leaves, and the ones that name the object's own kind (+0xa of the object) in a list of kind 4 are cleared too.
// 2c3e7: a dead object lets go of the byte it was holding (+0x68).
// ---------------------------------------------------------------------------------------------------------------------------------
void releaseHeld(Space& m) {
  const u32 obj = m.d(0x10);
  const u32 held = m.d(obj + 0x68);
  m.setD(0x20, held);
  if (held == 0) return;
  m.setD(0, held);
  m.setB(held, 0);
  m.setD(obj + 0x68, 0);
}

void ballTriggers(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto lo = [](u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); };
  auto lo8 = [](u32 x, u32 v) { return (x & 0xffffff00u) | (v & 0xff); };
  auto sx = [](u32 x) { return static_cast<i32>(static_cast<i16>(x & 0xffff)); };
  u32 W = V(0x14);
  S(8, W + 0x1046);
  u32 count = m.w(W + 0xd32);
  m.setW(W + 0xd34, static_cast<u16>(count));
  if (count == 0) return;
  for (;;) {
    u32 at = V(8);
    const u32 obj = m.d(at);
    S(0x10, obj);
    S(8, at + 4);
    if (m.b(obj + 9) != 0) {
      releaseHeld(m);
    } else {
      u32 ebx = static_cast<u32>(sx(m.w(obj + 0x12)));
      u32 ecx = static_cast<u32>(sx(m.w(obj + 0x14)));
      ebx = lo(ebx, ebx + 8);
      S(0x20, ebx);
      ecx = lo(ecx, ecx + 8);
      S(0x24, ecx);
      S(0, m.d(obj + 0x64));
      S(0x38, lo8(V(0x38), m.b(obj + 0xa)));
      for (;;) {  // 2c258
        u32 trig = V(0);
        u32 edi = lo(V(0x28), m.w(trig));
        S(0x28, edi);
        if (edi & 0x8000) { releaseHeld(m); break; }  // (2c38c)
        const u32 left = m.w(trig + 2), top = m.w(trig + 4), right = m.w(trig + 6);  // (as the original reads them: x0, then y0, x1, y1)
        S(0x2c, static_cast<u32>(sx(left)));
        S(0x30, static_cast<u32>(sx(top)));
        S(0x34, static_cast<u32>(sx(right)));
        const u32 x = V(0x20) & 0xffff, y = V(0x24) & 0xffff;
        const bool inside = !(x < (edi & 0xffff)) && !(y < left) && !(x > top) && !(y > right);
        if (inside) {
          const u32 ebp = V(0);
          const u32 di = m.w(ebp + 8);
          const u32 saved8 = V(8);
          const u32 entry = 0x2c3dd + static_cast<u32>(m.sw(0x2c3dd + static_cast<u32>(sx(di)) * 2));
          edi = lo(edi, static_cast<u32>(m.sw(0x2c3dd + static_cast<u32>(sx(di)) * 2)));
          S(0x28, edi);
          Regs c;
          c.eax() = entry; c.ebx() = saved8; c.ebp() = ebp; c.edi() = edi; c.ecx() = static_cast<u32>(sx(edi));
          c.esi() = V(0x24); c.edx() = static_cast<u32>(sx(m.w(trig + 6)));
          c.r[Regs::ESP] = r.r[Regs::ESP] - 8;
          c.flags = r.flags;
          m.call(entry, c);
          S(0, ebp);
          S(8, saved8);
          S(0x38, lo8(V(0x38), m.b(V(0x10) + 0xa)));
        } else {
          const u32 at2 = V(0);
          if (m.w(at2 + 8) <= 1) {
            const u32 target = m.d(at2 + 0xa);
            S(4, target);
            if ((V(0x38) & 0xff) == m.b(target)) m.setB(target, 0);
          }
          S(0, at2 + 0xe);
          continue;
        }
        // 2c31c
        for (;;) {
          const u32 next = V(0) + 0xe;
          S(0, next);
          if (m.w(next) & 0x8000) break;
          if (m.w(next + 8) == 4) {
            const u32 target = m.d(next + 0xa);
            S(4, target);
            if ((V(0x38) & 0xff) == m.b(target + 1)) m.setB(target + 1, 0);
          } else {
            if (m.w(next + 8) <= 1) {
              const u32 target = m.d(next + 0xa);
              S(4, target);
              if ((V(0x38) & 0xff) == m.b(target)) m.setB(target, 0);
            }
          }
        }
        break;
      }
    }
    const u32 W2 = V(0x14);
    const u16 more = static_cast<u16>(m.w(W2 + 0xd34) - 1);
    m.setW(W2 + 0xd34, more);
    if (more == 0) return;
  }
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2f2af: the plunger. When a ball is waiting to be put in play (world +0xd3a, and the latch +0xd3c clear) one more object joins the
// list (+0xd32) and 9f2c is told (10009a). Otherwise, when the plunger key was struck (+0xe62), the ball the launch place holds
// (the byte list at +0x2906) is let go: its object's word at +0x10 gets 0x1770 less, which is its launch speed.
// ---------------------------------------------------------------------------------------------------------------------------------
void ballLaunch(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  const u32 W = V(0x14);
  r.esi() = W;
  bool release = false;
  if (m.b(W + 0xd3d) != 0) {
    release = true;
  } else if (m.w(W + 0xd3a) != 0 && m.b(W + 0xd3c) == 0) {
    m.setW(W + 0xd32, static_cast<u16>(m.w(W + 0xd32) + 1));
    m.setW(W + 0xd3a, static_cast<u16>(m.w(W + 0xd3a) - 1));
    m.setB(W + 0xd3d, 0xff);
    m.setB(W + 0xd3c, 0xff);
    r.edi() = 0x1009a;
    S(0, r.edi());
    m.call(0x9f2c, r);
    return;
  } else {
    r.esi() = V(0x14);
    if (m.b(W + 0xe62) == 0) return;
    m.setB(W + 0xe62, 0);
    release = true;
  }
  if (!release) return;
  const u32 w2 = V(0x14);
  r.esi() = w2;
  u32 edi = m.d(w2 + 0x2906);
  S(0, edi);
  r.ebp() = 0;
  u32 ebx = (r.ebp() & 0xffffff00u) | m.b(edi);
  r.ebx() = ebx;
  S(0x20, ebx);
  if ((ebx & 0xff) == 0) return;
  m.setB(edi, 0);
  const u32 index = static_cast<u32>(static_cast<i32>(static_cast<i16>(ebx & 0xffff)));
  edi = m.d(w2 + index * 4 + 0x1076);
  S(0, edi);
  m.setW(edi + 0x10, static_cast<u16>(m.w(edi + 0x10) - 0x1770));
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2fe8e: puts the event at [0] on the world's queue (a ring of 64 pairs at the address in world +0x2a1e, the write place in +0x2a1a).
// 3007a: does what an event's first byte says (its low three bits): 2 tells 9f2c, 4 tells 2f85c, 5 tells 9f88, the others nothing.
// ---------------------------------------------------------------------------------------------------------------------------------
void eventQueue(Space& m, Regs& r) {
  (void)r;
  const u32 W = m.d(0x14);
  const u32 ring = m.d(W + 0x2a1e);
  m.setD(4, ring);
  u32 ebp = (m.d(0x28) & 0xffff0000u) | m.w(W + 0x2a1a);
  m.setD(0x28, ebp);
  const u32 at = ring + static_cast<u32>(static_cast<i32>(static_cast<i16>(ebp & 0xffff))) * 4;
  m.setD(at, m.d(0));
  m.setD(at + 4, 0);
  m.setW(W + 0x2a1a, static_cast<u16>((m.w(W + 0x2a1a) + 1) & 0x3f));
}

void eventAct(Space& m, Regs& r) {
  const u32 saved24 = m.d(0x24), saved20 = m.d(0x20);
  const u32 pointer = m.d(0);
  const u32 kind = m.b(pointer) & 7;
  u32 target = 0;
  if (kind == 2) target = 0x9f2c; else if (kind == 4) target = 0x2f85c; else if (kind == 5) target = 0x9f88;
  m.setD(0x20, (saved20 & 0xffff0000u) | (m.w(0x300b9 + kind * 2) & 0xffff));
  if (target) {
    Regs c;
    c.esi() = saved24;
    c.ebp() = pointer;
    c.edi() = static_cast<u32>(static_cast<i32>(static_cast<i16>(m.w(0x300b9 + kind * 2))));
    c.ebx() = m.d(0x20);
    c.ecx() = 0x300b9 + c.edi();
    c.r[Regs::ESP] = r.r[Regs::ESP] - 8;
    c.flags = r.flags;
    m.call(target, c);
  }
  m.setD(0x20, saved20);
  m.setD(0x24, saved24);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2fd11 and 2fbbf: add points to the player's score. The score is packed decimal, six bytes, kept in the record at world +0xd76 (the
// place named by +8, or +0x10 and again 8 bytes lower for 2fbbf, which counts the points twice: for the game and for the bonus); the points
// are at [0xc]. Both go through `adc` and `daa` byte by byte, so the carry out of the sixth byte (a score that has overflowed) is the
// flag they leave. They leave [0xc] six (2fbbf: fourteen) lower, which is where the next points are read from.
// ---------------------------------------------------------------------------------------------------------------------------------
static void scoreAdd(Space& m, Regs& r, u32 offset, int blocks) {
  m.setB(0x2f35b, 0xff);
  const u32 saved10 = m.d(0x10), saved0 = m.d(0);
  const u32 W = m.d(0x14);
  r.ebp() = W;
  const u32 record = m.d(W + 0xd76);
  m.setD(0x10, record);
  m.setD(0, record + offset);
  Decimal d{r.flags};
  d.f &= ~CF;
  for (int b = 0; b < blocks; b++) {
    if (b > 0) {
      m.setD(0xc, m.d(0xc) - 2);
      m.setD(0, m.d(0) - 2);
    }
    addPoints(m, d, m.d(0xc), m.d(0));
    m.setD(0xc, m.d(0xc) - 6);
    m.setD(0, m.d(0) - 6);
  }
  r.flags = d.f;
  r.esi() = saved0;
  r.edi() = saved10;
  m.setD(0, saved0);
  m.setD(0x10, saved10);
}

void scoreAddOnce(Space& m, Regs& r) { scoreAdd(m, r, 8, 1); }
void scoreAddTwice(Space& m, Regs& r) { scoreAdd(m, r, 0x10, 2); }


// ---------------------------------------------------------------------------------------------------------------------------------
// The handlers of the trigger kinds (the jump table at 2c3dd), the ones the tables use so far:
//  1 (2c4b5): a target is hit: the object holds the target's byte (+0x68), the byte takes the object's kind, the points (record +0x1e,
//     or +0x26 when a lamp bit was already set) are scored, and the event of the record (+2 to do, +6 to queue) is sent on.
//  0 (2c59c): the same for a target that is taken only once a ball has gone through its gate (+0xd2f), with the queueing of +0x2912 or +0x2916.
//  2, 3 and 15 (2c462, 2c40f, 2c41a): change which list of areas the object looks at (its +0x50 to +0x64 are loaded from the world's
//     +0x28be or +0x28a6) and whether it is "up" (+8).
// ---------------------------------------------------------------------------------------------------------------------------------
static void scoreFrom(Space& m, Regs& r, u32 record) {  // 2c54b / 2c6c3: score the points of the record, the event of +2, queue the one of +6
  m.setD(0xc, record + 0x1e);
  { Regs c; c.r[Regs::ESP] = r.r[Regs::ESP] - 4; c.flags = r.flags; m.call(0x2fbbf, c); }
}
static void sendEvents(Space& m, Regs& r) {  // 2c55f / 2c6d7
  u32 rec = m.d(4);
  u32 e = m.d(rec + 2);
  m.setD(0x20, e);
  if (e != 0) { m.setD(0, e); Regs c; c.r[Regs::ESP] = r.r[Regs::ESP] - 4; c.flags = r.flags; m.call(0x3007a, c); }
  rec = m.d(4);
  e = m.d(rec + 6);
  m.setD(0x20, e);
  if (e != 0) { m.setD(0, e); Regs c; c.r[Regs::ESP] = r.r[Regs::ESP] - 4; c.flags = r.flags; m.call(0x2fe8e, c); }
}
static void lampBitScore(Space& m, Regs& r, u32 ecx, u32 edx) {  // 2c4f2 / 2c670: the record names a byte of lamp bits (+0xa)
  const u32 W = m.d(0x14);
  u32 cx = (ecx & 0xffff0000u) | m.w(W + 0xd72);
  m.setD(0x20, cx);
  const u32 bit = cx & 7;
  const bool old = m.b(edx) >> bit & 1;
  m.setB(edx, static_cast<u8>(m.b(edx) | 1 << bit));
  Regs c;
  c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
  c.flags = r.flags;
  if (!old) {
    m.setD(0x20, (m.d(0x20) & 0xffff0000u) | 0xc);
    m.call(0x2ecce, c);
    scoreFrom(m, r, m.d(4));
  } else {
    cx = (cx & 0xffff0000u) | 8;
    m.setD(0x20, cx);
    m.call(0x2ecce, c);
    m.setD(0xc, m.d(4) + 0x26);
    Regs d;
    d.r[Regs::ESP] = r.r[Regs::ESP] - 4;
    d.flags = c.flags;
    m.call(0x2fd11, d);
  }
  sendEvents(m, r);
}

void triggerTarget(Space& m, Regs& r) {  // 1
  const u32 trig = m.d(0);
  const u32 record = m.d(trig + 0xa);
  m.setD(4, record);
  const u32 obj = m.d(0x10);
  m.setD(obj + 0x68, record);
  if (m.b(record) != 0) return;
  m.setB(record, m.b(obj + 0xa));
  const u32 ecx = m.d(record + 0xa);
  m.setD(0x20, ecx);
  m.setD(8, ecx);
  if (ecx != 0) { lampBitScore(m, r, ecx, ecx); return; }
  scoreFrom(m, r, m.d(4));
  sendEvents(m, r);
}

void triggerGate(Space& m, Regs& r) {  // 0
  const u32 trig = m.d(0);
  const u32 record = m.d(trig + 0xa);
  m.setD(4, record);
  const u32 obj = m.d(0x10);
  m.setD(0x20, (m.d(0x20) & 0xffffff00u) | m.b(obj + 0xa));
  if (m.b(obj + 0xa) != m.b(record)) {
    const u32 W = m.d(0x14);
    if (m.b(W + 0xd2f) != 0) {
      m.setD(0, m.d(W + 0x2912));
      m.setD(0x24, (m.d(0x24) & 0xffff0000u) | m.w(W + 0xe38));
      if (m.w(W + 0xe38) != m.w(W + 0xd36)) m.setD(0, m.d(W + 0x2916));
      const u32 saved = m.d(4);
      { Regs c; c.esi() = saved; c.r[Regs::ESP] = r.r[Regs::ESP] - 4; c.flags = r.flags; m.call(0x2fe8e, c); }
      m.setD(4, saved);
    }
    m.setW(W + 0x2a78, 0);
    m.setB(W + 0xd2f, 0);
    const u32 o = m.d(0x10);
    const u32 rec = m.d(4);
    m.setB(rec, m.b(o + 0xa));
    m.setB(W + 0xd3c, 0);
    m.setB(W + 0xd3d, 0);
    m.setB(o + 0xb, 0);
    const u32 ecx = m.d(rec + 0xa);
    m.setD(0x20, ecx);
    m.setD(8, ecx);
    if (ecx != 0) { lampBitScore(m, r, ecx, ecx); return; }
    scoreFrom(m, r, rec);
    sendEvents(m, r);
  }
  releaseHeld(m);
}

void loadAreasIn(Space& m, u32 from, u8 up) {  // 2c41a / 2c467
  const u32 W = m.d(0x14);
  const u32 obj = m.d(0x10);
  for (u32 i = 0; i < 6; i++) m.setD(obj + 0x50 + i * 4, m.d(W + from + i * 4));
  m.setB(obj + 8, up);
}
void triggerAreasA(Space& m, Regs&) { loadAreasIn(m, 0x28a6, 0); }                       // 15
void triggerAreasAHeld(Space& m, Regs&) { releaseHeld(m); loadAreasIn(m, 0x28a6, 0); }  // 3
void triggerAreasB(Space& m, Regs&) { releaseHeld(m); loadAreasIn(m, 0x28be, 0xff); }   // 2


// The modes' scripts: a mode running is a list of steps at [0] (a word at +2 says which step is next, relative to the list). 2cef1 takes
// the next one (2cf60 when there is none: the mode is over), 2cf90 clears the modes' state.
static void modeReset(Space& m, Regs& r, u32 W) {  // 2cf90
  r.esi() = W;
  m.setD(W + 0xd66, 0);
  m.setW(W + 0xd62, 0);
  m.setW(W + 0xd6a, 0);
  m.setB(W + 0xd50, 0);
  m.setB(W + 0xd4f, 0);
  m.setB(W + 0xd51, 0);
}

static void modeStep(Space& m, Regs& r, u32 W) {  // 2cef1
  r.esi() = W;
  m.setB(W + 0xd50, 0);
  m.setD(W + 0xd66, 0);
  const u32 edi = m.d(0);
  u32 ebp = (m.d(0x20) & 0xffff0000u) | m.w(edi + 2);
  const u32 ebx = static_cast<u32>(static_cast<i32>(static_cast<i16>(ebp & 0xffff)));
  const u32 ecx = edi + ebx + 4;
  m.setD(4, ecx);
  ebp = (ebp & 0xffff0000u) | m.w(ecx);
  m.setD(0x20, ebp);
  if ((ebp & 0xffff) != 0) {
    const u32 step = static_cast<u32>(static_cast<i32>(static_cast<i16>(ebp & 0xffff)));
    const u32 edx = step * 4 + 0x2d18f;
    const u32 first = static_cast<u32>(static_cast<i32>(m.sw(edx)));
    m.setD(0x20, first);
    const u32 second = static_cast<u32>(static_cast<i32>(m.sw(edx + 2)));
    m.setD(0x24, second);
    m.setW(edi + 2, static_cast<u16>(m.w(edi + 2) + (second & 0xffff)));
    const u32 target = static_cast<u32>(static_cast<i32>(static_cast<i16>(first & 0xffff))) + 0x2d193;
    Regs c;
    c.edi() = edi; c.ebp() = first; c.esi() = second; c.ebx() = first; c.ecx() = ecx; c.edx() = target; c.eax() = r.eax();
    c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
    c.flags = r.flags;
    m.call(target, c);
    for (int i = 0; i < 8; i++) if (i != Regs::ESP) r.r[i] = c.r[i];
    r.flags = c.flags;
    return;
  }
  m.setW(m.d(0) + 2, 0);  // 2cf60: no step left
  m.setD(W + 0xd5e, 0);
  m.setD(W + 0x2a5c, 0);
  m.setD(W + 0x2a58, 0);
  modeReset(m, r, W);
}

// 12 (2cedd, entered in the middle of a routine): with no mode waiting (edi is zero) clears the modes' state, else starts it (2ceeb).
void triggerResetModes(Space& m, Regs& r) {
  m.setD(0x20, r.edi());
  r.logicFlags(r.edi());
  const u32 W = m.d(0x14);
  if (r.edi() == 0) { modeReset(m, r, W); return; }
  m.setD(0, r.edi());
  modeStep(m, r, W);
}

// 6 (2c3ed, entered in the middle of releaseHeld with esi as the caller left it: the object's address in the original's own use, but
// the trigger code reaches it with esi = [0x24], so what it reads at esi+0x68 is whatever lies there): lets go of the held byte.
void triggerRelease(Space& m, Regs& r) {
  const u32 edi = m.d(r.esi() + 0x68);
  r.edi() = edi;
  m.setD(0x20, edi);
  r.logicFlags(edi);
  if (edi == 0) return;
  m.setD(0, edi);
  r.ebp() = edi;
  m.setB(edi, 0);
  m.setD(r.esi() + 0x68, 0);
}


// 2ecce: notes that the area record at [8] has been lit (bit 0 of its byte +2), once, by putting the number at [0x20] and the record on
// the world's list (the place in world +0x17b8, which moves on six bytes).
void eventNote(Space& m, Regs& r) {
  const u32 saved4 = m.d(4);
  const u32 edi = m.d(8);
  const bool old = m.b(edi + 2) & 1;
  m.setB(edi + 2, m.b(edi + 2) | 1);
  r.edi() = edi;
  r.ebp() = old ? 0xffffffffu : 0;
  r.flags &= ~(CF | PF | AF | ZF | SF | OF);
  r.flags |= old ? (CF | AF | SF | PF) : (ZF | PF);
  if (!old) {
    const u32 W = m.d(0x14);
    r.ebx() = W;
    u32 esi = m.d(W + 0x17b8);
    const u32 ecx = m.d(0x20);
    r.ecx() = ecx;
    m.setW(esi, static_cast<u16>(ecx));
    esi += 2;
    m.setD(esi, edi);
    esi += 4;
    m.setD(4, esi);
    m.setD(W + 0x17b8, esi);
  }
  r.esi() = saved4;
  m.setD(4, saved4);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2e82f and 2e8cd: the lamps that are on for a time. World +0x2a32 heads a list of records linked by their +0x30. For each, a word at
// +0x2e counts down; when it runs out (or the lamp is not wanted by the player in [0x38], bit 0-7), the record is cleared (2e82f: the
// linked record's bit, its +2 low bits, +1 to 0xff, +3 and +4 to 0) and taken off the list; when it is there, the record's own
// follower (+4) gets the player's bits (+0, +2, +4). The player's number is world +0xd72 and the one after it, the table's mode bits at +0x50.
// ---------------------------------------------------------------------------------------------------------------------------------
void lampClear(Space& m, Regs& r) {  // 2e82f
  (void)r;
  const u32 saved4 = m.d(4), saved20 = m.d(0x20);
  const u32 ebp = m.d(8);
  const u32 edi = m.d(ebp + 4);
  m.setD(0x20, edi);
  if (edi != 0) {
    m.setD(4, edi);
    const u32 ecx = m.d(0x38) & 7;
    m.setB(edi, static_cast<u8>(m.b(edi) & ~(1u << ecx)));
    m.setB(edi + 2, m.b(edi + 2) & 0xfc);
    m.setB(edi + 1, 0xff);
    m.setB(edi + 3, 0);
    m.setB(edi + 4, 0);
  }
  m.setD(0x20, saved20);
  m.setD(4, saved4);
}

void lampTimers(Space& m, Regs& r) {  // 2e8cd
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto sx = [](u32 x) { return static_cast<i32>(static_cast<i16>(x & 0xffff)); };
  const u32 W = V(0x14);
  u32 edi = m.d(W + 0x2a32);
  S(0x20, edi);
  if (edi == 0) return;
  S(0x34, (V(0x34) & 0xffff0000u) | m.w(W + 0x50));
  S(0x38, static_cast<u32>(sx(m.w(W + 0xd72))));
  S(0x3c, static_cast<u32>(sx(m.w(W + 0xd74))));
  S(4, 0);
  auto callClear = [&]() { Regs c; c.r[Regs::ESP] = r.r[Regs::ESP] - 4; c.flags = r.flags; m.call(0x2e82f, c); };
  auto bit = [&](u32 at, u32 n) { return (m.b(at) >> (n & 7)) & 1; };
  for (;;) {
    u32 rec = V(0x20);
    S(0, rec);
    const u32 player = V(0x38);
    enum { Rest, Cleared, Pass } state = Rest;
    bool toTimeout = false;  // the first part (2ea47) is run instead
    if (!bit(rec + 1, player)) {
      state = Cleared;  // 2e956
    } else if (sx(m.w(rec + 0x2e)) < 0) {
      toTimeout = true;
    } else if (m.w(rec + 0x2e) != 0) {
      // 2ea0c: count down
      const u32 esi = V(0);
      m.setW(esi + 0x2e, static_cast<u16>(m.w(esi + 0x2e) - 1));
      const u32 ediv = V(0x34);
      if ((ediv & 0xffff) < m.w(esi + 0x2e)) {
        toTimeout = true;
      } else {
        S(8, esi);
        if (m.d(W + 0xd5e) != 0 && bit(esi, 4)) { state = Pass; }
        else { callClear(); state = Pass; }
      }
    } else {
      m.setB(rec + 1, static_cast<u8>(m.b(rec + 1) & ~(1u << (player & 7))));
      state = Cleared;
    }
    if (toTimeout) {
      // 2ea47
      const u32 ebp = V(0);
      if (bit(ebp + 2, player)) state = Pass;
      else if (m.d(W + 0xd5e) != 0 && (m.b(ebp) >> 4 & 1)) state = Pass;
      else {
        const u32 esi = V(0);
        const u32 next = m.d(esi + 4);
        S(0x20, next);
        if (next != 0) {
          S(8, next);
          m.setB(next, static_cast<u8>(m.b(next) | (V(0x3c) & 0xff)));
          m.setB(next + 2, m.b(next + 2) | 2);
          m.setB(next + 4, 8);
        }
        state = Pass;
      }
    }
    if (state == Cleared) {
      const u32 esi = V(0);
      m.setW(esi + 0x2e, 0);
      S(8, esi);
      callClear();
      const u32 e2 = V(0);
      m.setB(e2, static_cast<u8>(m.b(e2) & ~4u));
      edi = m.d(e2 + 0x30);
      S(0x20, edi);
      if (edi != 0) {  // 2e984 (not seen)
        const u32 ebp = V(4);
        if (ebp != 0) { m.setD(ebp + 0x30, edi); m.setD(e2 + 0x30, 0); }
        else { m.setD(W + 0x2a32, V(0x20)); m.setD(V(0) + 0x30, 0); }
        continue;
      }
      const u32 last = V(4);
      if (last == 0) { m.setD(W + 0x2a32, 0); m.setD(W + 0x2a36, 0); return; }
      m.setD(last + 0x30, 0);
      m.setD(W + 0x2a36, last);
      return;
    }
    // 2eaa9
    const u32 esi = V(0);
    S(4, esi);
    const u32 ebp = m.d(esi + 0x30);
    S(0x20, ebp);
    if (ebp == 0) return;
  }
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2cb69: the world's list of timed records (+0x28e6): a word at +0x26 counts down, and when it reaches zero the record's +0x28 and +0x2c
// become its +0x30 and +0x34 and +0x38, +0x3c are cleared.
// 2eac9: the world's list of moving records (+0x290e); only the case of none being active has been seen.
// 2cd3c: the game's modes: with no mode running (+0xd50) a waiting mode (+0xd5e) is started by 2cedd; the other cases have not been seen.
// ---------------------------------------------------------------------------------------------------------------------------------
void timedRecords(Space& m, Regs&) {  // 2cb69
  const u32 W = m.d(0x14);
  m.setD(0, m.d(W + 0x28e6));
  for (;;) {
    u32 at = m.d(0);
    const u32 rec = m.d(at);
    m.setD(0x20, rec);
    at += 4;
    m.setD(0, at);
    if (rec == 0) return;
    m.setD(4, rec);
    if (m.w(rec + 0x26) == 0) continue;
    const u16 left = static_cast<u16>(m.w(rec + 0x26) - 1);
    m.setW(rec + 0x26, left);
    if (left != 0) continue;
    m.setD(rec + 0x30, m.d(rec + 0x28));
    m.setD(rec + 0x34, m.d(rec + 0x2c));
    m.setD(rec + 0x38, 0);
    m.setD(rec + 0x3c, 0);
  }
}

void movingRecords(Space& m, Regs&) {  // 2eac9
  const u32 W = m.d(0x14);
  m.setD(0, m.d(W + 0x290e));
  for (;;) {
    u32 at = m.d(0);
    const u32 rec = m.d(at);
    m.setD(0x20, rec);
    at += 4;
    m.setD(0, at);
    if (rec == 0) return;
    m.setD(4, rec);
    if (m.b(rec) == 0) continue;
    // An active record moves a number (six packed bytes at +0xa, whose upper parts are the dwords at +2 and +6) by its step (+0x22), up (bit 0 of +1 clear)
    // or down, until it reaches its end (+0x12, +0x16) and stops there.
    Decimal d{0};
    bool clamp;
    if (!(m.b(rec + 1) & 1)) {
      addPoints(m, d, rec + 0x22, rec + 0xa);
      clamp = !(m.d(rec + 2) < m.d(rec + 0x12)) && !(m.d(rec + 6) < m.d(rec + 0x16));
      m.setD(0x20, m.d(rec + 2));
      m.setD(0x24, m.d(rec + 6));
    } else {
      subPoints(m, d, rec + 0x22, rec + 0xa);
      m.setD(0x20, m.d(rec + 2));
      m.setD(0x24, m.d(rec + 6));
      clamp = (d.f & Decimal::CF_) || !(m.d(rec + 2) > m.d(rec + 0x12) || (!(m.d(rec + 2) > m.d(rec + 0x12)) && m.d(rec + 6) > m.d(rec + 0x16)));
    }
    if (clamp) {
      m.setD(rec + 2, m.d(rec + 0x12));
      m.setD(rec + 6, m.d(rec + 0x16));
      m.setB(rec, 0);
    }
  }
}

void modes(Space& m, Regs& r) {  // 2cd3c
  const u32 W = m.d(0x14);
  m.setD(0x38, static_cast<u32>(static_cast<i32>(m.sw(W + 0xd72))));
  m.setD(0x3c, static_cast<u32>(static_cast<i32>(m.sw(W + 0xd74))));
  if (m.b(W + 0x2a74) != 0) throw std::runtime_error("illusions: 2cfc8 never seen");
  if (m.b(W + 0xd2e) != 0) {  // the last ball is gone: the modes' state can be cleared
    const u32 cx = (m.d(0x20) & 0xffff0000u) | static_cast<u16>(m.w(W + 0xd3a) + m.w(W + 0xd32));
    m.setD(0x20, cx);
    if ((cx & 0xffff) <= 1) { m.setB(W + 0xd2e, 0); m.setB(W + 0xd51, 0xff); }
  }
  auto start = [&](u32 modeList) {  // 2ced1
    Regs c;
    c.esi() = W;
    c.edi() = modeList;
    c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
    c.flags = r.flags;
    m.call(0x2cedd, c);
  };
  if (m.b(W + 0xd50) == 0) { start(m.d(W + 0xd5e)); return; }
  auto reuse = [&]() {  // 2ce98: the waiting mode's step is set from +0xd6a
    const u32 list = m.d(W + 0xd5e);
    m.setD(0x20, list);
    if (list == 0) { Regs c; modeReset(m, c, W); return; }
    m.setD(0, list);
    m.setW(list + 2, m.w(W + 0xd6a));
    m.setW(W + 0xd6a, 0);
    Regs c;
    c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
    c.flags = r.flags;
    modeStep(m, c, W);
  };
  if (m.b(W + 0xd51) != 0) {  // 2ce4f
    m.setD(0x24, (m.d(0x24) & 0xffff0000u) | m.w(W + 0xd6c));
    if (m.w(W + 0xd6c) == 0) { reuse(); return; }
    const u32 list = m.d(W + 0xd5e);
    m.setD(0x20, list);
    if (list == 0) { Regs c; modeReset(m, c, W); return; }
    m.setD(0, list);
    m.setW(list + 2, m.w(W + 0xd6c));
    m.setW(W + 0xd6c, 0);
    Regs c;
    c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
    c.flags = r.flags;
    modeStep(m, c, W);
    return;
  }
  m.setD(0x24, (m.d(0x24) & 0xffff0000u) | m.w(W + 0xd62));
  const i32 left = static_cast<i16>(m.w(W + 0xd62));
  if (left == 0) { reuse(); return; }
  if (left > 0) {  // 2cddd: count down, and the share of the mode's time left is kept for the display
    const u16 d = static_cast<u16>(left - 1);
    m.setW(W + 0xd62, d);
    const u32 value = static_cast<u32>(static_cast<i32>(static_cast<i16>(d)));
    const u32 divisor = m.w(W + 0x50);
    if (divisor == 0) throw std::runtime_error("illusions: division by zero at 2cdf2");
    const u32 quotient = value / divisor, remainder = value % divisor;
    if (quotient > 0xffff) throw std::runtime_error("illusions: division overflow at 2cdf2");
    const u32 edx = (remainder << 16) | quotient;
    m.setD(0x24, edx);
    u32 ebp = m.d(0x20);  // (the original's ebp: its low word becomes di)
    (void)ebp;
    const u32 bx = edx & 0xffff;
    m.setB(W + 0x2a6f, static_cast<u8>(bx));
    m.setB(W + 0x2a6e, static_cast<u8>(bx >> 8));
  }
  // 2ce18: a mode waiting for its player
  const u32 list = m.d(W + 0xd66);
  m.setD(0x20, list);
  if (list == 0) return;
  m.setD(4, list);
  const u32 player = m.d(0x38) & 7;
  if (!(m.b(list + 1) >> player & 1)) { start(m.d(W + 0xd5e)); }
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2b3be: the number of the extra display (world +0xd70, at most 8) follows the keys: with the second key group down (+0xd30), the
// bytes from +0xe88 down to +0xe81 are cleared; the first one found set sets the number to its index plus one (2b435), or the end of
// the scan with the key +0xee2 adds one (2b463).
// ---------------------------------------------------------------------------------------------------------------------------------
void keyLevels(Space& m, Regs&) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  const u32 W = V(0x14);
  if (m.b(W + 0xd30) != 0) {
    S(0x20, 7);
    S(0, W + 0xe81);
    for (;;) {
      u32 esi = V(0x20);
      const u32 edi = static_cast<u32>(static_cast<i32>(static_cast<i16>(esi & 0xffff)));
      const u32 base = V(0);
      if (m.b(base + edi) != 0) {  // 2b435
        m.setB(base + edi, 0);
        esi = (esi & 0xffff0000u) | ((esi + 1) & 0xffff);
        S(0x20, esi);
        m.setW(V(0x14) + 0xd70, static_cast<u16>(esi));
        break;
      }
      m.setB(base + edi, 0);
      const bool borrow = (esi & 0xffff) == 0;
      esi = (esi & 0xffff0000u) | ((esi - 1) & 0xffff);
      S(0x20, esi);
      if (borrow) {
        S(0x20, 0);
        const u32 w2 = V(0x14);
        if (m.b(w2 + 0xee2) != 0) {  // 2b42c (not seen)
          m.setB(w2 + 0xee2, 0);
          esi = V(0x20);
          esi = (esi & 0xffff0000u) | ((esi + 1) & 0xffff);
          S(0x20, esi);
          const u32 w3 = V(0x14);
          m.setW(w3 + 0xd70, static_cast<u16>(m.w(w3 + 0xd70) + (esi & 0xffff)));
        }
        break;
      }
    }
  }
  const u32 w4 = V(0x14);
  if (m.w(w4 + 0xd70) > 8) m.setW(w4 + 0xd70, 8);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 301c9 (which ends in 29813): the view follows the ball. The distance between the wanted place (world +0xd5c) and the view (+0xd58, less
// the offset +0xd52) is divided by the table's follow rate (+0xe3c); the view (+0xd58, limited by +0xd54) moves that much, the result is kept
// in +0x9a, and the line the screen starts at (the word at bad2) is made from the view plus the scroll (+0xd4c) times 0x54 plus 0x1500.
// ---------------------------------------------------------------------------------------------------------------------------------
void cameraFollow(Space& m, Regs&) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto lo = [](u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); };
  auto sx = [](u32 x) { return static_cast<i32>(static_cast<i16>(x & 0xffff)); };
  const u32 W = V(0x14);
  u32 edi = lo(V(0x20), m.w(W + 0xd5c));
  u32 ebp = lo(V(0x24), m.w(W + 0xd58));
  S(0x24, ebp);
  edi = lo(edi, edi - ebp);
  edi = lo(edi, edi - m.w(W + 0xd52));
  const i32 dividend = sx(edi);
  const i32 divisor = sx(m.w(W + 0xe3c));
  if (divisor == 0) throw std::runtime_error("illusions: division by zero at 30203");
  const i32 q = dividend / divisor, rem = dividend % divisor;
  if (q > 32767 || q < -32768) throw std::runtime_error("illusions: division overflow at 30203");
  edi = (static_cast<u32>(rem) << 16) | (static_cast<u32>(q) & 0xffff);
  S(0x20, edi);
  if (edi & 0x8000) {  // the view is behind
    if (sx(ebp) > 0x20) {}
    else { edi = lo(edi, static_cast<u32>(sx(edi) >> 1)); S(0x20, edi); }
    const u32 si = V(0x20);
    const u16 v = static_cast<u16>(m.w(W + 0xd58) + (si & 0xffff));
    m.setW(W + 0xd58, v);
    if (v & 0x8000) m.setW(W + 0xd58, 0);
  } else {
    u32 e28 = lo(V(0x28), m.w(W + 0xd54));
    e28 = lo(e28, e28 - ebp);
    S(0x28, e28);
    if (!((e28 & 0xffff) > 0xffce)) {
      u32 ebx = V(0x20);
      ebx = lo(ebx, static_cast<u32>(sx(ebx) >> 1));
      S(0x20, ebx);
      m.setW(W + 0xd58, static_cast<u16>(m.w(W + 0xd58) + (ebx & 0xffff)));
      e28 = lo(e28, m.w(W + 0xd54));
      S(0x28, e28);
      if (!((e28 & 0xffff) > m.w(W + 0xd58))) m.setW(W + 0xd58, static_cast<u16>(e28));
    }
  }
  edi = lo(V(0x20), m.w(W + 0xd58));
  S(0x20, edi);
  m.setW(W + 0x9a, static_cast<u16>(edi));
  edi = lo(edi, edi + m.w(W + 0xd4c));
  S(0x20, edi);
  ebp = lo(V(0x24), m.w(W + 0xd4a));
  S(0x24, ebp);
  // 29813
  u32 ebx = V(0x20);
  ebx = lo(ebx, (ebx & 0xffff) * 0x54);
  ebx = lo(ebx, ebx + 0x1500);
  m.setW(0xbad2, static_cast<u16>(ebx));
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2cbcf: the countdowns of the table's lists. Two lists of word offsets (world +0x28d6, +0x28da) name bytes (+1 of a record at the
// start of the list's block) that go down by one while above zero; two lists of records (+0x28b6, +0x28ce) have their byte +2 go down
// while their word at +0 is zero.
// ---------------------------------------------------------------------------------------------------------------------------------
void countdowns(Space& m, Regs&) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  const u32 W = V(0x14);
  for (u32 which : {0x28d6u, 0x28dau}) {
    const u32 base = m.d(W + which);
    S(0, base);
    S(4, base);
    for (;;) {
      const u32 at = V(0);
      const u32 edi = (V(0x20) & 0xffff0000u) | m.w(at);
      S(0x20, edi);
      S(0, at + 2);
      if ((edi & 0xffff) == 0) break;
      const u32 index = static_cast<u32>(static_cast<i32>(static_cast<i16>(edi & 0xffff)));
      const u32 block = V(4);
      if (m.b(block + index + 1) != 0) m.setB(block + index + 1, static_cast<u8>(m.b(block + index + 1) - 1));
    }
  }
  for (u32 which : {0x28b6u, 0x28ceu}) {
    S(0, m.d(W + which));
    for (;;) {
      const u32 at = V(0);
      const u32 rec = m.d(at);
      S(0x20, rec);
      S(0, at + 4);
      if (rec == 0) break;
      S(4, rec);
      if (m.w(rec) != 0) continue;
      if (m.b(rec + 2) == 0) continue;
      m.setB(rec + 2, static_cast<u8>(m.b(rec + 2) - 1));
    }
  }
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2c7fc: what an object has just touched (the word at its +0x6c, set by the step, or negative for nothing) names an entry in the list
// at its +0x60: a record whose first word says which kind of event it is (a jump table at 2c8bc; the original's own code is called
// for the kinds not ported yet). 2c8c2 is the kind 0: the object scores the record (+0x12, or +0x1a when its lamp bit was set), its
// events (+8 to do, +0x1a and +0x10 to queue) are sent on.
// ---------------------------------------------------------------------------------------------------------------------------------
void touchedKind0(Space& m, Regs& r) {  // 2c8c2
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto V = [&](u32 o) { return m.d(o); };
  auto call = [&](u32 entry) { Regs c; c.r[Regs::ESP] = r.r[Regs::ESP] - 4; c.flags = r.flags; m.call(entry, c); };
  const u32 esi0 = V(0x20);
  const u32 rec = V(0);
  if ((esi0 & 0xffff) < 0x20) {
    if (m.b(rec + 2) != 0) return;
    m.setB(rec + 2, 6);
  }
  const u32 edi = m.d(rec + 0xc);
  S(4, edi);
  u32 ebp = m.d(rec + 4);
  S(0x20, ebp);
  bool lampSet = false;
  if (ebp != 0) {
    S(8, ebp);
    const u32 W = V(0x14);
    ebp = (ebp & 0xffff0000u) | m.w(W + 0xd72);
    S(0x20, ebp);
    const u32 bit = ebp & 7;
    const u32 target = V(8);
    const bool old = m.b(target) >> bit & 1;
    m.setB(target, static_cast<u8>(m.b(target) | 1 << bit));
    if (!old) {
      S(0x20, (V(0x20) & 0xffff0000u) | 0xc);
      call(0x2ecce);
    } else {
      lampSet = true;
      S(0x20, (ebp & 0xffff0000u) | 8);
      call(0x2ecce);
      S(0xc, V(4) + 0x1a);
      call(0x2fd11);
    }
  }
  if (!lampSet) {
    S(0xc, V(4) + 0x12);
    call(0x2fbbf);
  }
  S(0xc, V(0));
  const u32 ev = m.d(V(0) + 8);
  S(0x20, ev);
  if (ev != 0) { S(0, ev); call(0x3007a); }
  const u32 q = m.d(V(4) + 0x1a);
  S(0x20, q);
  if (q != 0) { S(0, q); call(0x2fe8e); }
  const u32 q2 = m.d(V(0xc) + 0x10);
  S(0x20, q2);
  if (q2 != 0) { S(0, q2); call(0x2fe8e); }
}

void touchedEvents(Space& m, Regs& r) {  // 2c7fc
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto V = [&](u32 o) { return m.d(o); };
  u32 W = V(0x14);
  S(8, W + 0x1046);
  const u32 count = m.w(W + 0xd32);
  m.setW(W + 0xd34, static_cast<u16>(count));
  if (count == 0) return;
  for (;;) {
    u32 at = V(8);
    const u32 obj = m.d(at);
    S(0x10, obj);
    at += 4;
    S(8, at);
    if (m.b(obj + 9) == 0) {
      u32 ebp = (V(0x20) & 0xffff0000u) | m.w(obj + 0x6c);
      S(0x20, ebp);
      if (!(ebp & 0x8000)) {
        const u32 list = m.d(obj + 0x60);
        S(0, list);
        const u32 index = static_cast<u32>(static_cast<i32>(static_cast<i16>(ebp & 0xffff)));
        const u32 rec = m.d(list + index * 4);
        S(0x24, rec);
        if (rec != 0) {
          S(0, rec);
          u32 esi = (V(0x28) & 0xffff0000u) | m.w(rec);
          const u32 saved8 = V(8);
          const u32 kindIndex = static_cast<u32>(static_cast<i32>(static_cast<i16>(esi & 0xffff)));
          esi = (esi & 0xffff0000u) | m.w(0x2c8bc + kindIndex * 2);
          S(0x28, esi);
          const u32 target = 0x2c8bc + static_cast<u32>(static_cast<i32>(static_cast<i16>(esi & 0xffff)));
          Regs c;
          c.esi() = esi; c.edi() = target; c.ebx() = rec; c.ebp() = ebp;
          c.ecx() = static_cast<u32>(static_cast<i32>(static_cast<i16>(esi & 0xffff)));
          c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
          c.flags = r.flags;
          m.call(target, c);
          S(8, saved8);
        }
      }
    }
    W = V(0x14);
    const u16 left = static_cast<u16>(m.w(W + 0xd34) - 1);
    m.setW(W + 0xd34, left);
    if (left == 0) return;
  }
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2ef7a: the animation records. A list of records (the pointer at world +0x16ae continues where the last frame stopped, 0x20 records at
// most a frame, 8 of them shown or hidden) is walked, each with a chain of later ones (+0x10). A record with bit 1 of +2 set counts its
// byte +3 down and flips +1 when it runs out, reloading it from +4. A record that is on (+1) and meant for the player shown (+0, +5
// against the player's bit) is switched on in the table of bytes at world +0x16b2 (drawn by 28fba); one that is off is switched off (28ff8).
// ---------------------------------------------------------------------------------------------------------------------------------
void animations(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto lo = [](u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); };
  auto sx = [](u32 x) { return static_cast<u32>(static_cast<i32>(static_cast<i16>(x & 0xffff))); };
  auto call = [&](u32 entry) { Regs c; c.r[Regs::ESP] = r.r[Regs::ESP] - 4; c.flags = r.flags; m.call(entry, c); };
  u32 W = V(0x14);
  S(0xc, m.d(W + 0x16ae));
  S(0x38, lo(V(0x38), m.w(W + 0x16ac)));
  S(0x30, 0x20);
  S(0x34, lo(V(0x34), m.w(W + 0xd72)));
  S(0x3c, 8);
  enum { Next, Record, Chain, Finish } go = Next;
  for (;;) {
    if (go == Next) {  // 2efc6
      W = V(0x14);
      m.setW(W + 0x16ac, static_cast<u16>(V(0x38)));
      if (V(0x30) & 0x8000) go = Finish;
      else {
        S(0x2c, 0);
        u32 at = V(0xc);
        u32 rec = m.d(at);
        S(0x20, rec);
        S(0xc, at + 4);
        if (rec != 0) { go = Record; }
        else {
          const u32 list = m.d(W + 0x28de);
          S(0x38, 0xffffffffu);
          m.setW(W + 0x16ac, 0xffff);
          rec = m.d(list);
          S(0x20, rec);
          S(0xc, list + 4);
          if (rec == 0) { S(0xc, V(0xc) - 4); go = Finish; }  // 2f1d6
          else go = Record;
        }
      }
    }
    if (go == Finish) break;
    if (go == Record) {  // 2f044
      const u32 obj = V(0x20);
      S(0x10, obj);
      S(0, m.d(obj));
      go = Chain;
    }
    if (go == Chain) {  // 2f05a
      S(0x38, lo(V(0x38), V(0x38) + 1));
      u32 edi = V(0);
      if (m.b(edi + 2) & 2) {
        S(0x2c, 0xffffffffu);
        const u8 left = static_cast<u8>(m.b(edi + 3) - 1);
        m.setB(edi + 3, left);
        if (left & 0x80) {
          m.setB(edi + 1, static_cast<u8>(~m.b(edi + 1)));
          m.setB(edi + 3, m.b(edi + 4));
        }
      }
      const u32 esi = V(0);
      bool done = false;  // true when the 8-record limit is reached
      bool skip = false;  // 2f14f
      if (m.b(esi + 1) != 0) {
        u32 ebx = (V(0x20) & 0xffffff00u) | static_cast<u8>(m.b(esi) | m.b(esi + 5));
        S(0x20, ebx);
        const u32 bit = V(0x34) & 0x1f;
        if (ebx >> bit & 1) {
          const u32 index = sx(V(0x38));
          const u32 w = V(0x14);
          if (m.b(w + index + 0x16b2) != 0) skip = true;
          else {
            m.setB(w + index + 0x16b2, 0xff);
            if (!(m.b(esi + 2) & 4)) call(0x28fba);
          }
        } else goto off;
      } else {
      off:
        S(0x2c, 0xffffffffu);
        const u32 index = sx(V(0x38));
        const u32 w = V(0x14);
        if (m.b(w + index + 0x16b2) == 0) skip = true;
        else {
          m.setB(w + index + 0x16b2, 0);
          if (!(m.b(V(0) + 2) & 4)) call(0x28ff8);
        }
      }
      if (!skip) {
        const u32 left = lo(V(0x3c), V(0x3c) - 1);
        S(0x3c, left);
        if ((left & 0xffff) == 0) done = true;
      }
      if (done) { S(0xc, V(0xc) - 4); break; }  // 2f1d6
      S(0x30, lo(V(0x30), V(0x30) - 1));
      const u32 next = m.d(V(0) + 0x10);
      S(0x20, next);
      if (next != 0) { S(0, next); go = Chain; continue; }
      if (V(0x2c) & 0x80) { go = Next; continue; }  // 2f17d
      if (m.b(V(0x10) + 4) & 2) { go = Next; continue; }
      {  // 2f19b: the record's first run: the event it names (+6) is queued, and 2ef17 starts it
        const u32 rec = V(0x10);
        const bool old = m.b(rec + 4) & 1;
        m.setB(rec + 4, static_cast<u8>(m.b(rec + 4) | 1));
        if (old) { go = Next; continue; }
        const u32 ebp = m.d(rec + 6);
        S(0x20, ebp);
        if (ebp != 0) { S(0, ebp); call(0x2fe8e); }
        S(8, V(0x10));
        call(0x2ef17);
        go = Next;
        continue;
      }
    }
  }
  // 2f1e5
  W = V(0x14);
  m.setD(W + 0x16ae, V(0xc));
  const u8 any = static_cast<u8>(m.b(W + 0x2a7c) | m.b(W + 0x2a7b));
  S(0x20, (V(0x20) & 0xffffff00u) | any);
  if (any == 0) { m.setB(W + 0x2a7a, 0); return; }
  if (m.b(W + 0x2a7a) != 0) return;
  m.setB(W + 0x2a7a, 0xff);
  S(0, m.d(W + 0x28de));
  for (;;) {  // 2f235: each chain of records at +0x28de passes its first byte round (the last takes the first's)
    const u32 esi = V(0) - 4;
    S(0, esi);
    const u32 edi = m.d(esi);
    S(0x20, edi);
    if (edi == 0) return;
    u32 ebp = m.d(edi);
    S(4, ebp);
    const u32 ebx = (edi & 0xffffff00u) | m.b(ebp);
    S(0x20, ebx);
    for (;;) {
      const u32 at = V(4);
      const u32 next = m.d(at + 0x10);
      S(0x24, next);
      if (next == 0) break;
      S(8, next);
      m.setB(at, m.b(next));
      S(4, next);
    }
    m.setB(V(4), static_cast<u8>(V(0x20)));
  }
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2d080: the script runner. A script (world +0x2a22) is taken from the queue of 0x40 places at +0x2a1e when none is running, and each
// call runs its next step: a word at the script's +2 says where the step is (relative to its +4); the step's code number indexes a table
// at 2d18f (a word for the routine, a word for how far the script goes on). The step routines are the original's for now.
// ---------------------------------------------------------------------------------------------------------------------------------
void scriptRunner(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto lo = [](u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); };
  auto sx = [](u32 x) { return static_cast<u32>(static_cast<i32>(static_cast<i16>(x & 0xffff))); };
  u32 W = V(0x14);
  u32 edi = m.d(W + 0x2a22);
  S(0x20, edi);
  if (edi == 0) {
    const u32 ebp = lo(V(0x24), m.w(W + 0x2a1c));
    S(0x24, ebp);
    const u32 queue = m.d(W + 0x2a1e);
    edi = m.d(queue + sx(ebp) * 4);
    S(0x20, edi);
    if (edi == 0) return;
    m.setD(queue + sx(ebp) * 4, 0);
    m.setW(W + 0x2a1c, static_cast<u16>((m.w(W + 0x2a1c) + 1) & 0x3f));
    m.setD(W + 0x2a22, edi);
    S(0, edi);
    m.setW(edi + 2, 0);
  }
  const u32 script = V(0x20);
  S(0, script);
  edi = script;
  W = V(0x14);
  S(0x38, sx(m.w(W + 0xd72)));
  S(0x3c, sx(m.w(W + 0xd74)));
  const u32 step = sx(m.w(edi + 2));
  const u32 at = edi + step + 4;
  S(4, at);
  u32 esi = lo(script, m.w(at));
  S(0x20, esi);
  if ((esi & 0xffff) == 0) {  // 2d172: the script is over
    m.setW(V(0) + 2, 0);
    m.setD(V(0x14) + 0x2a22, 0);
    return;
  }
  const u32 entry = sx(esi) * 4 + 0x2d18f;
  esi = sx(m.w(entry));
  S(0x20, esi);
  const u32 ecx = sx(m.w(entry + 2));
  S(0x24, ecx);
  m.setW(edi + 2, static_cast<u16>(m.w(edi + 2) + (ecx & 0xffff)));
  const u32 target = sx(esi) + 0x2d193;
  Regs c;
  c.eax() = sx(esi); c.ebx() = target; c.ecx() = ecx; c.edx() = sx(m.w(W + 0xd74));
  c.esi() = esi; c.edi() = edi; c.ebp() = at;
  c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
  c.flags = r.flags;
  m.call(target, c);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2ed15 = 2ed20 and 2edd8: two lists of blinking lamp chains (the current one at world +0x17b2 and +0x181c, its count of frames left at
// +0x17b6 and +0x1820, the waiting ones stacked from +0x17b8 and +0x1822, six bytes each, ending at the stack's start). Each frame the
// count goes down and the chain is shown (bit 1 of the count picks lit or dark); when the count is out, the chain ends (the first list
// frees its record's bit 0 of +2, the second also takes the players' bits out of the chain) and the next one on the stack starts.
// ---------------------------------------------------------------------------------------------------------------------------------
static void popLampList(Space& m, u32 W, u32 listAt, u32 countAt, u32 stackAt, u32 sentinel) {
  const u32 edi = m.d(W + stackAt);
  m.setD(0, edi);
  if (edi == sentinel) return;
  u32 at = edi - 4;
  const u32 ebp = m.d(at);
  m.setD(W + listAt, ebp);
  at -= 2;
  m.setD(0, at);
  m.setW(W + countAt, m.w(at));
  m.setD(W + stackAt, m.d(W + stackAt) - 6);
}

void lampLists(Space& m, Regs&) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto lo = [](u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); };
  u32 W = V(0x14);
  {  // 2ed20
    u32 edi = m.d(W + 0x17b2);
    S(0x20, edi);
    if (edi == 0) popLampList(m, W, 0x17b2, 0x17b6, 0x17b8, 0xe2fa);
    else {
      S(4, edi);
      const u32 rec = edi;
      edi = lo(edi, m.w(W + 0x17b6));
      S(0x20, edi);
      if ((edi & 0xffff) == 0) {
        m.setD(W + 0x17b2, 0);
        m.setB(V(4) + 2, static_cast<u8>(m.b(V(4) + 2) & ~1));
      } else {
        edi = lo(edi, edi & 2);
        S(0x20, edi);
        if ((edi & 0xffff) != 0) m.setB(rec + 1, 0);
        else m.setB(V(4) + 1, 0xff);
        m.setW(W + 0x17b6, static_cast<u16>(m.w(W + 0x17b6) - 1));
      }
    }
  }
  W = V(0x14);  // 2edd8
  u32 edi = m.d(W + 0x181c);
  S(0x20, edi);
  if (edi == 0) { popLampList(m, W, 0x181c, 0x1820, 0x1822, 0xe364); return; }
  S(4, edi);
  const u32 rec = edi;
  edi = lo(edi, m.w(W + 0x1820));
  S(0x20, edi);
  if ((edi & 0xffff) == 0) {  // 2eeb3
    m.setD(W + 0x181c, 0);
    const u32 e4 = V(4);
    m.setB(e4 + 4, static_cast<u8>(m.b(e4 + 4) & ~1));
    S(8, m.d(e4));
    u32 ebx = lo(V(0x24), m.w(W + 0xd74));
    ebx = lo(ebx, ~ebx);
    S(0x24, ebx);
    for (;;) {
      const u32 at = V(8);
      m.setB(at, static_cast<u8>(m.b(at) & ebx));
      m.setB(at + 5, static_cast<u8>(m.b(at + 5) & ebx));
      m.setB(at + 2, static_cast<u8>(m.b(at + 2) & ~1));
      const u32 next = m.d(at + 0x10);
      S(0x20, next);
      if (next == 0) return;
      S(8, next);
    }
  }
  S(8, m.d(rec));
  edi = lo(edi, edi & 2);
  S(0x20, edi);
  const u8 value = (edi & 0xffff) ? 0 : 0xff;
  for (;;) {
    const u32 at = V(8);
    m.setB(at + 1, value);
    const u32 next = m.d(at + 0x10);
    S(0x20, next);
    if (next == 0) break;
    S(8, next);
  }
  m.setW(W + 0x1820, static_cast<u16>(m.w(W + 0x1820) - 1));
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 308e7: the table's list of timed bytes (world +0x28da: word offsets from the start of the list's block, ending in zero). A byte
// above zero counts down and, on reaching zero, is cleared; a negative one is set to 2; either way the record at +0x16 of the byte's
// address (when there is one) is shown (28e7b, the original's code).
// ---------------------------------------------------------------------------------------------------------------------------------
void timedBytes(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  const u32 W = V(0x14);
  const u32 list = m.d(W + 0x28da);
  S(0x10, list);
  S(0x3c, list);
  for (;;) {
    const u32 base = V(0x3c);
    S(0, base);
    const u32 at = V(0x10);
    u32 ebx = (V(0x20) & 0xffff0000u) | m.w(at);
    S(0x20, ebx);
    S(0x10, at + 2);
    if ((ebx & 0xffff) == 0) return;
    const u32 edi = base + static_cast<u32>(static_cast<i32>(static_cast<i16>(ebx & 0xffff)));
    S(0, edi);
    ebx = (ebx & 0xffffff00u) | m.b(edi);
    S(0x20, ebx);
    const u8 b = m.b(edi);
    if (b == 0) continue;
    if (b & 0x80) {
      m.setB(V(0), 2);
    } else {
      m.setB(edi, static_cast<u8>(b - 1));
      if (b - 1 != 0) continue;
      S(0x20, 0);
      m.setB(edi, 0);
    }
    const u32 rec = m.d(V(0) + 0x16);
    S(0x24, rec);
    if (rec == 0) continue;
    S(0, rec);
    Regs c;
    c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
    c.flags = r.flags;
    m.call(0x28e7b, c);
  }
}


// 2b4ec: the keys that switch the sound (+0xe78) and pause the game (+0xe5f); only the case with neither pressed runs here, the
// pause screen is the shell's in the native table. The byte +0x91 says a frame has been drawn.
void pauseKeys(Space& m, Regs&) {
  const u32 W = m.d(0x14);
  if (m.b(W + 0xe78) != 0) throw std::runtime_error("illusions: 2b4fb never seen");
  if (m.b(W + 0xe5f) != 0) throw std::runtime_error("illusions: 2b51c never seen");
  m.setB(W + 0x91, 0xff);
}

}  // namespace

void loadAreas(Space& m, u32 from, u8 up) { loadAreasIn(m, from, up); }

void addBallRoutines(std::vector<Routine>& into) {
  into.push_back({0x2c4b5, "triggerTarget", triggerTarget, 0, 0, 80});
  into.push_back({0x2c59c, "triggerGate", triggerGate, 0, 0, 120});
  into.push_back({0x2c41a, "triggerAreasA", triggerAreasA, 0, 0, 20});
  into.push_back({0x2c40f, "triggerAreasAHeld", triggerAreasAHeld, 0, 0, 30});
  into.push_back({0x2c462, "triggerAreasB", triggerAreasB, 0, 0, 30});
  into.push_back({0x2cedd, "triggerResetModes", triggerResetModes, 0x40 | 0x20 | 0x80 | kFlagsOut, 0, 15});
  into.push_back({0x2c3ed, "triggerRelease", triggerRelease, 0x20 | 0x80 | kFlagsOut | 0x4, 0, 8});
  into.push_back({0x2ecce, "eventNote", eventNote, 0x40 | 0x80 | 0x20 | 0x08 | 0x02 | kFlagsOut, 0, 12});
  into.push_back({0x2b4ec, "pauseKeys", pauseKeys, 0, 0, 10});
  into.push_back({0x308e7, "timedBytes", timedBytes, 0, 0, 50});
  into.push_back({0x2ed15, "lampLists", lampLists, 0, 0, 40});
  into.push_back({0x2d080, "scriptRunner", scriptRunner, 0, 0, 200});
  into.push_back({0x2ef7a, "animations", animations, 0, 0, 150});
  into.push_back({0x2c7fc, "touchedEvents", touchedEvents, 0, 0, 100});
  into.push_back({0x2c8c2, "touchedKind0", touchedKind0, 0, 0, 100});
  into.push_back({0x2cbcf, "countdowns", countdowns, 0, 0, 70});
  into.push_back({0x301c9, "cameraFollow", cameraFollow, 0, 0, 60});
  into.push_back({0x2b3be, "keyLevels", keyLevels, 0, 0, 30});
  into.push_back({0x2cb69, "timedRecords", timedRecords, 0, 0, 30});
  into.push_back({0x2eac9, "movingRecords", movingRecords, 0, 0, 30});
  into.push_back({0x2cd3c, "modes", modes, 0, 0, 50});
  into.push_back({0x2e82f, "lampClear", lampClear, 0, 0, 25});
  into.push_back({0x2e8cd, "lampTimers", lampTimers, 0, 0, 100});
  into.push_back({0x2fd11, "scoreAddOnce", scoreAddOnce, 0xef | kFlagsOut, 0, 60});
  into.push_back({0x2fbbf, "scoreAddTwice", scoreAddTwice, 0xef | kFlagsOut, 0, 130});
  into.push_back({0x2fe8e, "eventQueue", eventQueue, 0, 0, 15});
  into.push_back({0x3007a, "eventAct", eventAct, 0, 0, 30});
  into.push_back({0x2f2af, "ballLaunch", ballLaunch, 0, 0, 20});
  into.push_back({0x2c1da, "ballTriggers", ballTriggers, 0, 0, 400});
  into.push_back({0x1023e, "ballFrame", ballFrame, 0, 0, 3000});
  into.push_back({0x1048b, "ballFrameEmpty", ballFrameEmpty, 0, 0, 1000});
  into.push_back({0x104a5, "cameraEdges", cameraEdges, 0, 0, 20});
  into.push_back({0x144ad, "ballCamera", ballCamera, 0, 0, 300});
  into.push_back({0x133bf, "ballObjects", ballObjects, 0, 0, 400});
  into.push_back({0x12c20, "ballVelocity", ballVelocity, 0, 0, 450});
  into.push_back({0x10540, "ballStep", ballStep, kFlagsOut, 0, 1500});
  into.push_back({0x1237c, "ballMeets", ballMeets, (1u << Regs::EAX) | kFlagsOut, 0, 333});
  into.push_back({0x29a5a, "ballBackToStart", ballBackToStart, 0xff & ~(1u << Regs::ESP), 0, 36});
  into.push_back({0x2c467, "objectTakesWorldSix", objectTakesWorldSix, 0xff & ~(1u << Regs::ESP), 0, 16});
  into.push_back({0x12864, "ballAgainstBitmap", ballAgainstBitmap, 0xff & ~(1u << Regs::ESP), 0, 255});
  into.push_back({0x16482, "sumRuns", sumRuns, (1u << Regs::EAX) | (1u << Regs::EBX) | (1u << Regs::ECX), 0, 324});
}

}  // namespace encore::illusions
