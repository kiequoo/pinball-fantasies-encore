// Pinball Illusions: the program's start-up, written again in C++ (docs/illusions.md, "Getting to a start-up with no machine"). It is done from the top
// down: a routine here does what the original's does and calls what is below it through `Space::call` (the original's routine, on the machine, until it is
// ours too), so each step can be checked against the original on its own. The extender's services (memory, files of the library) are `Space::interrupt`.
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
  r.r[Regs::EAX] = (r.r[Regs::EAX] & ~0xffffu) | (m.b(0xcc22) * 0x32 & 0xff00u) | (al >> 1);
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
  into.push_back({0xb1d0, "modesFile", modesFile, 0x01 | kCarryOut, 0, 400, false});
  into.push_back({0xb2e0, "tableFigures", tableFigures, 0x09 | kCarryOut, 0, 60, false});
  into.push_back({0xb366, "tableSettings", tableSettings, 0xc5, 0, 70, false});
  into.push_back({0xb3f5, "tableProgram", tableProgram, 0xcb | kCarryOut, 0, 93380, false, true});
  into.push_back({0xb22d, "tableLoad", tableLoad, kCarryOut, 0, 93500, false, true});
}

}  // namespace encore::illusions
