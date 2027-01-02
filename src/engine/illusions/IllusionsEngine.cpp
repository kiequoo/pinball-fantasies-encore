#include "IllusionsEngine.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace encore::illusions {

namespace {
std::vector<u8> readFile(const std::filesystem::path& p) {
  std::FILE* f = std::fopen(p.string().c_str(), "rb");
  if (!f) throw std::runtime_error("illusions: no snapshot " + p.string());
  std::vector<u8> v;
  u8 buf[65536];
  for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) v.insert(v.end(), buf, buf + n);
  std::fclose(f);
  return v;
}
constexpr u32 kFrameFlag = 0xbad1;    // the retrace's: a frame is over (the main loop waits for it)
constexpr u32 kScroll = 0xbad2;       // the CRT controller's start address the retrace sets
constexpr u32 kTicks = 0xbad4;        // the timer's count
constexpr u32 kStates = 0xbad6;       // the routines of the ten states of the game, a dword each
constexpr u32 kState = 0xcbcc;        // the state the game is in (a word)
constexpr u32 kPage = 0xd884;         // the second page of a scrolled picture is in use
constexpr u32 kMode = 0xa2;
constexpr u32 kKeys = 0xd984;         // 0xff for a key held, by scancode (+0x80 for the grey ones)
constexpr u32 kKeyToggles = 0xda84;   // flips at every press
constexpr u32 kLastKey = 0xa016, kLastKey2 = 0xcc2f, kGrey = 0xa01d, kSpaceReady = 0xa2c7;
}  // namespace

IllusionsEngine::IllusionsEngine(const std::filesystem::path& snapshot) : IllusionsEngine(readFile(snapshot)) {}

IllusionsEngine::IllusionsEngine(const std::vector<u8>& bytes) : space_(nullptr, 0) {
  std::size_t at = 0;
  auto take = [&](void* to, std::size_t n) {
    if (at + n > bytes.size()) throw std::runtime_error("illusions: the snapshot is cut short");
    std::memcpy(to, bytes.data() + at, n);
    at += n;
  };
  auto get32 = [&]() { u32 v = 0; take(&v, 4); return v; };
  char magic[4];
  take(magic, 4);
  if (std::memcmp(magic, "ILSN", 4) != 0 || get32() != 1) throw std::runtime_error("illusions: not a snapshot");
  mem_.resize(get32());
  take(mem_.data(), mem_.size());
  bases_.resize(get32());
  for (auto& b : bases_) b = get32();
  for (auto& pl : vga_.planes) take(pl.data(), pl.size());
  take(vga_.seq, 8);
  take(vga_.gc, 16);
  take(vga_.crtc, 32);
  take(vga_.attr, 32);
  take(vga_.dac.data(), 768);
  space_ = Space(mem_.data(), mem_.size());
  connect();
}

void IllusionsEngine::connect() {
  space_.host = [this](u32 e, Regs& r) { host(e, r); };
  space_.selector = [this](u16 sel) -> u32 {
    const unsigned index = sel >> 3;
    if (index == 0 || index >= bases_.size()) throw std::runtime_error("illusions: a selector of no segment");
    return bases_[index];
  };
  space_.videoWrite = [this](u32 off, u8 v) { vga_.write(off, v); };
  space_.videoRead = [this](u32 off) { return vga_.read(off); };
  space_.portOut = [this](u16 port, u32 v) { vga_.portOut(port, static_cast<u8>(v)); };
}

/// What ours calls that is not ours: the sound driver's request is handed on; the rest is noted.
void IllusionsEngine::host(u32 entry, Regs& regs) {
  if (entry == 0x9f2c) {  // a sound: the record at [0]
    const u32 rec = space_.d(0);
    if (onSound) onSound({rec, space_.d(rec + 0x16), space_.w(rec + 8), space_.b(rec + 6), space_.b(rec + 4)});
    return;
  }
  if (entry == 0x9f88) {  // the other request of the driver (its eax is 7): two numbers from the record
    const u32 rec = space_.d(0);
    if (onSound) onSound({rec, static_cast<u32>(space_.b(rec + 0x14) | space_.b(rec + 0x12) << 8), 0, space_.b(rec + 6), space_.b(rec + 4), 1});
    return;
  }
  if (entry == 0x9dc7) { music(); return; }
  if (entry == 0x9c0c) return;  // the sound driver's tick: not here
  if (missing_[entry]++ == 0) std::fprintf(stderr, "illusions: the original's routine %x is called and is not ours yet\n", entry);
  (void)regs;
}

/// 9dc7, the part that is the music's: the table leaves what it wants in f5c2 (negative: the music is to change to the tune f5c6 of the set f5c8;
/// positive: a jingle of that place is to be played over it), or a CD track in f5be with the same two numbers as the module's tune to play instead.
/// The original's routine hands them to the driver (functions 8 and 10) and clears them, which the table's code waits for; with no CD here
/// the module's is the music that is played. What a CD's track does (its length, the timer that asks for the next) is not done.
void IllusionsEngine::music() {
  Space& m = space_;
  const u16 cd = m.w(0xf5be);
  const i16 ask = static_cast<i16>(m.w(0xf5c2));
  if (cd) {  // (a CD track asked for: its tune in the module is played instead)
    m.setW(0xf5be, 0);
    m.setW(0xf5c2, 0);
    if (onMusic) onMusic({m.w(0xf5c6), m.w(0xf5c8), false});
    return;
  }
  if (!ask) return;
  m.setW(0xf5c2, 0);
  if (onMusic) onMusic({m.w(0xf5c6), m.w(0xf5c8), ask > 0});
}

void IllusionsEngine::key(u8 code) {  // the keyboard's interrupt (a076)
  Space& m = space_;
  if (!(code & 0x80) && (code == 0x39 || code == 0x38) && m.b(kSpaceReady) == 0) return;
  if (code == 0xe0) { m.setB(kGrey, 0xff); return; }
  const u32 grey = m.b(kGrey) == 0xff ? 0x80 : 0;
  m.setB(kGrey, 0);
  const u32 at = (code & 0x7f) + grey;
  if (!(code & 0x80)) {
    m.setB(kLastKey, code & 0x7f);
    m.setB(kLastKey2, code & 0x7f);
    m.setB(kKeys + at, 0xff);
    m.setB(kKeyToggles + at, static_cast<u8>(~m.b(kKeyToggles + at)));
    m.setB(kSpaceReady, 0);
  } else {
    m.setB(kKeys + at, 0);
    m.setB(kSpaceReady, 0xff);
  }
}

void IllusionsEngine::frame() {
  Space& m = space_;
  // the timer: 100 a second in a video frame's 70
  timerDue_ += 100.0 / 70.0;
  while (timerDue_ >= 1) { m.setW(kTicks, static_cast<u16>(m.w(kTicks) + 1)); timerDue_ -= 1; }
  // the retrace (b9b9): the frame is over; the picture's start address is set (the second page 0x54 further), the pixel panning with it
  m.setB(kFrameFlag, 0xff);
  u16 start = m.w(kScroll);
  if (m.b(kMode) != 3 && m.w(kPage) != 0) start = static_cast<u16>(start + 0x54);
  vga_.crtc[oracle::crtcReg::startHigh] = static_cast<u8>(start >> 8);
  vga_.crtc[oracle::crtcReg::startLow] = static_cast<u8>(start);
  const u32 state = m.w(kState);
  if (state >= 10) throw std::runtime_error("illusions: the game is over");
  if (state == 0 || state == 3) { over_ = true; return; }  // the intro (0) and the name entry (3) are the shell's, not the table's; the start screen (1), a ball again (8) and the tilt (9) are ours
  Regs regs;
  m.call(m.d(kStates + state * 4), regs);
  frames_++;
}

u16 IllusionsEngine::state() const { return space_.w(kState); }

/// What state 3 (2aa90, the game's end) does after the best scores are settled and the names are in (2af79): the players' count is kept for the start screen to
/// cycle the scores (+0xe2a, +0x2a928 and +0x2a92a count the round), the game is ended (+0xd70, +0xd72 cleared) and the state is 1.
void IllusionsEngine::backToStart() {
  Space& m = space_;
  const u32 W = m.d(0x14);
  m.setW(W + 0xe2a, m.w(W + 0xd70));
  m.setW(0x2a928, m.w(W + 0xd70));
  m.setW(0x2a92a, 2);
  m.setW(W + 0xd70, 0);
  m.setW(W + 0xd72, 0);
  m.setB(W + 0xe34, 0xff);
  m.setW(W + 0xe36, 0x64);
  m.setB(W + 0xe35, 1);
  m.setW(W + 0x8e, 1);
  m.setB(W + 0x92, 0);
  over_ = false;
}

void IllusionsEngine::giveUp() {
  Regs regs;
  space_.call(0x29af9, regs);  // (what state 5 does for the game's end: the objects put out)
  space_.setB(space_.d(0x14) + 0x2a7f, 0);
  backToStart();
}

}  // namespace encore::illusions
