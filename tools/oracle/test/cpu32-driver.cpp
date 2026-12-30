// One instruction (or a few) through Cpu32 from a flat state: for differential testing against Unicorn.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <vector>
#include "Cpu32.h"
using namespace oracle32;
struct M : Bus {
  std::vector<u8> mem = std::vector<u8>(0x100000);
  u8 read(u32 a) override { if (a >= mem.size()) throw CpuError("unmapped"); return mem[a]; }
  void write(u32 a, u8 v) override { if (a >= mem.size()) throw CpuError("unmapped"); mem[a] = v; }
  u32 portIn(u16, int) override { return 0; }
  void portOut(u16, u32, int) override {}
  bool interrupt(u8) override { return false; }
};
int main() {
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::string code; unsigned n;
    in >> code >> n;
    M m; Cpu32 c(m);
    for (size_t i = 0; i < m.mem.size(); i++) m.mem[i] = static_cast<u8>((i * 2654435761u) >> 13);
    for (size_t i = 0; i < code.size() / 2; i++) m.mem[0x1000 + i] = static_cast<u8>(std::stoul(code.substr(i * 2, 2), nullptr, 16));
    for (int i = 0; i < 8; i++) { unsigned v; in >> std::hex >> v; c.r[i] = v; }
    unsigned fl; in >> std::hex >> fl; c.eflags = (fl & 0x8d5) | 2 | (fl & 0x400);
    u16 s = c.makeSelector(0, 0xffffffff, true, true), d = c.makeSelector(0, 0xffffffff, true, false);
    c.setSelector(Cpu32::CS, s);
    for (int g : {Cpu32::DS, Cpu32::ES, Cpu32::SS, Cpu32::FS, Cpu32::GS}) c.setSelector(g, d);
    c.eip = 0x1000;
    bool fault = false;
    try { for (unsigned i = 0; i < n; i++) c.step(); } catch (const CpuError& e) { fault = true; }
    if (fault) { std::puts("FAULT"); continue; }
    std::printf("%08x %08x %08x %08x %08x %08x %08x %08x %08x %08x", c.r[0], c.r[1], c.r[2], c.r[3], c.r[4], c.r[5], c.r[6], c.r[7], (c.eflags & 0xcd5), c.eip);
    for (size_t i = 0; i < m.mem.size(); i++) if (i < 0x1000 || i >= 0x1020) if (m.mem[i] != static_cast<u8>((i * 2654435761u) >> 13)) std::printf(" %zx:%02x", i, m.mem[i]);
    std::puts("");
  }
}
