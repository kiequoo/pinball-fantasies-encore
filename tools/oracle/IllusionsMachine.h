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
#include "data/PmaxLibrary.h"

namespace oracle32 {

namespace detail {
constexpr u32 kMemory = 64u << 20;  ///< the machine's memory
constexpr u32 kImageBase = 0x100000;
constexpr u32 kCommandLine = 0x80000;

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

  u8 read(u32 a) override { if (a >= mem_.size()) throw CpuError("memory read outside"); return mem_[a]; }
  void write(u32 a, u8 v) override { if (a >= mem_.size()) throw CpuError("memory write outside"); mem_[a] = v; }
  u32 portIn(u16 port, int) override {
    if (port == 0x3da) { vgaStatus_ = (vgaStatus_ + 1) % 8; return vgaStatus_ < 2 ? 8 : vgaStatus_ < 4 ? 1 : 0; }  // retrace, then blanking, as it cycles
    std::fprintf(stderr, "in  %04x\n", port);
    return 0xff;
  }
  void portOut(u16 port, u32 v, int) override { std::fprintf(stderr, "out %04x,%02x\n", port, v); }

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
    if (n == 0x94 && ah == 0x05) {  // the sound set-up's record at ds:edx: what the app's own options say (here: no sound card)
      log(("sound config into " + hex(r[Cpu32::EDX])).c_str());
      for (int i = 0; i < 0x40; i++) cpu.write8(Cpu32::DS, r[Cpu32::EDX] + i, 0);
      carry(false);
      return true;
    }
    if (n == 0x94 && ah == 0x01) {  // loads a file of the library whole into a segment of its own: its selector in ax; carry if there is none
      const std::string name = cstr(Cpu32::DS, r[Cpu32::ESI]);
      const auto data = file(name);
      log(("load '" + name + "'" + (data ? "" : " (not found)")).c_str());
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
    if (n == 0x10) {  // BIOS video: answered as if it all worked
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

  void run(u64 limit) {
    try {
      cpu.run(limit);
    } catch (const CpuError& e) {
      std::fprintf(stderr, "stopped: %s\nlast instructions:\n%s", e.what(), cpu.history().c_str());
    }
    std::fprintf(stderr, "%llu instructions, %zu addresses covered\n", static_cast<unsigned long long>(cpu.executed), covered_.size());
  }

  Cpu32 cpu{*this};

 private:
  Config config_;
  std::optional<encore::PmaxLibrary> library_;
  std::vector<u8> mem_;
  std::vector<u16> sels_;
  u16 flat_ = 0;
  std::map<u32, u8> covered_;
  u32 heap_ = 0x1000000;
  u16 lowSel_ = 0;
  unsigned vgaStatus_ = 0;
  unsigned keyIndex_ = 0;
};


}  // namespace oracle32
