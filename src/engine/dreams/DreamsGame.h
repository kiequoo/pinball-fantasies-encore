#pragma once
// A Pinball Dreams table played on its own: the game's flow written from PD.EXE (docs/dreams-flow.md)
// over its rules (PdRules) and its ball (PdPhysics), with nothing of Pinball Fantasies. The flow is
// what PD.EXE's main loop does between and around the frames of play: a game started for some
// players, a ball served and waited for in the plunger's lane, a ball lost and its bonus counted,
// the next ball or player, the game over and the best scores, the tilt, the pause and the question
// whether to leave.
//
// PD.EXE does these in loops of its own that wait for the picture; here each is a short script of
// steps with waits, counted in PD.EXE's own frames (seventy a second, the Amiga's fifty), which
// run as the frames of this game go by (sixty a second).
#include <array>
#include <deque>
#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "engine/dreams/DreamsData.h"
#include "engine/dreams/BallFlow.h"
#include "engine/dreams/BonusCount.h"
#include "engine/dreams/DreamsRecording.h"
#include "engine/dreams/DreamsScreen.h"
#include "engine/dreams/FlowState.h"
#include "engine/dreams/GameOver.h"
#include "engine/dreams/NameEntry.h"
#include "engine/dreams/WaitScript.h"
#include "engine/game/ChangeWatch.h"
#include "engine/game/LeaveFade.h"
#include "engine/game/PauseOptions.h"
#include "engine/game/PlayableTable.h"
#include "engine/game/ViewCamera.h"

namespace encore {

class DreamsGame final : public PlayableTable {
 public:
  struct Setup {
    Options options;
    HighScores highScores{};
    std::optional<Bcd> longFloor;  ///< see DreamsRecording::longFloor
  };
  /// `data` must outlive the game.
  DreamsGame(const DreamsData& data, const Setup& setup);
  ~DreamsGame() override;

  void key(Key key, bool down) override;
  void frame() override;
  void playBack(const Recording*) override {}

  bool waiting() const override { return flow_.mode == Mode::Attract; }
  /// (A game of its own is started inside it: the app need not make a new table for each.)
  bool startsGame(Key) const override { return false; }
  bool paused() const override { return paused_; }
  bool left() const override { return exited_ && leaving_.done(); }
  bool askingQuit() const override { return paused_ && asking_; }
  bool askingName() const override { return flow_.mode == Mode::Name; }

  BoardGame boardGame() const override;
  std::vector<Recording::Game> takeFinishedGames() override { return std::exchange(finished_, {}); }
  /// (a game played at another pace is played with a cheat, and is in no list)
  bool playedWithCheats() const override { return options_.ballSpeed != 1; }
  void setLongFloor(const std::optional<Bcd>& floor) override { longFloor_ = options_.ballSpeed != 1 ? std::nullopt : floor; }
  u8 litDot() const override { return screen_.litDot(); }
  u8 unlitDot() const override { return screen_.unlitDot(); }

  Options options() const override;
  bool optionsChanged() override { return watch_.optionsChanged(); }
  HighScores highScores() const override { return best_; }
  bool highScoresChanged() override { return watch_.scoresChanged(); }
  Recording::Carry carryOver() const override { return {}; }
  const Recording& recording() const override { return recording_; }
  /// The game as it is played, kept for as long as no game is over (then it is the one game).
  const DreamsRecording& played() const { return played_; }
  const DreamsRecording* dreamsRecording() const override { return &played_; }
  Feel takeFeel() override { return std::exchange(feel_, {}); }
  PadStyle buttons() const override { return chosenStyle(padText, options_.buttonNames); }

  int screenHeight() const override;
  bool dotGridDisplay() const override { return displaySideways; }  // (the letters in segments are not on the even dots)
  int viewRows() const override { return screenHeight() - DreamsScreen::kDisplayRows; }
  void draw(u8* frame, Rgb* colours, HdFrame* hd) const override;
  // (the flippers' own redrawn pictures are drawn by the app; without them none are drawn at all)
  std::vector<Cutout> flipperPictures() const override {
    Cutout none;
    none.width = none.height = 1;
    none.rgba.assign(4, 0);
    return {none, none};
  }
  std::vector<bool> flipperIsLeft() const override { return {true, false}; }
  Cutout ballPicture() const override { return screen_.ballPicture(); }
  void say(std::string_view text) override;
  int lamps() const override { return lamps_; }
  void showLamps(int how) { lamps_ = how; }

  void sound(float* out, int frames) override;
  void noSound() override { music_.pass(1.0 / 60); }
  void stampSound(double seconds) override { music_.stampTime(seconds); }
  MusicDriver& music() override { return music_; }

  /// What the game has: for the tests.
  // For the referee (tools/oracle/dreams.cpp), which sets PD.EXE's own flow beside this one, a frame of it at a time.
  enum class Probe { Attract, Intro, Lane, Play, Lost, Over, Name };
  Probe probe() const;
  void probeStart(int players) { startGame(players); }
  /// The referee runs the game a frame of PD.EXE's at a time (probeFrame), where each state ends where the next
  /// begins; the game is told so before it starts (a game played to its end by probePlay is told so by that).
  void probeOn() { probing_ = true; }
  /// PD.EXE's frames the game has run, in whatever way, since it was made.
  u64 pdFrames() const { return pdFrames_; }
  /// The keys' bytes as the next frame will read them (what a frame's own start does), for the referee to hand on.
  void probeKeys() { giveKeys(); }
  /// The ball out of the lane, as it is in play (the script of the serve is dropped).
  void probePlay(int player, int ballNumber, bool tilted);
  /// One of PD.EXE's frames: the ball's three steps and the flow's own.
  void probeFrame(const std::function<void()>& afterStep = {});  ///< `afterStep` is told after each of the ball's steps (the referee, to find which parted)
  /// The game over's own state, after the ball lost's: names, then each player's score in turn.
  void probeOver() { over_.probeOver(); }
  /// Every wait the script is given, in order (an `until` as -1).
  void probeLog(std::vector<int>* waits) { script_.logTo(waits); }
  const dreams::PdPhysics& probeBall() const { return *ball_; }
  /// Whether the ball is on the screen now.
  bool ballDrawn() const { return ballShown(); }
  /// The ball is up on the ramps (drawn above what stands over the table).
  bool ballOnRamps() const;
  /// The ball's corner to a fraction of a dot, as the redrawn picture has it.
  std::array<float, 2> fineBall() const;

  int players() const { return flow_.players; }
  int player() const { return flow_.player; }
  int ball() const { return flow_.ballNumber; }
  Bcd score(int player) const;
  /// The twenty letters on the display now.
  std::string display() const { return std::string(line_.begin(), line_.end()); }
  /// PD.EXE's data, for the tests and the referee.
  const dreams::PdRules& rules() const { return *rules_; }
  const dreams::PdMemory& memory() const { return *memory_; }
  /// (a test sets what a game would have reached)
  dreams::PdMemory& memory() { return *memory_; }

 private:
  using Mode = FlowState::Mode;
  using Phase = FlowState::Phase;

  /// The music: where the module goes, asked by the sound card's thread (MusicDriver) and told by the game's.
  class Tune;

  void after(int frames, std::function<void()> run) { script_.after(frames, std::move(run)); }
  void until(std::function<bool()> run) { script_.until(std::move(run)); }
  bool attractReady_ = false;
  bool probing_ = false;  ///< the referee is running the flow: a frame ends where PD.EXE's state ends
  void newMachine();
  void putBest();  ///< the best scores into the program's table and the texts that show them (pd:0e45)
  bool wholeTable() const { return ViewCamera::wholeTable(options_); }
  int viewTop() const;
  void pause(bool on);
  void escape();

  // the 60 Hz frame, and PD.EXE's
  void advance();
  void pdFrame();
  void rollBall(bool plunger = true);
  /// A game chosen in the attract mode (pd:01d1, Deluxe's pd:00eb): its message, a wait, the screen scrolling to the table's
  /// start and then four frames, before the game is begun (pd:0d26, pd:0fe0).
  void chooseGame(int players);
  void chooseFrame();
  void ruleFrame();
  void seeDrain();
  void giveKeys();
  void camera();
  void aim();
  void follow(int ballY);
  int cameraTop() const { return ViewCamera::top(DreamsScreen::kRows, viewRows()); }
  int lift() const;
  bool ballShown() const;
  bool stepping() const;

  // the game
  void startGame(int players);
  void serveMessage();
  void showPlayerScore(int player);
  void finish();
  void endGame();
  void leave();
  void giveUp();

  // names

  // sound
  void playRequests();
  void jingle(u8 number);
  void effect(u8 number);
  void tune(u8 place, u8 repeats, u8 next);
  u8 quietPlace() const { return data_.sounds().jingles[6]; }

  // the display
  void composeLine();
  void pausedKey(Key key);

  const DreamsData& data_;
  const int table_;
  Options options_;
  DreamsScreen screen_;
  MusicDriver music_;
  std::unique_ptr<Tune> tune_;
  const dreams::PdMemory start_;
  std::unique_ptr<dreams::PdMemory> memory_;
  std::unique_ptr<dreams::PdRules> rules_;
  std::unique_ptr<dreams::PdPhysics> ball_;
  Recording recording_;  // (Fantasies' kind, which a Dreams table has none of)
  DreamsRecording played_;
  void note(Key key, bool down);
  void noteEnd(bool abandoned);
  std::vector<Recording::Game> finished_;  ///< every game that has ended, for takeFinishedGames
  Feel feel_;
  HighScores best_{}, bestAtStart_{};
  std::optional<Bcd> longFloor_;  ///< Setup::longFloor
  ChangeWatch watch_;  ///< the options and best scores, as last told to whoever keeps them

  FlowState flow_;
  WaitScript script_;
  BonusCount bonus_{memory_, rules_, script_};
  GameOver over_{memory_, rules_, script_, flow_, best_, entry_, probing_, longFloor_,
                 {[this](int player) { return score(player); }, [this] { putBest(); },
                  [this](int player, const std::array<u8, 3>& letters) {
                    if (player == 0 && played_.games.empty()) namedBy1_ = letters;
                    if (player >= 0 && player < static_cast<int>(named_.size())) named_[static_cast<std::size_t>(player)] = letters;
                  },
                  [this] { finish(); }}};
  BallFlow ballFlow_{data_, memory_, rules_, ball_, script_, flow_, bonus_, {[this](bool plunger) { rollBall(plunger); }, [this] { over_.begin(); }}};
  bool leftDown_ = false, rightDown_ = false, plungerDown_ = false, nudgeDown_ = false;
  bool up_ = false, down_ = false;
  int owed_ = 0, stepsDone_ = 0, laneFrames_ = 0;
  /// Where the ball's corner was before each of its last steps, for the trail of the redrawn picture.
  std::deque<std::array<float, 2>> trail_;
  bool amiga_ = false, ntsc_ = false;  ///< the Amiga's physics, at an NTSC machine's 60 Hz

  bool paused_ = false, asking_ = false, exited_ = false;
  LeaveFade leaving_;
  int pauseFrames_ = 0;
  bool wasPaused_ = false;
  std::string said_;
  int saidFrames_ = 0;
  int lamps_ = 0;
  std::array<char, DreamsScreen::kLetters> line_{};

  // name entry for a best score
  NameEntry entry_;

  ViewCamera camera_;
  u32 frames_ = 0;
  u64 pdFrames_ = 0;
  bool choosing_ = false, fromAttract_ = false;
  int chosenPlayers_ = 1;
  struct Choose {
    int stage = 0, count = 0;
  } choose_;
  std::array<std::array<u8, 3>, BoardGame::kMaxPlayers> named_{};  ///< each player's initials, if they typed some
  std::array<u8, 3> namedBy1_{};  ///< the first player's initials, if they typed some
  std::array<int, 2> lastBats_{};
};

/// Plays a recording again on the table it was made on, and returns what that recorded: for a faithful
/// recording, the same events, game and scores. `data` is the table's, as it was for the game.
DreamsRecording replay(const DreamsData& data, const DreamsRecording& recording);

}  // namespace encore
