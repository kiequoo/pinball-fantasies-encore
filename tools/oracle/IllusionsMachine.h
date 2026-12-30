#pragma once
// The referee's machine for Pinball Illusions (docs/illusions.md, docs/own-engine.md): just enough of a PC for ILLUSION.386 to
// run as it did in 1995: a 386 with selectors (Cpu32), memory, the VGA, and pMAX's services (int 92h, 93h, 94h) done by hand,
// with the library read from the game's own ILLUSION.EXE. What the original's sound set-up would ask is answered from the
// app's own options (Config), not by running it.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Cpu32.h"
#include "Vga.h"
#include "data/PmaxLibrary.h"

namespace oracle32 {

namespace detail {
constexpr u32 kMemory = 64u << 20;  ///< the machine's memory
constexpr u32 kImageBase = 0x100000;
constexpr u32 kCommandLine = 0x80000;
constexpr u64 kInstructionsPerSecond = 30'000'000;  ///< the machine's speed, as far as the timer goes
constexpr u32 kTransfer = 0x70000;  ///< the real-mode transfer buffer

std::vector<u8> slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw CpuError("cannot read " + path);
  return {std::istreambuf_iterator<char>(f), {}};
}
u32 le32(const std::vector<u8>& d, size_t at) { return d[at] | d[at + 1] << 8 | d[at + 2] << 16 | u32{d[at + 3]} << 24; }
}  // namespace detail
using namespace detail;

class IllusionsMachine : public Bus {
 public:
  /// The app's own options, which the original asks its set-up utility for.
  struct Config {
    std::string soundDriver = "NOSOUND";  ///< the sound driver of the library to load (NOSOUND, SB16, ...)
  };

  IllusionsMachine(const std::filesystem::path& gameDir, const Config& config) : config_(config), mem_(kMemory) {
    auto lib = encore::PmaxLibrary::open(gameDir);
    if (!lib) throw CpuError("no ILLUSION.EXE with its library in " + gameDir.string());
    library_ = std::move(*lib);
  }

  u8 read(u32 a) override {
    if (a >= 0xa0000 && a < 0xb0000) return vga.read(a - 0xa0000);
    if (a >= mem_.size()) throw CpuError("memory read outside");
    return mem_[a];
  }
  void write(u32 a, u8 v) override {
    if (a >= 0xa0000 && a < 0xb0000) { vga.write(a - 0xa0000, v); return; }
    if (a >= mem_.size()) throw CpuError("memory write outside");
    mem_[a] = v;
  }
  u32 portIn(u16 port, int size) override {
    if (size > 1) { u32 v = 0; for (int i = 0; i < size; i++) v |= portIn(static_cast<u16>(port + i), 1) << (8 * i); return v; }
    if (port >= oracle::vgaPort::first && port <= oracle::vgaPort::last) return vga.portIn(port);
    std::fprintf(stderr, "in  %04x\n", port);
    return 0xff;
  }
  void portOut(u16 port, u32 v, int size) override {
    if (size > 1) { for (int i = 0; i < size; i++) portOut(static_cast<u16>(port + i), (v >> (8 * i)) & 0xff, 1); return; }
    if (port == 0x43) { pitHigh_ = false; return; }  // the timer's command: the next two writes to 40h are the divisor
    if (port == 0x40) {
      if (!pitHigh_) pitDivisor_ = (pitDivisor_ & 0xff00) | (v & 0xff); else pitDivisor_ = (pitDivisor_ & 0xff) | ((v & 0xff) << 8);
      pitHigh_ = !pitHigh_;
      return;
    }
    if (port == 0x21 || port == 0xa1 || port == 0x20 || port == 0xa0 || port == 0x61) return;  // the interrupt controller and the speaker port: nothing to answer yet
    if (port >= oracle::vgaPort::first && port <= oracle::vgaPort::last) { vga.portOut(port, static_cast<u8>(v)); return; }
    std::fprintf(stderr, "out %04x,%02x\n", port, v);
  }

  bool interrupt(u8 n) override {
    auto& r = cpu.r;
    const u8 ah = r[Cpu32::EAX] >> 8 & 255;
    if (n == 0xfd && ah == 3) { std::fputc(r[Cpu32::EBX] & 255, stderr); return true; }
    if (n == 0x21 && ah == 9) {  // print $-terminated string at ds:edx
      std::string s;
      for (u32 o = r[Cpu32::EDX]; read8(o) != '$' && s.size() < 500; o++) s += static_cast<char>(read8(o));
      std::fprintf(stderr, "[print] %s\n", s.c_str());
      return true;
    }
    if (n == 0x21 && ah == 0x4c) { std::fprintf(stderr, "[exit %d]\n", r[Cpu32::EAX] & 255); cpu.halted = true; return true; }
    if (service(n, ah)) return true;
    std::fprintf(stderr, "int %02x ah=%02x  eax=%08x ebx=%08x ecx=%08x edx=%08x esi=%08x edi=%08x  at %s\n", n, ah, r[0], r[3], r[1], r[2], r[6], r[7], cpu.where().c_str());
    return false;
  }

  /// pMAX's services (int 92h, 93h, 94h), as the programs that call them use them. True if done.
  bool service(u8 n, u8 ah) {
    auto& r = cpu.r;
    auto carry = [&](bool on) { cpu.setFlag(Cpu32::CF, on); };
    if (n >= 0x92 && n <= 0x94) carry(false);  // a service that works leaves carry clear; one that fails sets it
    auto log = [&](const char* what) { std::fprintf(stderr, "[%02x:%02x %s]\n", n, ah, what); };
    if (n == 0x92 && ah == 0x0b) {  // memory figures: the program wants the four to add up to over 3 MB
      log("free memory");
      r[Cpu32::EAX] = 0x100000; r[Cpu32::EBX] = 0x400000; r[Cpu32::ECX] = 0x100000; r[Cpu32::EDX] = 0x100000;
      return true;
    }
    if (n == 0x93 && ah == 0x11) {  // the command line: a selector and an offset of a text ending in 0
      log("command line");
      mem_[kCommandLine] = 0;
      r[Cpu32::EAX] = cpu.makeSelector(0, 0xfffff, true, false);
      r[Cpu32::EDX] = kCommandLine;
      return true;
    }
    if (n == 0x94 && ah == 0x08) {  // the name of the program's own file (the library); carry set if it cannot be opened
      log(("library: '" + cstr(Cpu32::DS, r[Cpu32::EDX]) + "'").c_str());
      carry(false);
      return true;
    }
    if (n == 0x94 && ah == 0x07) {
      log(("94:07 name: '" + cstr(Cpu32::DS, r[Cpu32::EDX]) + "'").c_str());
      carry(false);
      return true;
    }
    if (n == 0x93 && ah == 0x15) {  // a two-letter id the program branches on ('VS', 'GR', 'GS'); not yet known what of
      log("id");
      r[Cpu32::EAX] = 0x5356;
      return true;
    }
    if (n == 0x94 && ah == 0x05) {  // the sound driver's file name, as the sound set-up would have saved it: written at ds:edx (our config says which)
      const std::string name = config_.soundDriver + ".SDR";
      log(("sound driver file name '" + name + "' to " + hex(r[Cpu32::EDX])).c_str());
      for (std::size_t i = 0; i <= name.size(); i++) cpu.write8(Cpu32::DS, r[Cpu32::EDX] + static_cast<u32>(i), i < name.size() ? static_cast<u8>(name[i]) : 0);
      carry(false);
      return true;
    }
    if (n == 0x94 && ah == 0x01) {  // loads a file of the library whole into a segment of its own: its selector in ax; carry if there is none
      const std::string name = cstr(Cpu32::DS, r[Cpu32::EDX]);  // (esi names what the segment is for: 'Sound Driver', 'Main Program')
      const auto data = file(name);
      log(("load '" + name + "' as '" + cstr(Cpu32::DS, r[Cpu32::ESI]) + "'" + (data ? "" : " (not found)")).c_str());
      if (!data) { carry(true); return true; }
      const u32 at = allocate(static_cast<u32>(data->size()));
      std::memcpy(&mem_[at], data->data(), data->size());
      r[Cpu32::EAX] = cpu.makeSelector(at, static_cast<u32>(data->size()) - 1, true, false);
      carry(false);
      return true;
    }
    if (n == 0x92 && ah == 0x05) { log("free a segment"); return true; }
    if (n == 0x93 && ah == 0x0c) {  // a selector over the first megabyte (the video memory is in it)
      log("selector of low memory");
      if (!lowSel_) lowSel_ = cpu.makeSelector(0, 0xfffff, true, false);
      r[Cpu32::EAX] = lowSel_;
      return true;
    }
    if (n == 0x2f && (r[Cpu32::EAX] & 0xffff) == 0x1510) {  // MSCDEX: a request to the CD driver, in es:bx (the transfer buffer): answered "done"
      const u32 request = kTransfer + (r[Cpu32::EBX] & 0xffff);
      log(("CD request command " + hex(mem_[request + 2])).c_str());
      mem_[request + 3] = 0; mem_[request + 4] = 0x01;
      return true;
    }
    if (n == 0x2f && (r[Cpu32::EAX] & 0xffff) == 0x1500) {  // MSCDEX: how many CD-ROM drives, and the first one's letter (the original played its music from the disc)
      log("one CD drive, D:");
      r[Cpu32::EBX] = 1; r[Cpu32::ECX] = 3;
      return true;
    }
    if (n == 0x10) {  // BIOS video: answered as if it all worked
      if (ah == 0 && (r[Cpu32::EAX] & 255) == 0x13) vga.setMode(0x13);
      log(("video ax=" + hex(r[Cpu32::EAX] & 0xffff) + " bx=" + hex(r[Cpu32::EBX] & 0xffff)).c_str());
      if (ah == 0x4f) r[Cpu32::EAX] = 0x4f;
      if (ah == 0x0f) r[Cpu32::EAX] = (r[Cpu32::EAX] & ~0xffffu) | 0x5003;
      return true;
    }
    if (n == 0x16) {  // keyboard: the keys the set-up is to be given
      static const u16 keys[] = {0x1c0d, 0x1c0d, 0x1c0d, 0x1c0d, 0x1c0d, 0x1c0d, 0x011b};
      const u16 k = keyIndex_ < sizeof keys / sizeof *keys ? keys[keyIndex_++] : 0x011b;
      log(("key " + hex(k)).c_str());
      if (ah == 0) r[Cpu32::EAX] = k;
      else if (ah == 1) { cpu.setFlag(Cpu32::ZF, false); r[Cpu32::EAX] = k; }
      return true;
    }
    if (n == 0x93 && (ah == 0x06 || ah == 0x07)) {  // a selector over the text screen's memory (6 mono, 7 colour)
      log("text screen selector");
      r[Cpu32::EAX] = cpu.makeSelector(ah == 6 ? 0xb0000 : 0xb8000, 0x7fff, true, false);
      return true;
    }
    if (n == 0x92 && (ah == 0x01 || ah == 0x06)) {  // a block of memory, ebx bytes, named by the text at ds:esi: its linear address in eax
      const u32 at = allocate(r[Cpu32::EBX]);
      std::memset(&mem_[at], 0, r[Cpu32::EBX]);
      log(("memory " + hex(r[Cpu32::EBX]) + " '" + cstr(Cpu32::DS, r[Cpu32::ESI]) + "' at " + hex(at)).c_str());
      r[Cpu32::EAX] = at;
      return true;
    }
    if (n == 0x92 && ah == 0x08) { log("interrupts held/released (bl)"); return true; }
    if (n == 0x92 && (ah == 0x04 || ah == 0x0a)) {  // a block of ebx bytes with a selector of its own (named by esi if not 0): the selector in eax
      const u32 at = allocate(r[Cpu32::EBX]);
      std::memset(&mem_[at], 0, r[Cpu32::EBX]);
      log(("block " + hex(r[Cpu32::EBX]) + " at " + hex(at)).c_str());
      r[Cpu32::EAX] = cpu.makeSelector(at, r[Cpu32::EBX] - 1, true, false);
      return true;
    }
    if (n == 0x93 && ah == 0x05) {  // a selector over the video memory at A0000 (64 KB)
      log("video memory selector");
      if (!vramSel_) vramSel_ = cpu.makeSelector(0xa0000, 0xffff, true, false);
      r[Cpu32::EAX] = vramSel_;
      return true;
    }
    if (n == 0x93 && ah == 0x13) {  // the transfer buffer for real-mode calls (BIOS and DOS services): its selector in eax, its segment in bx
      log("real-mode transfer buffer");
      if (!bufferSel_) bufferSel_ = cpu.makeSelector(kTransfer, 0xffff, true, false);
      r[Cpu32::EAX] = bufferSel_;
      r[Cpu32::EBX] = kTransfer >> 4;
      return true;
    }
    if (n == 0x93 && ah == 0x08) {  // a new selector for the segment in bx with the access rights in dx (0x409a: 32-bit code): the loaded driver or table made callable
      const unsigned index = (r[Cpu32::EBX] & 0xffff) >> 3;
      if (index >= cpu.gdt.size()) throw CpuError("93:08 of no segment");
      const Descriptor d = cpu.gdt[index];
      const bool code = (r[Cpu32::EDX] & 0x08) != 0;
      log(("make selector " + hex(r[Cpu32::EBX] & 0xffff) + " access " + hex(r[Cpu32::EDX] & 0xffff)).c_str());
      r[Cpu32::EAX] = cpu.makeSelector(d.base, d.limit, (r[Cpu32::EDX] & 0x4000) != 0, code);
      return true;
    }
    if (n == 0x93 && ah == 0x0b) {  // the linear address a selector (bx) starts at, in eax
      const unsigned index = (r[Cpu32::EBX] & 0xffff) >> 3;
      if (index >= cpu.gdt.size()) throw CpuError("93:0b of no segment");
      r[Cpu32::EAX] = cpu.gdt[index].base;
      return true;
    }
    if (n == 0x93 && (ah == 0x03 || ah == 0x04 || ah == 0x09)) {  // the handler of a hardware interrupt (bl: the IRQ): 3 gets it into es:edx, 4 sets it from es:edx, 9 unmasks it
      const unsigned irq = r[Cpu32::EBX] & 0xff;
      if (irq >= 16) throw CpuError("an IRQ above 15");
      if (ah == 0x03) { r[Cpu32::EDX] = handler_[irq].off; cpu.setSelector(Cpu32::ES, handler_[irq].sel ? handler_[irq].sel : cpu.sel[Cpu32::DS]); }
      else if (ah == 0x04) { handler_[irq] = {cpu.sel[Cpu32::ES], r[Cpu32::EDX]}; }
      log(("irq " + hex(irq) + (ah == 3 ? " handler read" : ah == 4 ? " handler set" : " enabled") + " " + hex(handler_[irq].sel) + ":" + hex(handler_[irq].off)).c_str());
      return true;
    }
    if (n == 0x92 && ah == 0x02) { log("free memory"); return true; }
    (void)carry;
    return false;
  }

  std::string cstr(int seg, u32 off) {
    std::string out;
    for (int i = 0; i < 300; i++) { const u8 c = cpu.read8(seg, off + i); if (!c) break; out += static_cast<char>(c); }
    return out;
  }
  u32 allocate(u32 size) {
    const u32 at = heap_;
    heap_ += (size + 0xfff) & ~0xfffu;
    if (heap_ > kMemory) throw CpuError("out of memory");
    return at;
  }
  /// A file of the library by the name the program gives (any case, backslashes).
  std::optional<std::vector<u8>> file(const std::string& name) { return library_->read(name); }
  static std::string hex(u32 v) { char b[16]; std::snprintf(b, sizeof b, "%x", v); return b; }
  u8 read8(u32 ds_off) { return cpu.read8(Cpu32::DS, ds_off); }

  void load() {
    const auto main386 = library_->read("ILLUSION.386");
    if (!main386) throw CpuError("the library has no ILLUSION.386");
    const auto& file = *main386;
    const u32 codeSize = le32(file, 4), nSeg = file[9], loadBytes = le32(file, 10), entry = le32(file, 0xe);
    const unsigned nReloc = file[0x12] | file[0x13] << 8;
    const size_t imageAt = 0x14 + 8 * nSeg;
    std::memcpy(&mem_[kImageBase], &file[imageAt], loadBytes);
    // Selectors, in the order the stub makes them: the code, then each further segment of the table.
    sels_.push_back(cpu.makeSelector(kImageBase, codeSize - 1, true, true));
    for (unsigned i = 0; i < nSeg; i++) {
      const u32 off = le32(file, 0x14 + 8 * i), size = le32(file, 0x18 + 8 * i);
      sels_.push_back(cpu.makeSelector(kImageBase + off, size ? size - 1 : 0xffffffff, true, false));
    }
    for (unsigned i = 0; i < nReloc; i++) {
      const size_t at = imageAt + loadBytes + 5 * i;
      const u32 where = le32(file, at);
      const u8 seg = file[at + 4];
      const u16 s = sels_[seg + 1];
      mem_[kImageBase + where] = s & 255;
      mem_[kImageBase + where + 1] = s >> 8;
    }
    flat_ = cpu.makeSelector(0, 0xffffffff, true, false);
    cpu.setSelector(Cpu32::CS, sels_[0]);
    for (int g : {Cpu32::DS, Cpu32::ES, Cpu32::FS, Cpu32::GS, Cpu32::SS}) cpu.setSelector(g, flat_);
    cpu.r[Cpu32::ESP] = kImageBase - 0x1000;
    mem_[0x463] = 0xd4; mem_[0x464] = 0x03;  // BIOS data: the colour video card's port
    cpu.eip = entry;
    // Coverage: every address an instruction was run at.
    cpu.trace = [this](u16, u32 eip) { covered_[eip] = 1; };
  }

  /// Runs `limit` instructions, delivering the timer's interrupt (IRQ 0) at the rate the program set it to, counting the
  /// instructions as time: kInstructionsPerSecond of them a second, so a run is the same every time.
  void run(u64 limit) {
    try {
      u64 done = 0;
      while (done < limit && !cpu.halted) {
        const u64 slice = std::min<u64>(2000, limit - done);
        cpu.run(slice);
        done += slice;
        timerClock_ += slice * 1193182;
        const u64 period = static_cast<u64>(pitDivisor_ ? pitDivisor_ : 65536) * kInstructionsPerSecond;
        while (timerClock_ >= period) {
          timerClock_ -= period;
          if (handler_[0].sel && cpu.flag(Cpu32::IF)) {
            interrupted_[cpu.eip]++; cpu.callFar(handler_[0].sel, handler_[0].off, 5'000'000, true); ticks_++; }
        }
      }
    } catch (const CpuError& e) {
      std::fprintf(stderr, "stopped: %s\nlast instructions:\n%s", e.what(), cpu.history().c_str());
    }
    if (std::getenv("ENCORE_WHERE")) {
      std::vector<std::pair<u64, u32>> top;
      for (auto& [at, n] : interrupted_) top.push_back({n, at});
      std::sort(top.rbegin(), top.rend());
      for (size_t i = 0; i < top.size() && i < 6; i++) std::fprintf(stderr, "time spent at %08x: %llu ticks\n", top[i].second, static_cast<unsigned long long>(top[i].first));
    }
    if (false) std::fprintf(stderr, "last instructions:\n%s", cpu.history().c_str());
    std::fprintf(stderr, "%llu instructions, %zu addresses covered, %llu timer ticks\n", static_cast<unsigned long long>(cpu.executed), covered_.size(), static_cast<unsigned long long>(ticks_));
  }

  Cpu32 cpu{*this};
  oracle::Vga vga;

 private:
  Config config_;
  std::optional<encore::PmaxLibrary> library_;
  std::vector<u8> mem_;
  std::vector<u16> sels_;
  u16 flat_ = 0;
  std::map<u32, u8> covered_;
  u32 heap_ = 0x1000000;
  u16 lowSel_ = 0, vramSel_ = 0, bufferSel_ = 0;
  struct Far { u16 sel = 0; u32 off = 0; };
  Far handler_[16];
  u32 pitDivisor_ = 0;
  bool pitHigh_ = false;
  u64 timerClock_ = 0, ticks_ = 0;
  std::map<u32, u64> interrupted_;  ///< where the timer interrupt found the program: what it spends its time on
  unsigned keyIndex_ = 0;
};


}  // namespace oracle32
