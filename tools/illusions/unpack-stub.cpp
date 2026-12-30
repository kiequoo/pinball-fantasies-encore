// Runs Pinball Illusions' DOS stub (ILLUSION.EXE's first 23 KB, the pMAX extender, docs/illusions.md) in the oracle's real-mode CPU,
// logging its interrupts, and writes the machine's memory when it stops: by then the stub has unscrambled itself, so the memory
// holds its code and strings as the program has them (the stub starts at 1010:0000, that is offset 0x10100 of the dump).
//   g++ -std=c++20 -O1 -Itools/oracle tools/illusions/unpack-stub.cpp tools/oracle/Cpu.cpp -o unpack-stub
//   ./unpack-stub <ILLUSION.EXE> [instruction limit] [memory dump file]
// It stops at the first 32-bit instruction (the 66h prefix), where the stub goes on to set up the extender.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include "Cpu.h"
using namespace oracle;
struct M : Bus {
  std::vector<u8> mem = std::vector<u8>(0x100000, 0);
  Cpu cpu{*this};
  u32 ints = 0;
  u8 read(u32 a) override { return mem[a & 0xfffff]; }
  void write(u32 a, u8 v) override { mem[a & 0xfffff] = v; }
  u8 portIn(u16 p) override { std::fprintf(stderr, "  in  %04x\n", p); return 0xff; }
  void portOut(u16 p, u8 v) override { std::fprintf(stderr, "  out %04x,%02x\n", p, v); }
  bool interrupt(u8 n) override {
    ++ints;
    std::fprintf(stderr, "int %02x ax=%04x bx=%04x cx=%04x dx=%04x ds=%04x es=%04x at %s (insn %llu)\n", n, cpu.r[Cpu::AX], cpu.r[Cpu::BX], cpu.r[Cpu::CX], cpu.r[Cpu::DX], cpu.s[Cpu::DS], cpu.s[Cpu::ES], cpu.where().c_str(), (unsigned long long)cpu.executed);
    if (n == 0x21) {
      const u8 ah = cpu.hi(Cpu::AX);
      if (ah == 0x4c) { std::fprintf(stderr, "EXIT %02x\n", cpu.lo(Cpu::AX)); std::exit(0); }
      if (ah == 0x09) { std::string s; for (u16 o = cpu.r[Cpu::DX]; cpu.read8(cpu.s[Cpu::DS], o) != '$'; ++o) s += char(cpu.read8(cpu.s[Cpu::DS], o)); std::fprintf(stderr, "  print: %s\n", s.c_str()); }
      if (ah == 0x30) cpu.r[Cpu::AX] = 0x0005;
      if (ah == 0x3d || ah == 0x3c) { cpu.setFlag(Cpu::CF, true); cpu.r[Cpu::AX] = 2; }
      if (ah == 0x35) { cpu.r[Cpu::BX] = 0; cpu.s[Cpu::ES] = 0xf000; }
      if (ah == 0x48) { cpu.r[Cpu::AX] = 0x4000; cpu.setFlag(Cpu::CF, false); }
      return true;
    }
    return true;
  }
};
int main(int argc, char** argv) {
  std::ifstream f(argv[1], std::ios::binary);
  std::vector<u8> d((std::istreambuf_iterator<char>(f)), {});
  const std::uint64_t limit = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 1000000;
  M m;
  const u16 psp = 0x1000, base = 0x1010;
  const u16 size = d[2] | d[3] << 8, pages = d[4] | d[5] << 8, hdr = d[8] | d[9] << 8;
  const u32 imageStart = hdr * 16u, imageSize = (pages - 1) * 512u + size - imageStart;
  for (u32 i = 0; i < imageSize && imageStart + i < d.size(); ++i) m.mem[(base << 4) + i] = d[imageStart + i];
  m.mem[(psp << 4) + 0] = 0xcd; m.mem[(psp << 4) + 1] = 0x20;
  m.mem[(psp << 4) + 2] = 0x00; m.mem[(psp << 4) + 3] = 0xa0;  // top of memory
  Cpu& c = m.cpu;
  c.s[Cpu::DS] = c.s[Cpu::ES] = psp;
  c.s[Cpu::CS] = static_cast<u16>(base + (d[0x16] | d[0x17] << 8));
  c.ip = d[0x14] | d[0x15] << 8;
  c.s[Cpu::SS] = static_cast<u16>(base + (d[0x0e] | d[0x0f] << 8));
  c.r[Cpu::SP] = d[0x10] | d[0x11] << 8;
  std::fprintf(stderr, "start %04x:%04x ss:sp %04x:%04x image %u bytes\n", c.s[Cpu::CS], c.ip, c.s[Cpu::SS], c.r[Cpu::SP], imageSize);
  try { c.run(limit); } catch (const std::exception& e) {
    std::fprintf(stderr, "STOP: %s\nat %s after %llu insns\n%s\n", e.what(), c.where().c_str(), (unsigned long long)c.executed, c.history().c_str());
  }
  std::fprintf(stderr, "ended: %llu instructions, %u interrupts; cs:ip %04x:%04x\n", (unsigned long long)c.executed, m.ints, c.s[Cpu::CS], c.ip);
  std::ofstream o(argc > 3 ? argv[3] : "mem.bin", std::ios::binary);
  o.write(reinterpret_cast<const char*>(m.mem.data()), 0x100000);
}
