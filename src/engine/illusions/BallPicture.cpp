// Pinball Illusions: the ball's picture, written again in C++ (docs/illusions.md). The shapes are the program's own code, pixel by pixel; PixelCode
// runs it. What is ours is what surrounds it: where the ball is, which shape (the byte at a311 picks one of four), and what is kept of what it covers.
#include <stdexcept>

#include "engine/illusions/PixelCode.h"
#include "engine/illusions/Routines.h"

namespace encore::illusions {
namespace {

constexpr u32 kDataSel = 0xa10b, kVideoSel = 0xa117, kSavedSel = 0xa119, kCoverSel = 0xa11b, kShape = 0xa311;
constexpr u32 kDrawTable = 0x26957, kEraseTable = 0x26967, kFillTable = 0x268fe;

u32 segBase(Space& m, u32 selectorAt) { return m.base(static_cast<u16>(m.w(selectorAt))); }

// 2600d: a pattern of bytes put into the picture the ds names, round the place edi (a byte offset in the picture; the low two bits choose the
// variant, the rest is where): the fill of the cover picture, with eax as the value.
void fillPattern(Space& m, PixelRegs& p) {
  u32 edi = p.r[7];
  const u32 variant = edi & 3;
  p.r[6] = edi;
  p.r[7] = edi >> 2;
  runPixelCode(m, m.d(kFillTable + variant * 4), p);
}

// 2690e: the ball is drawn in the video memory at its place (+0x12, +0x14 of the object at [0x10]); the place the picture took is kept (+0x6e, +0x70).
void ballDraw(Space& m, Regs& r) {
  const u32 obj = m.d(0x10);
  m.ballDrawn[obj] = {static_cast<i16>(m.w(obj + 0x12)), static_cast<i16>(m.w(obj + 0x14))};
  PixelRegs p;
  p.r[0] = obj;
  p.r[2] = m.w(obj + 0x12);
  p.r[6] = m.w(obj + 0x14);
  p.r[7] = 0x1500;
  p.gs = segBase(m, kDataSel);
  p.r[5] = m.d(obj + 0x58);
  p.fs = p.gs;  // (the program's own data, which the shapes keep their scratch bytes in)
  const u32 pick = static_cast<u8>(m.b(kShape) - 1);
  p.ds = segBase(m, kVideoSel);
  runPixelCode(m, m.d(kDrawTable + pick * 4), p);
  m.setW(obj + 0x6e, static_cast<u16>(p.r[2]));
  m.setW(obj + 0x70, static_cast<u16>(p.r[6]));
  r.eax() = obj;
  r.edx() = p.r[2]; r.esi() = p.r[6]; r.edi() = p.r[7]; r.ebp() = p.r[5]; r.ebx() = p.r[3]; r.ecx() = p.r[1];
}

// 26977: the ball's old picture is put back from the saved one (the shape's erase code), if one was drawn (+0x70).
void ballErase(Space& m, Regs& r) {
  const u32 obj = m.d(0x10);
  PixelRegs p;
  p.r[0] = obj;
  p.r[1] = m.w(obj + 0x6e);
  p.r[7] = m.w(obj + 0x70);
  r.eax() = obj;
  r.ecx() = p.r[1];
  r.edi() = p.r[7];
  if ((p.r[7] & 0xffff) == 0) { r.flags = (r.flags & ~0x8c5u) | ZF | PF; return; }
  p.es = segBase(m, kVideoSel);
  p.gs = segBase(m, kSavedSel);
  p.fs = segBase(m, kDataSel);
  p.ds = p.fs;
  const u32 pick = static_cast<u8>(m.b(kShape) - 1);
  runPixelCode(m, m.d(kEraseTable + pick * 4), p);
  r.eax() = p.r[0]; r.ecx() = p.r[1]; r.edx() = p.r[2]; r.ebx() = p.r[3]; r.esi() = p.r[6]; r.edi() = p.r[7]; r.ebp() = p.r[5];
}

// 269b0: the cover picture (what hides the ball) is cleared where the ball was (+0x72).
void ballCoverClear(Space& m, Regs& r) {
  const u32 obj = m.d(0x10);
  PixelRegs p;
  p.gs = segBase(m, kDataSel);
  p.es = segBase(m, kVideoSel);
  p.r[7] = m.d(obj + 0x72);
  p.r[3] = obj;
  p.ds = segBase(m, kCoverSel);
  p.r[0] = 0;
  fillPattern(m, p);
  r.ebx() = obj;
  r.eax() = p.r[0]; r.ecx() = p.r[1]; r.edx() = p.r[2]; r.esi() = p.r[6]; r.edi() = p.r[7]; r.ebp() = p.r[5];
}

// 269d7: the place of the ball in the cover picture (row +0x14 of 0x150 bytes, column +0x12) is kept (+0x72) and marked there (0x80 bytes).
void ballCoverMark(Space& m, Regs& r) {
  const u32 obj = m.d(0x10);
  const u32 gs = segBase(m, kDataSel);
  u32 edi = static_cast<u32>(m.w(obj + 0x14)) * 0x150 + m.w(obj + 0x12);
  m.setD(obj + 0x72, edi);
  PixelRegs p;
  p.gs = gs;
  p.ds = segBase(m, kCoverSel);
  p.r[0] = 0x80808080u;
  p.r[3] = obj;
  p.r[7] = edi;
  fillPattern(m, p);
  r.ebx() = obj;
  r.eax() = p.r[0]; r.ecx() = p.r[1]; r.edx() = p.r[2]; r.esi() = p.r[6]; r.edi() = p.r[7]; r.ebp() = p.r[5];
}

// 14dd6: the ball is taken out of the picture (26977, then 269b0); 14de2: every ball on the list (+0x1046, the count at +0xd32).
void ballTakeOut(Space& m, Regs& r) {
  ballErase(m, r);
  ballCoverClear(m, r);
}

void ballsTakeOut(Space& m, Regs& r) {
  const u32 W = m.d(0x14);
  u32 list = W + 0x1046;
  m.setD(8, list);
  u32 count = m.w(W + 0xd32);
  m.setD(0x3c, (m.d(0x3c) & 0xffff0000u) | count);
  if (count == 0) return;
  m.setD(W + 0xd5a, 0);
  while (count != 0) {
    const u32 obj = m.d(list);
    list += 4;
    m.setD(8, list);
    m.setD(0x10, obj);
    ballTakeOut(m, r);
    count = (count - 1) & 0xffff;
    m.setD(0x3c, (m.d(0x3c) & 0xffff0000u) | count);
  }
}

}  // namespace

void addBallPictureRoutines(std::vector<Routine>& into) {
  into.push_back({0x2690e, "ballDraw", ballDraw, 0, 0, 700, true});
  into.push_back({0x26977, "ballErase", ballErase, 0, 0, 300, true});
  into.push_back({0x269b0, "ballCoverClear", ballCoverClear, 0, 0, 100, true});
  into.push_back({0x269d7, "ballCoverMark", ballCoverMark, 0, 0, 108, true});
  into.push_back({0x14dd6, "ballTakeOut", ballTakeOut, 0, 0, 636, true});
  into.push_back({0x14de2, "ballsTakeOut", ballsTakeOut, 0, 0, 657, true});
}

}  // namespace encore::illusions
