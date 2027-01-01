#include "NativeStart.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

#include "Routines.h"
#include "Space.h"
#include "../../../tools/oracle/Vga.h"

namespace encore::illusions {
namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;

constexpr u32 kLinearEnd = 0xd00000;  // the memory the start-up uses, from address 0 (the program is at 0x100000, the blocks it asks for above it)

u32 le32(const std::vector<u8>& v, std::size_t at) { return v[at] | v[at + 1] << 8 | v[at + 2] << 16 | static_cast<u32>(v[at + 3]) << 24; }

/// The extender's part of the start-up: memory blocks with selectors of their own, the library's files, the keyboard's interrupt handler.
class Start {
 public:
  Start(const PmaxLibrary& library, int table, int players) : library_(library), table_(table), players_(players), mem_(kLinearEnd, 0), space_(&mem_[kImageBase], kLinearEnd - kImageBase) {}

  std::vector<u8> run();
  std::vector<u8> runTo();
  std::vector<u8> snapshot() const;

 private:
  struct Segment { u32 base = 0; u32 limit = 0; bool big = false, code = false; };
  u16 makeSelector(u32 base, u32 limit, bool big, bool code) {
    gdt_.push_back({base, limit, big, code});
    return static_cast<u16>((gdt_.size() - 1) * 8);
  }
  u32 allocate(u32 size) {
    const u32 at = heap_;
    heap_ += (size + 0xfff) & ~0xfffu;
    if (heap_ > kLinearEnd) throw std::runtime_error("illusions: the start-up is out of memory");
    return at;
  }
  std::string text(u32 off) const {
    std::string s;
    for (int i = 0; i < 300; i++) { const u8 c = mem_[kImageBase + off + static_cast<u32>(i)]; if (!c) break; s += static_cast<char>(c); }
    return s;
  }
  void service(u8 n, Regs& r);
  void connect();
  void load();

  const PmaxLibrary& library_;
  int table_, players_;
  std::vector<u8> mem_;
  Space space_;
  std::vector<Segment> gdt_;
  std::vector<u16> sels_;
  u32 heap_ = 0x200000;
  u16 videoSel_ = 0, lowSel_ = 0, stubSel_ = 0;
  struct Handler { u32 sel = 0, off = 0; };
  Handler handler_[16];
  oracle::Vga vga_;
};

void Start::service(u8 n, Regs& r) {
  const u8 ah = static_cast<u8>(r.r[Regs::EAX] >> 8);
  r.flags &= ~static_cast<u32>(CF);
  auto block = [&](u32 size, bool withSelector) {
    const u32 at = allocate(size + 0x1000);  // (a page of slack: the program reads a little past the end of what it asked for)
    std::memset(&mem_[at], 0, size);
    r.r[Regs::EAX] = withSelector ? makeSelector(at, ((size + 0xfff) & ~0xfffu) + 0xfff, true, false) : at;
    if (std::getenv("ENCORE_NATIVE_LOG")) std::fprintf(stderr, "%s %x at %x sel %x\n", withSelector ? "block" : "memory", size, at, withSelector ? r.r[Regs::EAX] : 0u);
  };
  if (n == 0x94 && ah == 0x01) {  // a file of the library, whole, in a segment of its own: its selector in ax, its size in edx; carry if there is none
    const u32 edx = r.r[Regs::EDX];
    const auto data = library_.read(text(edx));
    if (!data) { r.flags |= CF; return; }
    const u32 at = allocate(static_cast<u32>(data->size()) + 0x1000);
    std::memcpy(&mem_[at], data->data(), data->size());
    r.r[Regs::EAX] = makeSelector(at, ((static_cast<u32>(data->size()) + 0xfff) & ~0xfffu) + 0xfff, true, false);
    r.r[Regs::EDX] = static_cast<u32>(data->size());
    if (std::getenv("ENCORE_NATIVE_LOG")) std::fprintf(stderr, "load '%s' at %x size %zx sel %x\n", text(edx).c_str(), at, data->size(), r.r[Regs::EAX]);
    return;
  }
  if (n == 0x92 && (ah == 0x01 || ah == 0x06 || ah == 0x09)) { block(r.r[Regs::EBX], false); return; }
  if (n == 0x92 && (ah == 0x04 || ah == 0x07 || ah == 0x0a)) { block(r.r[Regs::EBX], true); return; }
  if (n == 0x92 && (ah == 0x05 || ah == 0x08 || ah == 0x02)) return;  // (memory given back, interrupts held: nothing to do)
  if (n == 0x93 && ah == 0x05) { r.r[Regs::EAX] = videoSel_; return; }
  if (n == 0x93 && ah == 0x0b) { r.r[Regs::EAX] = gdt_.at((r.r[Regs::EBX] & 0xffff) >> 3).base; return; }
  if (n == 0x93 && ah == 0x0c) { r.r[Regs::EAX] = lowSel_; return; }
  if (n == 0x93 && ah == 0x08) {  // an alias of a segment
    const Segment d = gdt_.at((r.r[Regs::EBX] & 0xffff) >> 3);
    r.r[Regs::EAX] = makeSelector(d.base, d.limit, d.big, d.code);
    return;
  }
  if (n == 0x93 && (ah == 0x03 || ah == 0x04 || ah == 0x09)) {  // the handler of a hardware interrupt: 3 gets it (es:edx), 4 sets it, 9 unmasks it
    const u32 irq = r.r[Regs::EBX] & 0xff;
    if (irq >= 16) throw std::runtime_error("illusions: an interrupt above 15");
    if (ah == 0x03) {
      if (!handler_[irq].sel) handler_[irq] = {stubSel_, 0};
      r.r[Regs::EDX] = handler_[irq].off;
      r.esSel = handler_[irq].sel;
    } else if (ah == 0x04) {
      handler_[irq] = {r.esSel, r.r[Regs::EDX]};
    }
    return;
  }
  if (n == 0x10) {  // the BIOS video mode
    if ((r.r[Regs::EAX] >> 8 & 0xff) == 0 && (r.r[Regs::EAX] & 0xff) == 0x13) vga_.setMode(0x13);
    return;
  }
  char what[64];
  std::snprintf(what, sizeof what, "illusions: the extender's service %02x:%02x is not modelled", n, ah);
  throw std::runtime_error(what);
}

void Start::connect() {
  space_.selector = [this](u16 sel) -> u32 {
    const unsigned index = sel >> 3;
    if (index == 0 || index >= gdt_.size()) throw std::runtime_error("illusions: a selector of no segment");
    return gdt_[index].base;
  };
  space_.interrupt = [this](u8 n, Regs& r) { service(n, r); };
  space_.segmentSelector = [this](int seg) -> u32 { return seg == 1 ? sels_[0] : sels_[1]; };
  space_.videoWrite = [this](u32 off, u8 v) { vga_.write(off, v); };
  space_.videoRead = [this](u32 off) { return vga_.read(off); };
  space_.portOut = [this](u16 port, u32 v) { vga_.portOut(port, static_cast<u8>(v)); };
  space_.portIn = [this](u16 port) -> u32 { return vga_.portIn(port); };
  space_.host = [](u32 entry, Regs&) {
    if (entry == 0x6e26 || entry == 0x3d372) return;  // (the waits for the retrace: the time is not kept here)
    if (entry == 0x9f2c || entry == 0x9dc7 || entry == 0x9c0c) return;                       // (a sound asked for: the sound driver is not run here)
    static const bool lenient = std::getenv("ENCORE_NATIVE_LENIENT") != nullptr;
    char what[96];
    std::snprintf(what, sizeof what, "illusions: the original's routine %x is needed and is not ours", entry);
    if (lenient) { std::fprintf(stderr, "%s\n", what); return; }
    throw std::runtime_error(what);
  };
}

/// The program as the extender's loader leaves it: the image, and the selector of the segment each relocation names written where it says.
void Start::load() {
  const auto main386 = library_.read("ILLUSION.386");
  if (!main386) throw std::runtime_error("illusions: the library has no ILLUSION.386");
  const auto& file = *main386;
  const u32 segments = file[9], loadBytes = le32(file, 10);
  const unsigned relocs = file[0x12] | file[0x13] << 8;
  const std::size_t imageAt = 0x14 + 8 * segments;
  std::memcpy(&mem_[kImageBase], &file[imageAt], loadBytes);
  gdt_.assign(8, {});  // (the first selectors are the extender's own)
  sels_.push_back(makeSelector(kImageBase, 0xffffffff, true, true));  // (the code: it also reaches the table programs it loads, as offsets from its own base)
  for (unsigned i = 0; i < segments; i++) sels_.push_back(makeSelector(kImageBase + le32(file, 0x14 + 8 * i), 0xffffffff, true, false));
  for (unsigned i = 0; i < relocs; i++) {
    const std::size_t at = imageAt + loadBytes + 5 * i;
    const u32 where = le32(file, at);
    const u16 s = sels_[file[at + 4] + 1u];
    mem_[kImageBase + where] = s & 255;
    mem_[kImageBase + where + 1] = s >> 8;
  }
  // what the program's own table-number routine (a2c8) is given and keeps, for the table wanted
  for (u32 at : {0xbbadu, 0x98ddu, 0x98f1u, 0x27927u, 0x28ce9u, 0x28e31u, 0x28e4bu, 0xb1a3u}) mem_[kImageBase + at] = static_cast<u8>('0' + table_);
  mem_[kImageBase + 0xcc22] = static_cast<u8>(table_ - 1);
  mem_[kImageBase + 0xa311] = static_cast<u8>(table_);
  mem_[kImageBase + 0xa322] = static_cast<u8>(table_);
}

std::vector<u8> Start::snapshot() const {
  std::vector<u8> out;
  auto put = [&](const void* p, std::size_t n) { const u8* b = static_cast<const u8*>(p); out.insert(out.end(), b, b + n); };
  auto put32 = [&](u32 v) { put(&v, 4); };
  const u32 end = std::min(kLinearEnd, ((heap_ + 0xfffff) & ~0xfffffu) + 0x100000);
  put("ILSN", 4);
  put32(1);
  put32(end - kImageBase);
  put(&mem_[kImageBase], end - kImageBase);
  put32(static_cast<u32>(gdt_.size()));
  for (const auto& d : gdt_) put32(d.base);
  for (const auto& pl : vga_.planes) put(pl.data(), pl.size());
  put(vga_.seq, 8);
  put(vga_.gc, 16);
  put(vga_.crtc, 32);
  put(vga_.attr, 32);
  put(vga_.dac.data(), 768);
  return out;
}

struct Stopped {};

std::vector<u8> Start::run() {
  try {
    return runTo();
  } catch (const Stopped&) {
    return snapshot();
  }
}

std::vector<u8> Start::runTo() {
  load();
  connect();
  const char* stopEnv = std::getenv("ENCORE_NATIVE_STOP");
  const u32 stop = stopEnv ? static_cast<u32>(std::strtoul(stopEnv, nullptr, 16)) : 0;
  Space& m = space_;
  const char* nEnv = std::getenv("ENCORE_NATIVE_STOP_N");
  int nth = nEnv ? std::atoi(nEnv) : 1;
  if (stop) m.beforeCall = [stop, &nth](u32 entry) { if (entry == stop && --nth <= 0) throw Stopped{}; };
  // The selectors and memory the first run of the program (its intro, the chooser, the sound driver) used are left out, with their places kept: the table's program
  // is to lie above kTableCodeBase (the engine tells the table's code by its address), and the numbers in the memory are then the original's.
  gdt_.resize(16);
  videoSel_ = makeSelector(0xa0000, 0xffff, false, false);
  lowSel_ = makeSelector(0, 0xffffffff, true, false);
  stubSel_ = makeSelector(0x205000, 15, true, true);
  gdt_.resize(0x690 / 8);
  heap_ = 0x6ab000;
  vga_.setMode(0x13);
  auto ask = [&](u8 n, u8 ah, Regs& r) { r.r[Regs::EAX] = (r.r[Regs::EAX] & ~0xff00u) | u32{ah} << 8; service(n, r); };
  {  // (a block of 0x13ea bytes the program takes first)
    Regs r;
    r.r[Regs::EBX] = 0x13ea;
    ask(0x92, 0x04, r);
  }
  // (the start of the program copies the tables' first settings, 0x32 bytes for each of four tables, from its data at 8ac to a4)
  std::memcpy(&mem_[kImageBase + 0xa4], &mem_[kImageBase + 0x8ac], 0xc8);
  // a323: the program's start, given its own segment (ds) and the table; it makes an alias of its data and one of its code and goes on at a39c
  m.setW(0xa320, sels_[1]);
  {
    Regs r;
    r.r[Regs::EBX] = sels_[1];
    ask(0x93, 0x08, r);
    m.setW(0xa10b, static_cast<u16>(r.r[Regs::EAX]));
    Regs b;
    b.r[Regs::EBX] = r.r[Regs::EAX];
    ask(0x93, 0x0b, b);
    m.setD(0xa113, b.r[Regs::EAX]);
    m.setW(0xa2c5, sels_[0]);
    Regs c;
    c.r[Regs::EBX] = sels_[0];
    ask(0x93, 0x08, c);
    m.setD(0xa2bb, 0xa39c);
    m.setW(0xa2bf, static_cast<u16>(c.r[Regs::EAX]));
  }
  if (stop == 0xa39c) return snapshot();
  Regs r;
  r.dsBase = kImageBase;  // (the program's data segment starts at its image; es, fs and gs are null there)
  m.call(0xa39c, r);
  // a3e5: the tables, then the sound's start (its blocks are not made here: the place they take is kept), then the table's start
  m.call(0xa624, r);
  m.setW(0xa2b9, 0);
  m.setW(0xbad2, 0);
  gdt_.resize(0x888 / 8);  // (the table's program is then above kTableCodeBase, as the engine tells its code by)
  heap_ = 0x80d000;
  if (stop == 0xb048) return snapshot();
  m.call(0xb048, r);
  if (stop == 0xb928) return snapshot();
  // b928: the inits, then the states the program goes through: 0 (waits for Esc), 1 (the start screen: a game is asked for), 2 (it begins), and 6 (the table's first frame)
  for (u32 entry : {0x2a30eu, 0x29af9u, 0x2fba8u, 0x9311u, 0x30114u, 0x156c4u, 0x1048bu, 0x2ef7au, 0x2ed15u, 0xa654u}) m.call(entry, r);
  m.setB(0xd973, 1);
  m.setW(0xcbcc, 1);
  m.setB(0xcbcb, 0);
  // (the start screen's frames: the display's sweep, the view, the flipper and the lamps' lists, each frame; the sprites' sweep does a few at a frame, so frames are
  // given until the sprites shown are the sprites wanted)
  for (int frame = 0; frame < 400; frame++) {
    const std::vector<u8> shownBefore(&mem_[kImageBase + 0x284bd], &mem_[kImageBase + 0x284bd + 0x100]);
    frameDraw(m, r);
    for (u32 entry : {0x30114u, 0x1048bu}) m.call(entry, r);
    if (frame >= 2 && std::equal(shownBefore.begin(), shownBefore.end(), &mem_[kImageBase + 0x284bd]) && std::equal(shownBefore.begin(), shownBefore.end(), &mem_[kImageBase + 0x283be])) break;
  }
  if (players_ == 0) return snapshot();  // (a table that waits at its start screen for a game to be asked for)
  // (the start screen's key: F1 to F4 for that many players; the keyboard's handler (a076) leaves the key as the last one (a016, cc2f), held (d984 + the scancode), and the
  // game's start screen (2a8a3) adds the number to the players' count at +0xd70 of the world)
  const u32 scancode = 0x3a + static_cast<u32>(players_);
  m.setB(0xa016, static_cast<u8>(scancode));
  m.setB(0xcc2f, static_cast<u8>(scancode));
  m.setB(0xd984 + scancode, 0xff);
  m.setW(m.d(0x14) + 0xd70, static_cast<u16>(players_));
  m.setW(m.d(0x14) + 0x8e, 2);
  if (stop == 0x2a976) return snapshot();
  m.setW(0xcbcc, 2);
  m.call(0x2a976, r);
  return snapshot();
}

}  // namespace

std::vector<u8> nativeSnapshot(const PmaxLibrary& library, int table, int players) { return Start(library, table, players).run(); }

}  // namespace encore::illusions
