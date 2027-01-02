#pragma once
// A table as the game plays it: the table's program written again (engine/table), the sound
// driver it talks to (engine/audio) and the picture of it (engine/view), put together and
// given keys. Everything that happens on it follows from how it was set up and from the keys
// it was given at each frame, so a game played on it can be played again (Recording.h).
//
// It also does what this version adds to a table: the options changed while the game is
// paused, the steeper angle, the whole table on one screen, the lamps all lit or all out to
// look at the artwork.
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gfx/DotBoard.h"
#include "core/Keys.h"
#include "engine/Values.h"
#include "engine/audio/MusicDriver.h"
#include "engine/game/PlayableTable.h"
#include "engine/game/Recording.h"
#include "engine/game/ChangeWatch.h"
#include "engine/game/LeaveFade.h"
#include "engine/game/PauseOptions.h"
#include "engine/game/TableMusic.h"
#include "engine/game/ViewCamera.h"
#include "engine/table/Engine.h"
#include "engine/view/TableScreen.h"
#include "game/Config.h"

namespace encore {


class TableGame : public PlayableTable {
 public:
  struct Setup {
    Options options;
    HighScores highScores{};
    std::optional<Bcd> longFloor;  ///< see Recording::longFloor
    /// What the table's chance is begun from (Engine::seedChance).
    u64 seed = 0;
    Recording::Carry carry;
    bool picture = true;  ///< false for a table nobody will look at
    /// A game is not ended by one Escape, as the original's is: Escape asks first, as in the other games (N goes on, Y gives the game up). For play: a recording
    /// played back has the keys it was made with.
    bool askFirst = false;
  };

  /// `prg` and `module` are the bytes of TABLEn.PRG and TABLEn.MOD; `table` 0 to 3.
  TableGame(ByteView prg, ByteView module, int table, const Setup& setup);
  ~TableGame();

  int table() const { return engine_->table(); }
  void key(Key key, bool down) override;
  /// One frame of the game: a sixtieth of a second of it.
  void frame() override;
  /// The music is taken from this recording, frame by frame, and not from the sound card's
  /// playing of it: for a game played again. None: the card's again.
  void playBack(const Recording* recording) override { playback_ = recording; }
  u32 frames() const { return frames_; }

  /// No game is being played: the table waits for one.
  bool waiting() const override { return engine_->B(at::attract) == kSet; }
  /// Whether this key, pressed now, would start a game.
  bool startsGame(Key key) const override;
  bool paused() const override { return engine_->isPaused(); }
  /// The table was left: back to the menu.
  bool left() const override { return (engine_->exited() && leaving_.done()) || !failure_.empty(); }
  /// What went wrong, if the table stopped because something did.
  const std::string& failure() const { return failure_; }
  int players() const { return engine_->B(at::players); }
  int player() const { return engine_->B(at::player); }
  int ball() const { return engine_->B(at::ball); }
  Bcd score(int player) const;
  /// What the dot board beside the table says (gfx/DotBoard.h), and its two colours.
  BoardGame boardGame() const override;
  u8 litDot() const override { return engine_->litDot(); }
  u8 unlitDot() const override { return engine_->unlitDot(); }

  /// How the game this table recorded was really played, as the engine had it from its first
  /// frame to its last, whatever the recording's header says: whether a cheat was on (a word
  /// typed before the start), and the gentlest angle it was played at (the angle can be changed
  /// while paused). Until a game has started, no cheat and no angle (-1).
  bool playedWithCheats() const override { return cheats_; }
  std::vector<Recording::Game> takeFinishedGames() override {
    std::vector<Recording::Game> done(recording_.games.begin() + static_cast<std::ptrdiff_t>(taken_), recording_.games.end());
    taken_ = recording_.games.size();
    return done;
  }
  int gentlestAngle() const { return gentlest_; }

  /// The options as they now are, the ones changed while paused among them.
  Options options() const override;
  HighScores highScores() const override;
  /// True once after each change, for whoever keeps them.
  bool optionsChanged() override;
  bool highScoresChanged() override;
  /// What a game started from this table takes over from it.
  Recording::Carry carryOver() const override;

  /// Everything since this table was made: for playing it again.
  const Recording& recording() const override { return recording_; }
  /// The first player, asked after typing initials for a best score, wants the game sent.
  /// Initials are being typed for a best score.
  bool askingName() const override;
  /// What has happened on the table since this was last asked (Engine::takeFeel).
  Feel takeFeel() override { return engine_->takeFeel(); }
  /// The table is asking whether it is to be left.
  bool askingQuit() const override;
  /// A letter offered for the next initial, shown where it will go (a controller's way of
  /// typing); 0 for none. Only what is drawn: the game is given the letter when it is chosen.
  /// The display's prompts name a controller's buttons rather than keys (only what is drawn).
  /// The names those prompts use: padText, or the player's own choice.
  PadStyle buttons() const override { return chosenStyle(padText, options_.buttonNames); }

  /// The screen: 320 across and this many rows, each dot one of 256 colours.
  int screenHeight() const override;
  /// The whole table on the screen at once, which then never scrolls (Full and Tall).
  bool wholeTable() const { return ViewCamera::wholeTable(options_); }
  /// The rows of the table on it: how many, and the first.
  int viewRows() const override;
  int viewTop() const;
  /// `hd`: also what the pictures drawn again at high resolution need (gfx/HdLayer.h).
  void draw(u8* frame, Rgb* colours, HdFrame* hd = nullptr) const override;
  std::vector<Cutout> flipperPictures() const override { return screen_ ? screen_->flipperPictures(*engine_) : std::vector<Cutout>{}; }
  std::vector<bool> flipperIsLeft() const override { return screen_ ? screen_->flipperIsLeft(*engine_) : std::vector<bool>{}; }
  Cutout ballPicture() const override { return screen_ ? screen_->ballPicture(*engine_) : Cutout{}; }
  /// The display stood beside the table (the viewer's too): a scrolling screen then
  /// shows that many more rows of the table, its display still in the frame's last rows.
  /// Says something on the display, as the pause's options do when one is changed.
  void say(std::string_view text) override;
  /// The lamps as the game has them (0), all lit (1) or all out (2): for looking at the artwork.
  void showLamps(int how) { lamps_ = how; }
  int lamps() const override { return lamps_; }
  /// A controller's pause menu is open over the table (only what the display says).

  /// The next of the sound, for the sound card (48000 a second, left and right), which moves
  /// the music on by asking; from its thread.
  void sound(float* out, int frames) override;
  /// With no sound card, a frame's worth of the music is played to nobody instead.
  void noSound() override { music_.pass(1.0 / 60); }
  /// The moment the next frame belongs to, in seconds of the steady clock: its sounds are
  /// heard a fixed time after it (MusicDriver::stampTime).
  void stampSound(double seconds) override { music_.stampTime(seconds); }

  Engine& engine() { return *engine_; }
  /// The music as the table sees it (TableMusic::view).
  u32 musicView() const { return link_->view(); }
  MusicDriver& music() override { return music_; }

 private:
  struct Sight {
    bool waiting;
    int ballY;
    u16 follow, shown;  ///< the row the table says to follow instead of the ball (ds:3385), and where its own screen is (ds:2f02)
  };
  Sight look() const;
  void aim(const Sight& s);
  void follow(const Sight& s);
  void pausedKey(Key key);
  void note();
  void syncMusic();

  Options options_;
  MusicDriver music_;
  std::unique_ptr<Engine> engine_;
  std::unique_ptr<TableMusic> link_;  ///< what the table knows of its music
  const Recording* playback_ = nullptr;
  std::size_t playbackAt_ = 0;
  std::unique_ptr<TableScreen> screen_;
  u32 frames_ = 0;
  bool playing_ = false;
  bool cheats_ = false;  ///< playedWithCheats()
  std::size_t taken_ = 0;  ///< the games of the recording that takeFinishedGames has given
  std::optional<Bcd> longFloor_;  ///< Setup::longFloor, which a game played with cheats ignores
  int gentlest_ = -1;    ///< gentlestAngle()
  HighScores bestAtStart_{};
  Recording recording_;
  std::string failure_;
  // what this version adds
  ChangeWatch watch_;         ///< the options and best scores, as last told to whoever keeps them
  LeaveFade leaving_;  ///< the table being left
  int lamps_ = 0;             ///< 0 as the game has them, 1 all lit, 2 all out
  /// Where the screen looks (ViewCamera.h; the table's own, cs:4018, is for its one size and is left to the rules).
  ViewCamera camera_;
  int cameraTop() const { return ViewCamera::top(TableData::kHeight, viewRows()); }  ///< the last row it can start at
  int pauseFrames_ = 0;       ///< how long the pause's display has shown what it shows
  bool wasPaused_ = false;
  bool up_ = false, down_ = false;
  bool askFirst_ = false;
  /// Keys this version gives the table for the player's own (the question before a game is given up), each pressed and let go a few frames on from the last:
  /// the table reads the keys once a frame.
  struct Injected { u32 frame; Key key; bool down; };
  std::vector<Injected> injected_;
  void inject(std::initializer_list<Key> keys);
  void pass(Key key, bool down);
  std::array<std::array<u8, TableScreen::kDisplayRows * 0x54>, 4> display_{};  ///< the display as the frame began
  u16 saidBefore_ = kNone;   ///< where the table said to look a frame ago, if it did
};

}  // namespace encore
