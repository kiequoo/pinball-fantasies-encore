#include "engine/dreams/DreamsGame.h"

#include <algorithm>
#include <atomic>

#include "core/Error.h"

namespace encore {
namespace {

namespace pd = dreams::at;

/// PD.EXE's data the flow reads and writes (docs/dreams-flow.md).
constexpr u16 kState = 0x8f5f, kDrained = 0x8f94, kLevel = 0x7c4b, kKeys = 0x9b91;
constexpr u16 kSoundRequest = 0x8769, kJingleRequest = 0x876a;
constexpr u16 kLeftPicture = 0x9c04, kRightPicture = 0x9c0c, kPlungerX = 0x7cac, kPlungerY = 0x7cae;
constexpr u16 kBallX = 0x9c26, kBallY = 0x9c29, kSpriteX = 0x7c4c;
constexpr u16 kTiltState = 9;       ///< the state too many nudges leave (pd:11ea)
constexpr u16 kExtraBall = 0x8f6e, kBonusHeld = 0x8f6f, kMultiplier = 0x8f71;
constexpr u16 kLastPlayer = 0x64df, kBallsInGame = 0x64fd, kBallsLeft = 0x9be0, kBallIndex = 0x9be1;
constexpr int kMiddle = 7;          ///< the ball's middle is 7 dots from the corner
constexpr int kLaneBallY = 461;     ///< where the camera looks while the ball waits in the lane

/// The jingles by their numbers in PD.EXE's lists, which mean the same on every table.
constexpr u8 kPlayJingle = 0, kPlungerJingle = 1, kStartJingle = 2, kNewGameJingle = 3, kGameOverJingle = 5,
             kQuietJingle = 6, kLostJingle = 7, kWarnJingle = 9;
constexpr u8 kDemoTune = 0;
/// The effects by number.
constexpr u8 kFlipperEffect = 3, kLostEffect = 4, kNewBallEffect = 5, kLaunchEffect = 7;
/// The period's clock: PD.EXE's driver counts it a little faster than the Amiga's does.
constexpr u32 kSoundClock = 3600000;
/// PD.EXE's steps a second (three a frame, seventy frames), and the Amiga's (four, fifty).
constexpr int kSteps = 210, kAmigaSteps = 200, kNtscSteps = 240, kFramesASecond = 60;

/// The engine's twelve digits, the highest first, from a score as the rules keep it: six bytes, two
/// digits to each, the lowest first.
Bcd bcdAt(const dreams::PdMemory& m, u16 from) {
  Bcd s;
  for (u16 i = 0; i < 6; ++i) {
    const u8 two = m.b(static_cast<u16>(from + i));
    s.digits[static_cast<std::size_t>(11 - 2 * i)] = two & 0x0f;
    s.digits[static_cast<std::size_t>(10 - 2 * i)] = two >> 4;
  }
  return s;
}

int fromBcd(u16 value) { return (value >> 12 & 15) * 1000 + (value >> 8 & 15) * 100 + (value >> 4 & 15) * 10 + (value & 15); }

std::string padOptions(PadStyle style) {
  if (style == PadStyle::Keys) return "ASMRD FOR OPTIONS";
  const PadNames& n = padNames(style);
  const std::string buttons = std::string(n.west) + " " + std::string(n.east) + " " + std::string(n.south);
  return buttons + (buttons.size() > 8 ? " OPTIONS" : " FOR OPTIONS");  // (the display is 20 letters wide)
}

dreams::PdMemory initial(const DreamsData& data) {
  dreams::PdMemory m = data.memory();
  m.b(kSoundRequest, 0xff);  // nothing asked for yet (pd:0026)
  m.b(kJingleRequest, 0xff);
  return m;
}

}  // namespace

/// The music's place, as the sound card's thread asks for it and the game says it: a place to go to at once, how
/// many times the place's jingle is to be played before going on, and where to go then (cs:3a6a, for PD.EXE's).
class DreamsGame::Tune final : public Conductor {
 public:
  void play(u8 place, u8 repeats, u8 next) {
    state_.store(kPending | place | u32{repeats} << 8 | u32{next} << 16, std::memory_order_release);
  }
  int interrupt() override {
    u32 value = state_.load(std::memory_order_acquire);
    for (;;) {
      if (!(value & kPending)) return -1;
      if (state_.compare_exchange_weak(value, value & ~kPending, std::memory_order_release, std::memory_order_acquire)) return static_cast<u8>(value);
    }
  }
  u8 jump(u8 place) override {
    u32 value = state_.load(std::memory_order_acquire);
    for (;;) {
      if (value & kPending) return place;
      const u8 repeats = static_cast<u8>(value >> 8);
      if (repeats == 0) return place;  // the music goes round
      u8 to = place;
      u32 now = value;
      if (repeats == 1) {  // the jingle has been played: on to the music
        to = static_cast<u8>(value >> 16);
        now = (value & ~0xff00u);
      } else {
        now = (value & ~0xff00u) | u32{static_cast<u8>(repeats - 1)} << 8;
      }
      if (state_.compare_exchange_weak(value, now, std::memory_order_release, std::memory_order_acquire)) return to;
    }
  }

 private:
  static constexpr u32 kPending = 0x80000000u;
  std::atomic<u32> state_{0};
};

DreamsGame::DreamsGame(const DreamsData& data, const Setup& setup)
    : data_(data),
      table_(data.table()),
      options_(setup.options),
      screen_(data),
      music_(48000),
      tune_(std::make_unique<Tune>()),
      start_(initial(data)),
      best_(setup.highScores),
      amiga_(setup.options.amiga),
      ntsc_(setup.options.ntsc) {
  played_.table = table_;
  played_.balls = options_.balls;
  played_.ballSpeed = options_.ballSpeed;
  played_.rules = options_.dreamsRules;
  played_.amiga = options_.amiga;
  played_.ntsc = options_.ntsc;
  played_.highScores = setup.highScores;
  if (!music_.load(data.music())) throw DataError("the table's music is not a module");
  music_.holdOnStop = true;
  music_.conductor = tune_.get();
  music_.setClock(kSoundClock);
  newMachine();
  line_.fill(' ');
  song_ = data_.sounds().tunes[kDemoTune];
  tune(options_.noMusic ? quietPlace() : song_, 0, song_);
  music_.start();
  // (a table with no best scores kept has the program's own, which a game has to beat as ever)
  for (std::size_t i = 0; i < best_.size(); ++i) {
    const bool empty = best_[i].score.isZero() && best_[i].name == std::array<u8, 3>{};
    if (!empty) continue;
    const u16 at = static_cast<u16>(0x86d5 + table_ * 0x24 + static_cast<int>(i) * 9);
    for (u16 k = 0; k < 3; ++k) best_[i].name[k] = start_.b(static_cast<u16>(at + k));
    for (u16 k = 0; k < 6; ++k) {
      const u8 packed = start_.b(static_cast<u16>(at + 3 + k));
      best_[i].score.digits[k * 2] = static_cast<u8>(packed >> 4);
      best_[i].score.digits[k * 2 + 1] = static_cast<u8>(packed & 0xf);
    }
  }
  putBest();
  savedBest_ = best_;
  saved_ = options();
}

DreamsGame::~DreamsGame() { music_.conductor = nullptr; }

void DreamsGame::newMachine() {
  attractReady_ = false;
  if (memory_) *memory_ = dreams::PdMemory(start_);  // (in place: the referee holds it)
  else memory_ = std::make_unique<dreams::PdMemory>(start_);
  if (options_.dreamsRules != 0) memory_->deluxe = options_.dreamsRules == 2;  // (else the rules of the file's own release)
  memory_->ballSpeed = static_cast<u8>(std::clamp<int>(options_.ballSpeed, 1, 3));
  rules_ = std::make_unique<dreams::PdRules>(*memory_);
  rules_->setup(table_);
  ball_ = std::make_unique<dreams::PdPhysics>(*memory_);
  ball_->load(data_.mapSegment(), data_.lowerMap(), data_.upperMap());
  ball_->setup(table_);
  putBest();
}

void DreamsGame::putBest() {
  std::array<std::array<u8, 3>, 4> names{};
  std::array<std::array<u8, 12>, 4> digits{};
  for (std::size_t i = 0; i < 4; ++i) {
    names[i] = best_[i].name;
    digits[i] = best_[i].score.digits;
  }
  rules_->setBestScores(table_, names, digits);
  rules_->bestScoresText();
}

Options DreamsGame::options() const { return options_; }

// ---------------------------------------------------------------------------------------
// scripts
// ---------------------------------------------------------------------------------------

void DreamsGame::after(int frames, std::function<void()> run) {
  if (waitLog_) waitLog_->push_back(frames);
  Step step{frames, [run = std::move(run)] {
              run();
              return true;
            }};
  if (nested_) nested_->push_back(std::move(step));
  else script_.push_back(std::move(step));
}

void DreamsGame::until(std::function<bool()> run) {
  if (waitLog_) waitLog_->push_back(-1);
  Step step{0, std::move(run)};
  if (nested_) nested_->push_back(std::move(step));
  else script_.push_back(std::move(step));
}

/// One step of the script at a time, as many as are due this frame. What a step adds goes in front of
/// what was already waiting, so that a step can be a whole run of them.
void DreamsGame::runScript() {
  while (!script_.empty()) {
    if (script_.front().wait > 0) {
      --script_.front().wait;
      return;
    }
    // (taken out first: a step may clear the script, as ending the game does)
    Step step = std::move(script_.front());
    script_.pop_front();
    std::vector<Step> added;
    nested_ = &added;
    const bool done = step.run();
    nested_ = nullptr;
    if (!done) {
      script_.push_front(std::move(step));
      return;
    }
    script_.insert(script_.begin(), std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
  }
}

// ---------------------------------------------------------------------------------------
// keys
// ---------------------------------------------------------------------------------------

void DreamsGame::note(Key key, bool down) {
  if (!played_.games.empty()) return;  // (a recording is of one game)
  played_.events.push_back({frames_, down ? Recording::Event::Kind::KeyDown : Recording::Event::Kind::KeyUp, static_cast<u32>(key)});
}

/// The game's end, as the recording has it: each player's score and the first one's initials.
void DreamsGame::noteEnd(bool abandoned) {
  if (!played_.games.empty()) return;
  Recording::Game g;
  g.endFrame = frames_;
  g.abandoned = abandoned;
  for (int i = 0; i < players_; ++i) g.scores.push_back(score(i));
  g.initials = namedBy1_;
  played_.games.push_back(std::move(g));
}

void DreamsGame::key(Key key, bool down) {
  if (left()) return;
  note(key, down);
  const bool wasLeft = leftDown_, wasRight = rightDown_;
  switch (key) {
    case Key::ShiftLeft: case Key::ControlLeft: case Key::AltLeft: leftDown_ = down; break;
    case Key::ShiftRight: case Key::ControlRight: case Key::AltRight: rightDown_ = down; break;
    case Key::Space: nudgeDown_ = down; break;
    case Key::ArrowDown: plungerDown_ = down, down_ = down; break;
    case Key::ArrowUp: up_ = down; break;
    default: break;
  }
  if (!down) return;
  if (mode_ == Mode::Name) return nameKey(key);
  if (key == Key::Escape) return escape();
  if (paused_) {
    if (asking_) {
      if (key == Key::Y || key == Key::Enter) leave();
      else if (key == Key::N || key == Key::P) pause(false);
    } else if (key == Key::P) {
      pause(false);
    } else {
      pausedKey(key);
    }
    return;
  }
  if (key == Key::P && mode_ == Mode::Game) return pause(true);
  const bool starts = key == Key::Enter || (key >= Key::F1 && key <= Key::F8) || (key >= Key::Digit1 && key <= Key::Digit8);
  if (starts) {
    const int asked = key == Key::Enter ? 1 : key >= Key::Digit1 && key <= Key::Digit8 ? static_cast<int>(key) - static_cast<int>(Key::Digit1) + 1
                                                                                         : static_cast<int>(key) - static_cast<int>(Key::F1) + 1;
    if (mode_ == Mode::Attract && choosing_) return;  // (a game is chosen already)
    if (mode_ == Mode::Attract) return chooseGame(asked);
    if (mode_ == Mode::Over) {  // (also while the scores are shown after a game: pd:0313)
      startGame(asked);
      return;
    }
    // more players may join while the first ball waits in the lane (a lower number never takes any away)
    if (mode_ == Mode::Game && mayJoin_ && players_ < BoardGame::kMaxPlayers) {
      players_ = std::clamp(key == Key::Enter ? players_ + 1 : std::max(asked, players_), 1, BoardGame::kMaxPlayers);
      memory_->b(kLastPlayer, static_cast<u8>(players_ - 1));
    }
    return;
  }
  const bool live = mode_ == Mode::Game && (phase_ == Phase::Lane || phase_ == Phase::Play) && !tilted_ && !lost_;
  if (live && memory_->b(0x8f95) != 0xff && ((leftDown_ && !wasLeft) || (rightDown_ && !wasRight))) {  // (not where the flippers are off)
    effect(kFlipperEffect);
    feel_.flipper = true;
  }
}

void DreamsGame::escape() {
  if (!paused_) {
    pause(true);
    asking_ = true;
  } else if (asking_) {
    pause(false);
  } else {
    asking_ = true;
  }
}

void DreamsGame::pause(bool on) {
  if (paused_ == on) return;
  paused_ = on;
  asking_ = false;
  pauseFrames_ = 0;
  if (on) music_.stop();
  else music_.start();
}

void DreamsGame::leave() {
  if (mode_ != Mode::Attract && played_.games.empty()) noteEnd(true);
  exited_ = true;
  leaving_ = 0x100;
  paused_ = false;
  asking_ = false;
}

void DreamsGame::say(std::string_view text) {
  said_ = std::string(text);
  saidFrames_ = 120;
  pauseFrames_ = 0;
}

void DreamsGame::pausedKey(Key key) {
  switch (key) {
    case Key::A: say("NO ANGLE ON DREAMS"); return;  // (its own physics have one pull down the table)
    case Key::S:
      options_.scrollSpeed = static_cast<ScrollSpeed>((static_cast<int>(options_.scrollSpeed) + 1) % 3);
      say(options_.scrollSpeed == ScrollSpeed::Hard ? "SCROLLING HARD" : options_.scrollSpeed == ScrollSpeed::Soft ? "SCROLLING SOFT" : "SCROLLING MEDIUM");
      return;
    case Key::M:
      options_.noMusic = !options_.noMusic;
      tune(options_.noMusic ? quietPlace() : song_, 0, options_.noMusic ? quietPlace() : song_);
      say(options_.noMusic ? "MUSIC OFF" : "MUSIC ON");
      return;
    case Key::R: {
      options_.resolution = static_cast<Resolution>((static_cast<int>(options_.resolution) + 1) % 4);
      camera_.pos = static_cast<u16>(std::clamp(static_cast<int>(camera_.pos), 0, std::max(cameraTop(), 0)));
      camera_.raw = static_cast<i16>(camera_.pos << 4);
      say("RESOLUTION CHANGED");
      return;
    }
    case Key::F7: lamps_ = (lamps_ + 1) % 3; return;
    default: return;
  }
}

// ---------------------------------------------------------------------------------------
// the frame
// ---------------------------------------------------------------------------------------

void DreamsGame::frame() {
  if (left()) return;
  ++frames_;
  if (played_.games.empty()) played_.frames = frames_;
  if (exited_) {
    // the table is left: its music fades away, in 128 frames
    leaving_ -= 2;
    if (leaving_ >= 0 && (leaving_ & 0x0f) == 0) music_.volume(static_cast<u16>(leaving_));
    return;
  }
  if (!paused_) {
    advance();
    wasPaused_ = false;
  } else {
    wasPaused_ = true;
  }
  aim();
  composeLine();
  if (saidFrames_ > 0) --saidFrames_;
  if (paused_) ++pauseFrames_;
  if (const Options o = options(); o.balls != saved_.balls || o.scrollSpeed != saved_.scrollSpeed || o.resolution != saved_.resolution ||
                                    o.noMusic != saved_.noMusic) {
    saved_ = o;
    optionsChanged_ = true;
  }
  bool bestMoved = false;
  for (std::size_t i = 0; i < best_.size(); ++i) bestMoved |= best_[i].score != savedBest_[i].score || best_[i].name != savedBest_[i].name;
  if (bestMoved) {
    savedBest_ = best_;
    scoresChanged_ = true;
  }
}

bool DreamsGame::stepping() const {
  if (mode_ != Mode::Game || rules_->busy()) return false;
  if (hidden_ && !held_) return false;
  switch (phase_) {
    case Phase::Lane: case Phase::Play: return true;
    case Phase::Lost: return rolled_ < kRolls;
    default: return false;
  }
}

/// The ball's corner to a fraction of a dot (its place is in 1024ths; the whole dot the original
/// draws it on is half a dot short, on average).
std::array<float, 2> DreamsGame::fineBall() const {
  const dreams::PdMemory& m = *memory_;
  const auto place = [&](u16 at) { return static_cast<i32>(m.w(at) | (static_cast<u32>(m.b(static_cast<u16>(at + 2))) << 16)) << 8 >> 8; };
  // Waiting in the lane the plunger's spring moves the ball by a third of a dot and back, which PD.EXE's whole dots hide:
  // drawn finely it would shake. So it is drawn on its whole dot there, as the original draws it.
  if (phase_ == Phase::Lane) return {static_cast<float>(place(kBallX) >> 10) - kMiddle, static_cast<float>(place(kBallY) >> 10) - kMiddle};
  return {static_cast<float>(place(kBallX)) / 1024.0f - kMiddle - 0.5f, static_cast<float>(place(kBallY)) / 1024.0f - kMiddle - 0.5f};
}

void DreamsGame::advance() {
  playRequests();
  ball_->amiga = amiga_;
  const int perFrame = amiga_ ? 4 : 3;  // (the Amiga's 50 frames of four make 200 steps a second)
  for (owed_ += amiga_ ? (ntsc_ ? kNtscSteps : kAmigaSteps) : kSteps; owed_ >= kFramesASecond; owed_ -= kFramesASecond) {
    // (a countdown on the display stands the whole program still but for itself)
    if (stepping()) {
      if (ballShown()) {
        trail_.push_back(fineBall());
        if (trail_.size() > 14) trail_.pop_front();
      } else {
        trail_.clear();
      }
      ball_->step();
    }
    if (++stepsDone_ < perFrame) continue;
    stepsDone_ = 0;
    pdFrame();
    playRequests();
  }
  const dreams::PdPhysics::Felt felt = std::exchange(ball_->felt, {});
  feel_.bumper |= felt.bumper;
  feel_.sling |= felt.sling;
  feel_.nudge |= felt.nudge;
  if (felt.warn) jingle(kWarnJingle);
  if (felt.launch) feel_.launch = felt.launch;
}

DreamsGame::Probe DreamsGame::probe() const {
  if (mode_ == Mode::Attract) return Probe::Attract;
  if (mode_ == Mode::Over) return Probe::Over;
  if (mode_ == Mode::Name) return Probe::Name;
  switch (phase_) {
    case Phase::Intro: return Probe::Intro;
    case Phase::Lane: return Probe::Lane;
    case Phase::Play: return Probe::Play;
    default: return Probe::Lost;
  }
}

void DreamsGame::probePlay(int player, int ballNumber, bool tilted) {
  probing_ = true;
  script_.clear();
  player_ = player;
  ballNumber_ = ballNumber;
  tilted_ = tilted;
  lost_ = false;
  hidden_ = false;
  phase_ = Phase::Play;
  // the frame that sees the ball drained (pd:0682) is over: the next state, the ball lost, begins
  memory_->b(kDrained, 0xff);
  lost_ = true;
  feel_.drain = true;
  startLost();
}

void DreamsGame::probeFrame(const std::function<void()>& afterStep) {
  for (int i = 0; i < 3; ++i)
    if (stepping()) {
      ball_->step();
      if (afterStep) afterStep();
    }
  pdFrame();
  playRequests();
  composeLine();
}

/// One of PD.EXE's frames: what its main loop does in the state it is in.
void DreamsGame::pdFrame() {
  ++pdFrames_;
  const Mode modeBefore = mode_;
  const Phase phaseBefore = phase_;
  runScript();
  // (a state of PD.EXE's ends where the next begins: the serve's frames, or the game over's, are the next state's)
  if (phaseBefore == Phase::Lost && phase_ == Phase::Play) return;  // (a locked ball is back: pd:1925 returns, and the next state's frames are the next ones)
  if (probing_ && ((modeBefore == Mode::Game && mode_ != modeBefore) || (mode_ == Mode::Game && phase_ == Phase::Intro && phaseBefore != Phase::Intro))) return;
  if (mode_ == Mode::Attract) {
    if (probing_) {  // (the referee's game ends where the attract mode's own set-up begins: the game over's last frame)
      rules_->lampsFrame();
      rules_->display();
      return;
    }
    if (!attractReady_) rules_->attractBegin();
    attractReady_ = true;
    if (choosing_) return chooseFrame();
    rules_->attractFrame();  // the objects lit with their messages, the screen scrolling about the table, the lamps' tour
    return;
  }
  if (mode_ != Mode::Game) {
    rules_->lampsFrame();
    return;
  }
  switch (phase_) {
    case Phase::Intro:  // (pd:0fe0 moves the lamps five times; pd:0561 waits without the lamps, then pd:0588 shows the message and the lamps for 70 frames)
      if (introFrames_ == 0 && keptBonus_) {  // (the serve's state begins with pd:0fe0 again: a held bonus, kept by the first, goes now)
        for (u16 i = 0; i < 8; i += 2) memory_->w(static_cast<u16>(keptBonus_ + pd::bonus + i), 0);
        keptBonus_ = 0;
      }
      if (introFrames_ < lead_ || (introFrames_ >= introEnd_ && introFrames_ < introEnd_ + 70)) {
        rules_->lampsFrame();
        if (introFrames_ >= introEnd_) serveMessage();  // (only the 70 frames' own)
      }
      ++introFrames_;
      return;
    case Phase::Lost:
      if (rolled_ < kRolls) {  // the ball runs on for a moment before it is counted lost (pd:1639)
        if (!rules_->busy()) ball_->picture();
        ++rolled_;
      }
      // (no lamps move here: pd:1639 calls the lamps' routine only while the bonus is shown, pd:2c01)
      return;
    case Phase::Lane: {
      rollBall();
      if (phase_ == Phase::Lane) memory_->b(0x9bfd, 0);  // (the lane's loop forgets the nudges it counted, pd:05aa)
      const bool out = !lost_ && phase_ == Phase::Lane && static_cast<i16>(memory_->w(kSpriteX)) < static_cast<i16>(memory_->w(0x8e94));
      if (!(out && memory_->deluxe)) {  // (Deluxe's loop is left before its lamps and its message in the frame the ball is out of the lane: the referee counts one lamp call and one message fewer)
        rules_->lampsFrame();
        if (memory_->deluxe) rules_->rotateInLane();
        serveMessage();
      }
      // the ball is out of the lane (pd:05d3): the game is on
      if (out) {
        memory_->b(kExtraBall, 0);
        memory_->b(0x8f95, 0);  // the flippers work again (pd:05b8)
        memory_->b(kJingleRequest, kPlayJingle);
        mayJoin_ = false;
        phase_ = Phase::Play;
      }
      return;
    }
    case Phase::Play:
      rollBall();
      if (phase_ != Phase::Play) return;
      if (tilted_) rules_->tiltFrame();  // (pd:126d's loop: the rules are not run)
      else ruleFrame();
      seeDrain();
      return;
  }
}

/// The ball, the nudge and the plunger (pd:1115, pd:11d3, pd:131e), and what they bring: the tilt, the drain.
void DreamsGame::rollBall(bool plunger) {
  dreams::PdMemory& m = *memory_;
  rules_->setPlayer(player_ - 1);
  m.b(0x8e93, tilted_ ? 0xff : 0);
  giveKeys();
  if (rules_->busy()) return;
  if (plunger && !firstLane_) m.w(pd::clock, static_cast<u16>(m.w(pd::clock) + 1));  // (the loop's own: the frame before it does not tick, pd:0594)
  const bool first = plunger && firstLane_;
  if (plunger) firstLane_ = false;
  if (hidden_ && !held_) return;
  ball_->picture();
  if (plunger && !first) ball_->nudge();  // (the frame before the loop, pd:0594, has the ball only)
  if (plunger && !first) ball_->plunger();  // (the first loop frame is merged with the frame before it, pd:0594, which has no plunger)
  if (m.w(kState) == kTiltState) {
    m.w(kState, 0);
    if (!tilted_) {
      tilted_ = true;
      rules_->tiltBegins();
      feel_.tilt = true;
    }
  }
  if (phase_ != Phase::Play) seeDrain();  // (in play the rules run first: pd:0682 looks after them, pd:069d)
}

/// The frame saw the ball drained: the ball lost begins (as pd:069d sets that state).
void DreamsGame::seeDrain() {
  if (memory_->b(kDrained) != 0xff || lost_) return;
  lost_ = true;
  feel_.drain = true;
  startLost();
}

void DreamsGame::ruleFrame() {
  rules_->frame();
  holdAndRelease();
}

void DreamsGame::giveKeys() {
  dreams::PdMemory& m = *memory_;
  const auto set = [&](u16 at, u8 bit, bool held) { m.b(at, static_cast<u8>(held ? m.b(at) | bit : m.b(at) & ~bit)); };
  const bool live = (phase_ == Phase::Lane || phase_ == Phase::Play) && !tilted_ && !lost_;
  set(kKeys + 5, 0x04, live && leftDown_);
  set(kKeys + 6, 0x40, live && rightDown_);
  set(kKeys + 7, 0x02, nudgeDown_);
  set(kKeys + 10, 0x01, plungerDown_ && (phase_ == Phase::Lane || phase_ == Phase::Play));
}

// ---------------------------------------------------------------------------------------
// the game
// ---------------------------------------------------------------------------------------

void DreamsGame::chooseGame(int players) {
  choosing_ = true;
  chosenPlayers_ = std::clamp(players, 1, BoardGame::kMaxPlayers);
  choose_ = {};
  memory_->b(0x64df, static_cast<u8>(chosenPlayers_ - 1));
}

/// What pd:01d1 does after a game is chosen, a frame of it at a time. Its loop's turn that sees the key is finished as ever;
/// then the message and the wait (5 frames, and Deluxe's 35 more), the scroll loop (each turn a frame of the lamps and a step
/// of the scroll, pd:13fa; Deluxe's pd:1467 takes 0xc000 a turn to 1993's 0x4000) until it is at the table's start, and four
/// more moves of the lamps, which are no frames.
void DreamsGame::chooseFrame() {
  dreams::PdMemory& m = *memory_;
  switch (choose_.stage) {
    case 0:
      rules_->attractFrame();
      m.b(0x8e92, 0);
      rules_->showTextAt(0x6659);
      m.w(0x9bb4, m.deluxe ? 0xc000 : 0x4000);
      m.w(0x9bb6, 0);
      choose_ = {1, 0};
      return;
    case 1:
      if (++choose_.count == 5) m.b(kJingleRequest, kStartJingle);
      if (choose_.count >= (m.deluxe ? 40 : 5)) choose_ = {2, 0};
      return;
    default: {
      rules_->lampsFrame();
      rules_->scrollStep(static_cast<int>(m.w(0x9bb4)));
      const i32 pos = static_cast<i32>(m.w(0x9bb0) | static_cast<u32>(m.w(0x9bb2)) << 16);
      if (pos < 0x29e000) return;
      for (int i = 0; i < 4; ++i) rules_->lampsFrame();  // (four more frames of them, which wait for nothing)
      choosing_ = false;
      fromAttract_ = true;
      startGame(chosenPlayers_);
      runScript();  // (the serve's first wait counts this frame, as after a ball lost, where the script goes on into it)
      return;
    }
  }
}

void DreamsGame::startGame(int players) {
  players_ = std::clamp(players, 1, BoardGame::kMaxPlayers);
  player_ = 1;
  ballNumber_ = 1;
  const bool chosen = fromAttract_;
  if (!chosen) newMachine();  // (a game chosen in the attract mode goes on in what the attract mode left, as pd:01d1 does)
  fromAttract_ = false;
  rules_->newGame();
  dreams::PdMemory& m = *memory_;
  m.b(kLastPlayer, static_cast<u8>(players_ - 1));
  m.b(kBallsInGame, options_.balls);
  m.b(kBallsLeft, options_.balls);
  m.b(kBallIndex, 0);
  mode_ = Mode::Game;
  mayJoin_ = true;
  bestAtStart_ = best_;
  script_.clear();
  m.b(kJingleRequest, 0x80);  // the tune between balls ends
  if (!chosen) after(5, [this] { memory_->b(kJingleRequest, kStartJingle); });  // (a game chosen in the attract mode has had its own frames: the tune is asked for in them)
  if (chosen) rules_->resetBall();  // (pd:0fe0 for the first ball, whose lamp frames wait for nothing: the serve's own then finds the targets up and moves no lamps)
  beginBall();
}

/// A ball served (the state at pd:0548): everything is put right for the player, the jingles are
/// played, and then the ball waits in the lane for the plunger.
void DreamsGame::beginBall() {
  dreams::PdMemory& m = *memory_;
  // (pd:185f gives the next player's number and bit, but its record is the last player's still while the ball is
  // put back, pd:0fe0: it is the last ball's bonus that pd:1b57 clears; the serve's own state takes the record)
  const u16 last = m.w(pd::playerRecord);
  rules_->setPlayer(player_ - 1);
  const u16 next = m.w(pd::playerRecord);
  m.w(pd::playerRecord, last);
  keptBonus_ = m.b(0x8f6f) != 0 && m.b(0x8f62) == 0 ? last : 0;
  rules_->resetBall();  // pd:0fe0
  // (its five frames of lamps are the last player's still; the serve's own state takes the new record, pd:0554)
  ball_->mapCode(0xfd);  // the playfield's map and lists
  m.b(0x8f6d, 0);
  tilted_ = lost_ = held_ = releasing_ = false;
  hidden_ = false;
  lockFrames_ = 0;
  rolled_ = kRolls;
  phase_ = Phase::Intro;
  introFrames_ = 0;
  song_ = data_.sounds().jingles[kPlungerJingle];
  lead_ = rules_->resetLamps;
  after(lead_ + 1, [this, next] { memory_->w(pd::playerRecord, next); });  // (after the lead frames' last, which the old record's lamps still see: pd:0559)
  introEnd_ = lead_ + (m.deluxe ? 330 : 220);  // (Deluxe has one more frame, without lamps)  // (Deluxe's pd:04e6 waits 105, 180 and 45 frames, 1993's pd:0548 45, 130 and 45)
  after(m.deluxe ? 104 : 44, [this] { memory_->b(kJingleRequest, kNewGameJingle); });
  after(m.deluxe ? 180 : 130, [this] { memory_->b(kSoundRequest, kNewBallEffect); });
  after(45, [this] { memory_->b(kJingleRequest, kPlungerJingle); });
  after(70, [] {});
  if (m.deluxe) after(15, [this] {  // (15 frames, the last of them the lane's first)
      // (the ball and the layers are drawn once the wait is over, pd:053a)
    memory_->w(0x9211, memory_->w(0x9211) | 1);
    memory_->b(0x7c4a, memory_->b(0x7c4a) | 3);
  });
  after(0, [this] {
    phase_ = Phase::Lane;
    // (Deluxe's flippers are off from the loop's fifth frame until the ball is out of the lane, pd:054b to pd:05b8; 1993's are not)
    if (memory_->deluxe) after(4, [this] { if (phase_ == Phase::Lane) memory_->b(0x8f95, 0xff); });
    firstLane_ = true;  // (this frame is the frame before the loop and the loop's first together: one tick fewer)
    for (int i = 0; i < 3; ++i) ball_->step();
    rollBall(false);  // (pd:0594: one more frame of the ball before the loop: the plunger is the loop's own, pd:131e)
  });
}

/// What the display says while the ball waits in the lane: whose turn it is and which ball, in turn (pd:05ed).
void DreamsGame::serveMessage() {
  dreams::PdMemory& m = *memory_;
  const auto flip = [&] { m.b(0x91b3, static_cast<u8>(~m.b(0x91b3))); };
  const u8 digit = static_cast<u8>(m.b(0x64de) + 0x31);
  if (m.b(0x8f62) != 0) {  // a ball is locked
    u16 di = 0x6659;
    if (m.b(0x91b3) != 0) {
      di = 0x6630;
      m.b(static_cast<u16>(di + 0x13), digit);
    }
    flip();
    rules_->showTextAt(di);
  } else if (m.b(kExtraBall) != 0) {  // shoot again
    u16 di = 0x6659;
    if (m.b(0x91b3) != 0) {
      di = m.w(0x89aa);
      m.b(static_cast<u16>(di + 0x13), digit);
    }
    flip();
    rules_->showTextAt(di);
  } else {  // the players, the one to play blinking, and the ball
    const u16 di = 0x6612;
    m.b(static_cast<u16>(di + 0xf), static_cast<u8>(m.b(kBallIndex) + 0x31));
    u8 cl = '1';
    for (int i = 0; i <= m.b(kLastPlayer); ++i) m.b(static_cast<u16>(di + i), cl++);
    m.b(0x91b4, static_cast<u8>(m.b(0x91b4) - 1));
    if (m.b(0x91b4) == 0) {
      flip();
      m.b(0x91b4, 0x14);
    }
    if (m.b(0x91b3) != 0) m.b(static_cast<u16>(di + m.b(0x64de)), ' ');
    rules_->showTextAt(di);
  }
}

bool DreamsGame::lockedBallWaits() const {
  const dreams::PdMemory& m = *memory_;
  // PD.EXE still says a ball is locked after it has given the last one back (its list of locks
  // ends in FFFFh, which it reads as a full one), and would then give back a ball from nowhere:
  // only a lock with a ball in it counts here.
  bool locked = false;
  for (u16 lock = m.w(0x8990); !(m.w(lock) & 0x8000); lock = static_cast<u16>(lock + 6)) locked = locked || (m.w(static_cast<u16>(lock + 4)) & 0x8000) != 0;
  return locked;
}

/// A ball is lost (pd:1639): it runs on a moment, the lost ball is told, and then a locked ball comes back,
/// or the bonus is counted and the next ball is played.
void DreamsGame::startLost() {
  dreams::PdMemory& m = *memory_;
  phase_ = Phase::Lost;
  rolled_ = 0;
  m.b(kJingleRequest, 0x80);
  m.b(0x8f95, 0xff);
  after(0, [this] { memory_->w(0x9211, static_cast<u16>(memory_->w(0x9211) & 0xfffe)); });  // (the ball is not drawn: pd:1643, in the stage after the drain's own)
  until([this] { return rolled_ >= kRolls - 1; });  // (the last of them is this frame's own)
  after(0, [this] {
    const u16 record = memory_->w(pd::playerRecord);  // the bonus, kept for the count a held bonus makes twice
    for (u16 i = 0; i < 8; ++i) memory_->b(static_cast<u16>(0x8e82 + i), memory_->b(static_cast<u16>(record + 8 + i)));
  });
  after(25, [this] {
    memory_->b(kSoundRequest, kLostEffect);
    memory_->b(kJingleRequest, kLostJingle);
  });
  after(0, [this] { afterLost(); });
}

void DreamsGame::afterLost() {
  dreams::PdMemory& m = *memory_;
  if (!tilted_ && m.b(pd::ballLocked) != 0 && lockedBallWaits()) {  // a locked ball comes back in its place
    rules_->releaseLocked();
    m.b(kDrained, 0);
    lost_ = false;
    held_ = releasing_ = true;
    hidden_ = true;
    lockFrames_ = 0;
    rolled_ = kRolls;
    phase_ = Phase::Play;
    return;
  }
  m.w(0x9bf0, 0);
  rules_->lampsOut();
  m.b(0x8f95, 0xff);
  m.b(0x8f6d, 0xff);
  rules_->showTextAt(m.w(0x89ac));  // the ball is lost
  hidden_ = true;
  // (pd:16cf waits twice a time round, pd:2a14 for one frame and pd:2a2c for another, 70 times)
  after(0x8c, [this] {
    if (tilted_) nextBall();
    else bonus();
  });
}

/// The bonus counted (pd:2f7a): first as often over as its multiplier, then a digit at a time on to the score.
void DreamsGame::bonus() {
  dreams::PdMemory& m = *memory_;
  const u16 record = m.w(pd::playerRecord);
  m.w(0x8f76, 0x46);
  m.w(0x8f78, 0xf);
  m.w(0x8f74, 4);
  for (u16 i = 0; i < 8; ++i) m.b(static_cast<u16>(0x8f7a + i), m.b(static_cast<u16>(0x6544 + i)));  // what a step is worth
  for (u16 i = 0; i < 8; ++i) m.b(static_cast<u16>(0x8f82 + i), m.b(static_cast<u16>(record + 8 + i)));
  m.b(0x664e + 8, '0');
  m.b(0x664e + 9, '1');
  rules_->showTextAt(0x664e);
  const int times = static_cast<int>(m.b(kMultiplier)) - 1;
  if (times != 0) multiplierStep(times, 1);
  else toCount();
}

void DreamsGame::multiplierStep(int left, u8 digit) {
  dreams::PdMemory& m = *memory_;
  const u16 record = m.w(pd::playerRecord);
  m.b(kSoundRequest, 0x10);
  const u8 next = static_cast<u8>(((digit + 1) % 10 + ((digit >> 4) + ((digit & 0xf) == 9 ? 1 : 0)) * 16) & 0xff);
  rules_->showNumberAt(static_cast<u16>(record + 8), 10, 5);
  rules_->lampsFrame();
  after(0x1e, [this, left, next, record] {
    dreams::PdMemory& mm = *memory_;
    if (left == 0) return toCount();
    mm.b(0x664e + 8, static_cast<u8>('0' + (next >> 4)));
    mm.b(0x664e + 9, static_cast<u8>('0' + (next & 0xf)));
    rules_->showTextAt(0x664e);
    rules_->addBcdTo(static_cast<u16>(record + 8), 0x8f82);
    multiplierStep(left - 1, next);
  });
}

void DreamsGame::toCount() {
  dreams::PdMemory& m = *memory_;
  const u16 record = m.w(pd::playerRecord);
  for (u16 i = 0; i < 8; ++i) m.b(static_cast<u16>(0x8f82 + i), m.b(static_cast<u16>(record + 8 + i)));
  after(1, [] {});  // (each time round pd:3049 begins with its wait, pd:2a2c)
  until([this] {
    rules_->lampsFrame();
    return rules_->countStep();
  });
  after(0x1e, [this] { rules_->showNumberAt(0x8f82, 10, 5); });
  after(0x1e, [this] { afterBonus(); });
}

void DreamsGame::afterBonus() {
  dreams::PdMemory& m = *memory_;
  rules_->showNumberAt(0x8f82, 10, 5);
  after(0x14, [this] {
    dreams::PdMemory& mm = *memory_;
    if (mm.b(kBonusHeld) == 0) return millions();
    rules_->showTextAt(0x6aca);  // the bonus is held: it is counted again
    after(0x46, [this] {
      dreams::PdMemory& m2 = *memory_;
      m2.b(kBonusHeld, 0);
      const u16 record = m2.w(pd::playerRecord);
      for (u16 i = 0; i < 8; ++i) m2.b(static_cast<u16>(record + 8 + i), m2.b(static_cast<u16>(0x8e82 + i)));
      bonus();
    });
  });
  (void)m;
}

/// What the millions earned are worth, counted out one at a time (pd:17ca).
void DreamsGame::millions() {
  dreams::PdMemory& m = *memory_;
  m.w(0x64f9, m.w(static_cast<u16>(m.w(pd::playerRecord) + 0x10)));
  const auto one = std::make_shared<std::function<void()>>();
  *one = [this, one] {
    after(5, [this, one] {
      dreams::PdMemory& mm = *memory_;
      if (mm.w(0x64f9) == 0) {
        after(0x23, [this] { nextBall(); });
        return;
      }
      mm.b(kSoundRequest, 0x12);
      const u16 text = mm.w(0x89b2);
      u16 at = static_cast<u16>(text + mm.w(0x8e8a));
      u16 value = mm.w(0x64f9);
      for (int digits = 0; digits < 2 && value != 0; ++digits, value >>= 4) mm.b(--at, static_cast<u8>('0' + (value & 0xf)));
      mm.b(--at, ' ');
      rules_->showTextAt(text);
      rules_->addBcdQuietly(static_cast<u16>(mm.w(pd::playerRecord) + 4), 0x64ff);
      const int left = std::max(fromBcd(mm.w(0x64f9)) - fromBcd(mm.w(0x64fb)), 0);
      mm.w(0x64f9, static_cast<u16>((left / 1000 % 10) << 12 | (left / 100 % 10) << 8 | (left / 10 % 10) << 4 | (left % 10)));
      (*one)();
    });
  };
  (*one)();
}

/// The next player, the next ball, or the end of the game (pd:1844).
void DreamsGame::nextBall() {
  dreams::PdMemory& m = *memory_;
  if (m.b(kExtraBall) == 0) {
    const u8 next = static_cast<u8>(m.b(pd::playerIndex) + 1);
    m.b(pd::playerBit, static_cast<u8>(m.b(pd::playerBit) << 1));
    m.b(pd::playerIndex, next);
    if (m.b(kLastPlayer) < next) {  // every player has had this ball
      m.b(kBallIndex, static_cast<u8>(m.b(kBallIndex) + 1));
      m.b(kBallsLeft, static_cast<u8>(m.b(kBallsLeft) - 1));
      if (m.b(kBallIndex) == m.b(kBallsInGame)) return gameOver();
      m.b(pd::playerIndex, 0);
      m.b(pd::playerBit, 1);
    }
  }
  player_ = m.b(pd::playerIndex) + 1;
  ballNumber_ = m.b(kBallIndex) + 1;
  if (ballNumber_ > 1 || player_ > 1) mayJoin_ = false;
  beginBall();
  if (!m.deluxe) {  // (1993's pd:1867 draws the ball and all the layers again; Deluxe's pd:17c0 does not)
    m.w(0x9211, m.w(0x9211) | 1);
    m.b(0x7c4a, m.b(0x7c4a) | 3);
  }
}

/// The game is over (pd:1926): the names of those who beat a best score are asked for, one after the other
/// (pd:1a64), and then each player's score is shown, the last player first, for 70 frames and the next text
/// for 17, four times round, before the attract mode.
void DreamsGame::gameOver() {
  mode_ = Mode::Over;
  mayJoin_ = false;
  hidden_ = true;
  memory_->b(kJingleRequest, kGameOverJingle);
  if (probing_) {  // (the referee runs PD.EXE's next state, the game over, as a step of its own)
    overPending_ = true;
    return;
  }
  overNames(0);
}

void DreamsGame::probeOver() {
  if (!std::exchange(overPending_, false)) return;
  overNames(0);
  runScript();  // (the last frame of the ball lost's own, where this state would have begun)
}

void DreamsGame::overNames(int player) {
  if (player >= players_) return overBegin();
  int rank = 0;
  if (qualifies(score(player), rank)) startName(player, rank);
  after(0, [this, player] { overNames(player + 1); });
}

void DreamsGame::overBegin() {
  dreams::PdMemory& m = *memory_;
  putBest();  // (pd:0e45)
  rules_->gameOverReset();
  m.b(0x8f5e, static_cast<u8>(players_ - 1));
  m.b(pd::playerCount, 0xff);  // no game is on
  m.w(0x8f5a, 4);
  mode_ = Mode::Over;
  overShow(4, players_ - 1);
}

void DreamsGame::overShow(int rounds, int player) {
  dreams::PdMemory& m = *memory_;
  const u16 record = static_cast<u16>(pd::players + player * pd::playerSize);
  m.w(pd::playerRecord, record);
  m.b(0x6645 + 7, static_cast<u8>('1' + player));
  rules_->showTextAt(0x6645);
  rules_->showNumberAt(record, 8, 6);
  const auto frames = [this](int n) {  // (each time round pd:1998's loop begins with the picture's wait)
    after(1, [] {});
    until([n]() mutable { return --n <= 0; });  // (the lamps move each frame of this mode as it is)
  };
  frames(0x46);
  after(0, [this] { rules_->showTextAt(memory_->w(0x89ae)); });
  frames(0x11);
  after(0, [this, rounds, player] {
    if (player > 0) return overShow(rounds, player - 1);
    if (rounds > 1) return overShow(rounds - 1, players_ - 1);
    finish();
  });
}

bool DreamsGame::qualifies(const Bcd& s, int& rank) const {
  if (s == Bcd{}) return false;
  for (std::size_t i = 0; i < best_.size(); ++i)
    if (s > best_[i].score) {
      rank = static_cast<int>(i);
      return true;
    }
  return false;
}

void DreamsGame::startName(int player, int rank) {
  entry_ = Entry{};
  entry_.player = player;
  entry_.rank = rank;
  mode_ = Mode::Name;
  memory_->b(kJingleRequest, 1);
  until([this] {
    if (!entry_.done) return false;
    const Bcd s = score(entry_.player);
    int rank = 0;
    if (qualifies(s, rank)) {
      for (int i = static_cast<int>(best_.size()) - 1; i > rank; --i) best_[static_cast<std::size_t>(i)] = best_[static_cast<std::size_t>(i - 1)];
      best_[static_cast<std::size_t>(rank)].score = s;
      best_[static_cast<std::size_t>(rank)].name = entry_.letters;
      putBest();
    }
    if (entry_.player == 0 && played_.games.empty()) namedBy1_ = entry_.letters;
    mode_ = Mode::Over;
    return true;
  });
}

void DreamsGame::nameKey(Key key) {
  if (key == Key::Enter) {
    entry_.done = true;
  } else if (key == Key::ArrowLeft) {
    if (entry_.at > 0) entry_.letters[static_cast<std::size_t>(--entry_.at)] = ' ';
  } else if (const u8 c = keyChar(key); c != 0 && entry_.at < 3) {
    entry_.letters[static_cast<std::size_t>(entry_.at++)] = c;
  }
}

/// Back to the tune that plays while no game is.
void DreamsGame::finish() {
  noteEnd(false);
  endGame();
}

void DreamsGame::endGame() {
  if (!probing_) newMachine();  // (the referee looks at what the game leaves)
  attractReady_ = false;  // (the attract mode's own set-up comes with its first frame, after what the referee looks at)
  mode_ = Mode::Attract;
  phase_ = Phase::Intro;
  hidden_ = true;
  tilted_ = lost_ = held_ = releasing_ = false;
  script_.clear();
  song_ = data_.sounds().tunes[kDemoTune];
  tune(options_.noMusic ? quietPlace() : song_, 0, song_);
}

/// A locked ball is given back, or a new one served, a moment after (pd:189b).
void DreamsGame::holdAndRelease() {
  dreams::PdMemory& m = *memory_;
  if (m.b(pd::lockPending) == 0) {
    lockFrames_ = 0;
  } else if (!rules_->busy() && ++lockFrames_ >= 60 / 3) {
    lockFrames_ = 0;
    if (releasing_) {
      releasing_ = false;
      m.b(pd::lockPending, 0);
      m.b(pd::ballHeld, 0);
    } else {
      serveAfterLock();
      return;
    }
  }
  // the rules hold the ball and give it out again where it is to go
  const bool hold = m.b(pd::ballHeld) != 0 || rules_->busy();
  if (hold && !held_ && !hidden_) {
    held_ = true;
    hidden_ = true;
  }
  if (held_ && !hold) {
    held_ = false;
    hidden_ = false;
  }
}

/// A ball locked away: another is served to the plunger.
void DreamsGame::serveAfterLock() {
  dreams::PdMemory& m = *memory_;
  ball_->mapCode(0xfd);
  rules_->toStart();
  rules_->newBall();  // (with a ball locked, only what is the ball's own)
  m.b(kDrained, 0);
  held_ = false;
  hidden_ = true;
  phase_ = Phase::Intro;
  song_ = data_.sounds().jingles[kPlungerJingle];
  m.b(kSoundRequest, kNewBallEffect);
  after(20, [this] {
    hidden_ = false;
    phase_ = Phase::Lane;
    memory_->b(0x91b4, 0);
  });
}

// ---------------------------------------------------------------------------------------
// sound
// ---------------------------------------------------------------------------------------

void DreamsGame::tune(u8 place, u8 repeats, u8 next) { tune_->play(place, repeats, next); }

void DreamsGame::effect(u8 number) {
  const DreamsData::Sounds& s = data_.sounds();
  if (number < s.effects.size() && s.effects[number] != 0) music_.effectAt(s.effects[number], s.period, 0, 4);
}

void DreamsGame::jingle(u8 number) {
  const DreamsData::Sounds& s = data_.sounds();
  if (number >= s.jingles.size()) return;
  u8 place = s.jingles[number];
  const bool music = number == kPlayJingle || number == kPlungerJingle;
  if (music) {
    song_ = place;
    if (options_.noMusic) place = quietPlace();
  }
  // a jingle is played once and goes back to the music: the sixth and seventh to the tune between balls,
  // the fifth to the first tune (pd:CODE:2075 module_callback)
  u8 next = number == kQuietJingle || number == kLostJingle ? s.mainTune : number == kGameOverJingle ? s.tunes[0] : song_;
  if (options_.noMusic) next = quietPlace();
  tune(place, music ? 0 : 1, next);
}

void DreamsGame::playRequests() {
  dreams::PdMemory& m = *memory_;
  // one a frame, a jingle before an effect (pd:CODE:6ef7)
  if (const u8 number = m.b(kJingleRequest); number != 0xff) {
    m.b(kJingleRequest, 0xff);
    if (number & 0x80) {  // the tune between balls
      song_ = data_.sounds().mainTune;
      tune(options_.noMusic ? quietPlace() : song_, 0, song_);
    } else {
      jingle(number);
    }
  } else if (const u8 number = m.b(kSoundRequest); number != 0xff) {
    m.b(kSoundRequest, 0xff);
    // (the flippers are sounded as their keys go down)
    if (number != kFlipperEffect) effect(number);
  }
}

void DreamsGame::sound(float* out, int frames) {
  music_.render(out, frames);
  if (silent) std::fill_n(out, static_cast<std::size_t>(frames) * 2, 0.0f);
}

// ---------------------------------------------------------------------------------------
// the view
// ---------------------------------------------------------------------------------------

Bcd DreamsGame::score(int player) const {
  return bcdAt(*memory_, static_cast<u16>(pd::players + player * pd::playerSize + pd::score));
}

BoardGame DreamsGame::boardGame() const {
  BoardGame g;
  g.players = mode_ == Mode::Attract ? 0 : std::min(players_, BoardGame::kMaxPlayers);
  g.player = player_;
  g.ball = ballNumber_;
  g.balls = options_.balls;
  for (int p = 0; p < g.players; ++p) g.scores[static_cast<std::size_t>(p)] = score(p);
  if (mode_ == Mode::Game && g.player >= 1 && g.player <= g.players) {
    const Bcd& own = g.scores[static_cast<std::size_t>(g.player - 1)];
    for (std::size_t i = 0; i < bestAtStart_.size(); ++i) {
      const Bcd& best = bestAtStart_[i].score;
      if (best > own && (!g.toBeat || best < *g.toBeat)) g.toBeat = best, g.beatRank = static_cast<int>(i) + 1;
    }
  }
  g.bonusMultiplier = std::clamp<int>(memory_->b(kMultiplier), 1, 99);
  return g;
}

int DreamsGame::screenHeight() const {
  return wholeTable() ? DreamsScreen::kRows + DreamsScreen::kDisplayRows
                      : TableScreen::height(options_.resolution == Resolution::High) + (displaySideways ? DreamsScreen::kDisplayRows : 0);
}

int DreamsGame::cameraLead() const { return options_.resolution == Resolution::Normal ? 75 : options_.resolution == Resolution::High ? 130 : 0; }

/// The table jumps a little when it is shaken.
int DreamsGame::lift() const {
  const i16 push = static_cast<i16>(memory_->w(0x9bf0));
  return std::clamp(push >> 8, -3, 3);
}

int DreamsGame::viewTop() const {
  if (wholeTable()) return lift();
  return std::min<int>(camera_.pos, cameraTop()) + lift();
}

/// The ball is up on the ramps: PD.EXE draws it at a level of 0xc0 (1993) or 0xff (Deluxe, pd:1e32), and on the table at 0x80.
bool DreamsGame::ballOnRamps() const { return memory_->b(kLevel) >= 0xc0; }

bool DreamsGame::ballShown() const {
  if (mode_ != Mode::Game) return false;
  // (PD.EXE draws the ball only while its drawn bit is set: Deluxe's serve sets it 15 frames before the lane, at the end of
  // the intro, and a ball lost clears it)
  if ((memory_->w(0x9211) & 1) == 0) return false;
  return !hidden_ || held_ ? !(held_ && hidden_) : false;
}

void DreamsGame::aim() {
  if (paused_) {
    if (!asking_ && cameraTop() > 0 && up_ != down_) {
      const int p = std::clamp(static_cast<int>(camera_.pos) + (down_ ? 4 : 0) - (up_ ? 4 : 0), 0, cameraTop());
      camera_.pos = static_cast<u16>(p);
      camera_.raw = static_cast<i16>(p << 4);
    }
    return;
  }
  if (mode_ == Mode::Attract) {  // the program's own tour (pd:04c2, pd:0491) scrolls the screen: its place, in rows
    const u32 place = (static_cast<u32>(memory_->w(0x9bb0)) | static_cast<u32>(memory_->w(0x9bb2)) << 16) << 3 >> 16;
    camera_.pos = static_cast<u16>(std::clamp<int>(static_cast<int>(place & 0x1ff), 0, std::max(cameraTop(), 0)));
    camera_.raw = static_cast<i16>(camera_.pos << 4);
    return;
  }
  if (mode_ != Mode::Game) {  // nobody plays: the screen drifts up and down the table
    if (cameraTop() <= 0) {
      camera_.pos = 0;
      return;
    }
    if (camera_.pos == 0) camera_.up = false;
    else if (camera_.pos >= cameraTop()) camera_.up = true;
    camera_.pos = static_cast<u16>(camera_.up ? camera_.pos - 1 : camera_.pos + 1);
    camera_.raw = static_cast<i16>(camera_.pos << 4);
    return;
  }
  const dreams::PdMemory& m = *memory_;
  const auto place = [&](u16 at) { return static_cast<i32>(m.w(at) | (static_cast<u32>(m.b(static_cast<u16>(at + 2))) << 16)) << 8 >> 8; };
  follow(hidden_ && !held_ ? kLaneBallY : (place(kBallY) >> 10) - kMiddle);
}

/// The screen follows the ball, so far each frame towards it as the scrolling option has it, and never so far
/// behind that the ball is off the screen.
void DreamsGame::follow(int ballY) {
  const int top = cameraTop();
  if (top <= 0) {
    camera_.pos = 0;
    return;
  }
  const int lead = cameraLead();
  const int target = std::clamp(ballY - lead, 0, top);
  const i16 speed = options_.scrollSpeed == ScrollSpeed::Hard ? 20 : options_.scrollSpeed == ScrollSpeed::Medium ? 11 : 9;
  i16 delta = static_cast<i16>(target - (camera_.raw >> 4));
  camera_.raw = static_cast<i16>(camera_.raw + ((delta * speed) >> 2));
  delta = static_cast<i16>(target - (camera_.raw >> 4));
  if (delta <= -lead) camera_.raw = static_cast<i16>(camera_.raw + ((delta + lead) << 4));
  else if (delta >= lead + 40) camera_.raw = static_cast<i16>(camera_.raw + ((delta - lead - 40) << 4));
  camera_.pos = static_cast<u16>(std::max(camera_.raw >> 4, 0));
}

/// What the display says: the question, the pause's words in turn, what was said, the name being typed,
/// the tilt, or what the rules have on it.
void DreamsGame::composeLine() {
  std::string text;
  if (paused_) {
    if (asking_) {
      const PadNames& n = padNames(buttons());
      text = buttons() == PadStyle::Keys ? std::string("REALLY QUIT? Y OR N") : "REALLY QUIT? " + std::string(n.south) + " OR " + std::string(n.east);
    } else if (saidFrames_ > 0) {
      text = said_;
    } else if (menuShown) {  // (the menu says what the buttons do: the display only the state)
      text = "GAME PAUSED";
    } else {
      const int phase = pauseFrames_ % 360;
      text = phase < 120 ? "GAME PAUSED" : phase < 240 ? (buttons() != PadStyle::Keys ? std::string(padNames(buttons()).start) + " UNPAUSES" : std::string("P TO UNPAUSE")) : padOptions(buttons());
    }
  } else if (saidFrames_ > 0) {
    text = said_;
  } else if (mode_ == Mode::Name) {
    nameLine();
    text = std::string(line_.begin(), line_.end());
  } else if (mode_ == Mode::Game && tilted_ && phase_ != Phase::Intro && !lost_) {
    text = "        TILT";
  } else {
    for (const u8 c : rules_->line()) {
      if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) text += static_cast<char>(c);
      else text += c == '<' ? '\\' : c == '>' ? ']' : c == '.' || c == ':' || c == '!' || c == '?' || c == '/' || c == '-' || c == '*' ? static_cast<char>(c) : ' ';  // (the engine's brackets)
    }
  }
  text.resize(line_.size(), ' ');
  std::copy(text.begin(), text.end(), line_.begin());
}

void DreamsGame::nameLine() {
  std::string text = "PLAYER " + std::to_string(entry_.player + 1) + "  NAME: ";
  for (int i = 0; i < 3; ++i) {
    char c = static_cast<char>(entry_.letters[static_cast<std::size_t>(i)]);
    if (i == entry_.at && offeredLetter != 0) c = static_cast<char>(offeredLetter);
    else if (i == entry_.at && (frames_ / 20) % 2 == 0) c = '_';
    text += c;
  }
  text.resize(line_.size(), ' ');
  std::copy(text.begin(), text.end(), line_.begin());
}

void DreamsGame::draw(u8* frame, Rgb* colours, HdFrame* hd) const {
  const dreams::PdMemory& m = *memory_;
  DreamsScreen::Scene scene;
  const auto place = [&](u16 at) { return static_cast<i32>(m.w(at) | (static_cast<u32>(m.b(static_cast<u16>(at + 2))) << 16)) << 8 >> 8; };
  scene.ball = ballShown();
  scene.ballX = (place(kBallX) >> 10) - kMiddle;
  scene.ballY = (place(kBallY) >> 10) - kMiddle;
  scene.onRamps = ballOnRamps();
  scene.leftBat = m.b(kLeftPicture) >> 2;
  scene.rightBat = m.b(kRightPicture) >> 2;
  scene.plungerX = static_cast<i16>(m.w(kPlungerX));  // (the sprite pd:7caa, which pd:131e moves)
  scene.plungerY = static_cast<i16>(m.w(kPlungerY));
  std::copy(line_.begin(), line_.end(), scene.line.begin());
  DreamsScreen::View view;
  view.height = screenHeight();
  view.top = viewTop();
  view.lamps = lamps_;
  view.displayTop = dotMatrixTop;
  view.segments = !displaySideways;
  screen_.draw(scene, frame, view);
  if (hd) {
    DreamsScreen::HdScene extra;
    const auto ball = fineBall();
    extra.ballX = ball[0], extra.ballY = ball[1];
    extra.leftRaised = std::min(m.b(kLeftPicture), u8{16}) / 16.0f;
    extra.rightRaised = std::min(m.b(kRightPicture), u8{16}) / 16.0f;
    extra.trail = ballTrail;
    extra.trailSteps.assign(trail_.begin(), trail_.end());
    screen_.drawHd(scene, extra, m, view, *hd);
  }
  screen_.colours(m, colours, lamps_, options_.mono);
  if (exited_) {  // every colour by how bright the table still is
    const int level = std::max(leaving_, 0);
    for (std::size_t i = 0; i < 256; ++i)
      colours[i] = Rgb{static_cast<u8>(colours[i].r * level >> 8), static_cast<u8>(colours[i].g * level >> 8), static_cast<u8>(colours[i].b * level >> 8)};
  }
}

DreamsRecording replay(const DreamsData& data, const DreamsRecording& recording) {
  DreamsGame::Setup setup;
  setup.options.balls = recording.balls;
  setup.options.ballSpeed = recording.ballSpeed;
  setup.options.dreamsRules = recording.rules;
  setup.options.amiga = recording.amiga;
  setup.options.ntsc = recording.ntsc;
  setup.highScores = recording.highScores;
  DreamsGame t(data, setup);
  std::size_t next = 0;
  for (u32 f = 0; f < recording.frames && !t.left(); ++f) {
    for (; next < recording.events.size() && recording.events[next].frame == f; ++next)
      t.key(recording.events[next].key(), recording.events[next].down());
    t.frame();
  }
  return t.played();
}

}  // namespace encore
