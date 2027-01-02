#pragma once
// One Pinball Dreams game as it was played, from the start of the table to its game over: enough to
// play it again, with no window and no sound, and arrive at the same scores. It is made as
// Fantasies' recordings are (engine/game/Recording.h): the start and the keys with their frames.
//
// A Dreams table has no seed: what PD.EXE draws at random is its own frame clock, which follows from
// the frames and so from when the keys came. And the music never decides what the game does, so
// none is recorded. The pause menu's options (scrolling, music, size of screen) change what is seen
// and heard only, and are left out.
#include <optional>
#include <string>
#include <vector>

#include "engine/game/Recording.h"

namespace encore {

struct DreamsRecording {
  static constexpr const char* kTableCodes[8] = {"IGNITION", "STEELWHL", "BEATBOX", "NIGHTMAR", "NEPTUNE", "SAFARI", "REVENGE", "STALLTRN"};
  /// Raised whenever a recording would no longer play back the same.
  static constexpr u16 kFormat = 1;

  int table = 0;  ///< 0 to 3, Pinball Dreams'; 4 to 7, Pinball Dreams 2's (Neptune, Safari, Revenge of the Robot Warriors, Stall Turn)
  /// What changes how it plays: the balls, the ball's speed, which release's rules (0: the files'
  /// own, 1: 1993's, 2: Deluxe's) and the physics.
  u8 balls = 5, ballSpeed = 1, rules = 0;
  bool amiga = false, ntsc = false;
  HighScores highScores{};  ///< the table's, which decide whether a game ends asking for a name
  /// With the anthology's long list of best scores on, the score a game must beat for a name to be asked after the four
  /// (game/ScoreList.h); none when it is off, and the game is PD.EXE's own. A recording that has one ends with it.
  std::optional<Bcd> longFloor;
  u32 frames = 0;
  std::vector<Recording::Event> events;  ///< keys only
  std::vector<Recording::Game> games;    ///< the one game, once it is over

  Bytes save() const;
  static std::optional<DreamsRecording> load(ByteView data);
  /// DREAMS-<table>-<initials>-<score>-<when>.RPL, as DREAMS-STEELWHL-RDX-1234560-20261230-1015.RPL.
  std::string fileName(const std::string& when) const;
};

}  // namespace encore
