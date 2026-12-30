// The Pinball Illusions referee: runs ILLUSION.386 (docs/illusions.md) in a machine of ours, with pMAX's services done by hand.
//   referee <unpacked library folder> [instructions]
// Every service call is logged to stderr with its registers; a service not done yet stops the run, naming it.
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

using namespace ill;

namespace {
constexpr u32 kMemory = 64u << 20;  ///< the machine's memory
constexpr u32 kImageBase = 0x100000;
constexpr u32 kCommandLine = 0x80000;

std::vector<u8> slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw CpuError("cannot read " + path);
  return {std::istreambuf_iterator<char>(f), {}};
}
u32 le32(const std::vector<u8>& d, size_t at) { return d[at] | d[at + 1] << 8 | d[at + 2] << 16 | u32{d[at + 3]} << 24; }
}  // namespace

class Machine : public Bus {
 public:
  explicit Machine(std::string library) : library_(std::move(library)), mem_(kMemory) {}

  u8 read(u32 a) override { if (a >= mem_.size()) throw CpuError("memory read outside"); return mem_[a]; }
  void write(u32 a, u8 v) override { if (a >= mem_.size()) throw CpuError("memory write outside"); mem_[a] = v; }
  u32 portIn(u16 port, int) override { std::fprintf(stderr, "in  %04x\n", port); return 0xff; }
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
    if (n == 0x94 && ah == 0x05) {  // reads into ds:edx (a dword, -1 if there is none); carry on error
      log(("94:05 into " + hex(r[Cpu32::EDX])).c_str());
      carry(true);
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
  std::optional<std::vector<u8>> file(std::string name) {
    if (index_.empty())
      for (const auto& e : std::filesystem::recursive_directory_iterator(library_)) {
        if (!e.is_regular_file()) continue;
        std::string rel = std::filesystem::relative(e.path(), library_).generic_string();
        std::transform(rel.begin(), rel.end(), rel.begin(), [](unsigned char c) { return std::tolower(c); });
        index_[rel] = e.path().string();
      }
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return c == '\\' ? '/' : std::tolower(c); });
    const auto it = index_.find(name);
    if (it == index_.end()) return std::nullopt;
    return slurp(it->second);
  }
  static std::string hex(u32 v) { char b[16]; std::snprintf(b, sizeof b, "%x", v); return b; }
  u8 read8(u32 ds_off) { return cpu.read8(Cpu32::DS, ds_off); }

  void load() {
    const auto file = slurp(library_ + "/ILLUSION.386");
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
  std::string library_;
  std::vector<u8> mem_;
  std::vector<u16> sels_;
  u16 flat_ = 0;
  std::map<u32, u8> covered_;
  std::map<std::string, std::string> index_;
  u32 heap_ = 0x1000000;
};

int main(int argc, char** argv) {
  if (argc < 2) { std::fputs("referee <unpacked library folder> [instructions]\n", stderr); return 2; }
  try {
    Machine m(argv[1]);
    m.load();
    m.run(argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 10'000'000);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}
