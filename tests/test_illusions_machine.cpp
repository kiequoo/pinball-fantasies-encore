// Pinball Illusions' original program on the machine of tools/oracle: past the intro and the credits to the first table, then a game
// started with F1 and the ball plunged. Needs the game's folder (ENCORE_ILLUSIONS, holding ILLUSION.EXE); skipped without it. About 40 s.
#include <cstdlib>
#include <set>

#include "IllusionsMachine.h"
#include "Test.h"

namespace {
int colours(const oracle32::IllusionsMachine::Picture& p) {
  std::set<unsigned> seen;
  for (std::size_t i = 0; i + 2 < p.rgb.size(); i += 3) seen.insert(static_cast<unsigned>(p.rgb[i]) << 16 | static_cast<unsigned>(p.rgb[i + 1]) << 8 | p.rgb[i + 2]);
  return static_cast<int>(seen.size());
}
}  // namespace

TEST(illusions_machine_plays_the_first_table) {
  const char* dir = std::getenv("ENCORE_ILLUSIONS");
  if (!dir) return;
  oracle32::IllusionsMachine machine(dir, {});
  machine.load();
  machine.key(200, 0x01);   // Esc: past the first screen
  machine.key(230, 0x81);
  machine.key(900, 0x39);   // Space: past the credits
  machine.key(908, 0xb9);
  machine.key(1150, 0x39);  // (and again, for the credits' next part)
  machine.key(1158, 0xb9);
  machine.key(1500, 0x3b);  // F1 begins play
  machine.key(1560, 0xbb);
  machine.key(1900, 0x1c);  // Enter plunges the ball
  machine.key(1960, 0x9c);
  machine.runToFrame(1450);
  const auto attract = machine.picture();
  CHECK(!machine.cpu.halted);
  CHECK_EQ(attract.width, 336);  // 84 characters of four pixels
  CHECK_EQ(attract.height, 350);      // the table's mode: the playfield and the dot matrix below it
  CHECK(colours(attract) > 30);      // a drawn playfield, not a black or a noise screen
  machine.runToFrame(2300);
  const auto playing = machine.picture();
  CHECK(!machine.cpu.halted);
  CHECK(attract.rgb != playing.rgb);  // the game has moved on: a game is on, with a ball
  CHECK(colours(playing) > 30);
}
