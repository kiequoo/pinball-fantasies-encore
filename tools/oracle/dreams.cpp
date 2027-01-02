// The referee for Pinball Dreams' rules (docs/dreams.md): PD.EXE's own routines, run on the
// referee's processor, and ours (engine/dreams/PdRules), given the same ball; after each
// frame the two data segments must be the same, byte for byte. No video or sound: the few
// routines of a frame that only draw are made to return at once.
//
//   encore-oracle-dreams <PinballDreams dir> [seeds] [frames] [table: 1 Ignition, 2 Steel Wheel, 3 Beat Box]
//   encore-oracle-dreams <PinballDreams dir> --replay [--all] <DREAMS-*.RPL>...   recorded games, run beside PD.EXE
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Cpu.h"
#include "core/File.h"
#include "engine/dreams/DreamsData.h"
#include "engine/dreams/DreamsGame.h"
#include "engine/dreams/PdPhysics.h"
#include "engine/dreams/PdRules.h"

using namespace encore;
using namespace encore::dreams;
namespace pda = encore::dreams::at;

namespace {

int gServes = 0;  ///< serves compared by the flow run
int gOvers = 0;  ///< game overs compared by the flow run
int gShift = 0;  ///< (ORACLE_SHIFT) frames to move the keys PD.EXE is given in a serve, to find how they line up
int gSpeed = 1;  ///< Deluxe's ball speed setting (ORACLE_SPEED)
bool gDeluxe = false;  ///< the program is Pinball Dreams Deluxe's: its own addresses, translated from 1993's
bool gPd2 = false;     ///< or Pinball Dreams 2's (PD2.EXE, the same build as Deluxe's: gDeluxe is set too)
constexpr u16 kLoad = 0x0100, kMaps93 = 0x1450, kMapsDx = 0x12a6, kMapsPd2 = 0x1279;

/// Deluxe's PD.EXE against PD2.EXE (re/genpd2dx.py): the places the referee knows as Deluxe has them (found by hand).
struct DxRun { u32 first, last; int shift; };
struct DxCode { u16 first, last, to; };
const std::vector<DxRun>& dxRuns() {
  static const std::vector<DxRun> runs = [] {
    std::vector<DxRun> r;
#define PD2DX_RUN(f, l, s) r.push_back({f, l, s});
#define PD2DX_CODE(f, l, t)
#include "Pd2Dx.inc"
#undef PD2DX_RUN
#undef PD2DX_CODE
    return r;
  }();
  return runs;
}
const std::vector<DxCode>& dxCodes() {
  static const std::vector<DxCode> codes = [] {
    std::vector<DxCode> r;
#define PD2DX_RUN(f, l, s)
#define PD2DX_CODE(f, l, t) r.push_back({f, l, t});
#include "Pd2Dx.inc"
#undef PD2DX_RUN
#undef PD2DX_CODE
    return r;
  }();
  return codes;
}
/// A place in Deluxe's data segment (or its code), in PD2.EXE; unchanged for Deluxe itself.
u16 dxData(u16 a) {
  if (!gPd2) return a;
  for (const auto& r : dxRuns())
    if (a >= r.first && a < r.last) return static_cast<u16>(a + r.shift);
  throw std::runtime_error("no such place in PD2.EXE's data: " + std::to_string(a) + " (Deluxe)");
}
u16 dxCode(u16 a) {
  if (!gPd2) return a;
  for (const auto& c : dxCodes())
    if (a >= c.first && a <= c.last) return static_cast<u16>(c.to + (a - c.first));
  throw std::runtime_error("no such routine in PD2.EXE: " + std::to_string(a) + " (Deluxe)");
}
u16 kData = 0x0a59, kMaps = kMaps93;
// The head of pd:0731, which the referee does not run whole (it calls the table's own part, below): the plunger's place.
template <class P>
void startObjects(P& pd) {
  const auto word = [&](u16 at, u16 v) { pd.data(at) = static_cast<u8>(v), pd.data(static_cast<u16>(at + 1)) = static_cast<u8>(v >> 8); };
  word(0x9237, 1), word(0x9239, 0), word(0x923b, 0x26), word(0x923d, 0x2000), word(0x923f, 0x3d);
}

/// Where a 1993 address is in the program being run (-1 where Deluxe has nothing like it).
int dataAt(u16 a) {
  if (!gDeluxe) return a;
  if (gPd2) return deluxeDataAddress(a, true);
  if (a >= 0x80b7 && a < 0x80bf) return a + 367;  // the upper map's far pointer and the sine table's (no run of the line-up)
  if (a >= 0x9b91 && a < 0x9ba1) return a - 0x4d5;  // the keys: sixteen bytes, at 96bc in Deluxe
  return deluxeDataAddress(a);
}
u16 codeAt(u16 a) {
  if (!gDeluxe) return a;
  // (the routines the line-up cannot tell from their neighbours: found by hand, docs/dreams-flow.md)
  static const std::map<u16, u16> kByHand = {{0x07a9, 0x0788}, {0x0901, 0x08ec}, {0x0a59, 0x0a50}, {0x0bb7, 0x0bba}, {0x1115, 0x1164},
                                              {0x11d3, 0x1233}, {0x131e, 0x1387}, {0x1476, 0x14f9}, {0x0fe0, 0x0ff2},
                                              {0x2276, 0x1f02}, {0x1b57, 0x2864}, {0x1dba, 0x1a45}, {0x1dda, 0x1a68}, {0x2a9e, 0x4aa0}, {0x2a2c, 0x4a55}, {0x2a14, 0x4a55}, {0x1926, 0x1883}, {0x03ce, 0x02d7}, {0x1c48, 0x294e}, {0x01d1, 0x00eb}};  // (Deluxe's waits are one routine, 4a55)
  if (gPd2) {  // (PD2.EXE's four set-ups; the other routines the line-up cannot tell are Deluxe's by hand, and then PD2's by their own line-up)
    static const std::map<u16, u16> kSetUps = {{0x07a9, 0x0780}, {0x0901, 0x08e4}, {0x0a59, 0x0a48}, {0x0bb7, 0x0bb2}};
    if (const auto it = kSetUps.find(a); it != kSetUps.end()) return it->second;
    if (const auto it = kByHand.find(a); it != kByHand.end()) return dxCode(it->second);
    const int pd2 = deluxeCodeAddress(a, true);
    if (pd2 < 0) throw std::runtime_error("no such routine in PD2.EXE: " + std::to_string(a));
    return static_cast<u16>(pd2);
  }
  if (const auto it = kByHand.find(a); it != kByHand.end()) return it->second;
  const int to = deluxeCodeAddress(a);
  if (to < 0) throw std::runtime_error("no such routine in Deluxe's PD.EXE: " + std::to_string(a));
  return static_cast<u16>(to);
}
constexpr u16 kStack = 0x9000, kBack = 0xfff0;
constexpr std::size_t kMapsSize = 0x6d90;  ///< the maps' segment, to the next one
std::size_t kCompared = 0x9f6b;  ///< the data segment's end

struct Flat : oracle::Bus {
  std::vector<u8> ram = std::vector<u8>(1u << 20);
  bool logging = false;
  std::set<u32> unshared;  ///< Deluxe's data read that 1993's has no place for (while logging)
  u8 read(u32 a) override {
    if (logging && gDeluxe) {
      const u32 base = static_cast<u32>(kLoad + kData) << 4;
      if (a >= base && a < base + 0xa000 && legacyDataAddress(static_cast<u16>(a - base), gPd2) < 0) unshared.insert(a - base);
    }
    return ram[a & 0xfffff];
  }
  oracle::Cpu* who = nullptr;
  u32 watch = 0xfffff + 1;  ///< a place to say aloud when it is written
  void write(u32 a, u8 v) override {
    if (a == watch) std::fprintf(stderr, "  write %02x -> %02x at %s (di %04x dx %04x cx %04x si %04x bx %04x)\n", ram[a & 0xfffff], v, who ? who->where().c_str() : "?", who ? who->r[oracle::Cpu::DI] : 0, who ? who->r[oracle::Cpu::DX] : 0, who ? who->r[oracle::Cpu::CX] : 0, who ? who->r[oracle::Cpu::SI] : 0, who ? who->r[oracle::Cpu::BX] : 0);
    ram[a & 0xfffff] = v;
  }
  u8 portIn(u16 port) override { return port == 0x331 ? 0 : port == 0x330 ? 0xfe : oracle::kOpenBus; }  // (a MIDI port that is never busy and always acknowledges: 1993's pd:66a1 would wait for ever)
  void portOut(u16, u8) override {}
  bool interrupt(u8) override { return true; }
};

struct Original {
  Flat bus;
  oracle::Cpu cpu{bus};
  std::function<void(u16)> onIp;    ///< told each instruction's place in the code, if set (to see what a routine does)
  std::function<void(int)> onWait;  ///< told the frames waited so far, as they move (to press keys)
  int leadLamps = -1;              ///< the lamps' calls before the first wait of the serve
  bool countBalls = true;          ///< count each ball frame (pd:1115) as a frame (the ball lost's, which wait on nothing else)
  bool countDraws = false;         ///< count each call of the picture's drawing (pd:4b3e), which is stubbed, as a frame
  bool countPicture = false;       ///< count the picture's own wait (pd:1570) too
  long limit = 3000000;            ///< instructions a call may take (the flow's take many more)
  std::vector<std::pair<int, std::string>> changes;  ///< the display's text, as it changes, by the frames waited so far
  int lastWaits = 0;
  std::vector<int> callers;        ///< where each was called from
  u16 retAddr() { const u32 at = (static_cast<u32>(kStack) << 4) + cpu.r[oracle::Cpu::SP]; return static_cast<u16>(bus.ram[at] | bus.ram[at + 1] << 8); }
  std::vector<int> trace;          ///< each wait's frames, in order (ORACLE_WAITS)
  std::map<int, int> lampFrom;     ///< where the lamps were asked for from
  int lampCalls = 0;               ///< times the lamps' routine (pd:2c01) was called
  int waits = 0;                   ///< frames it has waited for (pd:2a14: one a call)
  PdRules::Line line{};            ///< the characters it has had drawn (pd:2a9e: DL at column 91c1)
  std::set<std::size_t> relocated;  ///< places in the data segment that hold where it was loaded

  explicit Original(const Bytes& exe) {
    const std::size_t header = rd16le(exe, 8) * 16u;
    for (std::size_t i = header; i < exe.size() && i - header + (kLoad << 4) < bus.ram.size(); ++i) bus.ram[(kLoad << 4) + i - header] = exe[i];
    for (std::size_t i = 0; i < rd16le(exe, 6); ++i) {
      const std::size_t at = rd16le(exe, 0x18) + i * 4;
      const u32 where = (static_cast<u32>(kLoad + rd16le(exe, at + 2)) << 4) + rd16le(exe, at);
      const u16 v = static_cast<u16>(bus.ram[where] + (bus.ram[where + 1] << 8) + kLoad);
      relocated.insert(where - (static_cast<u32>(kLoad + kData) << 4));
      relocated.insert(where + 1 - (static_cast<u32>(kLoad + kData) << 4));
      bus.ram[where] = static_cast<u8>(v);
      bus.ram[where + 1] = static_cast<u8>(v >> 8);
    }
    for (std::size_t i = 0x894b; i < 0x9f6bu; ++i) data(static_cast<u16>(i)) = 0;
    cpu.coverageSegment = kLoad;
    bus.who = &cpu;
    // Deluxe adds its front end's ball speed to gravity (pd:1045: 9 + 2 * (speed - 1)); 1 is the normal
    if (gDeluxe) bus.ram[(static_cast<u32>(kLoad + kData) << 4) + dxData(0x9a99)] = static_cast<u8>(gSpeed);
    // and the plunger's key is a word it reads, the key's place and its bit (1993 has it in the code: mov ax,10ah)
    if (gDeluxe) bus.ram[(static_cast<u32>(kLoad + kData) << 4) + dxData(0x9aa0)] = 0x0a, bus.ram[(static_cast<u32>(kLoad + kData) << 4) + dxData(0x9aa1)] = 0x01;
    // the flippers' keys are words like it: 1993's 9b96 bit 4 and 9b97 bit 40h
    if (gDeluxe) {
      const u32 base = static_cast<u32>(kLoad + kData) << 4;
      bus.ram[base + dxData(0x9a9a)] = 0x05, bus.ram[base + dxData(0x9a9b)] = 0x04, bus.ram[base + dxData(0x9a9c)] = 0x06, bus.ram[base + dxData(0x9a9d)] = 0x40;
      bus.ram[base + dxData(0x9a9e)] = 0x07, bus.ram[base + dxData(0x9a9f)] = 0x02;  // (and the nudge's: 9b98 bit 2, mov ax,207h)
    }
    // drawing only: a character's dots and two waits
    line.fill(' ');
    for (const u16 routine : {u16{0x2a9e}, u16{0x2a2c}}) bus.ram[(kLoad << 4) + codeAt(routine)] = oracle::op::ret;
    // (a wait ends with the zero flag set, which ends an object that counts inside its own turn,
    // pd:34c8: push ax, xor ax,ax, pop ax, ret)
    const u8 wait[] = {0x50, 0x31, 0xc0, 0x58, 0xc3};
    for (std::size_t i = 0; i < sizeof wait; ++i) bus.ram[(kLoad << 4) + codeAt(0x2a14) + i] = wait[i];
  }
  u8& maps(u16 at) { return bus.ram[(static_cast<u32>(kLoad + kMaps) << 4) + at]; }
  u8 nothing_ = 0;
  /// A byte of the data segment, by 1993's address (a place Deluxe has no like of reads as nought).
  u8& data(u16 at) {
    const int a = dataAt(at);
    if (a < 0) return nothing_ = 0, nothing_;
    return bus.ram[(static_cast<u32>(kLoad + kData) << 4) + static_cast<u32>(a)];
  }
  /// Our word at a place copied to the program's, an address made the program's own.
  void copyWord(const PdMemory& mine, u16 at, bool address) {
    u16 v = mine.w(at);
    if (address && gDeluxe) {
      const int d = deluxeDataAddress(v, gPd2);
      v = d < 0 ? v : static_cast<u16>(d);
    }
    data(at) = static_cast<u8>(v);
    data(static_cast<u16>(at + 1)) = static_cast<u8>(v >> 8);
  }
  void copyPlayer(const PdMemory& mine) {
    copyWord(mine, 0x64e0, true);
    data(0x64de) = mine.data[0x64de], data(0x64df) = mine.data[0x64df];
    data(0x64e2) = mine.data[0x64e2];
  }
  u8 raw(int a) const { return bus.ram[(static_cast<u32>(kLoad + kData) << 4) + static_cast<u32>(a)]; }
  /// (ORACLE_BASELINE: what already differs after the set-up is not told again: a line-up that puts a table's data where the
  /// referee's places it elsewhere shows there for ever, and hides the play's own differences behind it)
  mutable std::set<std::size_t> baseline_;
  void takeBaseline(const PdMemory& mine) {
    if (!std::getenv("ORACLE_BASELINE")) return;
    baseline_.clear();
    std::set<std::size_t> now;
    for (std::size_t i = 0; i < kCompared; ++i)
      if (differs(mine, i)) now.insert(i);
    baseline_ = std::move(now);
  }
  /// True where our byte at i is not what the program has. Where Deluxe has an address, it is its own.
  bool differs(const PdMemory& mine, std::size_t i) const {
    if (!baseline_.empty() && baseline_.count(i)) return false;
    const int a = dataAt(static_cast<u16>(i));
    // (Deluxe: the maps' places, which are 160h on; the speed and key words set above; the step's leftover error)
    if (gDeluxe && ((i >= 0x80b3 && i < (gPd2 ? 0x80e0u : 0x80bfu)) || (i >= 0x9f5e && i <= 0x9f66))) return false;
    if (gPd2 && (i == 0x8769 || i == 0x876a)) return false;  // (the sound queue: a sound's number, not the rules; PD2's bounce sounds are numbered by its own table)
    if (gPd2 && i >= 0xc000 && (a == 0x8466 || a == 0x8465)) return false;  // (the sound queue's two bytes: 1993's 8769 and 876a, which Deluxe's listing has no place for either)
    if (gPd2 && i >= 0xc000 && a >= 0 && legacyDataAddress(static_cast<u16>(a), true) != static_cast<int>(i)) return false;  // (a byte a home has over, which lies elsewhere too)
    if (gPd2 && i >= 0xc000 && a >= 0 && mine.data[i] != raw(a)) {  // (an object copied whole to a home of its own: the copy is the one that is used)
      for (std::size_t j = 0xc000; j < 0xd000; ++j)
        if (j != i && dataAt(static_cast<u16>(j)) == a && mine.data[j] == raw(a)) return false;
    }
    if (gPd2 && i < 0xc000 && a >= 0 && mine.data[i] != raw(a)) {  // (an object copied whole to a home, which ours uses in its place)
      for (std::size_t j = 0xc000; j < 0xd000; ++j)
        if (dataAt(static_cast<u16>(j)) == a && mine.data[j] == raw(a)) return false;
    }
    if (gPd2 && !std::getenv("ORACLE_INDEX") && i >= 0x4c5f && i < 0x65e1) return false;  // (the maps' index: PD2.EXE builds it when a game starts, and ours is built by the ball's step)
    if (a < 0 || mine.data[i] == raw(a) || relocated.count(static_cast<std::size_t>(a))) return false;
    if (!gDeluxe) return true;
    for (int k = 0; k < 2; ++k) {
      const int s = static_cast<int>(i) - k, d = dataAt(static_cast<u16>(s));
      if (s < 0 || d < 0 || dataAt(static_cast<u16>(s + 1)) != d + 1) continue;
      const u16 ours = mine.w(static_cast<u16>(s)), theirs = static_cast<u16>(raw(d) | raw(d + 1) << 8);
      if (deluxeDataAddress(ours, gPd2) == theirs || deluxeCodeAddress(ours, gPd2) == theirs) return false;
      if ((ours & 0xc000) != 0 && (ours & 0xc000) == (theirs & 0xc000) && deluxeDataAddress(ours & 0x3fff, gPd2) == (theirs & 0x3fff)) return false;  // (an address with a flag: 8000, 4000)
      // an address into the buffers past the shared data, which Deluxe lays out 62 bytes on from 1993
      if (ours >= 0x6000 && theirs == static_cast<u16>(ours + 62)) return false;
    }
    return true;
  }
  void call(u16 routine) {
    cpu.s[oracle::Cpu::CS] = kLoad;
    cpu.s[oracle::Cpu::DS] = cpu.s[oracle::Cpu::ES] = kLoad + kData;
    cpu.s[oracle::Cpu::SS] = kStack;
    cpu.r[oracle::Cpu::SP] = 0xfffe;
    cpu.push(kBack);
    cpu.ip = codeAt(routine);
    const u16 draw = codeAt(0x2a9e), waitAt = codeAt(0x2a14), waitOne = codeAt(0x2a2c), ballAt = codeAt(0x1115), lampsAt = codeAt(0x2c01), drawsAt = codeAt(0x4b3e);
    for (long i = 0; cpu.ip != kBack; ++i) {
      if (i > limit) throw std::runtime_error("PD.EXE did not return from " + std::to_string(routine) + " (1993) at " + cpu.where());
      if (onIp && cpu.s[oracle::Cpu::CS] == kLoad) onIp(cpu.ip);
      if (cpu.s[oracle::Cpu::CS] == kLoad) {
        // (1993's pd:2a14 waits as many frames as AX says, pd:2a2c one; Deluxe's one routine, pd:4a55, one, and a count of them is its pd:4a47)
        if (!gDeluxe && cpu.ip == waitAt) waits += cpu.r[oracle::Cpu::AX], trace.push_back(cpu.r[oracle::Cpu::AX]), callers.push_back(retAddr());
        else if (!gDeluxe && cpu.ip == waitOne && (countPicture || retAddr() != 0x1570)) ++waits, trace.push_back(1), callers.push_back(retAddr());  // (1570: the picture's own, counted with the ball's frame)
        else if (gDeluxe && cpu.ip == waitAt && (!countDraws || retAddr() == dxCode(0x4a4f))) { if (countDraws && leadLamps < 0) leadLamps = lampCalls; ++waits; if (countDraws) trace.push_back(1), callers.push_back(0x4a4f); }  // (in the serve, not the ball's own wait for the retrace)
        if (cpu.ip == lampsAt) ++lampCalls, lampFrom[retAddr()]++;
        if (countDraws && cpu.ip == lampsAt) ++waits, trace.push_back(1), callers.push_back(0x2c01);  // (the lamps move once a frame in the serve, pd:0588 and pd:05a4)
        if (!gDeluxe && countBalls && cpu.ip == ballAt) ++waits, trace.push_back(1), callers.push_back(0x1115);  // (a frame of the ball, which paces itself on the picture)
      }
      if (cpu.ip == draw && cpu.s[oracle::Cpu::CS] == kLoad && data(0x91c1) < line.size())
        line[data(0x91c1)] = static_cast<u8>(cpu.r[oracle::Cpu::DX]);
      if (std::getenv("ORACLE_IPS") && i < 20000) std::printf("%04x ", cpu.ip);
      cpu.step();
      if (waits != lastWaits) {
        lastWaits = waits;
        const std::string now(line.begin(), line.end());
        if (changes.empty() || changes.back().second != now) changes.emplace_back(waits, now);
        if (onWait) onWait(waits);
      }
    }
  }
};

/// The program in the folder: PD.EXE, or Pinball Dreams 2's PD2.EXE.
std::string programName(const std::filesystem::path& dir) {
  return file::findCaseInsensitive(dir, "PD2.EXE") ? "PD2.EXE" : "PD.EXE";
}

/// The files a table's maps are in.
Bytes mapFile(const std::filesystem::path& dir, const char* name, int table) {
  const char* ext = gPd2 ? (table == 0 ? "UND" : table == 1 ? "SFR" : table == 2 ? "MNG" : "STT") : (table == 0 ? "IGN" : table == 1 ? "STW" : table == 2 ? "BBX" : "NTM");
  const auto bytes = file::readAll(dir / (std::string(name) + "." + ext));
  return bytes ? *bytes : Bytes{};
}

/// The ball, a whole frame of play at a time (pd:0682): the ball, the nudge, the plunger and the
/// rules, from a ball let go anywhere, with keys pressed at random. True where they differ.
bool ballRun(const std::filesystem::path& dir, const Bytes& exe, int table, int seed, int frames, std::vector<bool>& reached) {
  std::mt19937 rng(static_cast<unsigned>(seed));
  auto below = [&](unsigned n) { return static_cast<unsigned>(rng() % n); };
  Original pd(exe);
  pd.cpu.coverage = &reached;
  pd.cpu.coverageSegment = kLoad;
  PdMemory mine = PdMemory::load(dir / programName(dir));
  mine.ballSpeed = static_cast<u8>(gSpeed);
  PdRules rules(mine);
  PdPhysics ball(mine);
  const Bytes lower = mapFile(dir, "TBLDETLO", table), upper = (table || gPd2) ? mapFile(dir, "TBLDETHI", table) : Bytes{};
  const Bytes legacy = legacyPdExe(dir / programName(dir));  // (1993's layout, whichever release it is)
  const std::size_t header = rd16le(legacy, 8) * 16u;
  ball.load(ByteView(legacy).subspan(header + kMaps93 * 16u, kMapsSize), lower, upper);
  for (std::size_t i = 0; i < kMapsSize; ++i) pd.maps(static_cast<u16>(i)) = ball.maps()[i];
  if (const char* w = std::getenv("ORACLE_WATCH")) pd.bus.watch = (static_cast<u32>(kLoad + kData) << 4) + static_cast<u32>(dataAt(static_cast<u16>(std::strtol(w, nullptr, 16))));
  rules.setup(table);
  ball.setup(table);
  pd.data(pda::tableNumber) = static_cast<u8>(table);
  startObjects(pd);
  pd.call(table == 0 ? 0x07a9 : table == 1 ? 0x0901 : table == 2 ? 0x0a59 : 0x0bb7);
  pd.call(0x0e08);
  pd.copyWord(mine, 0x6563, true);
  pd.data(0x9c14) = mine.data[0x9c14];
  pd.copyPlayer(mine);
  if (gDeluxe) {  // its maps are far pointers, and it reads them to 0960 and 47e0; ours are at 0800 and 4680
    const u16 lowerAt = 0x0800, upperAt = 0x4680;
    pd.data(0x80b3) = lowerAt & 0xff, pd.data(0x80b4) = lowerAt >> 8;
    pd.data(0x80b7) = upperAt & 0xff, pd.data(0x80b8) = upperAt >> 8;
  }
  pd.call(0x1dba);
  pd.cpu.r[oracle::Cpu::BX] = static_cast<u16>(dataAt(0x80b3));
  pd.call(0x1dda);
  rules.resetBall();  // as a game starts (pd:0fe0)
  pd.call(0x0fe0);

  auto set = [&](u16 where, u16 v) {
    mine.w(where, v);
    pd.data(where) = static_cast<u8>(v);
    pd.data(static_cast<u16>(where + 1)) = static_cast<u8>(v >> 8);
  };
  auto setByte = [&](u16 where, u8 v) { mine.b(where, v), pd.data(where) = v; };

  if (std::getenv("ORACLE_SETUP")) {  // what the two have after the table's set-up, before any play
    int n = 0;
    for (std::size_t i = 0; i < kCompared; ++i)
      if (pd.differs(mine, i) && n++ < 80) std::printf("set-up [%04zx] ours %02x, PD.EXE %02x (words %04x, %04x)\n", i, mine.data[i], pd.data(static_cast<u16>(i)), mine.w(static_cast<u16>(i & ~1u)), pd.data(static_cast<u16>(i & ~1u)) | pd.data(static_cast<u16>((i & ~1u) + 1)) << 8);
    std::printf("set-up: %d bytes differ\n", n);
    std::printf("lamp frames in the reset: ours %d, PD.EXE %d\n", rules.resetLamps, pd.lampCalls);
    if (const char* w = std::getenv("ORACLE_WATCH")) {
      const u16 at = static_cast<u16>(std::strtol(w, nullptr, 16));
      std::printf("[%04x] ours %02x, PD.EXE %02x, differs %d\n", at, mine.data[at], pd.data(at), pd.differs(mine, at) ? 1 : 0);
    }
  }
  bool step_found = false;
  pd.takeBaseline(mine);
  for (int frame = 0; frame < frames && !step_found; ++frame) {
    if (frame % 700 == 0 || (mine.b(0x8f94) == 0xff)) {  // a ball let go somewhere
      setByte(0x8f94, 0);
      const unsigned where = below(4);
      const unsigned x = where == 0 ? 304 : where == 1 ? 60 + below(180) : 16 + below(280);
      const unsigned y = where == 0 ? 500 : where == 1 ? 440 + below(80) : 20 + below(480);
      set(0x9c26, static_cast<u16>(below(1024))), set(0x9c27, static_cast<u16>(x * 4));
      set(0x9c29, static_cast<u16>(below(1024))), set(0x9c2a, static_cast<u16>(y * 4));
      // (the two overlap by a byte, as the program has them: the fraction after the place)
      set(0x9c2e, static_cast<u16>(static_cast<int>(below(3000)) - 1500));
      set(0x9c30, static_cast<u16>(static_cast<int>(below(3000)) - 1500));
    }
    // the keys, held for a while
    const auto key = [&](u16 where, u8 bit, unsigned often) {
      if (below(often) == 0) setByte(where, mine.b(where) ^ bit);
    };
    key(0x9b96, 0x04, 12), key(0x9b97, 0x40, 12), key(0x9b98, 0x02, 90), key(0x9b9b, 0x01, 50);
    if (mine.b(0x8f6d) && below(60) == 0) setByte(0x8f6d, 0);  // a hole lets it go
    if (mine.w(0x8f5f) == 9) set(0x8f5f, 5);
    if (below(2000) == 0) setByte(0x8e93, mine.b(0x8e93) ? 0 : 0xff);  // tilted
    if (mine.b(0x91c3) || mine.b(0x91c2))
      if (below(20) == 0) set(0x91c2, 0), setByte(0x8f90, 0);
    if (mine.b(0x8f61) && below(200) == 0) setByte(0x8f61, 0);
    set(pda::clock, static_cast<u16>(mine.w(pda::clock) + 1));
    for (u16 i : {0x8769, 0x876a}) pd.data(i) = 0xff, mine.data[i] = 0xff;

    try {
      const bool step = std::getenv("ORACLE_STEP") && std::atoi(std::getenv("ORACLE_STEP")) == frame;  // at that frame, say which step first parts them
      const auto check = [&](const char* name) {
        if (!step && !std::getenv("ORACLE_CHECK")) return;
        for (std::size_t i = 0; i < kCompared; ++i)
          if (pd.differs(mine, i)) {
            std::printf("ball seed %d frame %d: after %s [%04zx] ours %02x, PD.EXE %02x\n", seed, frame, name, i, mine.data[i], pd.data(static_cast<u16>(i)));
            step_found = true;
            return;
          }
      };
      if (step) {
        std::printf("before: x %04x/%04x y %04x/%04x v %04x %04x  keys", mine.w(0x9c26), mine.w(0x9c27), mine.w(0x9c29), mine.w(0x9c2a), mine.w(0x9c2e), mine.w(0x9c30));
        for (u16 k = 0x9c00; k < 0x9c50; k += 2) std::printf("%s%04x:%04x", k % 16 ? " " : "\n  ", k, mine.w(k));
        std::printf("\n");
        pd.bus.logging = true;
        if (std::getenv("ORACLE_WATCH")) pd.bus.watch = (static_cast<u32>(kLoad + kData) << 4) + static_cast<u32>(dataAt(static_cast<u16>(std::strtol(std::getenv("ORACLE_WATCH"), nullptr, 16))));
        for (int s = 0; s < 3; ++s) {
          ball.step();
          pd.call(0x2276);
          check("a step");
        }
        pd.bus.logging = false;
        for (const u32 o : pd.bus.unshared) std::printf("  read Deluxe's %04x, which 1993 has no place for\n", o);
        ball.picture();  // (the picture is in 1115 after them: here only ours is run, so the checks stop at the steps)
        pd.data(0x8769) = mine.data[0x8769];
      } else {
        ball.frame();
        pd.call(0x1115);
      }
      check("the ball");
      ball.nudge();
      pd.call(0x11d3);
      check("the nudge");
      ball.plunger();
      pd.call(0x131e);
      check("the plunger");
      rules.frame();
      for (int spin = 0; rules.busy(); ++spin) {
        if (spin > 100000) throw std::runtime_error("the rules were busy for ever");
        rules.frame();
      }
      pd.call(0x1476);
      check("the rules");
    } catch (const std::exception& e) {
      std::printf("ball seed %d frame %d: %s\n", seed, frame, e.what());
      return true;
    }
    int differences = 0;
    for (std::size_t i = 0; i < kCompared; ++i)
      if (pd.differs(mine, i))
        if (differences++ < (std::getenv("ORACLE_ALL") ? 60 : 12)) std::printf("ball seed %d frame %d: [%04zx] ours %02x, PD.EXE %02x (words %04x, %04x)\n", seed, frame, i, mine.data[i], pd.data(static_cast<u16>(i)), mine.w(static_cast<u16>(i & ~1u)), pd.data(static_cast<u16>(i & ~1u)) | pd.data(static_cast<u16>((i & ~1u) + 1)) << 8);
    for (std::size_t i = 0; i < kMapsSize; ++i)
      if (ball.maps()[i] != pd.maps(static_cast<u16>(i)))
        if (differences++ < 16) std::printf("ball seed %d frame %d: map [%04zx] ours %02x, PD.EXE %02x\n", seed, frame, i, ball.maps()[i], pd.maps(static_cast<u16>(i)));
    if (differences) return true;
  }
  return false;
}

/// The flow, from a ball lost (pd:1639): a game started in both, a ball drained at some point of it, and
/// what each does until the next ball is served or the game is over: the frames it takes, the display it
/// ends on, and the data it ends with.
bool flowRun(const std::filesystem::path& dir, const Bytes& exe, int table, int seed, int rounds) {
  std::mt19937 rng(static_cast<unsigned>(seed) * 7919u);
  auto below = [&](unsigned n) { return static_cast<unsigned>(rng() % n); };
  const DreamsData data = DreamsData::load(dir, table);
  bool bad = false;
  for (int round = 0; round < rounds; ++round) {
    DreamsGame::Setup setup;
    setup.options.balls = below(2) ? 3 : 5;
    for (auto& best : setup.highScores) best.score.digits.fill(9), best.name = {'A', 'A', 'A'};  // (none to beat: no name is asked for)
    DreamsGame game(data, setup);
    const int players = 1 + static_cast<int>(below(4));
    game.probeStart(players);
    PdMemory& mine = game.memory();
    Original pd(exe);
    pd.limit = 400000000;  // (a serve that is never launched would run a long time: it is not run for ever)
    for (std::size_t i = 0; i < kMapsSize; ++i) pd.maps(static_cast<u16>(i)) = game.probeBall().maps()[i];
    pd.data(pda::tableNumber) = static_cast<u8>(table);
    startObjects(pd);
  pd.call(table == 0 ? 0x07a9 : table == 1 ? 0x0901 : table == 2 ? 0x0a59 : 0x0bb7);
    pd.call(0x0e08);
    pd.copyWord(mine, 0x6563, true);
    pd.data(0x9c14) = mine.data[0x9c14];
    if (gDeluxe) {
      const u16 lowerAt = 0x0800, upperAt = 0x4680;
      pd.data(0x80b3) = lowerAt & 0xff, pd.data(0x80b4) = lowerAt >> 8;
      pd.data(0x80b7) = upperAt & 0xff, pd.data(0x80b8) = upperAt >> 8;
    }
    pd.call(0x1dba);
    pd.cpu.r[oracle::Cpu::BX] = static_cast<u16>(dataAt(0x80b3));
    pd.call(0x1dda);
    pd.call(0x0d26);  // a new game
    const auto put = [&](u16 where, u8 v) { mine.b(where, v), pd.data(where) = v; };
    const auto putWord = [&](u16 where, u16 v) { put(where, static_cast<u8>(v)), put(static_cast<u16>(where + 1), static_cast<u8>(v >> 8)); };
    put(0x64df, static_cast<u8>(players - 1));
    put(0x64fd, setup.options.balls);
    put(0x9be0, setup.options.balls);
    pd.call(0x0fe0);  // the first ball
    if (std::getenv("ORACLE_FLOW_SETUP")) {
      int n = 0;
      for (std::size_t i = 0; i < kCompared; ++i)
        if (pd.differs(mine, i) && n++ < 40) std::printf("flow set-up [%04zx] ours %02x, PD.EXE %02x\n", i, mine.data[i], pd.data(static_cast<u16>(i)));
      std::printf("flow set-up: %d bytes differ\n", n);
    }
    {  // the best scores' text (pd:0e45), from a table of random names and scores
      std::array<std::array<u8, 3>, 4> names{};
      std::array<std::array<u8, 12>, 4> digits{};
      for (std::size_t i = 0; i < 4; ++i) {
        for (auto& c : names[i]) c = static_cast<u8>('A' + below(26));
        unsigned top = below(12);
        for (std::size_t k = 0; k < 12; ++k) digits[i][k] = k < top ? u8{0} : static_cast<u8>(below(10));
        if (below(5) == 0) digits[i][11] = 0;
      }
      mine.deluxe = mine.deluxe;  // (the table is the same in both)
      PdRules(mine).setBestScores(table, names, digits);
      for (std::size_t i = 0; i < 4; ++i)
        for (u16 k = 0; k < 9; ++k) pd.data(static_cast<u16>(0x86d5 + table * 0x24 + static_cast<int>(i) * 9 + k)) = mine.b(static_cast<u16>(0x86d5 + table * 0x24 + static_cast<int>(i) * 9 + k));
      PdRules(mine).bestScoresText();
      pd.call(0x0e45);
      for (u16 k = 0x66ef; k < 0x6743; ++k)
        if (mine.b(k) != pd.data(k)) {
          std::printf("flow seed %d round %d: best scores' text [%04x] ours %02x, PD.EXE %02x\n", seed, round, k, mine.b(k), pd.data(k));
          bad = true;
          break;
        }
    }
    {  // (a table no score can beat, so that no name is asked for)
      std::array<std::array<u8, 3>, 4> names{};
      std::array<std::array<u8, 12>, 4> digits{};
      for (auto& n : names) n = {'A', 'A', 'A'};
      for (auto& d : digits) d.fill(9);
      PdRules(mine).setBestScores(table, names, digits);
      for (std::size_t i = 0; i < 4; ++i)
        for (u16 k = 0; k < 9; ++k) pd.data(static_cast<u16>(0x86d5 + table * 0x24 + static_cast<int>(i) * 9 + k)) = mine.b(static_cast<u16>(0x86d5 + table * 0x24 + static_cast<int>(i) * 9 + k));
      PdRules(mine).bestScoresText();
      pd.call(0x0e45);
    }
    // somewhere in the game
    const int player = static_cast<int>(below(static_cast<unsigned>(players))), ball = static_cast<int>(below(setup.options.balls));
    put(0x64de, static_cast<u8>(player));
    put(0x64e2, static_cast<u8>(1 << player));
    const u16 record = static_cast<u16>(pda::players + player * pda::playerSize);
    mine.w(0x64e0, record);
    pd.copyWord(mine, 0x64e0, true);
    put(0x9be1, static_cast<u8>(ball));
    put(0x9be0, static_cast<u8>(setup.options.balls - ball));
    const auto digits = [&](unsigned n) {  // a packed number of n digits
      u8 b = 0;
      for (unsigned i = 0; i < n; ++i) b = static_cast<u8>(b << 4 | below(10));
      return b;
    };
    for (int p = 0; p < players; ++p) {
      const u16 r = static_cast<u16>(pda::players + p * pda::playerSize);
      for (u16 i = 4; i < 10; ++i) put(static_cast<u16>(r + i), below(3) ? digits(2) : 0);
      for (u16 i = 8; i < 16; ++i) put(static_cast<u16>(r + i), i < 11 && below(2) ? digits(2) : 0);  // (a bonus of some thousands: it is counted down in steps)
      putWord(static_cast<u16>(r + 0x10), static_cast<u16>(below(3) ? digits(4) % 0x0100 : 0));
    }
    put(0x8f71, static_cast<u8>(1 + below(5)));  // the multiplier
    put(0x8f6f, below(5) == 0 ? 0xff : 0);       // the bonus held
    put(0x8f6e, below(8) == 0 ? 0xff : 0);       // an extra ball
    const bool tilted = below(6) == 0;
    put(0x8e93, tilted ? 0xff : 0);
    put(0x8f94, 0xff);                           // drained
    if (!tilted && below(3) == 0) {  // a ball locked: it comes back in place of the one lost
      std::vector<u16> locks;
      for (u16 lock = mine.w(0x8990); !(mine.w(lock) & 0x8000); lock = static_cast<u16>(lock + 6)) locks.push_back(lock);
      if (!locks.empty()) {
        put(0x8f62, 0xff);
        putWord(static_cast<u16>(locks[below(static_cast<unsigned>(locks.size()))] + 4), 0xffff);
      }
    }
    if (std::getenv("ORACLE_WAITS")) {
      std::printf("bonus:");
      for (u16 i = 0; i < 8; ++i) std::printf(" %02x", mine.b(static_cast<u16>(record + 8 + i)));
      std::printf("; a step is worth:");
      for (u16 i = 0; i < 8; ++i) std::printf(" %02x", mine.b(static_cast<u16>(0x6544 + i)));
      std::printf("; multiplier %d; PD.EXE's record %04x bonus:", mine.b(0x8f71), pd.data(0x64e0) | pd.data(0x64e1) << 8);
      for (u16 i = 0; i < 8; ++i) std::printf(" %02x", pd.data(static_cast<u16>((pd.data(0x64e0) | pd.data(0x64e1) << 8) + 8 + i)));
      std::printf("\n");
    }
    if (std::getenv("ORACLE_WAITS")) std::printf("before: 654c ours %04x, PD.EXE %04x\n", mine.w(0x654c), pd.data(0x654c) | pd.data(0x654d) << 8);
    game.probePlay(player + 1, ball + 1, tilted);
    try {
      pd.waits = 0;
      if (const char* w = std::getenv("ORACLE_WATCH")) pd.bus.watch = (static_cast<u32>(kLoad + kData) << 4) + static_cast<u32>(dataAt(static_cast<u16>(std::strtol(w, nullptr, 16))));
      pd.call(0x1639);
    } catch (const std::exception& e) {
      std::printf("flow seed %d round %d: PD.EXE: %s\n", seed, round, e.what());
      if (std::getenv("ORACLE_LOOP2")) {
        std::map<u16, int> seen;
        for (int k = 0; k < 3000000; ++k) {
          if (pd.cpu.ip >= 0x1639 && pd.cpu.ip < 0x1930) ++seen[pd.cpu.ip];
          pd.cpu.step();
        }
        std::printf("  in the handler:");
        for (const auto& [ip, n] : seen) std::printf(" %04x:%d", ip, n);
        std::printf("\n");
      }
      if (std::getenv("ORACLE_STACK")) {
        std::printf("  stack:");
        for (int k = 0; k < 24; ++k) {
          const u32 at = (static_cast<u32>(kStack) << 4) + static_cast<u16>(pd.cpu.r[oracle::Cpu::SP] + 2 * k);
          std::printf(" %04x", pd.bus.ram[at] | pd.bus.ram[at + 1] << 8);
        }
        std::printf("\n");
      }
      if (std::getenv("ORACLE_LOOP")) {
        std::printf("  loop:");
        for (int k = 0; k < 400; ++k) {
          if (pd.cpu.ip == 0x364a) std::printf(" bx=%04x(si %04x di %04x)", pd.cpu.r[oracle::Cpu::BX], pd.cpu.r[oracle::Cpu::SI], pd.cpu.r[oracle::Cpu::DI]);
          pd.cpu.step();
        }
        std::printf("\n");
      }
      if (std::getenv("ORACLE_ALL")) {
        const u16 list = static_cast<u16>(pd.data(0x8982) | pd.data(0x8983) << 8);
        std::printf("  8982 -> %04x (ours %04x); its words:", list, mine.w(0x8982));
        for (u16 k = 0; k < 40; k += 2) std::printf(" %04x", pd.data(static_cast<u16>(list + k)) | pd.data(static_cast<u16>(list + k + 1)) << 8);
        std::printf("\n  ours:");
        for (u16 k = 0; k < 40; k += 2) std::printf(" %04x", mine.w(static_cast<u16>(list + k)));
        std::printf("\n  bx %04x si %04x di %04x cx %04x: object words at bx:", pd.cpu.r[oracle::Cpu::BX], pd.cpu.r[oracle::Cpu::SI], pd.cpu.r[oracle::Cpu::DI], pd.cpu.r[oracle::Cpu::CX]);
        for (u16 k = 0; k < 10; k += 2) std::printf(" %04x", pd.data(static_cast<u16>(pd.cpu.r[oracle::Cpu::BX] + k)) | pd.data(static_cast<u16>(pd.cpu.r[oracle::Cpu::BX] + k + 1)) << 8);
        std::printf("\n  64e0 -> %04x (ours %04x)\n", pd.data(0x64e0) | pd.data(0x64e1) << 8, mine.w(0x64e0));
      }
      return true;
    }
    if (std::getenv("ORACLE_WAITS")) {
      std::printf("PD.EXE waits:");
      int run = 0, last = -1, lastFrom = 0;
      for (std::size_t k = 0; k <= pd.trace.size(); ++k) {
        if (k < pd.trace.size() && pd.trace[k] == last && pd.callers[k] == lastFrom) { ++run; continue; }
        if (last >= 0) std::printf(" %dx%d@%04x", run, last, lastFrom);
        if (k < pd.trace.size()) last = pd.trace[k], lastFrom = pd.callers[k], run = 1;
      }
      std::printf("\n");
    }
    std::vector<int> ourWaits;
    std::vector<std::pair<int, std::string>> ourChanges;
    if (std::getenv("ORACLE_WAITS")) game.probeLog(&ourWaits);
    int frames = 0;
    while (frames < 20000 && game.probe() != DreamsGame::Probe::Intro && game.probe() != DreamsGame::Probe::Over && game.probe() != DreamsGame::Probe::Play) {  // (Play: a locked ball is back)
      static const char* ow = std::getenv("ORACLE_OURWATCH");
      const u8 before = ow ? mine.b(static_cast<u16>(std::strtol(ow, nullptr, 16))) : 0;
      game.probeFrame();
      ++frames;
      if (ow && mine.b(static_cast<u16>(std::strtol(ow, nullptr, 16))) != before) std::printf("ours: [%s] %02x -> %02x in frame %d\n", ow, before, mine.b(static_cast<u16>(std::strtol(ow, nullptr, 16))), frames);
      if (std::getenv("ORACLE_WAITS")) {
        const std::string now = game.display();
        if (ourChanges.empty() || ourChanges.back().second != now) ourChanges.emplace_back(frames, now);
      }
      if (std::getenv("ORACLE_BALL") && frames <= 20) std::printf("  ours frame %d: sprite %02x, ball y %04x\n", frames, mine.b(0x9213), mine.w(0x9c29));
    }
    if (std::getenv("ORACLE_WAITS")) {
      std::printf("ours, the script's waits:");
      for (int w : ourWaits) std::printf(" %d", w);
      std::printf("\n");
    }
    if (std::getenv("ORACLE_WAITS")) {
      for (const auto& [f, s] : pd.changes) std::printf("  PD.EXE frame %4d: [%s]\n", f, s.c_str());
      for (const auto& [f, s] : ourChanges) std::printf("  ours   frame %4d: [%s]\n", f, s.c_str());
    }
    const u16 stateAt = 0x8f5f;
    const int theirs = pd.data(stateAt) | pd.data(static_cast<u16>(stateAt + 1)) << 8;
    if (std::getenv("ORACLE_AFTER") && theirs == 5) {  // what the play state does on its first frames after a locked ball came back
      for (int k = 0; k < 3; ++k) {
        pd.countBalls = false;
        try { pd.call(0x0682); } catch (const std::exception& e) { std::printf("after: %s\n", e.what()); break; }
        std::printf("after the locked ball: frame %d state %d, drained %02x\n", k, pd.data(0x8f5f), pd.data(0x8f94));
        if (pd.data(0x8f5f) != 5) break;
      }
    }
    const bool ended = game.probe() == DreamsGame::Probe::Over;
    int differences = 0;
    const auto say = [&](const char* what, int a, int b) {
      if (differences++ < 12)
        std::printf("flow seed %d round %d (player %d of %d, ball %d of %d%s): %s: ours %d, PD.EXE %d\n", seed, round, player + 1, players, ball + 1, setup.options.balls, tilted ? ", tilted" : "", what, a, b);
    };
    if (ended != (theirs == 7)) say("the game is over (1) or the next ball (0)", ended, theirs == 7);
    if (frames != pd.waits) say("frames", frames, pd.waits);
    for (std::size_t i = 0; i < kCompared; ++i)
      // (not compared: the next state's own, or the picture's - the record pointer, the sprites and draw requests, the state, the scroll and the clock - and the sound asked for, which ours has taken)
      // (1993's pd:189b leaves the ball drained when a locked ball comes back, so that its next frame loses it again: ours,
      // as Deluxe does, gives it out as a ball in play; the drained flag is not compared then)
      if (!(i == 0x64e0 || i == 0x64e1 || (i >= 0x7c30 && i < 0x7d00) || i == 0x8769 || i == 0x876a || i == 0x8f5f || i == 0x9baa || i == 0x9bab || i == 0x9bb8 || i == 0x9bb9 || (i == 0x8f94 && theirs == 5 && !gDeluxe)) && pd.differs(mine, i) && differences++ < 12)
        std::printf("flow seed %d round %d (player %d of %d, ball %d of %d): [%04zx] ours %02x, PD.EXE %02x\n", seed, round, player + 1, players, ball + 1, setup.options.balls, i, mine.data[i], pd.data(static_cast<u16>(i)));
    if (std::getenv("ORACLE_WAITS")) for (const auto& [from, n] : pd.lampFrom) std::printf("  pd:2c01 from %04x: %d\n", from, n);
    if (std::getenv("ORACLE_WAITS")) std::printf("lamp frames: ours %d, PD.EXE %d\n", game.rules().lampFrames, pd.lampCalls);
    if (!ended && theirs == 3 && !differences && std::getenv("ORACLE_SERVE")) {
      // the serve (state 3, pd:0548): the ball waits in the lane, the plunger is pulled for a while and let go
      ++gServes;
      pd.waits = 0, pd.trace.clear(), pd.callers.clear(), pd.changes.clear(), pd.lastWaits = 0;
      if (std::getenv("ORACLE_TRACE")) std::printf("serve start: 8a58 PD %02x ours %02x 8f6f %02x/%02x 8f62 %02x/%02x; record PD %04x ours %04x; player PD %d ours %d; 64e2 %02x %02x\n", pd.data(0x8a58), mine.b(0x8a58), pd.data(0x8f6f), mine.b(0x8f6f), pd.data(0x8f62), mine.b(0x8f62), pd.data(0x64e0) | pd.data(0x64e1) << 8, mine.w(0x64e0), pd.data(0x64de), mine.b(0x64de), pd.data(0x64e2), mine.b(0x64e2));
      if (std::getenv("ORACLE_CLOCK")) std::printf("serve start clock ours %04x PD %04x\n", mine.w(0x9bb8), pd.data(0x9bb8) | pd.data(0x9bb9) << 8);
      pd.countPicture = true;
      pd.lampCalls = 0;
      const int ourLamps = game.rules().lampFrames;
      pd.countDraws = true;
      pd.countBalls = false;
      pd.bus.ram[(kLoad << 4) + codeAt(0x4b3e)] = oracle::op::ret;
      const int from = 300 + static_cast<int>(below(200)), hold = 40 + static_cast<int>(below(60));
      const auto down = [&](int frame) { return frame >= from && (frame - from) % 200 < hold; };  // (pulled and let go again and again, until the ball is out)
      const bool tr = std::getenv("ORACLE_TRACE") != nullptr;
      const bool watch = std::getenv("ORACLE_WATCH2") != nullptr;
      std::vector<std::array<u8, 2>> theirsAt;
      std::vector<u16> theirRecord;
      pd.onWait = [&](int w) { if (watch) theirsAt.push_back({pd.data(0x89e4), pd.data(0x8bac)}), theirRecord.push_back(static_cast<u16>(pd.data(0x64e0) | pd.data(0x64e1) << 8)); if (tr && w >= 400 && w < 700) std::printf("PD %d: x %04x y %04x vy %04x key %d rng %04x px %04x py %04x vx %04x vyy %04x pull %04x\n", w, pd.data(0x9211+4)|pd.data(0x9211+5)<<8, pd.data(0x9211+8)|pd.data(0x9211+9)<<8, pd.data(0x9c28)|pd.data(0x9c29)<<8, pd.data(0x9b9b)&1, pd.data(0x76)|pd.data(0x77)<<8, pd.data(0x9c26)|pd.data(0x9c27)<<8, pd.data(0x9c29)|pd.data(0x9c2a)<<8, pd.data(0x9c2e)|pd.data(0x9c2f)<<8, pd.data(0x9c30)|pd.data(0x9c31)<<8, pd.data(0x9c2c)|pd.data(0x9c2d)<<8); pd.data(0x9b9b) = static_cast<u8>(down(w) ? pd.data(0x9b9b) | 1 : pd.data(0x9b9b) & ~1); };
      try {
        pd.call(0x0548);
      } catch (const std::exception& e) {
        std::printf("flow seed %d round %d: PD.EXE serve: %s\n", seed, round, e.what());
        return true;
      }
      pd.onWait = nullptr;
      int serve = 0;
      bool pressed = false;
      while (serve < 40000 && game.probe() != DreamsGame::Probe::Play && game.probe() != DreamsGame::Probe::Attract) {
        const bool want = down(serve);  // (PD.EXE reads the keys after its frame counter has moved)
        if (want != pressed) game.key(Key::ArrowDown, pressed = want);
        const bool wasLane = game.probe() == DreamsGame::Probe::Lane;
        game.probeFrame();
        if (tr && !wasLane && game.probe() == DreamsGame::Probe::Lane) std::printf("ours: the lane begins in frame %d (PD.EXE's first lane lamp is after %d)\n", serve, 5);
        if (tr && serve + 1 >= 400 && serve + 1 < 700) std::printf("ours %d: x %04x y %04x vy %04x key %d rng %04x px %04x py %04x vx %04x vyy %04x pull %04x\n", serve + 1, mine.w(0x9211+4), mine.w(0x9211+8), mine.w(0x9c28), mine.b(0x9b9b)&1, mine.w(0x76), mine.w(0x9c26), mine.w(0x9c29), mine.w(0x9c2e), mine.w(0x9c30), mine.w(0x9c2c));
        if (watch && round == 7 && serve < 14 && static_cast<std::size_t>(serve) < theirsAt.size())
          std::printf("seq %d: record ours %04x PD %04x; 8bac ours %02x PD %02x\n", serve + 1, mine.w(0x64e0), theirRecord[serve], mine.b(0x8bac), theirsAt[serve][1]);
        if (watch && static_cast<std::size_t>(serve) < theirsAt.size() && (theirsAt[serve][0] != mine.b(0x89e4) || theirsAt[serve][1] != mine.b(0x8bac)))
          std::printf("round %d frame %d: 89e4 ours %02x PD %02x, 8bac ours %02x PD %02x, ball x %04x y %04x\n", round, serve + 1, mine.b(0x89e4), theirsAt[serve][0], mine.b(0x8bac), theirsAt[serve][1], mine.w(0x9211 + 4), mine.w(0x9211 + 8));
        ++serve;
      }
      int d3 = 0;
      const auto say3 = [&](const char* what, int a, int b) {
        if (d3++ < 12) std::printf("flow seed %d round %d (serve, plunger %d for %d): %s: ours %d, PD.EXE %d\n", seed, round, from, hold, what, a, b);
      };
      if (std::getenv("ORACLE_WAITS")) {
        std::printf("serve: lead lamps PD.EXE %d, ours %d\n", pd.leadLamps, game.rules().resetLamps);
        std::printf("serve: lamp frames ours %d, PD.EXE %d\n", game.rules().lampFrames - ourLamps, pd.lampCalls);
        std::printf("serve: PD.EXE waits:");
        int run = 0, last = -1, lastFrom = 0;
        for (std::size_t k = 0; k <= pd.trace.size(); ++k) {
          if (k < pd.trace.size() && pd.trace[k] == last && pd.callers[k] == lastFrom) { ++run; continue; }
          if (last >= 0) std::printf(" %dx%d@%04x", run, last, lastFrom);
          if (k < pd.trace.size()) last = pd.trace[k], lastFrom = pd.callers[k], run = 1;
        }
        std::printf("\n");
        for (const auto& [f, s] : pd.changes) std::printf("  PD.EXE frame %4d: [%s]\n", f, s.c_str());
      }
      if (std::getenv("ORACLE_NEXT")) {  // one play frame more on each side, to see whether the exit frame's flags are only a frame early or late
        pd.waits = 0;
        game.probeFrame();
        pd.call(0x0682);
      }
      if (std::getenv("ORACLE_LAMP") && round == 7) {
        const u16 rec = mine.w(0x64e0);
        int idx = 0;
        for (u16 list = mine.w(0x8982); mine.w(list) < 0x8000; list = static_cast<u16>(list + 2))
          for (u16 lamp = mine.w(mine.w(list)); lamp != 0; lamp = mine.w(lamp + 6), ++idx)
            if (rec + 0x18 + idx == 0x8bac || rec + 0x18 + idx == 0x89e4)
              std::printf("lamp #%d at %04x (shown %04x): flags %02x +1 %02x +2 %02x +3 %02x +4 %04x ours shown %02x PD %02x; list %04x\n", idx, lamp, rec + 0x18 + idx, mine.b(lamp), mine.b(lamp + 1), mine.b(lamp + 2), mine.b(lamp + 3), mine.w(lamp + 4), mine.b(rec + 0x18 + idx), pd.data(static_cast<u16>(rec + 0x18 + idx)), list);
        std::printf("record %04x\n", rec);
      }
      if (std::getenv("ORACLE_CLOCK")) std::printf("round %d clock ours %04x PD %04x\n", round, mine.w(0x9bb8), pd.data(0x9bb8) | pd.data(0x9bb9) << 8);
      if (serve != pd.waits) say3("frames", serve, pd.waits);
      const int after = pd.data(0x8f5f) | pd.data(0x8f60) << 8;
      if (after != 5) say3("PD.EXE's state at the end (5 is play)", game.probe() == DreamsGame::Probe::Play ? 5 : -1, after);
      for (std::size_t i = 0; i < kCompared; ++i)
        if (!(i == 0x64e0 || i == 0x64e1 || (i >= 0x7c30 && i < 0x7d00) || i == 0x8769 || i == 0x876a || i == 0x8f5f || (i >= 0x9baa && i < 0x9bbb) || i == 0x9bfc || i == 0x8f76 || i == 0x8f77) && pd.differs(mine, i) && d3++ < 12)
          std::printf("flow seed %d round %d (serve, plunger %d for %d): [%04zx] ours %02x, PD.EXE %02x\n", seed, round, from, hold, i, mine.data[i], pd.data(static_cast<u16>(i)));
      if (d3) bad = true;
    }
    if (ended && theirs == 7 && !differences && std::getenv("ORACLE_OVER")) {
      // the game over (pd:1926): each player's score shown in turn, until the attract mode
      ++gOvers;
      pd.waits = 0, pd.trace.clear(), pd.callers.clear(), pd.changes.clear(), pd.lastWaits = 0;
      pd.countPicture = true;
      pd.lampCalls = 0;
      const int ourLamps = game.rules().lampFrames;
      game.probeOver();
      try {
        pd.call(0x1926);
      } catch (const std::exception& e) {
        std::printf("flow seed %d round %d: PD.EXE game over: %s\n", seed, round, e.what());
        return true;
      }
      int over = 0;
      while (over < 40000 && game.probe() != DreamsGame::Probe::Attract) {
        game.probeFrame();
        ++over;
      }
      int d2 = 0;
      const auto say2 = [&](const char* what, int a, int b) {
        if (d2++ < 12) std::printf("flow seed %d round %d (%d players, game over): %s: ours %d, PD.EXE %d\n", seed, round, players, what, a, b);
      };
      if (over != pd.waits) say2("frames", over, pd.waits);
      if (std::getenv("ORACLE_WAITS")) std::printf("game over: lamp frames ours %d, PD.EXE %d\n", game.rules().lampFrames - ourLamps, pd.lampCalls);
      const int after = pd.data(0x8f5f) | pd.data(0x8f60) << 8;
      if (after != 2) say2("PD.EXE's state at the end (2 is the attract mode)", game.probe() == DreamsGame::Probe::Attract ? 2 : -1, after);
      for (std::size_t i = 0; i < kCompared; ++i)
        // (as above; and the program's own scratch: the name entry's registers and its text, the loops' counters, the
        // column, the idle timer, and each player's record past its score, which a new game clears)
        if (!(i == 0x64e0 || i == 0x64e1 || (i >= 0x7c30 && i < 0x7d00) || i == 0x8769 || i == 0x876a || i == 0x8f5f || i == 0x9baa || i == 0x9bab || i == 0x9bb8 || i == 0x9bb9 ||
              (i >= 0x8e78 && i < 0x8e94) || (i >= 0x8f5a && i < 0x8f60) || i == 0x8f76 || i == 0x8f77 || i == 0x91c1 || i == 0x6690 || i == 0x662e || i == 0x654c || i == 0x654d || (i >= 0x9bb0 && i < 0x9bb8) ||
              (i >= 0x89b8 && i < 0x89b8 + 8 * 0x98 && (i - 0x89b8) % 0x98 >= 0x18)) && pd.differs(mine, i) && d2++ < 12)
          std::printf("flow seed %d round %d (%d players, game over): [%04zx] ours %02x, PD.EXE %02x\n", seed, round, players, i, mine.data[i], pd.data(static_cast<u16>(i)));
      if (d2) bad = true;
    }
    if (differences) bad = true;
    if (bad && !std::getenv("ORACLE_ALL")) return true;
  }
  return bad;
}


/// A recorded game (engine/dreams/DreamsRecording.h) against PD.EXE: the game's keys, at the frames of PD.EXE's own
/// time that they came at, given to the program and to ours, which are run through the game side by side. PD.EXE
/// leads: its state (`8f5f`) says which stage is run, in the way the flow's stages above are (the serve, a ball lost),
/// and play is a frame at a time, each compared as soon as it is run. Where the two part, ours takes the program's
/// value and goes on, as the table's referee does with --all, and each place is said once. What is not compared is what
/// the stages above do not compare (the record pointer, the sprites, the clock...); those are given ours from the
/// program's after each stage. The game's start, the pause and the game over's own name entry are not played: the first
/// is the stages', the others are no frames of play. A key comes at the frame of PD.EXE's time it had in the game as it
/// was played, which can differ by a frame where a state ends (the game played here ends each state where the next
/// begins, as the stages do).
bool replayRun(const std::filesystem::path& dir, const Bytes& exe, const DreamsRecording& rec, bool all) {
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  const int table = rec.table;
  if (rec.amiga) {
    std::printf("the Amiga's physics are not PD.EXE's: not checked\n");
    return false;
  }
  if (rec.rules != 0 && (rec.rules == 2) != gDeluxe) {
    std::printf("played by the %s rules, and this PD.EXE is %s: not checked\n", rec.rules == 2 ? "Deluxe" : "1993", gDeluxe ? "Deluxe's" : "1993's");
    return false;
  }
  const DreamsData data = DreamsData::load(dir, table);
  DreamsGame::Setup setup;
  setup.options.balls = rec.balls;
  setup.options.ballSpeed = rec.ballSpeed;
  setup.options.dreamsRules = rec.rules;
  setup.highScores = rec.highScores;

  // The keys in PD.EXE's time, from the game played as it was (by the frames of the window).
  struct Press { u64 at; Key key; bool down; };
  std::vector<Press> presses;
  int players = 1;
  Key startKey = Key::Enter;
  u64 keyFrame = 0;  ///< the attract mode's frames before the key that began the game
  u64 length = 0;
  {
    DreamsGame played(data, setup);
    bool started = false;
    u64 base = 0;
    std::size_t next = 0;
    for (u32 f = 0; f < rec.frames && !played.left(); ++f) {
      for (; next < rec.events.size() && rec.events[next].frame == f; ++next) {
        const Key k = rec.events[next].key();
        const bool down = rec.events[next].down();
        const bool start = k == Key::Enter || (k >= Key::F1 && k <= Key::F8) || (k >= Key::Digit1 && k <= Key::Digit8);
        if (!started && down && start) {
          started = true;
          startKey = k;
          base = keyFrame = played.pdFrames();
          players = k == Key::Enter ? 1 : k >= Key::Digit1 && k <= Key::Digit8 ? static_cast<int>(k) - static_cast<int>(Key::Digit1) + 1 : static_cast<int>(k) - static_cast<int>(Key::F1) + 1;
        } else if (started && !start && k != Key::P && k != Key::Escape && played.probe() != DreamsGame::Probe::Over && played.probe() != DreamsGame::Probe::Name) {
          presses.push_back({played.pdFrames() - base, k, down});
        }
        played.key(k, down);
      }
      played.frame();
      if (started) length = played.pdFrames() - base;
      if (played.probe() == DreamsGame::Probe::Over || played.probe() == DreamsGame::Probe::Name) break;
    }
    if (!started) {
      std::printf("no game was started in it\n");
      return false;
    }
  }

  if (const char* synth = std::getenv("ORACLE_SYNTH")) {  // (a plunger pulled at one frame for some, whatever was played)
    const int from = std::atoi(synth), hold = std::atoi(std::strchr(synth, ',') + 1);
    presses = {{static_cast<u64>(from), Key::ArrowDown, true}, {static_cast<u64>(from + hold), Key::ArrowDown, false}};
  }
  DreamsGame game(data, setup);
  PdMemory& mine = game.memory();
  Original pd(exe);
  pd.limit = std::getenv("ORACLE_LIMIT") ? std::atol(std::getenv("ORACLE_LIMIT")) : 60000000;  // (a stage that does not end is not run for ever)
  for (std::size_t i = 0; i < kMapsSize; ++i) pd.maps(static_cast<u16>(i)) = game.probeBall().maps()[i];
  if (!gDeluxe)  // (1993's music driver, pd:5eea and pd:5811, talks to a sound card: it plays nothing that is compared)
    for (const u16 at : {0x5eea, 0x5811}) pd.bus.ram[(kLoad << 4) + codeAt(at)] = oracle::op::ret;
  pd.data(pda::tableNumber) = static_cast<u8>(table);
  startObjects(pd);
  pd.call(table == 0 ? 0x07a9 : table == 1 ? 0x0901 : table == 2 ? 0x0a59 : 0x0bb7);
  pd.call(0x0e08);
  pd.copyWord(mine, 0x6563, true);
  pd.data(0x9c14) = mine.data[0x9c14];
  if (gDeluxe) {
    const u16 lowerAt = 0x0800, upperAt = 0x4680;
    pd.data(0x80b3) = lowerAt & 0xff, pd.data(0x80b4) = lowerAt >> 8;
    pd.data(0x80b7) = upperAt & 0xff, pd.data(0x80b8) = upperAt >> 8;
  }
  pd.call(0x1dba);
  pd.cpu.r[oracle::Cpu::BX] = static_cast<u16>(dataAt(0x80b3));
  pd.call(0x1dda);
  const auto state = [&] { return pd.data(0x8f5f) | pd.data(0x8f60) << 8; };
  for (u16 k = 0; k < 4 * 9; ++k) pd.data(static_cast<u16>(0x86d5 + table * 0x24 + k)) = mine.b(static_cast<u16>(0x86d5 + table * 0x24 + k));
  pd.call(0x0e45);
  int stageFrames = 0;
  {  // the start: the key in the attract mode, PD.EXE's own state 2 (pd:01d1) from there to the first ball
    pd.data(0x8f5f) = 2, pd.data(0x8f60) = 0;
    pd.waits = 0;
    bool chosen = false;
    const int pressAt = static_cast<int>(keyFrame);
    pd.onWait = [&](int w) {
      if (w >= pressAt && !chosen) pd.data(0x64df) = static_cast<u8>(players - 1), chosen = true;
    };
    pd.onIp = [&](u16 ip) {
      if (std::getenv("ORACLE_STARTTRACE") && (ip == 0x19b || ip == 0x1bd || ip == 0x1f9))
        std::printf("  PD.EXE at %03x after %d waits: scroll %04x:%04x, delta %04x\n", ip, pd.waits, pd.data(0x9bb2) | pd.data(0x9bb3) << 8, pd.data(0x9bb0) | pd.data(0x9bb1) << 8, pd.data(0x9bb4) | pd.data(0x9bb5) << 8);
    };
    pd.call(0x01d1);
    pd.onIp = nullptr;
    pd.onWait = nullptr;
    int frames = 0;
    for (; frames < 4000 && !(game.probe() != DreamsGame::Probe::Attract); ++frames) {
      if (frames == pressAt) game.key(startKey, true), game.key(startKey, false);
      if (std::getenv("ORACLE_STARTTRACE") && frames >= pressAt && frames % 10 == 0) std::printf("  ours frame %d: scroll %04x:%04x\n", frames, mine.w(0x9bb2), mine.w(0x9bb0));
      game.probeFrame();
    }
    stageFrames = frames - pressAt;
    if (frames != pd.waits) std::printf("replay (the start): frames: ours %d, PD.EXE %d (the key at %d)\n", frames, pd.waits, pressAt);
    const auto put = [&](u16 where, u8 v) { mine.b(where, v), pd.data(where) = v; };
    put(0x64fd, rec.balls);
    put(0x9be0, rec.balls);
    pd.waits = 0;
  }
  game.probeOn();  // (from here each state ends where the next begins)
  const auto skipped = [](std::size_t i) {
    return i == 0x64e0 || i == 0x64e1 || (i >= 0x7c30 && i < 0x7d00) || i == 0x8769 || i == 0x876a || i == 0x8f5f || (i >= 0x9baa && i < 0x9bba) || i == 0x9bfc || i == 0x8f76 || i == 0x8f77 || i < 0x100;  // (the low bytes: the program's own text, which 1993's layout has and Deluxe's buffers reuse)
  };

  const auto adopt = [&] {  // what is not compared is the program's
    for (std::size_t i = 0; i < kCompared; ++i)
      // (only what is a plain number: the sprites' places and the record pointer are the program's own addresses, which ours does not take)
      if (skipped(i) && !(i >= 0x7c30 && i < 0x7d00) && i != 0x64e0 && i != 0x64e1 && dataAt(static_cast<u16>(i)) >= 0) mine.data[i] = pd.data(static_cast<u16>(i));
  };
  std::set<std::size_t> told;
  std::map<std::string, int> places;  ///< places that differ, by the stage they first did
  std::map<std::string, int> frameMisses;  ///< stages that took another number of frames
  int said = 0;
  bool bad = false;
  u64 now = static_cast<u64>(stageFrames);  // PD.EXE's frames since the key
  std::size_t next = 0;
  const char* stage = "the start";
  const auto compare = [&] {
    int here = 0;
    for (std::size_t i = 0; i < kCompared; ++i) {
      if (skipped(i) || !pd.differs(mine, i)) continue;
      if (i == 0x8f95 && std::strcmp(stage, "the start") == 0) continue;  // (ours sets it as the serve begins, which PD.EXE does a call later, in the serve's own state)
      ++here;
      if (std::strcmp(stage, "the start") != 0) bad = true;  // (the start's places are listed, not failed: ours has done the serve's own pd:0fe0 by then)
      if (told.insert(i).second && (++places[stage], std::strcmp(stage, "the serve") != 0 || said++ < 40))
        std::printf("replay frame %llu (%s, player %d ball %d): [%04zx] ours %02x, PD.EXE %02x\n", static_cast<unsigned long long>(now), stage, game.player(), game.ball(), i, mine.data[i], pd.data(static_cast<u16>(i)));
      if (all && dataAt(static_cast<u16>(i)) >= 0) mine.data[i] = pd.data(static_cast<u16>(i));
    }
    return here;
  };
  const auto keyBytes = [&] {  // the keys' sixteen bytes as ours has them
    std::array<u8, 16> k{};
    for (u16 i = 0; i < 16; ++i) k[i] = mine.b(static_cast<u16>(0x9b91 + i));
    return k;
  };
  const auto press = [&](u64 upto) {
    for (; next < presses.size() && presses[next].at <= upto; ++next) game.key(presses[next].key, presses[next].down);
    game.probeKeys();
  };
  const auto hand = [&](const std::array<u8, 16>& k) { for (u16 i = 0; i < 16; ++i) pd.data(static_cast<u16>(0x9b91 + i)) = k[i]; };

  stage = "the start";
  // (ours has done the first ball's two moves of pd:0fe0, the start's and the serve's own, where PD.EXE has done one: the lamps' blink phases and the standing targets differ here, and the serve then begins from PD.EXE's)
  compare();
  adopt();
  stage = "the serve";
  std::vector<std::array<u8, 16>> history;  ///< the keys given in each frame of play
  int stages = 0, playFrames = 0, serves = 0, lost = 0;
  pd.data(0x8f5f) = 3, pd.data(0x8f60) = 0;  // (the first ball is served)
  const u64 end = length + 4000;  // (a game that is still not over where the recording was: the ball is let go on its own)
  try {
    while (now < end && !(bad && !all)) {
      const int st = state();
      if (std::getenv("ORACLE_TRACE")) std::printf("stage: PD.EXE state %d at frame %llu (ours %d)\n", st, static_cast<unsigned long long>(now), static_cast<int>(game.probe()));
      if (std::getenv("ORACLE_TRACE")) std::printf("  frame %llu: PD.EXE state %d, ours %d\n", static_cast<unsigned long long>(now), st, static_cast<int>(game.probe()));
      if (st == 7 || game.probe() == DreamsGame::Probe::Over) {
        if ((st == 7) != (game.probe() == DreamsGame::Probe::Over)) {
          std::printf("replay frame %llu: the game is over in %s, and not in %s\n", static_cast<unsigned long long>(now), st == 7 ? "PD.EXE" : "ours", st == 7 ? "ours" : "PD.EXE");
          bad = true;
        }
        break;
      }
      if (st == 3 && now >= rec.frames) break;  // (the recording ends before this ball's serve: a game that was stopped, not played out)
      if (st == 3) {  // the serve: PD.EXE waits for the ball's launch in one call; ours is run first, and its keys given to it by frame
        stage = "the serve";
        ++serves;
        std::vector<std::array<u8, 16>> keysAt;
        bool laneSaid = false;
        u8 lastRot = 0, lastOff = 0;
        int frames = 0;
        const u64 from = now;
        if (std::getenv("ORACLE_TRACE")) std::printf("the serve begins at frame %llu of the recording's %llu\n", static_cast<unsigned long long>(from), static_cast<unsigned long long>(rec.frames));
        const int lampsBefore = game.rules().lampFrames;
        while (frames < 40000 && game.probe() != DreamsGame::Probe::Play && game.probe() != DreamsGame::Probe::Attract && game.probe() != DreamsGame::Probe::Over) {
          press(from + static_cast<u64>(frames));
          keysAt.push_back(keyBytes());
          if (std::getenv("ORACLE_PLUNGE") && game.probe() == DreamsGame::Probe::Lane && !laneSaid) std::printf("  ours: the lane begins at frame %d\n", frames), laneSaid = true;
          game.probeFrame();
          ++frames;
          if (std::getenv("ORACLE_PLUNGE") && (mine.b(0x8f93) != lastRot || mine.b(0x8f95) != lastOff)) std::printf("  ours frame %d: 8f93 %02x, 8f95 %02x, flipper keys %02x %02x, left drawn %02x right drawn %02x\n", frames, mine.b(0x8f93), mine.b(0x8f95), mine.b(0x9b96), mine.b(0x9b97), mine.b(0x9c04), mine.b(0x9c0c)), lastRot = mine.b(0x8f93), lastOff = mine.b(0x8f95);
          if (const char* at = std::getenv("ORACLE_RAWAT"); at && frames == std::atoi(at)) {
            std::printf("  ours raw at %d:", frames);
            for (u16 i = 0x9bd0; i < 0x9c50; ++i) std::printf("%s%02x", (i & 15) == 0 ? "\n   " : " ", mine.b(i));
            std::printf("\n");
          }
          if (std::getenv("ORACLE_BALLTRACE") && frames >= 1 && frames <= 3000)
            std::printf("  ours %d: x %04x y %04x vx %04x vy %04x pull %04x key %d plunger %02x%02x%02x surf %02x %02x %02x par %04x %04x %04x %04x %04x vs %04x %04x np %04x kick %04x\n", frames, mine.w(0x9c26), mine.w(0x9c29), mine.w(0x9c2e), mine.w(0x9c30), mine.w(0x9c2c), mine.b(0x9b9b) & 1, mine.b(0x923f), mine.b(0x923e), mine.b(0x923d), mine.b(0x9c3b), mine.b(0x9c3c), mine.b(0x9c3d), mine.w(0x9be2), mine.w(0x9be4), mine.w(0x9be6), mine.w(0x9be8), mine.w(0x9bea), mine.w(0x9bec), mine.w(0x9bee), mine.w(0x9bf0), mine.w(0x9bf2));
        }
        if (std::getenv("ORACLE_TRACE")) {
          int pulled = 0;
          for (const auto& k : keysAt) pulled += k[10] & 1;
          int flips = 0, nudges = 0, first = -1;
          for (std::size_t f = 0; f < keysAt.size(); ++f) { if (keysAt[f][5] | keysAt[f][6]) { ++flips; if (first < 0) first = static_cast<int>(f); } nudges += (keysAt[f][7] & 2) != 0; }
          std::printf("the serve: flippers down in %d frames (first %d), nudge in %d\n", flips, first, nudges);
          std::printf("the serve: ours %d frames, the plunger down in %d of them; %zu keys in all\n  down:", frames, pulled, presses.size());
          for (std::size_t f = 0, run = 0; f <= keysAt.size(); ++f) {
            const bool d = f < keysAt.size() && (keysAt[f][10] & 1);
            if (d && !run) run = f + 1;
            if (!d && run) std::printf(" %zu-%zu", run - 1, f - 1), run = 0;
          }
          std::printf("\n");
        }
        pd.waits = 0, pd.trace.clear(), pd.callers.clear(), pd.changes.clear(), pd.lastWaits = 0;
        pd.countPicture = true, pd.countDraws = true, pd.countBalls = false;
        pd.lampCalls = 0;
        pd.bus.ram[(kLoad << 4) + codeAt(0x4b3e)] = oracle::op::ret;
        hand(std::array<u8, 16>{});  // (the keys of the stage before are not held into this one)
        pd.onWait = [&](int w) { if (const char* at = std::getenv("ORACLE_MAPSAT"); at && w == std::atoi(at)) {
            int n = 0;
            for (std::size_t i = 0; i < kMapsSize; ++i)
              if (game.probeBall().maps()[i] != pd.maps(static_cast<u16>(i)) && n++ < 24) std::printf("  maps at wait %d: [%04zx] ours %02x, PD.EXE %02x\n", w, i, game.probeBall().maps()[i], pd.maps(static_cast<u16>(i)));
            std::printf("  maps at wait %d: %d places differ\n", w, n);
          }
          if (const char* at = std::getenv("ORACLE_RAWAT"); at && w == std::atoi(at)) {
            std::printf("  PD raw at %d:", w);
            for (u16 i = 0x9bd0; i < 0x9c50; ++i) std::printf("%s%02x", (i & 15) == 0 ? "\n   " : " ", pd.data(i));
            std::printf("\n");
          }
          if (std::getenv("ORACLE_BALLTRACE") && w >= 0 && w <= 3000) std::printf("  PD  %d: x %04x y %04x vx %04x vy %04x pull %04x key %d surf %02x %02x %02x par %04x %04x %04x %04x %04x vs %04x %04x np %04x kick %04x\n", w, pd.data(0x9c26) | pd.data(0x9c27) << 8, pd.data(0x9c29) | pd.data(0x9c2a) << 8, pd.data(0x9c2e) | pd.data(0x9c2f) << 8, pd.data(0x9c30) | pd.data(0x9c31) << 8, pd.data(0x9c2c) | pd.data(0x9c2d) << 8, pd.data(0x9b9b) & 1, pd.data(0x9c3b), pd.data(0x9c3c), pd.data(0x9c3d), pd.data(0x9be2) | pd.data(0x9be3) << 8, pd.data(0x9be4) | pd.data(0x9be5) << 8, pd.data(0x9be6) | pd.data(0x9be7) << 8, pd.data(0x9be8) | pd.data(0x9be9) << 8, pd.data(0x9bea) | pd.data(0x9beb) << 8, pd.data(0x9bec) | pd.data(0x9bed) << 8, pd.data(0x9bee) | pd.data(0x9bef) << 8, pd.data(0x9bf0) | pd.data(0x9bf1) << 8, pd.data(0x9bf2) | pd.data(0x9bf3) << 8); if (!keysAt.empty()) { auto k = keysAt[std::min<std::size_t>(static_cast<std::size_t>(std::max(w + gShift, 0)), keysAt.size() - 1)]; { const u8 p = k[10], l = k[5], r = k[6]; u8 n = k[7]; k.fill(0); k[10] = p; k[7] = n; { const char* ns = std::getenv("ORACLE_NSHIFT"); /* (the nudge is the loop's last routine, pd:11d3: PD.EXE has read the key a frame before the ball is stepped with its push) */ n = keysAt[std::min<std::size_t>(static_cast<std::size_t>(std::max(w + gShift + (ns ? std::atoi(ns) : -1), 0)), keysAt.size() - 1)][7], k[7] = n; } if (!std::getenv("ORACLE_NOFLIP")) k[5] = l, k[6] = r; } hand(k);  /* (the serve is one call of PD.EXE's, in which a nudge ends in a tilt that does not return here: only the plunger is given) */ } };
        if (std::getenv("ORACLE_PLUNGE")) {  // when PD.EXE's plunger routine (pd:131e) runs, and the key it then sees
          const u16 at = codeAt(0x131e);
          auto before = std::make_shared<std::vector<u8>>(kCompared);
          pd.onIp = [&, at, before](u16 ip) {
            if (ip == at && pd.waits >= 408 && pd.waits <= 417) {
              std::printf("  PD changed before wait %d's plunger routine:", pd.waits);
              int n = 0;
              for (std::size_t i = 0x100; i < kCompared && n < 40; ++i)
                if (dataAt(static_cast<u16>(i)) >= 0 && pd.data(static_cast<u16>(i)) != (*before)[i]) std::printf(" [%04zx] %02x>%02x", i, (*before)[i], pd.data(static_cast<u16>(i))), ++n;
              std::printf("\n");
            }
            if (ip == at && pd.waits >= 407 && pd.waits <= 417) for (std::size_t i = 0; i < kCompared; ++i) (*before)[i] = dataAt(static_cast<u16>(i)) >= 0 ? pd.data(static_cast<u16>(i)) : u8{0};
          };
          pd.onIp = [&, at, before, prev = pd.onIp](u16 ip) { if (prev) prev(ip); };
          if (false) pd.onIp = [&, at](u16 ip) { if (ip == at && pd.waits > 405 && pd.waits < 440) std::printf("  PD plunger routine: wait %d, key byte %02x, y %04x, plunger [923d] %02x%02x%02x pull %02x ballHeld %02x 8f61 %02x\n", pd.waits, pd.data(0x9b9b), pd.data(0x9c29) | pd.data(0x9c2a) << 8, pd.data(0x923f), pd.data(0x923e), pd.data(0x923d), pd.data(0x9c2c), pd.data(0x9c3b + 0), pd.data(0x8f61)); };
        }
        if (std::getenv("ORACLE_NUDGELOG")) {  // every entry of PD.EXE's nudge routine (pd:11d3) with its counters
          const u16 entry = static_cast<u16>(codeAt(0x11d3));
          pd.onIp = [&, entry](u16 ip) {
            if (ip == entry && pd.waits >= 600) std::printf("  PD nudge routine in wait %d: 9bfc %02x 9bfd %02x 9bfe %02x 9c36 %02x key %02x\n", pd.waits, pd.data(0x9bfc), pd.data(0x9bfd), pd.data(0x9bfe), pd.data(0x9c36), pd.data(0x9b91 + 7));
          };
        }
        if (const char* at = std::getenv("ORACLE_STEPSAT")) {  // PD.EXE's ball position at each entry of its step (pd:1f6b) in a wait
          const int in = std::atoi(at);
          const u16 entry = static_cast<u16>(codeAt(0x1f6b)), bounce = static_cast<u16>(codeAt(0x28a6));
          pd.onIp = [&, in, entry, bounce](u16 ip) {
            if (pd.waits == in && ip == bounce) { std::printf("PD BOUNCE"); for (u16 i = 0x9bd0; i < 0x9c50; ++i) std::printf("%s%02x", (i & 15) == 0 ? "\n " : " ", pd.data(i)); std::printf("\n"); }
            if (pd.waits == in && ip == bounce) std::printf("  PD bounce (pd:28a6) in wait %d: vx %04x vy %04x hit angle %02x surface %02x\n", in, pd.data(0x9c2e) | pd.data(0x9c2f) << 8, pd.data(0x9c30) | pd.data(0x9c31) << 8, pd.data(0x9c3c), pd.data(0x9c1f));
            if ((pd.waits == in || pd.waits == in + 1) && ip == entry)
              std::printf("  PD probe bx %04x dx %04x in wait %d: x %04x y %04x vx %04x vy %04x push %04x\n", pd.cpu.r[oracle::Cpu::BX], pd.cpu.r[oracle::Cpu::DX], pd.waits, pd.data(0x9c26) | pd.data(0x9c27) << 8, pd.data(0x9c29) | pd.data(0x9c2a) << 8, pd.data(0x9c2e) | pd.data(0x9c2f) << 8, pd.data(0x9c30) | pd.data(0x9c31) << 8, pd.data(0x9bf0) | pd.data(0x9bf1) << 8);
          };
        }
        if (const char* at = std::getenv("ORACLE_IPSAT")) {  // the routines of the ball's step PD.EXE runs in the wait after this one
          const int from = std::atoi(at);
          auto seen = std::make_shared<std::set<u16>>();
          pd.onIp = [&, from, seen](u16 ip) {
            if (pd.waits == from) seen->insert(ip);
            else if (pd.waits == from + 1 && !seen->empty()) {
              std::printf("  PD.EXE ran in wait %d:", from);
              for (const u16 w : {0x1f6b, 0x1fd7, 0x1fe1, 0x2001, 0x200e, 0x2034, 0x204e, 0x2057, 0x2079, 0x20d1, 0x20e9, 0x2118, 0x2276, 0x1f00, 0x2124, 0x2106, 0x2168, 0x21a6, 0x2276, 0x2388, 0x23af, 0x2439, 0x24e8, 0x2668, 0x2713, 0x2755, 0x27bc, 0x2796}) {
                int to = -1;
                try { to = codeAt(static_cast<u16>(w)); } catch (const std::exception&) {}
                if (to >= 0 && seen->count(static_cast<u16>(to))) std::printf(" %04x", w);
              }
              std::printf("\n");
              seen->clear();
            }
          };
        }
        if (const char* at = std::getenv("ORACLE_IPAT")) {  // says the wait count when PD.EXE (Deluxe) is at an address
          const u16 want = static_cast<u16>(std::strtol(at, nullptr, 16));
          auto prev = pd.onIp;
          pd.onIp = [&, want, prev](u16 ip) { if (prev) prev(ip); if (ip == want) std::printf("  PD.EXE at %04x after %d waits\n", ip, pd.waits); };
        }
        if (const char* w = std::getenv("ORACLE_WATCHSERVE")) pd.bus.watch = (static_cast<u32>(kLoad + kData) << 4) + static_cast<u32>(dataAt(static_cast<u16>(std::strtol(w, nullptr, 16))));
        pd.call(0x0548);
        pd.bus.watch = 0xfffff + 1;
        pd.onIp = nullptr;
        pd.onWait = nullptr;
        if (std::getenv("ORACLE_PLUNGE")) std::printf("  lamp calls in the serve: PD.EXE %d, ours %d\n", pd.lampCalls, game.rules().lampFrames - lampsBefore);
        std::printf("  the serve's lead lamps: PD.EXE %d, ours %d; at its end 8f95 ours %02x PD.EXE %02x, 8f93 ours %02x PD.EXE %02x\n", pd.leadLamps, game.rules().resetLamps, mine.b(0x8f95), pd.data(0x8f95), mine.b(0x8f93), pd.data(0x8f93));
        pd.countPicture = false, pd.countDraws = false, pd.countBalls = true;
        now += static_cast<u64>(frames);
        if (frames != pd.waits) {
          std::printf("replay frame %llu (the serve, player %d ball %d): frames: ours %d, PD.EXE %d\n", static_cast<unsigned long long>(now), game.player(), game.ball(), frames, pd.waits);
          ++frameMisses["the serve"];
          bad = true;
        }
        compare();
        adopt();
        if (state() != 5 || game.probe() != DreamsGame::Probe::Play) {
          if (!(state() == 5 && game.probe() == DreamsGame::Probe::Play)) {
            std::printf("replay frame %llu: after the serve PD.EXE is in state %d, ours %d\n", static_cast<unsigned long long>(now), state(), static_cast<int>(game.probe()));
            bad = true;
            break;
          }
        }
      } else if (st == 5) {  // play, a frame at a time
        stage = "play";
        press(now);
        const auto k = keyBytes();
        hand(k);
        history.push_back(k);
        const bool diagnose = std::getenv("ORACLE_STOPPLAY") != nullptr;
        std::vector<u8> beforeOurs, beforePd;
        if (diagnose) {
          for (std::size_t i = 0; i < kCompared; ++i) beforeOurs.push_back(mine.data[i]), beforePd.push_back(dataAt(static_cast<u16>(i)) >= 0 ? pd.data(static_cast<u16>(i)) : u8{0});
        }
        if (const char* split = std::getenv("ORACLE_SPLIT"); split && static_cast<u64>(std::atoll(split)) == now) {  // the ball's steps one at a time
          std::printf("the shape table at 9bba, before the frame: ours");
          for (u16 i = 0; i < 12; i += 2) std::printf(" %04x", beforeOurs[0x9bba + i] | beforeOurs[0x9bbb + i] << 8);
          std::printf("; PD.EXE");
          for (u16 i = 0; i < 12; i += 2) std::printf(" %04x", beforePd[0x9bba + i] | beforePd[0x9bbb + i] << 8);
          std::printf("\n");
          std::printf("before the frame:");
          for (u16 i = 0x9c00; i < 0x9c50; ++i) std::printf("%s%02x", (i & 15) == 0 ? (i == 0x9c00 ? "\n  9c00:" : i < 0x9c10 ? "" : "\n  ") : " ", beforeOurs[i]);
          std::printf("\n");
          if (const char* w = std::getenv("ORACLE_WATCH")) pd.bus.watch = (static_cast<u32>(kLoad + kData) << 4) + static_cast<u32>(dataAt(static_cast<u16>(std::strtol(w, nullptr, 16))));
          std::set<u16> hit;
          if (std::getenv("ORACLE_IPS2")) pd.onIp = [&](u16 ip) { hit.insert(ip); };
          int step = 0;
          bool parted = false;
          game.probeFrame([&] {
            pd.call(0x2276);
            ++step;
            for (std::size_t i = 0; i < kCompared && !parted; ++i)
              if (!skipped(i) && pd.differs(mine, i)) {
                std::printf("frame %llu, after step %d: [%04zx] ours %02x, PD.EXE %02x (before the frame: ours %02x PD.EXE %02x)\n", static_cast<unsigned long long>(now), step, i, mine.data[i], pd.data(static_cast<u16>(i)), beforeOurs.empty() ? 0 : beforeOurs[i], beforePd.empty() ? 0 : beforePd[i]);
                parted = true;
              }
          });
          pd.onIp = nullptr;
          if (std::getenv("ORACLE_IPS2")) {
            std::printf("PD.EXE ran, in the step's routines:");
            for (const u16 w : {0x1f6b, 0x1fd7, 0x1fe1, 0x2001, 0x200e, 0x2034, 0x204e, 0x2057, 0x2079, 0x20d1, 0x20e9, 0x2118, 0x2276, 0x1f00, 0x2124, 0x2106}) {
              int to = -1;
              try { to = codeAt(static_cast<u16>(w)); } catch (const std::exception&) {}
              std::printf(" %04x->%s%04x%s", w, to < 0 ? "none" : "", to < 0 ? 0 : to, to >= 0 && hit.count(static_cast<u16>(to)) ? "*" : "");
            }
            std::printf("\n");
          }
          std::printf("%s after %d steps\n", parted ? "parted" : "no difference", step);
          return true;
        }
        game.probeFrame();
        pd.call(0x0682);
        // (a drained ball: ours begins the ball lost at once, PD.EXE a turn of its loop later, in pd:1639, which the lost stage compares)
        if (pd.data(0x8f94) != 0) mine.data[0x8f95] = pd.data(0x8f95);
        if (diagnose) {
          std::vector<std::size_t> parted;
          for (std::size_t i = 0; i < kCompared; ++i)
            if (!skipped(i) && pd.differs(mine, i)) parted.push_back(i);
          if (!parted.empty()) {
            std::printf("the first difference in play, frame %llu (player %d ball %d); keys given: left %d right %d nudge %d plunger %d\n", static_cast<unsigned long long>(now), game.player(), game.ball(), (k[5] >> 2) & 1, (k[6] >> 6) & 1, (k[7] >> 1) & 1, k[10] & 1);
            for (const std::size_t i : parted)
              std::printf("  [%04zx] before: ours %02x PD.EXE %02x; after: ours %02x PD.EXE %02x\n", i, beforeOurs[i], beforePd[i], mine.data[i], pd.data(static_cast<u16>(i)));
            std::printf("  the lamps' flag 8f93: before ours %02x PD.EXE %02x, after ours %02x PD.EXE %02x; the keys' bytes before it: ours", beforeOurs[0x8f93], beforePd[0x8f93], mine.data[0x8f93], pd.data(0x8f93));
            for (u16 i = 0; i < 16; ++i) std::printf(" %02x", beforeOurs[0x9b91 + i]);
            std::printf(", PD.EXE");
            for (u16 i = 0; i < 16; ++i) std::printf(" %02x", beforePd[0x9b91 + i]);
            std::printf("\n");
            std::printf("  the flippers and nudge in the last 8 frames of play (left right nudge):");
            for (std::size_t h = history.size() > 8 ? history.size() - 8 : 0; h < history.size(); ++h) std::printf("  %d%d%d", (history[h][5] >> 2) & 1, (history[h][6] >> 6) & 1, (history[h][7] >> 1) & 1);
            std::printf("\n");
            std::printf("  what both changed in that frame (ours -> PD.EXE), the places that agree after it:\n");
            int shown = 0;
            for (std::size_t i = 0; i < kCompared && shown < 60; ++i)
              if (!skipped(i) && !pd.differs(mine, i) && (beforeOurs[i] != mine.data[i]) && shown++ < 60) std::printf("   [%04zx] %02x -> %02x\n", i, beforeOurs[i], mine.data[i]);
            return true;
          }
        }
        compare();
        adopt();
        ++now, ++playFrames;
      } else if (st == 6 || st == 9) {  // a ball lost; or a tilt, which runs on until the ball is drained
        stage = st == 6 ? "a ball lost" : "a tilt";
        ++lost;
        pd.waits = 0;
        const DreamsGame::Probe target = st == 6 ? DreamsGame::Probe::Lost : DreamsGame::Probe::Lost;
        int frames = 0;
        if (st == 9) {
          while (frames < 100000 && game.probe() != target && game.probe() != DreamsGame::Probe::Over) {
            press(now + static_cast<u64>(frames));
            game.probeFrame();
            ++frames;
          }
          hand(keyBytes());  // (as ours leaves them: the keys are let go)
          pd.call(0x126d);
        } else {
          while (frames < 20000 && game.probe() != DreamsGame::Probe::Intro && game.probe() != DreamsGame::Probe::Over && game.probe() != DreamsGame::Probe::Play) {
            press(now + static_cast<u64>(frames));
            game.probeFrame();
            ++frames;
          }
          hand(keyBytes());
          pd.call(0x1639);
        }
        now += static_cast<u64>(frames);
        if (frames != pd.waits) {
          std::printf("replay frame %llu (%s, player %d ball %d): frames: ours %d, PD.EXE %d\n", static_cast<unsigned long long>(now), stage, game.player(), game.ball(), frames, pd.waits);
          ++frameMisses[stage];
          bad = true;
        }
        compare();
        adopt();
      } else {
        std::printf("replay frame %llu: PD.EXE is in state %d, which is not played here\n", static_cast<unsigned long long>(now), st);
        break;
      }
      ++stages;
    }
  } catch (const std::exception& e) {
    std::printf("replay frame %llu (%s): %s\n", static_cast<unsigned long long>(now), stage, e.what());
    return true;
  }
  std::printf("%s: %llu frames of PD.EXE's (%d of play, %d serves, %d balls lost or tilts), %zu places differ%s\n", bad ? "DIFFERENT" : "the same",
              static_cast<unsigned long long>(now), playFrames, serves, lost, told.size(), told.empty() ? "" : (all ? " (each said once)" : ""));
  for (const char* what : {"the serve", "play", "a ball lost", "a tilt"})
    std::printf("  %-12s %d places differ, %d stages with another number of frames\n", what, places[what], frameMisses[what]);
  return bad;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: encore-oracle-dreams <PinballDreams dir> [seeds] [frames]\n");
    return 2;
  }
  const std::filesystem::path path = std::filesystem::path(argv[1]) / programName(argv[1]);
  const auto exe = file::readAll(path);
  if (!exe) {
    std::fprintf(stderr, "cannot read %s\n", path.string().c_str());
    return 2;
  }
  gDeluxe = exe->size() < 200000;  // (Pinball Dreams Deluxe's PD.EXE is 77 KB, 1993's 507 KB)
  gPd2 = programName(argv[1]) == "PD2.EXE";
  if (gDeluxe) kData = gPd2 ? 0x088f : 0x08bd, kMaps = gPd2 ? kMapsPd2 : kMapsDx;
  if (gPd2) kCompared = 0xd000;  // (and the homes of PD2's own lists)
  if (argc >= 4 && std::string(argv[2]) == "--replay") {  // recorded games, one after another (--all after them: go on past a difference)
    bool all = false, bad = false;
    for (int i = 3; i < argc; ++i) {
      if (std::string(argv[i]) == "--all") {
        all = true;
        continue;
      }
      const auto bytes = file::readAll(argv[i]);
      const auto rec = bytes ? DreamsRecording::load(*bytes) : std::nullopt;
      if (!rec) {
        std::printf("%s: not a Pinball Dreams recording\n", argv[i]);
        bad = true;
        continue;
      }
      std::printf("%s\n", std::filesystem::path(argv[i]).filename().string().c_str());
      bad |= replayRun(argv[1], *exe, *rec, all);
    }
    return bad ? 1 : 0;
  }
  if (const char* s = std::getenv("ORACLE_SPEED")) gSpeed = std::atoi(s);
  if (const char* s = std::getenv("ORACLE_SHIFT")) gShift = std::atoi(s);
  const int seeds = argc > 2 ? std::atoi(argv[2]) : 20, frames = argc > 3 ? std::atoi(argv[3]) : 20000;
  const int table = argc > 4 ? std::atoi(argv[4]) - 1 : 0;
  std::set<u16> handlers;
  std::vector<bool> reached(0x10000);
  int bad = 0, released = 0;

  for (int seed = 1; seed <= seeds; ++seed) {
    std::mt19937 rng(static_cast<unsigned>(seed));
    auto below = [&](unsigned n) { return static_cast<unsigned>(rng() % n); };
    Original pd(*exe);
    pd.cpu.coverage = &reached;
    pd.cpu.coverageSegment = kLoad;
    if (const char* w = std::getenv("ORACLE_WATCH")) pd.bus.watch = (static_cast<u32>(kLoad + kData) << 4) + static_cast<u32>(dataAt(static_cast<u16>(std::strtol(w, nullptr, 16))));
    PdMemory mine = PdMemory::load(path);
    mine.ballSpeed = static_cast<u8>(gSpeed);
    if (!gDeluxe) pd.bus.ram[(kLoad << 4) + 0x0cfd] = oracle::op::ret;  // the flippers' shapes are the ball's (Deluxe's are placed by its own set-up)
    PdRules rules(mine);
    rules.setup(table);
    if (gDeluxe) PdPhysics(mine).setup(table, false);  // (Deluxe's set-up also places the flippers' shapes, which 1993's cfd skips here)
    pd.data(pda::tableNumber) = static_cast<u8>(table);
    startObjects(pd);
  pd.call(table == 0 ? 0x07a9 : table == 1 ? 0x0901 : table == 2 ? 0x0a59 : 0x0bb7);
    pd.call(0x0e08);
    pd.copyWord(mine, 0x6563, true);
    pd.data(0x9c14) = mine.data[0x9c14];
    pd.copyPlayer(mine);
    if (gDeluxe) {  // (Deluxe's set-up leaves what a game's start clears, as the ball's run does it)
      rules.resetBall();
      pd.call(0x0fe0);
      pd.call(0x1dba);  // each picture's shape, as PdPhysics::setup lists them
    }

    auto set = [&](u16 where, u16 v) {
      mine.w(where, v);
      pd.data(where) = static_cast<u8>(v);
      pd.data(static_cast<u16>(where + 1)) = static_cast<u8>(v >> 8);
    };
    auto setByte = [&](u16 where, u8 v) {
      mine.b(where, v);
      pd.data(where) = v;
    };
    // where there is something to hit
    struct Box { u16 x0, y0, x1, y1; };
    std::vector<Box> boxes;
    // (on the playfield, and on the ramps: pd:2183's lists)
    for (u16 list : {pda::hitRects, pda::lanesA, pda::lanesB, u16{0x8978}, u16{0x897c}, u16{0x8980}})
      for (u16 r = mine.w(list); mine.w(r) != 0xffff; r = static_cast<u16>(r + 10)) {
        boxes.push_back({mine.w(r), mine.w(r + 2), mine.w(r + 4), mine.w(r + 6)});
        if (list != pda::hitRects && list != 0x8978) continue;
        for (u16 t = mine.w(mine.w(r + 8)); t != 0; t = mine.w(t + 4)) boxes.push_back({mine.w(t + 6), mine.w(t + 8), mine.w(t + 10), mine.w(t + 12)});
      }
    if (std::getenv("ORACLE_EVT")) {
      const u16 e = mine.w(0x899a);
      std::printf("899a %04x: %04x %04x %04x %04x; PD [84c4]: ", e, mine.w(e), mine.w(e + 2), mine.w(e + 4), mine.w(e + 6));
      const u16 q = static_cast<u16>(pd.data(0x899a) | pd.data(0x899b) << 8);
      std::printf("PD 899a(translated) %04x: %04x %04x %04x\n", q, pd.data(q) | pd.data(q + 1) << 8, pd.data(q + 2) | pd.data(q + 3) << 8, pd.data(q + 4) | pd.data(q + 5) << 8);
    }
    std::vector<u8> events;
    for (u16 i = 1; mine.w(mine.w(pda::holes) + i * 2) != 0xffff && i < 64; ++i)
      if (mine.w(mine.w(pda::holes) + i * 2) != 0) events.push_back(static_cast<u8>(i));

    // and every object with something to do, to be run without waiting for the ball to earn it
    std::vector<u16> objects;
    for (u32 o = 0; o + 0x30 < kCompared; ++o) {
      if (mine.b(static_cast<u16>(o)) != 0x1e && mine.b(static_cast<u16>(o)) != 0x1f) continue;
      const u16 h = mine.w(static_cast<u16>(o + 0x16));
      for (u16 known : {0x3bfd, 0x3c6a, 0x3d38, 0x3dbd, 0x3dd8, 0x3df5, 0x3dfb, 0x3e16, 0x3e4d, 0x3e71, 0x3f53, 0x4134, 0x4167})
        if (h == known) objects.push_back(static_cast<u16>(o));
    }

    if (std::getenv("ORACLE_ATTRACT")) {  // the attract mode's own frames (pd:03ce), from its set-up, as ours begins it
      rules.attractBegin();
      for (u16 i : {0x8768, 0x7c4b, 0x8e8d, 0x91b5, 0x8e8e, 0x91b4, 0x64de, 0x64df, 0x64e2, 0x8f95, 0x9bb4, 0x9bb5, 0x9bb6, 0x9bb7}) pd.data(i) = mine.data[i];
      pd.call(0x1c48);  // (the set-up's own clearing of the objects' flags, as attractBegin does it)
      // (the lists' places are each program's own: its pointers hold its own addresses)
      for (u16 k = 0; k < 2; ++k) {
        pd.data(static_cast<u16>(0x8f98 + k)) = pd.data(static_cast<u16>(0x8972 + k));
        pd.data(static_cast<u16>(0x8f9a + k)) = pd.data(static_cast<u16>(0x8974 + k));
      }
      {
        const u16 entry = static_cast<u16>(pd.data(0x8f98) | pd.data(0x8f99) << 8);
        const u32 base = static_cast<u32>(kLoad + kData) << 4;
        const u16 object = static_cast<u16>(pd.bus.ram[base + entry] | pd.bus.ram[base + entry + 1] << 8);
        pd.bus.ram[base + object + 1] = 0;
      }
      if (std::getenv("ORACLE_DEBUG"))
        for (std::size_t i = 0; i < kCompared; ++i)
          if (pd.differs(mine, i)) std::printf("before the first frame: [%04zx] ours %02x, PD.EXE %02x\n", i, mine.data[i], pd.data(static_cast<u16>(i)));
      int bad = 0, shown = 0;
      std::set<u16> entries;
      for (int frame = 0; frame < frames && bad < 3; ++frame) {
        entries.insert(mine.w(0x8f98));
        entries.insert(mine.w(0x8f9a));
        if (frame == 0 && std::getenv("ORACLE_DEBUG")) {
          const u16 entry = mine.w(0x8f98);
          std::printf("entry ours %04x, PD.EXE %02x%02x; object %04x flag ours %02x PD %02x; 971a %02x 89b9 %02x\n", entry, pd.data(0x8f99), pd.data(0x8f98), mine.w(entry), mine.b(static_cast<u16>(mine.w(entry) + 1)), pd.data(static_cast<u16>(mine.w(entry) + 1)), pd.data(0x9bdf), pd.data(0x8e8e));
        }
        rules.attractFrame();
        try {
          pd.call(0x03ce);
        } catch (const std::exception& e) {
          std::printf("seed %d frame %d: PD.EXE: %s\n", seed, frame, e.what());
          return 1;
        }
        int d = 0;
        for (std::size_t i = 0; i < kCompared; ++i)
          if (!(i == 0x9baa || i == 0x9bab) && pd.differs(mine, i) && d++ < 40) {
            std::printf("seed %d attract frame %d: [%04zx] ours %02x, PD.EXE %02x\n", seed, frame, i, mine.data[i], pd.data(static_cast<u16>(i)));
            ++shown;
          }
        if (d) ++bad;
      }
      std::printf("seed %d: %d attract frames, %d differ (tour places %zu)\n", seed, frames, bad, entries.size());
      continue;
    }
    pd.takeBaseline(mine);
    bool failed = false;
    for (int frame = 0; frame < frames && !failed; ++frame) {
      if (below(900) == 0) {  // another player's turn
        const unsigned p = below(3);
        rules.setPlayer(static_cast<int>(p));
        pd.copyPlayer(mine);
      }
      set(pda::clock, static_cast<u16>(frame));
      if (table != 0 && !gDeluxe && below(300) == 0) {  // up onto the ramps, or down (Deluxe's re-indexes the map, which this loop has not loaded)
        const bool upper = below(2) != 0;
        rules.setLevel(upper);
        pd.cpu.r[oracle::Cpu::AX] = upper ? 0x00fe : 0x00fd;
        pd.call(0x2176);
      }
      if (below(8) == 0) {
        const Box& box = boxes[below(static_cast<unsigned>(boxes.size()))];
        set(pda::ballX, static_cast<u16>(box.x0 + below(box.x1 - box.x0 + 1u)));
        set(pda::ballY, static_cast<u16>(box.y0 + below(box.y1 - box.y0 + 1u)));
      } else if (below(10) == 0) {
        set(pda::ballX, static_cast<u16>(below(320)));
        set(pda::ballY, static_cast<u16>(below(512)));
      }
      if (below(60) == 0 && !events.empty()) setByte(pda::mapEvent, events[below(static_cast<unsigned>(events.size()))]);
      if (below(100) == 0) setByte(0x8f93, 0xff);          // a flipper, which turns the lamps
      if (below(2000) == 0) setByte(0x8f72, 0xff);
      if (mine.b(0x91c3) || mine.b(0x91c2)) {              // the display has shown the message
        if (below(20) == 0) { set(0x91c2, 0); setByte(0x8f90, 0); }
      }
      if (mine.b(0x8f61) && below(200) == 0) setByte(0x8f61, 0);  // the next ball is served

      if (below(150) == 0 && !objects.empty() && mine.w(pda::eventTop) < pda::eventStack + 64) {
        const u16 top = mine.w(pda::eventTop);
        const u16 object = objects[below(static_cast<unsigned>(objects.size()))];
        set(top, 0);
        set(static_cast<u16>(top + 2), object);
        set(pda::eventTop, static_cast<u16>(top + 4));
        pd.copyWord(mine, static_cast<u16>(top + 2), true);
        pd.copyWord(mine, pda::eventTop, true);
      }

      if (std::getenv("ORACLE_RAW") && frame == 1 && gDeluxe) {
        const u32 base = static_cast<u32>(kLoad + kData) << 4;
        auto raw = [&](u32 at) { return static_cast<unsigned>(pd.bus.ram[base + at] | pd.bus.ram[base + at + 1] << 8); };
        const u32 cell = raw(0x84c4);
        std::printf("PD raw [84c4]=%04x: %04x %04x %04x %04x; target %04x: %04x %04x %04x %04x\n", cell, raw(cell), raw(cell + 2), raw(cell + 4), raw(cell + 6), raw(cell + 2), raw(raw(cell + 2)), raw(raw(cell + 2) + 2), raw(raw(cell + 2) + 4), raw(raw(cell + 2) + 6));
        std::printf("ours [899a]=%04x: %04x %04x %04x %04x\n", mine.w(0x899a), mine.w(mine.w(0x899a)), mine.w(mine.w(0x899a) + 2), mine.w(mine.w(0x899a) + 4), mine.w(mine.w(0x899a) + 6));
      }
      if (std::getenv("ORACLE_TRACE")) std::fprintf(stderr, "seed %d frame %d\n", seed, frame);
      bool full = false;  // a lock with a ball in it
      int locks = 0;
      for (u16 lock = mine.w(0x8990); !(mine.w(lock) & 0x8000); lock = static_cast<u16>(lock + 6)) if (++locks > 64) { std::printf("seed %d frame %d: the list of locks does not end\n", seed, frame); return 1; } else full |= (mine.w(static_cast<u16>(lock + 4)) & 0x8000) != 0;
      try {
        if (below(1500) == 0) {
          rules.newBall();
          pd.call(0x1b57);
        }
        if (below(1500) == 0) {
          rules.resetBall();
          pd.call(0x0fe0);
        }
        if (full && below(100) == 0) {
          rules.releaseLocked();
          pd.call(0x189b);
          ++released;
        }
      } catch (const std::exception& e) {
        std::printf("seed %d frame %d: %s\n", seed, frame, e.what());
        failed = true;
        break;
      }

      try {
        for (u16 i = pda::eventStack; i < mine.w(pda::eventTop); i += 4)
          handlers.insert(mine.w(mine.w(i + 2) + 0x16));
        if (std::getenv("ORACLE_HTRACE") && mine.w(pda::eventTop) > pda::eventStack) for (u16 i = pda::eventStack; i < mine.w(pda::eventTop); i += 4) std::printf("frame %d: event kind %04x object %04x handler %04x\n", frame, mine.w(i), mine.w(i + 2), mine.w(mine.w(i + 2) + 0x16));
        if (std::getenv("ORACLE_HTRACE")) {  // (and the program's own stack of events, as it holds it)
          const auto pw = [&](u16 at) { return static_cast<u16>(pd.data(at) | pd.data(static_cast<u16>(at + 1)) << 8); };
          const u16 top = pw(pda::eventTop);
          const int theirsTop = deluxeDataAddress(top, gPd2);
          std::printf("frame %d: PD event top %04x (ours %04x)\n", frame, top, mine.w(pda::eventTop));
          (void)theirsTop;
          for (u16 i = static_cast<u16>(pda::eventStack); i < mine.w(pda::eventTop); i = static_cast<u16>(i + 4)) {
            const u16 object = static_cast<u16>(pd.data(i) | pd.data(static_cast<u16>(i + 2)) << 8);
            std::printf("   PD entry %04x: %04x %04x\n", i, pw(i), pw(static_cast<u16>(i + 2)));
            (void)object;
          }
        }
        // the sound requests are the driver's to take each frame: cleared, so that a frame which
        // asks again must ask in both
        for (u16 i : {0x8769, 0x876a}) pd.data(i) = 0xff, mine.data[i] = 0xff;
        static const int tiltFrom = std::getenv("ORACLE_TILT") ? std::atoi(std::getenv("ORACLE_TILT")) : -1;
        if (tiltFrom >= 0 && frame >= tiltFrom) {  // the tilt state's frame (pd:126d), not the rules'
          if (frame == tiltFrom) setByte(0x8e93, 0xff);
          rules.tiltFrame();
          pd.call(0x3121);
          pd.call(0x3119);
          pd.call(0x2c01);
          pd.call(0x38e5);
        } else {
        const char* ow = std::getenv("ORACLE_OURWATCH2");
        const u16 owAt = ow ? static_cast<u16>(std::strtol(ow, nullptr, 16)) : 0;
        const u8 owBefore = ow ? mine.b(owAt) : 0;
        rules.frame();
        if (ow && mine.b(owAt) != owBefore) std::printf("ours: [%04x] %02x -> %02x in frame %d\n", owAt, owBefore, mine.b(owAt), frame);
        for (int spin = 0; rules.busy(); ++spin) {
        if (spin > 100000) throw std::runtime_error("the rules were busy for ever");
        rules.frame();
      }
        pd.call(0x1476);
        }
      } catch (const std::exception& e) {
        // (the program goes round for ever in some states a random push of an object makes, the prize wheel
        // with a place that is not in its list: ours does too, so the seed ends there, not as a failure)
        if (std::string(e.what()).find("did not return") != std::string::npos) {
          std::printf("seed %d frame %d: %s (ended)\n", seed, frame, e.what());
          break;
        }
        std::printf("seed %d frame %d: %s\n", seed, frame, e.what());
        failed = true;
        break;
      }
      int differences = 0;
      for (std::size_t i = 0; i < pd.line.size(); ++i)
        if (rules.line()[i] != pd.line[i]) {
          if (differences == 0 && std::getenv("ORACLE_MSG")) {
            const u16 msg = mine.w(0x91c2);
            std::printf("  message %04x: ours", msg);
            for (int k = 0; k < 24; ++k) std::printf(" %02x", mine.b(static_cast<u16>(msg + k)));
            std::printf("\n  PD      %04x:", pd.data(0x91c2) | pd.data(0x91c3) << 8);
            for (int k = 0; k < 24; ++k) std::printf(" %02x", pd.data(static_cast<u16>(msg + k)));
            std::printf("\n");
          }
          if (differences++ < 8) std::printf("seed %d frame %d: column %zu shows ours '%c', PD.EXE '%c'\n", seed, frame, i, rules.line()[i], pd.line[i]);
          failed = true;
        }
      for (std::size_t i = 0; i < kCompared; ++i)
        if (pd.differs(mine, i)) {
          if (differences++ < (std::getenv("ORACLE_ALL") ? 80 : 8)) std::printf("seed %d frame %d: [%04zx] ours %02x, PD.EXE %02x (words %04x, %04x)\n", seed, frame, i, mine.data[i], pd.data(static_cast<u16>(i)), mine.w(static_cast<u16>(i & ~1u)), pd.data(static_cast<u16>(i & ~1u)) | pd.data(static_cast<u16>((i & ~1u) + 1)) << 8);
          failed = true;
        }
    }
    bad += failed ? 1 : 0;
  }

  int balls = 0, ballSteps = 0;
  std::vector<bool> ran(0x10000);
  if (std::getenv("ORACLE_FLOW")) {
    int flows = 0;
    for (int seed = 1; seed <= seeds; ++seed) flows += flowRun(argv[1], *exe, table, seed, frames) ? 1 : 0;
    std::printf("%d of %d seeds differ in the flow (%d serves, %d game overs compared)\n", flows, seeds, gServes, gOvers);
    return flows ? 1 : 0;
  }
  for (int seed = 1; seed <= seeds; ++seed) if (!std::getenv("ORACLE_SEED") || std::atoi(std::getenv("ORACLE_SEED")) == seed) balls += ballRun(argv[1], *exe, table, seed, frames, ran) ? 1 : 0;
  for (std::size_t i = 0x1a8e; i < 0x28bd; ++i) ballSteps += ran[i];
  std::printf("%d of %d seeds differ with the ball moving (%d of its instructions reached)\n", balls, seeds, ballSteps);
  std::printf("%d of %d seeds differ\nhandlers met:", bad, seeds);
  for (u16 h : handlers) std::printf(" %04x", h);
  int steps = 0;
  for (std::size_t i = 0x2c17; i < 0x4190; ++i) steps += reached[i];
  std::printf("\nrule instructions of PD.EXE reached: %d\nlocked balls given back: %d\n", steps, released);
  return bad || balls ? 1 : 0;
}
