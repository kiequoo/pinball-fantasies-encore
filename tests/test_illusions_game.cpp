// Pinball Illusions as the app plays it (src/game/IllusionsGame): the table's start-up from the original's program (the machine), then our own engine
// plays a whole game with the flippers mashed, to its end, and the best-score entry takes a name. Needs ENCORE_ILLUSIONS (the game's folder); skipped without it.
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "IllusionsMachine.h"
#include "Test.h"
#include "game/IllusionsGame.h"

namespace {
std::vector<encore::u8> startUp(const char* dir, int table) {
  oracle32::IllusionsMachine::Config config;
  config.skipRetraceWaits = true;  // (the start-up takes seconds, not a minute)
  config.soundDriver = "SB20";
  config.table = table;
  oracle32::IllusionsMachine machine(dir, config);
  machine.load();
  machine.snapshotAtEntry(0x2b1dc);
  bool pressed = false;
  unsigned waiting = 0;
  while (!machine.cpu.halted && machine.frame() < 6000) {
    machine.runToFrame(machine.frame() + 1);
    if (machine.frame() == 200) { machine.key(201, 0x01); machine.key(230, 0x81); }
    if (machine.frame() >= 900 && machine.frame() % 250 == 150 && machine.word(0xcbcc) == 0) { machine.key(machine.frame() + 1, 0x39); machine.key(machine.frame() + 9, 0xb9); }
    if (machine.word(0xcbcc) == 1 && !pressed && ++waiting > 30) { machine.key(machine.frame() + 1, 0x3b); machine.key(machine.frame() + 9, 0xbb); pressed = true; }
  }
  return machine.snapshot;
}
}  // namespace

TEST(illusions_game_plays_to_its_end_and_takes_a_name) {
  const char* dir = std::getenv("ENCORE_ILLUSIONS");
  if (!dir) return;
  const auto snapshot = startUp(dir, 1);
  CHECK(!snapshot.empty());
  const auto scores = std::filesystem::temp_directory_path() / "encore-illusions-test.hi";
  {  // a list nobody has a place in: any score is a best score
    std::FILE* f = std::fopen(scores.string().c_str(), "wb");
    unsigned char zero[40] = {};
    std::fwrite(zero, 1, 40, f);
    std::fclose(f);
  }
  encore::IllusionsGame::Setup setup;
  setup.scoresFile = scores;
  encore::IllusionsGame game(snapshot, setup);
  CHECK_EQ(game.screenWidth(), 336);
  bool named = false;
  for (int tick = 0; tick < 12000 && !game.left(); tick++) {
    if (game.askingName()) {
      for (encore::Key k : {encore::Key::A, encore::Key::B, encore::Key::C, encore::Key::Enter}) game.key(k, true);
      named = true;
      continue;
    }
    if (tick % 40 == 0) { game.key(encore::Key::ShiftLeft, true); game.key(encore::Key::ShiftRight, true); }
    if (tick % 40 == 12) { game.key(encore::Key::ShiftLeft, false); game.key(encore::Key::ShiftRight, false); }
    if (tick % 300 == 0) game.key(encore::Key::Enter, true);
    if (tick % 300 == 12) game.key(encore::Key::Enter, false);
    game.frame();
  }
  CHECK(game.left());
  CHECK(named);
  std::FILE* f = std::fopen(scores.string().c_str(), "rb");
  CHECK(f != nullptr);
  unsigned char kept[40] = {};
  if (f) { CHECK_EQ(std::fread(kept, 1, 40, f), 40u); std::fclose(f); }
  bool found = false;
  for (int i = 0; i + 2 < 40; i++) if (kept[i] == 'A' && kept[i + 1] == 'B' && kept[i + 2] == 'C') found = true;
  CHECK(found);
  std::filesystem::remove(scores);
}
