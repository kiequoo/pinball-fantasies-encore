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

#include "engine/dreams/DreamsData.h"
#include "engine/dreams/DreamsRecording.h"
#include "engine/dreams/DreamsScreen.h"
#include "engine/game/PlayableTable.h"

namespace encore {

class DreamsGame final : public PlayableTable {
 public:
  struct Setup {
    Options options;
    HighScores highScores{};
  };
  /// `data` must outlive the game.
  DreamsGame(const DreamsData& data, const Setup& setup);
  ~DreamsGame() override;

  void key(Key key, bool down) override;
  void frame() override;
  void playBack(const Recording*) override {}

  bool waiting() const override { return mode_ == Mode::Attract; }
  /// (A game of its own is started inside it: the app need not make a new table for each.)
  bool startsGame(Key) const override { return false; }
  bool paused() const override { return paused_; }
  bool left() const override { return exited_ && leaving_ <= 0; }
  bool askingQuit() const override { return paused_ && asking_; }
  bool askingName() const override { return mode_ == Mode::Name; }

  BoardGame boardGame() const override;
  u8 litDot() const override { return screen_.litDot(); }
  u8 unlitDot() const override { return screen_.unlitDot(); }

  Options options() const override;
  bool optionsChanged() override { return std::exchange(optionsChanged_, false); }
  HighScores highScores() const override { return best_; }
  bool highScoresChanged() override { return std::exchange(scoresChanged_, false); }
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
  void probeOver();
  /// Every wait the script is given, in order (an `until` as -1).
  void probeLog(std::vector<int>* waits) { waitLog_ = waits; }
  const dreams::PdPhysics& probeBall() const { return *ball_; }
  /// Whether the ball is on the screen now.
  bool ballDrawn() const { return ballShown(); }
  /// The ball is up on the ramps (drawn above what stands over the table).
  bool ballOnRamps() const;
  /// The ball's corner to a fraction of a dot, as the redrawn picture has it.
  std::array<float, 2> fineBall() const;

  int players() const { return players_; }
  int player() const { return player_; }
  int ball() const { return ballNumber_; }
  Bcd score(int player) const;
  /// The twenty letters on the display now.
  std::string display() const { return std::string(line_.begin(), line_.end()); }
  /// PD.EXE's data, for the tests and the referee.
  const dreams::PdRules& rules() const { return *rules_; }
  const dreams::PdMemory& memory() const { return *memory_; }
  /// (a test sets what a game would have reached)
  dreams::PdMemory& memory() { return *memory_; }

 private:
  static constexpr int kRolls = 17;  ///< the ball's frames after it is lost, before it is counted (pd:1639 and Deluxe's pd:15f4 call the ball's frame 17 times)
  enum class Mode { Attract, Game, Over, Name };
  enum class Phase { Intro, Lane, Play, Lost };

  /// The music: where the module goes, asked by the sound card's thread (MusicDriver) and told by the game's.
  class Tune;

  struct Step {
    int wait = 0;                 ///< PD frames before it runs
    std::function<bool()> run;    ///< true when done; false to be run again next frame
  };
  void after(int frames, std::function<void()> run);
  void until(std::function<bool()> run);
  void runScript();
  std::vector<int>* waitLog_ = nullptr;
  u16 keptBonus_ = 0;       ///< the record whose bonus a held one kept through the first pd:0fe0
  int lead_ = 5;            ///< the frames pd:0fe0 takes: a lamps' frame for each target it stands up
  int introEnd_ = 225;      ///< the intro's frames before the lamps and the message
  int introFrames_ = 1000;  ///< frames of the serve's intro so far (the lamps move in its last 70)
  bool attractReady_ = false;
  bool firstLane_ = false;
  bool overPending_ = false;
  bool probing_ = false;  ///< the referee is running the flow: a frame ends where PD.EXE's state ends
  std::vector<Step>* nested_ = nullptr;  ///< what a step running adds goes in front of what is waiting
  void newMachine();
  void putBest();  ///< the best scores into the program's table and the texts that show them (pd:0e45)
  void startName(int player, int rank);
  void afterBonus();
  void toCount();
  void multiplierStep(int left, u8 digit);
  void overNames(int player);
  void overBegin();
  void overShow(int rounds, int player);
  bool wholeTable() const { return options_.resolution == Resolution::Full || options_.resolution == Resolution::Tall; }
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
  int cameraTop() const { return DreamsScreen::kRows - viewRows(); }
  int cameraLead() const;
  int lift() const;
  bool ballShown() const;
  bool stepping() const;

  // the game
  void startGame(int players);
  void beginBall();
  void serveMessage();
  void startLost();
  void afterLost();
  void bonus();
  void millions();
  void nextBall();
  void gameOver();
  void showPlayerScore(int player);
  void finish();
  void endGame();
  bool lockedBallWaits() const;
  void holdAndRelease();
  void serveAfterLock();
  void leave();

  // names
  bool qualifies(const Bcd& score, int& rank) const;
  void nameKey(Key key);
  void nameLine();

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
  Feel feel_;
  HighScores best_{}, savedBest_{}, bestAtStart_{};
  Options saved_;
  bool optionsChanged_ = false, scoresChanged_ = false;

  Mode mode_ = Mode::Attract;
  Phase phase_ = Phase::Intro;
  std::deque<Step> script_;
  int players_ = 1, player_ = 1, ballNumber_ = 1;
  bool tilted_ = false, lost_ = false, hidden_ = true, held_ = false, releasing_ = false, mayJoin_ = false;
  bool leftDown_ = false, rightDown_ = false, plungerDown_ = false, nudgeDown_ = false;
  bool up_ = false, down_ = false;
  int owed_ = 0, stepsDone_ = 0, lockFrames_ = 0, laneFrames_ = 0, rolled_ = kRolls;
  /// Where the ball's corner was before each of its last steps, for the trail of the redrawn picture.
  std::deque<std::array<float, 2>> trail_;
  bool amiga_ = false, ntsc_ = false;  ///< the Amiga's physics, at an NTSC machine's 60 Hz
  u8 song_ = 0;

  bool paused_ = false, asking_ = false, exited_ = false;
  int leaving_ = 0x100;
  int pauseFrames_ = 0;
  bool wasPaused_ = false;
  std::string said_;
  int saidFrames_ = 0;
  int lamps_ = 0;
  std::array<char, DreamsScreen::kLetters> line_{};

  // name entry for a best score
  struct Entry {
    int player = 0, rank = 0, at = 0;
    std::array<u8, 3> letters{' ', ' ', ' '};
    bool done = false;
  } entry_;

  struct Camera {
    i16 raw = 0;
    u16 pos = 0;
    bool up = true;
  } camera_;
  u32 frames_ = 0;
  u64 pdFrames_ = 0;
  bool choosing_ = false, fromAttract_ = false;
  int chosenPlayers_ = 1;
  struct Choose {
    int stage = 0, count = 0;
  } choose_;
  std::array<u8, 3> namedBy1_{};  ///< the first player's initials, if they typed some
  std::array<int, 2> lastBats_{};
};

/// Plays a recording again on the table it was made on, and returns what that recorded: for a faithful
/// recording, the same events, game and scores. `data` is the table's, as it was for the game.
DreamsRecording replay(const DreamsData& data, const DreamsRecording& recording);

}  // namespace encore
