// The referee's 386 (tools/oracle/Cpu32): the instructions Pinball Illusions' code uses, on small programs. It was also checked
// against Unicorn on random instructions (tools/oracle/test/cpu32-diff.py); these keep the main cases in the unit tests.
#include <cstring>
#include <vector>

#include "Cpu32.h"
#include "Test.h"

using namespace oracle32;

namespace {
struct Flat : Bus {
  std::vector<u8> mem = std::vector<u8>(0x20000);
  u8 read(u32 a) override { return a < mem.size() ? mem[a] : 0; }
  void write(u32 a, u8 v) override { if (a < mem.size()) mem[a] = v; }
  u32 portIn(u16, int) override { return 0; }
  void portOut(u16, u32, int) override {}
  bool interrupt(u8) override { return false; }
};

/// Runs `code` (32-bit, flat) from 0x1000 for `steps` instructions.
struct Run {
  Flat bus;
  Cpu32 cpu{bus};
  Run(const std::vector<u8>& code, int steps) {
    std::memcpy(&bus.mem[0x1000], code.data(), code.size());
    cpu.setSelector(Cpu32::CS, cpu.makeSelector(0, 0xffffffff, true, true));
    const u16 d = cpu.makeSelector(0, 0xffffffff, true, false);
    for (int g : {Cpu32::DS, Cpu32::ES, Cpu32::SS, Cpu32::FS, Cpu32::GS}) cpu.setSelector(g, d);
    cpu.r[Cpu32::ESP] = 0x10000;
    cpu.eip = 0x1000;
    for (int i = 0; i < steps; i++) cpu.step();
  }
};
}  // namespace

TEST(cpu32_adds_and_sets_the_flags) {
  Run r({0xb8, 0xff, 0xff, 0xff, 0x7f, 0x05, 0x01, 0, 0, 0}, 2);  // mov eax,7fffffff ; add eax,1
  CHECK_EQ(r.cpu.r[Cpu32::EAX], 0x80000000u);
  CHECK(r.cpu.flag(Cpu32::OF) && r.cpu.flag(Cpu32::SF) && !r.cpu.flag(Cpu32::CF) && !r.cpu.flag(Cpu32::ZF));
}

TEST(cpu32_runs_16_bit_operands_in_a_32_bit_segment) {
  Run r({0xb8, 0x78, 0x56, 0x34, 0x12, 0x66, 0x05, 0xff, 0xff}, 2);  // mov eax,12345678 ; add ax,ffff
  CHECK_EQ(r.cpu.r[Cpu32::EAX], 0x12345677u);
  CHECK(r.cpu.flag(Cpu32::CF));
}

TEST(cpu32_calls_returns_and_uses_the_stack) {
  // call +5 ; (mov ebx,1) ; hlt-like jmp$ ; at +5: mov ecx,7 ; ret
  Run r({0xe8, 0x05, 0, 0, 0, 0xbb, 1, 0, 0, 0, 0xb9, 7, 0, 0, 0, 0xc3}, 4);  // call, mov ecx, ret, mov ebx
  CHECK_EQ(r.cpu.r[Cpu32::ECX], 7u);
  CHECK_EQ(r.cpu.r[Cpu32::EBX], 1u);
  CHECK_EQ(r.cpu.r[Cpu32::ESP], 0x10000u);
}

TEST(cpu32_multiplies_and_divides) {
  Run r({0xb8, 0x10, 0x27, 0, 0, 0xb9, 0x10, 0x27, 0, 0, 0xf7, 0xe1,  // mov eax,10000 ; mov ecx,10000 ; mul ecx
         0xb9, 0x07, 0, 0, 0, 0xf7, 0xf1}, 5);                        // mov ecx,7 ; div ecx
  CHECK_EQ(r.cpu.r[Cpu32::EAX], 100000000u / 7u);
  CHECK_EQ(r.cpu.r[Cpu32::EDX], 100000000u % 7u);
}

TEST(cpu32_moves_strings_with_rep) {
  Run r({0xbe, 0x00, 0x20, 0, 0, 0xbf, 0x00, 0x30, 0, 0, 0xb9, 4, 0, 0, 0, 0xf3, 0xa5}, 4);  // esi=2000, edi=3000, ecx=4, rep movsd
  CHECK_EQ(r.cpu.r[Cpu32::ECX], 0u);
  CHECK_EQ(r.cpu.r[Cpu32::EDI], 0x3010u);
}

TEST(cpu32_loads_a_segment_and_checks_its_limit) {
  Run r({0xb8, 0, 0, 0, 0, 0x8e, 0xd8}, 1);  // mov eax,0 (the selector is made after) -- only the setup runs
  const u16 small = r.cpu.makeSelector(0x5000, 0xff, true, false);
  r.cpu.setSelector(Cpu32::ES, small);
  r.bus.mem[0x5010] = 0x42;
  CHECK_EQ(r.cpu.read8(Cpu32::ES, 0x10), 0x42);
  bool threw = false;
  try { r.cpu.read8(Cpu32::ES, 0x100); } catch (const CpuError&) { threw = true; }
  CHECK(threw);
}
