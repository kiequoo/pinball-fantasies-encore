// Pinball Illusions: the table made ready, written again in C++ (docs/illusions.md): the objects put back in their places, the lists of areas and
// regions cleared and the dot matrix reset, as a new ball or a new game needs. Each routine names the address of the original it comes from;
// the original keeps its values in the "register file" at the start of its data ([0] [4] [8] [0xc] [0x10] [0x20] [0x24] [0x38] [0x3c]), and so do these,
// because the routines of the original that are not ours yet read them.
#include <stdexcept>

#include "engine/illusions/Decimal.h"
#include "engine/illusions/Routines.h"

namespace encore::illusions {
namespace {

u32 lo16(u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); }
u32 sx16(u32 x) { return static_cast<u32>(static_cast<i32>(static_cast<i16>(x & 0xffff))); }

Regs callPlain(Space& m, Regs& r, u32 entry) {
  Regs c = r;
  c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
  m.call(entry, c);
  return c;
}

struct Ctx {
  Space& m;
  Regs& r;
  u32 V(u32 o) const { return m.d(o); }
  void S(u32 o, u32 v) const { m.setD(o, v); }
  bool bit(u32 at, u32 n) const { return (m.b(at + (n >> 3)) >> (n & 7)) & 1; }  // bt (the index is small)
  void set(u32 at, u32 n) const { m.setB(at + (n >> 3), static_cast<u8>(m.b(at + (n >> 3)) | 1u << (n & 7))); }    // bts
  void clear(u32 at, u32 n) const { m.setB(at + (n >> 3), static_cast<u8>(m.b(at + (n >> 3)) & ~(1u << (n & 7)))); }  // btr
};

// 29a5a: the object at [0x10] is put in its home (the place +0x12, +0x14 fitted to a square of eight, in the table's own units) and takes the second list of areas.
void objectHome(Space& m, Regs& r) {
  Ctx c{m, r};
  const u32 esi = c.V(0x10);
  m.setW(esi + 0x12, static_cast<u16>((m.w(esi + 0x12) & 7) + 0x11c));
  u32 edi = m.w(esi + 0x12);
  edi <<= 10;
  m.setD(esi + 0x1e, edi);
  m.setW(esi + 0x14, static_cast<u16>((m.w(esi + 0x14) & 7) + 0x1fe));
  edi = lo16(edi, m.w(esi + 0x14));
  edi <<= 10;
  c.S(0x20, edi);
  m.setD(esi + 0x22, edi);
  m.setD(esi + 0xe, (m.d(esi + 0xe) & 0xff00ffu) + 0x2000200u);
  m.setB(esi + 1, 0);
  r.esi() = esi;
  r.edi() = edi;
  callPlain(m, r, 0x2c467);
}

// 29ab3: the thirteen objects of the table (0x76 bytes each from world +0x10ae) are put in their homes and their flags cleared.
void objectsHome(Space& m, Regs& r) {
  Ctx c{m, r};
  const u32 W = c.V(0x14);
  c.S(0x10, W + 0x10ae);
  m.setW(0x3c, 0xc);
  for (;;) {
    objectHome(m, r);
    const u32 esi = c.V(0x10);
    m.setB(esi + 1, 0);
    m.setB(esi + 9, 0);
    m.setB(esi + 0xb, 0);
    c.S(0x10, esi + 0x76);
    const bool borrow = m.w(0x3c) == 0;
    m.setW(0x3c, static_cast<u16>(m.w(0x3c) - 1));
    if (borrow) break;
  }
}

void objectsListEnd(Space& m, Regs& r) {  // the end of 29af9, 29be1 (0x29bc0, 0x29cc2)
  const u32 W = m.d(0x14);
  m.setD(W + 0x17b8, W + 0x17bc);
  m.setD(W + 0x1822, W + 0x1826);
  r.esi() = W;
  r.edi() = W + 0x1826;
}

// 29af9: every record of the list at world +0x28de (its objects chained by +0x10) is put out (the sprite taken off, 28ff8), its flags cleared and
// the counter at +0x16b2 of its number cleared; the list's own pointer is kept at +0x16ae.
void objectsOut(Space& m, Regs& r) {
  Ctx c{m, r};
  u32 W = c.V(0x14);
  const u32 list = m.d(W + 0x28de);
  c.S(0xc, list);
  m.setD(W + 0x16ae, list);
  m.setW(W + 0x16ac, 0xffff);
  c.S(0x38, 0);
  for (;;) {
    u32 esi = c.V(0xc);
    u32 edi = m.d(esi);
    c.S(0x20, edi);
    esi += 4;
    c.S(0xc, esi);
    if (edi == 0) break;
    m.setB(edi + 4, m.b(edi + 4) & 6);
    c.S(0, m.d(edi));
    for (;;) {
      const u32 rec = c.V(0);
      if (!c.bit(rec + 2, 2)) callPlain(m, r, 0x28ff8);
      const u32 n = c.V(0x38);
      W = c.V(0x14);
      m.setB(W + sx16(n) + 0x16b2, 0);
      const u32 ebx = c.V(0);
      m.setB(ebx + 3, 0);
      m.setB(ebx + 4, 0);
      m.setB(ebx, 0);
      m.setB(ebx + 5, 0);
      m.setB(ebx + 1, 0xff);
      m.setB(ebx + 2, m.b(ebx + 2) & 0xfc);
      c.S(0x38, lo16(n, n + 1));
      const u32 next = m.d(ebx + 0x10);
      c.S(0x20, next);
      if (next == 0) break;
      c.S(0, next);
    }
  }
  objectsListEnd(m, r);
}

// 29be1: as 29af9, but the objects of a record that is itself taken (+4 bit 2 of the record) keep their sprites, and the counter is cleared only for
// the ones put out; the byte +5 is cleared in that case.
void objectsOutKept(Space& m, Regs& r) {
  Ctx c{m, r};
  u32 W = c.V(0x14);
  const u32 list = m.d(W + 0x28de);
  c.S(0xc, list);
  m.setD(W + 0x16ae, list);
  m.setW(W + 0x16ac, 0xffff);
  c.S(0x38, 0);
  for (;;) {
    u32 esi = c.V(0xc);
    u32 edi = m.d(esi);
    c.S(0x20, edi);
    esi += 4;
    c.S(0xc, esi);
    if (edi == 0) break;
    c.S(4, edi);
    m.setB(edi + 4, m.b(edi + 4) & 6);
    c.S(0, m.d(edi));
    for (;;) {
      if (!c.bit(c.V(4) + 4, 2)) {
        const u32 rec = c.V(0);
        if (!c.bit(rec + 2, 2)) callPlain(m, r, 0x28ff8);
        const u32 n = c.V(0x38);
        W = c.V(0x14);
        m.setB(W + sx16(n) + 0x16b2, 0);
        m.setB(c.V(0) + 5, 0);
      }
      const u32 esi2 = c.V(0);
      m.setB(esi2 + 3, 0);
      m.setB(esi2 + 4, 0);
      m.setB(esi2, 0);
      m.setB(esi2 + 1, 0xff);
      m.setB(esi2 + 2, m.b(esi2 + 2) & 0xfc);
      m.setW(0x38, static_cast<u16>(m.w(0x38) + 1));
      const u32 next = m.d(esi2 + 0x10);
      c.S(0x20, next);
      if (next == 0) break;
      c.S(0, next);
    }
  }
  objectsListEnd(m, r);
}

// 29e45: the lists the scripts and modes keep are emptied (their queue at +0x2a1e is the empty one at 0xf618) and the modes' state cleared.
void listsEmptied(Space& m) {
  const u32 W = m.d(0x14);
  m.setD(W + 0x2a22, 0);
  m.setD(W + 0x2a1e, 0xf618);
  m.setD(m.d(W + 0x2a1e), 0);
  m.setW(W + 0x2a1a, 0);
  m.setW(W + 0x2a1c, 0);
  m.setD(W + 0xd5e, 0);
  m.setW(W + 0xd62, 0);
  m.setW(W + 0xd64, 0);
  m.setD(W + 0xd66, 0);
  m.setW(W + 0xd6a, 0);
  m.setB(W + 0xd4f, 0);
  m.setB(W + 0xd50, 0);
  m.setB(W + 0xd51, 0);
  m.setD(W + 0x2a5c, 0);
  m.setD(W + 0x2a58, 0);
}

// Appends the record [4] to the chain through +0x30 whose head and tail are at world +0x2a32 and +0x2a36.
void chainAppend(Ctx& c) {
  const u32 esi = c.V(4);
  const u32 W = c.V(0x14);
  const u32 tail = c.m.d(W + 0x2a36);
  c.S(0x20, tail);
  if (tail != 0) {
    c.S(0xc, tail);
    c.m.setD(tail + 0x30, esi);
    c.m.setD(W + 0x2a36, esi);
  } else {
    c.m.setD(W + 0x2a32, esi);
    c.m.setD(W + 0x2a36, esi);
  }
}

// 29ce3: the regions of the list at +0x28e2 (records of bytes: flags +0, two sets +1 and +2, the lamp animation +4): the bits of the current
// player's number (+0xd72) are cleared in +2 (when +0 bit 5 is clear) and +1 (when +0 bit 0 is clear), and the ones that hold the player's bit
// (+1) are chained for the frame's work (+0x30), their lamp animations started with the player's own bit (+0x3c).
void regionsStart(Space& m, Regs& r) {
  Ctx c{m, r};
  u32 W = c.V(0x14);
  m.setD(W + 0x2a32, 0);
  m.setD(W + 0x2a36, 0);
  c.S(0x38, sx16(m.w(W + 0xd72)));
  c.S(0x3c, sx16(m.w(W + 0xd74)));
  c.S(0, m.d(W + 0x28e2));
  for (;;) {
    u32 esi = c.V(0);
    u32 edi = m.d(esi);
    c.S(0x20, edi);
    esi += 4;
    c.S(0, esi);
    if (edi == 0) break;
    c.S(4, edi);
    if (!c.bit(edi, 5)) c.clear(edi + 2, c.V(0x38) & 7);
    esi = c.V(4);
    if (!c.bit(esi, 0)) c.clear(esi + 1, c.V(0x38) & 7);
    if (c.bit(esi, 1)) m.setB(esi + 1, 0xff);
    esi = c.V(4);
    c.clear(esi, 2);
    m.setD(esi + 0x30, 0);
    if (!c.bit(esi + 1, c.V(0x38) & 7)) continue;
    m.setW(esi + 0x2e, 0xffff);
    const u32 ebx = m.d(esi + 4);
    c.S(0x20, ebx);
    if (ebx != 0) {
      c.S(8, ebx);
      m.setB(ebx, static_cast<u8>(m.b(ebx) | static_cast<u8>(c.V(0x3c))));
      m.setB(ebx + 2, m.b(ebx + 2) | 2);
      m.setB(ebx + 1, 0xff);
      m.setB(ebx + 3, 0);
      m.setB(ebx + 4, 8);
    }
    c.set(c.V(4), 2);
    chainAppend(c);
  }
  listsEmptied(m);
}

// 29ed6: the same for the start of a game: every region of the list is cleared (+1, +2), and the ones with +0 bit 1 get +1 all set and are chained as above.
void regionsStartGame(Space& m, Regs& r) {
  Ctx c{m, r};
  u32 W = c.V(0x14);
  m.setD(W + 0x2a32, 0);
  m.setD(W + 0x2a36, 0);
  c.S(0, m.d(W + 0x28e2));
  c.S(0x38, sx16(m.w(W + 0xd72)));
  c.S(0x3c, sx16(m.w(W + 0xd74)));
  for (;;) {
    u32 esi = c.V(0);
    u32 edi = m.d(esi);
    c.S(0x20, edi);
    esi += 4;
    c.S(0, esi);
    if (edi == 0) break;
    c.S(4, edi);
    m.setB(edi + 2, 0);
    m.setB(edi + 1, 0);
    if (!c.bit(edi, 1)) {
      const u32 e = c.V(4);
      c.clear(e, 2);
      m.setD(e + 0x30, 0);
      continue;
    }
    m.setB(edi + 1, 0xff);
    m.setW(edi + 0x2e, 0xffff);
    const u32 ebx = m.d(edi + 4);
    c.S(0x20, ebx);
    if (ebx != 0) {
      c.S(8, ebx);
      m.setB(ebx, static_cast<u8>(m.b(ebx) | static_cast<u8>(c.V(0x3c))));
      m.setB(ebx + 2, m.b(ebx + 2) | 2);
      m.setB(ebx + 1, 0xff);
      m.setB(ebx + 3, 0);
      m.setB(ebx + 4, 8);
    }
    c.set(c.V(4), 2);
    chainAppend(c);
  }
  listsEmptied(m);
}

void zeroSets(Space& m, u32 rec, u32 from) {  // the byte +2 of each twelve-byte entry from `rec + from` on, until one with a negative first word
  u32 at = rec + from;
  while (static_cast<i16>(m.w(at)) >= 0) {
    m.setB(at + 2, 0);
    at += 0xc;
  }
}

// 29ffa: the lists of areas at +0x28e6 are put back: each one's two places (+0x28, +0x2c) are made current (+0x30, +0x34), its eight counters (+6 and +0x16)
// set to its first word (+2), its totals (+0x38, +0x3c) and +0x26 cleared and the entries after +0x50 cleared; then the ones at +0x28ea have their bit 1 cleared.
void areasStart(Space& m, Regs& r) {
  Ctx c{m, r};
  u32 W = c.V(0x14);
  c.S(0, m.d(W + 0x28e6));
  for (;;) {
    u32 esi = c.V(0);
    u32 edi = m.d(esi);
    c.S(0x20, edi);
    esi += 4;
    c.S(0, esi);
    if (edi == 0) break;
    c.S(4, edi);
    m.setD(edi + 0x30, m.d(edi + 0x28));
    m.setD(edi + 0x34, m.d(edi + 0x2c));
    edi = lo16(edi, m.w(edi + 2));
    c.S(0x20, edi);
    c.S(0x24, 7);
    const u32 rec = c.V(4);
    const u32 bp = c.V(0x20);
    u32 esi2;
    do {
      esi2 = c.V(0x24);
      m.setW(rec + sx16(esi2) * 2 + 6, static_cast<u16>(bp));
      m.setW(rec + sx16(esi2) * 2 + 0x16, static_cast<u16>(bp));
      const bool borrow = (esi2 & 0xffff) == 0;
      c.S(0x24, lo16(esi2, esi2 - 1));
      if (borrow) break;
    } while (true);
    m.setD(rec + 0x38, 0);
    m.setD(rec + 0x3c, 0);
    m.setW(rec + 0x26, 0);
    c.S(8, rec + 0x50);
    u32 at = rec + 0x50;
    while (static_cast<i16>(m.w(at)) >= 0) {
      c.S(8, at);
      m.setB(at + 2, 0);
      at += 0xc;
      c.S(8, at);
    }
    c.S(8, at);
  }
  W = c.V(0x14);
  c.S(0, m.d(W + 0x28ea));
  for (;;) {
    u32 esi = c.V(0);
    const u32 edi = m.d(esi);
    c.S(0x20, edi);
    esi += 4;
    c.S(0, esi);
    if (edi == 0) return;
    c.S(4, edi);
    for (;;) {
      u32 e = c.V(4);
      c.clear(e, 1);
      if (m.w(e + 2) >= 0x100) break;
      c.S(4, e + 8);
    }
  }
}

// 2a113: the areas again for a new ball: the same lists, their places made current, the counter of the current player (+6 + 2*player) taken down
// by one and, while it is not negative, the totals added in decimal (+0x38 to +0x3c, six bytes) that many times.
void areasNextBall(Space& m, Regs& r) {
  Ctx c{m, r};
  u32 W = c.V(0x14);
  c.S(0, m.d(W + 0x28e6));
  for (;;) {
    u32 esi = c.V(0);
    u32 edi = m.d(esi);
    c.S(0x20, edi);
    esi += 4;
    c.S(0, esi);
    if (edi == 0) break;
    c.S(4, edi);
    m.setD(edi + 0x38, 0);
    m.setD(edi + 0x3c, 0);
    m.setW(edi + 0x26, 0);
    W = c.V(0x14);
    const u32 ecx = lo16(c.V(0x24), m.w(W + 0xd72));
    c.S(0x24, ecx);
    if (!c.bit(edi, 0)) {
      m.setD(edi + 0x30, m.d(edi + 0x28));
      m.setD(edi + 0x34, m.d(edi + 0x2c));
      if (c.bit(edi, 3)) continue;
      const u32 di = m.w(edi + 2);
      c.S(0x20, lo16(edi, di));
      m.setW(edi + sx16(ecx) * 2 + 6, static_cast<u16>(di));
      m.setW(edi + sx16(ecx) * 2 + 0x16, static_cast<u16>(di));
      c.S(8, edi + 0x50);
      u32 at = edi + 0x50;
      while (static_cast<i16>(m.w(at)) >= 0) {
        m.setB(at + 2, 0);
        at += 0xc;
        c.S(8, at);
      }
      c.S(8, at);
      continue;
    }
    const u32 esi1 = c.V(0x24);
    const u32 rec = c.V(4);
    u32 ebx = lo16(c.V(0x20), m.w(rec + sx16(esi1) * 2 + 6));
    const bool negative = ((ebx - 1) & 0x8000) != 0;
    ebx = lo16(ebx, ebx - 1);
    c.S(0x20, ebx);
    if (negative) continue;
    for (;;) {
      const u32 e = c.V(4);
      c.S(8, e + 0x38);
      c.S(0xc, e + 0x40);
      Decimal d{r.flags};
      d.f &= ~CF;
      const u32 src = e + 0x38 - 4, dst = e + 0x40 - 4;
      for (u32 i = 0; i < 4; i++) m.setB(dst + i, d.daa(d.adc(m.b(dst + i), m.b(src + i))));
      for (u32 i = 0; i < 2; i++) m.setB(dst + 4 - 8 + i, d.daa(d.adc(m.b(dst + 4 - 8 + i), m.b(src + 4 - 8 + i))));
      c.S(8, e + 0x38 - 6);
      c.S(0xc, e + 0x40 - 6);
      const u32 w = c.V(0x20);
      const bool borrow = (w & 0xffff) == 0;
      c.S(0x20, lo16(w, w - 1));
      if (borrow) break;
    }
  }
  W = c.V(0x14);
  c.S(0, m.d(W + 0x28ea));
  for (;;) {
    u32 esi = c.V(0);
    const u32 edi = m.d(esi);
    c.S(0x20, edi);
    esi += 4;
    c.S(0, esi);
    if (edi == 0) return;
    c.S(4, edi);
    for (;;) {
      const u32 e = c.V(4);
      c.clear(e, 1);
      if (m.w(e + 2) >= 0x100) break;
      c.S(4, e + 8);
    }
  }
}

// 2a30e: the matrix's message state is cleared (the scripts' queue at +0x2a2a is the empty one at 0xf71c) and the screen cleared (2fba8).
void matrixReset(Space& m, Regs& r) {
  const u32 W = m.d(0x14);
  m.setD(W + 0x2a2e, 0);
  m.setB(W + 0x2a3a, 0);
  m.setB(W + 0x2a3b, 0);
  m.setW(W + 0x2a3e, 0);
  m.setB(W + 0x2a3c, 0);
  m.setW(W + 0x2a40, 0);
  m.setW(W + 0x2a4e, 0);
  m.setD(W + 0x2a50, 0);
  m.setD(W + 0x2a58, 0);
  m.setD(W + 0x2a5c, 0);
  m.setD(W + 0x2a2a, 0xf71c);
  m.setD(m.d(W + 0x2a2a), 0);
  m.setW(W + 0x2a26, 0);
  m.setW(W + 0x2a28, 0);
  r.esi() = W;
  r.edi() = 0xf71c;
  callPlain(m, r, 0x2fba8);
}

// 2a39a and 2a421: the 0xc0 sprites of the lamp list at +0x28b6 whose first word is 1 are taken off (their +0xb cleared, 28e5d with 0); 2a421 skips the ones
// whose record has bit 0 of +4 set; the lists of the shot and kicker records (+0x2ad0, +0x2a60, +0x2a64) are put at their starts.
void lampsOff(Space& m, Regs& r, bool skipHeld) {
  Ctx c{m, r};
  u32 W = c.V(0x14);
  c.S(0x10, m.d(W + 0x28b6));
  m.setW(0x3c, 0xbf);
  for (;;) {
    u32 esi = c.V(0x10);
    const u32 edi = m.d(esi);
    c.S(0, edi);
    esi += 4;
    c.S(0x10, esi);
    if (edi != 0 && m.w(edi) == 1 && !(skipHeld && c.bit(edi + 4, 0))) {
      m.setB(edi + 0xb, 0);
      c.S(0x20, 0);
      callPlain(m, r, 0x28e5d);
    }
    const u32 s = c.V(0x3c);
    const bool borrow = (s & 0xffff) == 0;
    c.S(0x3c, lo16(s, s - 1));
    if (borrow) break;
  }
  W = c.V(0x14);
  m.setD(W + 0x2ad0, 0xfa24);
  m.setD(W + 0x2a60, 0xf920);
  m.setD(W + 0x2a64, 0xfa48);
}
void lampsOffAll(Space& m, Regs& r) { lampsOff(m, r, false); }  // 2a39a
void lampsOffFree(Space& m, Regs& r) { lampsOff(m, r, true); }  // 2a421

// 2a4b1: the player's record (world +0xd76): without +0x11 its place (+8, +0xc) is cleared; +0x11 and +0x14 are cleared, and +0x12 when +0x14 was.
void playerFlags(Space& m, Regs&) {
  const u32 rec = m.d(m.d(0x14) + 0xd76);
  m.setD(0, rec);
  if (m.b(rec + 0x11) == 0) {
    m.setD(rec + 8, 0);
    m.setD(rec + 0xc, 0);
  }
  const u32 esi = m.d(0);
  m.setB(esi + 0x11, 0);
  if (m.b(esi + 0x14) == 0) m.setW(esi + 0x12, 0);
  m.setB(m.d(0) + 0x14, 0);
}

// 28e5d: the lamp's sprite record [0] is entered in the table of moving things (288dc, eight bytes each) with the state [0x20]'s low byte.
void lampSet(Space& m, Regs& r) {
  const u32 ebx = m.d(0);
  const u32 esi = m.w(ebx + 0x44);
  m.setB(esi * 8 + 0x288dc, static_cast<u8>(m.d(0x20)));
  m.setD(esi * 8 + 0x288de, ebx);
  r.ebx() = ebx;
  r.esi() = esi;
  r.eax() = (r.eax() & ~0xffu) | (m.d(0x20) & 0xff);
}


// 30368: the number in [0x20] (up to 0xfff, taken as binary in its three nibbles) is made into decimal digits, as ASCII (the base is [0x2c], 0x30) written
// backwards from the pointer [0], which moves down by the digits' number. The sum is formed in the packed decimal at 0x30581 by adding, for each nibble that is not 0, the
// decimal value of that nibble at its place (the tables at 0x30585, 0x305a5 and 0x305c5), and the digits are taken from it, the leading zeros left out (but one).
void numberText(Space& m, Regs& r) {
  m.setD(0x2c, 0x30);
  m.setW(0x30581, 0);
  m.setD(8, 0x30583);
  u32 esi = 0, ebx = m.d(0x20), ecx = ebx & 0xf, edi = r.edi();
  m.setD(0x28, ecx);
  Decimal d{r.flags};
  auto add = [&](u32 nibble, u32 table, u32 reg) {
    const u32 t = nibble * 2 + table;
    m.setD(4, t);
    d.f &= ~Decimal::CF_;
    const u32 src = t - 2, dst = 0x30581;
    for (u32 i = 0; i < 2; i++) m.setB(dst + i, d.daa(d.adc(m.b(dst + i), m.b(src + i))));
    m.setD(4, t - 2);
    m.setD(8, 0x30583);
    if (reg == 1) edi = t;
  };
  if (ecx != 0) { esi = ecx; add(ecx, 0x30585, 0); }
  esi = m.d(0x20);
  esi = (esi & 0xffff0000u) | ((esi & 0xffff) >> 4);
  m.setD(0x20, esi);
  ebx = esi;
  ecx = (m.d(0x28) & ~0xffu) | (ebx & 0xf);
  m.setD(0x28, ecx);
  if ((ecx & 0xff) != 0) { esi = sx16(ecx); add(ecx & 0xff, 0x305a5, 1); }
  esi = m.d(0x20);
  esi = (esi & 0xffff0000u) | ((esi & 0xffff) >> 4);
  m.setD(0x20, esi);
  ebx = esi;
  ecx = (m.d(0x28) & ~0xffu) | (ebx & 0xf);
  m.setD(0x28, ecx);
  if ((ecx & 0xff) != 0) { esi = sx16(ecx); add(ecx & 0xff, 0x305c5, 1); }
  esi = (m.d(0x20) & 0xffff0000u) | m.w(0x30581);
  ebx = esi;
  ecx = m.d(0x24);
  u32 edx = m.d(0x2c);
  auto digit = [&]() {
    ecx = (ecx & ~0xffu) | ((ebx & 0xf) + (edx & 0xff) & 0xff);
    m.setD(0x24, ecx);
    esi = m.d(0) - 1;
    m.setD(0, esi);
    m.setB(esi, static_cast<u8>(ecx));
  };
  auto shift = [&](bool store) {
    ebx = (ebx & 0xffff0000u) | ((ebx & 0xffff) >> 4);
    if (store) m.setD(0x20, ebx);
    return (ebx & 0xffff) == 0;
  };
  digit();
  if (!shift(true)) {
    digit();
    if (!shift(true)) digit();
  }
  r.ecx() = ecx;
  r.edx() = edx;
  r.ebx() = ebx;
  r.esi() = esi;
  r.edi() = edi;
  r.ebp() = 0x30583;
}

// 2f85c: the start of a matrix message (the record at [0]): its first word (+8) is kept for the message's own (+0x2a80) unless the frame is the first (2bad3), the
// byte +0xa goes to +0x59 of the world (with bit 1 set then), and when the record's +2 is not negative its +4, +6 and +2 become the three words at +0x2a88, +0x2a8a and
// +0x2a84. (A negative one is a command of the script: not here.)
void matrixStart(Space& m, Regs& r) {
  const u32 W = m.d(0x14);
  u32 esi = m.d(0), edi = r.edi(), ebp, ebx = r.ebx();
  if (m.b(0x2bad3) == 0) {
    edi = (edi & 0xffff0000u) | m.w(esi + 8);
    m.setW(W + 0x2a80, static_cast<u16>(edi));
    ebx = (edi & ~0xffu) | m.b(esi + 0xa);
    m.setB(W + 0x59, m.b(esi + 0xa));
  } else {
    m.setB(W + 0x59, static_cast<u8>(m.b(esi + 0xa) | 2));
    ebx = (ebx & ~0xffu) | m.b(esi + 0xa);
  }
  esi = m.d(0);
  edi = (m.d(0x20) & 0xffff0000u) | m.w(esi + 2);
  m.setD(0x20, edi);
  if (static_cast<i16>(edi & 0xffff) < 0) {
    // The two commands the table at 2f91c has (-1 and -2): the byte +0x59 and the word +0x2a80 are kept (+0x5a, +0x2a82), the command's number becomes the table's
    // word, and both go on as the plain record does (their code is a copy of it).
    m.setB(W + 0x5a, m.b(W + 0x59));
    ebx = (ebx & ~0xffu) | m.b(W + 0x59);
    ebx = (ebx & 0xffff0000u) | m.w(W + 0x2a80);
    m.setW(W + 0x2a82, static_cast<u16>(ebx));
    u32 s = m.d(0x20);
    s = (s & 0xffff0000u) | (~s & 0xffff);
    const i32 index = static_cast<i16>(s & 0xffff);
    if (index != 0 && index != 1) throw std::runtime_error("a script command of the matrix never seen");
    const u32 word = m.w(0x2f91c + static_cast<u32>(index) * 2);
    m.setD(0x20, (s & 0xffff0000u) | word);
    edi = word;
    esi = m.d(0);
    edi = (edi & 0xffff0000u) | m.w(esi + 4);
    ebp = m.d(0x14);
    m.setW(ebp + 0x2a88, static_cast<u16>(edi));
    edi = (edi & 0xffff0000u) | m.w(esi + 6);
    m.setW(ebp + 0x2a8a, static_cast<u16>(edi));
    edi = (edi & 0xffff0000u) | m.w(esi + 2);
    m.setW(ebp + 0x2a84, static_cast<u16>(edi));
    r.ebx() = ebx;
    r.esi() = esi;
    r.edi() = edi;
    r.ebp() = ebp;
    return;
  }
  ebp = (W & 0xffff0000u) | m.w(esi + 4);
  ebx = m.d(0x14);
  m.setW(ebx + 0x2a88, static_cast<u16>(ebp));
  ebp = (ebp & 0xffff0000u) | m.w(esi + 6);
  m.setW(ebx + 0x2a8a, static_cast<u16>(ebp));
  m.setW(ebx + 0x2a84, static_cast<u16>(edi));
  r.esi() = esi;
  r.edi() = edi;
  r.ebp() = ebp;
  r.ebx() = ebx;
}


// ---------------------------------------------------------------------------------------------------------------------------------
// The bumpers' kick (the entries 1187f, 11893, 118ad, 118c7 and their common body 118df). The pointer [0] is the record of a bumper (its place +2 and +4, its
// strength +0x10, its lamp +1) in the list at world +0x28fe (the entries differ by where in it they begin), the ball [0x10] has come to the place given by the
// words [0x20] and [0x24] (the ball's place less the bumper's, in the table's units). The distance (a table of 64 by 64, at 0x21981) takes strength from the bumper
// (+0x10, which is used up as the ball is thrown), and when the ball is near enough the angle (the table at 0x11af9, by the bumper's own angle +6 and the ball's +0x1a)
// and the kind (+1) choose one of eight handlers (at 0x11ae9), which give the ball a new speed (+0x1a, +0x1c): the same code eight times over, each with its own
// row of eight flags (at its own +0xd3) for the directions that are thrown.
// ---------------------------------------------------------------------------------------------------------------------------------
u32 s16(u32 x) { return sx16(x); }

void kickHandler(Space& m, u32 handler) {
  const u32 flags = handler + 0xd3;
  u32 esi = m.d(0x28);
  esi = (esi & 0xffff0000u) | ((esi + esi) & 0xffff);
  m.setD(0x28, esi);
  if (esi & 0x8000) {
    const u32 edi = s16(m.d(0x2c));
    if (m.b(flags + edi) != 0) return;
    u32 v = s16(m.d(0x20));
    u32 bp = m.d(0x28);
    v *= s16(bp);
    m.setD(0x20, v);
    const u32 ball = m.d(0x10);
    m.setW(ball + 0x1c, static_cast<u16>(v));
    bp = (bp & 0xffff0000u) | ((0u - bp) & 0xffff);
    m.setD(0x28, bp);
    u32 c = s16(m.d(0x24));
    c *= s16(bp);
    m.setD(0x24, c);
    m.setW(ball + 0x1a, static_cast<u16>(c));
    return;
  }
  const u32 ebp = s16(m.d(0x2c));
  if (m.b(flags + ebp) == 0) return;
  m.setW(0x30, static_cast<u16>(m.w(0x30) + 0x3bb));
  u32 edi = m.d(0x28);
  edi = (edi & 0xffff0000u) | ((0u - edi) & 0xffff);
  m.setD(0x28, edi);
  u32 v = s16(m.d(0x20)) * s16(edi);
  m.setD(0x20, v);
  const u32 ball = m.d(0x10);
  m.setW(ball + 0x1c, static_cast<u16>(v));
  u32 d = s16(m.d(0x24)) * s16(edi);
  m.setD(0x24, d);
  m.setW(ball + 0x1a, static_cast<u16>(d));
}

void bumperBody(Space& m, Regs& r) {
  m.setD(4, 0x21981);
  u32 rec = m.d(0);
  u32 ebp = (m.d(0x28) & 0xffff0000u) | m.w(rec + 0x10);
  m.setD(0x28, ebp);
  if ((ebp & 0xffff) == 0) return;
  const u32 cx0 = s16(m.w(rec + 2));
  m.setD(0x2c, cx0);
  m.setD(0x30, s16(m.w(rec + 4)));
  u32 a = (m.w(0x20) - cx0) & 0xffff;
  m.setW(0x20, static_cast<u16>(a));
  if (a & 0x8000) m.setW(0x20, static_cast<u16>(0u - a));
  u32 b = (m.w(0x24) - m.w(0x30)) & 0xffff;
  m.setW(0x24, static_cast<u16>(b));
  if (b & 0x8000) m.setW(0x24, static_cast<u16>(0u - b));
  u32 si = (m.w(0x20) << 6) + m.w(0x24) & 0xffff;
  si = m.w(0x21981 + s16(si) * 2);
  m.setW(0x20, static_cast<u16>(si));
  u32 cx = si >> 1;
  m.setW(0x2c, static_cast<u16>(cx));
  u32 dx = m.w(0x28);
  if (dx & 0x8000) {
    const u32 sum = dx + m.w(0x2c);
    m.setW(0x28, static_cast<u16>(sum));
    if (sum > 0xffff) m.setD(0x28, 0);
  } else {
    const u32 diff = (dx - cx) & 0xffff;
    m.setW(0x28, static_cast<u16>(diff));
    if (diff & 0x8000) m.setD(0x28, 0);
  }
  rec = m.d(0);
  m.setW(rec + 0x10, m.w(0x28));
  m.setD(0x24, 8);
  const u32 ball = m.d(0x10);
  m.setW(0x2c, m.w(ball + 0x28));
  const u32 dxx = m.w(0x20);
  const i32 diff = static_cast<i16>((dxx - 0x2e) & 0xffff);
  u32 eax = (m.d(0x34) & 0xffff0000u) | ((dxx - 0x2e) & 0xffff);
  m.setD(0x34, eax);
  if (diff >= 0) {
    m.setW(0x2c, static_cast<u16>(m.w(0x2c) >> 8));
    const u32 w = m.w(0x11ae9 + m.b(m.d(0) + 1) * 2);
    m.setD(0x34, w);
    kickHandler(m, 0x11ae9 + s16(w));
    return;
  }
  u32 ax = (0u - ((dxx - 0x2e) & 0xffff)) & 0xffff;
  ax >>= 3;
  m.setW(0x20, static_cast<u16>(dxx + ax));
  rec = m.d(0);
  u32 angle = (m.w(rec + 6) + m.w(rec + 0x1a)) & 0xffff;
  m.setW(0x34, static_cast<u16>(angle));
  if (angle & 0x8000) { angle = (angle + 0x78) & 0xffff; m.setW(0x34, static_cast<u16>(angle)); }
  if (static_cast<i16>(angle) >= 0x78) { angle -= 0x78; m.setW(0x34, static_cast<u16>(angle)); }
  m.setW(0x30, m.w(0x11af9 + s16(angle) * 2));
  m.setW(0x2c, static_cast<u16>(m.w(0x2c) >> 8));
  const u32 kind = m.b(m.d(0) + 1);
  const u32 w = m.w(0x11ae9 + kind * 2);
  m.setD(0x34, w);
  kickHandler(m, 0x11ae9 + s16(w));
}

void bumper1187f(Space& m, Regs& r) { m.setD(0, m.d(m.d(0x14) + 0x28fe)); bumperBody(m, r); }
void bumper11893(Space& m, Regs& r) { m.setD(0, m.d(m.d(0x14) + 0x28fe) + 0x1f7); bumperBody(m, r); }
void bumper118ad(Space& m, Regs& r) { m.setD(0, m.d(m.d(0x14) + 0x28fe) + 0x3ee); bumperBody(m, r); }
void bumper118c7(Space& m, Regs& r) { m.setD(0, m.d(m.d(0x14) + 0x28fe) + 0x5e5); bumperBody(m, r); }

}  // namespace

void addResetRoutines(std::vector<Routine>& into) {
  into.push_back({0x28e5d, "lampSet", lampSet, (1u << Regs::EAX) | (1u << Regs::EBX) | (1u << Regs::ESI), 0, 6, false});
  into.push_back({0x30368, "numberText", numberText, (1u << Regs::ECX) | (1u << Regs::EDX) | (1u << Regs::EBX) | (1u << Regs::ESI) | (1u << Regs::EDI) | (1u << Regs::EBP), 0, 120, false});
  into.push_back({0x2f85c, "matrixStart", matrixStart, (1u << Regs::EBX) | (1u << Regs::ESI) | (1u << Regs::EDI) | (1u << Regs::EBP), 0, 40, false});
  into.push_back({0x1187f, "bumper1187f", bumper1187f, 0, 0, 120, false});
  into.push_back({0x11893, "bumper11893", bumper11893, 0, 0, 120, false});
  into.push_back({0x118ad, "bumper118ad", bumper118ad, 0, 0, 120, false});
  into.push_back({0x118c7, "bumper118c7", bumper118c7, 0, 0, 120, false});
  into.push_back({0x29a5a, "objectHome", objectHome, 0, 0, 20, false});
  into.push_back({0x29ab3, "objectsHome", objectsHome, 0, 0, 400, false});
  into.push_back({0x29af9, "objectsOut", objectsOut, 0, 0, 200, false});
  into.push_back({0x29be1, "objectsOutKept", objectsOutKept, 0, 0, 200, false});
  into.push_back({0x29ce3, "regionsStart", regionsStart, 0, 0, 300, false});
  into.push_back({0x29ed6, "regionsStartGame", regionsStartGame, 0, 0, 300, false});
  into.push_back({0x29ffa, "areasStart", areasStart, 0, 0, 300, false});
  into.push_back({0x2a113, "areasNextBall", areasNextBall, 0, 0, 300, false});
  into.push_back({0x2a30e, "matrixReset", matrixReset, 0, 0, 40, false});
  into.push_back({0x2a39a, "lampsOffAll", lampsOffAll, 0, 0, 1500, false});
  into.push_back({0x2a421, "lampsOffFree", lampsOffFree, 0, 0, 1500, false});
  into.push_back({0x2a4b1, "playerFlags", playerFlags, 0, 0, 15, false});
}

}  // namespace encore::illusions
