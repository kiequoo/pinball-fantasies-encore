#pragma once
// A Pinball Dreams table as the player sees it, drawn from PD.EXE's own memory (the rules' and the
// ball's): the playfield's picture, the flippers' pictures, the plunger, the ball (hidden under
// what stands over it on the lower level), and the twenty letters of the display as a dot matrix.
// Nothing of Pinball Fantasies is used.
#include <array>

#include "engine/dreams/DreamsData.h"
#include "gfx/DotBoard.h"

namespace encore {

class DreamsScreen {
 public:
  static constexpr int kWidth = 320;
  static constexpr int kRows = 512;
  static constexpr int kDisplayRows = 33;
  static constexpr int kDisplayGap = 2;  ///< the display's first rows, always black
  static constexpr int kLetters = 20;
  /// How the lamps are shown (View::lamps).
  static constexpr int kLampsAsGame = 0, kLampsLit = 1, kLampsOut = 2;

  explicit DreamsScreen(const DreamsData& data);

  /// What is where, as the game has it this frame.
  struct Scene {
    bool ball = false;     ///< the ball is shown
    bool onRamps = false;  ///< and is above what stands over it on the lower level
    int ballX = 0, ballY = 0;  ///< its corner, in the table's dots
    int leftBat = 0, rightBat = 0;  ///< the pictures of the flippers, 0 at rest to 4 raised
    int plungerPull = 0;           ///< how far the plunger is drawn back, 0 to 32
    std::array<char, kLetters> line{};  ///< the display
  };
  struct View {
    int height = 273;   ///< the screen's rows: the display's 33, and above them the table's
    int top = 0;        ///< the row of the table at the top of the screen
    int lamps = 0;
    bool displayTop = false;  ///< the display's rows above the table's instead of below
  };
  void draw(const Scene& scene, u8* frame, const View& view) const;
  /// The 256 colours: the table's, the lamps' as the rules have them now, and the display's two.
  void colours(const dreams::PdMemory& memory, Rgb* out, int lamps, bool mono) const;
  u8 litDot() const { return lit_; }
  u8 unlitDot() const { return unlit_; }

 private:
  struct Bat {
    int x = 0, y = 0, width = 0, height = 0;
    Bytes pixels;
  };
  const DreamsData& data_;
  Bytes picture_;  ///< the table's 320 by 512 dots
  std::array<std::vector<Bat>, 2> bats_;
  BallSprite ball_;
  Bytes covers_;  ///< per dot: stands over a ball on the lower level
  u8 lit_ = 0, unlit_ = 0, rod_ = 0, knob_ = 0;
  std::array<int, 4> box_{};  ///< the plunger's housing: x, y, width, height
};

}  // namespace encore
