// Pinball Illusions' drawing routines, written again in C++ (docs/illusions.md). The program draws in the video card's unchained 256-colour
// mode: four planes, the pixel x of a row in plane x mod 4, 0x54 bytes to a row (the card's map mask picks the planes written). Each
// function names the address of the original it comes from and works on the same memory; the referee compares the memory and the card's
// planes with the original's.
#include <stdexcept>

#include "engine/illusions/Routines.h"

namespace encore::illusions {
namespace {

/// The selectors the program keeps in its data: the video memory, the picture it draws into and the cover picture, the sprite lists.
constexpr u32 kVideoSel = 0xa117, kPictureSel = 0xa119, kCoverSel = 0xa11b, kListSel = 0x28c19, kSpriteSel = 0x28c25;
/// What a sprite is drawn with (28c31 x, 28c35 y, 28c39 width, 28c3d height, 28c41 where its bytes are).
constexpr u32 kX = 0x28c31, kY = 0x28c35, kW = 0x28c39, kH = 0x28c3d, kBytes = 0x28c41, kSkip = 0x28c00, kStart = 0x28bfc, kPlaneStarts = 0x28c01;

u32 read32(const Space& m, u32 linear) { return m.lb(linear) | m.lb(linear + 1) << 8 | m.lb(linear + 2) << 16 | static_cast<u32>(m.lb(linear + 3)) << 24; }

/// 29155: a sprite, drawn whole: four planes of it, the sprite's bytes plane by plane (a zero byte leaves the picture as it is), first into the
/// picture the program keeps and then onto the screen, where the cover picture has nothing at that place. `fs` is where the sprite's bytes are.
void spriteWhole(Space& m, u32 fs) {
  const u32 width = m.d(kW);
  m.setD(kSkip, 0x54);
  m.setD(kSkip, 0x54 - width);
  const u32 start = m.d(kY) * 0x54 + m.d(kX);
  m.setD(kStart, start);
  u32 esi = m.d(kBytes);
  {  // into the picture
    const u32 es = m.base(static_cast<u16>(m.w(kPictureSel)));
    for (u32 plane = 4; plane >= 1; plane--) {
      u32 edi = start + m.d(plane * 4 + kPlaneStarts);
      for (u32 row = m.d(kH); row > 0; row--) {
        for (u32 n = width; n > 0; n--) {
          const u8 al = m.lb(fs + esi++);
          if (al != 0) m.setLB(es + edi, al);
          edi++;
        }
        edi += m.d(kSkip);
      }
    }
  }
  {  // onto the screen
    const u32 gs = m.base(static_cast<u16>(m.w(kCoverSel)));
    const u32 es = m.base(static_cast<u16>(m.w(kVideoSel)));
    esi = m.d(kBytes);
    u32 ebx = 0;
    for (u32 plane = 4; plane >= 1; plane--) {
      u32 edi = start + 0x1500;
      m.portOut(0x3c4, 2);
      m.portOut(0x3c5, static_cast<u8>(1u << (4 - plane)));  // (0x10 turned right by the plane count: 1, 2, 4, 8)
      for (u32 row = m.d(kH); row > 0; row--) {
        for (u32 n = width; n > 0; n--) {
          if (m.lb(gs + ebx + edi - 0x1500) != 0) esi++;
          else {
            const u8 al = m.lb(fs + esi++);
            if (al != 0) m.setLB(es + edi, al);
          }
          edi++;
        }
        edi += m.d(kSkip);
      }
      ebx += 0xc4e0;
    }
  }
}

// 2909f: the sprite of the list at selector 28c19 whose number is in esi: the pointer for it gives its place, size and bytes.
void spriteAt(Space& m, Regs& r) {
  const u32 fs = m.base(static_cast<u16>(m.w(kListSel)));
  u32 esi = read32(m, fs + r.esi() * 4);
  m.setD(kX, read32(m, fs + esi));
  m.setD(kY, read32(m, fs + esi + 4));
  m.setD(kW, read32(m, fs + esi + 8));
  m.setD(kH, read32(m, fs + esi + 12));
  esi += 16;
  m.setD(kBytes, esi);
  spriteWhole(m, fs);
  r.esi() = esi;
}

// 29033: the table of sprites (their on/off bytes at 283be, the shown copy at 284bd): each one whose byte has changed is drawn, its
// number taken from the first half of the list when it is on and from the second when it is off. Where it stopped is kept at 2909b.
void spriteSweep(Space& m, Regs& r) {
  const u32 es = m.base(static_cast<u16>(m.w(kListSel)));
  const u32 count = read32(m, es);
  const u32 half = count >> 1;
  u32 esi = m.d(0x2909b);
  while (true) {
    if (m.b(0xbad1) == 0xff) break;
    const u8 al = m.b(esi + 0x283be);
    const u8 shown = m.b(esi + 0x284bd);
    m.setB(esi + 0x284bd, al);
    if (al != shown) {
      if (m.b(esi + 0x283be) == 0) esi += half;
      Regs c;
      c.esi() = esi;
      c.edx() = half;
      c.r[Regs::ESP] = r.r[Regs::ESP] - 40;
      c.flags = r.flags;
      m.call(0x2909f, c);
    }
    esi++;
    if (esi >= count) { esi = 0; break; }
  }
  m.setD(0x2909b, esi);
}


// 29265: a sprite of width and place not a multiple of four (its bytes plane by plane, each plane a quarter of the width; 0xff clear), done as
// 29155 does, with the planes starting at the sprite's x modulo four (kept at 29427, with the plane's number at 29426 and its carry at 29428).
void spriteShifted(Space& m, u32 fs) {
  const u32 w4 = m.d(kW) >> 2;
  m.setD(kSkip, 0x54);
  m.setD(kSkip, 0x54 - w4);
  const u32 x4 = m.d(kX) >> 2;
  const u32 start = m.d(kY) * 0x54 + x4;
  m.setD(kStart, start);
  m.setB(0x29427, static_cast<u8>(m.d(kX) - (x4 << 2)));
  u32 esi = m.d(kBytes);
  auto nextPlane = [&]() {
    m.setB(0x29426, static_cast<u8>(m.b(0x29426) + 1));
    if (m.b(0x29426) == 5) { m.setB(0x29426, 1); m.setD(0x29428, 1); }
  };
  {  // into the picture
    const u32 es = m.base(static_cast<u16>(m.w(kPictureSel)));
    m.setB(0x29426, m.b(0x29427));
    m.setD(0x29428, 0);
    for (u32 pass = 4; pass >= 1; pass--) {
      nextPlane();
      u32 edi = start + m.d((5 - m.b(0x29426)) * 4 + kPlaneStarts) + m.d(0x29428);
      for (u32 row = m.d(kH); row > 0; row--) {
        for (u32 n = w4; n > 0; n--) {
          const u8 al = m.lb(fs + esi++);
          if (al != 0xff) m.setLB(es + edi, al);
          edi++;
        }
        edi += m.d(kSkip);
      }
    }
  }
  {  // onto the screen
    const u32 gs = m.base(static_cast<u16>(m.w(kCoverSel)));
    const u32 es = m.base(static_cast<u16>(m.w(kVideoSel)));
    esi = m.d(kBytes);
    u32 ebx = 0;
    m.setB(0x29426, m.b(0x29427));
    m.setD(0x29428, 0);
    for (u32 pass = 4; pass >= 1; pass--) {
      nextPlane();
      u32 edi = start + 0x1500 + m.d(0x29428);
      m.portOut(0x3c4, 2);
      m.portOut(0x3c5, static_cast<u8>(1u << (4 - (5 - m.b(0x29426)))));
      for (u32 row = m.d(kH); row > 0; row--) {
        for (u32 n = w4; n > 0; n--) {
          if (m.lb(gs + ebx + edi - 0x1500) != 0) esi++;
          else {
            const u8 al = m.lb(fs + esi++);
            if (al != 0xff) m.setLB(es + edi, al);
          }
          edi++;
        }
        edi += m.d(kSkip);
      }
      ebx += 0xc4e0;
    }
  }
}

// 29101: a sprite of the list at selector 28c25, numbered esi: its size and the start of its bytes (not its place) are read, then it is drawn.
void spriteShiftedAt(Space& m, u32 number) {
  const u32 fs = m.base(static_cast<u16>(m.w(kSpriteSel)));
  u32 esi = read32(m, fs + number * 4);
  m.setD(kW, read32(m, fs + esi));
  m.setD(kH, read32(m, fs + esi + 4));
  m.setD(kBytes, esi + 8);
  spriteShifted(m, fs);
}

// 2942c: a moving thing's shape put into (or, with the byte at [0x20] set, taken out of) the bitmap the ball is tested against (one bit a pixel,
// 0x2a bytes to a row): the shape's rows of width/8 bytes, shifted right by the thing's +0x3e and combined as 16-bit words, from the offset the
// record gives (+0x26) in the bitmap for its state (+0x2a: 1 the one at world +0x28aa, else +0x28c2). The width is the one at 28c39.
void shapeIntoBitmap(Space& m, u32 rec) {
  const u32 width = m.d(kW);
  u32 bytes;
  switch (width) {
    case 0x30: bytes = 6; break;
    case 0x20: bytes = 4; break;
    case 0x18: bytes = 3; break;
    case 0x10: bytes = 2; break;
    default: throw std::runtime_error("illusions: a shape of another width at 2942c, never seen");
  }
  const u32 shift = m.d(rec + 0x3e) & 0x1f;
  const u32 W = m.d(0x14);
  u32 edi = (m.d(rec + 0x2a) == 1 ? m.d(W + 0x28aa) : m.d(W + 0x28c2)) + m.d(rec + 0x26);
  const u32 fs = m.base(static_cast<u16>(m.w(0x28c2b)));
  u32 esi = read32(m, fs + m.d(rec + 0x3a) * 4);
  const bool take = m.b(0x20) != 0;
  for (u32 rows = m.d(kH); rows > 0; rows--) {
    for (u32 i = 0; i < bytes; i++) {
      const u16 shifted = shift > 15 ? 0 : static_cast<u16>(static_cast<u16>(m.lb(fs + esi++) << 8) >> shift);
      const u16 swapped = static_cast<u16>(shifted << 8 | shifted >> 8);
      const u16 old = m.w(edi + i);
      m.setW(edi + i, take ? static_cast<u16>(old & ~swapped) : static_cast<u16>(old | swapped));
    }
    edi += 0x2a;
  }
}

// 28ea6: the table of moving things (0x64 of them, a byte at 288dc, the shown copy at 288dd, eight bytes apart, and the record's address at
// 288de): each that has changed is drawn (a sprite at the record's +0x2e, +0x32 from the picture list at +0x36) and its shape is put in or taken
// out of the ball's bitmap (2942c).
void objectSweep(Space& m, Regs&) {
  for (u32 esi = m.d(0x28f3d); esi < 0x64; esi++) {
    const u8 dl = m.b(esi * 8 + 0x288dc);
    const u8 shown = m.b(esi * 8 + 0x288dd);
    m.setB(esi * 8 + 0x288dd, dl);
    m.setB(0x20, dl);
    if (dl == shown) continue;
    const u32 rec = m.d(esi * 8 + 0x288de);
    m.setD(kX, m.d(rec + 0x2e));
    m.setD(kY, m.d(rec + 0x32));
    const u32 picture = m.d(rec + 0x36);
    if (picture != 0) {
      u32 number = picture << 1;
      number = (number & ~0xffu) | ((number - (dl & 1u)) & 0xff);
      spriteShiftedAt(m, number);
    }
    const u32 override = m.w(rec + 0x42);
    if (override != 0) m.setD(kW, override);
    shapeIntoBitmap(m, rec);
  }
  m.setD(0x28f3d, 0);
}

// 28f41: the second table of sprites (0x64, the byte at 285bd and its shown copy at 285bc, eight bytes apart): each changed one is drawn at
// the place in its entry (285be, 285c0), its number from the list at 28c25 (twice the entry's, one less when it is on); the sweep stops when the
// frame's time is out (the flag at bad1) and goes on from there next time.
void spriteSweep2(Space& m, Regs& r) {
  u32 esi = m.d(0x28fb6);
  for (; esi < 0x64; esi++) {
    if (m.b(0xbad1) == 0xff) { m.setD(0x28fb6, esi); return; }
    const u8 dl = m.b(esi * 8 + 0x285bd);
    const u8 shown = m.b(esi * 8 + 0x285bc);
    m.setB(esi * 8 + 0x285bc, dl);
    if (dl == shown) continue;
    m.setD(kX, (r.eax() & 0xffff0000u) | m.w(esi * 8 + 0x285be));
    m.setD(kY, (r.eax() & 0xffff0000u) | m.w(esi * 8 + 0x285c0));
    spriteShiftedAt(m, esi * 2 - (dl != 0 ? 1 : 0));
  }
  m.setD(0x28fb6, 0);
}


// 27d0a: two pictures (selectors at 27d00 and 27d02) laid over each other with OR: sixteen rows of eighty bytes, the pictures' rows 0xa0 apart,
// written twice, from byte 0 and from byte 1 (every second byte of the pictures' word pairs), into planes 0 and 2 of the card (map mask 1 and 4)
// at the place kept at b922, the card's rows 0x58 further on after the eighty.
void overlayRows(Space& m, Regs&) {
  const u32 gs = m.base(static_cast<u16>(m.w(0x27d02)));
  const u32 es = m.base(static_cast<u16>(m.w(0x27d08)));
  const u32 ds = m.base(static_cast<u16>(m.w(0x27d00)));
  for (int pass = 0; pass < 2; pass++) {
    u32 edi = m.d(0xb922);
    u32 esi = static_cast<u32>(pass);
    m.portOut(0x3c4, 2);
    m.portOut(0x3c5, pass == 0 ? 1 : 4);
    for (int row = 0; row < 16; row++) {
      for (u32 k = 0; k < 40; k++) {
        const u32 at = esi + 4 * k;
        m.setLB(es + edi, static_cast<u8>(m.lb(gs + at) | m.lb(ds + at)));
        m.setLB(es + edi + 1, static_cast<u8>(m.lb(gs + at + 2) | m.lb(ds + at + 2)));
        edi += 2;
      }
      edi += 0x58;
      esi += 0xa0;
    }
  }
}


// The flippers (and the other things the table moves: the records at world +0x28fe, 0x1f7 bytes each, four of them) are drawn in 16 columns
// of up to 55 rows, as a sprite's bytes in the order column by column in steps of 16 (a zero byte ends a column; the byte at +0x100 before the
// first of them says how many rows it starts below). 157ea draws them, 15ced puts back what was under them from the saved picture.

/// 157ea: one plane of a sprite onto the screen: esi where the bytes are (relative to the sprite's selector `ds`), edi the place.
void paintColumns(Space& m, u32 ds, u32 es, u32 esi, u32 edi, u32 ebp, u32& esiOut) {
  const u32 esi0 = esi, edi0 = edi;
  (void)esi0; (void)edi0;
  for (int column = 0; column < 16; column++) {
    u32 s = esi, d = edi;
    const u32 first = m.lb(ds + s + 0x100);
    if (first != 0) {
      s += first << 4;
      d += first * 0x54;
      for (u32 row = 0; row < 55; row++) {
        const u8 al = m.lb(ds + ((s + 0x100 + 0x10 * row) & 0xffff));
        if (al == 0) break;
        m.setLB(es + ((d + 0x1500 + 0x54 * row) & 0xffff), al);
      }
    }
    esi++;
    edi++;
  }
  esiOut = esi - 16 + ebp * 16;
}

/// 15ced: the same columns, but the bytes put back are the saved picture's (gs, at the offset ebx further on): where the sprite has a byte.
void restoreColumns(Space& m, u32 ds, u32 es, u32 gs, u32 esi, u32 edi, u32 ebp, u32 ebx, u32& esiOut) {
  for (int column = 0; column < 16; column++) {
    u32 s = esi, d = edi;
    const u32 first = m.lb(ds + s + 0x100);
    if (first != 0) {
      s += first << 4;
      d += first * 0x54;
      for (u32 row = 0; row < 55; row++) {
        if (m.lb(ds + s + 0x100 + 0x10 * row) == 0) break;
        const u32 at = d + 0x1500 + 0x54 * row;
        m.setLB(es + at, m.lb(gs + at + ebx - 0x1500));
      }
    }
    esi++;
    edi++;
  }
  esiOut = esi - 16 + ebp * 16;
}

/// 1637b: which of the 0x78 pictures of the moving thing's turn is shown (the angle at +6 and the turn at +0x1a, kept in 0..0x77).
u32 turnPicture(Space& m, u32 rec) {
  i32 cx = static_cast<i16>(m.w(rec + 6) + m.w(rec + 0x1a));
  if (cx >= 0x78) cx -= 0x78;
  if (cx < 0) cx += 0x78;
  return static_cast<u32>(cx);
}

/// 15c1a (erasing) and 1572d (drawing) a moving record: the place from the record, the picture's size and offsets from the table at 14e4e.
void flipperPass(Space& m, u32 rec, bool erase) {
  u32 edi = m.w(rec + 4);
  u32 eax = m.w(rec + 2);
  i32 turn = static_cast<i16>(m.w(rec + 0x1a));
  if (turn < 0) turn = -turn;
  u32 esi = m.w(rec + static_cast<u32>(turn) * 2 + 0x30);
  const u32 fs = m.base(m.w(rec + 0x1f2));
  const u32 picture = turnPicture(m, rec);
  const u32 ecx = m.b(picture * 4 + 0x14e50) + 2;
  eax = (eax & 0xffff0000u) | ((eax - m.b(picture * 4 + 0x14e4e)) & 0xffff);
  const u32 ebx = m.b(picture * 4 + 0x14e4f);
  edi -= ebx;
  edi *= 0x54;
  eax >>= 2;
  edi += eax;
  esi -= 0x100;
  const u32 es = m.base(static_cast<u16>(m.w(kVideoSel)));
  u32 next = 0;
  if (erase) {
    const u32 gs = m.base(static_cast<u16>(m.w(kPictureSel)));
    for (u32 plane = 0; plane < 4; plane++) {
      m.portOut(0x3c4, 2);
      m.portOut(0x3c5, static_cast<u8>(1u << plane));
      restoreColumns(m, fs, es, gs, esi, edi, ecx, plane * 0xc4e0, next);
      esi = next;
    }
  } else {
    for (u32 plane = 0; plane < 4; plane++) {
      m.portOut(0x3c4, 2);
      m.portOut(0x3c5, static_cast<u8>(1u << plane));
      paintColumns(m, fs, es, esi, edi, ecx, next);
      esi = next;
    }
  }
}

// 156c4: the four moving records (not the kind 3): one whose turn has changed since it was drawn (+0x1f4 against +0x1a) is erased where it was
// and drawn where it is; one marked (+0x1f6) is drawn again.
void flippers(Space& m, Regs&) {
  u32 rec = m.d(m.d(0x14) + 0x28fe);
  for (int n = 0; n < 4; n++, rec += 0x1f7) {
    if (m.b(rec) == 3) continue;
    const u16 shown = m.w(rec + 0x1f4);
    if (shown != m.w(rec + 0x1a)) {
      const u16 now = m.w(rec + 0x1a);
      m.setW(rec + 0x1a, shown);
      flipperPass(m, rec, true);
      m.setW(rec + 0x1a, now);
      m.setW(rec + 0x1f4, now);
    } else {
      if (m.b(rec + 0x1f6) == 0) continue;
      m.setB(rec + 0x1f6, 0);
    }
    flipperPass(m, rec, false);
  }
}


// 35e65: a time as minutes, seconds and frames (in the bytes of eax, from the top: minutes in the next to highest byte as a word shifted by 16,
// seconds, frames) counted in 1/75 s: minutes * 4500 + seconds * 75 + frames. Leaves the high half of the last product in edx and the flags of the last sum.
void framesOfTime(Space&, Regs& r) {
  const u32 in = r.eax();
  u32 ecx = static_cast<u32>((static_cast<u64>(in >> 16)) * 0x1194);
  const u32 mid = ((in >> 8) & 0xffff00ffu);
  const u64 product = static_cast<u64>(mid) * 0x4b;
  ecx += static_cast<u32>(product);
  r.edx() = static_cast<u32>(product >> 32);
  const u32 low = in & 0xff;
  const u32 before = ecx;
  ecx += low;
  u32 f = r.flags & ~0x8c5u;
  if (ecx < before) f |= CF;
  if (ecx == 0) f |= ZF;
  if (ecx & 0x80000000u) f |= SF;
  if (((before ^ ecx) & (low ^ ecx)) & 0x80000000u) f |= OF;
  int ones = 0;
  for (int i = 0; i < 8; i++) ones += ecx >> i & 1;
  if (!(ones & 1)) f |= PF;
  r.flags = f;
  r.eax() = ecx;
}


// ---------------------------------------------------------------------------------------------------------------------------------
// Text: the dot matrix's strings. A string record (the place x, y, the font, the way it is set, then the characters) is drawn a glyph at a
// time into the picture the overlay (27d0a) takes, 0xa0 bytes to a row. The fonts differ in the tables they take their glyphs and widths from,
// kept in the variables 27321 (the width numbers by character), 27325 (the glyph numbers by character less 0x20), 27329 (the widths), 2732d
// (the selector of the glyphs), 2732f (the bytes between rows of a glyph in the font's picture), 27333 (its rows).
// ---------------------------------------------------------------------------------------------------------------------------------
u32 flagsOfResult(u32 f, u32 res, int bits = 32) {
  f &= ~(ZF | SF | PF);
  const u32 mask = bits == 32 ? 0xffffffffu : (1u << bits) - 1;
  res &= mask;
  if (res == 0) f |= ZF;
  if (res >> (bits - 1) & 1) f |= SF;
  int ones = 0;
  for (int i = 0; i < 8; i++) ones += res >> i & 1;
  if (!(ones & 1)) f |= PF;
  return f;
}

// 2726d: the width of the character in al (half of it in dl); the carry is set when the font has no such character.
void glyphWidth(Space& m, Regs& r) {
  const u32 table = m.d(0x27321);
  u8 al = m.b(table + (r.eax() & 0xff));
  r.eax() = (r.eax() & 0xffffff00u) | al;
  r.ebx() = table;
  r.flags = flagsOfResult(r.flags, al, 8) & ~(CF | OF);
  if (al & 0x80) { r.flags |= CF; return; }
  const u32 eax = al + m.d(0x27329);
  r.eax() = eax;
  const u8 dl = m.b(eax);
  r.setLow8(Regs::EDX, dl >> 1);
  r.flags = flagsOfResult(r.flags, dl >> 1, 8) & ~(CF | OF);
  if (dl & 0x80) r.flags |= OF;  // (a shift by one leaves the top bit in the overflow flag)
}

// 27289: a glyph drawn: al the character, ah 0xff to draw leftwards, edi the place in the picture; edi is left after it (or before it).
void glyph(Space& m, Regs& r) {
  const u32 saved = r.edi();
  m.setB(0x27337, static_cast<u8>(r.eax() >> 8));
  const bool backwards = m.b(0x27337) == 0xff;
  const u8 ch = static_cast<u8>(r.eax());
  if (ch == 0x20) {  // 27305: a space
    const u32 width = m.w(m.d(0x27325) - 2);
    r.eax() = backwards ? 0u - width : width;
    r.edi() = saved + r.eax();
    r.flags = flagsOfResult(r.flags, r.edi()) & ~CF;
    return;
  }
  r.setLow8(Regs::ECX, ch);
  Regs w = r;
  w.r[Regs::ESP] = r.r[Regs::ESP] - 4;
  w.eax() = (r.eax() & 0xffffff00u) | ch;
  m.call(0x2726d, w);
  r.edx() = w.edx();
  u8 al = static_cast<u8>(ch - 0x20);
  al = m.b(m.d(0x27325) + al);
  r.ebx() = m.d(0x27325);
  if (al & 0x80) { r.eax() = (r.eax() & 0xffffff00u) | al; r.edi() = saved; r.flags |= CF; return; }  // 2731e
  u32 esi = static_cast<u32>(al) << 3;
  const u32 edx = r.edx() & 0xff;
  r.edx() = edx;
  u32 edi = saved;
  if (backwards) edi -= edx;
  const u32 es = m.base(static_cast<u16>(m.w(0x27d00)));
  const u32 fs = m.base(m.w(0x2732d));
  u32 rows = m.d(0x27333);
  u8 last = 0;
  while (rows-- > 0) {
    for (u32 i = 0; i < edx; i++) { last = m.lb(fs + esi++); m.setLB(es + edi++, last); }
    edi += 0xa0;
    esi += m.d(0x2732f);
    esi -= edx;
    edi -= edx;
  }
  r.eax() = (r.eax() & 0xffffff00u) | last;
  r.ecx() = 0;
  r.esi() = esi;
  if (backwards) { edi = saved - edx; edi -= 1; }
  else edi = saved + edx + 1;
  r.edi() = edi;
  r.flags = flagsOfResult(r.flags, edi) & ~CF;
}

/// The four fonts' stubs: each sets the variables and goes on to the glyph routine.
void font(Space& m, Regs& r, u32 widthNumbers, u32 glyphNumbers, u32 widths, u32 selectorAt, u32 rowSkip, u32 rows) {
  m.setD(0x27321, widthNumbers);
  m.setD(0x27325, glyphNumbers);
  m.setD(0x27329, widths);
  r.setLow16(Regs::EBX, m.w(selectorAt));
  m.setW(0x2732d, m.w(selectorAt));
  m.setD(0x2732f, rowSkip);
  if (rows) m.setD(0x27333, rows);
  glyph(m, r);
}
void fontA(Space& m, Regs& r) { font(m, r, 0x26ba0, 0x26a70, 0x26aab, 0x26ead, 0x178, 0xf); }   // 27338
void fontB(Space& m, Regs& r) { font(m, r, 0x26ba0, 0x26a70, 0x26aab, 0x26eaf, 0x178, 0xc); }   // 2737d
void fontC(Space& m, Regs& r) { font(m, r, 0x26ca1, 0x26ad7, 0x26b12, 0x26eb3, 0x150, 0xc); }   // 27407
void fontD(Space& m, Regs& r) { font(m, r, 0x26da2, 0x26b3e, 0x26b79, 0x26eb5, 0x138, 5); }     // 2744c

// 27783: a string record at [0]: x (+0), y (+2), the font (+4), how it is set (+6: 0 from x, 1 ending at x counted from the right, 2 centred on
// x) and its characters (+8, ending in 0); the places are in the picture's bytes, two to a pixel pair of the card.
void drawString(Space& m, Regs& r) {
  const u32 rec = m.d(0);
  const u16 mode = m.w(rec + 6);
  if (mode > 2) throw std::runtime_error("illusions: a string is set a way never seen");
  const u32 font = static_cast<u32>(m.w(rec + 4)) << 2;
  m.setD(0x27321, m.d(font + 0x2773b));
  m.setD(0x27329, m.d(font + 0x27753));
  m.setD(0x27325, m.d(font + 0x2776b));
  auto glyphCall = [&](u8 ah, u8 ch, u32& edi) {
    Regs c;
    c.eax() = (rec & 0xffff0000u) | static_cast<u32>(ah) << 8 | ch;
    c.edi() = edi;
    c.r[Regs::ESP] = r.r[Regs::ESP] - 64;
    c.flags = r.flags;
    m.call(m.d((static_cast<u32>(m.w(rec + 4)) << 2) + 0x27723), c);
    edi = c.edi();
  };
  u32 edi;
  if (mode == 0) {
    edi = static_cast<u16>(static_cast<u16>(m.w(rec + 2) * 0xa0) + (m.w(rec) >> 1));
    for (u32 at = rec + 8; m.b(at) != 0; at++) glyphCall(0, m.b(at), edi);
  } else if (mode == 1) {
    edi = static_cast<u16>(static_cast<u16>(static_cast<u16>(m.w(rec + 2) + 1) * 0xa0) - (static_cast<u16>(0x140 - m.w(rec)) >> 1));
    u32 end = rec + 8;
    while (m.b(++end) != 0) {}
    for (u32 at = end - 1; at >= rec + 8 && at < end; at--) {
      glyphCall(0xff, m.b(at), edi);
      if (at == rec + 8) break;
    }
  } else {
    u32 total = 0;
    for (u32 at = rec + 8; m.b(at) != 0; at++) {
      u32 dl;
      if (m.b(at) == 0x20) dl = m.w(m.d(0x27325) - 2) & 0xff;
      else {
        Regs c;
        c.eax() = m.b(at);
        c.r[Regs::ESP] = r.r[Regs::ESP] - 8;
        c.flags = r.flags;
        m.call(0x2726d, c);
        dl = (c.edx() + 1) & 0xff;
      }
      total += dl;
    }
    total >>= 1;
    edi = static_cast<u16>(static_cast<u16>(m.w(rec + 2) * 0xa0) + (m.w(rec) >> 1));
    edi -= total;
    for (u32 at = rec + 8; m.b(at) != 0; at++) glyphCall(0, m.b(at), edi);
  }
  r.flags &= ~CF;
}


// 28fba and 28ff8: the record at [0] shown or hidden: unless it is a moving one (bit 3 of +2) the byte of its sprite (+0x1c) in the table at
// 283be is set to 0xff or 0 (29033 then draws it); a moving one is drawn at once at its place (+0x14, +0x18), the picture's number twice the
// sprite's (less one when shown).
void spriteOnOff(Space& m, bool on) {
  const u32 rec = m.d(0);
  if (!(m.b(rec + 2) & 8)) { m.setB(m.w(rec + 0x1c) + 0x283beu, on ? 0xff : 0); return; }
  u32 number = static_cast<u32>(m.w(rec + 0x1c)) << 1;
  if (on) number -= 1;
  m.setD(kX, m.d(rec + 0x14));
  m.setD(kY, m.d(rec + 0x18));
  spriteShiftedAt(m, number);
}
void spriteOn(Space& m, Regs&) { spriteOnOff(m, true); }
void spriteOff(Space& m, Regs&) { spriteOnOff(m, false); }

// 933f: the stage's picture, kept as a bitmap of nibbles in 0x30-byte steps (the program's own file format), put on the card's four planes: for each
// plane (the map mask 0x11 turned left, a byte at 933e that is back at its start after the four), 600 rows of 42 words, each byte of a word the
// plane's bit of eight source bytes (0x30 apart), shifted by the plane's number (and by that plus 4 for the word's second byte), from the video offset 0x1500.
void pictureToPlanes(Space& m, Regs& r) {
  const u32 source = r.ebp();
  u8 mask = m.b(0x933e);
  auto gather = [&](u32 at, u32 shift) {
    u32 al = 0;
    for (int k = 0; k < 8; k++) {
      u32 bh = static_cast<u8>(m.b(at + static_cast<u32>(k) * 0x30) << shift);
      al = (al >> 1) | ((bh << 1 & 0x100) ? 0x80u : 0u);
    }
    return static_cast<u8>(al);
  };
  for (u32 plane = 0; plane < 4; plane++) {
    m.portOut(0x3c4, 2);
    m.portOut(0x3c5, mask);
    u32 at = source, edi = 0x1500;
    for (u32 row = 0; row < 0x258; row++) {
      for (u32 i = 0; i < 0x2a; i++) {
        const u8 first = gather(at, plane);
        const u8 second = gather(at, plane ^ 4);
        m.setLB(kVideoBase + edi, first);
        m.setLB(kVideoBase + edi + 1, second);
        edi += 2;
        at++;
      }
      at += 0x156;
    }
    mask = static_cast<u8>(mask << 1 | mask >> 7);
    m.setB(0x933e, mask);
  }
}

// The stage's drawing code is compiled here (2e35 and 2f14: one routine each, two variants of it), cell by cell, into a block at [153c] that is later
// copied into a segment of its own and run: a `mov al, [ebp+n]` and a `mov [ebp+n], dl` (or the stores of the register `bl`) for each cell of the
// stage that has something, with a `mov esi, [..]` / `add esi, [..]` pair of reads at the start of each 0x92-byte row (2df6, and 2e23 which first
// moves the source on). What is ported is the stretch from the first store of the block's start to its end (the original goes on with the block's
// copying and the selectors).
struct CodeWriter {
  Space& m;
  Regs& r;
  u32 base;  // linear
  u32 at(u32 edi) const { return base + edi; }
  void b(u8 v) { m.setLB(base + r.edi(), v); r.edi()++; }
  void w(u16 v) { b(static_cast<u8>(v)); b(static_cast<u8>(v >> 8)); }
  void offset(u32 ebp) {  // 2d72: a read of the stage's byte (al, [ebp+n])
    if (ebp == 0) { w(0x048a); r.setLow16(Regs::EAX, 0x048a); }
    else if (ebp < 0x80) { w(0x448a); r.eax() = ebp; b(static_cast<u8>(ebp)); }
    else { w(0x848a); r.eax() = ebp; w(static_cast<u16>(ebp)); }
  }
  void store(u32 ebx, u8 dl) {  // 2d9b: the store of a constant
    if (ebx == 0) { w(0x05c6); r.setLow16(Regs::EAX, 0x05c6); r.setLow8(Regs::EAX, dl); b(dl); }
    else if (ebx < 0x80) { w(0x45c6); r.eax() = ebx; b(static_cast<u8>(ebx)); r.setLow8(Regs::EAX, dl); b(dl); }
    else { w(0x85c6); r.eax() = ebx; w(static_cast<u16>(ebx)); r.setLow8(Regs::EAX, dl); b(dl); }
  }
  void storeBl(u32 ebx) {  // 2dcd: the store of the register
    if (ebx == 0) { w(0x3d88); r.setLow16(Regs::EAX, 0x3d88); }
    else if (ebx < 0x80) { w(0x7d88); r.eax() = ebx; b(static_cast<u8>(ebx)); }
    else { w(0xbd88); r.eax() = ebx; w(static_cast<u16>(ebx)); }
  }
  void rowStart(u8& dh) {  // 2df6
    b(0x26);
    w(0x368b);
    u32 e = static_cast<u32>(dh) * 2 + 0x150c;
    w(static_cast<u16>(e));
    b(0x26);
    w(0x3603);
    e = static_cast<u32>(dh) * 2 + 0x151c;
    r.eax() = e;
    w(static_cast<u16>(e));
    dh++;
  }
  void nextRows(u8& dh) {  // 2e23
    w(0xc781);
    w(0x05c0);
    r.setLow16(Regs::EAX, 0x05c0);
    rowStart(dh);
  }
};

void compileStage(Space& m, Regs& r, bool variantA) {
  CodeWriter c{m, r, r.esBase};
  const u32 fs = r.fsBase;
  m.setD(0x2e31, r.edi());
  r.edi() = m.d(0x153c);
  u8 dh = 0, dl = 0;
  u32 ebx = 0, ebp = 0;
  c.rowStart(dh);
  for (u32 ch = 0xe0; ch > 0; ch--) {
    for (u32 cl = 0x26; cl > 0; cl--) {
      dl = m.lb(fs + ebx + r.esi());
      const u32 sel = m.d(0x2e31);
      const u8 al = m.lb(fs + sel + ebx);
      r.eax() = (sel & ~0xffu) | al;
      if (dl != 0) {
        if (variantA) c.offset(ebp);
        c.store(ebx, dl);
      } else if (al != 0) {
        if (variantA) {
          if (ch > 0x20) { c.offset(ebp); c.storeBl(ebx); }
        } else {
          c.store(ebx, dl);
        }
      }
      ebx++;
      ebp++;
    }
    ebx += 8;
    ebp += 0x92;
    if (ebp >= 0x1700) {
      ebp = 0;
      ebx -= 0x5c0;
      r.esi() += 0x5c0;
      m.setD(0x2e31, m.d(0x2e31) + 0x5c0);
      c.nextRows(dh);
    }
  }
  r.ebx() = ebx;
  r.ebp() = ebp;
  r.setLow16(Regs::ECX, 0);
  r.setLow8(Regs::EDX, dl);
  r.edx() = (r.edx() & ~0xff00u) | static_cast<u32>(dh) << 8;
}
void compileStageA(Space& m, Regs& r) { compileStage(m, r, true); }
void compileStageB(Space& m, Regs& r) { compileStage(m, r, false); }

// 93fb: the same picture put in memory (at fs:0, the four planes one after the other) instead of on the card.
void pictureToMemory(Space& m, Regs& r) {
  const u32 source = r.ebp();
  u8 mask = m.b(0x933e);
  auto gather = [&](u32 at, u32 shift) {
    u32 al = 0;
    for (int k = 0; k < 8; k++) {
      const u32 bh = static_cast<u8>(m.b(at + static_cast<u32>(k) * 0x30) << shift);
      al = (al >> 1) | ((bh << 1 & 0x100) ? 0x80u : 0u);
    }
    return static_cast<u8>(al);
  };
  u32 edi = 0;
  for (u32 plane = 0; plane < 4; plane++) {
    u32 at = source;
    for (u32 row = 0; row < 0x258; row++) {
      for (u32 i = 0; i < 0x2a; i++) {
        m.setLB(r.fsBase + edi, gather(at, plane));
        m.setLB(r.fsBase + edi + 1, gather(at, plane ^ 4));
        edi += 2;
        at++;
      }
      at += 0x156;
    }
    mask = static_cast<u8>(mask << 1 | mask >> 7);
  }
  m.setB(0x933e, mask);
}

// 16399: an image of 64 pixels in a row, from the sprite file at gs:(image number * 0x20) in four bit-planes of eight bytes' step (16440: four bytes at
// 8 apart give a nibble), put on the card (at the video offset of the record's place: +4 the row (times 0x54 and the byte offset 0x1500 kept) and +2 the
// column over 4, the plane mask 0x11 turned by the column's low bits), one pixel a plane step, nothing where the nibble is 0. The image's number is the
// frame (1634f: the record's +6 and +0x1a, the other way if +0xa is set, wrapped to 0..0x77) summed along the table at 14e4e by sumRuns.
void drawFrame64(Space& m, Regs& r) {
  const u32 rec = r.esi();
  auto sx = [](u32 x) { return static_cast<i32>(static_cast<i16>(x & 0xffff)); };
  u32 cx = m.w(rec + 6);
  cx = (cx + m.w(rec + 0x1a)) & 0xffff;
  if (m.w(rec + 0xa) != 0) cx = (cx - m.w(rec + 0x1a) - m.w(rec + 0x1a)) & 0xffff;
  if (!(sx(cx) < 0x78)) cx = (cx - 0x78) & 0xffff;
  if (sx(cx) < 0) cx = (cx + 0x78) & 0xffff;
  Regs runs;
  runs.eax() = 0;
  runs.ebx() = 0x14e4e;
  runs.ecx() = cx;
  m.call(0x16482, runs);
  u32 ebx = runs.ebx();
  const u32 image = runs.eax() * 0x20;
  u16 col = m.w(rec + 2), row = m.w(rec + 4);
  u8 mask = 0x11;
  m.setB(0x16398, mask);
  const u32 gs = m.base(static_cast<u16>(m.w(0x1502e)));
  const u8 b1 = m.b(ebx + 1), b0 = m.b(ebx);
  u8 dl = static_cast<u8>(row), dh = static_cast<u8>(row >> 8);
  const unsigned borrow1 = dl < b1;
  dl = static_cast<u8>(dl - b1);
  dh = static_cast<u8>(dh - borrow1);
  u8 cl = static_cast<u8>(col), ch = static_cast<u8>(col >> 8);
  const unsigned borrow2 = cl < b0;
  cl = static_cast<u8>(cl - b0);
  ch = static_cast<u8>(ch - borrow2);
  u16 dx = static_cast<u16>((static_cast<u16>(dh) << 8 | dl) * 0x54);
  const unsigned turn = cl & 3;
  mask = static_cast<u8>(mask << turn | mask >> ((8 - turn) & 7));
  m.setB(0x16398, mask);
  const u16 cxw = static_cast<u16>((static_cast<u16>(ch) << 8 | cl) >> 2);
  dx = static_cast<u16>(dx + cxw + 0x1500);
  u32 edi = dx;
  u32 esi = image;
  const u32 rows = static_cast<u32>(m.b(ebx + 2)) + 1;
  for (u32 n = 0; n < rows; n++) {
    u16 bp = 0;
    for (u32 c = 0; c < 0x40; c++, bp++) {
      const u32 shift = bp & 7;
      const u32 at = esi + (bp >> 3);
      u32 al = 0;
      for (int k = 0; k < 4; k++) {
        const u32 bh = static_cast<u8>(m.lb(gs + at + static_cast<u32>(k) * 8) << shift);
        al = (al >> 1) | ((bh << 1 & 0x100) ? 0x80u : 0u);
      }
      al >>= 4;
      m.portOut(0x3c4, 2);
      m.portOut(0x3c5, m.b(0x16398));
      if (al != 0) m.setLB(r.esBase + edi, static_cast<u8>(al));
      const u8 old = m.b(0x16398);
      m.setB(0x16398, static_cast<u8>(old << 1 | old >> 7));
      edi += old >> 7;
    }
    esi += 0x20;
    edi += 0x44;
  }
}

// 16494: the same image as 16399 made as a 128-bit-wide strip in the program's own memory (a buffer the record's +0x1c names, for the next draw): the
// pixels at the record's place less the run table's offsets and 32, as bytes shifted left by the place's low three bits (a word read and turned, its low
// byte kept); thirty-two rows of sixteen bytes above, thirty-two below, and between them the image's own rows (the table's third byte plus one), where the
// middle eight of a row's sixteen bytes also have the sprite's four planes at gs:(image) ORed in. The words at rec+0xb0.. keep where the buffer's rows end.
void spriteStrip(Space& m, Regs& r) {
  const u32 rec = r.esi();
  const u32 ds = r.dsBase;
  auto sx = [](u32 x) { return static_cast<i32>(static_cast<i16>(x & 0xffff)); };
  u32 cx = m.w(rec + 6);
  cx = (cx + m.w(rec + 0x1a)) & 0xffff;
  if (m.w(rec + 0xa) != 0) cx = (cx - m.w(rec + 0x1a) - m.w(rec + 0x1a)) & 0xffff;
  if (!(sx(cx) < 0x78)) cx = (cx - 0x78) & 0xffff;
  if (sx(cx) < 0) cx = (cx + 0x78) & 0xffff;
  Regs runs;
  runs.eax() = 0;
  runs.ebx() = 0x14e4e;
  runs.ecx() = cx;
  m.call(0x16482, runs);
  const u32 ebx = runs.ebx();
  u32 image = runs.eax() * 0x20;
  u32 xw = m.w(rec + 2), yw = m.w(rec + 4);
  const u32 frame = m.w(rec + 0x1a);
  u32 ebp = (static_cast<u32>(m.w(rec + frame * 2 + 0xb0)) << 4) + m.d(rec + 0x28);
  yw = (yw - m.b(ebx + 1)) & 0xffff;
  xw = (xw - m.b(ebx)) & 0xffff;
  xw = (xw - 0x20) & 0xffff;
  yw = (yw - 0x20) & 0xffff;
  yw = (yw * 0x2a) & 0xffff;
  const u32 turn = xw & 7;
  yw = (yw + static_cast<u32>(sx(xw) >> 3)) & 0xffff;
  m.setB(0x167e3, static_cast<u8>(turn));
  u32 edi = yw + m.d(rec + 0x1c);
  const u32 gs = m.base(static_cast<u16>(m.w(0x1502e)));
  u32 esi = image;
  auto rolByte = [&](u32 at) {
    const u32 ax = m.lb(ds + at) | static_cast<u32>(m.lb(ds + at + 1)) << 8;
    return static_cast<u8>((ax << turn | ax >> (16 - turn)) & 0xff);
  };
  auto plainRows = [&]() {
    for (u32 row = 0; row < 0x20; row++) {
      for (u32 k = 0; k < 16; k++) { m.setLB(ds + ebp, rolByte(edi)); edi++; ebp++; }
      edi += 0x1a;
    }
  };
  plainRows();
  const u32 rows = static_cast<u32>(m.b(ebx + 2)) + 1;
  for (u32 n = 0; n < rows; n++) {
    for (u32 k : {0u, 1u, 2u, 3u, 0xcu, 0xdu, 0xeu, 0xfu}) m.setLB(ds + ebp + k, rolByte(edi + k));
    for (u32 j = 0; j < 8; j++) {
      u8 al = rolByte(edi + 4);
      al |= m.lb(gs + esi) | m.lb(gs + esi + 8) | m.lb(gs + esi + 0x10) | m.lb(gs + esi + 0x18);
      m.setLB(ds + ebp + 4, al);
      ebp++; esi++; edi++;
    }
    esi += 0x18;
    ebp += 8;
    edi += 0x22;
  }
  plainRows();
  const u32 mark = ebp;
  ebp = (ebp - m.d(rec + 0x28)) >> 4;
  const u32 eax = m.w(rec + 0x1a);
  m.setW(rec + eax * 2 + 0xb2, static_cast<u16>(ebp));
  (void)mark;
  r.eax() = eax;
  r.ebx() = ebx;
  r.ecx() = 0;
  r.edx() = (r.edx() & 0xffff0000u) | yw;
  r.edi() = edi;
  r.esi() = rec;
  r.ebp() = ebp;
}

// 6f43: a step of a palette fade: while the fade's counter (the byte at 6988, signed) is above 0, its step (6989) is taken off it and the palette at 6680 made of
// the two (the pointers at 6980 and 6984) in the counter's sixty-fourths (the first by the counter, the second by what is left of 64); then a wait for the
// retrace (6e26) and the card's palette written from it. With the counter at 0 or less, only the wait.
void paletteFade(Space& m, Regs& r) {
  if (static_cast<i8>(m.b(0x6988)) <= 0) { m.call(0x6e26, r); return; }
  m.setB(0x6988, static_cast<u8>(m.b(0x6988) - m.b(0x6989)));
  const u32 dl = m.b(0x6988), dh = (0x40 - dl) & 0xff;
  u32 esi = m.d(0x6980), ebx = m.d(0x6984), edi = 0x6680;
  u32 bp = 0, ax = 0;
  for (u32 n = 0; n < 0x300; n++) {
    bp = (m.b(esi) * dl) & 0xffff;
    ax = (m.b(ebx) * dh + bp) & 0xffff;
    m.setB(edi, static_cast<u8>(ax >> 6));
    ax >>= 6;
    edi++; esi++; ebx++;
  }
  m.setB(0x673d, 0);
  m.setW(0x673e, 0);
  Regs wait;
  wait.eax() = r.eax();
  wait.edx() = r.edx();
  m.call(0x6e26, wait);
  m.portOut(0x3c8, 0);
  for (u32 n = 0; n < 0x300; n++) m.portOut(0x3c9, m.b(0x6680 + n));
  r.eax() = (wait.eax() & 0xffff0000u);
  r.ebx() = ebx;
  r.ecx() = 0;
  r.edx() = (wait.edx() & 0xffff0000u) | 0x3c9;
  r.esi() = 0x6980;
  r.edi() = edi;
  r.ebp() = (r.ebp() & 0xffff0000u) | bp;
}

// 2ce3: a glyph put into the picture in memory (at fs:, 0x2e bytes a row, the second plane's copy 0x2e04 on): the glyph al names (its rows' words at the
// table of 140a, its row count at 55e8 + 3 * al, its row offset at 55e9 and its width in bits at 55e7), each row's two words (a plane's bits, then the
// mask's: where both are set the second word keeps only what the first has not), turned across the byte order by the place's low three bits (bl) and ORed
// in. The place's x (ebx) goes on by the glyph's width.
void glyphToPicture(Space& m, Regs& r) {
  const u32 es = m.base(static_cast<u16>(m.w(0x1317)));
  const u32 fs = r.fsBase;
  const u32 cl = r.ebx() & 7;
  const u32 index = r.eax() & 0xff;
  u32 esi = m.w(0x140a + index * 2);
  u32 rows = m.b(0x55e8 + index * 3);
  u32 al = (m.b(0x55e9 + index * 3) + 1u) & 0xff;
  u32 edi = (r.ebx() >> 3) + ((al * 0x2e) & 0xffff);
  const u32 width = m.b(0x55e7 + index * 3);
  u32 ebx = r.ebx() + width;
  u32 eax = (al * 0x2e) & 0xffff, edx = width;
  auto swapLow = [](u32 x) { return (x & 0xffff0000u) | (x << 8 & 0xff00u) | (x >> 8 & 0xffu); };
  auto rol = [](u32 x, u32 n) { n &= 31; return n ? (x << n | x >> (32 - n)) : x; };
  auto ror = [](u32 x, u32 n) { n &= 31; return n ? (x >> n | x << (32 - n)) : x; };
  auto turned = [&](u32 x) {
    x = swapLow(x);
    x = rol(x, 16);
    x = ror(x, cl);
    x = swapLow(x);
    x = ror(x, 16);
    return swapLow(x);
  };
  auto orD = [&](u32 at, u32 v) {
    for (u32 k = 0; k < 4; k++) m.setLB(fs + at + k, static_cast<u8>(m.lb(fs + at + k) | (v >> (8 * k) & 0xff)));
  };
  while (rows--) {
    eax = m.lb(es + esi) | static_cast<u32>(m.lb(es + esi + 1)) << 8;
    edx = m.lb(es + esi + 2) | static_cast<u32>(m.lb(es + esi + 3)) << 8;
    const u32 both = edx & eax;
    eax ^= both;
    edx ^= both;
    edx |= eax;
    eax = turned(eax);
    edx = turned(edx);
    orD(edi, eax);
    orD(edi + 0x2e04, edx);
    esi += 8;
    edi += 0x2e;
  }
  r.eax() = eax;
  r.edx() = edx;
  r.ebx() = ebx;
}

// 29155: a picture (the source at fs:[28c41], a width of [28c39] by [28c3d] rows, four planes one after the other) put in two places, a byte at a time with
// nothing where the byte is 0: first into the memory picture (the segment a119, its place [28c31] + 0x54 * [28c35] and each plane's offset from the table at
// 28c01), then on the card (the segment a117, one plane at a time by the map mask, the place at 0x1500 on) where the mask picture (the segment a11b, a plane's
// bytes 0xc4e0 apart) has a 0; the source's bytes are skipped where it has not.
void pictureTwice(Space& m, Regs& r) {
  const u32 fs = r.fsBase;
  const u32 cols = m.d(0x28c39), rows = m.d(0x28c3d);
  u32 eax = r.eax(), ebx = 0, edi = 0, esi = m.d(0x28c41);
  m.setD(0x28c00, (0x54 - cols) & 0xffffffffu);
  m.setD(0x28bfc, m.d(0x28c35) * 0x54 + m.d(0x28c31));
  {
    const u32 es = m.base(static_cast<u16>(m.w(0xa119)));
    for (u32 plane = 4; plane >= 1; plane--) {
      edi = m.d(0x28bfc) + m.d(plane * 4 + 0x28c01);
      for (u32 row = 0; row < rows; row++) {
        for (u32 c = 0; c < cols; c++) {
          eax = (eax & ~0xffu) | m.lb(fs + esi);
          esi++;
          if ((eax & 0xff) != 0) m.setLB(es + edi, static_cast<u8>(eax));
          edi++;
        }
        edi += m.d(0x28c00);
      }
    }
  }
  const u32 es = m.base(static_cast<u16>(m.w(0xa117)));
  const u32 gs = m.base(static_cast<u16>(m.w(0xa11b)));
  esi = m.d(0x28c41);
  ebx = 0;
  for (u32 plane = 4; plane >= 1; plane--) {
    edi = m.d(0x28bfc) + 0x1500;
    const u32 maskBits = (0x10u >> (plane & 31)) & 0xff;
    eax = (eax & 0xffff0000u) | maskBits << 8 | maskBits;
    m.portOut(0x3c4, 2);
    m.portOut(0x3c5, maskBits);
    for (u32 row = 0; row < rows; row++) {
      for (u32 c = 0; c < cols; c++) {
        const u32 ah = m.lb(gs + ebx + edi - 0x1500);
        eax = (eax & 0xffff00ffu) | ah << 8;
        if (ah != 0) { esi++; edi++; continue; }
        eax = (eax & ~0xffu) | m.lb(fs + esi);
        esi++;
        if ((eax & 0xff) != 0) m.setLB(es + edi, static_cast<u8>(eax));
        edi++;
      }
      edi += m.d(0x28c00);
    }
    ebx += 0xc4e0;
  }
  r.eax() = eax;
  r.ebx() = ebx;
  r.ecx() = 0;
  r.edx() = 0;
  r.edi() = edi;
  r.esi() = esi;
}

// 9265: the card's frame rate measured (a retrace, the timer's count over the next one, 1193180 over it) and kept, at most 61, in the word at cb8e. The card
// we play on (the machine's, and the program's own at 70 a second) is above 61, so it is the cap.
void measureFrameRate(Space& m, Regs& r) {
  m.setW(0xcb8e, 0x3d);
  r.eax() = (r.eax() & 0xffff0000u) | 0x3d;
}

// b02b: the card's palette written from the 0x300 bytes at a72b (six bits each).
void paletteOut(Space& m, Regs& r) {
  m.portOut(0x3c8, 0);
  for (u32 i = 0; i < 0x300; i++) m.portOut(0x3c9, static_cast<u8>(m.b(0xa72b + i) >> 2));
  r.esi() = 0xa72b + 0x300;
  r.edx() = (r.edx() & 0xffff0000u) | 0x3c9;
  r.eax() = (r.eax() & ~0xffu) | (m.b(0xa72b + 0x2ff) >> 2);
}

// 3d372: a wait for the card's next retrace; the time it takes is the machine's (the cost credited).
void waitRetrace(Space&, Regs& r) { r.eax() = (r.eax() & ~0xffu); }

// b768: a table of offsets (ecx dwords at fs:[b737], in the segment b735) and a base (b73b): each double word at base + offset that is edx is made eax.
void patchPointers(Space& m, Regs& r) {
  const u32 fs = m.base(static_cast<u16>(m.w(0xb735)));
  u32 esi = m.d(0xb737);
  const u32 ebx = m.d(0xb73b);
  u32 count = m.d(0xb73f);
  const u32 eax = r.eax(), edx = r.edx();
  while (count--) {
    const u32 edi = m.d(fs + esi - kImageBase);
    esi += 4;
    if (m.d(ebx + edi) == edx) m.setD(ebx + edi, eax);
  }
}

// 15404: four planes of a block read back from the card (the segment a117, the read plane register 3ce:4 to each of 0 to 3, from esi + 0x1500 on, ecx rows of
// edx bytes, 0x54 a row) to the memory picture (fs:edi), plane after plane.
void planesFromCard(Space& m, Regs& r) {
  const u32 card = m.base(static_cast<u16>(m.w(0xa117)));
  const u32 fs = r.fsBase;
  const u32 words = r.edx() >> 1, rows = r.ecx();
  const u32 start = r.esi() + 0x1500;
  u32 edi = r.edi();
  for (u32 plane = 0; plane < 4; plane++) {
    m.portOut(0x3ce, 4);
    m.portOut(0x3cf, plane);
    u32 at = start;
    for (u32 row = 0; row < rows; row++) {
      for (u32 k = 0; k < words * 2; k++) m.setLB(fs + edi++, m.lb(card + at + k));
      at += 0x54;
    }
  }
  r.esi() = start;
  r.edi() = edi;
  r.ebp() = rows;
  r.ebx() = 0;
  r.ecx() = rows;
  r.edx() = words;
}

// 167e4: the same the other way: four planes of the block from the memory picture (the segment a119, the planes 0xc4e0 apart) to the card (the segment a117
// from edi + 0x1500 on, the map mask 1, 2, 4 and 8).
void planesToCard(Space& m, Regs& r) {
  const u32 card = m.base(static_cast<u16>(m.w(0xa117)));
  const u32 pic = m.base(static_cast<u16>(m.w(0xa119)));
  const u32 words = r.edx() >> 1, rows = r.ecx();
  u32 esi = r.esi();
  const u32 start = r.edi() + 0x1500;
  for (u32 plane = 0; plane < 4; plane++) {
    m.portOut(0x3c4, 2);
    m.portOut(0x3c5, 1u << plane);
    u32 to = start, from = esi;
    for (u32 row = 0; row < rows; row++) {
      for (u32 k = 0; k < words * 2; k++) m.setLB(card + to + k, m.lb(pic + from + k));
      to += 0x54;
      from += 0x54;
    }
    esi += 0xc4e0;
  }
  r.esi() = esi;
  r.edi() = start;
  r.ebp() = rows;
  r.ebx() = 0;
  r.ecx() = rows;
  r.edx() = words;
  r.eax() = r.eax() & 0xffff0000u;
}

// 26fd: a picture of 32 rows of 184 bytes (0x2e0 apart, from 0x3a in the segment eax names) put on the four planes with each of four bit turns (the
// pixels shifted by 0, 2, 4 and 6 bits across the bytes: the shifted copies a sprite is drawn from), from the video offset 0x72a4 on.
void shiftedPlanesFor(Space& m, Regs& r, bool progress) {
  const u32 ds = m.base(static_cast<u16>(r.eax()));
  const u32 es = m.base(static_cast<u16>(m.w(0x130f)));
  u32 edi = 0x72a4, esi = 0x3a;
  m.portOut(0x3ce, 3);
  m.portOut(0x3cf, 0);
  m.portOut(0x3c4, 2);
  u32 bl = 1;
  m.portOut(0x3c5, static_cast<u8>(bl));
  for (;;) {
    u32 cl = 0;
    do {
      for (u32 row = 0; row < 0x20; row++) {
        const u32 start = esi;
        for (u32 n = 0; n < 0xb7; n++) {
          const u16 ax = static_cast<u16>(m.lb(ds + esi) | m.lb(ds + esi + 1) << 8);
          const u16 rot = static_cast<u16>(ax << cl | ax >> (16 - cl));
          m.setLB(es + edi++, static_cast<u8>(rot));
          esi++;
        }
        const u16 ax = static_cast<u16>(m.lb(ds + esi) | m.lb(ds + start) << 8);
        const u16 rot = static_cast<u16>(ax << cl | ax >> (16 - cl));
        m.setLB(es + edi++, static_cast<u8>(rot));
        esi = start + 0x2e0;
      }
      esi -= 0x5c00;
      if (progress) {  // (2789 tells the loading bar after each turn: pushal, call 2389, popal)
        Regs saved;
        saved.eax() = bl;
        saved.ebx() = bl;
        saved.ecx() = cl;
        saved.edx() = 0x3c5;
        saved.esi() = esi;
        saved.edi() = edi;
        m.call(0x2389, saved);
      }
      cl += 2;
    } while (cl < 8);
    esi += 0xb8;
    edi -= 0x5c00;
    bl <<= 1;
    m.portOut(0x3c5, static_cast<u8>(bl));
    if (bl >= 0x10) break;
  }
  r.edi() = edi;
  r.ebx() = edi;
  r.esi() = esi;
  r.setLow16(Regs::EAX, 0x0810);
  r.setLow16(Regs::ECX, 8);
  r.setLow16(Regs::EDX, 0x3c5);
  r.ebp() = 0;
}
void shiftedPlanes(Space& m, Regs& r) { shiftedPlanesFor(m, r, false); }
void shiftedPlanesCounted(Space& m, Regs& r) { shiftedPlanesFor(m, r, true); }

// 154eb: the card's four planes read back (the read-plane register, 3ce index 4) for a block of ecx rows of edx bytes at video offset esi + 0x1500 and compared with
// what is in a buffer at fs:edi: where a byte is the same the buffer gets 0, where it differs the new byte, and a mark (the row's number, a byte at 156c2) in the
// buffer at the place a dword at 156be names (its first byte of the plane, which it keeps) if that is still 0. The planes follow one another in the buffer.
void changedBlocks(Space& m, Regs& r) {
  const u32 fs = r.fsBase;
  u32 esi = r.esi() + 0x1500, edi = r.edi(), eax = r.eax();
  const u32 rows = r.ecx(), width = r.edx();
  u32 ebx = 0;
  for (u32 plane = 0; plane < 4; plane++) {
    m.portOut(0x3ce, 4);
    m.portOut(0x3cf, static_cast<u8>(plane));
    u32 at = esi;
    m.setD(0x156be, edi);
    m.setB(0x156c2, 0);
    ebx = rows;
    do {
      const u32 saved = m.d(0x156be);
      for (u32 n = 0; n < width; n++) {
        const u8 byte = m.lb(kVideoBase + at++);
        eax = (eax & ~0xffu) | byte;
        u8 out = byte;
        if (byte == m.lb(fs + edi)) { eax = 0; out = 0; }
        else {
          const u32 mark = m.d(0x156be);
          if (m.lb(fs + mark) == 0) m.setLB(fs + mark, m.b(0x156c2));
        }
        m.setLB(fs + edi, out);
        edi++;
        m.setD(0x156be, m.d(0x156be) + 1);
      }
      m.setD(0x156be, saved);
      at += 0x54;
      at -= width;
      m.setB(0x156c2, static_cast<u8>(m.b(0x156c2) + 1));
    } while (--ebx != 0);
  }
  r.eax() = eax;
  r.ebx() = 0;
  r.ecx() = rows;
  r.edi() = edi;
  r.esi() = esi;
}

// 29ff: the loading picture's columns moved inside the card's memory (the segment ds, 16-bit addresses): for each of cl columns, thirty-two rows of a byte
// read from si + 0x72a4 + 0xb8 * row and written at di + 0x2e * row and again 0x3644 below it. (The card's latches carry the bytes; the write mode says how.)
void columnsCopy(Space& m, Regs& r) {
  u32 si = r.esi() & 0xffff, di = r.edi() & 0xffff, cl = r.ecx() & 0xff;
  u32 al = r.eax() & 0xff;
  while (true) {
    for (u32 row = 0; row < 32; row++) {
      al = m.lb(r.dsBase + ((si + 0x72a4 + 0xb8 * row) & 0xffff));
      m.setLB(r.dsBase + ((di + 0x2e * row) & 0xffff), static_cast<u8>(al));
      m.setLB(r.dsBase + ((di + 0x2e * row - 0x3644) & 0xffff), static_cast<u8>(al));
    }
    di = (di + 1) & 0xffff;
    si = (si + 1) & 0xffff;
    cl = (cl - 1) & 0xff;
    if (cl == 0) break;
  }
  r.setLow16(Regs::ESI, si);
  r.setLow16(Regs::EDI, di);
  r.setLow8(Regs::ECX, 0);
  r.setLow8(Regs::EAX, al);
}

// a704: a palette made between two (esi and edi, 0x300 bytes each) by cl, in 32nds: (a * (32 - cl) + b * cl) / 32, into the 0x300 bytes at a72b.
void paletteBlend(Space& m, Regs& r) {
  u32 esi = r.esi(), edi = r.edi();
  const u32 cl = r.ecx() & 0xff;
  u32 ax = 0, bp = r.ebp() & 0xffff;
  for (u32 ebx = 0xa72b; ebx < 0xaa2b; ebx++) {
    const u32 a = m.b(esi++);
    bp = ((a * (0x20 - cl)) & 0xffff);
    const u32 b = m.b(edi++);
    ax = (b * cl + bp) & 0xffff;
    m.setB(ebx, static_cast<u8>(ax / 0x20));
    ax = (ax % 0x20) << 8 | (ax / 0x20);
  }
  r.esi() = esi;
  r.edi() = edi;
  r.ebx() = 0xaa2b;
  r.setLow16(Regs::EAX, ax);
  r.setLow8(Regs::EDX, 0x20);
  r.setLow16(Regs::EBP, bp);
}

}  // namespace

void addDisplayRoutines(std::vector<Routine>& into) {
  into.push_back({0x2e38, "compileStageA", compileStageA, 0xef, 0, 142612, false, true, 0x2ebe});
  into.push_back({0x2f17, "compileStageB", compileStageB, 0xef, 0, 117577, false, true, 0x2f8e});
  into.push_back({0xa704, "paletteBlend", paletteBlend, 0xed, 0, 11522, false});
  into.push_back({0x29ff, "columnsCopy", columnsCopy, 0xc3, 0, 4601, true});
  into.push_back({0x154eb, "changedBlocks", changedBlocks, 0xef & ~(1u << Regs::EDX) & ~(1u << Regs::EBP), 0, 19788, true, true});
  into.push_back({0x2789, "shiftedPlanesCounted", shiftedPlanesCounted, 0xef, 0, 2200000, true});
  into.push_back({0x26fd, "shiftedPlanes", shiftedPlanes, 0xef, 0, 567943, true});
  into.push_back({0x16494, "spriteStrip", spriteStrip, 0xef, 0, 9992, false});
  into.push_back({0x6f43, "paletteFade", paletteFade, 0xef, 0, 14000, true});
  into.push_back({0x2ce3, "glyphToPicture", glyphToPicture, 0x0f, 0, 285, false});
  into.push_back({0x29155, "pictureTwice", pictureTwice, 0xef, 0, 15845, true});
  into.push_back({0x9265, "measureFrameRate", measureFrameRate, 0x01, 0, 509136, true});
  into.push_back({0xb02b, "paletteOut", paletteOut, 0x4e, 0, 3081, true});
  into.push_back({0xb768, "patchPointers", patchPointers, 0, 0, 8544, false});
  into.push_back({0x15404, "planesFromCard", planesFromCard, 0xef, 0, 1003, false});
  into.push_back({0x167e4, "planesToCard", planesToCard, 0xef, 0, 1482, true});
  into.push_back({0x16399, "drawFrame64", drawFrame64, 0, 0, 95603, true});
  into.push_back({0x93fb, "pictureToMemory", pictureToMemory, 0, 0, 5000000, false, true});
  into.push_back({0x933f, "pictureToPlanes", pictureToPlanes, 0, 0, 10394546, true, true});
  into.push_back({0x28ea6, "objectSweep", objectSweep, 0, 0, 2500, true});
  into.push_back({0x28f41, "spriteSweep2", spriteSweep2, 0, 0, 2500, true});
  into.push_back({0x27d0a, "overlayRows", overlayRows, 0, 0, 6500, true});
  into.push_back({0x156c4, "flippers", flippers, 0, 0, 100, true});
  into.push_back({0x35e65, "framesOfTime", framesOfTime, (1u << Regs::EAX) | (1u << Regs::EDX) | kFlagsOut, 0, 25, false});
  into.push_back({0x2726d, "glyphWidth", glyphWidth, (1u << Regs::EAX) | (1u << Regs::EBX) | (1u << Regs::EDX) | kFlagsOut, 0, 12, false});
  into.push_back({0x27289, "glyph", glyph, 0, 0, 100, false});
  into.push_back({0x27338, "fontA", fontA, 0, 0, 100, false});
  into.push_back({0x2737d, "fontB", fontB, 0, 0, 100, false});
  into.push_back({0x27407, "fontC", fontC, 0, 0, 100, false});
  into.push_back({0x2744c, "fontD", fontD, 0, 0, 100, false});
  into.push_back({0x27783, "drawString", drawString, 0, 0, 1000, false});
  into.push_back({0x28fba, "spriteOn", spriteOn, 0, 0, 12, true});
  into.push_back({0x28ff8, "spriteOff", spriteOff, 0, 0, 12, true});
  into.push_back({0x29033, "spriteSweep", spriteSweep, 0, 0, 100, true});
  into.push_back({0x2909f, "spriteAt", spriteAt, 1u << Regs::ESI, 0, 400, true});
}

}  // namespace encore::illusions
