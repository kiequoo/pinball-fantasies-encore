#pragma once
// Packed decimal as the 386 does it: `adc` then `daa`, byte by byte, with the flags they leave (the callers read the carry).
#include "engine/illusions/Space.h"

namespace encore::illusions {

struct Decimal {
  u32 f;
  static constexpr u32 CF_ = CF;
  static constexpr u32 kAll = CF | PF | AF | ZF | SF | OF;
  void szp(u32 res) {
    f &= ~(PF | ZF | SF);
    if (res == 0) f |= ZF;
    if (res & 0x80) f |= SF;
    int ones = 0;
    for (int i = 0; i < 8; i++) ones += res >> i & 1;
    if (!(ones & 1)) f |= PF;
  }
  u8 adc(u8 a, u8 b) {
    const u32 cin = f & CF;
    const u32 sum = u32{a} + b + cin;
    const u8 res = static_cast<u8>(sum);
    f &= ~(CF | AF | OF);
    if (sum > 0xff) f |= CF;
    if (((a & 15) + (b & 15) + cin) > 15) f |= AF;
    if ((a ^ res) & (b ^ res) & 0x80) f |= OF;
    szp(res);
    return res;
  }
  u8 daa(u8 al) {
    const u8 old = al;
    const bool oc = f & CF;
    if ((al & 15) > 9 || (f & AF)) { al = static_cast<u8>(al + 6); f |= AF; } else f &= ~AF;
    if (old > 0x99 || oc) { al = static_cast<u8>(al + 0x60); f |= CF; } else f &= ~CF;
    szp(al);
    return al;
  }
  u8 sbb(u8 a, u8 b) {
    const u32 cin = f & CF;
    const u8 res = static_cast<u8>(a - b - cin);
    f &= ~(CF | AF | OF);
    if (a < u32{b} + cin) f |= CF;
    if ((a & 15) < (b & 15) + cin) f |= AF;
    if ((a ^ b) & (a ^ res) & 0x80) f |= OF;
    szp(res);
    return res;
  }
  u8 das(u8 al) {
    const u8 old = al;
    const bool oc = f & CF;
    f &= ~CF;
    if ((al & 15) > 9 || (f & AF)) { al = static_cast<u8>(al - 6); if (oc || old < 6) f |= CF; f |= AF; } else f &= ~AF;
    if (old > 0x99 || oc) { al = static_cast<u8>(al - 0x60); f |= CF; }
    szp(al);
    return al;
  }
};

inline void subPoints(Space& m, Decimal& d, u32 from, u32 to) {  // the same with borrows (sbb, das): `to` less `from`
  d.f &= ~CF;
  const u32 s0 = from - 4, d0 = to - 4;
  for (u32 i = 0; i < 4; i++) m.setB(d0 + i, d.das(d.sbb(m.b(d0 + i), m.b(s0 + i))));
  const u32 s1 = from - 8, d1 = to - 8;
  for (u32 i = 0; i < 2; i++) m.setB(d1 + i, d.das(d.sbb(m.b(d1 + i), m.b(s1 + i))));
}

inline void addPoints(Space& m, Decimal& d, u32 from, u32 to) {  // six packed bytes: four below the pointers, then two eight below them
  d.f &= ~CF;  // clc
  const u32 s0 = from - 4, d0 = to - 4;
  for (u32 i = 0; i < 4; i++) m.setB(d0 + i, d.daa(d.adc(m.b(d0 + i), m.b(s0 + i))));
  const u32 s1 = from - 8, d1 = to - 8;
  for (u32 i = 0; i < 2; i++) m.setB(d1 + i, d.daa(d.adc(m.b(d1 + i), m.b(s1 + i))));
}

}  // namespace encore::illusions
