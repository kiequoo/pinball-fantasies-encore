// Pinball Illusions: the table made ready, written again in C++ (docs/illusions.md): the objects put back in their places, the lists of areas and
// regions cleared and the dot matrix reset, as a new ball or a new game needs. Each routine names the address of the original it comes from;
// the original keeps its values in the "register file" at the start of its data ([0] [4] [8] [0xc] [0x10] [0x20] [0x24] [0x38] [0x3c]), and so do these,
// because the routines of the original that are not ours yet read them.
#include <stdexcept>

#include "engine/illusions/Decimal.h"
#include "engine/illusions/Routines.h"
#include "engine/illusions/TableCode.h"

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
    m.kicks++;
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
  m.kicks++;
  kickHandler(m, 0x11ae9 + s16(w));
}

void bumper1187f(Space& m, Regs& r) { m.setD(0, m.d(m.d(0x14) + 0x28fe)); bumperBody(m, r); }
void bumper11893(Space& m, Regs& r) { m.setD(0, m.d(m.d(0x14) + 0x28fe) + 0x1f7); bumperBody(m, r); }
void bumper118ad(Space& m, Regs& r) { m.setD(0, m.d(m.d(0x14) + 0x28fe) + 0x3ee); bumperBody(m, r); }
void bumper118c7(Space& m, Regs& r) { m.setD(0, m.d(m.d(0x14) + 0x28fe) + 0x5e5); bumperBody(m, r); }


// ---------------------------------------------------------------------------------------------------------------------------------
// The steps of the table's scripts (the table at 2d18f, which the record at [4] names: +2 is the thing it works on, the words after are its arguments). Each is
// small; they set the regions' bits for the player ([0x38], its low three bits), start the lamps and the timers, and put the objects on the lists.
// ---------------------------------------------------------------------------------------------------------------------------------
bool bitAt(Space& m, u32 at, u32 n) { return (m.b(at + (n >> 3)) >> (n & 7)) & 1; }
void setBit(Space& m, u32 at, u32 n) { m.setB(at + (n >> 3), static_cast<u8>(m.b(at + (n >> 3)) | 1u << (n & 7))); }
void clearBit(Space& m, u32 at, u32 n) { m.setB(at + (n >> 3), static_cast<u8>(m.b(at + (n >> 3)) & ~(1u << (n & 7)))); }
u32 withLow16(u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); }

void stepNothing(Space&, Regs&) {}  // 2d20f

void stepTimer(Space& m, Regs&) {  // 2d210: the message timer (+0xd3e) is set to the word times the speed
  const u32 esi = m.d(4);
  const u32 W = m.d(0x14);
  const u32 edi = m.w(esi + 2) * m.w(W + 0x50);
  m.setD(0x20, edi);
  m.setW(W + 0xd3e, static_cast<u16>(edi));
}

void stepLampOff(Space& m, Regs& r) {  // 2d23e
  const u32 esi = m.d(4);
  const u32 edi = m.d(esi + 2);
  m.setD(0, edi);
  m.setD(0x20, withLow16(m.d(0x20), m.w(esi + 6)));
  if (m.w(edi) != 1) return;
  m.setB(m.d(0) + 0xb, 0);
  callPlain(m, r, 0x28e5d);
}

void stepAreaReset(Space& m, Regs&) {  // 2d274: an area's places are made current, its counter for the player set to its first word, the entries' bits for the player cleared
  const u32 esi0 = m.d(4);
  const u32 edi = m.d(esi0 + 2);
  m.setD(8, edi);
  m.setD(edi + 0x30, m.d(edi + 0x28));
  m.setD(edi + 0x34, m.d(edi + 0x2c));
  const u32 bx = m.w(edi + 2);
  m.setD(0x20, withLow16(m.d(0x20), bx));
  const u32 ecx = m.d(0x38);
  m.setW(edi + sx16(ecx) * 2 + 6, static_cast<u16>(bx));
  m.setW(edi + sx16(ecx) * 2 + 0x16, static_cast<u16>(bx));
  m.setD(edi + 0x38, 0);
  m.setD(edi + 0x3c, 0);
  m.setD(4, edi + 0x50);
  for (;;) {
    const u32 esi = m.d(4);
    if (static_cast<i16>(m.w(esi)) < 0) return;
    const u32 e = m.d(0x38);
    clearBit(m, esi + 2, e & 7);
    const u32 ebx = m.d(esi + 8);
    m.setD(0x20, ebx);
    if (ebx != 0) {
      m.setD(0, ebx);
      clearBit(m, ebx, e & 7);
      m.setB(ebx + 2, m.b(ebx + 2) & 0xfd);
      m.setB(ebx + 1, 0xff);
      m.setB(ebx + 3, 0);
      m.setB(ebx + 4, 0);
    }
    m.setD(4, m.d(4) + 0xc);
  }
}

void stepRegionOff(Space& m, Regs& r) {  // 2d326
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  const u32 esi = m.d(8);
  if (bitAt(m, esi, 1)) return;
  clearBit(m, esi + 1, m.d(0x38) & 7);
  callPlain(m, r, 0x2e82f);
}

void stepBoxWatch(Space& m, Regs& r) {  // 2d358
  if (m.w(m.d(0x14) + 0xe44) == 5) callPlain(m, r, 0xb927);
}

// The common ends of the two steps that start a region (2d36e, 2d491): the lamp (record +4), the sound (+0xc), the thing (+0x14); then the chain.
void startLamp(Space& m) {
  const u32 edi = m.d(m.d(8) + 4);
  m.setD(0x20, edi);
  if (edi == 0) return;
  m.setD(0, edi);
  m.setB(edi, static_cast<u8>(m.b(edi) | static_cast<u8>(m.d(0x3c))));
  m.setB(edi + 2, m.b(edi + 2) | 2);
  m.setB(edi + 3, 0);
  m.setB(edi + 4, 8);
}
void startSoundAndThing(Space& m, Regs& r) {
  u32 edi = m.d(m.d(8) + 0xc);
  m.setD(0x20, edi);
  if (edi != 0) { m.setD(0, edi); callPlain(m, r, 0x3007a); }
  edi = m.d(m.d(8) + 0x14);
  m.setD(0x20, edi);
  if (edi != 0) { m.setD(0, edi); callPlain(m, r, 0x2fedb); }
}
void chainEnd(Space& m, u32 esi, u32 ebp) {  // (esi: the record; the chain's tail is at +0x2a36)
  const u32 ebx = m.d(ebp + 0x2a36);
  m.setD(0x20, ebx);
  if (ebx == 0) {
    m.setD(ebp + 0x2a32, esi);
    m.setD(ebp + 0x2a36, esi);
    return;
  }
  m.setD(0, ebx);
  m.setD(ebx + 0x30, m.d(8));
  m.setD(m.d(0x14) + 0x2a36, m.d(8));
}

void stepRegionOn(Space& m, Regs& r) {  // 2d36e
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  const u32 n = m.d(0x38) & 7;
  const bool had = bitAt(m, edi + 1, n);
  setBit(m, edi + 1, n);
  if (!had && !bitAt(m, edi + 2, n)) {
    const u32 W = m.d(0x14);
    if (m.d(W + 0xd5e) == 0 || !bitAt(m, edi, 4)) startLamp(m);
    startSoundAndThing(m, r);
  }
  const u32 esi = m.d(8);
  m.setW(esi + 0x2e, 0xffff);
  if (bitAt(m, esi, 2)) { setBit(m, esi, 2); return; }
  setBit(m, esi, 2);
  m.setD(esi + 0x30, 0);
  chainEnd(m, esi, m.d(0x14));
}

void stepRegionTimed(Space& m, Regs& r) {  // 2d491: the same with a time (+6, times the speed) kept in +0x2e
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  const u32 n = m.d(0x38) & 7;
  if (bitAt(m, edi + 2, n)) return;
  setBit(m, edi + 1, n);
  const u32 W = m.d(0x14);
  if (m.d(W + 0xd5e) == 0 || !bitAt(m, edi, 4)) startLamp(m);
  startSoundAndThing(m, r);
  const u32 esi = m.d(4);
  const u32 v = m.w(esi + 6) * m.w(W + 0x50);
  m.setD(0x20, v);
  const u32 ecx = m.d(8);
  m.setW(ecx + 0x2e, static_cast<u16>(v));
  if (bitAt(m, ecx, 2)) { setBit(m, ecx, 2); return; }
  setBit(m, ecx, 2);
  m.setD(ecx + 0x30, 0);
  chainEnd(m, ecx, W);
}

void stepVarSet(Space& m, Regs&) {  // 2d5c7
  m.setW(m.d(0x14) + 0xd6e, m.w(m.d(4) + 2));
}

void stepMatrixMessage(Space& m, Regs& r) {  // 2d5e0
  m.setD(0, m.d(m.d(4) + 2));
  matrixStart(m, r);
}

void stepPokeWord(Space& m, Regs&) {  // 2d5f4
  m.setW(m.d(0) + 2, m.w(m.d(4) + 2));
}

void stepBallOut(Space& m, Regs& r) {  // 2d60a: a ball is taken off the table (the one the record names by its number, +1), and the counts follow
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(0, edi);
  clearBit(m, edi, 1);
  m.setD(edi + 0x34, 0);
  const u32 bx = (m.b(edi + 1) - 1u) & 0xffff;
  m.setD(0x20, bx);
  const u32 W = m.d(0x14);
  const u32 edx = m.d(W + sx16(bx) * 4 + 0x107a);
  m.setD(0x10, edx);
  clearBit(m, edx + 1, 7);
  m.setB(edi + 1, 0);
  callPlain(m, r, 0x14dd6);
  u32 W2 = m.d(0x14);
  m.setW(W2 + 0xd32, static_cast<u16>(m.w(W2 + 0xd32) - 1));
  callPlain(m, r, 0x29a5a);
  W2 = m.d(0x14);
  m.setW(W2 + 0xd3a, static_cast<u16>(m.w(W2 + 0xd3a) + 1));
}

void stepRegionLeave(Space& m, Regs& r) {  // 2d67e
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  callPlain(m, r, 0x2e82f);
  u32 esi = m.d(8);
  m.setB(esi + 2, static_cast<u8>(m.b(esi + 2) | static_cast<u8>(m.d(0x3c))));
  if (static_cast<i16>(m.w(esi + 0x2e)) >= 0 && !bitAt(m, esi, 1)) clearBit(m, esi + 1, m.d(0x38) & 7);
  esi = m.d(8);
  m.setW(esi + 0x2e, 0xffff);
}

void stepVarCountdown(Space& m, Regs&) {  // 2d6cc
  const u32 W = m.d(0x14);
  if (m.w(W + 0xd6e) == 0) return;
  m.setW(W + 0xd6e, static_cast<u16>(m.w(W + 0xd6e) - 1));
  m.setW(m.d(0) + 2, m.w(m.d(4) + 2));
}

void stepThing(Space& m, Regs& r) {  // 2d6f9
  m.setD(0, m.d(m.d(4) + 2));
  callPlain(m, r, 0x2fedb);
}

void stepBallsOn(Space& m, Regs&) {  // 2d70e: the balls up to the number the word gives (at most 13) are put on the table
  const u32 esi0 = m.d(4);
  const u32 di = m.w(esi0 + 2);
  m.setD(0x24, withLow16(m.d(0x24), di));
  if (di <= 0xd) {
    for (;;) {
      const u32 W = m.d(0x14);
      const u32 sum = (m.w(W + 0xd32) + m.w(W + 0xd3a)) & 0xffff;
      m.setD(0x20, withLow16(m.d(0x20), sum));
      if (sum >= m.w(0x24)) break;
      m.setW(W + 0xd3a, static_cast<u16>(m.w(W + 0xd3a) + 1));
      const u32 ecx = m.d(W + sx16(sum) * 4 + 0x1046);
      m.setD(0x10, ecx);
      m.setB(ecx + 9, 0);
      m.setB(ecx + 0xb, 0xff);
    }
  }
  m.setB(m.d(0x14) + 0xd2e, 0xff);
}

void stepKickerPush(Space& m, Regs&) {  // 2d785: the record is put on the stack of kickers (+0x2a64)
  const u32 W = m.d(0x14);
  u32 edi = m.d(W + 0x2a64);
  const u32 ebx = m.d(m.d(4) + 2);
  m.setD(8, ebx);
  clearBit(m, ebx, 1);
  m.setD(ebx + 0x34, 0);
  edi -= 4;
  m.setD(0, edi);
  m.setD(edi, ebx);
  m.setD(W + 0x2a64, edi);
}

void stepKickerPush2(Space& m, Regs&) {  // 2d7be
  const u32 edi = m.d(4) + 2;
  const u32 ebp = m.d(edi);
  m.setD(0, ebp);
  const u32 esi = m.d(edi + 4);
  m.setB(ebp, m.b(ebp) | 2);
  m.setD(ebp + 0x34, esi);
  const u32 ebx = m.d(0x14);
  const u32 top = m.d(ebx + 0x2a64) - 4;
  m.setD(4, top);
  m.setD(top, ebp);
  m.setD(ebx + 0x2a64, top);
}

void stepCounterSet(Space& m, Regs&) {  // 2d7f9
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  const u32 ecx = sx16(m.d(0x38));
  m.setW(edi + ecx * 2 + 6, m.w(edi + 2));
  m.setW(edi + ecx * 2 + 0x16, m.w(edi + 2));
}

void stepPlaceCurrent(Space& m, Regs&) {  // 2d827
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  m.setD(edi + 0x30, m.d(edi + 0x28));
  m.setD(edi + 0x34, m.d(edi + 0x2c));
}

void stepTotalsSet(Space& m, Regs&) {  // 2d843
  const u32 esi = m.d(4);
  const u32 edi = m.d(esi + 2);
  m.setD(8, edi);
  m.setD(edi + 0x38, m.d(esi + 6));
  m.setD(edi + 0x3c, m.d(esi + 0xa));
}

void stepCounterSet2(Space& m, Regs&) {  // 2d85f
  const u32 esi = m.d(4);
  const u32 edi = m.d(esi + 2);
  m.setD(8, edi);
  const u32 ecx = sx16(m.d(0x38));
  m.setW(edi + ecx * 2 + 6, m.w(esi + 6));
  m.setW(edi + ecx * 2 + 0x16, m.w(esi + 6));
}

void stepVar6c(Space& m, Regs&) {  // 2d88d
  m.setW(m.d(0x14) + 0xd6c, m.w(m.d(4) + 2));
}

void stepPlaceSet(Space& m, Regs&) {  // 2d8a6
  const u32 esi = m.d(4);
  const u32 edi = m.d(esi + 2);
  m.setD(8, edi);
  m.setD(edi + 0x30, m.d(esi + 6));
  m.setD(edi + 0x34, m.d(esi + 0xa));
}

void stepPokeIfSet(Space& m, Regs&) {  // 2d8c2
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  const u32 n = m.d(0x38) & 7;
  if (!bitAt(m, edi + 2, n) && bitAt(m, edi + 1, n)) return;
  m.setW(m.d(0) + 2, m.w(m.d(4) + 6));
}

// 2d907: a region is completed for the player ([0x38]): its bit in +1 is taken (if it was set, and not already in +2), the points (+0x2c) are scored twice (2fbbf), its lamp is
// lit or the region left (2e82f), the events at +0x18, +0x8 (bit in the lamp's +5), +0x10, and the action of the kind +0x2c names (twenty of them, at 2da0a) follows.
void regionDone(Space& m, Regs& r) {  // 2d916: the same, the region ([8]) already chosen
  const u32 n = m.d(0x38) & 7;
  const u32 ebp = m.d(8);
  if (bitAt(m, ebp + 2, n)) return;
  const bool was = bitAt(m, ebp + 1, n);
  clearBit(m, ebp + 1, n);
  if (!was) return;
  m.setD(0xc, ebp + 0x2c);
  callPlain(m, r, 0x2fbbf);
  u32 esi = m.d(8);
  const u32 low = m.b(esi) & 0xa;
  m.setD(0x20, (m.d(0x20) & ~0xffu) | low);
  if (low == 0) callPlain(m, r, 0x2e82f);
  else m.setB(esi + 1, static_cast<u8>(m.b(esi + 1) | static_cast<u8>(m.d(0x3c))));
  esi = m.d(8);
  u32 edi = m.d(esi + 0x18);
  m.setD(0x20, edi);
  if (edi != 0) { m.setD(0, edi); callPlain(m, r, 0x2fedb); }
  esi = m.d(8);
  edi = m.d(esi + 8);
  m.setD(0x20, edi);
  if (edi != 0) { m.setD(0, edi); m.setB(edi + 5, static_cast<u8>(m.b(edi + 5) | static_cast<u8>(m.d(0x3c)))); }
  esi = m.d(8);
  edi = m.d(esi + 0x10);
  m.setD(0x20, edi);
  if (edi != 0) { m.setD(0, edi); callPlain(m, r, 0x3007a); }
  esi = m.d(8);
  edi = withLow16(m.d(0x20), m.w(esi + 0x2c));
  m.setD(0x20, edi);
  if ((edi & 0xffff) == 0) return;
  callPlain(m, r, m.d(0x2da0a + sx16(edi) * 4));
}
void stepRegionDone(Space& m, Regs& r) {  // 2d907
  m.setD(8, m.d(m.d(4) + 2));
  regionDone(m, r);
}

// 2cb03: the record at [0] (+2 a region, +6 and +8 two words): if the player's ([0xd72]) bit is set in the region's +1, the words become the object's place
// (+0xe, +0x10) and the region is completed (2d916).
void placeIfSet(Space& m, Regs& r) {
  const u32 esi = m.d(0);
  const u32 edi = m.d(esi + 2);
  m.setD(8, edi);
  const u32 W = m.d(0x14);
  const u32 ecx = sx16(m.w(W + 0xd72));
  m.setD(0x38, ecx);
  m.setD(0x3c, sx16(m.w(W + 0xd74)));
  if (!bitAt(m, edi + 1, ecx & 7)) return;
  const u32 x = sx16(m.w(esi + 6)), y = sx16(m.w(esi + 8));
  m.setD(0x20, x);
  m.setD(0x24, y);
  const u32 obj = m.d(0x10);
  m.setW(obj + 0xe, static_cast<u16>(x));
  m.setW(obj + 0x10, static_cast<u16>(y));
  regionDone(m, r);
}

// 2e5b7: a completed region's chained record (+0x34) is looked up: the entries at +0x50 (twelve bytes each, a word number first, ended by a negative one) are
// searched for the number the player ([0x38]) has at +0x16; the one found takes the player's bit in its +2 and, if the chain asks (bit 1), the region at +8 is
// cleared for the player; the record's +4 is then handed on (2fe8e).
void chainLookup(Space& m, Regs& r) {
  const u32 chain = m.d(m.d(8) + 0x34);
  m.setD(0, chain);
  const u32 player = sx16(m.d(0x38));
  const u32 want = m.w(chain + player * 2 + 0x16);
  m.setD(0x20, withLow16(m.d(0x20), want));
  u32 at = chain + 0x50;
  for (;;) {
    m.setD(4, at);
    const u32 have = m.w(at);
    m.setD(0x24, withLow16(m.d(0x24), have));
    if (have & 0x8000) return;
    if (want < have) return;
    if (want == have) break;
    at += 0xc;
  }
  if (m.d(chain) >> 2 & 1) m.setB(at + 2, static_cast<u8>(m.b(at + 2) | static_cast<u8>(m.d(0x3c))));
  if (m.d(chain) >> 1 & 1) {
    const u32 other = m.d(at + 8);
    m.setD(0x20, other);
    if (other != 0) {
      m.setD(8, other);
      m.setB(other, static_cast<u8>(m.b(other) & ~(1u << (m.d(0x38) & 7))));
      m.setB(other + 2, static_cast<u8>(m.b(other + 2) & 0xfd));
      m.setB(other + 1, 0xff);
      m.setB(other + 3, 0);
      m.setB(other + 4, 0);
    }
  }
  m.setD(0, m.d(m.d(4) + 4));
  callPlain(m, r, 0x2fe8e);
}
void cmdPicture(Space& m, Regs& r) { callPlain(m, r, 0x27cec); }  // 2f79f (2fbb3)

// 2da7b: the start of a mode (the record's +2 is its description, made current at +0xd5e): the counters and flags of the modes are cleared, and the bit of the player taken
// from the lamps of the chained regions that hold lamps (bit 4).
void stepModeStart(Space& m, Regs&) {
  const u32 W = m.d(0x14);
  if (m.b(W + 0xd4f) != 0) return;
  m.setW(W + 0xd6c, 0);
  m.setB(W + 0xd2e, 0);
  const u32 ebp = m.d(m.d(4) + 2);
  m.setD(0, ebp);
  m.setW(ebp + 2, 0);
  m.setD(W + 0xd5e, ebp);
  m.setW(W + 0xd62, 0);
  m.setD(W + 0xd66, 0);
  m.setW(W + 0xd6e, 0);
  m.setB(W + 0xd50, 0);
  m.setB(W + 0xd4f, 0xff);
  m.setB(W + 0xd51, 0);
  m.setD(W + 0x2a5c, 0);
  m.setD(W + 0x2a58, 0);
  u32 ebx = m.d(W + 0x2a32);
  m.setD(0x20, ebx);
  while (ebx != 0) {
    m.setD(0, ebx);
    if (bitAt(m, ebx, 4)) {
      const u32 esi = m.d(ebx + 4);
      m.setD(0x20, esi);
      if (esi != 0) {
        m.setD(4, esi);
        clearBit(m, esi, m.d(0x38) & 7);
      }
    }
    ebx = m.d(m.d(0) + 0x30);
    m.setD(0x20, ebx);
  }
}

void stepSwap(Space& m, Regs&) {  // 2db5c
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  m.setD(edi + 2, m.d(edi + 0xa));
  m.setD(edi + 6, m.d(edi + 0xe));
  m.setB(edi, 0xff);
}

void stepSwitchOff(Space& m, Regs&) {  // 2db7b
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  m.setB(edi, 0);
}

void stepBitOff(Space& m, Regs&) {  // 2db8e
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(8, edi);
  clearBit(m, edi + 2, m.d(0x38) & 7);
}

void stepJump(Space& m, Regs& r) {  // 2dbad: the record's first word is the address of what goes on (a tail call)
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(0, edi);
  const u32 target = m.d(edi);
  const u32 ebp = m.d(0x14);
  m.setD(ebp + 0x2a70, edi);
  m.setB(ebp + 0x2a74, 0xff);
  m.setD(0x10, 0x2cd10);
  callPlain(m, r, target);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// The sequences (the lists of steps a mode goes through: 2dd8a, 2dca1, 2e08c) and their ends. The object [0] holds a list of entries of twelve bytes from +0x50 (the number
// of times the step is needed: +0, the bits of the players that have done it +2, the lamp +8), and per player the count done (+6 and +0x16 by player). 2dd8a looks at the
// counts and gives -1 (not yet) or 0 (this is the entry); it leaves the sign of its answer in [0x20], and its flags.
// ---------------------------------------------------------------------------------------------------------------------------------
u32 sequenceLook(Space& m, Regs& r) {
  auto lo = [&](u32 off, u32 v) { m.setD(off, withLow16(m.d(off), v)); };
  u32 si = m.d(0x38);
  const u32 obj = m.d(0);
  lo(0x20, m.w(obj + sx16(si) * 2 + 0x16));
  m.setD(4, obj + 0x50);
  m.setD(0x2c, 0);
  const bool one = bitAt(m, obj, 1);
  auto minus = [&]() { m.setD(0x20, 0xffffffffu); return 0xffffffffu; };
  auto zero = [&]() { m.setD(0x20, 0); return 0u; };
  auto negativeFirst = [&]() -> u32 {  // 2deef
    if ((m.d(0x24) & 0xffff) != 0xfffe) return minus();
    const u32 edi = m.d(4);
    lo(0x28, m.w(edi + 2));
    const u32 bx = m.d(0x38);
    const u32 edx = m.d(0);
    m.setW(edx + sx16(bx) * 2 + 0x16, static_cast<u16>(m.w(edx + sx16(bx) * 2 + 0x16) - m.w(0x28)));
    if ((m.d(0x2c) & 0xff) != 0) return sequenceLook(m, r);
    u32 esi = m.d(edx + 0x4c);
    m.setD(0x20, esi);
    if (esi != 0) {
      m.setD(8, edx);
      m.setD(0, esi);
      callPlain(m, r, 0x2fe8e);
      m.setD(0, m.d(8));
    }
    esi = m.d(0);
    m.setD(4, esi + 0x50);
    m.setD(esi + 0x30, m.d(esi + 0x28));
    m.setD(esi + 0x34, m.d(esi + 0x2c));
    lo(0x20, m.w(esi + 2));
    const u32 ecx = m.d(0x38);
    m.setW(esi + sx16(ecx) * 2 + 6, m.w(0x20));
    m.setW(esi + sx16(ecx) * 2 + 0x16, m.w(0x20));
    m.setD(esi + 0x38, 0);
    m.setD(esi + 0x3c, 0);
    for (;;) {
      const u32 e = m.d(4);
      if (static_cast<i16>(m.w(e)) < 0) return minus();
      clearBit(m, e + 2, m.d(0x38) & 7);
      m.setD(4, e + 0xc);
    }
  };
  if (one) {
    for (;;) {  // 2ddcc
      const u32 esi = m.d(4);
      lo(0x24, m.w(esi));
      if (static_cast<i16>(m.w(0x24)) < 0) return negativeFirst();
      if (!bitAt(m, esi + 2, m.d(0x38) & 7)) m.setD(0x2c, 0xffffffffu);
      const u32 a = m.w(0x20), b = m.w(0x24);
      if (a < b) return minus();
      if (a == b) {  // 2de6c
        const u32 n = m.d(0x38) & 7;
        const u32 ebp = m.d(4);
        if (bitAt(m, ebp + 2, n)) {
          m.setW(m.d(0) + sx16(m.d(0x38)) * 2 + 0x16, static_cast<u16>(m.w(m.d(0) + sx16(m.d(0x38)) * 2 + 0x16) + 1));
          m.setW(0x20, static_cast<u16>(m.w(0x20) + 1));
          continue;
        }
        const u32 ebx = m.d(ebp + 8);
        m.setD(0x28, ebx);
        if (ebx != 0) {
          m.setD(8, ebx);
          setBit(m, ebx, n);
          m.setB(ebx + 2, m.b(ebx + 2) | 2);
          m.setB(ebx + 3, 0);
          m.setB(ebx + 4, 8);
        }
        return zero();
      }
      const u32 ebx = m.d(m.d(4) + 8);
      m.setD(0x28, ebx);
      if (ebx != 0) {
        m.setD(8, ebx);
        clearBit(m, ebx, m.d(0x38) & 7);
        m.setB(ebx + 2, m.b(ebx + 2) & 0xfd);
        m.setB(ebx + 1, 0xff);
        m.setB(ebx + 3, 0);
        m.setB(ebx + 4, 0);
      }
      m.setD(4, m.d(4) + 0xc);
    }
  }
  for (;;) {  // 2dfda
    const u32 esi = m.d(4);
    lo(0x24, m.w(esi));
    if (static_cast<i16>(m.w(0x24)) < 0) return negativeFirst();
    const u32 n = m.d(0x38) & 7;
    if (!bitAt(m, esi + 2, n)) m.setD(0x2c, 0xffffffffu);
    const u32 a = m.w(0x20), b = m.w(0x24);
    if (a < b) return minus();
    if (a != b) { m.setD(4, m.d(4) + 0xc); continue; }
    if (!bitAt(m, m.d(4) + 2, n)) return zero();
    m.setW(m.d(0) + sx16(m.d(0x38)) * 2 + 0x16, static_cast<u16>(m.w(m.d(0) + sx16(m.d(0x38)) * 2 + 0x16) + 1));
    m.setW(0x20, static_cast<u16>(m.w(0x20) + 1));
    m.setD(4, m.d(4) + 0xc);
  }
}

void sequenceLookRoutine(Space& m, Regs& r) {  // 2dd8a
  const u32 res = sequenceLook(m, r);
  r.logicFlags(res);
}

// 2dca1 (and 2e08c, which stops after the look): the object [8] has a sequence (+0x34 names it): the count of the player (+6) goes up by one unless it has reached the number
// the sequence wants (+4); when it gets there the event of +0x48 is queued; and when the look says the entry is reached, the lamp's bit goes to the record [4] and its event is queued.
void sequenceStep(Space& m, Regs& r, bool full) {
  const u32 edi = m.d(m.d(8) + 0x34);
  m.setD(0, edi);
  const u32 ebx0 = sx16(m.d(0x38));
  m.setD(0x20, withLow16(m.d(0x20), m.w(edi + ebx0 * 2 + 6)));
  m.setD(0x28, withLow16(m.d(0x28), m.w(edi + 4)));
  const u32 cx = m.w(0x20), dx = m.w(0x28);
  if (dx != 0 && cx == dx) return;
  u32 si = (cx + 1) & 0xffff;
  m.setD(0x20, withLow16(m.d(0x20), si));
  const u32 ebx = m.d(0);
  const u32 ebp = sx16(m.d(0x38));
  m.setW(ebx + ebp * 2 + 6, static_cast<u16>(si));
  m.setW(ebx + ebp * 2 + 0x16, static_cast<u16>(m.w(ebx + ebp * 2 + 0x16) + 1));
  const u32 need = m.w(0x28);
  if (need != 0 && si >= need) {
    const u32 esi = m.d(ebx + 0x48);
    m.setD(0x20, esi);
    if (esi != 0) {
      m.setD(8, ebx);
      m.setD(0, esi);
      callPlain(m, r, 0x2fe8e);
      m.setD(0, m.d(8));
    }
  }
  const u32 res = sequenceLook(m, r);
  if (!full) return;
  if (res & 0x80000000u) return;
  if (bitAt(m, m.d(0), 2)) {
    const u32 rec = m.d(4);
    m.setB(rec + 2, static_cast<u8>(m.b(rec + 2) | static_cast<u8>(m.d(0x3c))));
  }
  m.setD(0, m.d(m.d(4) + 4));
  callPlain(m, r, 0x2fe8e);
}
void sequenceStepFull(Space& m, Regs& r) { sequenceStep(m, r, true); }   // 2dca1
void sequenceStepShort(Space& m, Regs& r) { sequenceStep(m, r, false); }  // 2e08c

// 2e13d: the totals of the object's sequence (+0x38, six packed bytes) are added to its sum (+0x40), and when the sum has passed the limit (+0x40's own, +0x44)
// the totals become the limit.
void sequenceTotals(Space& m, Regs& r) {
  const u32 esi0 = m.d(8);
  const u32 edi = m.d(esi0 + 0x34);
  m.setD(0, edi);
  m.setD(4, edi + 0x38);
  m.setD(0xc, edi + 0x40);
  Decimal d{r.flags};
  addPoints(m, d, m.d(4), m.d(0xc));
  m.setD(4, m.d(4) - 6);
  m.setD(0xc, m.d(0xc) - 6);
  const u32 esi = m.d(0);
  const u32 ebp = m.d(esi + 0x38), ebx = m.d(esi + 0x3c), ecx = m.d(esi + 0x40);
  m.setD(0x20, ebp);
  m.setD(0x24, ebx);
  m.setD(0x28, ecx);
  if (static_cast<i32>(ecx) < 0) return;
  if (ebp < ecx) return;
  if (ebx < m.d(esi + 0x44)) return;
  m.setD(esi + 0x38, m.d(esi + 0x40));
  m.setD(esi + 0x3c, m.d(esi + 0x44));
}

void modeTime(Space& m, Regs&) {  // 2e21d
  const u32 W = m.d(0x14);
  if (m.b(W + 0xd50) == 0) return;
  u32 edi = withLow16(m.d(0x24), m.w(W + 0xd62));
  m.setD(0x24, edi);
  if (static_cast<i16>(edi & 0xffff) < 0) return;
  const u32 ebx = m.d(8) + 0x34;
  const u32 cx = m.w(ebx), dx = m.w(ebx + 2);
  u32 ecx = cx * m.w(W + 0x50);
  m.setD(0x20, ecx);
  const u32 edx = dx * m.w(W + 0x50);
  m.setD(0x28, edx);
  edi = withLow16(edi, edi + ecx);
  m.setD(0x24, edi);
  if ((ecx & 0xffff) > (edx & 0xffff)) {
    ecx = withLow16(ecx, edx);
    m.setD(0x20, ecx);
  }
  m.setW(m.d(0x14) + 0xd62, static_cast<u16>(m.d(0x20)));
}

void playerScore2e29f(Space& m, Regs& r) {  // 2e29f
  const u32 edi = m.d(m.d(0x14) + 0xd76);
  m.setD(0, edi);
  m.setD(0xc, edi + 0x10);
  callPlain(m, r, 0x2fdd3);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// What a completed region does (the twenty kinds the table at 2da0a names, for 2d907): most score points or set a flag of the player's record (world +0xd76), the object
// of the region being [8] and its sequence what +0x34 of it names.
// ---------------------------------------------------------------------------------------------------------------------------------
u32 playerRecord(Space& m) { return m.d(m.d(0x14) + 0xd76); }

void pointsOf(Space& m, Regs& r, u32 where) {  // 2fd11 with the points at `where`
  m.setD(0xc, where);
  callPlain(m, r, 0x2fd11);
}

void doneNothing(Space&, Regs&) {}  // 2da7a, 2e37d, 2e37e
void doneBoth(Space& m, Regs& r) { callPlain(m, r, 0x2e13d); sequenceStepFull(m, r); }  // 2dc86
void doneAll(Space& m, Regs& r) {  // 2dc91
  callPlain(m, r, 0x2e13d);
  sequenceStepFull(m, r);
  callPlain(m, r, 0x2e6cc);
}
void donePlayerPointsOne(Space& m, Regs& r) {  // 2e2c0
  const u32 edi = playerRecord(m);
  m.setD(0, edi);
  pointsOf(m, r, edi + 8);
}
void donePlayerPointsTwo(Space& m, Regs& r) {  // 2e6ab
  const u32 edi = playerRecord(m);
  m.setD(0, edi);
  pointsOf(m, r, edi + 0x10);
}
void doneExtraBall(Space& m, Regs&) {  // 2e2e1
  const u32 W = m.d(0x14);
  const u32 ebp = m.d(m.d(W + 0x290a));
  m.setD(0x20, ebp);
  if (ebp != 0) { m.setD(4, ebp); m.setB(ebp + 5, 0xff); }
  const u32 edi = playerRecord(m);
  m.setD(0, edi);
  m.setB(edi + 0x10, static_cast<u8>(m.b(edi + 0x10) + 1));
}
void doneLamps(Space& m, Regs&) {  // 2e31c
  u32 edi = m.d(m.d(8) + 0x34);
  m.setD(0x20, edi);
  if (edi != 0) { m.setD(4, edi); m.setB(edi, 0xff); }
  edi = playerRecord(m);
  m.setD(0, edi);
  const u32 ebx = m.d(m.d(8) + 8);
  m.setD(0x20, ebx);
  if (ebx != 0) { m.setD(4, ebx); m.setB(ebx, static_cast<u8>(m.b(ebx) | static_cast<u8>(m.d(0x3c)))); }
  m.setB(m.d(0) + 0x11, 0xff);
}
void doneFlag14(Space& m, Regs&) {  // 2e37f
  const u32 edi = playerRecord(m);
  m.setD(0, edi);
  m.setB(edi + 0x14, 0xff);
}
void doneMultiplier(Space& m, Regs&) {  // 2e43a
  const u32 edi = playerRecord(m);
  m.setD(0, edi);
  m.setW(edi + 0x12, m.w(m.d(8) + 0x34));
}
void doneSumAdd(Space& m, Regs& r) {  // 2e45c: the object's sequence sum (+0x40) is added to its totals (+0x38)
  m.setD(4, m.d(8) + 0x40);
  const u32 edi = m.d(m.d(8) + 0x34);
  m.setD(0, edi);
  m.setD(8, edi + 0x38);
  Decimal d{r.flags};
  addPoints(m, d, m.d(4), m.d(8));
  m.setD(4, m.d(4) - 6);
  m.setD(8, m.d(8) - 6);
}
void doneEvent(Space& m, Regs& r) {  // 2e5a2
  m.setD(0, m.d(m.d(8) + 0x34));
  callPlain(m, r, 0x2fe8e);
}
void doneSequencePoints(Space& m, Regs& r) {  // 2e6cc
  const u32 edi = m.d(m.d(8) + 0x34);
  m.setD(0, edi);
  pointsOf(m, r, edi + 0x40);
}
void doneSequenceTotals(Space& m, Regs& r) {  // 2e778
  const u32 edi = m.d(m.d(8) + 0x34);
  m.setD(0, edi);
  pointsOf(m, r, edi + 0x38);
}
void doneRepeatPoints(Space& m, Regs& r) {  // 2e6ea: the sequence's points (+0x40) are scored as many times as the object's count (+0x38) says, less what the player has done (+6)
  const u32 esi = m.d(8);
  const u32 edi = m.d(esi + 0x34);
  m.setD(0, edi);
  u32 ebp = withLow16(m.d(0x20), m.w(esi + 0x38));
  m.setD(0x20, ebp);
  const u32 ebx = m.d(0x38);
  const u32 ecx = sx16(ebx);
  const u32 dx = m.w(edi + ecx * 2 + 6);
  m.setW(0x28, static_cast<u16>(dx));
  const u32 diff = (dx - (ebp & 0xffff)) & 0xffff;
  m.setD(0x24, withLow16(m.d(0x24), diff));
  if (diff & 0x8000) {
    m.setD(0x20, withLow16(ebp, m.w(0x28)));
    m.setW(edi + ecx * 2 + 6, 0);
  }
  u32 si = (m.d(0x20) - 1) & 0xffff;
  m.setD(0x20, withLow16(m.d(0x20), si));
  if (si & 0x8000) return;
  for (;;) {
    pointsOf(m, r, m.d(0) + 0x40);
    const u32 w = m.w(0x20);
    m.setW(0x20, static_cast<u16>(w - 1));
    if (w == 0) break;
  }
}
void doneTwoWords(Space& m, Regs& r) {  // 2e796
  const u32 edi = m.d(m.d(8) + 0x34);
  m.setD(0, edi);
  u32 ebp = edi + 2;
  m.setD(edi + 0x22, m.d(ebp));
  ebp += 4;
  m.setD(edi + 0x26, m.d(ebp));
  ebp += 4;
  pointsOf(m, r, ebp);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// Points to the player's own sum, a thing started, a chain of objects marked, and the handlers of a target (2c9d4) and a gate (2c719).
// ---------------------------------------------------------------------------------------------------------------------------------
void pointsToPlayer(Space& m, Regs& r) {  // 2fdd3: the points at [0xc] are added to the player's record at +0x10 (the record is [0x10] while it is done)
  const u32 s10 = m.d(0x10), s0 = m.d(0);
  const u32 W = m.d(0x14);
  const u32 esi = m.d(W + 0xd76);
  m.setD(0x10, esi);
  m.setD(0, esi + 0x10);
  Decimal d{r.flags};
  addPoints(m, d, m.d(0xc), m.d(0));
  m.setD(0xc, m.d(0xc) - 6);
  m.setD(0, m.d(0) - 6);
  m.setD(0, s0);
  m.setD(0x10, s10);
}

void thingStart(Space& m, Regs& r) {  // 2fedb
  const u32 esi = m.d(0);
  const u32 di = m.w(esi) & 1;
  m.setD(0x20, withLow16(m.d(0x20), di));
  if (di != 0) {
    const u32 W = m.d(0x14);
    if (m.d(W + 0x2a2e) == 0) callPlain(m, r, 0x2fba8);
    const u32 W2 = m.d(0x14);
    m.setD(W2 + 0x2a58, esi);
    m.setD(W2 + 0x2a5c, 0);
    return;
  }
  // 2ff23: the message (the record [0], with its priority +2 and its sub-priority +3) is put in the queue of the matrix (64 places at +0x2a2a, the head index +0x2a26): one with
  // a lower priority than the one shown is let go, a higher one (or a negative one) clears the queue and the screen first.
  const u32 saved4 = m.d(4);
  const u32 rec = m.d(0);
  const u32 bl = m.b(rec + 3);
  m.setD(0x24, (m.d(0x24) & ~0xffu) | bl);
  const u32 cl = m.b(rec + 2);
  m.setD(0x20, (m.d(0x20) & ~0xffu) | cl);
  const u32 W = m.d(0x14);
  bool clear = true, queue = true;
  if (!(cl & 0x80)) {
    const u32 shown = m.b(W + 0x2a3a);
    if (cl < shown) { clear = false; queue = false; }
    else if (cl == shown) {
      const u32 sub = m.b(W + 0x2a3b);
      if (bl < sub) { clear = false; queue = false; }
      else if (bl > sub) clear = false;
    } else clear = true;
  }
  if (queue) {
    if (clear) {
      m.setD(W + 0x2a2a, 0xf71c);
      m.setD(0xf71c, 0);
      m.setW(W + 0x2a26, 0);
      m.setW(W + 0x2a28, 0);
      const u32 s0 = m.d(0), s24 = m.d(0x24), s20 = m.d(0x20);
      callPlain(m, r, 0x2fba8);
      callPlain(m, r, 0xba9b);
      m.setD(0x20, s20);
      m.setD(0x24, s24);
      m.setD(0, s0);
      m.setB(W + 0x2a3c, 0);
      m.setD(W + 0x2a2e, 0);
      m.setW(W + 0x2a40, 0);
      m.setW(W + 0x2a3e, 0);
      m.setD(W + 0x2a50, 0);
    }
    const u32 edi = m.d(W + 0x2a2a);
    m.setD(4, edi);
    const u32 ebp = withLow16(m.d(0x28), m.w(W + 0x2a26));
    m.setD(0x28, ebp);
    m.setD(edi + sx16(ebp) * 4, m.d(0));
    m.setD(edi + sx16(ebp) * 4 + 4, 0);
    m.setW(W + 0x2a26, static_cast<u16>((m.w(W + 0x2a26) + 1) & 0x3f));
    m.setB(W + 0x2a3a, static_cast<u8>(m.d(0x20)));
    m.setB(W + 0x2a3b, static_cast<u8>(m.d(0x24)));
  }
  m.setD(4, saved4);
}

void chainMark(Space& m, Regs&) {  // 2ef17: the object [8] is put on the list at +0x1822 (kind 0x10), and the chain of its first record (+0x10) is marked (+2 bit 0)
  const u32 saved = m.d(4);
  const u32 W = m.d(0x14);
  u32 esi = m.d(W + 0x1822);
  m.setW(esi, 0x10);
  esi += 2;
  const u32 ebp = m.d(8);
  m.setD(esi, ebp);
  esi += 4;
  m.setD(4, esi);
  m.setD(W + 0x1822, esi);
  m.setD(0, m.d(ebp));
  for (;;) {
    const u32 rec = m.d(0);
    m.setB(rec + 2, m.b(rec + 2) | 1);
    const u32 edi = m.d(rec + 0x10);
    m.setD(0x20, edi);
    if (edi == 0) break;
    m.setD(0, edi);
  }
  m.setD(4, saved);
}

void targetHit(Space& m, Regs& r) {  // 2c9d4
  u32 esi = m.d(0);
  m.setD(4, m.d(esi + 0x22));
  u32 ebp = m.d(esi + 2);
  m.setD(0x20, ebp);
  if (ebp != 0) {
    m.setD(8, ebp);
    const u32 W = m.d(0x14);
    ebp = withLow16(ebp, m.w(W + 0xd72));
    m.setD(0x20, ebp);
    setBit(m, m.d(8), ebp & 7);
  }
  m.setD(0xc, m.d(4) + 0x16);
  callPlain(m, r, 0x2fbbf);
  esi = m.d(0);
  u32 edi = m.d(esi + 6);
  m.setD(0x20, edi);
  if (edi != 0) {
    m.setD(0, edi);
    callPlain(m, r, 0x9f2c);
    m.setD(0, esi);
  }
  esi = m.d(0);
  m.setB(esi + 0xb, 0xff);
  const u32 W = m.d(0x14);
  u32 p = m.d(W + 0x2a60) - 4;
  m.setD(p, esi);
  p -= 2;
  m.setD(8, p);
  m.setW(p, 1);
  m.setD(W + 0x2a60, p);
  m.setD(0x20, m.d(m.d(4)));
  for (;;) {
    const u32 cur = m.d(0x20);
    m.setD(8, cur);
    if (m.b(cur + 0xb) == 0) return;
    const u32 next = m.d(cur + 0x1e);
    m.setD(0x20, next);
    if (next == 0) break;
  }
  const u32 rec = m.d(4);
  m.setD(0xc, rec);
  const u32 ev = m.d(rec + 0x16);
  m.setD(0x20, ev);
  if (ev != 0) { m.setD(0, ev); callPlain(m, r, 0x2fe8e); }
  const u32 at = m.d(0xc);
  if (bitAt(m, at + 4, 0)) return;
  const u32 W2 = m.d(0x14);
  u32 b = m.d(W2 + 0x2ad0) - 4;
  m.setD(8, b);
  m.setD(b, at);
  m.setD(W2 + 0x2ad0, b);
}

void gateHit(Space& m, Regs& r) {  // 2c719
  const u32 esi = m.d(0x10);
  if (bitAt(m, esi + 1, 7)) return;
  const u32 ebx = m.d(m.d(0) + 0xa);
  m.setD(4, ebx);
  u32 ecx = (m.d(0x20) & ~0xffu) | m.b(ebx + 1);
  m.setD(0x20, ecx);
  if ((ecx & 0xff) != 0) return;
  if (m.b(ebx + 2) != 0) {
    ecx = m.d(ebx + 0x2c);
    m.setD(0x20, ecx);
    if (ecx != 0) {
      m.setD(4, ecx);
      const u32 W = m.d(0x14);
      const u32 edi = withLow16(m.d(0x24), m.w(W + 0xd74));
      m.setD(0x24, edi);
      m.setB(ecx, static_cast<u8>(m.b(ecx) | static_cast<u8>(edi)));
    }
    const u32 e = m.d(4);
    m.setB(e + 3, static_cast<u8>(m.b(e + 3) + 1));
    const u32 W2 = m.d(0x14);
    m.setW(W2 + 0x2a6c, static_cast<u16>(m.w(W2 + 0x2a6c) + 1));
  }
  const u32 s = m.d(0x10);
  m.setB(m.d(4) + 1, m.b(s + 0xa));
  m.setB(s + 1, m.b(s + 1) | 0x80);
  m.setD(0xc, m.d(4) + 0x2c);
  callPlain(m, r, 0x2fbbf);
  m.setD(0, 0x100ce);
  callPlain(m, r, 0x3007a);
  const u32 edi = m.d(m.d(4) + 0x14);
  m.setD(0x20, edi);
  if (edi != 0) { m.setD(0, edi); callPlain(m, r, 0x2fe8e); }
}


// ---------------------------------------------------------------------------------------------------------------------------------
// The commands of the matrix's scripts (the record at [4]: +2 its first argument, the words after), and the lamp records.
// ---------------------------------------------------------------------------------------------------------------------------------
void lampRecord(Space& m, Regs& r) {  // 28e7b: the lamp [0] (its number +8, its colour and place +0, +4) is entered in the table of lamps (0x285bd, eight bytes each)
  const u32 ebx = m.d(0);
  const u32 esi = m.d(ebx + 8);
  m.setB(esi * 8 + 0x285bd, static_cast<u8>(m.d(0x20)));
  const u32 a0 = m.d(ebx);
  m.setW(esi * 8 + 0x285be, static_cast<u16>(a0));
  const u32 a4 = m.d(ebx + 4);
  m.setW(esi * 8 + 0x285c0, static_cast<u16>(a4));
  r.ebx() = ebx;
  r.esi() = esi;
  r.eax() = a4;
}

void paletteCommand(Space& m, Regs& r, u32 table) {  // ba9b / bab6: twelve bytes (the colours from 0xfc) go to the palette, a quarter of their value
  m.portOut(0x3c8, 0xfc);
  for (u32 i = 0; i < 12; i++) m.portOut(0x3c9, static_cast<u8>(m.b(table + i) >> 2));
  r.edx() = 0x3c9;
  r.ecx() = 0;
  r.esi() = table + 12;
  r.eax() = (r.eax() & ~0xffu) | (m.b(table + 11) >> 2);
}
void paletteA(Space& m, Regs& r) { paletteCommand(m, r, 0xba83); }  // ba9b
void paletteB(Space& m, Regs& r) { paletteCommand(m, r, 0xba8f); }  // bab6

void cmdClear(Space& m, Regs& r) { callPlain(m, r, 0x2fba8); }            // 2f7a5
void cmdClearScreen(Space& m, Regs& r) { callPlain(m, r, 0x27259); }      // 2fbb9, 2f7ab
void cmdClearScreen2(Space& m, Regs& r) { callPlain(m, r, 0x2fbb9); }     // 2f7ab
void cmdSetWord(Space& m, Regs&) { m.setW(m.d(0x14) + 0x2a40, m.w(m.d(4) + 2)); }  // 2f7b1
void cmdCall(Space& m, Regs& r) {  // 2f7ca
  const u32 edi = m.d(m.d(4) + 2);
  m.setD(0, edi);
  callPlain(m, r, edi);
}
void cmdTextTimed(Space& m, Regs& r) {  // 2f7de
  const u32 esi = m.d(4);
  m.setD(0, m.d(esi + 2));
  const u32 v = m.w(esi + 6) & m.w(0xbad4);
  m.setD(0x20, withLow16(m.d(0x20), v));
  if (v != 0) callPlain(m, r, 0x27783);
}
void cmdPalette(Space& m, Regs& r) { callPlain(m, r, 0xbab6); }  // 2f80c
void cmdNumberAt(Space& m, Regs& r) {  // 2f812
  const u32 esi = m.d(4);
  m.setD(0, m.d(esi + 2) + sx16(m.d(0x38)) * 2);
  const u32 ecx = esi + 6;
  m.setD(0x2c, sx16(m.w(ecx)));
  m.setD(0x30, sx16(m.w(ecx + 2)));
  m.setD(0x34, sx16(m.w(ecx + 4)));
  m.setD(0x38, sx16(m.w(ecx + 6)));
  callPlain(m, r, 0x1015e);
}
void cmdPaletteA(Space& m, Regs& r) { callPlain(m, r, 0xba9b); }  // 2f9c9
void cmdFour(Space& m, Regs& r, u32 where) {
  const u32 edi = m.d(4) + 2;
  m.setD(0x2c, sx16(m.w(edi)));
  m.setD(0x30, sx16(m.w(edi + 2)));
  m.setD(0x34, sx16(m.w(edi + 4)));
  m.setD(0x38, sx16(m.w(edi + 6)));
  m.setD(0, where);
  callPlain(m, r, 0x1010a);
}
void cmdNumber(Space& m, Regs& r) { cmdFour(m, r, m.d(0x14) + 0x2a70); }  // 2f982
void cmdAnimation(Space& m, Regs&) {  // 2f9cf: an animation of the matrix is started (the record at +0x2a50, its five numbers, and where it begins)
  const u32 esi0 = m.d(4);
  const u32 edi = m.d(esi0 + 2);
  m.setD(0, edi);
  const u32 W = m.d(0x14);
  m.setD(W + 0x2a50, edi);
  const u32 ebx = esi0 + 6;
  u32 ecx = sx16(m.w(ebx));
  const u32 dx = sx16(m.w(ebx + 2));
  m.setD(0x24, dx);
  const u32 ax = sx16(m.w(ebx + 4));
  m.setD(0x28, ax);
  const u32 di = sx16(m.w(ebx + 6));
  m.setD(0x2c, di);
  const u32 bp = sx16(m.w(ebx + 8));
  m.setD(0x30, bp);
  ecx = withLow16(ecx, (ecx & 0xffff) >> 4);
  ecx = withLow16(ecx, (ecx & 0xffff) * 2);
  m.setD(0x20, ecx);
  const u32 esi = m.d(0);
  const u32 b = esi + 6;
  m.setW(b, static_cast<u16>(ecx));
  m.setW(b + 2, static_cast<u16>(dx));
  m.setW(b + 4, static_cast<u16>(ax));
  m.setW(b + 6, static_cast<u16>(di));
  m.setW(b + 8, static_cast<u16>(bp));
  m.setW(esi + 0x12, m.w(esi + 0x22));
  m.setB(esi + 0x10, 0);
  m.setD(esi + 0x16, 0);
}
void cmdRepeat(Space& m, Regs&) {  // 2fa56
  const u32 esi = m.d(4);
  const u32 edi = withLow16(m.d(0x20), m.w(esi + 2));
  m.setD(0x20, edi);
  const u32 W = m.d(0x14);
  m.setW(W + 0x2a4e, static_cast<u16>(m.w(W + 0x2a4e) - 1));
  if (m.w(W + 0x2a4e) != 0) m.setW(m.d(0) + 4, static_cast<u16>(edi));
}
void cmdScoreText(Space& m, Regs& r) {  // 2fa88
  const u32 edi = m.d(4) + 2;
  m.setD(0x2c, sx16(m.w(edi)));
  m.setD(0x30, sx16(m.w(edi + 2)));
  const u32 ecx = sx16(m.w(edi + 4));
  m.setD(0x34, ecx);
  m.setD(0x38, sx16(m.w(edi + 6)));
  const u32 esi = m.d(m.d(0x14) + 0xd76) + 8;
  m.setD(0, esi);
  if ((ecx & 0xffff) == 1 && m.w(esi - 8) != 0) m.setD(0x34, withLow16(ecx, (ecx & 0xffff) + 2));
  callPlain(m, r, 0x275e4);
}
void cmdRepeatSet(Space& m, Regs&) { m.setW(m.d(0x14) + 0x2a4e, m.w(m.d(4) + 2)); }  // 2fae9
void cmdSound(Space& m, Regs& r) {  // 2fb02
  m.setD(0, m.d(m.d(4) + 2));
  callPlain(m, r, 0x3007a);
}
void cmdText(Space& m, Regs& r) {  // 2fb17
  m.setD(0, m.d(m.d(4) + 2));
  callPlain(m, r, 0x27783);
}
void cmdNumberFrom(Space& m, Regs& r) {  // 2fb2c
  const u32 esi = m.d(4);
  m.setD(0, m.d(esi + 2));
  const u32 ebp = esi + 6;
  m.setD(0x2c, sx16(m.w(ebp)));
  m.setD(0x30, sx16(m.w(ebp + 2)));
  m.setD(0x34, sx16(m.w(ebp + 4)));
  m.setD(0x38, sx16(m.w(ebp + 6)));
  callPlain(m, r, 0x1010a);
}
void cmdMessageTime(Space& m, Regs&) {  // 2fb6f
  const u32 esi = m.d(4);
  const u32 W = m.d(0x14);
  const u32 edi = m.w(esi + 2) * m.w(W + 0x50);
  m.setD(0x20, edi);
  m.setW(W + 0x2a3e, static_cast<u16>(edi));
  m.setB(W + 0x2a3c, 0xff);
}

// 305e3: the number in [0x20] (its three low nibbles) is made packed decimal, in the word at 0x30782 (as numberText does at 30581): for each nibble not 0 its decimal value
// at its place (the tables at 30585, 305a5, 305c5) is added. The result is put in the low word of [0x20].
void numberBcd(Space& m, Regs&) {
  m.setW(0x30782, 0);
  m.setD(0, 0x30784);
  u32 ecx = m.d(0x20) & 0xf;
  m.setD(0x28, ecx);
  Decimal d{0};
  auto add = [&](u32 nibble, u32 table) {
    const u32 t = nibble * 2 + table;
    m.setD(4, t - 2);
    d.f &= ~Decimal::CF_;
    for (u32 i = 0; i < 2; i++) m.setB(0x30782 + i, d.daa(d.adc(m.b(0x30782 + i), m.b(t - 2 + i))));
  };
  if (ecx != 0) add(ecx, 0x30585);
  u32 esi = m.d(0x20);
  esi = withLow16(esi, (esi & 0xffff) >> 4);
  m.setD(0x20, esi);
  ecx = (m.d(0x28) & ~0xffu) | (esi & 0xf);
  m.setD(0x28, ecx);
  if ((ecx & 0xff) != 0) add(ecx & 0xff, 0x305a5);
  esi = m.d(0x20);
  esi = withLow16(esi, (esi & 0xffff) >> 4);
  m.setD(0x20, esi);
  ecx = (m.d(0x28) & ~0xffu) | (esi & 0xf);
  m.setD(0x28, ecx);
  if ((ecx & 0xff) != 0) add(ecx & 0xff, 0x305c5);
  m.setD(0x20, withLow16(m.d(0x20), m.w(0x30782)));
}
void numberToText(Space& m, Regs& r, bool swap) {  // 1010a (the word before [0] with its bytes swapped) and 1015e: the number of that word is the matrix's text
  const u32 esi = m.d(0);
  u32 eax = withLow16(m.d(0x20), m.w(esi - 2));
  m.setD(0x20, eax);
  u32 ax = eax & 0xffff;
  if (swap) ax = (ax << 8 | ax >> 8) & 0xffff;
  ax &= 0xfff;
  m.setD(0x20, withLow16(eax, ax));
  callPlain(m, r, 0x305e3);
  m.setD(0x10102, 0);
  m.setD(0x10106, 0);
  m.setW(0x10106, m.w(0x20));
  m.setD(0, 0x1010a);
  callPlain(m, r, 0x275e4);
}
void textFromSwapped(Space& m, Regs& r) { numberToText(m, r, true); }   // 1010a
void textFromNumber(Space& m, Regs& r) { numberToText(m, r, false); }   // 1015e

// 2e7c8: a record's time (+0x38, in seconds) is turned to ticks (times the world's +0x50) and put in the record named by its +0x34 (+0x26).
void timeToTicks(Space& m, Regs&) {
  const u32 rec = m.d(8);
  const u32 target = m.d(rec + 0x34);
  m.setD(0, target);
  const u32 ticks = static_cast<u32>(m.w(rec + 0x38)) * m.w(m.d(0x14) + 0x50);
  m.setD(0x20, ticks);
  m.setW(target + 0x26, static_cast<u16>(ticks));
}

// 2dbdf: a mode's start values: the record at [4] names (+2) a region (kept if the player's bit is set in its +1, else 0, put at world +0xd66), a time (+6, in
// seconds: times the second's ticks at +0x50, put at +0xd62) and a number (+8, at +0xd6a); the mode is on (+0xd50).
void modeValues(Space& m, Regs&) {
  const u32 rec = m.d(4);
  u32 v = m.d(rec + 2);
  m.setD(0x20, v);
  if (v != 0) {
    m.setD(0, v);
    if (!bitAt(m, v + 1, m.d(0x38) & 7)) { v = 0; m.setD(0x20, 0); }
  }
  const u32 W = m.d(0x14);
  m.setD(W + 0xd66, m.d(0x20));
  u32 esi = withLow16(m.d(0x20), m.w(rec + 6));
  m.setD(0x20, esi);
  const u16 si = static_cast<u16>(esi);
  if (si != 0) {
    if (!(si & 0x8000)) {
      esi = static_cast<u32>(si) * m.w(W + 0x50);
      m.setD(0x20, esi);
    }
    m.setW(W + 0xd62, static_cast<u16>(esi));
  }
  m.setW(W + 0xd6a, m.w(rec + 8));
  m.setB(W + 0xd50, 0xff);
}

void cmdTextAt(Space& m, Regs& r) {  // 2f712: the text at +2 of the record at [4], its four numbers at +6
  const u32 esi = m.d(4);
  m.setD(0, m.d(esi + 2));
  for (u32 i = 0; i < 4; i++) m.setD(0x2c + i * 4, sx16(m.w(esi + 6 + i * 2)));
  callPlain(m, r, 0x275e4);
}
void cmdTextHere(Space& m, Regs& r) {  // 2f755: the same for the current object's own text (+0x10 of the one at world +0xd76)
  const u32 esi = m.d(4);
  for (u32 i = 0; i < 4; i++) m.setD(0x2c + i * 4, sx16(m.w(esi + 2 + i * 2)));
  m.setD(0, m.d(m.d(0x14) + 0xd76) + 0x10);
  callPlain(m, r, 0x275e4);
}

void cmdAnimationOnce(Space& m, Regs&) {  // 2f68d: as 2f9cf, with four numbers, and only when the animation is not the one already shown (world +0x2a5c)
  const u32 esi = m.d(4);
  const u32 edi = m.d(esi + 2);
  m.setD(0, edi);
  const u32 W = m.d(0x14);
  if (edi == m.d(W + 0x2a5c)) return;
  m.setD(W + 0x2a5c, edi);
  const u32 ebx = esi + 6;
  u32 ecx = sx16(m.w(ebx));
  const u32 dx = sx16(m.w(ebx + 2)), ax = sx16(m.w(ebx + 4)), di = sx16(m.w(ebx + 6));
  m.setD(0x24, dx);
  m.setD(0x28, ax);
  m.setD(0x2c, di);
  ecx = withLow16(ecx, (ecx & 0xffff) >> 4);
  ecx = withLow16(ecx, (ecx & 0xffff) * 2);
  m.setD(0x20, ecx);
  const u32 p = edi + 6;
  m.setW(p, static_cast<u16>(ecx));
  m.setW(p + 2, static_cast<u16>(dx));
  m.setW(p + 4, static_cast<u16>(ax));
  m.setW(p + 6, static_cast<u16>(di));
  m.setW(edi + 0x12, m.w(edi + 0x22));
  m.setB(edi + 0x10, 0);
  m.setD(edi + 0x16, 0);
}

}  // namespace

void addResetRoutines(std::vector<Routine>& into) {
  into.push_back({0x28e5d, "lampSet", lampSet, (1u << Regs::EAX) | (1u << Regs::EBX) | (1u << Regs::ESI), 0, 6, false});
  into.push_back({0x30368, "numberText", numberText, (1u << Regs::ECX) | (1u << Regs::EDX) | (1u << Regs::EBX) | (1u << Regs::ESI) | (1u << Regs::EDI) | (1u << Regs::EBP), 0, 120, false});
  into.push_back({0x2f85c, "matrixStart", matrixStart, (1u << Regs::EBX) | (1u << Regs::ESI) | (1u << Regs::EDI) | (1u << Regs::EBP), 0, 40, false});
  into.push_back({0x1187f, "bumper1187f", bumper1187f, 0, 0, 120, false});
  into.push_back({0x11893, "bumper11893", bumper11893, 0, 0, 120, false});
  into.push_back({0x118ad, "bumper118ad", bumper118ad, 0, 0, 120, false});
  into.push_back({0x118c7, "bumper118c7", bumper118c7, 0, 0, 120, false});
  into.push_back({0x2d20f, "stepNothing", stepNothing, 0, 0, 30, false});
  into.push_back({0x2d210, "stepTimer", stepTimer, 0, 0, 30, false});
  into.push_back({0x2d23e, "stepLampOff", stepLampOff, 0, 0, 30, false});
  into.push_back({0x2d274, "stepAreaReset", stepAreaReset, 0, 0, 30, false});
  into.push_back({0x2d326, "stepRegionOff", stepRegionOff, 0, 0, 30, false});
  into.push_back({0x2d358, "stepBoxWatch", stepBoxWatch, 0, 0, 30, false});
  into.push_back({0x2d36e, "stepRegionOn", stepRegionOn, 0, 0, 30, false});
  into.push_back({0x2d491, "stepRegionTimed", stepRegionTimed, 0, 0, 30, false});
  into.push_back({0x2d5c7, "stepVarSet", stepVarSet, 0, 0, 30, false});
  into.push_back({0x2d5e0, "stepMatrixMessage", stepMatrixMessage, 0, 0, 30, false});
  into.push_back({0x2d5f4, "stepPokeWord", stepPokeWord, 0, 0, 30, false});
  into.push_back({0x2d60a, "stepBallOut", stepBallOut, 0, 0, 30, false});
  into.push_back({0x2d67e, "stepRegionLeave", stepRegionLeave, 0, 0, 30, false});
  into.push_back({0x2d6cc, "stepVarCountdown", stepVarCountdown, 0, 0, 30, false});
  into.push_back({0x2d6f9, "stepThing", stepThing, 0, 0, 30, false});
  into.push_back({0x2d70e, "stepBallsOn", stepBallsOn, 0, 0, 30, false});
  into.push_back({0x2d785, "stepKickerPush", stepKickerPush, 0, 0, 30, false});
  into.push_back({0x2d7be, "stepKickerPush2", stepKickerPush2, 0, 0, 30, false});
  into.push_back({0x2d7f9, "stepCounterSet", stepCounterSet, 0, 0, 30, false});
  into.push_back({0x2d827, "stepPlaceCurrent", stepPlaceCurrent, 0, 0, 30, false});
  into.push_back({0x2d843, "stepTotalsSet", stepTotalsSet, 0, 0, 30, false});
  into.push_back({0x2d85f, "stepCounterSet2", stepCounterSet2, 0, 0, 30, false});
  into.push_back({0x2d88d, "stepVar6c", stepVar6c, 0, 0, 30, false});
  into.push_back({0x2d8a6, "stepPlaceSet", stepPlaceSet, 0, 0, 30, false});
  into.push_back({0x2d8c2, "stepPokeIfSet", stepPokeIfSet, 0, 0, 30, false});
  into.push_back({0x2d907, "stepRegionDone", stepRegionDone, 0, 0, 30, false});
  into.push_back({0x2da7b, "stepModeStart", stepModeStart, 0, 0, 30, false});
  into.push_back({0x2db5c, "stepSwap", stepSwap, 0, 0, 30, false});
  into.push_back({0x2db7b, "stepSwitchOff", stepSwitchOff, 0, 0, 30, false});
  into.push_back({0x2db8e, "stepBitOff", stepBitOff, 0, 0, 30, false});
  into.push_back({0x2dbad, "stepJump", stepJump, 0, 0, 30, false});
  into.push_back({0x2dd8a, "sequenceLook", sequenceLookRoutine, kFlagsOut, 0, 150, false});
  into.push_back({0x2dca1, "sequenceStep", sequenceStepFull, 0, 0, 200, false});
  into.push_back({0x2e08c, "sequenceStepShort", sequenceStepShort, 0, 0, 200, false});
  into.push_back({0x2e13d, "sequenceTotals", sequenceTotals, 0, 0, 100, false});
  into.push_back({0x2e21d, "modeTime", modeTime, 0, 0, 40, false});
  into.push_back({0x2e29f, "playerScore2e29f", playerScore2e29f, 0, 0, 20, false});
  into.push_back({0x2da7a, "doneNothing_2da7a", doneNothing, 0, 0, 30, false});
  into.push_back({0x2e37d, "doneNothing_2e37d", doneNothing, 0, 0, 30, false});
  into.push_back({0x2e37e, "doneNothing_2e37e", doneNothing, 0, 0, 30, false});
  into.push_back({0x2dc86, "doneBoth_2dc86", doneBoth, 0, 0, 30, false});
  into.push_back({0x2dc91, "doneAll_2dc91", doneAll, 0, 0, 30, false});
  into.push_back({0x2e2c0, "donePlayerPointsOne_2e2c0", donePlayerPointsOne, 0, 0, 30, false});
  into.push_back({0x2e6ab, "donePlayerPointsTwo_2e6ab", donePlayerPointsTwo, 0, 0, 30, false});
  into.push_back({0x2e2e1, "doneExtraBall_2e2e1", doneExtraBall, 0, 0, 30, false});
  into.push_back({0x2e31c, "doneLamps_2e31c", doneLamps, 0, 0, 30, false});
  into.push_back({0x2e37f, "doneFlag14_2e37f", doneFlag14, 0, 0, 30, false});
  into.push_back({0x2e43a, "doneMultiplier_2e43a", doneMultiplier, 0, 0, 30, false});
  into.push_back({0x2e45c, "doneSumAdd_2e45c", doneSumAdd, 0, 0, 30, false});
  into.push_back({0x2e5a2, "doneEvent_2e5a2", doneEvent, 0, 0, 30, false});
  into.push_back({0x2e6cc, "doneSequencePoints_2e6cc", doneSequencePoints, 0, 0, 30, false});
  into.push_back({0x2e778, "doneSequenceTotals_2e778", doneSequenceTotals, 0, 0, 30, false});
  into.push_back({0x2e6ea, "doneRepeatPoints_2e6ea", doneRepeatPoints, 0, 0, 30, false});
  into.push_back({0x2e796, "doneTwoWords_2e796", doneTwoWords, 0, 0, 30, false});
  into.push_back({0x2fdd3, "pointsToPlayer", pointsToPlayer, 0, 0, 120, false});
  into.push_back({0x2fedb, "thingStart", thingStart, 0, 0, 20, false});
  into.push_back({0x2ef17, "chainMark", chainMark, 0, 0, 40, false});
  into.push_back({0x2c9d4, "targetHit", targetHit, 0, 0, 200, false});
  into.push_back({0x2c719, "gateHit", gateHit, 0, 0, 100, false});
  into.push_back({0x28e7b, "lampRecord", lampRecord, (1u << Regs::EAX) | (1u << Regs::EBX) | (1u << Regs::ESI), 0, 30, false});
  into.push_back({0xba9b, "paletteA", paletteA, 0, 0, 30, false});
  into.push_back({0xbab6, "paletteB", paletteB, 0, 0, 30, false});
  into.push_back({0x2f7a5, "cmdClear", cmdClear, 0, 0, 30, false});
  into.push_back({0x2f7ab, "cmdClearScreen2", cmdClearScreen2, 0, 0, 30, false});
  into.push_back({0x2fbb9, "cmdClearScreen", cmdClearScreen, 0, 0, 30, false});
  into.push_back({0x2f7b1, "cmdSetWord", cmdSetWord, 0, 0, 30, false});
  into.push_back({0x2f7ca, "cmdCall", cmdCall, 0, 0, 30, false});
  into.push_back({0x2f7de, "cmdTextTimed", cmdTextTimed, 0, 0, 30, false});
  into.push_back({0x2f80c, "cmdPalette", cmdPalette, 0, 0, 30, false});
  into.push_back({0x2f812, "cmdNumberAt", cmdNumberAt, 0, 0, 30, false});
  into.push_back({0x2f9c9, "cmdPaletteA", cmdPaletteA, 0, 0, 30, false});
  into.push_back({0x2f982, "cmdNumber", cmdNumber, 0, 0, 30, false});
  into.push_back({0x2f9cf, "cmdAnimation", cmdAnimation, 0, 0, 30, false});
  into.push_back({0x2fa56, "cmdRepeat", cmdRepeat, 0, 0, 30, false});
  into.push_back({0x2fa88, "cmdScoreText", cmdScoreText, 0, 0, 30, false});
  into.push_back({0x2fae9, "cmdRepeatSet", cmdRepeatSet, 0, 0, 30, false});
  into.push_back({0x2fb02, "cmdSound", cmdSound, 0, 0, 30, false});
  into.push_back({0x2fb17, "cmdText", cmdText, 0, 0, 30, false});
  into.push_back({0x2fb2c, "cmdNumberFrom", cmdNumberFrom, 0, 0, 30, false});
  into.push_back({0x2fb6f, "cmdMessageTime", cmdMessageTime, 0, 0, 30, false});
  into.push_back({0x8257ad, "tableBonus1", [](Space& m, Regs& r) { runTableCode(m, r, 0x8257ad); }, 0, 0, 1000, false, true});
  into.push_back({0x8220b6, "tableBall1", [](Space& m, Regs& r) { runTableCode(m, r, 0x8220b6); }, 0, 0, 1000, false, true});
  into.push_back({0x80881d, "tableBonus2", [](Space& m, Regs& r) { runTableCode(m, r, 0x80881d); }, 0, 0, 1000, false, true});
  into.push_back({0x8050bb, "tableBall2", [](Space& m, Regs& r) { runTableCode(m, r, 0x8050bb); }, 0, 0, 1000, false, true});
  into.push_back({0x7d870d, "tableBonus3", [](Space& m, Regs& r) { runTableCode(m, r, 0x7d870d); }, 0, 0, 1000, false, true});
  into.push_back({0x7bb6d1, "tableBonus4", [](Space& m, Regs& r) { runTableCode(m, r, 0x7bb6d1); }, 0, 0, 1000, false, true});
  into.push_back({0x2d916, "regionDone", regionDone, 0, 0, 40, false});
  into.push_back({0x2cb03, "placeIfSet", placeIfSet, 0, 0, 40, false});
  into.push_back({0x2e5b7, "chainLookup", chainLookup, 0, 0, 40, false});
  into.push_back({0x2f79f, "cmdPicture", cmdPicture, 0, 0, 10, false});
  into.push_back({0x305e3, "numberBcd", numberBcd, 0, 0, 120, false});
  into.push_back({0x1010a, "textFromSwapped", textFromSwapped, 0, 0, 60, false});
  into.push_back({0x1015e, "textFromNumber", textFromNumber, 0, 0, 60, false});
  into.push_back({0x2dbdf, "modeValues", modeValues, 0, 0, 40, false});
  into.push_back({0x2e7c8, "timeToTicks", timeToTicks, 0, 0, 12, false});
  into.push_back({0x2f712, "cmdTextAt", cmdTextAt, 0, 0, 20, false});
  into.push_back({0x2f755, "cmdTextHere", cmdTextHere, 0, 0, 20, false});
  into.push_back({0x2f68d, "cmdAnimationOnce", cmdAnimationOnce, 0, 0, 40, false});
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
