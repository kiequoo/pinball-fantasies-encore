#pragma once
// A Pinball Illusions table as the app plays it: the engine of src/engine/illusions (our own routines over the program's memory) behind the same
// interface as the other tables, so that the app's window, pause menu, options and sound card serve it too. The picture is the card's own, the
// display included (it is part of the original's picture), 336 across; the sound is the effects' mixer.
#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>

#include "engine/game/PlayableTable.h"
#include "engine/illusions/IllusionsEngine.h"
#include "engine/illusions/SoundMixer.h"

namespace encore {

class IllusionsGame final : public PlayableTable {
 public:
  struct Setup {
    Options options;
    HighScores highScores{};
    std::vector<u8> music;  ///< the table's MUSIC.MOD (none: no music)
  };
  /// `snapshot`: what the original's start-up leaves of the table (illusionsSnapshot).
  IllusionsGame(const std::vector<u8>& snapshot, const Setup& setup);

  void key(Key key, bool down) override;
  void frame() override;
  void playBack(const Recording*) override {}

  bool waiting() const override { return false; }
  bool startsGame(Key) const override { return false; }
  bool paused() const override { return paused_; }
  bool left() const override { return left_; }
  bool askingQuit() const override { return paused_ && asking_; }
  bool askingName() const override { return false; }

  BoardGame boardGame() const override { return {}; }
  u8 litDot() const override { return 0; }
  u8 unlitDot() const override { return 0; }

  Options options() const override { return options_; }
  bool optionsChanged() override { return false; }
  HighScores highScores() const override { return best_; }
  bool highScoresChanged() override { return false; }
  Recording::Carry carryOver() const override { return {}; }
  const Recording& recording() const override { return recording_; }
  Feel takeFeel() override { return std::exchange(feel_, {}); }
  PadStyle buttons() const override { return chosenStyle(padText, options_.buttonNames); }

  int screenHeight() const override { return height_; }
  int viewRows() const override { return height_; }
  bool dotGridDisplay() const override { return false; }
  int screenWidth() const override { return width_; }
  int displayRows() const override { return 0; }
  void draw(u8* frame, Rgb* colours, HdFrame* hd) const override;
  std::vector<Cutout> flipperPictures() const override;
  std::vector<bool> flipperIsLeft() const override { return {true, false}; }
  Cutout ballPicture() const override;
  void say(std::string_view) override {}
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
  Recording recording_;
  MusicDriver music_;
  Feel feel_;
  bool hasMusic_ = false;
  bool paused_ = false, asking_ = false, left_ = false;
  int width_ = 336, height_ = 350;
  double due_ = 0;
  // the mixed samples waiting for the sound card (16129 a second, mono), and where the next is read
  std::mutex lock_;  // (the sound card's thread reads what the frames mix)
  std::vector<float> pending_;
  std::size_t read_ = 0;
  double readFraction_ = 0;
};

}  // namespace encore
