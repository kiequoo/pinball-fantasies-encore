#include "PixelCode.h"

#include <cstdio>

namespace encore::illusions {

namespace {

enum Reg { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };
enum Seg { DS, ES, FS, GS };

struct Run {
  Space& m;
  PixelRegs& p;
  std::vector<u16> stack;
  u32 ip = 0;
  u32 start = 0;

  [[noreturn]] void unknown(const char* what) {
    char b[96];
    std::snprintf(b, sizeof b, "illusions: pixel code at %x: %s (byte %02x)", start, what, m.b(start));
    throw std::runtime_error(b);
  }

  u32 base(int seg) const { return seg == ES ? p.es : seg == FS ? p.fs : seg == GS ? p.gs : p.ds; }
  u8 rd8(u32 lin) const { return m.lb(lin); }
  u16 rd16(u32 lin) const { return static_cast<u16>(m.lb(lin) | m.lb(lin + 1) << 8); }
  u32 rd32(u32 lin) const { return rd16(lin) | static_cast<u32>(rd16(lin + 2)) << 16; }
  void wr8(u32 lin, u8 v) { m.setLB(lin, v); }
  void wr16(u32 lin, u16 v) { wr8(lin, static_cast<u8>(v)); wr8(lin + 1, static_cast<u8>(v >> 8)); }
  void wr32(u32 lin, u32 v) { wr16(lin, static_cast<u16>(v)); wr16(lin + 2, static_cast<u16>(v >> 16)); }

  u8 get8(int r) const { return r < 4 ? static_cast<u8>(p.r[r]) : static_cast<u8>(p.r[r - 4] >> 8); }
  void set8(int r, u8 v) {
    if (r < 4) p.r[r] = (p.r[r] & ~0xffu) | v;
    else p.r[r - 4] = (p.r[r - 4] & ~0xff00u) | static_cast<u32>(v) << 8;
  }
  void set16(int r, u16 v) { p.r[r] = (p.r[r] & ~0xffffu) | v; }

  u8 fetch8() { return m.b(ip++); }
  u32 fetch16() { const u32 v = m.w(ip); ip += 2; return v; }
  u32 fetch32() { const u32 v = m.d(ip); ip += 4; return v; }
  i32 fetchS8() { return static_cast<i8>(m.b(ip++)); }

  // A modrm operand: a register, or a place in memory (the linear address, with the segment applied).
  struct Operand { bool reg; int index; u32 lin; };
  Operand modrm(int seg, int& regField) {
    const u8 mr = fetch8();
    const int mod = mr >> 6, rm = mr & 7;
    regField = (mr >> 3) & 7;
    if (mod == 3) return {true, rm, 0};
    u32 addr = 0;
    if (rm == 4) {
      const u8 sib = fetch8();
      const int scale = sib >> 6, idx = (sib >> 3) & 7, bs = sib & 7;
      if (idx != 4) addr += p.r[idx] << scale;
      if (bs == 5 && mod == 0) addr += fetch32();
      else addr += p.r[bs];
    } else if (rm == 5 && mod == 0) {
      addr = fetch32();
    } else {
      addr = p.r[rm];
    }
    if (mod == 1) addr += static_cast<u32>(fetchS8());
    else if (mod == 2) addr += fetch32();
    return {false, 0, base(seg) + addr};
  }
  u8 read8(const Operand& o) const { return o.reg ? get8(o.index) : rd8(o.lin); }
  void write8(const Operand& o, u8 v) { if (o.reg) set8(o.index, v); else wr8(o.lin, v); }
  u32 read32(const Operand& o) const { return o.reg ? p.r[o.index] : rd32(o.lin); }
  u16 read16(const Operand& o) const { return o.reg ? static_cast<u16>(p.r[o.index]) : rd16(o.lin); }

  void run() {
    for (;;) {
      start = ip;
      bool o16 = false;
      int seg = DS;
      for (;; ip++) {
        const u8 b = m.b(ip);
        if (b == 0x66) o16 = true;
        else if (b == 0x26) seg = ES;
        else if (b == 0x64) seg = FS;
        else if (b == 0x65) seg = GS;
        else if (b == 0x2e) seg = DS;  // (cs: only in the jump table's own routine, which is not run here)
        else break;
      }
      const u8 op = fetch8();
      int rf = 0;
      if (op >= 0xb0 && op <= 0xb7) { set8(op & 7, fetch8()); continue; }
      if (op >= 0xb8 && op <= 0xbf) { if (o16) set16(op & 7, static_cast<u16>(fetch16())); else p.r[op & 7] = fetch32(); continue; }
      if (op >= 0x70 && op <= 0x7f) {
        const i32 d = fetchS8();
        bool take;
        switch (op) {
          case 0x73: take = !p.cf; break;   // jae
          case 0x72: take = p.cf; break;    // jb
          case 0x74: take = p.zf; break;    // je
          case 0x75: take = !p.zf; break;   // jne
          default: unknown("a jump of a kind not used");
        }
        if (take) ip += static_cast<u32>(d);
        continue;
      }
      switch (op) {
        case 0xc3: return;  // ret
        case 0x00: if (m.b(ip) == 0x00) return; unknown("code ends");
        case 0x90: break;
        case 0x43: p.r[EBX]++; break;
        case 0x4b: p.r[EBX]--; break;
        case 0x50: case 0x51: case 0x52: stack.push_back(static_cast<u16>(p.r[op - 0x50])); break;  // push ax, cx, dx (16-bit)
        case 0x56: stack.push_back(static_cast<u16>(p.r[ESI])); break;
        case 0x58: case 0x59: case 0x5a: set16(op - 0x58, stack.back()); stack.pop_back(); break;
        case 0x5e: set16(ESI, stack.back()); stack.pop_back(); break;
        case 0x88: { auto o = modrm(seg, rf); write8(o, get8(rf)); break; }
        case 0x8a: { auto o = modrm(seg, rf); set8(rf, read8(o)); break; }
        case 0x89: {
          auto o = modrm(seg, rf);
          if (o.reg) { if (o16) set16(o.index, static_cast<u16>(p.r[rf])); else p.r[o.index] = p.r[rf]; }
          else if (o16) wr16(o.lin, static_cast<u16>(p.r[rf]));
          else wr32(o.lin, p.r[rf]);
          break;
        }
        case 0x8b: {
          auto o = modrm(seg, rf);
          if (o16) set16(rf, read16(o)); else p.r[rf] = read32(o);
          break;
        }
        case 0xc6: { auto o = modrm(seg, rf); if (rf != 0) unknown("c6 form"); write8(o, fetch8()); break; }
        case 0x84: {  // test r/m8, r8
          auto o = modrm(seg, rf);
          p.zf = (read8(o) & get8(rf)) == 0;
          p.cf = false;
          break;
        }
        case 0x80: {
          auto o = modrm(seg, rf);
          const u8 imm = fetch8();
          if (rf == 4) { const u8 v = read8(o) & imm; write8(o, v); p.zf = v == 0; p.cf = false; }
          else unknown("80 form");
          break;
        }
        case 0xd0: {  // rol / ror r/m8, 1
          auto o = modrm(seg, rf);
          const u8 v = read8(o);
          if (rf == 0) { const u8 r = static_cast<u8>(v << 1 | v >> 7); write8(o, r); p.cf = v >> 7; }
          else if (rf == 1) { const u8 r = static_cast<u8>(v >> 1 | v << 7); write8(o, r); p.cf = v & 1; }
          else unknown("d0 form");
          break;
        }
        case 0xd2: {  // shr / shl r/m8, cl
          auto o = modrm(seg, rf);
          const u8 n = get8(ECX) & 31;
          u32 v = read8(o);
          if (rf == 5) v = n > 8 ? 0 : v >> n;
          else if (rf == 4) v = (v << n) & 0xff;
          else unknown("d2 form");
          if (n) write8(o, static_cast<u8>(v));
          break;
        }
        case 0xc1: {  // 66 c1 /5: shr r16, imm8
          auto o = modrm(seg, rf);
          const u8 n = fetch8() & 31;
          if (!o16 || rf != 5 || !o.reg) unknown("c1 form");
          set16(o.index, static_cast<u16>(static_cast<u16>(p.r[o.index]) >> n));
          break;
        }
        case 0xd1: {  // 66 d1 /5: shr r16, 1
          auto o = modrm(seg, rf);
          if (!o16 || rf != 5 || !o.reg) unknown("d1 form");
          set16(o.index, static_cast<u16>(static_cast<u16>(p.r[o.index]) >> 1));
          break;
        }
        case 0xfe: { auto o = modrm(seg, rf); if (rf != 0 || !o.reg) unknown("fe form"); set8(o.index, static_cast<u8>(get8(o.index) + 1)); break; }  // inc r8
        case 0x83: {
          auto o = modrm(seg, rf);
          const i32 imm = fetchS8();
          if (rf == 2 && o.reg) {  // adc r32, imm8
            const u64 t = static_cast<u64>(p.r[o.index]) + static_cast<u32>(imm) + (p.cf ? 1 : 0);
            p.r[o.index] = static_cast<u32>(t);
            p.cf = t >> 32;
          } else unknown("83 form");
          break;
        }
        case 0x81: {
          auto o = modrm(seg, rf);
          const u32 imm = fetch32();
          if (!o.reg) unknown("81 on memory");
          u32& v = p.r[o.index];
          if (rf == 0) v += imm;
          else if (rf == 5) v -= imm;
          else if (rf == 7) { p.cf = v < imm; p.zf = v == imm; }
          else unknown("81 form");
          break;
        }
        case 0x03: {
          auto o = modrm(seg, rf);
          if (o16) set16(rf, static_cast<u16>(p.r[rf] + read16(o)));
          else p.r[rf] += read32(o);
          break;
        }
        case 0x33: { auto o = modrm(seg, rf); p.r[rf] ^= read32(o); break; }
        case 0x6b: case 0x69: {  // imul r32, r/m32, imm
          auto o = modrm(seg, rf);
          const i32 imm = op == 0x6b ? fetchS8() : static_cast<i32>(fetch32());
          p.r[rf] = static_cast<u32>(static_cast<i32>(read32(o)) * imm);
          break;
        }
        case 0x0f: {
          const u8 op2 = fetch8();
          auto o = modrm(seg, rf);
          if (op2 == 0xb7) p.r[rf] = read16(o);
          else if (op2 == 0xb6) p.r[rf] = read8(o);
          else unknown("0f form");
          break;
        }
        case 0xef:
          if (!o16) unknown("out");
          m.portOut(static_cast<u16>(p.r[EDX]), p.r[EAX] & 0xff);
          m.portOut(static_cast<u16>(p.r[EDX] + 1), (p.r[EAX] >> 8) & 0xff);
          break;
        default: unknown("an instruction not used by the ball's code");
      }
    }
  }
};

}  // namespace

void runPixelCode(Space& m, u32 entry, PixelRegs& regs) {
  Run run{m, regs, {}, entry, entry};
  run.run();
}

}  // namespace encore::illusions
