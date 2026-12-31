// The ball and the things that move with it: Pinball Illusions' routines of the main program (ILLUSION.386), written again.
// Each function says the address it comes from (an offset from the image base, as in re/illusions listings).
#include "engine/illusions/Routines.h"

#include <stdexcept>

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

}  // namespace

void addBallRoutines(std::vector<Routine>& into) {
  into.push_back({0x10540, "ballStep", ballStep, kFlagsOut, 0, 1500});
  into.push_back({0x1237c, "ballMeets", ballMeets, (1u << Regs::EAX) | kFlagsOut, 0, 333});
  into.push_back({0x29a5a, "ballBackToStart", ballBackToStart, 0xff & ~(1u << Regs::ESP), 0, 36});
  into.push_back({0x2c467, "objectTakesWorldSix", objectTakesWorldSix, 0xff & ~(1u << Regs::ESP), 0, 16});
  into.push_back({0x12864, "ballAgainstBitmap", ballAgainstBitmap, 0xff & ~(1u << Regs::ESP), 0, 255});
  into.push_back({0x16482, "sumRuns", sumRuns, (1u << Regs::EAX) | (1u << Regs::EBX) | (1u << Regs::ECX), 0, 324});
}

}  // namespace encore::illusions
