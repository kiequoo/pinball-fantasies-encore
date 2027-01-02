#include "game/IllusionsGame.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "engine/game/PauseFlow.h"
#include "engine/illusions/LampPictures.h"
#include "engine/illusions/StageFile.h"

namespace encore {

namespace {

/// The PC's set 1 scancode of a key (grey ones with 0x100 added), as the game's keyboard handler takes it.
unsigned pcCode(Key k) {
  switch (k) {
    case Key::ShiftLeft: return 0x2a;
    case Key::ShiftRight: return 0x36;
    case Key::ControlLeft: return 0x1d;
    case Key::ControlRight: return 0x11d;
    case Key::AltLeft: return 0x38;
    case Key::AltRight: return 0x138;
    case Key::Space: return 0x39;
    case Key::ArrowDown: return 0x1c;  // (the plunger, as in Pinball Fantasies: the pad's A; Enter is the original's own)
    // The original nudges with Space (up), Left Alt (left) and Right Alt (right) and reads no arrow; the arrows are the nudges of the other two games, so they are
    // those keys here (the keys themselves are as the original's).
    case Key::ArrowUp: return 0x39;
    case Key::ArrowLeft: return 0x38;
    case Key::ArrowRight: return 0x138;
    case Key::F1: return 0x3b;
    case Key::F2: return 0x3c;
    case Key::F3: return 0x3d;
    case Key::F4: return 0x3e;
    case Key::F5: return 0x3f;
    case Key::F6: return 0x40;
    case Key::F7: return 0x41;
    case Key::F8: return 0x42;
    case Key::Digit1: return 0x3b;  // (1 to 8: the players' number, as the function keys: the game's own)
    case Key::Digit2: return 0x3c;
    case Key::Digit3: return 0x3d;
    case Key::Digit4: return 0x3e;
    case Key::Digit5: return 0x3f;
    case Key::Digit6: return 0x40;
    case Key::Digit7: return 0x41;
    case Key::Digit8: return 0x42;
    case Key::Z: return 0x2c;
    case Key::X: return 0x2d;
    case Key::C: return 0x2e;
    case Key::M: return 0x32;
    default: return 0;
  }
}


// A small font for the display's lines and the name entry: five columns of seven dots (the lowest bit the top row).
const u8* glyph(char c) {
  static const u8 letters[26][5] = {{0x7e, 0x11, 0x11, 0x11, 0x7e}, {0x7f, 0x49, 0x49, 0x49, 0x36}, {0x3e, 0x41, 0x41, 0x41, 0x22}, {0x7f, 0x41, 0x41, 0x41, 0x3e},
                                    {0x7f, 0x49, 0x49, 0x49, 0x41}, {0x7f, 0x09, 0x09, 0x09, 0x01}, {0x3e, 0x41, 0x49, 0x49, 0x7a}, {0x7f, 0x08, 0x08, 0x08, 0x7f},
                                    {0x00, 0x41, 0x7f, 0x41, 0x00}, {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41}, {0x7f, 0x40, 0x40, 0x40, 0x40},
                                    {0x7f, 0x02, 0x0c, 0x02, 0x7f}, {0x7f, 0x04, 0x08, 0x10, 0x7f}, {0x3e, 0x41, 0x41, 0x41, 0x3e}, {0x7f, 0x09, 0x09, 0x09, 0x06},
                                    {0x3e, 0x41, 0x51, 0x21, 0x5e}, {0x7f, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7f, 0x01, 0x01},
                                    {0x3f, 0x40, 0x40, 0x40, 0x3f}, {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f}, {0x63, 0x14, 0x08, 0x14, 0x63},
                                    {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}};
  static const u8 digits[10][5] = {{0x3e, 0x51, 0x49, 0x45, 0x3e}, {0x00, 0x42, 0x7f, 0x40, 0x00}, {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4b, 0x31},
                                   {0x18, 0x14, 0x12, 0x7f, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3c, 0x4a, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03},
                                   {0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1e}};
  static const u8 score[5] = {0x40, 0x40, 0x40, 0x40, 0x40};
  static const u8 question[5] = {0x02, 0x01, 0x51, 0x09, 0x06}, stop[5] = {0x00, 0x60, 0x60, 0x00, 0x00}, bang[5] = {0x00, 0x00, 0x5f, 0x00, 0x00},
                  dash[5] = {0x08, 0x08, 0x08, 0x08, 0x08}, colon[5] = {0x00, 0x36, 0x36, 0x00, 0x00};
  static const u8 blank[5] = {0, 0, 0, 0, 0};
  if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
  if (c >= '0' && c <= '9') return digits[c - '0'];
  switch (c) {
    case '_': return score;
    case '?': return question;
    case '.': return stop;
    case '!': return bang;
    case '-': return dash;
    case ':': return colon;
    default: return blank;
  }
}
}  // namespace

IllusionsGame::IllusionsGame(const std::vector<u8>& snapshot, const Setup& setup)
    : engine_(snapshot), options_(setup.options), best_(setup.highScores) {
  again_ = setup.again != nullptr;
  stage_ = setup.stage;
  if (!stage_.empty()) lamps_ = illusions::lampPictures(snapshot);  // (for the redrawn stage's lit lamps)
  table_ = setup.table;
  {  // what covers the ball on the table (the program's cover picture: a ramp over the playfield), as the start leaves it; but for the ball's own
     // marks, which the program keeps in the same picture, and which are taken out where the ball starts
    const illusions::Space& m = engine_.space();
    const u32 at = m.base(static_cast<u16>(m.w(0xa11b)));
    cover_.assign(336u * 600u, 0);
    for (u32 y = 0; y < 600; y++)
      for (u32 x = 0; x < 336; x++) cover_[y * 336 + x] = m.lb(at + (x & 3) * 0xc4e0u + y * 0x54u + (x >> 2)) != 0;
    const u32 world = m.d(0x14);
    if (m.w(world + 0xd32) >= 1) {
      const u32 o = m.d(world + 0x1046);
      const int bx = static_cast<i16>(m.w(o + 0x12)), by = static_cast<i16>(m.w(o + 0x14));
      for (int y = std::max(by - 3, 0); y < std::min(by + 20, 600); y++)
        for (int x = std::max(bx - 3, 0); x < std::min(bx + 20, 336); x++) cover_[static_cast<std::size_t>(y) * 336 + static_cast<std::size_t>(x)] = 0;
    }
  }
  if (again_) played_ = *setup.again;
  else {
    played_.table = setup.table;
    played_.amiga = options_.amiga;
    played_.ntsc = options_.ntsc;
  }
  hz_ = played_.amiga ? (played_.ntsc ? 60.0 : 50.0) : 70.0;
  // The PC program divides each step's movement (the ball's, the flippers' and the regions') by the frame rate it measured, as 50 over it (the word at cb8e, 61
  // on the machines we play on: the cap). The Amiga's routines (b6e8, bc24 in main.bin) have no such division: a step moves by the velocity as it stands,
  // which at four steps a frame is 200 a second at PAL's 50 frames, 240 at NTSC's 60. So with the Amiga's steps the scale is 50, as 50 over 50 is one;
  // left at 61 the ball ran at 0.82 of the Amiga's pace.
  if (played_.amiga) engine_.space().setW(0xcb8e, 50);
  engine_.onSound = [this](const illusions::SoundRequest& r) { mixer_.add(engine_.space(), r); };
  const auto pic = engine_.indexed();
  width_ = pic.width;
  height_ = pic.height;
  {  // the balls of a game as the options say (the game was begun with the original's three)
    illusions::Space& m = engine_.space();
    const u32 W = m.d(0x14);
    const u16 balls = again_ ? played_.balls : options_.balls ? options_.balls : 3;
    m.setW(W + 0xe38, balls);
    m.setW(W + 0xd36, balls);
  }
  if (again_) {  // (the list as it was; none is kept)
    const u32 at = engine_.space().d(0x14) + 0xcfc;
    for (u32 i = 0; i < 40; i++) engine_.space().setB(at + i, played_.scores[i]);
  } else {
    scoresFile_ = setup.scoresFile;
    loadScores();
    played_.balls = static_cast<u8>(options_.balls ? options_.balls : 3);
    const u32 at = engine_.space().d(0x14) + 0xcfc;
    for (u32 i = 0; i < 40; i++) played_.scores[i] = engine_.space().b(at + i);
  }
  for (MusicDriver* d : {&music_, &jingles_}) {
    d->holdOnStop = true;
    d->speedZeroStops = true;  // (SB20.SDR: F00 stops the music)
  }
  if (!setup.music.empty() && music_.load(setup.music)) hasSet_[0] = hasMusic_ = true;
  if (!setup.jingles.empty() && jingles_.load(setup.jingles)) hasSet_[1] = true;
  engine_.onMusic = [this](const illusions::MusicRequest& r) { musicRequest(r); };
  if (hasSet_[0]) playPlace({0, 0});
  watch_.begin(options_, best_);
}

/// A key to the game. The game reads a table of the keys held, once a frame, so a key let go before a frame of its has seen it (a tap of a pad's button, a key
/// pressed and let go in one of ours) would be lost: the release waits for one.
void IllusionsGame::send(unsigned code, bool down) {
  if (!down && std::find(seen_.begin(), seen_.end(), code) != seen_.end()) {
    late_.push_back(code);
    return;
  }
  if (down) seen_.push_back(code);
  if (code & 0x100) engine_.key(0xe0);
  engine_.key(static_cast<u8>((code & 0x7f) | (down ? 0 : 0x80)));
}

void IllusionsGame::giveUp() {
  engine_.giveUp();
  if (!ended_) ended_ = gaveUp_ = true;  // (a recording is of the first game: one given up is not kept)
  paused_ = asking_ = false;
  pauseMusic(false);
}

void IllusionsGame::key(Key key, bool down) {
  if (key == Key::R) {  // the size of the screen (a replay keeps to the viewer's, as the other games' do): not a key of the game's
    if (down && !again_) options_.resolution = nextResolution(options_.resolution);
    return;
  }
  if (!again_ && !ended_)  // (the recording is of the first game, from the start screen)
    played_.events.push_back({frames_, down ? Recording::Event::Kind::KeyDown : Recording::Event::Kind::KeyUp, static_cast<u32>(key)});
  if (naming_) {
    if (!down) return;
    if (key == Key::Enter) {
      const Pending p = pending_names_.front();
      pending_names_.erase(pending_names_.begin());
      illusions::Space& m = engine_.space();
      const u32 rec = m.d(0x14) + 0xcfc + static_cast<u32>(p.place) * 10;
      std::string name = typed_;
      name.resize(3, ' ');
      for (int i = 0; i < 3; i++) m.setB(rec + static_cast<u32>(i), static_cast<u8>(name[static_cast<std::size_t>(i)]));
      saveScores();
      nextName();
    } else if (const u8 c = keyChar(key); c && typed_.size() < 3) {
      typed_.push_back(static_cast<char>(c));
    } else if (key == Key::Escape && !typed_.empty()) {
      typed_.pop_back();
    }
    return;
  }
  if (down && key == Key::Escape && waiting()) {  // at the start screen there is no game to pause: the question whether to leave
    paused_ = asking_ = !paused_;
    return;
  }
  if (down && key == Key::Escape) {  // the question whether to leave, with the game waiting for the answer (pauseflow: the same in every game)
    switch (pauseflow::escape(paused_, asking_)) {
      case pauseflow::Escape::PauseAndAsk: paused_ = asking_ = true; pauseMusic(true); break;
      case pauseflow::Escape::Ask: asking_ = true; break;
      case pauseflow::Escape::No: paused_ = asking_ = false; pauseMusic(false); break;
    }
    return;
  }
  if (down && key == Key::P && !waiting()) { paused_ = !paused_; asking_ = false; pauseMusic(paused_); return; }
  if (paused_) {
    if (asking_ && down) {
      switch (pauseflow::answer(key)) {
        case pauseflow::Answer::Yes:
          if (waiting()) left_ = true;  // (no game: the table is left)
          else giveUp();                // (a game: it is given up, and the table waits for another)
          break;
        case pauseflow::Answer::No: asking_ = paused_ = false; pauseMusic(false); break;  // (the game goes on)
        case pauseflow::Answer::None: break;
      }
    } else if (down && !asking_) {
      pausedKey(key);  // (P goes on, as in the other games; the other keys are the options')
    }
    return;
  }
  if (key == Key::Enter) {  // the keypad's Enter of the original: the start screen begins a game of one with it, and while the first ball is on it adds a player
    send(0x11c, down);
    return;
  }
  const unsigned code = pcCode(key);
  if (!code) return;
  if (down) {  // (what the player feels: the flippers' and the nudges' own, with no knowledge of the table's bumpers)
    if (key == Key::ShiftLeft || key == Key::ShiftRight) feel_.flipper = true;
    else if (key == Key::ArrowLeft || key == Key::ArrowRight || key == Key::ArrowUp || key == Key::Space || key == Key::AltLeft || key == Key::AltRight) feel_.nudge = true;
  }
  send(code, down);
}

/// What the game asks of the sound driver (see IllusionsEngine::music). A module that is not there is silence, as with no music.
void IllusionsGame::musicRequest(const illusions::MusicRequest& r) {
  const Place asked{r.set == 1 ? 1 : 0, r.tune};
  if (r.over) {  // a jingle: what plays is put by (once: a jingle over a jingle leaves the music's place as it was) and comes back after it
    if (!jingle_) under_ = now_;
    jingle_ = true;
    playPlace(asked);
  } else if (jingle_) {  // the music changed under a jingle: it is to come back to this
    under_ = asked;
  } else {
    playPlace(asked);
  }
}

/// The module asked for plays from the place, the other is silent. (Paused, it waits to be started again.)
void IllusionsGame::playPlace(Place p) {
  now_ = p;
  for (int s = 0; s < 2; s++) {
    MusicDriver& d = *driver(s);
    d.endOnSelfJump = s == p.set && jingle_;
    if (s != p.set || !hasSet_[s]) {
      d.takeFinished();
      if (hasSet_[s]) { d.holdOnStop = false; d.stop(); d.holdOnStop = true; }
      continue;
    }
    d.takeFinished();
    d.jump(static_cast<u16>(p.tune));
    if (!paused_ && !options_.noMusic) d.start();
  }
}

void IllusionsGame::pauseMusic(bool paused) {
  if (now_.set < 0 || !hasSet_[now_.set]) return;
  if (paused || options_.noMusic) driver(now_.set)->stop();
  else driver(now_.set)->start();
}

/// The pause's keys that change an option (P, which goes on, is the game's own): the music, which the game's own M toggles in the original too but whose
/// setting is kept here as in the other games'; the size of the screen is R, at the top of `key`. There is no angle on these tables, and the scrolling and
/// the lamps are the original's own, so those rows are not offered (PauseMenu).
void IllusionsGame::pausedKey(Key key) {
  switch (key) {
    case Key::P: paused_ = false; pauseMusic(false); return;
    case Key::A: say("NO ANGLE ON ILLUSIONS"); return;
    case Key::M:
      options_.noMusic = !options_.noMusic;
      if (options_.noMusic) { for (int s = 0; s < 2; s++) if (hasSet_[s]) driver(s)->stop(); }
      say(options_.noMusic ? "MUSIC OFF" : "MUSIC ON");
      return;
    default: return;
  }
}

/// What the display says instead of the table's own, or nothing: the question, the pause's words in turn, or what was last changed.
std::string IllusionsGame::line() const {
  return pauseflow::line(paused_, asking_, said_, saidFrames_, menuShown, pauseFrames_, buttons());
}

/// A line of the display's dots: the strip's rows are cleared, and each dot of the letters (five by seven) is one of its grid, as the original's own are.
void IllusionsGame::drawLine(u8* frame, std::string_view text) const {
  const int h = screenHeight();
  const bool top = dotMatrixTop && !displaySideways;
  const int first = top ? 0 : h - kDisplayRows;
  std::fill(frame + static_cast<std::ptrdiff_t>(first) * width_, frame + static_cast<std::ptrdiff_t>(first + kDisplayRows) * width_, u8{0});
  const int columns = width_ / 2;  // (a dot every second pixel)
  int x = std::max(0, (columns - static_cast<int>(text.size()) * 6) / 2);
  for (const char ch : text) {
    const u8* g = glyph(ch);
    for (int col = 0; col < 5; col++)
      for (int row = 0; row < 7; row++)
        if (g[col] >> row & 1) {
          const int px = (x + col) * 2, py = first + kDisplayGap + row * 2;
          if (px < width_ && py < h) frame[py * width_ + px] = lit_ ? lit_ : u8{15};
        }
    x += 6;
  }
}

/// A jingle that has played out: the music goes on. (A tune that stopped itself, F00, is silence until the game asks for the next.)
void IllusionsGame::musicTick() {
  if (now_.set < 0 || !hasSet_[now_.set] || !driver(now_.set)->takeFinished() || !jingle_) return;
  jingle_ = false;
  if (under_.set >= 0) playPlace(under_);
}

void IllusionsGame::frame() {
  musicTick();
  if (!ended_) played_.frames = ++frames_;
  if (saidFrames_ > 0) --saidFrames_;
  if (paused_) ++pauseFrames_;
  watch_.look(options_, best_);
  if (paused_ || left_ || naming_) return;
  // the original's frames are seventy a second (the Amiga's fifty, or sixty at NTSC: its four steps a frame make 200 or 240 a second against the
  // PC's 280), ours sixty
  due_ += hz_ / 60.0;
  while (due_ >= 1 && !left_) {
    due_ -= 1;
    try {
      engine_.frame();
      seen_.clear();
      for (const unsigned code : std::exchange(late_, {})) send(code, false);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "illusions: the table stopped: %s\n", e.what());
      left_ = true;
      return;
    }
    if (const u64 k = engine_.space().kicks; k != kicks_) { kicks_ = k; feel_.bumper = true; }
    const auto samples = mixer_.frame(hz_);
    std::lock_guard<std::mutex> g(lock_);
    if (pending_.size() - read_ < 48000) for (u8 s : samples) pending_.push_back((static_cast<int>(s) - 128) / 128.0f);
    if (engine_.over()) {
      if (engine_.state() == 3) endOfGame(); else left_ = true;  // (the game's end; the rest of what the shell owns is the table's chooser)
      return;
    }
  }
}

u8 IllusionsGame::litDot() const { return lit_; }

/// What the boards beside the table say: the players' scores, the ball, and the best score still to pass (the table's own list of four).
BoardGame IllusionsGame::boardGame() const {
  BoardGame g;
  g.showBonus = false;
  const illusions::Space& m = engine_.space();
  const u32 W = m.d(0x14);
  if (!W) return g;
  const int balls = std::max<int>(m.w(W + 0xe38), 1);
  g.players = std::clamp<int>(m.w(W + 0xd70), 0, BoardGame::kMaxPlayers);
  g.player = std::clamp<int>(m.w(W + 0xd72) + 1, 1, std::max(g.players, 1));
  g.balls = balls;
  g.ball = std::clamp<int>(m.w(W + 0xd38) + 1, 1, balls);
  const auto digits = [](u64 v) {
    Bcd b;
    for (std::size_t i = Bcd::kDigits; i-- > 0; v >>= 4) b.digits[i] = static_cast<u8>(std::min<u64>(v & 0xf, 9));  // (the game keeps a score as twelve packed digits)
    return b;
  };
  const auto score = [&](u32 at) { return (u64{m.w(at)} << 32) | m.d(at + 4); };
  for (int p = 0; p < g.players; p++) g.scores[static_cast<std::size_t>(p)] = digits(score(W + 0xd7a + static_cast<u32>(p) * 0x16));
  if (g.players > 0) {  // the lowest of the best scores that is above this player's
    const u64 mine = score(W + 0xd7a + static_cast<u32>(g.player - 1) * 0x16);
    for (int i = 3; i >= 0; i--) {
      const u32 rec = W + 0xcfc + static_cast<u32>(i) * 10;
      const u64 best = (u64{m.w(rec + 4)} << 32) | m.d(rec + 6);
      if (best > mine) { g.toBeat = digits(best); g.beatRank = i + 1; break; }
    }
  }
  return g;
}

void IllusionsGame::loadScores() {
  if (scoresFile_.empty()) return;
  if (std::FILE* f = std::fopen(scoresFile_.string().c_str(), "rb")) {
    u8 buf[40];
    if (std::fread(buf, 1, 40, f) == 40) {
      illusions::Space& m = engine_.space();
      const u32 at = m.d(0x14) + 0xcfc;
      for (u32 i = 0; i < 40; i++) m.setB(at + i, buf[i]);
    }
    std::fclose(f);
  }
}

void IllusionsGame::saveScores() const {
  if (scoresFile_.empty() || again_) return;
  std::error_code ec;
  std::filesystem::create_directories(scoresFile_.parent_path(), ec);
  illusions::Space& m = const_cast<illusions::IllusionsEngine&>(engine_).space();
  const u32 at = m.d(0x14) + 0xcfc;
  if (std::FILE* f = std::fopen(scoresFile_.string().c_str(), "wb")) {
    u8 buf[40];
    for (u32 i = 0; i < 40; i++) buf[i] = m.b(at + i);
    std::fwrite(buf, 1, 40, f);
    std::fclose(f);
  }
}

// The game is over: each player's score (world +0xd7a, 0x16 apart: a word and, four bytes on, a dword) is put in the list if it is as much as one of the four
// (the first it equals or beats), the others moving down; the names are then asked for.
void IllusionsGame::endOfGame() {
  const bool first = !ended_;  // (the recording is of the first game)
  ended_ = true;
  illusions::Space& m = engine_.space();
  const u32 W = m.d(0x14);
  const int players = std::min<int>(m.w(W + 0xd70), BoardGame::kMaxPlayers);
  for (int p = 0; p < players; p++) {
    const u32 sc = W + 0xd7a + static_cast<u32>(p) * 0x16;
    const u32 hi = m.w(sc), lo = m.d(sc + 4);
    int place = -1;
    for (int i = 0; i < 4 && place < 0; i++) {
      const u32 rec = W + 0xcfc + static_cast<u32>(i) * 10;
      const u32 th = m.w(rec + 4), tl = m.d(rec + 6);
      if (hi > th || (hi == th && lo >= tl)) place = i;
    }
    if (place < 0) continue;
    for (int i = 3; i > place; i--) {
      const u32 to = W + 0xcfc + static_cast<u32>(i) * 10, from = to - 10;
      for (u32 k = 0; k < 10; k++) m.setB(to + k, m.b(from + k));
    }
    const u32 rec = W + 0xcfc + static_cast<u32>(place) * 10;
    m.setW(rec + 4, static_cast<u16>(hi));
    m.setD(rec + 6, lo);
    for (u32 k = 0; k < 3; k++) m.setB(rec + k, ' ');
    m.setB(rec + 3, 0);
    for (auto& q : pending_names_) if (q.place >= place) q.place++;
    pending_names_.push_back({p, place});
  }
  if (first && players > 0) {
    played_.score = (u64{m.w(W + 0xd7a)} << 32) | m.d(W + 0xd7a + 4);
    played_.players = static_cast<u8>(players);
  }
  saveScores();
  nextName();
}

void IllusionsGame::nextName() {
  typed_.clear();
  if (pending_names_.empty()) {  // the best scores are settled: the table goes back to its start screen, as the original's does
    naming_ = false;
    engine_.backToStart();
    return;
  }
  naming_ = true;
}


void IllusionsGame::drawText(u8* frame, int x, int y, std::string_view text, u8 colour) const {
  for (char c : text) {
    const u8* g = glyph(c);
    for (int col = 0; col < 5; col++)
      for (int row = 0; row < 7; row++)
        if (g[col] >> row & 1)
          for (int dy = 0; dy < 2; dy++)
            for (int dx = 0; dx < 2; dx++) {
              const int px = x + col * 2 + dx, py = y + row * 2 + dy;
              if (px >= 0 && px < width_ && py >= 0 && py < screenHeight()) frame[py * width_ + px] = colour;
            }
    x += 14;
  }
}

int IllusionsGame::screenHeight() const {
  if (wholeTable()) return illusions::kStageHeight + kDisplayRows;
  return height_ + (options_.resolution == Resolution::High ? kHighExtraRows : 0);
}

/// The first stage row shown: none when the whole table is, else the original's window, which High makes taller by showing more rows about it.
int IllusionsGame::viewTop() const {
  if (wholeTable()) return 0;
  const int rows = screenHeight() - kDisplayRows;
  const int top = static_cast<int>(engine_.vga().startAddress() / 84) - kStageBase - (rows - (height_ - kDisplayRows)) / 2;
  return std::clamp(top, 0, std::max(0, illusions::kStageHeight - rows));
}

/// The whole table in one picture: the stage's rows as the card's memory holds them (the game draws what moves into all of it, not only the window, since
/// scrolling shows the rest), and below them the display's strip, which is the last rows of the window's picture.
std::vector<unsigned char> IllusionsGame::wholePicture(const std::vector<unsigned char>& window) const {
  std::vector<unsigned char> out(static_cast<std::size_t>(width_) * static_cast<std::size_t>(screenHeight()), 0);
  const auto& planes = engine_.vga().planes;
  const int first = viewTop(), rows = screenHeight() - kDisplayRows;
  for (int y = 0; y < rows; y++)
    for (int x = 0; x < width_; x++)
      out[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x)] =
          planes[static_cast<std::size_t>(x & 3)][(static_cast<std::size_t>(kStageBase + first + y) * 84 + static_cast<std::size_t>(x / 4)) & 0xffff];
  const std::size_t strip = static_cast<std::size_t>(kDisplayRows) * static_cast<std::size_t>(width_);
  if (window.size() >= strip) std::copy(window.end() - static_cast<std::ptrdiff_t>(strip), window.end(), out.end() - static_cast<std::ptrdiff_t>(strip));
  return out;
}

void IllusionsGame::drawHd(const std::vector<unsigned char>& index, int rows, HdFrame& hd) const {
  hd.reset(width_, screenHeight());
  // the card's start address is the window's place in its memory: a row is 84 of its units, and the stage starts 64 rows in (read off the dumps of the four tables)
  const int top = viewTop();
  if (stage_.empty() || top < 0 || top + rows > illusions::kStageHeight || width_ > illusions::kStageWidth) return;
  const auto id = static_cast<u16>(static_cast<int>(HdPicture::Illusions1) + table_);
  bool any = false;
  for (int y = 0; y < rows; y++)
    for (int x = 0; x < width_; x++) {
      const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
      if (at >= index.size()) continue;
      // A lamp's dots are the card's with its sprite off or on (lamps_); the rest are the stage's or something the table draws over it.
      const std::size_t place = static_cast<std::size_t>(top + y) * 336 + static_cast<std::size_t>(x);
      u16 lit = 0;
      if (lamps_.valid() && lamps_.on[place] != lamps_.off[place]) {
        if (index[at] == lamps_.on[place]) lit = HdFrame::kLitMax;
        else if (index[at] != lamps_.off[place]) continue;
      } else if (index[at] != stage_[static_cast<std::size_t>(top + y) * illusions::kStageWidth + static_cast<std::size_t>(x)]) {
        continue;
      }
      hd.map[at] = HdPixel{static_cast<u16>(x * 8), static_cast<u16>((top + y) * 8), static_cast<u16>(id | (lit << HdFrame::kLitShift)), 0};
      any = true;
    }
  if (!any) return;
  hd.used |= (u64{1} << id) | (u64{1} << (id - kLitApart));
  hd.size[id] = hd.size[id - kLitApart] = {static_cast<u16>(illusions::kStageWidth), static_cast<u16>(illusions::kStageHeight)};
  drawHdSprites(index, top, rows, hd);
}

/// The flippers turn about their hinges (the records' place, their picture a turn of three degrees each, 120 to a circle, clockwise from the right: the
/// lower left one rests at picture 9 and the lower right one at 50, which are where the redrawn pictures are drawn), and the ball is 16 dots across at the
/// object's place. What the original drew of either, its dots that are not the stage's, is the stage's instead, for the sprites to lie on.
void IllusionsGame::drawHdSprites(const std::vector<unsigned char>& index, int top, int rows, HdFrame& hd) const {
  const illusions::Space& m = engine_.space();
  const auto id = static_cast<u16>(static_cast<int>(HdPicture::Illusions1) + table_);
  const u32 clean = m.base(static_cast<u16>(m.w(0xa119)));  // (the picture the flippers and the balls are drawn over)
  const auto stageAt = [&](int x, int y) { return stage_[static_cast<std::size_t>(y) * illusions::kStageWidth + static_cast<std::size_t>(x)]; };
  // (a dot of the window, by the stage's place: the stage's, if the original drew something else there)
  const auto hide = [&](int x0, int y0, int w, int h) {
    for (int sy = y0; sy < y0 + h; sy++)
      for (int sx = x0; sx < x0 + w; sx++) {
        const int y = sy - top;
        if (sx < 0 || sx >= width_ || y < 0 || y >= rows || sy < 0 || sy >= illusions::kStageHeight) continue;
        const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(sx);
        if (at >= index.size() || (hd.map[at].picture & 0xff) != 0) continue;
        // What the flipper or the ball covers is the clean picture's dot there (the one the program puts back when it erases them): the stage's, or a lamp's
        // dot when it is lit or not, and where it is neither (a lamp the table draws itself, like Babewatch's fish) the original's dot is left.
        const u8 below = m.lb(clean + static_cast<u32>(sx & 3) * 0xc4e0u + static_cast<u32>(sy) * 0x54u + static_cast<u32>(sx >> 2));
        if (index[at] == below) continue;  // (not theirs)
        const std::size_t place = static_cast<std::size_t>(sy) * 336 + static_cast<std::size_t>(sx);
        u16 lit = 0;
        if (lamps_.valid() && lamps_.on[place] != lamps_.off[place]) {
          if (below == lamps_.on[place]) lit = HdFrame::kLitMax;
          else if (below != lamps_.off[place]) continue;
        } else if (below != stageAt(sx, sy)) {
          continue;
        }
        hd.map[at] = HdPixel{static_cast<u16>(sx * 8), static_cast<u16>(sy * 8), static_cast<u16>(id | (lit << HdFrame::kLitShift)), 0};
      }
  };
  constexpr float kTurn = 2.0f * 3.14159265f / 120.0f;
  if (hd.ownSprites & 0x7f) {
    int slot = 0;
    for (const FlipperNow& f : flippersNow()) {
      const int s = slot++;
      if (!(hd.ownSprites & (1u << s))) continue;
      const int dx = m.b(static_cast<u32>(f.picture) * 4 + 0x14e4e), dy = m.b(static_cast<u32>(f.picture) * 4 + 0x14e4f);
      hide(f.x - dx, f.y - dy, 64, 64);
      constexpr int kRest[2] = {9, 50};
      constexpr float kHingeX[2] = {8.0f, 41.0f};
      int turn = f.picture - kRest[f.side];
      if (turn > 60) turn -= 120;
      if (turn < -60) turn += 120;
      HdSprite sp;
      sp.picture = static_cast<u16>(s);
      sp.pivotFrameX = static_cast<float>(f.x);
      sp.pivotFrameY = static_cast<float>(f.y - top);
      sp.pivotSpriteX = kHingeX[f.side] / 64.0f;
      sp.pivotSpriteY = 8.0f / 64.0f;
      sp.scaleX = sp.scaleY = 1.0f / 64.0f;
      sp.angle = static_cast<float>(turn) * kTurn;
      sp.clipTop = 0;
      sp.clipBottom = static_cast<float>(rows);
      hd.sprites.push_back(sp);
    }
  }
  // the ball (each object of the world's list that is one: drawn, and not a thing of another kind)
  const u32 world = m.d(0x14);
  const u32 count = m.w(world + 0xd32);
  for (u32 i = 0; i < count && i < 8; i++) {
    const u32 o = m.d(world + 0x1046 + i * 4);
    if (!(hd.ownSprites & 0x80) || m.b(o) != 0 || m.b(o + 9) != 0 || (m.b(o + 1) & 0x80)) continue;
    // (where the picture has it: the frame draws the ball before it moves it)
    const auto drawn = m.ballDrawn.find(o);
    const int x = drawn != m.ballDrawn.end() ? drawn->second.first : static_cast<i16>(m.w(o + 0x12)),
              y = drawn != m.ballDrawn.end() ? drawn->second.second : static_cast<i16>(m.w(o + 0x14));
    // Where the original's picture shows the clean picture's dot instead of the ball's (inside the ball's round shape), something on the table hides the ball
    // there: a ramp or rail the shape's code cuts it by. Those dots hide the ball's picture too.
    // (the round shape's inner dots first, then one dot more round them, so that the ball's rim goes under with the rest: the picture of the ball is
    // bigger than what the original draws of it)
    bool under[20][20] = {};
    for (int sy = y; sy < y + 16; sy++)
      for (int sx = x; sx < x + 16; sx++) {
        const int wy = sy - top;
        if (sx < 0 || sx >= width_ || wy < 0 || wy >= rows || sy < 0 || sy >= illusions::kStageHeight) continue;
        const float dx = static_cast<float>(sx - x) + 0.5f - 8.0f, dy = static_cast<float>(sy - y) + 0.5f - 8.0f;
        if (dx * dx + dy * dy > 7.0f * 7.0f) continue;
        const std::size_t at = static_cast<std::size_t>(wy) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(sx);
        if (at >= index.size()) continue;
        const u8 below = m.lb(clean + static_cast<u32>(sx & 3) * 0xc4e0u + static_cast<u32>(sy) * 0x54u + static_cast<u32>(sx >> 2));
        if (index[at] == below) under[sy - y + 2][sx - x + 2] = true;
      }
    std::vector<std::size_t> covered;
    for (int ty = 0; ty < 20; ty++)
      for (int tx = 0; tx < 20; tx++) {
        bool near = false;
        for (int oy = -1; oy <= 1; oy++)
          for (int ox = -1; ox <= 1; ox++) {
            const int qy = ty + oy, qx = tx + ox;
            if (qy >= 0 && qy < 20 && qx >= 0 && qx < 20 && under[qy][qx]) near = true;
          }
        const int sx = x - 2 + tx, sy = y - 2 + ty, wy = sy - top;
        if (!near || sx < 0 || sx >= width_ || wy < 0 || wy >= rows || sy < 0 || sy >= illusions::kStageHeight) continue;
        const float dx = static_cast<float>(sx - x) + 0.5f - 8.0f, dy = static_cast<float>(sy - y) + 0.5f - 8.0f;
        if (dx * dx + dy * dy > 9.5f * 9.5f) continue;
        covered.push_back(static_cast<std::size_t>(wy) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(sx));
      }
    hide(x - 2, y - 2, 20, 20);
    for (const std::size_t at : covered) hd.map[at].flags = static_cast<u16>(hd.map[at].flags | HdPixel::kHidesBall | (255 << HdPixel::kCoverShift));
    HdSprite sp;
    sp.picture = HdSprite::kBall;
    sp.pivotFrameX = static_cast<float>(x) + 8.0f;
    sp.pivotFrameY = static_cast<float>(y - top) + 8.0f;
    sp.pivotSpriteX = sp.pivotSpriteY = 0.5f;
    sp.scaleX = sp.scaleY = 1.0f / 16.0f;
    sp.clipTop = 0;
    sp.clipBottom = static_cast<float>(rows);
    sp.hiddenBy = HdPixel::kHidesBall;
    hd.sprites.push_back(sp);
  }
}

void IllusionsGame::draw(u8* frame, Rgb* colours, HdFrame* hd) const {
  const int h = screenHeight();
  const auto pic = engine_.indexed();
  const bool taller = wholeTable() || options_.resolution == Resolution::High;
  const std::vector<unsigned char> whole = taller ? wholePicture(pic.index) : std::vector<unsigned char>();
  const std::vector<unsigned char>& index = taller ? whole : pic.index;
  const std::size_t n = std::min<std::size_t>(index.size(), static_cast<std::size_t>(width_) * static_cast<std::size_t>(h));
  std::copy_n(index.begin(), n, frame);
  if (hd) {
    drawHd(index, h - kDisplayRows, *hd);
    if (dotMatrixTop && !displaySideways && h > kDisplayRows) {  // (the strip moved to the top: its rows of the map with it)
      auto& map = hd->map;
      std::rotate(map.begin(), map.begin() + static_cast<std::ptrdiff_t>(h - kDisplayRows) * width_, map.end());
    }
  }
  if (dotMatrixTop && !displaySideways && h > kDisplayRows)  // the display above the table: its strip moved to the top
    std::rotate(frame, frame + static_cast<std::size_t>(h - kDisplayRows) * static_cast<std::size_t>(width_), frame + static_cast<std::size_t>(h) * static_cast<std::size_t>(width_));
  if (naming_ && !pending_names_.empty()) {  // the name entry over the table
    const int cx = width_ / 2 - 100, cy = h / 2 - 30;
    for (int y = cy - 8; y < cy + 60; y++)
      for (int x = cx - 10; x < cx + 210; x++)
        if (x >= 0 && x < width_ && y >= 0 && y < h) frame[y * width_ + x] = 0;
    drawText(frame, cx, cy, "BEST SCORE", 15);
    drawText(frame, cx, cy + 20, "ENTER YOUR NAME", 15);
    std::string shown = typed_;
    if (offeredLetter && shown.size() < 3) shown.push_back(static_cast<char>(offeredLetter));  // (the pad's letter, as it would go)
    for (char& c : shown) if (c == ' ') c = '_';
    shown.resize(3, '_');
    drawText(frame, cx + 60, cy + 42, shown, 15);
  }
  const auto& dac = engine_.palette();
  for (int i = 0; i < 256; i++)
    colours[i] = Rgb{static_cast<u8>(dac[static_cast<std::size_t>(i) * 3] * 255 / 63), static_cast<u8>(dac[static_cast<std::size_t>(i) * 3 + 1] * 255 / 63),
                     static_cast<u8>(dac[static_cast<std::size_t>(i) * 3 + 2] * 255 / 63)};
  {  // the strip's lit dots' colour: the brightest of those it shows
    int best = -1;
    const int first = h - kDisplayRows + kDisplayGap;
    for (int y = first; y < h; y += 2)
      for (int x = 0; x < width_; x += 2) {
        const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
        if (at >= n || !index[at]) continue;
        const Rgb c = colours[index[at]];
        if (c.r + c.g + c.b > best) { best = c.r + c.g + c.b; lit_ = index[at]; }
      }
  }
  if (const std::string said = line(); !said.empty()) drawLine(frame, said);
}

std::vector<IllusionsGame::FlipperNow> IllusionsGame::flippersNow() const {
  const illusions::Space& m = engine_.space();
  std::vector<FlipperNow> out;
  u32 rec = m.d(m.d(0x14) + 0x28fe);
  for (int n = 0; n < 4; n++, rec += 0x1f7) {
    if (m.b(rec) == 3) continue;
    const int picture = ((static_cast<i16>(m.w(rec + 6) + m.w(rec + 0x1f4)) % 0x78) + 0x78) % 0x78;  // (1637b; the turn that is shown, the last one drawn)
    out.push_back({m.w(rec + 2), m.w(rec + 4), picture, m.w(rec + 6) > 30 ? 1 : 0});
  }
  return out;
}

std::vector<bool> IllusionsGame::flipperIsLeft() const {
  std::vector<bool> left;
  for (const FlipperNow& f : flippersNow()) left.push_back(f.side == 0);
  return left;
}

std::vector<Cutout> IllusionsGame::flipperPictures() const {
  Cutout none;
  none.width = none.height = 1;
  none.rgba.assign(4, 0);
  return std::vector<Cutout>(flippersNow().size(), none);
}

Cutout IllusionsGame::ballPicture() const {
  Cutout none;
  none.width = none.height = 1;
  none.rgba.assign(4, 0);
  return none;
}

void IllusionsGame::sound(float* out, int frames) {
  if (hasMusic_) music_.render(out, frames);
  else std::fill_n(out, static_cast<std::size_t>(frames) * 2, 0.0f);
  if (hasSet_[1]) {  // (the second module's own mix: what is asked of the first is asked of it)
    jingles_.likeOther(music_);
    std::vector<float> more(static_cast<std::size_t>(frames) * 2);
    jingles_.render(more.data(), frames);
    for (std::size_t i = 0; i < more.size(); i++) out[i] += more[i];
  }
  // the card asks for 48000 a second, stereo; the mixer's 16129 a second mono are stepped through
  std::lock_guard<std::mutex> g(lock_);
  const double step = static_cast<double>(illusions::SoundMixer::kRate) / 48000.0;
  for (int i = 0; i < frames; i++) {
    float v = 0;
    if (read_ < pending_.size()) {
      v = pending_[read_];
      readFraction_ += step;
      while (readFraction_ >= 1 && read_ < pending_.size()) { readFraction_ -= 1; read_++; }
    }
    out[i * 2] += v * 0.7f;
    out[i * 2 + 1] += v * 0.7f;
  }
  if (read_ > 48000) {  // (what has been played is let go)
    pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(read_));
    read_ = 0;
  }
}

}  // namespace encore
