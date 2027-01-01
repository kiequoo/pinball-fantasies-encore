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
#include <unordered_map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Cpu32.h"
#include "engine/illusions/VgaPicture.h"
#include "SoundBlaster.h"
#include "Vga.h"
#include "data/PmaxLibrary.h"
#include "engine/illusions/Routines.h"

namespace oracle32 {

namespace detail {
constexpr u32 kMemory = 64u << 20;  ///< the machine's memory
constexpr u32 kImageBase = 0x100000;
constexpr u32 kCommandLine = 0x80000;
constexpr u64 kInstructionsPerSecond = 18'000'000;  ///< the machine's speed, as far as the timer goes
constexpr u32 kTransfer = 0x70000;  ///< the real-mode transfer buffer

inline std::vector<u8> slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw CpuError("cannot read " + path);
  return {std::istreambuf_iterator<char>(f), {}};
}
inline u32 le32(const std::vector<u8>& d, size_t at) { return d[at] | d[at + 1] << 8 | d[at + 2] << 16 | u32{d[at + 3]} << 24; }
}  // namespace detail
using namespace detail;

class IllusionsMachine : public Bus {
 public:
  /// The app's own options, which the original asks its set-up utility for.
  struct Config {
    std::string soundDriver = "NOSOUND";  ///< the sound driver of the library to load (NOSOUND, SB16, ...)
    bool skipRetraceWaits = false;         ///< a spin on the retrace flag (3da) jumps the clock to the retrace: the same program, in a fraction of the time (for starting a table)
    std::vector<std::string> replace;      ///< routines of ours that stand in for the original's (the same as ENCORE_REPLACE=name,...), for a quicker start
    int table = 0;                         ///< 1 to 4: the table to open at once, as the chooser would say (0: the game asks)
  };

  IllusionsMachine(const std::filesystem::path& gameDir, const Config& config) : config_(config), mem_(kMemory) {
    sb.clock = [this] { return now(); };
    sb.memory = [this](u32 a) -> u8 { return a < mem_.size() ? mem_[a] : 0; };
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
    if (watch_ && a >= watch_ && a < watch_ + 4 && mem_[a] != v) {  // ENCORE_WATCH: who writes this place
      std::fprintf(stderr, "write %x: %02x -> %02x by %04x:%08x ds %04x es %04x fs %04x gs %04x(base %x) edi %x ebx %x esi %x\n", a, mem_[a], v, cpu.sel[Cpu32::CS], cpu.startEip(), cpu.sel[Cpu32::DS], cpu.sel[Cpu32::ES], cpu.sel[Cpu32::FS], cpu.sel[Cpu32::GS], cpu.desc[Cpu32::GS].base, cpu.r[Cpu32::EDI], cpu.r[Cpu32::EBX], cpu.r[Cpu32::ESI]);
      if (v == 0x25) for (const auto& st : ring_) std::fprintf(stderr, "  step %04x:%08x esp %08x\n", st.sel, st.eip, st.esp);
    }
    if ((checking_ || undoing_) && a >= kImageBase) undo_.push_back({a, mem_[a]});
    if (!writers_.empty() && mem_[a] != v) { const auto w = writers_.find(a); if (w != writers_.end()) w->second = cpu.desc[Cpu32::CS].base == kImageBase ? cpu.startEip() : 0xfffffff0u; }
    mem_[a] = v;
  }
  u32 portIn(u16 port, int size) override {
    if (size > 1) { u32 v = 0; for (int i = 0; i < size; i++) v |= portIn(static_cast<u16>(port + i), 1) << (8 * i); return v; }
    if (port == 0x40) { const u32 v = latchRead_ == 0 ? latched_ & 0xff : latched_ >> 8; latchRead_ ^= 1; return v; }
    if (port == 0x3da && config_.skipRetraceWaits && spinsOnRetrace() && !(retraceStatus() & 8)) {
      const u64 frame = 1193182 / 70, position = now() % frame, target = 412 * frame / 449 + 1;
      const u64 wait = position < target ? target - position : frame - position + target;
      cpu.executed += wait * kInstructionsPerSecond / 1193182 + 1;
    }
    if (port == 0x3da) { vga.portIn(port); return retraceStatus(); }  // (reading it also resets the attribute controller's flip-flop)
    if (port >= oracle::vgaPort::first && port <= oracle::vgaPort::last) return vga.portIn(port);
    if (sb.handles(port)) return sb.portIn(port);
    if (port == 0x60) return lastKey_;
    if (port == 0x64) return 0;
    std::fprintf(stderr, "in  %04x\n", port);
    return 0xff;
  }
  void portOut(u16 port, u32 v, int size) override {
    if (size > 1) { for (int i = 0; i < size; i++) portOut(static_cast<u16>(port + i), (v >> (8 * i)) & 0xff, 1); return; }
    if (port == 0x87 && std::getenv("ENCORE_WHERE")) { std::fprintf(stderr, "page register 87 <- %x; steps:", v); for (const auto& st : ring_) std::fprintf(stderr, " %x", st.eip); std::fprintf(stderr, "\n"); }
    if (sb.handles(port)) { sb.portOut(port, v); return; }
    if (port == 0x43) {  // the timer's command: channel 0 only. Access 0 latches the counter; else the mode, and the divisor's two bytes follow on 40h
      if ((v >> 6) != 0) return;
      if (((v >> 4) & 3) == 0) { latched_ = counter(); latchRead_ = 0; return; }
      pitMode_ = (v >> 1) & 7;
      if (pitMode_ >= 6) pitMode_ -= 4;
      pitHigh_ = false;
      return;
    }
    if (port == 0x40) {
      if (!pitHigh_) { pitDivisor_ = (pitDivisor_ & 0xff00) | (v & 0xff); pitHigh_ = true; return; }
      pitDivisor_ = (pitDivisor_ & 0xff) | ((v & 0xff) << 8);
      pitHigh_ = false;
      pitReload_ = pitDivisor_ ? pitDivisor_ : 65536;
      pitLoad_ = now();
      pitNext_ = pitLoad_ + pitReload_;
      pitArmed_ = true;
      if (std::getenv("ENCORE_WHERE")) { pitLog_.push_back("t=" + std::to_string(now()) + " mode " + std::to_string(pitMode_) + " reload " + std::to_string(pitReload_)); if (pitLog_.size() > 12) pitLog_.erase(pitLog_.begin()); }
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
      const u32 at = allocate(static_cast<u32>(data->size()) + 0x1000);
      std::memcpy(&mem_[at], data->data(), data->size());
      r[Cpu32::EAX] = cpu.makeSelector(at, ((static_cast<u32>(data->size()) + 0xfff) & ~0xfffu) + 0xfff, true, false);
      r[Cpu32::EDX] = static_cast<u32>(data->size());  // (and the file's size in edx)
      log(("  its selector " + hex(r[Cpu32::EAX]) + " at " + hex(at) + " size " + hex(static_cast<u32>(data->size()))).c_str());
      carry(false);
      return true;
    }
    if (n == 0x92 && ah == 0x05) { log("free a segment"); return true; }
    if (n == 0x93 && ah == 0x0c) {  // a flat selector over all memory (linear addresses; the BIOS data and the video memory are in it)
      log("selector of low memory");
      if (!lowSel_) lowSel_ = cpu.makeSelector(0, 0xffffffff, true, false);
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
      if (ah == 0) { videoMode = static_cast<u8>(r[Cpu32::EAX] & 255); if (videoMode == 0x13) vga.setMode(0x13); }
      log(("at frame " + std::to_string(frames(now())) + " video ax=" + hex(r[Cpu32::EAX] & 0xffff) + " bx=" + hex(r[Cpu32::EBX] & 0xffff)).c_str());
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
    if (n == 0x92 && (ah == 0x01 || ah == 0x06 || ah == 0x09)) {  // a block of memory, ebx bytes, named by the text at ds:esi: its linear address in eax
      const u32 at = allocate(r[Cpu32::EBX] + 0x1000);  // (a page of slack: the program reads a little past the end of what it asked for)
      std::memset(&mem_[at], 0, r[Cpu32::EBX]);
      log(("memory " + hex(r[Cpu32::EBX]) + " '" + cstr(Cpu32::DS, r[Cpu32::ESI]) + "' at " + hex(at)).c_str());
      r[Cpu32::EAX] = at;
      return true;
    }
    if (n == 0x92 && ah == 0x08) { log("interrupts held/released (bl)"); return true; }
    if (n == 0x92 && (ah == 0x04 || ah == 0x07 || ah == 0x0a)) {  // a block of ebx bytes with a selector of its own (named by esi if not 0): the selector in eax
      const u32 at = allocate(r[Cpu32::EBX] + 0x1000);  // (a page of slack: the program reads a little past the end of what it asked for)
      std::memset(&mem_[at], 0, r[Cpu32::EBX]);
      log(("block " + hex(r[Cpu32::EBX]) + " at " + hex(at)).c_str());
      r[Cpu32::EAX] = cpu.makeSelector(at, ((r[Cpu32::EBX] + 0xfff) & ~0xfffu) + 0xfff, true, false);
      log(("  its selector " + hex(r[Cpu32::EAX])).c_str());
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
      log(("make selector " + hex(r[Cpu32::EBX] & 0xffff) + " access " + hex(r[Cpu32::EDX] & 0xffff) + " (base " + hex(d.base) + ", " + (d.big ? "32" : "16") + "-bit)").c_str());
      // access 0: a plain alias of the segment (the program makes one of its own code to jump through)
      r[Cpu32::EAX] = (r[Cpu32::EDX] & 0xffff) == 0 ? cpu.makeSelector(d.base, d.limit, d.big, d.code) : cpu.makeSelector(d.base, d.limit, (r[Cpu32::EDX] & 0x4000) != 0, code);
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
      if (ah == 0x03) {  // (one never set is the system's own: here a stub that sends the end of interrupt and returns, which a program may put back later)
        if (!handler_[irq].sel) {
          if (!stubSel_) { const u32 at = allocate(16); const u8 code[] = {0x50, 0xb0, 0x20, 0xe6, 0x20, 0x58, 0xcf}; std::memcpy(&mem_[at], code, sizeof code); stubSel_ = cpu.makeSelector(at, 15, true, true); }
          handler_[irq] = {stubSel_, 0};
        }
        r[Cpu32::EDX] = handler_[irq].off;
        cpu.setSelector(Cpu32::ES, handler_[irq].sel);
      }
      else if (ah == 0x04) { handler_[irq] = {cpu.sel[Cpu32::ES], r[Cpu32::EDX]}; }
      log(("irq " + hex(irq) + (ah == 3 ? " handler read" : ah == 4 ? " handler set" : " enabled") + " " + hex(handler_[irq].sel) + ":" + hex(handler_[irq].off)).c_str());
      return true;
    }
    if (n == 0x93 && ah == 0x14) {  // the segment in bx is changed in place to the access rights in cx (0x9a: code; 0x409a: 32-bit code)
      const unsigned index = (r[Cpu32::EBX] & 0xffff) >> 3;
      if (index >= cpu.gdt.size()) throw CpuError("93:14 of no segment");
      cpu.gdt[index].code = (r[Cpu32::ECX] & 0x08) != 0;
      cpu.gdt[index].big = (r[Cpu32::ECX] & 0x4000) != 0;
      log(("segment " + hex(r[Cpu32::EBX] & 0xffff) + " becomes " + (cpu.gdt[index].big ? "32" : "16") + "-bit code").c_str());
      return true;
    }
    if (n == 0x93 && ah == 0x12) {  // the DOS environment: a flat selector in eax and the offset of its strings in edx (an empty one: the list ends at once)
      if (!lowSel_) lowSel_ = cpu.makeSelector(0, 0xffffffff, true, false);
      if (!envAt_) { envAt_ = allocate(16); std::memset(&mem_[envAt_], 0, 16); }
      r[Cpu32::EAX] = lowSel_;
      r[Cpu32::EDX] = envAt_;
      log("environment");
      return true;
    }
    if (n == 0x93 && ah == 0x0d) { log("release a selector (the sound driver's: it is shut down)"); return true; }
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
    const u32 nSeg = file[9], loadBytes = le32(file, 10), entry = le32(file, 0xe);
    const unsigned nReloc = file[0x12] | file[0x13] << 8;
    const size_t imageAt = 0x14 + 8 * nSeg;
    std::memcpy(&mem_[kImageBase], &file[imageAt], loadBytes);
    // Selectors, in the order the stub makes them: the code, then each further segment of the table.
    sels_.push_back(cpu.makeSelector(kImageBase, 0xffffffff, true, true));  // (it also reaches the table programs it loads, which it calls as offsets from its own base)
    for (unsigned i = 0; i < nSeg; i++) {
      const u32 off = le32(file, 0x14 + 8 * i);
      // (the program's own data alias reaches all memory: it addresses blocks it loads as their linear address minus its own base)
      sels_.push_back(cpu.makeSelector(kImageBase + off, 0xffffffff, true, false));
    }
    for (unsigned i = 0; i < nReloc; i++) {
      const size_t at = imageAt + loadBytes + 5 * i;
      const u32 where = le32(file, at);
      const u8 seg = file[at + 4];
      const u16 s = sels_[seg + 1];
      mem_[kImageBase + where] = s & 255;
      mem_[kImageBase + where + 1] = s >> 8;
    }
    const char* envTable = std::getenv("ENCORE_TABLE");
    if (envTable || config_.table > 0) {  // what the game's own table-number routine (at a2c8) stores, for table 1 to 4
      const int n = envTable ? std::atoi(envTable) : config_.table;
      forceTable_ = static_cast<u32>(n);
      for (u32 at : {0xbbadu, 0x98ddu, 0x98f1u, 0x27927u, 0x28ce9u, 0x28e31u, 0x28e4bu, 0xb1a3u}) mem_[kImageBase + at] = static_cast<u8>('0' + n);
      mem_[kImageBase + 0xcc22] = static_cast<u8>(n - 1);
      mem_[kImageBase + 0xa311] = static_cast<u8>(n);
      mem_[kImageBase + 0xa322] = static_cast<u8>(n);  // (what the game passes to that routine at start)
    }
    flat_ = cpu.makeSelector(0, 0xffffffff, true, false);
    cpu.setSelector(Cpu32::CS, sels_[0]);
    for (int g : {Cpu32::DS, Cpu32::ES, Cpu32::FS, Cpu32::GS, Cpu32::SS}) cpu.setSelector(g, flat_);
    cpu.r[Cpu32::ESP] = kImageBase - 0x1000;
    mem_[0x463] = 0xd4; mem_[0x464] = 0x03;  // BIOS data: the colour video card's port
    cpu.eip = entry;
    // Coverage: every address an instruction was run at.
    cpu.trace = [this](u16 sel, u32 eip) {
      covered_[eip]++;
      if (profile_ && cpu.desc[Cpu32::CS].base == kImageBase) {  // a profile by routine: the instructions run in each routine (exclusive) and under it (inclusive)
        if (stack_.empty()) stack_.push_back(0);
        self_[stack_.back()]++;
        for (u32 f : stack_) if (std::find(seen_.begin(), seen_.end(), f) == seen_.end()) seen_.push_back(f);
        for (u32 f : seen_) incl_[f]++;
        seen_.clear();
        const u8 op = cpu.read8(Cpu32::CS, eip);
        if (op == 0xe8) { const u32 target = eip + 5 + cpu.read32(Cpu32::CS, eip + 1); edges_[{stack_.back(), target}]++; stack_.push_back(target); calls_[stack_.back()]++; }
        else if (op == 0xff && (cpu.read8(Cpu32::CS, eip + 1) & 0x38) == 0x10) { stack_.push_back(0xffffffff); }
        else if ((op == 0xc3 || op == 0xc2) && stack_.size() > 1) stack_.pop_back();
      }
      if (wild_ && cpu.desc[Cpu32::CS].base == kImageBase && eip > 0xfff00000u) { std::fprintf(stderr, "wild eip %x\n%s", eip, cpu.history().c_str()); cpu.halted = true; return; }
      if (dumpEip_ && eip == dumpEip_ && cpu.desc[Cpu32::CS].base == kImageBase && --dumpCount_ <= 0) { saveSnapshot(dumpEipPath_.c_str()); std::fprintf(stderr, "dump written at %x\n", eip); dumpEip_ = 0; cpu.halted = true; return; }
      if (driverLog_ && cpu.desc[Cpu32::CS].base == kImageBase) {  // ENCORE_DRIVERLOG: what the game asks of the sound driver (the far calls through [98a0])
        static const u32 sites[] = {0x9b24, 0x9b3b, 0x9b53, 0x9b6f, 0x9b83, 0x9ba3, 0x9bbe, 0x9c04, 0x9c12, 0x9c2c, 0x9c46, 0x9c54, 0x9c63, 0x9d71, 0x9ed2, 0x9f16, 0x9f53, 0x9f63, 0x9fa9, 0x9fc6, 0x9fd4, 0x9feb, 0x9ff7, 0xa6f6};
        if (std::find(std::begin(sites), std::end(sites), eip) != std::end(sites))
          std::fprintf(stderr, "driver f%llu at %x: eax=%x ebx=%x ecx=%x edx=%x esi=%x\n", static_cast<unsigned long long>(frames(now())), eip, cpu.r[Cpu32::EAX], cpu.r[Cpu32::EBX], cpu.r[Cpu32::ECX], cpu.r[Cpu32::EDX], cpu.r[Cpu32::ESI]);
      }
      if (dumpFrame_ && frames(now()) >= dumpFrame_) { saveSnapshot(dumpPath_.c_str()); std::fprintf(stderr, "dump written at frame %llu at %s\n%s", static_cast<unsigned long long>(frames(now())), cpu.where().c_str(), cpu.history().c_str()); dumpFrame_ = 0; cpu.halted = true; return; }
      if ((!hooks_.empty() || snapshotPath_ || snapshotEntry_) && cpu.desc[Cpu32::CS].base == kImageBase) hook(eip);
      if (forceTable_ && eip == 0xa32a) cpu.r[Cpu32::EAX] = (cpu.r[Cpu32::EAX] & ~0xffu) | forceTable_;  // ENCORE_TABLE: the table the game is told to open
      if (eip == 0xa0e && sel >= 0x6d0 && std::getenv("ENCORE_WHERE")) std::fprintf(stderr, "init stores fs=%x edi=%x ebx=%x eax=%x\n", cpu.sel[Cpu32::FS], cpu.r[Cpu32::EDI], cpu.r[Cpu32::EBX], cpu.r[Cpu32::EAX]);
      if (eip == 0 && sel >= 0x6d0 && std::getenv("ENCORE_WHERE")) std::fprintf(stderr, "entered %04x:0 eax=%x ebx=%x edi=%x fs=%x es=%x ds=%x\n", sel, cpu.r[Cpu32::EAX], cpu.r[Cpu32::EBX], cpu.r[Cpu32::EDI], cpu.sel[Cpu32::FS], cpu.sel[Cpu32::ES], cpu.sel[Cpu32::DS]);
      if (lastN_) {  // a ring of the last instructions with the stack pointer, for finding how a stack went wrong
        ring_.push_back({sel, eip, cpu.r[Cpu32::ESP]});
        if (ring_.size() > lastN_) ring_.erase(ring_.begin());
      }
    };
    if (const char* d = std::getenv("ENCORE_DUMP_AT")) { dumpEip_ = static_cast<u32>(std::strtoul(d, nullptr, 16)); const char* c = std::strchr(d, ':'); dumpEipPath_ = c ? c + 1 : "/tmp/illusions-dump.snap"; }
    if (const char* d = std::getenv("ENCORE_DUMP")) { dumpFrame_ = std::strtoull(d, nullptr, 10); const char* c = std::strchr(d, ':'); dumpPath_ = c ? c + 1 : "/tmp/illusions-dump.snap"; }
    if (const char* sp = std::getenv("ENCORE_SNAPSHOT")) { snapshotPath_ = sp; snapshotAt_ = std::getenv("ENCORE_SNAPSHOT_AT") ? std::strtoull(std::getenv("ENCORE_SNAPSHOT_AT"), nullptr, 10) : 0; }
    if (const char* c = std::getenv("ENCORE_CALLER")) callerWatch_ = static_cast<u32>(std::strtoul(c, nullptr, 16));
    if (const char* t = std::getenv("ENCORE_TOUR")) tour_ = static_cast<unsigned>(std::strtoul(t, nullptr, 10));
    setupHooks();
    if (const char* t = std::getenv("ENCORE_WRITERS")) if (std::FILE* f = std::fopen(t, "r")) { unsigned a, b, n; while (std::fscanf(f, "%x %x %u", &a, &b, &n) == 3) for (unsigned x = a; x < b; x++) writers_[kImageBase + x] = 0; std::fclose(f); }
    if (const char* w = std::getenv("ENCORE_WATCH")) { watch_ = static_cast<u32>(std::strtoul(w, nullptr, 16)); std::memcpy(&watched_, &mem_[watch_], 4); }
    if (const char* n = std::getenv("ENCORE_LAST")) lastN_ = static_cast<std::size_t>(std::atoi(n));
  }

  /// The machine's time in timer ticks (1,193,182 a second), from the instructions run: kInstructionsPerSecond of them a second, so a run
  /// is the same every time. The VGA's retrace and the timer both follow it, which is what the sound driver measures the frame with.
  /// The timer's channel 0 counter now: counting down from its divisor.
  u32 counter() const {
    if (!pitArmed_ && pitMode_ != 0) return 0;
    const u64 elapsed = now() - pitLoad_;
    return static_cast<u32>(pitMode_ == 0 ? (pitReload_ - elapsed) & 0xffff : pitReload_ - elapsed % pitReload_);
  }
  /// Input status 1 as the picture goes: a frame is 449 lines of 70 Hz, 400 of them shown, the retrace 3 lines long after 12 of blanking;
  /// every line blanks for its last fifth. Bit 3 is the vertical retrace, bit 0 the display being off.
  /// Whether the instruction just run was the `in al,dx; test al,8; je back` of a wait for the retrace (the program has several).
  bool spinsOnRetrace() {
    static const u8 spin[5] = {0xec, 0xa8, 0x08, 0x74, 0xfb};
    try {
      for (u32 i = 0; i < 5; i++) if (cpu.read8(Cpu32::CS, cpu.eip - 1 + i) != spin[i]) return false;
    } catch (...) { return false; }
    return true;
  }
  void hotSpots() const {
    u64 total = 0; std::vector<std::pair<u32, u32>> v;
    for (const auto& c : covered_) { total += c.second; v.push_back({c.second, c.first}); }
    std::sort(v.rbegin(), v.rend());
    std::fprintf(stderr, "%llu instructions run;", static_cast<unsigned long long>(total));
    for (size_t i = 0; i < v.size() && i < 8; i++) std::fprintf(stderr, " %x:%u", v[i].second, v[i].first);
    std::fprintf(stderr, "\n");
    std::map<u32, u64> blocks;
    for (const auto& c : covered_) blocks[c.first >> 6] += c.second;
    std::vector<std::pair<u64, u32>> b;
    for (const auto& k : blocks) b.push_back({k.second, k.first << 6});
    std::sort(b.rbegin(), b.rend());
    std::fprintf(stderr, "by 64 bytes:");
    for (size_t i = 0; i < b.size() && i < 14; i++) std::fprintf(stderr, " %x:%llu", b[i].second, static_cast<unsigned long long>(b[i].first));
    std::fprintf(stderr, "\n");
  }
  u32 retraceStatus() const {
    const u64 frame = 1193182 / 70;
    const u64 position = now() % frame;
    const u64 line = position * 449 / frame;
    const bool retrace = line >= 412 && line < 415;
    const bool blank = line >= 400 || (position * 449 % frame) * 5 >= frame * 4;
    return (retrace ? 8u : 0u) | (blank ? 1u : 0u);
  }
  /// Video frames since the start, for the keys.
  u64 frames(u64 t) const { return t / (1193182 / 70); }
  u64 now() const { return cpu.executed * 1193182 / kInstructionsPerSecond; }

  using Picture = encore::illusions::VgaPicture;
  Picture picture() const { return encore::illusions::vgaPicture(vga); }
  /// Runs until the video frame `frame` (70 a second) has begun.
  void runToFrame(u64 frame) {
    while (frames(now()) < frame && !cpu.halted) run(2000);
  }
  u64 frame() const { return frames(now()); }
  void summary() {
    hookReport();
    if (const char* path = std::getenv("ENCORE_DUMPEND"))  // a debugging aid: the program's address space as the game sees it (offset 0 = the image base), up to the heap's end
      if (FILE* f = std::fopen(path, "wb")) {
        const u32 base = cpu.desc[Cpu32::CS].base;
        for (u32 a = base; a < heap_ && a < 0x1000000; a++) std::fputc(mem_[a], f);
        std::fclose(f);
      }
    if (const char* path = std::getenv("ENCORE_COVER"))  // every address the run executed, a hex offset (from the image base) and how often it ran, a line
      if (FILE* f = std::fopen(path, "w")) {
        for (const auto& c : covered_) std::fprintf(f, "%x %u\n", c.first, c.second);
        std::fclose(f);
      }
 std::fprintf(stderr, "%llu instructions, %zu addresses covered, %llu timer ticks, frame %llu\n", static_cast<unsigned long long>(cpu.executed), covered_.size(), static_cast<unsigned long long>(ticks_), static_cast<unsigned long long>(frames(now()))); }

  /// Runs `limit` instructions in small slices, delivering the timer's interrupt (IRQ 0) when it is due, and the keys.
  void run(u64 limit) {
    try {
      u64 done = 0;
      const u64 stopFrame = std::getenv("ENCORE_FRAMES") ? std::strtoull(std::getenv("ENCORE_FRAMES"), nullptr, 10) : 0;  // run to a video frame instead
      while (done < limit && !cpu.halted && !(stopFrame && frames(now()) >= stopFrame)) {
        const u64 slice = std::min<u64>(100, limit - done);
        cpu.run(slice);
        done += slice;
        if (watch_) {  // a four-byte place in memory is watched: where did it change (at the slice's granularity)
          u32 v; std::memcpy(&v, &mem_[watch_], 4);
          if (v != watched_) {
            std::fprintf(stderr, "watch: %08x -> %08x by %04x:%08x gs %04x base %x limit %x edi %x ebx %x esi %x\n", watched_, v, cpu.sel[Cpu32::CS], cpu.eip, cpu.sel[Cpu32::GS], cpu.desc[Cpu32::GS].base, cpu.desc[Cpu32::GS].limit, cpu.r[Cpu32::EDI], cpu.r[Cpu32::EBX], cpu.r[Cpu32::ESI]);
            for (const auto& st : ring_) std::fprintf(stderr, "  step %04x:%08x esp %08x\n", st.sel, st.eip, st.esp);
            watched_ = v;
          }
        }
        if (config_.skipRetraceWaits && pitArmed_ && handler_[0].sel && cpu.flag(Cpu32::IF) && ((cpu.eip >= 0x25c0 && cpu.eip <= 0x25cc) || cpu.eip == 0x298bc || cpu.eip == 0x298c3) && cpu.desc[Cpu32::CS].base == kImageBase && now() < pitNext_)
          cpu.executed += (pitNext_ - now()) * kInstructionsPerSecond / 1193182 + 1;  // (the wait for the timer's next tick at 25c0: it is the clock that moves)
        const u64 t = now();
        if (!keys_.empty() && keys_.front().first <= frames(t) && (!handler_[1].sel || cpu.flag(Cpu32::IF))) {  // a key: on port 60h for a program that polls it, and as IRQ 1 for one that has a handler (which waits for interrupts to be on)
          lastKey_ = keys_.front().second;
          if (std::getenv("ENCORE_WHERE")) std::fprintf(stderr, "key %02x delivered at frame %llu\n", lastKey_, static_cast<unsigned long long>(frames(t)));
          keys_.erase(keys_.begin());
          if (handler_[1].sel) cpu.callFar(handler_[1].sel, handler_[1].off, 5'000'000, true);
        }
        if (handler_[2].sel && handler_[2].sel != stubSel_ && cpu.flag(Cpu32::IF) && sb.interruptDue()) cpu.callFar(handler_[2].sel, handler_[2].off, 5'000'000, true);  // the card's interrupt (IRQ 2)
        if (pitArmed_ && t >= pitNext_ && !cpu.flag(Cpu32::IF)) noIf_++;
        if (pitArmed_ && t >= pitNext_ && handler_[0].sel && cpu.flag(Cpu32::IF)) {
          interrupted_[cpu.eip]++;
          if (pitMode_ == 0) pitArmed_ = false;
          else pitNext_ += pitReload_;
          ticks_++;
          cpu.callFar(handler_[0].sel, handler_[0].off, 5'000'000, true);
        }
      }
    } catch (const CpuError& e) {
      std::fprintf(stderr, "stopped: %s\nlast instructions:\n%s", e.what(), cpu.history().c_str());
      for (const auto& st : ring_) std::fprintf(stderr, "step %04x:%08x esp %08x\n", st.sel, st.eip, st.esp);
      if (const char* path = std::getenv("ENCORE_DUMP")) {  // the code segment it stopped in, whole, and the stack's top
        if (FILE* f = std::fopen(path, "wb")) {
          const auto& d = cpu.desc[Cpu32::CS];
          for (u32 i = 0; i <= d.limit && i < 0x100000; i++) std::fputc(cpu.read8(Cpu32::CS, i), f);
          std::fclose(f);
        }
        try {
          std::fprintf(stderr, "fs %04x base %x limit %x; fs:ebp(%x) =", cpu.sel[Cpu32::FS], cpu.desc[Cpu32::FS].base, cpu.desc[Cpu32::FS].limit, cpu.r[Cpu32::EBP]);
          for (u32 i = 0; i < 48; i++) std::fprintf(stderr, " %02x", cpu.read8(Cpu32::FS, cpu.r[Cpu32::EBP] - 16 + i));
          std::fprintf(stderr, "\n");
        } catch (...) {}
        std::fprintf(stderr, "esp %08x ss %04x stack:", cpu.r[Cpu32::ESP], cpu.sel[Cpu32::SS]);
        for (u32 i = 0; i < 64; i += 4) std::fprintf(stderr, " %08x", cpu.read32(Cpu32::SS, cpu.r[Cpu32::ESP] + i));
        std::fprintf(stderr, "\n");
      }
      if (std::getenv("ENCORE_WHERE")) {  // the bytes around where it stopped, for a disassembler
        const u32 from = cpu.eip > 0x40 ? cpu.eip - 0x40 : 0;
        std::fprintf(stderr, "code at %04x:%08x:", cpu.sel[Cpu32::CS], from);
        try { for (u32 i = 0; i < 0x80; i++) std::fprintf(stderr, "%02x", cpu.read8(Cpu32::CS, from + i)); } catch (...) {}
        std::fprintf(stderr, "\n");
      }
    }
    if (std::getenv("ENCORE_WHERE")) {
      for (const auto& l : pitLog_) std::fprintf(stderr, "pit: %s\n", l.c_str());
      std::fprintf(stderr, "slices with an interrupt due but IF clear: %llu; handler %04x:%x\n", static_cast<unsigned long long>(noIf_), handler_[0].sel, handler_[0].off);
      std::fprintf(stderr, "now %llu, next irq %llu armed %d\n", static_cast<unsigned long long>(now()), static_cast<unsigned long long>(pitNext_), pitArmed_);
      std::vector<std::pair<u64, u32>> top;
      for (auto& [at, n] : interrupted_) top.push_back({n, at});
      std::sort(top.rbegin(), top.rend());
      for (size_t i = 0; i < top.size() && i < 6; i++) std::fprintf(stderr, "time spent at %08x: %llu ticks\n", top[i].second, static_cast<unsigned long long>(top[i].first));
    }
    if (false) std::fprintf(stderr, "last instructions:\n%s", cpu.history().c_str());
    // (the totals are for the caller to print: see summary())
  }

  /// A key goes down or up (bit 7 set) at video frame `frame` (70 a second).
  void key(u64 frame, u8 scancode) {
    auto at = std::upper_bound(keys_.begin(), keys_.end(), frame, [](u64 f, const std::pair<u64, u8>& k) { return f < k.first; });
    keys_.insert(at, {frame, scancode});
  }
  Cpu32 cpu{*this};
  oracle::Vga vga;
  SoundBlaster sb;  ///< the card the SB drivers of the library find at 220h (IRQ 2, DMA 0)
  u8 videoMode = 3;  ///< the last mode the program set through the BIOS

 private:
  Config config_;
  std::optional<encore::PmaxLibrary> library_;
  std::vector<u8> mem_;
  std::vector<u16> sels_;
  u16 flat_ = 0;
  std::map<u32, u32> covered_;  // how many times each address was run
  u32 heap_ = 0x200000;
  u16 lowSel_ = 0, vramSel_ = 0, bufferSel_ = 0;
  struct Far { u16 sel = 0; u32 off = 0; };
  Far handler_[16];
  u8 lastKey_ = 0;
  std::vector<std::pair<u64, u8>> keys_;  ///< (video frame, scancode) still to come
  u32 pitDivisor_ = 0, pitReload_ = 65536, pitMode_ = 2, latched_ = 0, latchRead_ = 0;
  bool pitHigh_ = false, pitArmed_ = false;
  u64 pitLoad_ = 0, pitNext_ = 0, ticks_ = 0;
  std::vector<std::string> pitLog_;
  u64 noIf_ = 0;
  struct Step { u16 sel; u32 eip, esp; };
  std::vector<Step> ring_;
  std::size_t lastN_ = 0;
  // --- The routines written again in C++ (src/engine/illusions): checked against the original, or put in its place. ---
  enum class HookMode { Off, Check, Replace };
  HookMode hookMode_ = HookMode::Off;
  std::map<u32, const encore::illusions::Routine*> hooks_;
  struct Active {
    const encore::illusions::Routine* routine = nullptr;
    u32 esp0 = 0, ret = 0, espEnd = 0;
    u64 executed = 0;
    encore::illusions::Regs in;
  } active_;
  bool profile_ = std::getenv("ENCORE_FUNCPROFILE") != nullptr;
  std::unordered_map<u32, u32> writers_;  // ENCORE_WRITERS=<touch file>: for each byte the engine reads first, the routine that last changed it (stack's top)
  std::vector<u32> stack_, seen_;
  std::map<u32, u64> self_, incl_, calls_;
  std::map<std::pair<u32, u32>, u64> edges_;
public:
  void profileReport() const {
    std::vector<std::pair<u64, u32>> v;
    for (const auto& c : incl_) v.push_back({c.second, c.first});
    std::sort(v.rbegin(), v.rend());
    std::fprintf(stderr, "routine: inclusive / own instructions, calls\n");
    for (size_t i = 0; i < v.size() && i < 100000; i++) {
      const u32 f = v[i].second;
      std::fprintf(stderr, "  %x: %llu / %llu, %llu\n", f, static_cast<unsigned long long>(v[i].first), static_cast<unsigned long long>(self_.count(f) ? self_.at(f) : 0), static_cast<unsigned long long>(calls_.count(f) ? calls_.at(f) : 0));
    }
    if (const char* f = std::getenv("ENCORE_FUNCPROFILE_EDGES")) if (std::FILE* out = std::fopen(f, "w")) { for (const auto& e : edges_) std::fprintf(out, "%x %x %llu\n", e.first.first, e.first.second, static_cast<unsigned long long>(e.second)); std::fclose(out); }
    if (const char* o = std::getenv("ENCORE_WRITERS_OUT")) if (std::FILE* f = std::fopen(o, "w")) { for (const auto& w : writers_) std::fprintf(f, "%x %x\n", w.first - kImageBase, w.second); std::fclose(f); }
    if (!writers_.empty()) { std::map<u32, u32> n; for (const auto& w : writers_) n[w.second]++; for (const auto& c : n) std::fprintf(stderr, "writer %x: %u bytes\n", c.first, c.second); }
  }
private:
  bool checking_ = false;                      ///< (also set while ours runs in a check, so that what a routine of the original called from ours wrote can be put back)
  unsigned tour_ = 0;
  u64 tourCalls_ = 0, tourNext_ = 0;
  bool quiet_ = false;                         ///< a routine of the original is run for ours: hooks stay out of it in a check
  bool unused_ = false;                      ///< a routine of the original is being run for a comparison: its writes are logged
  std::vector<std::pair<u32, u8>> undo_;       ///< (linear address, the byte before) for every write of that routine
  struct HookStat { u64 calls = 0, bad = 0, instructions = 0; };
  std::map<std::string, HookStat> hookStats_;
  encore::illusions::Regs regsNow() const {
    encore::illusions::Regs r;
    for (int i = 0; i < 8; i++) r.r[i] = cpu.r[i];
    r.flags = cpu.eflags;
    r.esBase = cpu.desc[Cpu32::ES].base;
    r.dsBase = cpu.desc[Cpu32::DS].base;
    r.fsBase = cpu.desc[Cpu32::FS].base;
    r.gsBase = cpu.desc[Cpu32::GS].base;
    return r;
  }
  static constexpr u32 kCmpFlags = 0x8c5;      ///< CF PF ZF SF OF (not AF, which the logical instructions leave undefined)
  void setupHooks() {
    const char* check = std::getenv("ENCORE_CHECK");
    const char* replace = std::getenv("ENCORE_REPLACE");
    const char* spec = replace ? replace : check;
    if (!spec && !config_.replace.empty()) {
      hookMode_ = HookMode::Replace;
      for (const auto& r : encore::illusions::routines())
        for (const auto& n : config_.replace) if (n == r.name) hooks_[r.entry] = &r;
      return;
    }
    if (!spec) return;
    hookMode_ = replace ? HookMode::Replace : HookMode::Check;
    const std::string list = std::string(",") + spec + ",";
    for (const auto& r : encore::illusions::routines())
      if (list == ",all," || list.find(std::string(",") + r.name + ",") != std::string::npos) hooks_[r.entry] = &r;
    std::fprintf(stderr, "%s: %zu routines\n", replace ? "replacing" : "checking", hooks_.size());
  }
  /// What the routines of ours need of the machine: its way to a host call, its selectors and its video card.
  void connect(encore::illusions::Space& space) {
    space.host = [this](u32 e, encore::illusions::Regs& rg) { hostCall(e, rg); };
    space.selector = [this](u16 sel) -> u32 {
      const unsigned index = sel >> 3;
      if (index == 0 || index >= cpu.gdt.size()) throw CpuError("a selector of no segment");
      return cpu.gdt[index].base;
    };
    space.interrupt = [this](u8 n, encore::illusions::Regs& rg) {
      u32 saved[8];
      std::memcpy(saved, cpu.r, sizeof saved);
      const u32 flags = cpu.eflags;
      const u16 ds = cpu.sel[Cpu32::DS];
      std::memcpy(cpu.r, rg.r, sizeof saved);
      cpu.setSelector(Cpu32::DS, sels_[1]);
      const u16 es = cpu.sel[Cpu32::ES];
      if (rg.esSel) cpu.setSelector(Cpu32::ES, static_cast<u16>(rg.esSel));
      const bool done = service(n, static_cast<u8>(rg.r[0] >> 8));
      rg.esSel = cpu.sel[Cpu32::ES];
      cpu.setSelector(Cpu32::ES, es);
      std::memcpy(rg.r, cpu.r, sizeof saved);
      rg.flags = (rg.flags & ~1u) | (cpu.flag(Cpu32::CF) ? 1u : 0u);
      cpu.setSelector(Cpu32::DS, ds);
      std::memcpy(cpu.r, saved, sizeof saved);
      cpu.eflags = flags;
      if (!done) throw CpuError("an extender service ours asks for is not there");
    };
    space.segmentSelector = [this](int seg) -> u32 { return cpu.sel[seg]; };
    space.videoWrite = [this](u32 off, u8 v) { vga.write(off, v); };
    space.videoRead = [this](u32 off) { return vga.read(off); };
    space.portOut = [this](u16 port, u32 v) { vga.portOut(port, static_cast<u8>(v)); };
    space.portIn = [this](u16 port) -> u32 { return portIn(port, 1); };
  }
  struct VgaState { std::array<std::vector<u8>, 4> planes; u8 seq[8]; u8 gc[16]; };
  VgaState vgaSave() const { VgaState v; v.planes = vga.planes; std::memcpy(v.seq, vga.seq, 8); std::memcpy(v.gc, vga.gc, 16); return v; }
  void vgaRestore(const VgaState& v) { vga.planes = v.planes; std::memcpy(vga.seq, v.seq, 8); std::memcpy(vga.gc, v.gc, 16); }
  /// ENCORE_SNAPSHOT=<file> with ENCORE_SNAPSHOT_AT=<frame>: at the first call of a table's frame (2b76e) from that video frame on, the program's memory,
  /// the card and the segments are written to the file and the run ends. The engine (src/engine/illusions/IllusionsEngine) starts from it with no machine.
  std::vector<u8> snapshotBytes() const {
    std::vector<u8> out;
    auto put = [&](const void* p, std::size_t n) { const u8* b = static_cast<const u8*>(p); out.insert(out.end(), b, b + n); };
    auto put32 = [&](u32 v) { put(&v, 4); };
    put("ILSN", 4);
    put32(1);
    put32(static_cast<u32>(mem_.size() - kImageBase));
    put(&mem_[kImageBase], mem_.size() - kImageBase);
    put32(static_cast<u32>(cpu.gdt.size()));
    for (const auto& d : cpu.gdt) put32(d.base);
    for (const auto& pl : vga.planes) put(pl.data(), pl.size());
    put(vga.seq, 8);
    put(vga.gc, 16);
    put(vga.crtc, 32);
    put(vga.attr, 32);
    put(vga.dac.data(), 768);
    return out;
  }
  void saveSnapshot(const char* path) {
    FILE* f = std::fopen(path, "wb");
    if (!f) throw CpuError("cannot write the snapshot");
    const auto bytes = snapshotBytes();
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
  }
  /// The machine is to stop at the first call of the routine at `entry` and keep a snapshot of itself there, in `snapshot` (what the app does to start a table).
public:
  void snapshotAtEntry(u32 entry) { snapshotEntry_ = entry; }
 public:
  std::vector<u8> snapshot;
 private:
  u32 snapshotEntry_ = 0;
  /// A word of the program's memory (an offset from the image base).
public:
  u16 word(u32 off) const { return static_cast<u16>(mem_[kImageBase + off] | mem_[kImageBase + off + 1] << 8); }
 private:
  bool wild_ = std::getenv("ENCORE_WILD") != nullptr;
  u32 dumpEip_ = 0;
  bool driverLog_ = std::getenv("ENCORE_DRIVERLOG") != nullptr;
  int dumpCount_ = std::getenv("ENCORE_DUMP_AT_N") ? std::atoi(std::getenv("ENCORE_DUMP_AT_N")) : 1;
  std::string dumpEipPath_;
  u64 dumpFrame_ = 0;
  std::string dumpPath_;
  const char* snapshotPath_ = nullptr;
  u64 snapshotAt_ = 0;
  VgaState vgaPre_;
  bool undoing_ = false;
  std::map<std::string, int> fellBack_;
  u32 callerWatch_ = 0;
  int callerSeen_ = 0;
  /// What ours calls that is not yet ours: the original's routine, run on the machine.
  void hostCall(u32 entry, encore::illusions::Regs& regs) {
    const bool wasQuiet = quiet_;
    quiet_ = hookMode_ == HookMode::Check;
    const u64 before = cpu.executed;
    struct Tally { ~Tally() { if (std::getenv("ENCORE_HOSTCALLS")) for (const auto& [e, c] : *t) std::fprintf(stderr, "host call %x: %llu calls, %llu instructions\n", e, static_cast<unsigned long long>(c.first), static_cast<unsigned long long>(c.second)); } std::map<u32, std::pair<u64, u64>>* t; };
    static std::map<u32, std::pair<u64, u64>> tally;
    static Tally printAtEnd{&tally};
    (void)printAtEnd;
    Descriptor savedSeg[4];
    const int segs[4] = {Cpu32::ES, Cpu32::DS, Cpu32::FS, Cpu32::GS};
    const u32 wanted[4] = {regs.esBase, regs.dsBase, regs.fsBase, regs.gsBase};
    for (int i = 0; i < 4; i++) {  // (a segment ours has pointed elsewhere is so for the original's routine too)
      savedSeg[i] = cpu.desc[segs[i]];
      if (wanted[i] != 0 && wanted[i] != savedSeg[i].base) { cpu.desc[segs[i]].base = wanted[i]; cpu.desc[segs[i]].limit = 0xffffffff; cpu.desc[segs[i]].present = true; }
    }
    struct Put { Cpu32& c; const Descriptor* s; const int* g; ~Put() { for (int i = 0; i < 4; i++) c.desc[g[i]] = s[i]; } } put{cpu, savedSeg, segs};
    (void)put;
    try {
      cpu.callNear(entry, regs.r, regs.flags, 50'000'000);
      tally[entry].first++;
      tally[entry].second += cpu.executed - before;
    } catch (const std::exception& e) {
      std::fprintf(stderr, "the original, called from ours at %x, stopped: %s\n%s", entry, e.what(), cpu.history().c_str());
      quiet_ = wasQuiet;
      throw;
    }
    quiet_ = wasQuiet;
  }
  /// ENCORE_TOUR=n: every n-th time the trigger areas are looked at (2c1da), the first object is put into the next area of its list, so that
  /// the handlers of the areas run, which flipper play alone never gets to. Only the object's place is changed (+0x12, +0x14).
  void tourStep() {
    if (++tourCalls_ % tour_ != 0) return;
    auto d32 = [&](u32 off) { u32 v; std::memcpy(&v, &mem_[kImageBase + off], 4); return v; };
    auto d16 = [&](u32 off) { u16 v; std::memcpy(&v, &mem_[kImageBase + off], 2); return v; };
    auto put16 = [&](u32 off, u16 v) { std::memcpy(&mem_[kImageBase + off], &v, 2); };
    const u32 world = d32(0x14);
    if (world < 0x1000 || world + 0x2000 > mem_.size() - kImageBase) return;  // (no game is running yet)
    const u32 count = d16(world + 0xd32);
    if (count == 0 || count > 16) return;
    const u32 obj = d32(world + 0x1046);
    if (obj < 0x1000 || obj + 0x100 > mem_.size() - kImageBase) return;
    u32 list = d32(obj + 0x64);
    if (list < 0x1000 || list + 0x1000 > mem_.size() - kImageBase) return;
    u32 entries = 0;
    while (!(d16(list + entries * 0xe) & 0x8000) && entries < 200) entries++;
    if (entries == 0) return;
    const u32 t = list + (tourNext_++ % entries) * 0xe;
    const u32 cx = (d16(t) + d16(t + 4)) / 2, cy = (d16(t + 2) + d16(t + 6)) / 2;
    put16(obj + 0x12, static_cast<u16>(cx - 8));
    put16(obj + 0x14, static_cast<u16>(cy - 8));
  }
  void hook(u32 eip) {
    using encore::illusions::Regs;
    if (quiet_) {
      // An original routine that ours called (the table's own code) waits for the frame at 29889 for an interrupt that cannot come while it runs
      // nested: ours does the frame's work and returns in its place.
      if (eip == 0x29889) {
        const u32 esp = cpu.r[Cpu32::ESP];
        Regs regs = regsNow();
        encore::illusions::Space space(&mem_[kImageBase], mem_.size() - kImageBase);
        connect(space);
        const u32 ret = cpu.read32(Cpu32::SS, esp);
        encore::illusions::frameDraw(space, regs);
        for (int i = 0; i < 8; i++) cpu.r[i] = regs.r[i];
        cpu.eflags = (cpu.eflags & ~kCmpFlags) | (regs.flags & kCmpFlags);
        cpu.r[Cpu32::ESP] = esp + 4;
        cpu.eip = ret;
      }
      return;
    }
    if (checking_) {  // inside a routine being checked: wait for its return
      if (eip == active_.ret && cpu.r[Cpu32::ESP] == active_.espEnd) finishCheck();
      return;
    }
    if (snapshotEntry_ && eip == snapshotEntry_) { snapshot = snapshotBytes(); snapshotEntry_ = 0; cpu.halted = true; return; }
    if (snapshotPath_ && eip == 0x2b76e && frames(now()) >= snapshotAt_) { saveSnapshot(snapshotPath_); std::fprintf(stderr, "snapshot written at frame %llu\n", static_cast<unsigned long long>(frames(now()))); snapshotPath_ = nullptr; cpu.halted = true; return; }
    if (tour_ && eip == 0x2c1da) tourStep();
    if (callerWatch_ && eip == callerWatch_ && callerSeen_++ < 3) { const u32 sp = cpu.r[Cpu32::ESP]; std::fprintf(stderr, "%x called from:", eip); for (int i = 0; i < 12; i++) std::fprintf(stderr, " %x", cpu.read32(Cpu32::SS, sp + i * 4) - kImageBase * 0); std::fprintf(stderr, "\n"); }
    const auto it = hooks_.find(eip);
    if (it == hooks_.end()) return;
    const encore::illusions::Routine& routine = *it->second;
    const u32 esp = cpu.r[Cpu32::ESP];
    if (hookMode_ == HookMode::Check) {
      active_ = {&routine, esp, routine.resume ? routine.resume : cpu.read32(Cpu32::SS, esp), routine.resume ? esp : esp + 4 + routine.popBytes, cpu.executed, regsNow()};
      if (routine.video) vgaPre_ = vgaSave();
      extPre_ = extState();
      undo_.clear();
      checking_ = true;
      return;
    }
    Regs regs = regsNow();
    encore::illusions::Space space(&mem_[kImageBase], mem_.size() - kImageBase);
    connect(space);
    const u32 ret = routine.resume ? routine.resume : cpu.read32(Cpu32::SS, esp);
    // Ours runs with its writes noted, so that a branch it has never been given (it throws) can be undone and the original run instead.
    std::vector<std::pair<u32, u8>> noted;
    if (!routine.longRun) space.log = &noted;
    undo_.clear();
    undoing_ = !routine.longRun;
    VgaState vgaBefore;
    if (routine.video) vgaBefore = vgaSave();
    try {
      routine.run(space, regs);
    } catch (const std::exception& e) {
      undoing_ = false;
      for (auto i = noted.rbegin(); i != noted.rend(); ++i) mem_[kImageBase + i->first] = i->second;
      for (auto i = undo_.rbegin(); i != undo_.rend(); ++i) mem_[i->first] = i->second;
      undo_.clear();
      if (routine.video) vgaRestore(vgaBefore);
      if (fellBack_[routine.name]++ == 0) std::fprintf(stderr, "%s: ours stopped (%s), the original runs instead\n", routine.name, e.what());
      return;
    }
    undoing_ = false;
    undo_.clear();
    for (int i = 0; i < 8; i++) if (routine.outputs >> i & 1) cpu.r[i] = regs.r[i];
    if (routine.outputs & encore::illusions::kFlagsOut) cpu.eflags = (cpu.eflags & ~kCmpFlags) | (regs.flags & kCmpFlags);
    else if (routine.outputs & encore::illusions::kCarryOut) cpu.eflags = (cpu.eflags & ~1u) | (regs.flags & 1u);
    cpu.r[Cpu32::ESP] = routine.resume ? esp : esp + 4 + routine.popBytes;
    cpu.eip = ret;
    hookStats_[routine.name].calls++;
    if (profile_ && !routine.resume && stack_.size() > 1) stack_.pop_back();  // (the call that was to run it does not)
    cpu.executed += routine.cost;
  }
  /// The original's routine has returned: put memory back as it was at the call, run ours on it, and compare.
  void finishCheck() {
    using encore::illusions::Regs;
    checking_ = false;
    const encore::illusions::Routine& routine = *active_.routine;
    const Regs post = regsNow();
    std::map<u32, u8> origPost, pre;  // what the original left, and what was there before it
    for (const auto& w : undo_) origPost[w.first] = mem_[w.first];
    for (auto i = undo_.rbegin(); i != undo_.rend(); ++i) { pre[i->first] = i->second; mem_[i->first] = i->second; }
    undo_.clear();
    std::vector<std::pair<u32, u8>> mine;
    encore::illusions::Space space(&mem_[kImageBase], mem_.size() - kImageBase);
    space.log = &mine;
    connect(space);
    VgaState vgaOrig;
    if (routine.video) { vgaOrig = vgaSave(); vgaRestore(vgaPre_); }
    const ExtState extPost = extState();
    extRestore(extPre_);
    checking_ = true;  // (writes of routines ours calls are logged too)
    Regs ours = active_.in;
    std::string problem;
    try {
      routine.run(space, ours);
    } catch (const std::exception& e) {
      problem = std::string("ours stopped: ") + e.what();
      std::fprintf(stderr, "%s at frame %llu: %s\n", routine.name, static_cast<unsigned long long>(frame()), problem.c_str());
    }
    checking_ = false;
    std::map<u32, u8> before;  // (linear) what ours overwrote, as it was
    for (const auto& w : mine) before.emplace(w.first + kImageBase, w.second);
    for (const auto& w : undo_) before.emplace(w.first, w.second);
    undo_.clear();
    int shown = 0;
    auto say = [&](const std::string& s) { if (problem.empty()) problem = s; if (shown++ < (std::getenv("ENCORE_SHOW") ? 40 : 3)) std::fprintf(stderr, "%s at frame %llu, call %llu: %s\n", routine.name, static_cast<unsigned long long>(frame()), static_cast<unsigned long long>(hookStats_[routine.name].calls + 1), s.c_str()); };
    // The timer's interrupt can fall inside the original's run and never inside ours: what its handler keeps (a tick count and its flag) is not compared.
    auto timerOwned = [](u32 linear) { const u32 o = linear - kImageBase; return (o >= 0xbad4 && o < 0xbad8) || o == 0x5aecb7 || (o >= 0xd984 && o < 0xdc84) || o == 0xa016 || o == 0xa2c7 || o == 0xcc2f || (o >= 0x5b0000 && o < 0x5c0000) || o == 0xbad1 || o == 0xd87c || o == 0x9dbd || o == 0xd8bf || (o >= 0xe1c0 && o < 0xe240) || (o >= 0xf5b0 && o < 0xf620) || (o >= 0x780000 && o < 0x820000) || (o >= 0xd880 && o < 0xd890) || (o >= 0x5aea00 && o < 0x5aed00); };  // (the timer's and the keyboard's interrupt handlers; d880.. is the keyboard's, at a key struck)
    for (const auto& w : origPost) {
      if (!timerOwned(w.first) && mem_[w.first] != w.second) { char b[120]; std::snprintf(b, sizeof b, "offset %x: original %02x, ours %02x", w.first - kImageBase, w.second, mem_[w.first]); say(b); }
    }
    for (const auto& w : before) {
      if (!timerOwned(w.first) && !origPost.count(w.first) && mem_[w.first] != w.second) { char b[120]; std::snprintf(b, sizeof b, "offset %x: original left %02x, ours wrote %02x", w.first - kImageBase, w.second, mem_[w.first]); say(b); }
    }
    for (int i = 0; i < 8; i++)
      if ((routine.outputs >> i & 1) && ours.r[i] != post.r[i]) { char b[120]; std::snprintf(b, sizeof b, "register %d: original %08x, ours %08x", i, post.r[i], ours.r[i]); say(b); }
    if ((routine.outputs & encore::illusions::kCarryOut) && ((ours.flags ^ post.flags) & 1u)) { char b[80]; std::snprintf(b, sizeof b, "carry: original %d, ours %d", post.flags & 1, ours.flags & 1); say(b); }
    if ((routine.outputs & encore::illusions::kFlagsOut) && ((ours.flags ^ post.flags) & kCmpFlags)) { char b[120]; std::snprintf(b, sizeof b, "flags: original %03x, ours %03x", post.flags & kCmpFlags, ours.flags & kCmpFlags); say(b); }
    if (routine.video) {
      for (int pl = 0; pl < 4; pl++) {
        const auto& a = vgaOrig.planes[static_cast<std::size_t>(pl)];
        const auto& o = vga.planes[static_cast<std::size_t>(pl)];
        for (std::size_t i = 0; i < a.size(); i++)
          if (a[i] != o[i]) { char b[120]; std::snprintf(b, sizeof b, "video plane %d offset %zx: original %02x, ours %02x", pl, i, a[i], o[i]); say(b); break; }
      }
      if (vga.seq[2] != vgaOrig.seq[2]) { char b[80]; std::snprintf(b, sizeof b, "map mask: original %02x, ours %02x", vgaOrig.seq[2], vga.seq[2]); say(b); }
      vgaRestore(vgaOrig);
    }
    extRestore(extPost);
    // memory as the original left it
    for (const auto& w : before) mem_[w.first] = w.second;
    for (const auto& w : origPost) mem_[w.first] = w.second;
    auto& st = hookStats_[routine.name];
    st.calls++;
    st.instructions += cpu.executed - active_.executed;
    if (!problem.empty()) st.bad++;
  }
  void hookReport() const {
    for (const auto& s : hookStats_) std::fprintf(stderr, "%-28s %9llu calls, %llu differ, %llu instructions a call\n", s.first.c_str(), static_cast<unsigned long long>(s.second.calls), static_cast<unsigned long long>(s.second.bad), static_cast<unsigned long long>(s.second.calls ? s.second.instructions / s.second.calls : 0));
  }
  /// What the extender's services keep (the memory's next place, the selectors, the interrupt handlers): a check runs ours from what the original began with.
  struct ExtState { u32 heap; std::vector<Descriptor> gdt; u16 low, vram, buffer, stub; u32 env; Far handler[16]; unsigned key; };
  ExtState extState() const { ExtState e{heap_, cpu.gdt, lowSel_, vramSel_, bufferSel_, stubSel_, envAt_, {}, keyIndex_}; for (int i = 0; i < 16; i++) e.handler[i] = handler_[i]; return e; }
  void extRestore(const ExtState& e) { heap_ = e.heap; cpu.gdt = e.gdt; lowSel_ = e.low; vramSel_ = e.vram; bufferSel_ = e.buffer; stubSel_ = e.stub; envAt_ = e.env; for (int i = 0; i < 16; i++) handler_[i] = e.handler[i]; keyIndex_ = e.key; }
  ExtState extPre_;
  u32 watch_ = 0, watched_ = 0;
  u16 stubSel_ = 0;
  u32 forceTable_ = 0, envAt_ = 0;
  std::map<u32, u64> interrupted_;  ///< where the timer interrupt found the program: what it spends its time on
  unsigned keyIndex_ = 0;
};


}  // namespace oracle32
