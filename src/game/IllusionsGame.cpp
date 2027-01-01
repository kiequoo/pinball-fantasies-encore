#include "game/IllusionsGame.h"

#include <algorithm>
#include <cstdio>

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
    case Key::ArrowDown: return 0x150;
    case Key::ArrowUp: return 0x148;
    case Key::ArrowLeft: return 0x14b;
    case Key::ArrowRight: return 0x14d;
    case Key::Enter: return 0x1c;
    case Key::F1: return 0x3b;
    case Key::F2: return 0x3c;
    case Key::F3: return 0x3d;
    case Key::F4: return 0x3e;
    case Key::F5: return 0x3f;
    case Key::F6: return 0x40;
    case Key::F7: return 0x41;
    case Key::F8: return 0x42;
    case Key::Z: return 0x2c;
    case Key::X: return 0x2d;
    case Key::C: return 0x2e;
    case Key::M: return 0x32;
    default: return 0;
  }
}

}  // namespace

IllusionsGame::IllusionsGame(const std::vector<u8>& snapshot, const Setup& setup)
    : engine_(snapshot), options_(setup.options), best_(setup.highScores) {
  again_ = setup.again != nullptr;
  stage_ = setup.stage;
  table_ = setup.table;
  if (again_) played_ = *setup.again;
  else {
    played_.table = setup.table;
    played_.players = options_.players;
    played_.amiga = options_.amiga;
    played_.ntsc = options_.ntsc;
  }
  hz_ = played_.amiga ? (played_.ntsc ? 60.0 : 50.0) : 70.0;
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
}

void IllusionsGame::key(Key key, bool down) {
  if (!again_ && !ended_)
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
  if (down && key == Key::Escape) {  // the pause, and from it the question whether to leave
    if (!paused_) { paused_ = true; asking_ = false; pauseMusic(true); }
    else if (!asking_) asking_ = true;
    else asking_ = false;
    return;
  }
  if (down && key == Key::P) { paused_ = !paused_; asking_ = false; pauseMusic(paused_); return; }
  if (paused_) {
    if (asking_ && down && (key == Key::Enter || key == Key::Y)) left_ = true;  // (Y is what the pause menu's LEAVE TABLE answers with)
    else if (asking_ && down && key == Key::N) asking_ = false;
    else if (down && !asking_) { paused_ = false; pauseMusic(false); }
    return;
  }
  const unsigned code = pcCode(key);
  if (!code) return;
  if (down) {  // (what the player feels: the flippers' and the nudges' own, with no knowledge of the table's bumpers)
    if (key == Key::ShiftLeft || key == Key::ShiftRight) feel_.flipper = true;
    else if (key == Key::ArrowLeft || key == Key::ArrowRight || key == Key::ArrowUp) feel_.nudge = true;
  }
  if (code & 0x100) engine_.key(0xe0);
  engine_.key(static_cast<u8>((code & 0x7f) | (down ? 0 : 0x80)));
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
    if (!paused_) d.start();
  }
}

void IllusionsGame::pauseMusic(bool paused) {
  if (now_.set < 0 || !hasSet_[now_.set]) return;
  if (paused) driver(now_.set)->stop();
  else driver(now_.set)->start();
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
  if (paused_ || left_ || naming_) return;
  // the original's frames are seventy a second (the Amiga's fifty, or sixty at NTSC: its four steps a frame make 200 or 240 a second against the
  // PC's 280), ours sixty
  due_ += hz_ / 60.0;
  while (due_ >= 1 && !left_) {
    due_ -= 1;
    try {
      engine_.frame();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "illusions: the table stopped: %s\n", e.what());
      left_ = true;
      return;
    }
    if (const u64 k = engine_.space().kicks; k != kicks_) { kicks_ = k; feel_.bumper = true; }
    if (ended_) return;
    const auto samples = mixer_.frame(hz_);
    std::lock_guard<std::mutex> g(lock_);
    if (pending_.size() - read_ < 48000) for (u8 s : samples) pending_.push_back((static_cast<int>(s) - 128) / 128.0f);
    if (engine_.over()) { endOfGame(); return; }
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
  g.players = std::clamp<int>(m.w(W + 0xd70), 0, 4);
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
  if (ended_) return;
  ended_ = true;
  illusions::Space& m = engine_.space();
  const u32 W = m.d(0x14);
  const int players = std::min<int>(m.w(W + 0xd70), 4);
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
  if (players > 0) played_.score = (u64{m.w(W + 0xd7a)} << 32) | m.d(W + 0xd7a + 4);
  saveScores();
  nextName();
}

void IllusionsGame::nextName() {
  typed_.clear();
  if (pending_names_.empty()) { naming_ = false; left_ = true; return; }
  naming_ = true;
}

namespace {
// A small font for the name entry: five columns of seven dots (the lowest bit the top row).
const u8* glyph(char c) {
  static const u8 letters[26][5] = {{0x7e, 0x11, 0x11, 0x11, 0x7e}, {0x7f, 0x49, 0x49, 0x49, 0x36}, {0x3e, 0x41, 0x41, 0x41, 0x22}, {0x7f, 0x41, 0x41, 0x41, 0x3e},
                                    {0x7f, 0x49, 0x49, 0x49, 0x41}, {0x7f, 0x09, 0x09, 0x09, 0x01}, {0x3e, 0x41, 0x49, 0x49, 0x7a}, {0x7f, 0x08, 0x08, 0x08, 0x7f},
                                    {0x00, 0x41, 0x7f, 0x41, 0x00}, {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41}, {0x7f, 0x40, 0x40, 0x40, 0x40},
                                    {0x7f, 0x02, 0x0c, 0x02, 0x7f}, {0x7f, 0x04, 0x08, 0x10, 0x7f}, {0x3e, 0x41, 0x41, 0x41, 0x3e}, {0x7f, 0x09, 0x09, 0x09, 0x06},
                                    {0x3e, 0x41, 0x51, 0x21, 0x5e}, {0x7f, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7f, 0x01, 0x01},
                                    {0x3f, 0x40, 0x40, 0x40, 0x3f}, {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f}, {0x63, 0x14, 0x08, 0x14, 0x63},
                                    {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}};
  static const u8 score[5] = {0x40, 0x40, 0x40, 0x40, 0x40};
  static const u8 blank[5] = {0, 0, 0, 0, 0};
  if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
  return c == '_' ? score : blank;
}
}  // namespace

void IllusionsGame::drawText(u8* frame, int x, int y, std::string_view text, u8 colour) const {
  for (char c : text) {
    const u8* g = glyph(c);
    for (int col = 0; col < 5; col++)
      for (int row = 0; row < 7; row++)
        if (g[col] >> row & 1)
          for (int dy = 0; dy < 2; dy++)
            for (int dx = 0; dx < 2; dx++) {
              const int px = x + col * 2 + dx, py = y + row * 2 + dy;
              if (px >= 0 && px < width_ && py >= 0 && py < height_) frame[py * width_ + px] = colour;
            }
    x += 14;
  }
}

void IllusionsGame::drawHd(const std::vector<unsigned char>& index, int rows, HdFrame& hd) const {
  hd.reset(width_, height_);
  // the card's start address is the window's place in its memory: a row is 84 of its units, and the stage starts 64 rows in (read off the dumps of the four tables)
  const int top = static_cast<int>(engine_.vga().startAddress() / 84) - kStageBase;
  if (stage_.empty() || top < 0 || top + rows > illusions::kStageHeight || width_ > illusions::kStageWidth) return;
  const auto id = static_cast<u16>(static_cast<int>(HdPicture::Illusions1) + table_);
  bool any = false;
  for (int y = 0; y < rows; y++)
    for (int x = 0; x < width_; x++) {
      const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
      if (at >= index.size() || index[at] != stage_[static_cast<std::size_t>(top + y) * illusions::kStageWidth + static_cast<std::size_t>(x)]) continue;
      hd.map[at] = HdPixel{static_cast<u16>(x * 8), static_cast<u16>((top + y) * 8), id, 0};
      any = true;
    }
  if (!any) return;
  hd.used |= u64{1} << id;
  hd.size[id] = {static_cast<u16>(illusions::kStageWidth), static_cast<u16>(illusions::kStageHeight)};
}

void IllusionsGame::draw(u8* frame, Rgb* colours, HdFrame* hd) const {
  const auto pic = engine_.indexed();
  const std::size_t n = std::min<std::size_t>(pic.index.size(), static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_));
  std::copy_n(pic.index.begin(), n, frame);
  if (hd) {
    drawHd(pic.index, height_ - kDisplayRows, *hd);
    if (dotMatrixTop && !displaySideways && height_ > kDisplayRows) {  // (the strip moved to the top: its rows of the map with it)
      auto& map = hd->map;
      std::rotate(map.begin(), map.begin() + static_cast<std::ptrdiff_t>(height_ - kDisplayRows) * width_, map.end());
    }
  }
  if (dotMatrixTop && !displaySideways && height_ > kDisplayRows)  // the display above the table: its strip moved to the top
    std::rotate(frame, frame + static_cast<std::size_t>(height_ - kDisplayRows) * static_cast<std::size_t>(width_), frame + static_cast<std::size_t>(height_) * static_cast<std::size_t>(width_));
  if (naming_ && !pending_names_.empty()) {  // the name entry over the table
    const int cx = width_ / 2 - 100, cy = height_ / 2 - 30;
    for (int y = cy - 8; y < cy + 60; y++)
      for (int x = cx - 10; x < cx + 210; x++)
        if (x >= 0 && x < width_ && y >= 0 && y < height_) frame[y * width_ + x] = 0;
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
    const int first = height_ - kDisplayRows + kDisplayGap;
    for (int y = first; y < height_; y += 2)
      for (int x = 0; x < width_; x += 2) {
        const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
        if (at >= n || !pic.index[at]) continue;
        const Rgb c = colours[pic.index[at]];
        if (c.r + c.g + c.b > best) { best = c.r + c.g + c.b; lit_ = pic.index[at]; }
      }
  }
}

std::vector<Cutout> IllusionsGame::flipperPictures() const {
  Cutout none;
  none.width = none.height = 1;
  none.rgba.assign(4, 0);
  return {none, none};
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
