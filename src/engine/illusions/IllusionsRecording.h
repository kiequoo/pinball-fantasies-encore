#pragma once
// One Pinball Illusions game as it was played, from the table's start screen to its game over: the keys with their frames, and what the table's
// start held that the player can change (the balls, the best scores). With the table's own start-up (the same every time) that is enough to play
// it again, with no window and no sound, and arrive at the same score. The pause menu's options change what is seen and heard only, and are left out.
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "engine/game/Recording.h"

namespace encore {

struct IllusionsRecording {
  /// Raised whenever a recording would no longer play back the same.
  static constexpr u16 kFormat = 4;  // (4: a game is begun at the table's start screen by the recorded keys, the players' number among them)

  int table = 0;  ///< 0 to 3
  u8 balls = 3, players = 1;  ///< the players the game had at its end
  bool amiga = false, ntsc = false;  ///< the Amiga's step rate: fifty or sixty frames a second, not seventy
  std::array<u8, 40> scores{};  ///< the table's best scores as the game began (four records of ten bytes)
  u32 frames = 0;               ///< the frames to its end (the app's, a paused one too)
  u64 score = 0;                ///< the first player's score at the end
  std::vector<Recording::Event> events;  ///< keys only

  Bytes save() const;
  static std::optional<IllusionsRecording> load(ByteView data);
  /// ILLUSIONS-<table>-<score>-<when>.RPL, as ILLUSIONS-BABEWATCH-1234560-20261230-1015.RPL.
  std::string fileName(const std::string& when) const;
};

}  // namespace encore
