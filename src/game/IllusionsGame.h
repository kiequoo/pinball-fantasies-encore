#pragma once
// A Pinball Illusions table as the app plays it: the engine of src/engine/illusions (our own routines over the program's memory) behind the same
// interface as the other tables, so that the app's window, pause menu, options and sound card serve it too. The picture is the card's own, the
// display included (it is part of the original's picture), 336 across; the sound is the effects' mixer.
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "engine/game/ChangeWatch.h"
#include "engine/game/PauseOptions.h"
#include "engine/game/PlayableTable.h"
#include "engine/game/ViewCamera.h"
#include "engine/illusions/IllusionsEngine.h"
#include "engine/illusions/IllusionsRecording.h"
#include "engine/illusions/LampPictures.h"
#include "engine/illusions/SoundMixer.h"

namespace encore {

class IllusionsGame final : public PlayableTable {
 public:
  struct Setup {
    Options options;
    int table = 0;  ///< 0 to 3
    HighScores highScores{};
    std::vector<u8> music;    ///< the table's MUSIC.MOD (none: no music)
    std::vector<u8> stage;    ///< the table's picture (STAGE.M read by illusions::readStage), for the redrawn pictures: none, none are used
    std::vector<u8> jingles;  ///< its MUSIC2.MOD, the second set of tunes (none: those are not heard)
    std::filesystem::path scoresFile;  ///< where the table's best scores are kept (the game's own list, 40 bytes)
    const IllusionsRecording* again = nullptr;  ///< a game played again: its balls and best scores, none kept
  };
  /// `snapshot`: what the original's start-up leaves of the table (illusionsSnapshot).
  IllusionsGame(const std::vector<u8>& snapshot, const Setup& setup);

  void key(Key key, bool down) override;
  /// The players of the game (the original's own count, world +0xd70).
  int playerCount() const { return const_cast<illusions::IllusionsEngine&>(engine_).space().w(const_cast<illusions::IllusionsEngine&>(engine_).space().d(0x14) + 0xd70); }
  void frame() override;
  void playBack(const Recording*) override {}

  /// At the start screen: the table waits for a game to be asked for (a key of the players' number), as the other games' tables do.
  bool waiting() const override { return engine_.waiting() && !naming_; }
  bool startsGame(Key) const override { return false; }  // (a game is begun inside the table, by the original's own start screen: the app need not make a new one)
  bool paused() const override { return paused_; }
  bool left() const override { return left_; }
  bool askingQuit() const override { return paused_ && asking_; }
  bool askingName() const override { return naming_; }

  BoardGame boardGame() const override;
  u8 litDot() const override;  // (the strip's lit dots' colour, as the picture has it)
  u8 unlitDot() const override { return 0; }  // (the dots of the strip are read as they are; the unlit ones are the palette's first colour)

  Options options() const override { return options_; }
  bool optionsChanged() override { return watch_.optionsChanged(); }
  HighScores highScores() const override { return best_; }
  bool highScoresChanged() override { return false; }
  Recording::Carry carryOver() const override { return {}; }
  const Recording& recording() const override { return recording_; }
  const IllusionsRecording* illusionsRecording() const override { return ended_ && !again_ && !gaveUp_ ? &played_ : nullptr; }
  Feel takeFeel() override { return std::exchange(feel_, {}); }
  PadStyle buttons() const override { return chosenStyle(padText, options_.buttonNames); }

  /// What the display says instead of the table's own (the question, the pause's words, a setting just changed), or nothing.
  std::string line() const;
  const illusions::IllusionsEngine& engine() const { return engine_; }  // (for the tests to look at)
  int screenHeight() const override;  // (the original's window, or with the whole table on the screen (Full, Tall) the stage's rows and the display's)
  int viewRows() const override { return screenHeight() - kDisplayRows; }  // (the table's rows alone: the display's strip is the frame's last rows)
  bool dotGridDisplay() const override { return true; }  // (the strip is a grid of dots on every second pixel, as Pinball Fantasies' is: drawn round like theirs)
  int screenWidth() const override { return width_; }
  int displayRows() const override { return kDisplayRows; }
  int displayGap() const override { return kDisplayGap; }
  void draw(u8* frame, Rgb* colours, HdFrame* hd) const override;
  std::vector<Cutout> flipperPictures() const override;
  /// The flippers the table has (the records of its world that are not kind 3), left ones first as they come, by the side they are on.
  std::vector<bool> flipperIsLeft() const override;
  Cutout ballPicture() const override;
  void say(std::string_view text) override { said_ = std::string(text); saidFrames_ = 120; pauseFrames_ = 0; }
  int lamps() const override { return 0; }

  void sound(float* out, int frames) override;
  void noSound() override { std::lock_guard<std::mutex> g(lock_); pending_.clear(); read_ = 0; }
  void stampSound(double) override {}
  MusicDriver& music() override { return music_; }

 private:
  illusions::IllusionsEngine engine_;
  illusions::SoundMixer mixer_;
  Options options_;
  HighScores best_{};
  ChangeWatch watch_;  ///< the options and best scores, as last told to whoever keeps them
  std::string said_;   ///< what the display says over the table's own: a setting just changed, the pause's words, the question
  int saidFrames_ = 0, pauseFrames_ = 0;
  Recording recording_;
  IllusionsRecording played_;  ///< what is played, for a recording
  u64 kicks_ = 0;
  u32 frames_ = 0;             ///< the app's frames so far, a paused one too (the keys' time)
  bool again_ = false;
  MusicDriver music_, jingles_;  ///< the two modules of a table: the game asks for a place in one of them (set 0: MUSIC.MOD, 1: MUSIC2.MOD)
  // The game's sound driver has one player for both: a request to change the music (9dc7's function 8) goes to the place asked; a request for a jingle
  // (function 10) puts the music by, plays the jingle, and takes the music up again where it was put by when the jingle ends.
  struct Place { int set = -1, tune = 0; };
  Place now_, under_;
  bool jingle_ = false;
  void musicRequest(const illusions::MusicRequest& r);
  void playPlace(Place p);
  void pauseMusic(bool paused);
  void pausedKey(Key key);
  void drawLine(u8* frame, std::string_view text) const;
  void musicTick();
  MusicDriver* driver(int set) { return set == 1 ? &jingles_ : &music_; }
  bool hasSet_[2] = {false, false};
  std::vector<u8> stage_;
  illusions::LampPictures lamps_;  ///< the card's stage with every lamp off and on, and the dots that differ
  std::vector<u8> cover_;  ///< a dot of the stage something on the table covers the ball at (336 by 600)
  int table_ = 0;
  /// The redrawn stage (HdPicture::Illusions1 + table) under every dot of the window that is a dot of the stage: the rest (the flippers, the ball, the lamps) is the original's.
  void drawHd(const std::vector<unsigned char>& index, int rows, HdFrame& hd) const;
  /// The flippers and the ball in high resolution over it: the dots the original drew them in are the stage's, and sprites are put over.
  void drawHdSprites(const std::vector<unsigned char>& index, int top, int rows, HdFrame& hd) const;
  /// The world's flipper records: where they are, their side (the base angle past a quarter turn is a right one) and the picture of their turn.
  struct FlipperNow { int x, y, picture, side; };  ///< side 0 left, 1 right
  std::vector<FlipperNow> flippersNow() const;
  Feel feel_;
  // The best scores: the game's own list in its memory (four records of ten bytes at world +0xcfc: three letters, a zero, the score as a word and a dword),
  // kept in a file; a score that qualifies at the game's end asks for the name here (the original's name entry is not ported).
  void loadScores();
  void saveScores() const;
  void endOfGame();
  void nextName();
  void drawText(u8* frame, int x, int y, std::string_view text, u8 colour) const;
  struct Pending { int player; int place; };
  std::vector<Pending> pending_names_;
  std::filesystem::path scoresFile_;
  std::string typed_;
  bool naming_ = false, ended_ = false, gaveUp_ = false;
  void giveUp();
  void send(unsigned code, bool down);
  std::vector<unsigned> seen_, late_;  ///< the keys pressed since the game's last frame, and the releases waiting for one
  bool hasMusic_ = false;
  bool paused_ = false, asking_ = false, left_ = false;
  mutable u8 lit_ = 0;
  int width_ = 336, height_ = 350;
  bool wholeTable() const { return ViewCamera::wholeTable(options_); }
  int viewTop() const;
  std::vector<unsigned char> wholePicture(const std::vector<unsigned char>& window) const;
  static constexpr int kHighExtraRows = 110;  ///< High shows this many rows more than the original's window, as the other games' High does (350 lines against 240)
  static constexpr int kStageBase = 64;  ///< the rows of the card's memory above the stage's first
  static constexpr int kDisplayRows = 32, kDisplayGap = 4;  ///< the original's dot display: the picture's last 32 rows, its dots from the fifth, one in two
  double due_ = 0;
  double hz_ = 70.0;  ///< the table's frames a second
  // the mixed samples waiting for the sound card (16129 a second, mono), and where the next is read
  std::mutex lock_;  // (the sound card's thread reads what the frames mix)
  std::vector<float> pending_;
  std::size_t read_ = 0;
  double readFraction_ = 0;
};

}  // namespace encore
