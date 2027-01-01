#pragma once
// Pinball Illusions with no machine: the program's memory as the original's start-up leaves it, our own routines (Routines.h) for what it runs, and
// the few things its interrupts did (the retrace's frame flag and scroll, the timer's count, the keyboard's tables) done here.
//
// It starts from a snapshot (tools/oracle's ENCORE_SNAPSHOT): the memory, the segments and the card of the machine at the first frame of a table.
// A routine the original has that is not ours yet is a mistake here (the machine would run it); `missing()` names the ones asked for.
#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <vector>

#include "../Values.h"
#include "Routines.h"
#include "Space.h"
#include "VgaPicture.h"
#include "../../../tools/oracle/Vga.h"

namespace encore::illusions {

/// A sound the game asks for (9f2c): the sample's place in the memory, its length and how it is to be played.
struct SoundRequest {
  u32 record = 0;  ///< the request's record in the memory
  u32 data = 0;    ///< the sample (+0x16)
  u32 length = 0;  ///< its length (+8)
  u8 volume = 0, pan = 0;  ///< (+6, +4)
  u8 kind = 0;             ///< 0: a sample played (9f2c); 1: the other request (9f88), its two numbers in `data` (+0x14 low, +0x12 high)
};

class IllusionsEngine {
 public:
  explicit IllusionsEngine(const std::filesystem::path& snapshot);
  explicit IllusionsEngine(const std::vector<u8>& snapshot);

  /// A key as the keyboard sends it: the scancode, with bit 7 set for a key going up, the grey keys after 0xe0.
  void key(u8 scancode);
  /// One video frame (70 a second): the retrace's work, the timer's ticks, and one call of the routine of the game's state.
  void frame();
  VgaPicture picture() const { return vgaPicture(vga_); }
  VgaIndexed indexed() const { return vgaIndexed(vga_); }
  /// The card's palette: six bits of red, green and blue for each of the 256 colours.
  const std::array<u8, 768>& palette() const { return vga_.dac; }
  u64 frames() const { return frames_; }
  /// The game has ended (the table's state machine left play): the shell takes over.
  bool over() const { return over_; }
  Space& space() { return space_; }
  const Space& space() const { return space_; }
  /// The routines of the original that were asked for and are not ours (entry -> calls).
  const std::map<u32, u64>& missing() const { return missing_; }
  std::function<void(const SoundRequest&)> onSound;

 private:
  void connect();
  void host(u32 entry, Regs& regs);
  std::vector<u8> mem_;
  std::vector<u32> bases_;
  oracle::Vga vga_;
  Space space_;
  u64 frames_ = 0;
  bool over_ = false;
  double timerDue_ = 0;
  std::map<u32, u64> missing_;
};

}  // namespace encore::illusions
