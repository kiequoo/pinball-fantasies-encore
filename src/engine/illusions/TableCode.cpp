#include "TableCode.h"

#include <cstdio>
#include <stdexcept>
#include <vector>

namespace encore::illusions {

namespace {

enum Reg { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };

struct Vm {
  Space& m;
  Regs& r;
  std::vector<u32> stack;
  u32 ip = 0, start = 0;
  bool o16 = false, a16 = false;
  int depth = 0;

  [[noreturn]] void unknown(const char* what) {
    char b[120];
    std::snprintf(b, sizeof b, "illusions: table code at %x: %s (byte %02x at %x)", start, what, m.b(ip - 1), ip - 1);
    throw std::runtime_error(b);
  }

  u8 fetch8() { return m.b(ip++); }
  u32 fetch16() { const u32 v = m.w(ip); ip += 2; return v; }
  u32 fetch32() { const u32 v = m.d(ip); ip += 4; return v; }
  i32 fetchS8() { return static_cast<i8>(m.b(ip++)); }

  u8 get8(int i) const { return i < 4 ? static_cast<u8>(r.r[i]) : static_cast<u8>(r.r[i - 4] >> 8); }
  void set8(int i, u8 v) {
    if (i < 4) r.r[i] = (r.r[i] & ~0xffu) | v;
    else r.r[i - 4] = (r.r[i - 4] & ~0xff00u) | static_cast<u32>(v) << 8;
  }

  struct Operand { bool reg; int index; u32 at; };
  Operand modrm(int& field) {
    const u8 mr = fetch8();
    const int mod = mr >> 6, rm = mr & 7;
    field = (mr >> 3) & 7;
    if (mod == 3) return {true, rm, 0};
    u32 addr = 0;
    if (a16) {
      if (mod == 0 && rm == 6) return {false, 0, fetch16()};
      unknown("a 16-bit address of a kind not used");
    }
    if (rm == 4) {
      const u8 sib = fetch8();
      const int scale = sib >> 6, idx = (sib >> 3) & 7, bs = sib & 7;
      if (idx != 4) addr += r.r[idx] << scale;
      if (bs == 5 && mod == 0) addr += fetch32();
      else addr += r.r[bs];
    } else if (rm == 5 && mod == 0) {
      addr = fetch32();
    } else {
      addr = r.r[rm];
    }
    if (mod == 1) addr += static_cast<u32>(fetchS8());
    else if (mod == 2) addr += fetch32();
    return {false, 0, addr};
  }
  u32 read(const Operand& o, int bits) const {
    if (bits == 8) return o.reg ? get8(o.index) : m.b(o.at);
    if (bits == 16) return o.reg ? (r.r[o.index] & 0xffff) : m.w(o.at);
    return o.reg ? r.r[o.index] : m.d(o.at);
  }
  void write(const Operand& o, int bits, u32 v) {
    if (bits == 8) { if (o.reg) set8(o.index, static_cast<u8>(v)); else m.setB(o.at, static_cast<u8>(v)); }
    else if (bits == 16) { if (o.reg) r.r[o.index] = (r.r[o.index] & 0xffff0000u) | (v & 0xffff); else m.setW(o.at, static_cast<u16>(v)); }
    else { if (o.reg) r.r[o.index] = v; else m.setD(o.at, v); }
  }
  u32 getReg(int i, int bits) const { return bits == 8 ? get8(i) : bits == 16 ? (r.r[i] & 0xffff) : r.r[i]; }
  void setReg(int i, int bits, u32 v) { write({true, i, 0}, bits, v); }
  int width() const { return o16 ? 16 : 32; }

  static u32 mask(int bits) { return bits == 32 ? 0xffffffffu : (1u << bits) - 1; }
  void szp(u32 res, int bits) {
    r.flags &= ~(PF | ZF | SF);
    if ((res & mask(bits)) == 0) r.flags |= ZF;
    if (res >> (bits - 1) & 1) r.flags |= SF;
    int ones = 0;
    for (int i = 0; i < 8; i++) ones += res >> i & 1;
    if (!(ones & 1)) r.flags |= PF;
  }
  // ALU group: 0 add, 1 or, 2 adc, 3 sbb, 4 and, 5 sub, 6 xor, 7 cmp. Returns the result; sets the flags.
  u32 alu(int kind, u32 a, u32 b, int bits) {
    const u32 mk = mask(bits);
    a &= mk; b &= mk;
    u64 t;
    u32 res;
    r.flags &= ~(CF | AF | OF);
    switch (kind) {
      case 0: case 2: {
        const u32 cin = kind == 2 ? (r.flags & CF ? 1 : 0) : 0;
        (void)cin;
        break;
      }
      default: break;
    }
    switch (kind) {
      case 0: case 2: {
        const u32 cin = kind == 2 && carryIn_ ? 1 : 0;
        t = static_cast<u64>(a) + b + cin;
        res = static_cast<u32>(t) & mk;
        if (t > mk) r.flags |= CF;
        if (((a & 15) + (b & 15) + cin) > 15) r.flags |= AF;
        if ((a ^ res) & (b ^ res) & (1u << (bits - 1))) r.flags |= OF;
        break;
      }
      case 3: case 5: case 7: {
        const u32 cin = kind == 3 && carryIn_ ? 1 : 0;
        t = static_cast<u64>(a) - b - cin;
        res = static_cast<u32>(t) & mk;
        if (static_cast<u64>(a) < static_cast<u64>(b) + cin) r.flags |= CF;
        if ((a & 15) < (b & 15) + cin) r.flags |= AF;
        if ((a ^ b) & (a ^ res) & (1u << (bits - 1))) r.flags |= OF;
        break;
      }
      case 1: res = a | b; break;
      case 4: res = a & b; break;
      default: res = a ^ b; break;
    }
    szp(res, bits);
    return res;
  }
  bool carryIn_ = false;
  u32 aluOp(int kind, u32 a, u32 b, int bits) {
    carryIn_ = (r.flags & CF) != 0;
    return alu(kind, a, b, bits);
  }

  bool condition(int cc) const {
    const bool cf = r.flags & CF, zf = r.flags & ZF, sf = r.flags & SF, of = r.flags & OF, pf = r.flags & PF;
    bool v;
    switch (cc >> 1) {
      case 0: v = of; break;
      case 1: v = cf; break;
      case 2: v = zf; break;
      case 3: v = cf || zf; break;
      case 4: v = sf; break;
      case 5: v = pf; break;
      case 6: v = sf != of; break;
      default: v = zf || sf != of; break;
    }
    return (cc & 1) ? !v : v;
  }

  void push(u32 v) { stack.push_back(v); }
  u32 pop() { if (stack.empty()) unknown("a pop without a push"); const u32 v = stack.back(); stack.pop_back(); return v; }

  void callTo(u32 target) {
    if (target >= kTableCodeBase) {
      if (depth > 16) unknown("calls nested too deep");
      Vm inner{m, r, {}, 0, 0, false, false, depth + 1};
      inner.ip = inner.start = target;
      inner.run();
    } else {
      m.call(target, r);
    }
  }

  void run() {
    for (;;) {
      start = ip;
      o16 = a16 = false;
      for (;; ip++) {
        const u8 b = m.b(ip);
        if (b == 0x66) o16 = true;
        else if (b == 0x67) a16 = true;
        else if (b == 0x3e || b == 0x2e || b == 0x26 || b == 0x36) {}
        else break;
      }
      const u8 op = fetch8();
      int f = 0;
      if (op < 0x40 && (op & 7) < 6 && op != 0x0f) {
        const int kind = op >> 3;
        const int sub = op & 7;
        if (sub == 4 || sub == 5) {
          const int bits = sub == 4 ? 8 : width();
          const u32 imm = sub == 4 ? fetch8() : (o16 ? fetch16() : fetch32());
          const u32 res = aluOp(kind, getReg(EAX, bits), imm, bits);
          if (kind != 7) setReg(EAX, bits, res);
        } else {
          const int bits = (sub & 1) ? width() : 8;
          const Operand o = modrm(f);
          if (sub < 2) {  // r/m op= reg
            const u32 res = aluOp(kind, read(o, bits), getReg(f, bits), bits);
            if (kind != 7) write(o, bits, res);
          } else {
            const u32 res = aluOp(kind, getReg(f, bits), read(o, bits), bits);
            if (kind != 7) setReg(f, bits, res);
          }
        }
        continue;
      }
      if (op >= 0x50 && op <= 0x57) { push(r.r[op & 7]); continue; }
      if (op >= 0x58 && op <= 0x5f) { r.r[op & 7] = pop(); continue; }
      if (op >= 0x70 && op <= 0x7f) { const i32 d = fetchS8(); if (condition(op & 15)) ip += static_cast<u32>(d); continue; }
      if (op >= 0xb0 && op <= 0xb7) { set8(op & 7, fetch8()); continue; }
      if (op >= 0xb8 && op <= 0xbf) { if (o16) r.r[op & 7] = (r.r[op & 7] & 0xffff0000u) | fetch16(); else r.r[op & 7] = fetch32(); continue; }
      if (op >= 0x40 && op <= 0x4f) {
        const int i = op & 7;
        const u32 keep = r.flags & CF;
        const u32 res = aluOp(op < 0x48 ? 0 : 5, getReg(i, width()), 1, width());
        r.flags = (r.flags & ~CF) | keep;
        setReg(i, width(), res);
        continue;
      }
      switch (op) {
        case 0x27: {  // daa
          u8 al = static_cast<u8>(r.r[EAX]);
          const u8 old = al;
          const bool oc = r.flags & CF;
          if ((al & 15) > 9 || (r.flags & AF)) { al = static_cast<u8>(al + 6); r.flags |= AF; } else r.flags &= ~AF;
          if (old > 0x99 || oc) { al = static_cast<u8>(al + 0x60); r.flags |= CF; } else r.flags &= ~CF;
          szp(al, 8);
          set8(EAX, al);
          break;
        }
        case 0x68: push(fetch32()); break;
        case 0x6a: push(static_cast<u32>(fetchS8())); break;
        case 0x69: case 0x6b: {
          const Operand o = modrm(f);
          const i32 imm = op == 0x6b ? fetchS8() : static_cast<i32>(o16 ? static_cast<i16>(fetch16()) : fetch32());
          const i64 v = static_cast<i64>(o16 ? static_cast<i16>(read(o, 16)) : static_cast<i32>(read(o, 32))) * imm;
          setReg(f, width(), static_cast<u32>(v));
          break;
        }
        case 0x80: case 0x81: case 0x83: {
          const int bits = op == 0x80 ? 8 : width();
          const Operand o = modrm(f);
          const u32 imm = op == 0x83 ? static_cast<u32>(fetchS8()) : op == 0x80 ? fetch8() : (o16 ? fetch16() : fetch32());
          const u32 res = aluOp(f, read(o, bits), imm, bits);
          if (f != 7) write(o, bits, res);
          break;
        }
        case 0x84: case 0x85: {
          const int bits = op == 0x84 ? 8 : width();
          const Operand o = modrm(f);
          const u32 res = read(o, bits) & getReg(f, bits);
          r.flags &= ~(CF | OF | AF);
          szp(res, bits);
          break;
        }
        case 0x88: case 0x89: { const int bits = op == 0x88 ? 8 : width(); const Operand o = modrm(f); write(o, bits, getReg(f, bits)); break; }
        case 0x8a: case 0x8b: { const int bits = op == 0x8a ? 8 : width(); const Operand o = modrm(f); setReg(f, bits, read(o, bits)); break; }
        case 0x8d: { const Operand o = modrm(f); if (o.reg) unknown("lea of a register"); setReg(f, width(), o.at); break; }
        case 0x90: break;
        case 0x9c: push(r.flags | 2); break;
        case 0x9d: r.flags = (pop() & (CF | PF | AF | ZF | SF | OF)) | 2; break;
        case 0xa0: case 0xa1: { const u32 at = a16 ? fetch16() : fetch32(); const int bits = op == 0xa0 ? 8 : width(); setReg(EAX, bits, bits == 8 ? m.b(at) : bits == 16 ? m.w(at) : m.d(at)); break; }
        case 0xa2: case 0xa3: { const u32 at = a16 ? fetch16() : fetch32(); const int bits = op == 0xa2 ? 8 : width(); write({false, 0, at}, bits, getReg(EAX, bits)); break; }
        case 0xc1: case 0xd1: case 0xd3: {
          const int bits = width();
          const Operand o = modrm(f);
          const u32 n = (op == 0xc1 ? fetch8() : op == 0xd1 ? 1 : (r.r[ECX] & 0xff)) & 31;
          u32 v = read(o, bits);
          if (n) {
            if (f == 5) { r.flags = (r.flags & ~CF) | ((v >> (n - 1)) & 1 ? CF : 0); v >>= n; }
            else if (f == 4) { r.flags = (r.flags & ~CF) | ((v >> (bits - n)) & 1 ? CF : 0); v = (v << n) & mask(bits); }
            else unknown("a shift of a kind not used");
            szp(v, bits);
            write(o, bits, v);
          }
          break;
        }
        case 0xc3: return;
        case 0xc6: case 0xc7: {
          const int bits = op == 0xc6 ? 8 : width();
          const Operand o = modrm(f);
          if (f != 0) unknown("a mov form not used");
          write(o, bits, bits == 8 ? fetch8() : bits == 16 ? fetch16() : fetch32());
          break;
        }
        case 0xe8: { const i32 d = static_cast<i32>(fetch32()); callTo(ip + static_cast<u32>(d)); break; }
        case 0xe9: { const i32 d = static_cast<i32>(fetch32()); ip += static_cast<u32>(d); break; }
        case 0xeb: { const i32 d = fetchS8(); ip += static_cast<u32>(d); break; }
        case 0xf8: r.flags &= ~CF; break;
        case 0xf9: r.flags |= CF; break;
        case 0xf6: case 0xf7: {
          const int bits = op == 0xf6 ? 8 : width();
          const Operand o = modrm(f);
          if (f == 2) write(o, bits, ~read(o, bits));
          else if (f == 3) { const u32 v = aluOp(5, 0, read(o, bits), bits); write(o, bits, v); }
          else unknown("an f7 form not used");
          break;
        }
        case 0xff: {
          const Operand o = modrm(f);
          if (f == 2) callTo(read(o, 32));
          else if (f == 4) ip = read(o, 32);
          else if (f == 6) push(read(o, 32));
          else if (f == 0 || f == 1) { const int bits = width(); const u32 keep = r.flags & CF; const u32 res = aluOp(f == 0 ? 0 : 5, read(o, bits), 1, bits); r.flags = (r.flags & ~CF) | keep; write(o, bits, res); }
          else unknown("an ff form not used");
          break;
        }
        case 0x0f: {
          const u8 op2 = fetch8();
          if (op2 >= 0x80 && op2 <= 0x8f) { const i32 d = static_cast<i32>(fetch32()); if (condition(op2 & 15)) ip += static_cast<u32>(d); break; }
          const Operand o = modrm(f);
          if (op2 == 0xb6) setReg(f, width(), read(o, 8));
          else if (op2 == 0xb7) setReg(f, 32, read(o, 16));
          else if (op2 == 0xbe) setReg(f, width(), static_cast<u32>(static_cast<i32>(static_cast<i8>(read(o, 8)))));
          else if (op2 == 0xbf) setReg(f, 32, static_cast<u32>(static_cast<i32>(static_cast<i16>(read(o, 16)))));
          else if (op2 == 0xaf) setReg(f, width(), static_cast<u32>(static_cast<i32>(getReg(f, 32)) * static_cast<i32>(read(o, 32))));
          else unknown("a two-byte instruction not used");
          break;
        }
        default: unknown("an instruction not used by the table code");
      }
    }
  }
};

}  // namespace

void runTableCode(Space& m, Regs& regs, u32 entry) {
  Vm vm{m, regs, {}, entry, entry};
  vm.run();
}

}  // namespace encore::illusions
