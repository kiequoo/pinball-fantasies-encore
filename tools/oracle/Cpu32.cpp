#include "Cpu32.h"

#include <bit>
#include <cstdio>
#include <cstring>

// (the code mixes sizes the way the processor does, so the conversions are meant)
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wconversion"
#endif

namespace oracle32 {

namespace {
constexpr u32 maskOf(int size) { return size == 1 ? 0xffu : size == 2 ? 0xffffu : 0xffffffffu; }
constexpr u32 signOf(int size) { return size == 1 ? 0x80u : size == 2 ? 0x8000u : 0x80000000u; }
constexpr int bitsOf(int size) { return size * 8; }
i32 sx(u32 v, int size) { return size == 1 ? static_cast<i8>(v) : size == 2 ? static_cast<i16>(v) : static_cast<i32>(v); }
bool parity(u8 v) { return !(std::popcount(v) & 1); }
constexpr u16 kSentinelSel = 0xfff8;
constexpr u32 kSentinelEip = 0xfffffff0;
}  // namespace

std::string Cpu32::where() const {
  char b[40];
  std::snprintf(b, sizeof b, "%04x:%08x", startSel_, startEip_);
  return b;
}

std::string Cpu32::history() const {
  std::string out;
  for (int i = 0; i < kHistory; i++) {
    const u64 v = history_[(historyAt_ + i) % kHistory];
    if (!v) continue;
    char b[40];
    std::snprintf(b, sizeof b, "%04x:%08x\n", static_cast<unsigned>(v >> 32), static_cast<unsigned>(v));
    out += b;
  }
  return out;
}

void Cpu32::bad(const char* what, u32 code) {
  char b[160];
  std::snprintf(b, sizeof b, "%s %02x at %s", what, code, where().c_str());
  throw CpuError(b);
}

u16 Cpu32::makeSelector(u32 base, u32 limit, bool big, bool code) {
  Descriptor d;
  d.base = base; d.limit = limit; d.big = big; d.code = code; d.present = true;
  gdt.push_back(d);
  return static_cast<u16>((gdt.size() - 1) << 3);
}

void Cpu32::loadSegment(int segment, u16 selector) {
  const unsigned index = selector >> 3;
  if (index == 0) {
    if (segment == CS || segment == SS) bad("null selector in", segment);
    sel[segment] = selector;
    desc[segment] = Descriptor{};
    return;
  }
  if (selector == kSentinelSel) {
    sel[segment] = selector;
    desc[segment] = Descriptor{0, 0xffffffff, true, true, true};
    return;
  }
  if (index >= gdt.size() || !gdt[index].present) bad("bad selector", selector);
  sel[segment] = selector;
  desc[segment] = gdt[index];
}

void Cpu32::setSelector(int segment, u16 selector) { loadSegment(segment, selector); }

u32 Cpu32::linear(int segment, u32 off, int size) {
  const Descriptor& d = desc[segment];
  if (!d.present) bad("segment not loaded", segment);
  if (static_cast<u64>(off) + size - 1 > d.limit) {
    char b[120];
    std::snprintf(b, sizeof b, "segment limit: %s+%x (limit %x) at %s", segment == CS ? "cs" : segment == SS ? "ss" : segment == DS ? "ds" : segment == ES ? "es" : segment == FS ? "fs" : "gs", off, d.limit, where().c_str());
    throw CpuError(b);
  }
  return d.base + off;
}

void Cpu32::push(u32 v, int size) {
  if (desc[SS].big) { r[ESP] -= size; write(SS, r[ESP], size, v); }
  else { const u16 sp = static_cast<u16>(r[ESP]) - size; r[ESP] = (r[ESP] & 0xffff0000) | sp; write(SS, sp, size, v); }
}

u32 Cpu32::pop(int size) {
  u32 v;
  if (desc[SS].big) { v = read(SS, r[ESP], size); r[ESP] += size; }
  else { const u16 sp = static_cast<u16>(r[ESP]); v = read(SS, sp, size); r[ESP] = (r[ESP] & 0xffff0000) | static_cast<u16>(sp + size); }
  return v;
}

u32 Cpu32::getReg(int n, int size) const {
  if (size == 4) return r[n];
  if (size == 2) return r[n] & 0xffff;
  return n < 4 ? r[n] & 0xff : (r[n - 4] >> 8) & 0xff;
}

void Cpu32::setReg(int n, int size, u32 v) {
  if (size == 4) r[n] = v;
  else if (size == 2) r[n] = (r[n] & 0xffff0000) | (v & 0xffff);
  else if (n < 4) r[n] = (r[n] & 0xffffff00) | (v & 0xff);
  else r[n - 4] = (r[n - 4] & 0xffff00ff) | ((v & 0xff) << 8);
}

Cpu32::Operand Cpu32::modrm(u8 m) {
  Operand o;
  const int mod = m >> 6, rm = m & 7;
  if (mod == 3) { o.isReg = true; o.reg = rm; return o; }
  int defSeg = DS;
  u32 off = 0;
  if (adsz_ == 4) {
    if (rm == 4) {
      const u8 sib = fetch8();
      const int scale = sib >> 6, index = (sib >> 3) & 7, base = sib & 7;
      if (base == 5 && mod == 0) off = fetch32();
      else { off = r[base]; if (base == ESP || base == EBP) defSeg = SS; }
      if (index != 4) off += r[index] << scale;
    } else if (rm == 5 && mod == 0) {
      off = fetch32();
    } else {
      off = r[rm];
      if (rm == EBP) defSeg = SS;
    }
    if (mod == 1) off += static_cast<u32>(static_cast<i32>(static_cast<i8>(fetch8())));
    else if (mod == 2) off += fetch32();
  } else {
    const u16 bx = r[EBX], bp = r[EBP], si = r[ESI], di = r[EDI];
    u16 o16 = 0;
    switch (rm) {
      case 0: o16 = bx + si; break;
      case 1: o16 = bx + di; break;
      case 2: o16 = bp + si; defSeg = SS; break;
      case 3: o16 = bp + di; defSeg = SS; break;
      case 4: o16 = si; break;
      case 5: o16 = di; break;
      case 6: if (mod == 0) o16 = fetch16(); else { o16 = bp; defSeg = SS; } break;
      case 7: o16 = bx; break;
    }
    if (mod == 1) o16 += static_cast<u16>(static_cast<i16>(static_cast<i8>(fetch8())));
    else if (mod == 2) o16 += fetch16();
    off = o16;
  }
  o.seg = segOverride_ >= 0 ? segOverride_ : defSeg;
  o.off = off;
  return o;
}

u32 Cpu32::get(const Operand& o, int size) { return o.isReg ? getReg(o.reg, size) : read(o.seg, o.off, size); }
void Cpu32::set(const Operand& o, int size, u32 v) { if (o.isReg) setReg(o.reg, size, v); else write(o.seg, o.off, size, v); }

void Cpu32::setSzp(u32 v, int size) {
  v &= maskOf(size);
  setFlag(ZF, v == 0);
  setFlag(SF, v & signOf(size));
  setFlag(PF, parity(static_cast<u8>(v)));
}

u32 Cpu32::alu(int op, u32 a, u32 b, int size) {
  const u32 m = maskOf(size), sg = signOf(size);
  a &= m; b &= m;
  u64 res;
  switch (op) {
    case 0: case 2: {  // add, adc
      const u32 c = op == 2 && flag(CF);
      res = u64{a} + b + c;
      setFlag(CF, res >> bitsOf(size) & 1);
      setFlag(OF, ((a ^ res) & (b ^ res) & sg) != 0);
      setFlag(AF, ((a ^ b ^ res) & 0x10) != 0);
      break;
    }
    case 3: case 5: case 7: {  // sbb, sub, cmp
      const u32 c = op == 3 && flag(CF);
      res = u64{a} - b - c;
      setFlag(CF, u64{a} < u64{b} + c);
      setFlag(OF, ((a ^ b) & (a ^ res) & sg) != 0);
      setFlag(AF, ((a ^ b ^ res) & 0x10) != 0);
      break;
    }
    case 1: res = a | b; setFlag(CF, false); setFlag(OF, false); setFlag(AF, false); break;
    case 4: res = a & b; setFlag(CF, false); setFlag(OF, false); setFlag(AF, false); break;
    default: res = a ^ b; setFlag(CF, false); setFlag(OF, false); setFlag(AF, false); break;
  }
  setSzp(static_cast<u32>(res), size);
  return op == 7 ? a : static_cast<u32>(res) & m;
}

u32 Cpu32::shift(int op, u32 v, int count, int size) {
  const int bits = bitsOf(size);
  const u32 m = maskOf(size), sg = signOf(size);
  v &= m;
  count &= 31;
  if (count == 0) return v;
  u32 res = v;
  switch (op) {
    case 0: {  // rol
      const int c = count % bits;
      res = c ? ((v << c) | (v >> (bits - c))) & m : v;
      setFlag(CF, res & 1);
      setFlag(OF, ((res & sg) != 0) != flag(CF));
      return res;
    }
    case 1: {  // ror
      const int c = count % bits;
      res = c ? ((v >> c) | (v << (bits - c))) & m : v;
      setFlag(CF, res & sg);
      setFlag(OF, ((res ^ (res << 1)) & sg) != 0);
      return res;
    }
    case 2: case 3: {  // rcl, rcr
      bool cf = flag(CF);
      for (int i = 0; i < count % (bits + 1); i++) {
        if (op == 2) { const bool out = res & sg; res = ((res << 1) | cf) & m; cf = out; }
        else { const bool out = res & 1; res = (res >> 1) | (cf ? sg : 0); cf = out; }
      }
      setFlag(CF, cf);
      setFlag(OF, op == 2 ? (((res & sg) != 0) != cf) : (((res ^ (res << 1)) & sg) != 0));
      return res & m;
    }
    case 4: case 6: {  // shl
      if (count > bits) { res = 0; setFlag(CF, false); }
      else { setFlag(CF, (static_cast<u64>(v) << count) >> bits & 1); res = static_cast<u32>(static_cast<u64>(v) << count) & m; }
      setFlag(OF, ((res & sg) != 0) != flag(CF));
      break;
    }
    case 5: {  // shr
      if (count > bits) { res = 0; setFlag(CF, false); }
      else { setFlag(CF, (static_cast<u64>(v) >> (count - 1)) & 1); res = count == bits ? 0 : v >> count; }
      setFlag(OF, (v & sg) != 0);
      break;
    }
    default: {  // sar
      const i64 s = sx(v, size);
      const int c = count > bits ? bits : count;
      setFlag(CF, (s >> (c - 1)) & 1);
      res = static_cast<u32>(s >> c) & m;
      setFlag(OF, false);
      break;
    }
  }
  setSzp(res, size);
  setFlag(AF, false);
  return res & m;
}

u32 Cpu32::doubleShift(bool left, u32 dst, u32 src, int count, int size) {
  count &= 31;
  const int bits = bitsOf(size);
  const u32 m = maskOf(size);
  if (count == 0) return dst;
  dst &= m; src &= m;
  u64 cat, res;
  if (left) {
    cat = (u64{dst} << bits) | src;
    res = (cat << count) >> bits & m;
    setFlag(CF, (cat >> (2 * bits - count)) & 1);
  } else {
    cat = (u64{src} << bits) | dst;
    res = (cat >> count) & m;
    setFlag(CF, (cat >> (count - 1)) & 1);
  }
  setFlag(OF, ((res ^ dst) & signOf(size)) != 0);
  setSzp(static_cast<u32>(res), size);
  return static_cast<u32>(res);
}

bool Cpu32::condition(int cc) const {
  bool v = false;
  switch (cc >> 1) {
    case 0: v = flag(OF); break;
    case 1: v = flag(CF); break;
    case 2: v = flag(ZF); break;
    case 3: v = flag(CF) || flag(ZF); break;
    case 4: v = flag(SF); break;
    case 5: v = flag(PF); break;
    case 6: v = flag(SF) != flag(OF); break;
    default: v = flag(ZF) || (flag(SF) != flag(OF)); break;
  }
  return (cc & 1) ? !v : v;
}

void Cpu32::string(u8 op, int size) {
  const int srcSeg = segOverride_ >= 0 ? segOverride_ : DS;
  auto si = [&]() -> u32 { return adsz_ == 4 ? r[ESI] : r[ESI] & 0xffff; };
  auto di = [&]() -> u32 { return adsz_ == 4 ? r[EDI] : r[EDI] & 0xffff; };
  auto addSi = [&](i32 d) { if (adsz_ == 4) r[ESI] += d; else r[ESI] = (r[ESI] & 0xffff0000) | static_cast<u16>(r[ESI] + d); };
  auto addDi = [&](i32 d) { if (adsz_ == 4) r[EDI] += d; else r[EDI] = (r[EDI] & 0xffff0000) | static_cast<u16>(r[EDI] + d); };
  auto count = [&]() -> u32 { return adsz_ == 4 ? r[ECX] : r[ECX] & 0xffff; };
  auto dec = [&]() { if (adsz_ == 4) r[ECX]--; else r[ECX] = (r[ECX] & 0xffff0000) | static_cast<u16>(r[ECX] - 1); };
  const i32 step = flag(DF) ? -size : size;
  auto once = [&]() {
    switch (op & 0xfe) {
      case 0xa4: write(ES, di(), size, read(srcSeg, si(), size)); addSi(step); addDi(step); break;
      case 0xa6: { const u32 a = read(srcSeg, si(), size), b = read(ES, di(), size); alu(7, a, b, size); addSi(step); addDi(step); break; }
      case 0xaa: write(ES, di(), size, getReg(EAX, size)); addDi(step); break;
      case 0xac: setReg(EAX, size, read(srcSeg, si(), size)); addSi(step); break;
      case 0xae: alu(7, getReg(EAX, size), read(ES, di(), size), size); addDi(step); break;
      case 0x6c: write(ES, di(), size, bus_.portIn(static_cast<u16>(r[EDX]), size)); addDi(step); break;
      default: bus_.portOut(static_cast<u16>(r[EDX]), read(srcSeg, si(), size), size); addSi(step); break;  // 6e
    }
  };
  if (!rep_) { once(); return; }
  const bool compares = (op & 0xfe) == 0xa6 || (op & 0xfe) == 0xae;
  while (count() != 0) {
    once();
    dec();
    if (compares && (rep_ == 1) != flag(ZF)) break;
  }
}

void Cpu32::group3(int size, const Operand& o, int sub) {
  const u32 m = maskOf(size);
  switch (sub) {
    case 0: case 1: alu(4, get(o, size), fetchImm(size), size); return;  // test
    case 2: set(o, size, ~get(o, size) & m); return;
    case 3: {  // neg
      const u32 v = get(o, size);
      const u32 res = alu(5, 0, v, size);
      setFlag(CF, v != 0);
      set(o, size, res);
      return;
    }
    case 4: case 5: {  // mul, imul
      const u32 v = get(o, size);
      u64 prod;
      bool overflow;
      if (sub == 4) {
        prod = u64{getReg(EAX, size)} * v;
        overflow = (prod >> bitsOf(size)) != 0;
      } else {
        const i64 p = i64{sx(getReg(EAX, size), size)} * sx(v, size);
        prod = static_cast<u64>(p);
        overflow = p != sx(static_cast<u32>(p), size);
      }
      if (size == 1) setReg(EAX, 2, static_cast<u32>(prod));
      else if (size == 2) { setReg(EAX, 2, static_cast<u32>(prod)); setReg(EDX, 2, static_cast<u32>(prod >> 16)); }
      else { r[EAX] = static_cast<u32>(prod); r[EDX] = static_cast<u32>(prod >> 32); }
      setFlag(CF, overflow);
      setFlag(OF, overflow);
      return;
    }
    default: {  // div, idiv
      const u32 v = get(o, size);
      if (v == 0) bad("divide by zero at", 0);
      u64 dividend = size == 1 ? getReg(EAX, 2) : size == 2 ? (u64{getReg(EDX, 2)} << 16 | getReg(EAX, 2)) : (u64{r[EDX]} << 32 | r[EAX]);
      u64 q, rem;
      if (sub == 6) {
        q = dividend / v; rem = dividend % v;
        if (q > m) bad("divide overflow at", 0);
      } else {
        const int bits2 = bitsOf(size) * 2;
        i64 d = static_cast<i64>(dividend << (64 - bits2)) >> (64 - bits2);
        const i64 dv = sx(v, size);
        const i64 qq = d / dv;
        if (qq != sx(static_cast<u32>(qq), size)) bad("divide overflow at", 0);
        q = static_cast<u64>(qq); rem = static_cast<u64>(d % dv);
      }
      if (size == 1) { setReg(EAX, 1, static_cast<u32>(q)); setReg(4, 1, static_cast<u32>(rem)); }  // al, ah
      else { setReg(EAX, size, static_cast<u32>(q)); setReg(EDX, size, static_cast<u32>(rem)); }
      return;
    }
  }
}

void Cpu32::twoByte() {
  const u8 op = fetch8();
  const int size = opsz_;
  if (op >= 0x80 && op <= 0x8f) {
    const i32 d = size == 4 ? static_cast<i32>(fetch32()) : static_cast<i16>(fetch16());
    if (condition(op & 15)) { eip += d; if (size == 2) eip &= 0xffff; }
    return;
  }
  if (op >= 0x90 && op <= 0x9f) { const Operand o = modrm(fetch8()); set(o, 1, condition(op & 15)); return; }
  if (op >= 0x40 && op <= 0x4f) { const u8 m = fetch8(); const Operand o = modrm(m); const u32 v = get(o, size); if (condition(op & 15)) setReg((m >> 3) & 7, size, v); return; }
  if (op >= 0xc8 && op <= 0xcf) { const u32 v = r[op & 7]; r[op & 7] = (v >> 24) | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | (v << 24); return; }
  switch (op) {
    case 0xa0: pushSeg(FS); return;
    case 0xa1: loadSegment(FS, static_cast<u16>(pop(size))); return;
    case 0xa8: pushSeg(GS); return;
    case 0xa9: loadSegment(GS, static_cast<u16>(pop(size))); return;
    case 0xaf: { const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7;
      const i64 p = i64{sx(getReg(g, size), size)} * sx(get(o, size), size);
      setReg(g, size, static_cast<u32>(p)); const bool ov = p != sx(static_cast<u32>(p), size); setFlag(CF, ov); setFlag(OF, ov); return; }
    case 0xa3: case 0xab: case 0xb3: case 0xbb: case 0xba: {
      const u8 m = fetch8(); Operand o = modrm(m); const int g = (m >> 3) & 7;
      u32 bit; int kind;
      if (op == 0xba) { bit = fetch8(); kind = g - 4; } else { bit = getReg(g, size); kind = op == 0xa3 ? 0 : op == 0xab ? 1 : op == 0xb3 ? 2 : 3; }
      if (!o.isReg && op != 0xba) { const i32 so = sx(bit, size); o.off += (so >> (size == 2 ? 4 : 5)) * size; }
      bit &= bitsOf(size) - 1;
      const u32 v = get(o, size);
      setFlag(CF, (v >> bit) & 1);
      if (kind == 1) set(o, size, v | (1u << bit)); else if (kind == 2) set(o, size, v & ~(1u << bit)); else if (kind == 3) set(o, size, v ^ (1u << bit));
      return; }
    case 0xa4: case 0xa5: case 0xac: case 0xad: {
      const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7;
      const int c = (op & 1) ? r[ECX] & 255 : fetch8();
      set(o, size, doubleShift(op < 0xa8, get(o, size), getReg(g, size), c, size)); return; }
    case 0xb0: case 0xb1: { const int sz = op == 0xb0 ? 1 : size; const u8 m = fetch8(); const Operand o = modrm(m); const u32 d = get(o, sz);
      alu(7, getReg(EAX, sz), d, sz); if (flag(ZF)) set(o, sz, getReg((m >> 3) & 7, sz)); else setReg(EAX, sz, d); return; }
    case 0xc0: case 0xc1: { const int sz = op == 0xc0 ? 1 : size; const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7;
      const u32 d = get(o, sz); const u32 s = getReg(g, sz); const u32 res = alu(0, d, s, sz); setReg(g, sz, d); set(o, sz, res); return; }
    case 0xb6: case 0xb7: case 0xbe: case 0xbf: {
      const u8 m = fetch8(); const Operand o = modrm(m);
      const int from = (op & 1) ? 2 : 1;
      u32 v = get(o, from);
      if (op >= 0xbe) v = static_cast<u32>(sx(v, from));
      setReg((m >> 3) & 7, size, v); return; }
    case 0xbc: case 0xbd: {
      const u8 m = fetch8(); const Operand o = modrm(m); const u32 v = get(o, size) & maskOf(size);
      if (!v) { setFlag(ZF, true); return; }
      setFlag(ZF, false);
      setReg((m >> 3) & 7, size, op == 0xbc ? std::countr_zero(v) : 31 - std::countl_zero(v)); return; }
    case 0xb2: case 0xb4: case 0xb5: {
      const u8 m = fetch8(); const Operand o = modrm(m);
      if (o.isReg) bad("lseg with a register at", op);
      const u32 off = read(o.seg, o.off, size); const u16 s = read16(o.seg, o.off + size);
      loadSegment(op == 0xb2 ? SS : op == 0xb4 ? FS : GS, s); setReg((m >> 3) & 7, size, off); return; }
    case 0x31: { const u64 t = executed * 4; r[EAX] = static_cast<u32>(t); r[EDX] = static_cast<u32>(t >> 32); return; }  // rdtsc
    default: bad("unknown 0f", op);
  }
}

void Cpu32::step() {
  startSel_ = sel[CS];
  startEip_ = eip;
  history_[historyAt_] = u64{startSel_} << 32 | startEip_;
  historyAt_ = (historyAt_ + 1) % kHistory;
  if (trace) {
    trace(startSel_, startEip_);
    if (eip != startEip_ || sel[CS] != startSel_) return;  // (a hook has taken the instruction's place and moved on: what follows is looked at as the next step)
  }
  executed++;
  opsz_ = adsz_ = desc[CS].big ? 4 : 2;
  segOverride_ = -1;
  rep_ = 0;
  u8 op;
  for (;;) {
    op = fetch8();
    if (op == 0x66) opsz_ = desc[CS].big ? 2 : 4;
    else if (op == 0x67) adsz_ = desc[CS].big ? 2 : 4;
    else if (op == 0x26) segOverride_ = ES;
    else if (op == 0x2e) segOverride_ = CS;
    else if (op == 0x36) segOverride_ = SS;
    else if (op == 0x3e) segOverride_ = DS;
    else if (op == 0x64) segOverride_ = FS;
    else if (op == 0x65) segOverride_ = GS;
    else if (op == 0xf3) rep_ = 1;
    else if (op == 0xf2) rep_ = 2;
    else if (op == 0xf0) {}
    else break;
  }
  const int size = opsz_;
  const u32 smask = maskOf(size);
  auto shortJump = [&](bool take) { const i8 d = static_cast<i8>(fetch8()); if (take) { eip += d; if (opsz_ == 2 && !desc[CS].big) eip &= 0xffff; } };

  if (op < 0x40 && (op & 7) < 6) {
    const int a = (op >> 3) & 7;
    switch (op & 7) {
      case 0: { const u8 m = fetch8(); const Operand o = modrm(m); const u32 v = alu(a, get(o, 1), getReg((m >> 3) & 7, 1), 1); if (a != 7) set(o, 1, v); return; }
      case 1: { const u8 m = fetch8(); const Operand o = modrm(m); const u32 v = alu(a, get(o, size), getReg((m >> 3) & 7, size), size); if (a != 7) set(o, size, v); return; }
      case 2: { const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7; const u32 v = alu(a, getReg(g, 1), get(o, 1), 1); if (a != 7) setReg(g, 1, v); return; }
      case 3: { const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7; const u32 v = alu(a, getReg(g, size), get(o, size), size); if (a != 7) setReg(g, size, v); return; }
      case 4: { const u32 v = alu(a, getReg(EAX, 1), fetch8(), 1); if (a != 7) setReg(EAX, 1, v); return; }
      default: { const u32 v = alu(a, getReg(EAX, size), fetchImm(size), size); if (a != 7) setReg(EAX, size, v); return; }
    }
  }
  if (op >= 0x40 && op <= 0x47) { const int n = op & 7; const bool cf = flag(CF); setReg(n, size, alu(0, getReg(n, size), 1, size)); setFlag(CF, cf); return; }
  if (op >= 0x48 && op <= 0x4f) { const int n = op & 7; const bool cf = flag(CF); setReg(n, size, alu(5, getReg(n, size), 1, size)); setFlag(CF, cf); return; }
  if (op >= 0x50 && op <= 0x57) { push(getReg(op & 7, size), size); return; }
  if (op >= 0x58 && op <= 0x5f) { const u32 v = pop(size); setReg(op & 7, size, v); return; }
  if (op >= 0x70 && op <= 0x7f) { shortJump(condition(op & 15)); return; }
  if (op >= 0x91 && op <= 0x97) { const int n = op & 7; const u32 t = getReg(n, size); setReg(n, size, getReg(EAX, size)); setReg(EAX, size, t); return; }
  if (op >= 0xb0 && op <= 0xb7) { setReg(op & 7, 1, fetch8()); return; }
  if (op >= 0xb8 && op <= 0xbf) { setReg(op & 7, size, fetchImm(size)); return; }

  switch (op) {
    case 0x06: pushSeg(ES); return;
    case 0x07: loadSegment(ES, static_cast<u16>(pop(size))); return;
    case 0x0e: pushSeg(CS); return;
    case 0x0f: twoByte(); return;
    case 0x16: pushSeg(SS); return;
    case 0x17: loadSegment(SS, static_cast<u16>(pop(size))); return;
    case 0x1e: pushSeg(DS); return;
    case 0x1f: loadSegment(DS, static_cast<u16>(pop(size))); return;
    case 0x27: case 0x2f: {  // daa, das
      u8 al = static_cast<u8>(r[EAX]); const u8 old = al; const bool oc = flag(CF);
      if ((al & 15) > 9 || flag(AF)) { al += op == 0x27 ? 6 : -6; setFlag(AF, true); } else setFlag(AF, false);
      if (old > 0x99 || oc) { al += op == 0x27 ? 0x60 : -0x60; setFlag(CF, true); } else setFlag(CF, false);
      setReg(EAX, 1, al); setSzp(al, 1); return; }
    case 0x37: case 0x3f: {  // aaa, aas
      if ((r[EAX] & 15) > 9 || flag(AF)) { u16 ax = static_cast<u16>(r[EAX]); ax += op == 0x37 ? 0x106 : -0x106; setReg(EAX, 2, ax); setFlag(AF, true); setFlag(CF, true); }
      else { setFlag(AF, false); setFlag(CF, false); }
      setReg(EAX, 1, r[EAX] & 15); return; }
    case 0x60: { const u32 sp = r[ESP]; for (int i = 0; i < 8; i++) push(i == ESP ? sp : r[i], size); if (size == 2) {} return; }
    case 0x61: { for (int i = 7; i >= 0; i--) { const u32 v = pop(size); if (i != ESP) setReg(i, size, v); } return; }
    case 0x68: push(fetchImm(size), size); return;
    case 0x6a: push(static_cast<u32>(static_cast<i32>(static_cast<i8>(fetch8()))) & smask, size); return;
    case 0x69: case 0x6b: { const u8 m = fetch8(); const Operand o = modrm(m);
      const i32 imm = op == 0x6b ? static_cast<i8>(fetch8()) : sx(fetchImm(size), size);
      const i64 p = i64{sx(get(o, size), size)} * imm; setReg((m >> 3) & 7, size, static_cast<u32>(p));
      const bool ov = p != sx(static_cast<u32>(p), size); setFlag(CF, ov); setFlag(OF, ov); return; }
    case 0x6c: string(op, 1); return;
    case 0x6d: string(op, size); return;
    case 0x6e: string(op, 1); return;
    case 0x6f: string(op, size); return;
    case 0x80: case 0x82: { const u8 m = fetch8(); const Operand o = modrm(m); const int a = (m >> 3) & 7; const u32 v = alu(a, get(o, 1), fetch8(), 1); if (a != 7) set(o, 1, v); return; }
    case 0x81: { const u8 m = fetch8(); const Operand o = modrm(m); const int a = (m >> 3) & 7; const u32 imm = fetchImm(size); const u32 v = alu(a, get(o, size), imm, size); if (a != 7) set(o, size, v); return; }
    case 0x83: { const u8 m = fetch8(); const Operand o = modrm(m); const int a = (m >> 3) & 7; const u32 imm = static_cast<u32>(static_cast<i32>(static_cast<i8>(fetch8()))) & smask; const u32 v = alu(a, get(o, size), imm, size); if (a != 7) set(o, size, v); return; }
    case 0x84: { const u8 m = fetch8(); const Operand o = modrm(m); alu(4, get(o, 1), getReg((m >> 3) & 7, 1), 1); return; }
    case 0x85: { const u8 m = fetch8(); const Operand o = modrm(m); alu(4, get(o, size), getReg((m >> 3) & 7, size), size); return; }
    case 0x86: { const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7; const u32 a = get(o, 1), b = getReg(g, 1); set(o, 1, b); setReg(g, 1, a); return; }
    case 0x87: { const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7; const u32 a = get(o, size), b = getReg(g, size); set(o, size, b); setReg(g, size, a); return; }
    case 0x88: { const u8 m = fetch8(); const Operand o = modrm(m); set(o, 1, getReg((m >> 3) & 7, 1)); return; }
    case 0x89: { const u8 m = fetch8(); const Operand o = modrm(m); set(o, size, getReg((m >> 3) & 7, size)); return; }
    case 0x8a: { const u8 m = fetch8(); const Operand o = modrm(m); setReg((m >> 3) & 7, 1, get(o, 1)); return; }
    case 0x8b: { const u8 m = fetch8(); const Operand o = modrm(m); setReg((m >> 3) & 7, size, get(o, size)); return; }
    case 0x8c: { const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7; if (g > 5) bad("mov from seg", g); set(o, o.isReg ? size : 2, sel[g]); return; }
    case 0x8d: { const u8 m = fetch8(); const Operand o = modrm(m); if (o.isReg) bad("lea of a register at", op); setReg((m >> 3) & 7, size, o.off); return; }
    case 0x8e: { const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7; if (g > 5 || g == CS) bad("mov to seg", g); loadSegment(g, static_cast<u16>(get(o, 2))); return; }
    case 0x8f: { const u32 v = pop(size); const Operand o = modrm(fetch8()); set(o, size, v); return; }
    case 0x90: return;
    case 0x98: if (size == 4) r[EAX] = static_cast<u32>(static_cast<i16>(r[EAX])); else setReg(EAX, 2, static_cast<u32>(static_cast<i8>(r[EAX]))); return;
    case 0x99: if (size == 4) r[EDX] = static_cast<i32>(r[EAX]) < 0 ? 0xffffffff : 0; else setReg(EDX, 2, static_cast<i16>(r[EAX]) < 0 ? 0xffff : 0); return;
    case 0x9a: { const u32 off = fetchImm(size); const u16 s = fetch16(); push(sel[CS], size); push(eip, size); loadSegment(CS, s); eip = off; return; }
    case 0x9b: return;
    case 0x9c: push(eflags & 0x00fcffff, size); return;
    case 0x9d: { const u32 v = pop(size); eflags = (eflags & ~0xffffu & (size == 2 ? ~0u : 0)) | (size == 2 ? (eflags & 0xffff0000) : (eflags & 0)) | (v & (size == 2 ? 0xffff : 0x00fcffff)) | 2; return; }
    case 0x9e: eflags = (eflags & ~0xd5u) | (r[EAX] >> 8 & 0xd5) | 2; return;
    case 0x9f: setReg(4, 1, (eflags & 0xd7) | 2); return;
    case 0xa0: { const u32 off = adsz_ == 4 ? fetch32() : fetch16(); setReg(EAX, 1, read(segOverride_ >= 0 ? segOverride_ : DS, off, 1)); return; }
    case 0xa1: { const u32 off = adsz_ == 4 ? fetch32() : fetch16(); setReg(EAX, size, read(segOverride_ >= 0 ? segOverride_ : DS, off, size)); return; }
    case 0xa2: { const u32 off = adsz_ == 4 ? fetch32() : fetch16(); write(segOverride_ >= 0 ? segOverride_ : DS, off, 1, getReg(EAX, 1)); return; }
    case 0xa3: { const u32 off = adsz_ == 4 ? fetch32() : fetch16(); write(segOverride_ >= 0 ? segOverride_ : DS, off, size, getReg(EAX, size)); return; }
    case 0xa4: case 0xa6: case 0xaa: case 0xac: case 0xae: string(op, 1); return;
    case 0xa5: case 0xa7: case 0xab: case 0xad: case 0xaf: string(op, size); return;
    case 0xa8: alu(4, getReg(EAX, 1), fetch8(), 1); return;
    case 0xa9: alu(4, getReg(EAX, size), fetchImm(size), size); return;
    case 0xc0: case 0xc1: case 0xd0: case 0xd1: case 0xd2: case 0xd3: {
      const int sz = (op & 1) ? size : 1; const u8 m = fetch8(); const Operand o = modrm(m);
      const int c = op < 0xd0 ? fetch8() : op < 0xd2 ? 1 : r[ECX] & 255;
      set(o, sz, shift((m >> 3) & 7, get(o, sz), c, sz)); return; }
    case 0xc2: { const u16 n = fetch16(); eip = pop(size); if (size == 2) eip &= 0xffff; if (desc[SS].big) r[ESP] += n; else r[ESP] = (r[ESP] & 0xffff0000) | static_cast<u16>(r[ESP] + n); return; }
    case 0xc3: eip = pop(size); if (size == 2) eip &= 0xffff; return;
    case 0xc4: case 0xc5: { const u8 m = fetch8(); const Operand o = modrm(m); if (o.isReg) bad("lds of a register at", op);
      const u32 off = read(o.seg, o.off, size); const u16 s = read16(o.seg, o.off + size);
      loadSegment(op == 0xc4 ? ES : DS, s); setReg((m >> 3) & 7, size, off); return; }
    case 0xc6: { const Operand o = modrm(fetch8()); set(o, 1, fetch8()); return; }
    case 0xc7: { const Operand o = modrm(fetch8()); set(o, size, fetchImm(size)); return; }
    case 0xc8: { const u16 frame = fetch16(); const int level = fetch8() & 31; push(r[EBP], size); const u32 fp = r[ESP];
      if (level) bad("enter with a level at", level);
      setReg(EBP, size, fp); if (desc[SS].big) r[ESP] -= frame; else r[ESP] = (r[ESP] & 0xffff0000) | static_cast<u16>(r[ESP] - frame); return; }
    case 0xc9: { if (desc[SS].big) r[ESP] = r[EBP]; else r[ESP] = (r[ESP] & 0xffff0000) | (r[EBP] & 0xffff); setReg(EBP, size, pop(size)); return; }
    case 0xca: case 0xcb: { const u16 n = op == 0xca ? fetch16() : 0; const u32 off = pop(size); const u16 s = static_cast<u16>(pop(size));
      if (desc[SS].big) r[ESP] += n; else r[ESP] = (r[ESP] & 0xffff0000) | static_cast<u16>(r[ESP] + n);
      loadSegment(CS, s); eip = off; return; }
    case 0xcc: if (!bus_.interrupt(3)) bad("int3 at", 3); return;
    case 0xcd: { const u8 n = fetch8(); if (!bus_.interrupt(n)) { char b[100]; std::snprintf(b, sizeof b, "unhandled int %02x at %s", n, where().c_str()); throw CpuError(b); } return; }
    case 0xcf: { const u32 off = pop(size); const u16 s = static_cast<u16>(pop(size)); const u32 f = pop(size);
      loadSegment(CS, s); eip = off; eflags = (size == 2 ? (eflags & 0xffff0000) | f : f) | 2; return; }
    case 0xd4: { const u8 base = fetch8(); const u8 al = static_cast<u8>(r[EAX]); setReg(4, 1, al / base); setReg(EAX, 1, al % base); setSzp(r[EAX] & 255, 1); return; }
    case 0xd5: { const u8 base = fetch8(); const u8 v = static_cast<u8>(r[EAX] + (r[EAX] >> 8 & 255) * base); setReg(EAX, 2, v); setSzp(v, 1); return; }
    case 0xd6: setReg(EAX, 1, flag(CF) ? 0xff : 0); return;
    case 0xd7: { const u32 off = (adsz_ == 4 ? r[EBX] : r[EBX] & 0xffff) + (r[EAX] & 255); setReg(EAX, 1, read8(segOverride_ >= 0 ? segOverride_ : DS, off)); return; }
    case 0xe0: case 0xe1: case 0xe2: case 0xe3: {
      const i8 d = static_cast<i8>(fetch8()); bool take;
      if (op == 0xe3) take = (adsz_ == 4 ? r[ECX] : r[ECX] & 0xffff) == 0;
      else { if (adsz_ == 4) r[ECX]--; else r[ECX] = (r[ECX] & 0xffff0000) | static_cast<u16>(r[ECX] - 1);
        take = (adsz_ == 4 ? r[ECX] : r[ECX] & 0xffff) != 0; if (op == 0xe0) take = take && !flag(ZF); else if (op == 0xe1) take = take && flag(ZF); }
      if (take) eip += d;
      return; }
    case 0xe4: setReg(EAX, 1, bus_.portIn(fetch8(), 1)); return;
    case 0xe5: setReg(EAX, size, bus_.portIn(fetch8(), size)); return;
    case 0xe6: bus_.portOut(fetch8(), getReg(EAX, 1), 1); return;
    case 0xe7: bus_.portOut(fetch8(), getReg(EAX, size), size); return;
    case 0xec: setReg(EAX, 1, bus_.portIn(static_cast<u16>(r[EDX]), 1)); return;
    case 0xed: setReg(EAX, size, bus_.portIn(static_cast<u16>(r[EDX]), size)); return;
    case 0xee: bus_.portOut(static_cast<u16>(r[EDX]), getReg(EAX, 1), 1); return;
    case 0xef: bus_.portOut(static_cast<u16>(r[EDX]), getReg(EAX, size), size); return;
    case 0xe8: { const i32 d = size == 4 ? static_cast<i32>(fetch32()) : static_cast<i16>(fetch16()); push(eip, size); eip += d; if (size == 2) eip &= 0xffff; return; }
    case 0xe9: { const i32 d = size == 4 ? static_cast<i32>(fetch32()) : static_cast<i16>(fetch16()); eip += d; if (size == 2) eip &= 0xffff; return; }
    case 0xea: { const u32 off = fetchImm(size); const u16 s = fetch16(); loadSegment(CS, s); eip = off; return; }
    case 0xeb: shortJump(true); return;
    case 0xf4: halted = true; return;
    case 0xf5: setFlag(CF, !flag(CF)); return;
    case 0xf6: case 0xf7: { const int sz = op == 0xf6 ? 1 : size; const u8 m = fetch8(); const Operand o = modrm(m); group3(sz, o, (m >> 3) & 7); return; }
    case 0xf8: setFlag(CF, false); return;
    case 0xf9: setFlag(CF, true); return;
    case 0xfa: setFlag(IF, false); return;
    case 0xfb: setFlag(IF, true); return;
    case 0xfc: setFlag(DF, false); return;
    case 0xfd: setFlag(DF, true); return;
    case 0xfe: { const u8 m = fetch8(); const Operand o = modrm(m); const int g = (m >> 3) & 7; if (g > 1) bad("fe group", g);
      const bool cf = flag(CF); set(o, 1, alu(g ? 5 : 0, get(o, 1), 1, 1)); setFlag(CF, cf); return; }
    case 0xff: {
      const u8 m = fetch8(); const int g = (m >> 3) & 7; const Operand o = modrm(m);
      switch (g) {
        case 0: case 1: { const bool cf = flag(CF); set(o, size, alu(g ? 5 : 0, get(o, size), 1, size)); setFlag(CF, cf); return; }
        case 2: { const u32 t = get(o, size); push(eip, size); eip = t; if (size == 2) eip &= 0xffff; return; }
        case 3: { if (o.isReg) bad("far call of a register at", op); const u32 off = read(o.seg, o.off, size); const u16 s = read16(o.seg, o.off + size);
          push(sel[CS], size); push(eip, size); loadSegment(CS, s); eip = off; return; }
        case 4: eip = get(o, size); if (size == 2) eip &= 0xffff; return;
        case 5: { if (o.isReg) bad("far jmp of a register at", op); const u32 off = read(o.seg, o.off, size); const u16 s = read16(o.seg, o.off + size);
          loadSegment(CS, s); eip = off; return; }
        case 6: push(get(o, size), size); return;
        default: bad("ff group", g);
      }
    }
    default: bad("unknown opcode", op);
  }
}

void Cpu32::run(u64 limit) {
  for (u64 i = 0; i < limit && !halted; i++) step();
}

void Cpu32::callNear(u32 entry, u32 (&regs)[8], u32& flags, u64 limit) {
  u32 savedR[8];
  for (int i = 0; i < 8; i++) { savedR[i] = r[i]; if (i != ESP) r[i] = regs[i]; }  // (the stack is the caller's)
  const u32 savedEip = eip, savedFlags = eflags, savedStart = startEip_;
  const u16 savedStartSel = startSel_;
  eflags = flags;
  constexpr u32 sentinel = 0xfffffff0u;
  push(sentinel, 4);
  eip = entry;
  const u64 start = executed;
  while (eip != sentinel) {
    if (executed - start > limit) throw CpuError("a called routine did not return");
    step();
  }
  for (int i = 0; i < 8; i++) { regs[i] = r[i]; r[i] = savedR[i]; }
  flags = eflags;
  eip = savedEip; eflags = savedFlags; startEip_ = savedStart; startSel_ = savedStartSel;
}

u32 Cpu32::callFar(u16 selector, u32 offset, u64 limit, bool iret) {
  const u32 savedR[8] = {r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]};
  const u16 savedSel[6] = {sel[0], sel[1], sel[2], sel[3], sel[4], sel[5]};
  const Descriptor savedDesc[6] = {desc[0], desc[1], desc[2], desc[3], desc[4], desc[5]};
  const u32 savedEip = eip, savedFlags = eflags;
  const bool savedHalt = halted;
  if (iret) push(eflags, 4);
  push(kSentinelSel, 4);
  push(kSentinelEip, 4);
  loadSegment(CS, selector);
  eip = offset;
  const u64 start = executed;
  while (!(sel[CS] == kSentinelSel && eip == kSentinelEip)) {
    if (executed - start > limit) throw CpuError("a called routine did not return");
    step();
  }
  const u32 result = r[EAX];
  for (int i = 0; i < 8; i++) r[i] = savedR[i];
  for (int i = 0; i < 6; i++) { sel[i] = savedSel[i]; desc[i] = savedDesc[i]; }
  eip = savedEip; eflags = savedFlags; halted = savedHalt;
  return result;
}

}  // namespace oracle32
