// Pinball Illusions: the program's start-up, written again in C++ (docs/illusions.md, "Getting to a start-up with no machine"). It is done from the top
// down: a routine here does what the original's does and calls what is below it through `Space::call` (the original's routine, on the machine, until it is
// ours too), so each step can be checked against the original on its own. The extender's services (memory, files of the library) are `Space::interrupt`.
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "engine/illusions/Routines.h"

namespace encore::illusions {
namespace {

u32 lo16(u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); }

/// One of the extender's services: `ah` and the registers the program gives it; the carry comes back in the flags.
void service(Space& m, u8 n, u8 ah, Regs& r) {
  r.r[Regs::EAX] = lo16(r.r[Regs::EAX], static_cast<u32>(ah) << 8 | (r.r[Regs::EAX] & 0xff));
  m.interrupt(n, r);
}

// b1d0: the file at b19b of the library (the video modes' table) loaded whole; its selector is kept at b195 and its size at b197. The carry says if it was found.
void modesFile(Space& m, Regs& r) {
  Regs s = r;
  s.r[Regs::EAX] = 0xb19b;
  s.r[Regs::EDX] = 0xb19b;
  s.r[Regs::ESI] = 0xb1d7;
  service(m, 0x94, 0x01, s);
  m.setW(0xb195, static_cast<u16>(s.r[Regs::EAX]));
  m.setD(0xb197, s.r[Regs::EDX]);
  r.r[Regs::EAX] = 0xb19b;
  r.flags = (r.flags & ~static_cast<u32>(CF)) | (s.flags & CF);
}

// b2e0: the table's screen figures (six words from the lists at b2c0 on, picked by the bytes 9d, 9e, 9f, a1 and a2) put in d976 to d982.
void tableFigures(Space& m, Regs& r) {
  auto pick = [&](u32 from, u32 list, u32 to) { m.setW(to, m.w(list + m.b(from) * 2)); };
  pick(0x9d, 0xb2c0, 0xd976);
  pick(0x9e, 0xb2d6, 0xd978);
  pick(0x9f, 0xb2c4, 0xd97a);
  pick(0xa1, 0xb2ca, 0xd97c);
  m.setW(0xd97e, 0);
  m.setW(0xd980, 0xa);
  pick(0xa2, 0xb2ce, 0xd982);
  r.r[Regs::EBX] = (r.r[Regs::EBX] & ~0xffu) | m.b(0xa2);
  r.r[Regs::EAX] = m.w(0xb2ce + m.b(0xa2) * 2);
  r.flags &= ~static_cast<u32>(CF);
}

// b366: the table's 0x32 bytes of settings (from a4 + 0x32 * the table number, at cc22) copied to d83a; al is 1 if the first is 0.
void tableSettings(Space& m, Regs& r) {
  const u32 from = (m.b(0xcc22) * 0x32 & 0xffff) + 0xa4;
  for (u32 i = 0; i < 0x32; i++) m.setB(0xd83a + i, m.b(from + i));
  const u32 al = m.b(0xd83a) == 0 ? 1 : 0;
  r.r[Regs::EAX] = (m.b(0xcc22) * 0x32 & 0xff00u) | (al >> 1);
  r.r[Regs::ESI] = from + 0x32;
  r.r[Regs::EDI] = 0xd83a + 0x32;
  r.r[Regs::ECX] = 0;
}

// b3f5: the table's program (T00n.BPC) and its relocations (.rel) loaded and its data files with it. The program's selector is kept at a10d, its size at a10f and
// its place (the program's offset of its block) at a11d; each dword the .rel lists is moved by that place (b743). The program's first 0x2d dwords are what it needs
// of the library, put into the list at f3e4: one without the top bit is taken as it is; one with it is a name (of a file, or with the next bit a pair of names: the
// second file put after the first in a block of its own) whose data's place takes the value's place wherever the program holds the value (b768).
void tableProgram(Space& m, Regs& r) {
  auto fail = [&](u32 code) {
    r.r[Regs::EAX] = lo16(r.r[Regs::EAX], code);
    r.flags |= CF;
  };
  auto load = [&](u32 name, Regs& s) {
    s = r;
    s.r[Regs::EAX] = 0;
    s.r[Regs::EDX] = name;
    s.r[Regs::ESI] = 0;
    service(m, 0x94, 0x01, s);
  };
  const u32 program = m.d(0xa113);
  auto placeOf = [&](u32 selector) { return m.base(static_cast<u16>(selector)) - program; };
  Regs s;
  load(0xbba3, s);
  m.setW(0xa10d, static_cast<u16>(s.r[Regs::EAX]));
  m.setD(0xa10f, s.r[Regs::EDX]);
  if (s.flags & CF) return fail(1);
  const u32 block = placeOf(s.r[Regs::EAX] & 0xffff);
  m.setD(0xa11d, block);
  m.setB(0xbbaf, 'r');
  m.setB(0xbbb0, 'e');
  m.setB(0xbbb1, 'l');
  load(0xbba3, s);
  const u32 relSel = s.r[Regs::EAX] & 0xffff;
  if (s.flags & CF) return fail(2);
  m.setW(0xb725, static_cast<u16>(relSel));
  const u32 relBase = m.base(static_cast<u16>(relSel)) - kImageBase;
  const u32 relCount = s.r[Regs::EDX] >> 2;
  m.setW(0xb735, static_cast<u16>(relSel));
  m.setD(0xb737, 0);
  m.setD(0xb73b, block);
  m.setD(0xb73f, relCount);
  for (u32 i = 0; i < relCount; i++) {
    const u32 at = block + m.d(relBase + i * 4);
    m.setD(at, m.d(at) + block);
  }
  const u32 tableBase = m.base(static_cast<u16>(m.w(0xa10d))) - kImageBase;
  auto patch = [&](u32 marker, u32 to) {
    Regs p;
    p.r[Regs::EAX] = to;
    p.r[Regs::EDX] = marker;
    m.call(0xb768, p);
  };
  u32 eax = 0, edi = 0xf3e4;
  for (u32 i = 0; i < 0x2d; i++) {
    eax = m.d(tableBase + i * 4);
    if (eax & 0x80000000u) {
      eax &= 0x7fffffffu;
      if (eax & 0x40000000u) {  // a pair of files: one block with the first, then the second
        const u32 marker = eax & 0x3fffffffu;
        m.setD(0xb5b2, marker);
        load(marker, s);
        const u32 sel1 = s.r[Regs::EAX] & 0xffff, size1 = s.r[Regs::EDX];
        m.setW(0xb721, static_cast<u16>(sel1));
        if (s.flags & CF) return fail(4);
        const u32 from1 = placeOf(sel1);
        u32 name2 = marker;
        while (m.b(name2++) != 0) {}
        load(name2, s);
        const u32 sel2 = s.r[Regs::EAX] & 0xffff, size2 = s.r[Regs::EDX];
        m.setW(0xb723, static_cast<u16>(sel2));
        if (s.flags & CF) return fail(4);
        const u32 from2 = m.base(static_cast<u16>(sel2)) - program;
        Regs a = r;
        a.r[Regs::EAX] = 0;
        a.r[Regs::EBX] = size1 + size2;
        a.r[Regs::ESI] = 0xb6a0;
        service(m, 0x92, 0x09, a);
        const u32 list = m.d(0xa1ed);
        m.setD(list, a.r[Regs::EAX]);
        m.setD(0xa1ed, list + 4);
        eax = a.r[Regs::EAX] - program;
        for (u32 k = 0; k < size1; k++) m.setB(eax + k, m.b(from1 + k));
        for (u32 k = 0; k < size2; k++) m.setB(eax + size1 + k, m.b(from2 + k));
        patch(m.d(0xb5b2), eax);
      } else {
        const u32 marker = eax;
        load(eax, s);
        const u32 sel = s.r[Regs::EAX] & 0xffff;
        const u32 list = m.d(0xa121);
        m.setW(list, static_cast<u16>(sel));
        m.setD(0xa121, list + 2);
        if (s.flags & CF) return fail(3);
        eax = placeOf(sel);
        patch(marker, eax);
      }
    }
    m.setD(edi, eax);
    edi += 4;
  }
  r.r[Regs::EAX] = eax;
  r.r[Regs::EBX] = block;
  r.r[Regs::ECX] = 0;
  r.r[Regs::ESI] = 0xb4;
  r.r[Regs::EDI] = edi;
  r.flags &= ~static_cast<u32>(CF);
}

// A block of the extender's memory: `size` bytes (zeroed) with a selector of its own (ah 4 or 0xa), named by the text at `name`; its selector, or 0 and the carry.
u32 blockWithSelector(Space& m, u8 ah, u32 size, u32 name, u32* carry) {
  Regs s;
  s.r[Regs::EBX] = size;
  s.r[Regs::ESI] = name;
  service(m, 0x92, ah, s);
  *carry = s.flags & CF;
  return s.r[Regs::EAX];
}

// 27259: the 0x1400 bytes of the block whose selector is at 27d00 made 0.
void clearBlock(Space& m, Regs& r) {
  const u32 at = m.base(m.w(0x27d00)) - kImageBase;
  for (u32 i = 0; i < 0x1400; i++) m.setB(at + i, 0);
  r.r[Regs::EAX] = lo16(r.r[Regs::EAX], 0);
  r.r[Regs::ECX] = 0;
  r.r[Regs::EDI] = 0x1400;
}

// 27cec: the 0x1400 bytes of the block whose selector is at 27d02 made 0xfc.
void fillBlock(Space& m, Regs& r) {
  const u32 at = m.base(m.w(0x27d02)) - kImageBase;
  for (u32 i = 0; i < 0x1400; i++) m.setB(at + i, 0xfc);
  r.r[Regs::EAX] = lo16(r.r[Regs::EAX], 0xfc);
  r.r[Regs::ECX] = 0;
  r.r[Regs::EDI] = 0x1400;
}

// 2fba8: both of those.
void clearAndFill(Space& m, Regs& r) {
  m.call(0x27259, r);
  m.call(0x27cec, r);
}

// 271bc: two blocks of 0x1400 bytes (their selectors at 27d00 and 27d04), the first made 0.
void blocksA(Space& m, Regs& r) {
  u32 carry;
  const u32 first = blockWithSelector(m, 0x04, 0x1400, 0x27208, &carry);
  if (carry) { r.flags |= CF; return; }
  m.setW(0x27d00, static_cast<u16>(first));
  const u32 second = blockWithSelector(m, 0x0a, 0x1400, 0x271d4, &carry);
  m.setW(0x27d04, static_cast<u16>(second));
  if (carry) { r.flags |= CF; return; }
  m.call(0x27259, r);
  r.flags &= ~static_cast<u32>(CF);
}

// 27976: two more (selectors at 27d02 and 27d06), the first made 0xfc.
void blocksB(Space& m, Regs& r) {
  u32 carry;
  const u32 first = blockWithSelector(m, 0x0a, 0x1400, 0x27978, &carry);
  m.setW(0x27d02, static_cast<u16>(first));
  if (carry) { r.flags |= CF; return; }
  const u32 second = blockWithSelector(m, 0x0a, 0x1400, 0x2799f, &carry);
  m.setW(0x27d06, static_cast<u16>(second));
  if (carry) { r.flags |= CF; return; }
  m.call(0x27cec, r);
  r.flags &= ~static_cast<u32>(CF);
}

// 278d8: the file named at 2791f loaded: its selector at 278d2, its size at 278d4.
void fileAt2791f(Space& m, Regs& r) {
  Regs s = r;
  s.r[Regs::EAX] = 0;
  s.r[Regs::EDX] = 0x2791f;
  s.r[Regs::ESI] = 0x278df;
  service(m, 0x94, 0x01, s);
  m.setW(0x278d2, static_cast<u16>(s.r[Regs::EAX]));
  m.setD(0x278d4, s.r[Regs::EDX]);
  r.flags = (r.flags & ~static_cast<u32>(CF)) | (s.flags & CF);
}

// 26ee0: the five font files of the library loaded: their selectors at 26ea3, 26ea5 ... and their sizes at 26eb7, 26ebb ...
void fontFiles(Space& m, Regs& r) {
  static const u32 names[5] = {0x26ef7, 0x26f4c, 0x26fa1, 0x26ff6, 0x27046};
  static const u32 descs[5] = {0x26ef0, 0x26f45, 0x26f9a, 0x26fef, 0x27040};
  for (u32 k = 0; k < 5; k++) {
    Regs s = r;
    s.r[Regs::EAX] = 0;
    s.r[Regs::EDX] = names[k];
    s.r[Regs::ESI] = descs[k];
    service(m, 0x94, 0x01, s);
    m.setW(0x26ea3 + k * 2, static_cast<u16>(s.r[Regs::EAX]));
    m.setD(0x26eb7 + k * 4, s.r[Regs::EDX]);
    if (s.flags & CF) { r.flags |= CF; return; }
  }
  r.flags &= ~static_cast<u32>(CF);
}

// 270ad: a font file (selector ax, ebx bytes) made into a block of four times the size, each byte four bytes that are 0xff where every other bit of it (from
// the top) is set; the file's segment is given back and the new one's selector is in ax.
void fontExpand(Space& m, Regs& r) {
  const u32 source = r.r[Regs::EAX] & 0xffff, count = r.r[Regs::EBX];
  m.setW(0x27134, static_cast<u16>(source));
  m.setD(0x2712e, count);
  u32 carry;
  const u32 made = blockWithSelector(m, 0x0a, count << 2, 0x270be, &carry);
  m.setW(0x27132, static_cast<u16>(made));
  r.r[Regs::EBX] = count << 2;
  if (carry) { r.flags |= CF; r.r[Regs::EAX] = made; return; }
  const u32 from = m.base(static_cast<u16>(source)) - kImageBase, to = m.base(static_cast<u16>(made)) - kImageBase;
  for (u32 i = 0; i < count; i++) {
    u32 al = m.b(from + i);
    for (u32 k = 0; k < 4; k++) {
      m.setB(to + i * 4 + k, (al & 0x80) ? 0xff : 0);
      al = (al << 2) & 0xff;
    }
  }
  Regs f;
  f.r[Regs::EBX] = source;
  service(m, 0x92, 0x05, f);
  r.r[Regs::EAX] = lo16(r.r[Regs::EAX], made);
  r.r[Regs::ECX] = 0;
  r.r[Regs::ESI] = count;
  r.r[Regs::EDI] = count << 2;
  r.flags &= ~static_cast<u32>(CF);
}

// 27491: each of the five fonts made (270ad) and its new selector kept at 26ead, 26eaf ...
void fontsMade(Space& m, Regs& r) {
  for (u32 k = 0; k < 5; k++) {
    Regs c = r;
    c.r[Regs::EAX] = m.w(0x26ea3 + k * 2);
    c.r[Regs::EBX] = m.d(0x26eb7 + k * 4);
    m.call(0x270ad, c);
    if (k < 4 && (c.flags & CF)) { r.flags |= CF; return; }
    m.setW(0x26ead + k * 2, static_cast<u16>(c.r[Regs::EAX]));
    r = c;
  }
}

// 26ed3: the fonts' files loaded and, if they were found, made.
void fonts(Space& m, Regs& r) {
  m.call(0x26ee0, r);
  if (r.flags & CF) return;
  m.call(0x27491, r);
}

// 2833e: the start of the table's memory: the video memory's selector (kept at 27d08), the blocks, the fonts, the file at 2791f.
void memoryStart(Space& m, Regs& r) {
  Regs v = r;
  service(m, 0x93, 0x05, v);
  m.setW(0x27d08, static_cast<u16>(v.r[Regs::EAX]));
  Regs c = r;
  m.call(0x271bc, c);
  if (c.flags & CF) { r.flags |= CF; return; }
  m.call(0x27976, c);
  if (c.flags & CF) { r.flags |= CF; return; }
  m.call(0x26ed3, c);
  if (c.flags & CF) { r.flags |= CF; return; }
  m.call(0x278d8, c);
  m.call(0x2fba8, c);
  m.call(0x27259, c);
  m.call(0x27cec, c);
  r.flags &= ~static_cast<u32>(CF);
}

// ba9b: the card's colours 0xfc to 0xff set from the twelve bytes at ba83 (six bits each).
void lastColours(Space& m, Regs& r) {
  m.portOut(0x3c8, 0xfc);
  for (u32 i = 0; i < 12; i++) m.portOut(0x3c9, m.b(0xba83 + i) >> 2);
  r.r[Regs::EDX] = lo16(r.r[Regs::EDX], 0x3c9);
  r.r[Regs::EAX] = (r.r[Regs::EAX] & ~0xffu) | (m.b(0xba83 + 11) >> 2);
  r.r[Regs::ESI] = 0xba83 + 12;
  r.r[Regs::ECX] = 0;
}

// b048: the table's start, in order: a block (0x33450 bytes, its selector at a11b), the modes' file (unless the byte at a311 is 3), the memory (2833e), the table's
// program (b22d), the screen (911f), the colours, the objects (b797), the tables of 28c45, the table's picture (15030) and b0e3.
void tableStart(Space& m, Regs& r) {
  auto fail = [&]() { r.flags |= CF; };
  u32 carry;
  const u32 block = blockWithSelector(m, 0x0a, 0x33450, 0xb04a, &carry);
  m.setW(0xa11b, static_cast<u16>(block));
  if (carry) return fail();
  Regs c = r;
  if (m.b(0xa311) != 3) {
    m.call(0xb1d0, c);
    if (c.flags & CF) return fail();
  }
  m.call(0x2833e, c);
  if (c.flags & CF) return fail();
  m.call(0xb22d, c);
  if (c.flags & CF) return fail();
  m.call(0x911f, c);
  if (m.b(0xa2) == 3) {
    m.portIn(0x3da);
    m.portOut(0x3c0, 0x30);
    m.portOut(0x3c0, 0x61);
    m.portIn(0x3da);
    m.portOut(0x3c0, 0x33);
    m.portOut(0x3c0, 4);
  }
  m.call(0xba9b, c);
  m.call(0xb797, c);
  m.call(0x28c45, c);
  if (c.flags & CF) return fail();
  m.call(0x15030, c);
  if (c.flags & CF) return fail();
  m.call(0xb0e3, c);
  if (c.flags & CF) return fail();
  r.flags &= ~static_cast<u32>(CF);
}

// The card's whole first 64 KB (all four planes) made 0, as the start-up does with `rep stosd`.
void clearCard(Space& m) {
  m.portOut(0x3c4, 2);
  m.portOut(0x3c5, 0xf);
  for (u32 i = 0; i < 0x10000; i++) m.videoWrite(i, 0);
}

// 911f: the screen's start: the palette from aa2b, the card cleared, its own set-up (the routine the table at 910e gives for the kind of card in the byte at a2), the
// frame rate, the table's picture put on the card (933f) and into a block of memory (0x32dc0 bytes, its selector at a119: 93fb).
void screenStart(Space& m, Regs& r) {
  Regs c = r;
  m.call(0x3d372, c);  // (the wait for a retrace)
  const u32 program = m.base(m.w(0xa10b));
  c = r;
  c.esBase = program;
  c.r[Regs::ESI] = 0xaa2b;
  m.call(0x92fa, c);
  m.portOut(0x3d4, 0x11);
  m.portOut(0x3d5, 0);
  m.portOut(0x3c4, 4);
  m.portOut(0x3c5, m.portIn(0x3c5) & 0xf6);
  m.portOut(0x3d4, 0x14);
  m.portOut(0x3d5, m.portIn(0x3d5) & 0xbf);
  m.portOut(0x3d4, 0x17);
  m.portOut(0x3d5, 0xe3);
  clearCard(m);
  c = r;
  m.call(m.d(0x910e + m.b(0xa2) * 4), c);
  m.call(0x9265, c);
  clearCard(m);
  c = r;
  c.esBase = program;
  c.r[Regs::ESI] = 0xaa2b;
  m.call(0x92fa, c);
  c = r;
  c.esBase = m.base(m.w(0xa117));
  c.gsBase = program;
  c.r[Regs::EBP] = m.d(0xf430);
  m.call(0x933f, c);
  m.portOut(0x3c4, 2);
  m.portOut(0x3c5, 0xf);
  u32 carry;
  const u32 block = blockWithSelector(m, 0x0a, 0x32dc0, 0x921d, &carry);
  m.setW(0xa119, static_cast<u16>(block));
  c = r;
  c.gsBase = program;
  c.fsBase = m.base(static_cast<u16>(block));
  c.r[Regs::EBP] = m.d(0xf430);
  m.call(0x93fb, c);
}

// 2c414: the object at [0x10] given the six dwords the world keeps at +0x28a6 (its first area lists) at its +0x50 on, and its byte +8 made 0.
void objectAreas(Space& m, Regs& r) {
  const u32 world = m.d(0x14), object = m.d(0x10);
  for (u32 i = 0; i < 6; i++) m.setD(object + 0x50 + i * 4, m.d(world + 0x28a6 + i * 4));
  m.setB(object + 8, 0);
  r.r[Regs::ESI] = world;
  r.r[Regs::EDI] = m.d(world + 0x28ba);
  r.r[Regs::EBP] = object;
}

// b797: the world's thirteen objects (from +0x10ae, 0x76 bytes each) given their areas and the two words of +0xe40 and +0xe3a; the lists of objects at +0x1046 and
// +0x107a made, each object's number put in it and started (29a5a); then the table of turning things at [f43c] (0x1f7 bytes each) stepped to where each stands.
void objectsSetup(Space& m, Regs& r) {
  const u32 world = m.d(0x14);
  m.setD(0x10, world + 0x10ae);
  for (u32 n = 0; n < 0xd; n++) {
    Regs c = r;
    m.call(0x2c414, c);
    const u32 object = m.d(0x10);
    m.setW(object + 0x3c, m.w(m.d(0x14) + 0xe40));
    m.setW(object + 0x3e, m.w(m.d(0x14) + 0xe3a));
    m.setD(0x10, object + 0x76);
  }
  m.setB(world + 0xe34, 0);
  m.setB(world + 0xe35, 0);
  m.setD(0, world + 0x1046);
  m.setD(4, world + 0x107a);
  m.setD(0x10, world + 0x10ae);
  m.setD(0x3c, (m.d(0x3c) & 0xffff0000u) | 0xc);
  m.setD(0x38, 1);
  for (;;) {
    const u32 object = m.d(0x10);
    u32 list = m.d(0);
    m.setD(list, object);
    m.setD(0, list + 4);
    const u32 second = m.d(4);
    m.setD(second, object);
    m.setD(4, second + 4);
    m.setB(object + 0xa, m.b(0x38));
    Regs c = r;
    m.call(0x29a5a, c);
    m.setD(0x38, (m.d(0x38) & ~0xffu) | ((m.b(0x38) + 1u) & 0xff));
    m.setD(0x10, m.d(0x10) + 0x76);
    const u32 bx = m.d(0x3c);
    m.setD(0x3c, (bx & 0xffff0000u) | ((bx - 1) & 0xffff));
    if ((bx & 0xffff) == 0) break;
  }
  m.setD(world + 0xd76, 0xd7a);
  for (u32 it = m.d(0xf43c); m.b(it) != 0; it += 0x1f7) {
    if (m.b(it) == 3) continue;
    u32 ax = m.w(it + 6);
    const i32 step = m.w(it + 0xa) == 1 ? -1 : 1;
    while (ax != m.w(it + 8)) {
      m.setW(it + 0x14, static_cast<u16>(m.w(it + 0x14) + 1));
      i32 v = static_cast<i16>(ax) + step;
      ax = static_cast<u32>(v) & 0xffff;
      if (v < 0) ax = (ax + 0x78) & 0xffff;
      if (ax == 0x78) ax = 0;
    }
    ax = (m.w(it + 0x14) << 6) & 0xffff;
    m.setW(it + 0x14, static_cast<u16>(ax - 1));
    m.setW(it + 0x12, 0);
    if (m.w(it + 0xa) == 1) {
      ax = (0 - ax) & 0xffff;
      m.setW(it + 0x12, static_cast<u16>(ax));
      m.setW(it + 0x14, static_cast<u16>(ax));
      m.setW(it + 0x1a, 0xffff);
    }
  }
  r.flags &= ~static_cast<u32>(CF);
}

// A file of the library loaded by the name at `name`: its selector to the word at `sel`, its size to the dword at `size`; the carry if it was not found.
bool loadTo(Space& m, const Regs& r, u32 name, u32 desc, u32 sel, u32 size) {
  Regs s = r;
  s.r[Regs::EAX] = 0;
  s.r[Regs::EDX] = name;
  s.r[Regs::ESI] = desc;
  service(m, 0x94, 0x01, s);
  m.setW(sel, static_cast<u16>(s.r[Regs::EAX]));
  m.setD(size, s.r[Regs::EDX]);
  return (s.flags & CF) != 0;
}

// 28d64: the files of the drops and (unless the table is 2) of the masks loaded: their selectors at 28c25 and 28c2b, sizes at 28c27 and 28c2d.
void maskFiles(Space& m, Regs& r) {
  if (loadTo(m, r, 0x28e29, 0x28d6b, 0x28c25, 0x28c27)) { r.flags |= CF; return; }
  if (m.b(0xa311) != 2 && loadTo(m, r, 0x28e43, 0x28dbf, 0x28c2b, 0x28c2d)) { r.flags &= ~static_cast<u32>(CF); return; }
  r.flags &= ~static_cast<u32>(CF);
}

// 28c45: two lists of 0xff bytes at 283be and 284bd made 1, the block at a11b (0x31380 bytes) made 0, the lights' file loaded (selector at 28c19, size at 28c1b) and the others (28d64).
void lightsStart(Space& m, Regs& r) {
  for (u32 i = 0; i < 0xff; i++) { m.setB(0x283be + i, 1); m.setB(0x284bd + i, 1); }
  const u32 block = m.base(m.w(0xa11b)) - kImageBase;
  for (u32 i = 0; i < 0x31380; i++) m.setB(block + i, 0);
  if (loadTo(m, r, 0x28ce1, 0x28c81, 0x28c19, 0x28c1b)) { r.flags |= CF; return; }
  m.setD(0x28c15, 0);
  Regs c = r;
  m.call(0x28d64, c);
  r.flags = (r.flags & ~static_cast<u32>(CF)) | (c.flags & CF);
}

// b0e3: the two figures the table's program keeps at +0xac and +0xb0 (pointers to words) set to the smaller of what the table's row at b14e holds and the one the byte at a0
// picks from b13e; the carry if that byte is 4 or more.
void figuresSet(Space& m, Regs& r) {
  const u32 row = (m.b(0xa311) - 1u) & 0xff;
  u32 esi = m.d(0xb14e + row * 8), edi = m.d(0xb152 + row * 8);
  const u32 pick = m.b(0xa0);
  if (pick >= 4) { r.flags |= CF; return; }
  const u32 eax = m.d(0xb13e + pick * 4);
  if (eax < esi) esi = eax;
  if (eax < edi) edi = eax;
  const u32 table = m.d(0xa11d);
  if (esi) m.setW(m.d(table + 0xac) + 2, static_cast<u16>(esi));
  if (edi) m.setW(m.d(table + 0xb0) + 2, static_cast<u16>(edi));
  r.flags &= ~static_cast<u32>(CF);
}

// 1634f: the record's frame: its +6 and +0x1a summed (or +6 less +0x1a twice if +0xa is set, so +6 less +0x1a), brought into 0 to 0x77.
u32 frameOf(Space& m, u32 rec) {
  u32 cx = m.w(rec + 6);
  cx = (cx + m.w(rec + 0x1a)) & 0xffff;
  if (m.w(rec + 0xa) != 0) cx = (cx - m.w(rec + 0x1a) - m.w(rec + 0x1a)) & 0xffff;
  if (!(static_cast<i16>(cx) < 0x78)) cx = (cx - 0x78) & 0xffff;
  if (static_cast<i16>(cx) < 0) cx = (cx + 0x78) & 0xffff;
  return cx;
}

// Where a flipper record's picture is on the card and how many rows it has (153b7, 1536e, 1549e): the frame's figures at 14e4e (four bytes a frame: how far
// left and up of the record's place the picture starts, and its rows), the row times 0x54 and the column over 4, and the rows two more than the table says.
struct FlipperSpot { u32 frame, rows, offset, low; };
FlipperSpot spotOf(Space& m, u32 rec) {
  FlipperSpot s;
  s.frame = frameOf(m, rec);
  s.rows = m.b(0x14e50 + s.frame * 4) + 2;
  const u32 ax = (m.w(rec + 2) - m.b(0x14e4e + s.frame * 4)) & 0xffff;
  const u32 y = m.w(rec + 4) - m.b(0x14e4f + s.frame * 4);
  s.low = ax >> 2;
  s.offset = y * 0x54 + s.low;
  return s;
}

// 150b0: for each of the four flipper records (from the world's +0x28fe, 0x1f7 bytes each, none if the byte is 3) the table of the places its picture takes in
// each frame from the record's own to its last (the frame's rectangle, four words: at +0xf2 on, or at +0x1ea on the other way), the sum of the frames' rows, and
// two blocks of that many times 0x40 bytes (the picture's and the mask's; the second's place is kept at +0x28 and its size at +0x2c, the first's selector at +0x1f2).
void flipperBlocks(Space& m, Regs& r) {
  u32 rec = m.d(m.d(0x14) + 0x28fe);
  for (u32 n = 0; n < 4; n++, rec += 0x1f7) {
    if (m.b(rec) == 3) continue;
    u32 dx = m.w(rec + 6);
    u32 edi = rec + 0xf2;
    i32 step = 1;
    u32 sum = 0;
    if (m.w(rec + 0xa) != 0) { edi = rec + 0x1ea; step = -1; }
    for (;;) {
      sum = (sum + m.b(0x14e50 + dx * 4)) & 0xffff;
      u32 ax = m.w(rec + 2), bx = m.w(rec + 4);
      ax = (ax - m.b(0x14e4e + dx * 4) - 0x10) & 0xffff;
      bx = (bx - m.b(0x14e4f + dx * 4)) & 0xffff;
      u32 cx = bx;
      bx = (bx - 0x10) & 0xffff;
      cx = (cx + m.b(0x14e50 + dx * 4)) & 0xffff;
      m.setW(edi, static_cast<u16>(ax));
      m.setW(edi + 2, static_cast<u16>(bx));
      m.setW(edi + 4, m.w(rec + 0xf0));
      m.setW(edi + 6, static_cast<u16>(cx));
      edi += static_cast<u32>(step) * 8;
      if (dx == m.w(rec + 8)) break;
      dx = (dx + static_cast<u32>(step)) & 0xffff;
      if (!(static_cast<i16>(dx) < 0x78)) dx = 0;
      if (static_cast<i16>(dx) < 0) dx = 0x77;
    }
    const u32 frames = sum + 0x32;
    u32 carry;
    u32 sel = blockWithSelector(m, 0x0a, frames * 0x40, 0x15172, &carry);
    m.setW(0x15279, static_cast<u16>(sel));
    u32 list = m.d(0xa121);
    m.setW(list, static_cast<u16>(sel));
    m.setD(0xa121, list + 2);
    m.setW(rec + 0x1f2, static_cast<u16>(sel));
    {
      const u32 at = m.base(static_cast<u16>(sel)) - kImageBase;
      for (u32 i = 0; i < frames * 0x40; i++) m.setB(at + i, 0);
    }
    m.setD(rec + 0x2c, frames * 0x40);
    sel = blockWithSelector(m, 0x0a, frames * 0x40, 0x151e4, &carry);
    m.setW(0x15279, static_cast<u16>(sel));
    list = m.d(0xa121);
    m.setW(list, static_cast<u16>(sel));
    m.setD(0xa121, list + 2);
    const u32 place = m.base(static_cast<u16>(sel)) - m.d(0xa113);
    m.setD(rec + 0x28, place);
    for (u32 i = 0; i < frames * 0x40; i++) m.setB(place + i, 0);
  }
  r.r[Regs::ECX] = 0;
}

// 1527f: each flipper record's frames (from its own to its last) drawn and kept: for each, the card's picture at its place is read into the record's block at
// edi (153b7, planesFromCard), the frame's picture drawn on the card (16399), the card compared with what was read (1549e, changedBlocks: the block keeps what
// differs), the block's copy put back on the card (1536e) and the picture made as a strip in memory (16494). The frame number is kept in the record's +0x1a
// while it is done (and its start of each frame's data in the word at +0x30 + 2 * n).
void flipperFrames(Space& m, Regs& r) {
  u32 rec = m.d(m.d(0x14) + 0x28fe);
  for (u32 n = 0; n < 4; n++, rec += 0x1f7) {
    if (m.b(rec) == 3) continue;
    const u32 saved = m.w(rec + 0x1a);
    m.setW(rec + 0x1a, 0);
    u32 dx = m.w(rec + 6), edi = 0, ebx = 0;
    const i32 step = m.w(rec + 0xa) == 0 ? 1 : -1;
    const u32 blockBase = m.base(m.w(rec + 0x1f2));
    const u32 card = m.base(m.w(0xa117));
    for (;;) {
      m.setW(rec + ebx * 2 + 0x30, static_cast<u16>(edi));
      m.setW(rec + 0x1a, static_cast<u16>(ebx));
      const FlipperSpot sp = spotOf(m, rec);
      Regs c = r;
      c.r[Regs::ESI] = sp.offset;
      c.r[Regs::ECX] = sp.rows;
      c.r[Regs::EDX] = 0x10;
      c.r[Regs::EDI] = edi;
      c.fsBase = blockBase;
      m.call(0x15404, c);
      const u32 after = c.r[Regs::EDI];
      m.setD(0x1527b, after);
      Regs d = r;
      d.r[Regs::ESI] = rec;
      d.r[Regs::EDI] = edi;
      d.esBase = card;
      m.call(0x16399, d);
      Regs e = r;
      e.r[Regs::ESI] = sp.offset;
      e.r[Regs::ECX] = sp.rows;
      e.r[Regs::EDX] = 0x10;
      e.r[Regs::EDI] = edi;
      e.r[Regs::EAX] = sp.low;
      e.fsBase = blockBase;
      m.call(0x154eb, e);
      Regs f = r;
      f.r[Regs::ESI] = sp.offset;
      f.r[Regs::EDI] = sp.offset;
      f.r[Regs::ECX] = sp.rows;
      f.r[Regs::EDX] = 0x10;
      m.call(0x167e4, f);
      Regs g = r;
      g.r[Regs::ESI] = rec;
      g.r[Regs::EBX] = rec;
      m.call(0x16494, g);
      edi = after;
      if (dx == m.w(rec + 8)) break;
      dx = (dx + static_cast<u32>(step)) & 0xffff;
      if (!(static_cast<i16>(dx) < 0x78)) dx = 0;
      if (static_cast<i16>(dx) < 0) dx = 0x77;
      ebx++;
    }
    m.setW(rec + 0x1a, static_cast<u16>(saved));
  }
}

// 15030: the flippers' file loaded (its selector kept at 1502e and in the list at a121), the blocks made and the frames drawn.
void flipperStart(Space& m, Regs& r) {
  Regs s = r;
  s.r[Regs::EAX] = 0;
  s.r[Regs::EDX] = 0x1503a;
  s.r[Regs::ESI] = 0x15032;
  service(m, 0x94, 0x01, s);
  if (s.flags & CF) { r.flags |= CF; return; }
  m.setW(0x1502e, static_cast<u16>(s.r[Regs::EAX]));
  const u32 list = m.d(0xa121);
  m.setW(list, static_cast<u16>(s.r[Regs::EAX]));
  m.setD(0xa121, list + 2);
  Regs c = r;
  m.call(0x150b0, c);
  m.call(0x1527f, c);
  r.flags &= ~static_cast<u32>(CF);
}

// a2c8: the table number (al, 1 to 4, as the digit al + 0x30) put into the file names and the table number bytes; the carry if it is not 1 to 4.
void tableNumber(Space& m, Regs& r) {
  const u32 al = (r.r[Regs::EAX] + 0x30) & 0xff;
  r.r[Regs::EAX] = (r.r[Regs::EAX] & ~0xffu) | al;
  if (al < 0x31 || al > 0x34) { r.flags |= CF; return; }
  for (u32 at : {0xbbadu, 0x98ddu, 0x98f1u, 0x27927u, 0x28ce9u, 0x28e31u, 0x28e4bu, 0xb1a3u}) m.setB(at, static_cast<u8>(al));
  m.setW(0xcc22, static_cast<u16>(al - 0x31));
  m.setB(0xa311, static_cast<u8>(al - 0x30));
  r.r[Regs::EAX] = (al - 0x30) | ((al - 0x31) & 0) ;
  r.flags &= ~static_cast<u32>(CF);
}

// a624: the table of 0x258 words at the world's +0x21e6: 0, 0x2a, 0x54 ... (the rows' places in the picture, 0x2a bytes a row).
void rowPlaces(Space& m, Regs& r) {
  const u32 at = m.d(0x14) + 0x21e6;
  u32 ax = 0;
  for (u32 i = 0; i < 0x258; i++, ax += 0x2a) m.setW(at + i * 2, static_cast<u16>(ax));
  r.r[Regs::EAX] = ax & 0xffff;
  r.r[Regs::ECX] = 0;
  r.r[Regs::EDI] = at + 0x258 * 2;
  r.flags &= ~static_cast<u32>(CF);
}

// a39c: the program's start once it runs from its own copy of the code: the video memory's selector (a117), the two lists emptied (a121 and a1ed, 0xc8 bytes
// each), the keyboard's interrupt handler taken and put back (a03b), the value the protection's sum comes to (the address 2a976, kept at bade), the world at cb3e and the table number (a2c8). It goes on at a3e5 of the original (the tables, a5eb, and the table's
// start, b048: the sound's start has to run on the machine itself, which gives the timer and the sound card their interrupts).
void mainPart(Space& m, Regs& r) {
  Regs v = r;
  service(m, 0x93, 0x05, v);
  m.setW(0xa117, static_cast<u16>(v.r[Regs::EAX]));
  m.setD(0xa121, 0xa125);
  for (u32 i = 0; i < 0xc8; i++) m.setB(0xa125 + i, 0);
  m.setD(0xa1ed, 0xa1f1);
  for (u32 i = 0; i < 0xc8; i++) m.setB(0xa1f1 + i, 0);
  {
  Regs h = r;
  h.r[Regs::EBX] = 1;
  h.r[Regs::EAX] = 0;
  service(m, 0x93, 0x03, h);
  m.setD(0xa017, h.r[Regs::EDX]);
  m.setW(0xa01b, static_cast<u16>(h.esSel));
  Regs k = r;
  k.r[Regs::EBX] = 1;
  k.r[Regs::EDX] = 0xa076;
  k.r[Regs::EAX] = 0;
  k.esSel = m.segmentSelector(1);
  service(m, 0x93, 0x04, k);
  m.setB(0xa2c7, 0xff);
  }
  // (the protection: the dword at the extender's own memory less the sum of the program's bytes from 698a to 7abc is the address of the start of a game, 2a976,
  // that the program later jumps to by it)
  const u32 edi = 0x2a976;
  m.setD(0xbade, edi);
  m.setD(0x14, 0xcb3e);
  Regs t = r;
  t.r[Regs::EAX] = m.b(0xa322);
  m.call(0xa2c8, t);
  if (t.flags & CF) throw std::runtime_error("illusions: the table number is not 1 to 4");
  r.flags &= ~static_cast<u32>(CF);
}

// The card's CRT controller (ports 3d4 and 3d5): a register set to a value.
void crtc(Space& m, u32 index, u32 value) {
  m.portOut(0x3d4, index);
  m.portOut(0x3d5, value);
}

// 92fa: the card's palette written from the 0x300 bytes at es:esi (six bits each).
void paletteFromEs(Space& m, Regs& r) {
  m.portOut(0x3c8, 0);
  u32 esi = r.esi();
  for (u32 i = 0; i < 0x300; i++) m.portOut(0x3c9, m.lb(r.esBase + esi++) >> 2);
  r.esi() = esi;
  r.ecx() = 0;
  r.edx() = lo16(r.edx(), 0x3c9);
  r.eax() = (r.eax() & ~0xffu) | (m.lb(r.esBase + esi - 1) >> 2);
}

// 3d39f: the video mode 13h, then the card made into a mode with four planes: the registers' lock off (crtc 11), the sequencer's memory mode (4) without the
// chain bit and odd/even, the crtc's underline (14) without double words and its mode control (17) at e3.
void modeX(Space& m) {
  Regs v;
  v.r[Regs::EAX] = 0x13;
  m.interrupt(0x10, v);
  crtc(m, 0x11, 0);
  m.portOut(0x3c4, 4);
  m.portOut(0x3c5, m.portIn(0x3c5) & 0xf6);
  m.portOut(0x3d4, 0x14);
  m.portOut(0x3d5, m.portIn(0x3d5) & 0xbf);
  crtc(m, 0x17, 0xe3);
}

// 3d3d4: the timing registers of the mode (the ten words at 3d40b: a crtc index and what is put in it, the lock of 11 lifted first) and the clock selected in the
// miscellaneous output register (3c2 made as it is read from 3cc with the two top bits).
void timing(Space& m) {
  m.portOut(0x3d4, 0x11);
  m.portOut(0x3d5, m.portIn(0x3d5) & 0x7f);
  static const u16 words[10] = {0x0d06, 0x3e07, 0xc009, 0xea10, 0x0c11, 0xdf12, 0x0014, 0xea15, 0x0616, 0xe317};
  for (u16 w : words) crtc(m, w & 0xff, w >> 8);
  m.portOut(0x3c2, m.portIn(0x3cc) | 0xc0);
}

// 9444: the 400-line mode's registers: the sequencer's memory mode 6 and map mask f, the clock (3c2 a7), and the whole crtc.
void lines400(Space& m) {
  m.portOut(0x3c4, 4);
  m.portOut(0x3c5, 6);
  m.portOut(0x3c4, 2);
  m.portOut(0x3c5, 0xf);
  m.portOut(0x3c2, 0xa7);
  m.portOut(0x3d4, 0x11);
  const u32 lock = m.portIn(0x3d5) & 7;
  m.portOut(0x3d4, 0x11);
  m.portOut(0x3d5, lock);
  static const u8 regs[][2] = {{0, 0x6b}, {1, 0x59}, {2, 0x5a}, {3, 0x8e}, {4, 0x5c}, {5, 0x88}, {6, 0xbf}, {7, 0x1f}, {9, 0x40}, {0x10, 0x83},
                               {0x12, 0x5d}, {0x13, 0x2a}, {0x14, 0xf}, {0x15, 0x63}, {0x16, 0xba}, {0x17, 0xe3}};
  for (const auto& e : regs) crtc(m, e[0], e[1]);
  m.portOut(0x3d4, 1);
  m.portOut(0x3d5, 0x53);
  crtc(m, 0x11, 0xa5);
}

// 3d320: the number of lines (cx) set in the crtc: 18 (its low eight bits less one), and its ninth and tenth bits in 7 and 9.
void linesSet(Space& m, u32 cx) {
  m.portOut(0x3d4, 0x11);
  m.portOut(0x3d5, m.portIn(0x3d5) & 0x7f);
  const u32 ch = cx >> 8 & 0xff, cl = cx & 0xff;
  crtc(m, 0x18, (cl - 1) & 0xff);
  m.portOut(0x3d4, 7);
  const u32 seven = (m.portIn(0x3d5) & 0xef) | ((ch & 1) << 4);
  crtc(m, 7, seven);
  const u32 ah = (ch & 2) << 5;
  m.portOut(0x3d4, 9);
  const u32 nine = (m.portIn(0x3d5) & 0xbf) | ah;
  crtc(m, 9, nine);
}

// 9743: the screen of the first kind of card: its mode, 400 lines (0x13e) and the figures the program keeps of it (d890, d892, 9b8e, b922, cb8e).
void cardMode(Space& m, Regs& r) {
  m.setB(0x911e, 0);
  modeX(m);
  timing(m);
  lines400(m);
  crtc(m, 0x13, 0x2a);
  linesSet(m, 0x13e);
  m.setW(0xd890, 0x7f);
  m.setW(0xd892, 0x11a);
  m.setD(0x9b8e, 0xe898);
  m.setD(0xb922, 2);
  m.setW(0xcb8e, 0x46);
  (void)r;
}

// a654: the table's palette faded in: the overlay rows (27d0a), twelve bytes from ba83 put at the third palette's end (fc * 3 into the palette at f434), then 32
// steps (the count in cl, 0x20 down to 1) of the blend (a704) of the palette at f434 with the one at aa2b, a wait for the retrace and the blend put on the card (b02b).
void fadeIn(Space& m, Regs& r) {
  Regs c = r;
  m.call(0x27d0a, c);
  const u32 at = 0xfc * 3 + m.d(0xf434);
  for (u32 i = 0; i < 12; i++) m.setB(at + i, m.b(0xba83 + i));
  for (u32 cl = 0x20; cl >= 1; cl--) {
    Regs b = r;
    b.r[Regs::ECX] = cl;
    b.r[Regs::ESI] = m.d(0xf434);
    b.r[Regs::EDI] = 0xaa2b;
    m.call(0xa704, b);
    Regs w = b;
    m.call(0x3d372, w);
    Regs o = w;
    m.call(0xb02b, o);
    c = o;
  }
  r = c;
  r.r[Regs::ECX] = 0;
}

// 30114: the view's position eased to its target (the table's +0xd54): the word at +0x9a goes one less while the byte at +0x98 is clear (and the byte is cleared
// when it would go below nothing), one more while it is set (and the byte set when it reaches the target); +0xd58 follows it; the scan-line of the split (bad2) is
// made from it, and the first of the two scratch words (0x20) and the second's low word (0x24).
void viewEase(Space& m, Regs& r) {
  const u32 W = m.d(0x14);
  u32 edi = (m.d(0x20) & 0xffff0000u) | m.w(W + 0x9a);
  m.setD(0x20, edi);
  u32 esi = 0;
  if (m.b(W + 0x98) != 0) {
    const u32 v = (edi - 1) & 0xffff;
    edi = (edi & 0xffff0000u) | v;
    m.setD(0x20, edi);
    if (v & 0x8000) {  // (the decrement went below nothing: the sign)
      m.setD(0x20, 0);
      m.setB(W + 0x98, 0);
      edi = 0;
    }
    edi = m.d(0x20);
    if (static_cast<u16>(edi) >= m.w(W + 0xd54)) { edi = (edi & 0xffff0000u) | m.w(W + 0xd54); m.setD(0x20, edi); }
    esi = W;
  } else {
    esi = m.d(0x20);
    esi = (esi & 0xffff0000u) | ((esi + 1) & 0xffff);
    m.setD(0x20, esi);
    const u32 edi2 = W;
    if (static_cast<u16>(esi) >= m.w(edi2 + 0xd54)) {
      esi = (esi & 0xffff0000u) | m.w(edi2 + 0xd54);
      m.setD(0x20, esi);
      m.setB(edi2 + 0x98, 0xff);
    }
  }
  esi = m.d(0x20);
  m.setW(W + 0x9a, static_cast<u16>(esi));
  m.setW(W + 0xd58, static_cast<u16>(esi));
  // 302c7
  edi = m.d(0x20);
  edi = (edi & 0xffff0000u) | ((edi + m.w(W + 0xd4c)) & 0xffff);
  m.setD(0x20, edi);
  u32 ebp = (m.d(0x24) & 0xffff0000u) | m.w(W + 0xd4a);
  m.setD(0x24, ebp);
  // 29813
  const u32 bx = (m.d(0x20) * 0x54 + 0x1500) & 0xffff;
  m.setW(0xbad2, static_cast<u16>(bx));
  r.r[Regs::ESI] = W;
  r.r[Regs::EDI] = edi;
  r.r[Regs::EBP] = ebp;
  r.r[Regs::EBX] = (m.d(0x20) & 0xffff0000u) | bx;
}

// 9311: the card's start address (the crtc's registers c and d) made from the page word at a2b9: a2b9 * 0x54 + 0x1500.
void startAddress(Space& m, Regs& r) {
  const u32 bx = (m.w(0xa2b9) * 0x54 + 0x1500) & 0xffff;
  crtc(m, 0xc, bx >> 8);
  crtc(m, 0xd, bx & 0xff);
  r.r[Regs::EBX] = (r.r[Regs::EBX] & 0xffff0000u) | bx;
  r.r[Regs::EDX] = (r.r[Regs::EDX] & 0xffff0000u) | 0x3d4;
  r.r[Regs::EAX] = (r.r[Regs::EAX] & 0xffff0000u) | ((bx & 0xff) << 8) | 0xd;
}

// b3e4: b366 with the carry clear.
void tableSettingsClear(Space& m, Regs& r) {
  m.call(0xb366, r);
  r.flags &= ~static_cast<u32>(CF);
}

// b22d: the table's program loaded and started. The table's file name ("source\tNNN.bpc", the digits at bbab) is made, the decimal work at 30368 done, the
// program loaded (b3f5) and its figures set (b2e0); then the table's own start (the routine whose address is at +0x9c of the program) is run.
void tableLoad(Space& m, Regs& r) {
  m.setB(0xd83a, 0);
  const u32 edx = (m.w(0xcc22) + 1u) & 0xffff;
  m.setB(0xbbab, 0x30);
  m.setB(0xbbac, 0x30);
  m.setB(0xbbad, 0x30);
  m.setB(0xbbaf, 0x62);
  m.setB(0xbbb0, 0x70);
  m.setB(0xbbb1, 0x63);
  m.setD(0, 0xbbae);
  m.setD(0x20, edx);
  Regs c;
  c.r[Regs::EAX] = 0xbbae;
  c.r[Regs::EDX] = edx;
  c.r[Regs::EBX] = r.r[Regs::EBX];
  c.r[Regs::ECX] = r.r[Regs::ECX];
  c.r[Regs::ESI] = r.r[Regs::ESI];
  c.r[Regs::EDI] = r.r[Regs::EDI];
  c.r[Regs::EBP] = r.r[Regs::EBP];
  c.flags = r.flags;
  m.call(0x30368, c);
  m.call(0xb3f5, c);
  if (c.flags & CF) { r.flags |= CF; return; }
  m.call(0xb2e0, c);
  m.setW(0xd870, 1);
  m.setB(0xdbf5, 0);
  const u32 start = m.d(m.d(0xa11d) + 0x9c);
  Regs t = c;
  m.call(start, t);
  Regs w = t;
  m.call(0xb3e4, w);
  r.flags &= ~static_cast<u32>(CF);
}

}  // namespace

void addBootRoutines(std::vector<Routine>& into) {
  into.push_back({0x27259, "clearBlock", clearBlock, 0x91, 0, 1400, false});
  into.push_back({0x27cec, "fillBlock", fillBlock, 0x91, 0, 1400, false});
  into.push_back({0x2fba8, "clearAndFill", clearAndFill, 0x91, 0, 2800, false});
  into.push_back({0x271bc, "blocksA", blocksA, kCarryOut, 0, 1500, false});
  into.push_back({0x27976, "blocksB", blocksB, kCarryOut, 0, 1500, false});
  into.push_back({0x278d8, "fileAt2791f", fileAt2791f, kCarryOut, 0, 400, false});
  into.push_back({0x26ee0, "fontFiles", fontFiles, kCarryOut, 0, 400, false});
  into.push_back({0x270ad, "fontExpand", fontExpand, 0xe9 | kCarryOut, 0, 33000, false});
  into.push_back({0x27491, "fontsMade", fontsMade, kCarryOut, 0, 170000, false});
  into.push_back({0x26ed3, "fonts", fonts, kCarryOut, 0, 170000, false});
  into.push_back({0x2833e, "memoryStart", memoryStart, kCarryOut, 0, 167090, false});
  into.push_back({0x2c414, "objectAreas", objectAreas, 0xe0, 0, 32, false});
  into.push_back({0xb797, "objectsSetup", objectsSetup, kCarryOut, 0, 1546, false, true});
  into.push_back({0x28d64, "maskFiles", maskFiles, kCarryOut, 0, 300, false});
  into.push_back({0x28c45, "lightsStart", lightsStart, kCarryOut, 0, 95, false});
  into.push_back({0xb0e3, "figuresSet", figuresSet, kCarryOut, 0, 23, false});
  into.push_back({0x9311, "startAddress", startAddress, 0x0d, 0, 40, true});
  into.push_back({0xa654, "fadeIn", fadeIn, 0x89, 0, 55000, true});
  into.push_back({0x30114, "viewEase", viewEase, 0xe8, 0, 120, false});
  into.push_back({0x92fa, "paletteFromEs", paletteFromEs, 0x47, 0, 3080, false});
  into.push_back({0x9743, "cardMode", cardMode, 0, 0, 318, false});
  into.push_back({0xb3e4, "tableSettingsClear", tableSettingsClear, 0xc5 | kCarryOut, 0, 80, false});
  into.push_back({0x9ab9, "soundSkip", [](Space&, Regs& r) { r.flags &= ~static_cast<u32>(CF); }, kCarryOut, 0, 20, false});
  into.push_back({0xa2c8, "tableNumber", tableNumber, 0x01 | kCarryOut, 0, 20, false});
  into.push_back({0xa624, "rowPlaces", rowPlaces, 0x81 | kCarryOut, 0, 1814, false});
  into.push_back({0xa39c, "mainPart", mainPart, kCarryOut, 0, 13300, false, true, 0xa3e5});
  into.push_back({0x15030, "flipperStart", flipperStart, kCarryOut, 0, 6402291, true, true});
  into.push_back({0x150b0, "flipperBlocks", flipperBlocks, 0x02, 0, 1801, false});
  into.push_back({0x1527f, "flipperFrames", flipperFrames, 0, 0, 200, true, true});
  into.push_back({0x911f, "screenStart", screenStart, 0, 0, 300, true, true});
  into.push_back({0xba9b, "lastColours", lastColours, 0x47, 0, 55, true});
  into.push_back({0xb048, "tableStart", tableStart, kCarryOut, 0, 300, true, true});
  into.push_back({0xb1d0, "modesFile", modesFile, 0x01 | kCarryOut, 0, 400, false});
  into.push_back({0xb2e0, "tableFigures", tableFigures, 0x09 | kCarryOut, 0, 60, false});
  into.push_back({0xb366, "tableSettings", tableSettings, 0xc5, 0, 70, false});
  into.push_back({0xb3f5, "tableProgram", tableProgram, 0xcb | kCarryOut, 0, 93380, false, true});
  into.push_back({0xb22d, "tableLoad", tableLoad, kCarryOut, 0, 93500, false, true});
}

}  // namespace encore::illusions
