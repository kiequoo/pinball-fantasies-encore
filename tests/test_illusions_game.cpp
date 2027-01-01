// Pinball Illusions as the app plays it (src/game/IllusionsGame): the table's start-up as the app makes it (illusionsSnapshot), then our own engine
// plays a whole game with the flippers mashed, on each of the four tables, to its end, and the best-score entry takes a name. Needs ENCORE_ILLUSIONS (the game's
// folder): skipped without it, a failure with ENCORE_REQUIRE_DATA (tests/main.cpp), as for the other games.
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "engine/GameDir.h"
#include "Test.h"
#include "game/IllusionsGame.h"
#include "game/IllusionsPlayer.h"
#include "engine/illusions/IllusionsRecording.h"
#include "engine/illusions/IllusionsEngine.h"

namespace encore {
std::vector<unsigned char> illusionsSnapshotMachine(const std::filesystem::path& folder, int table, const std::filesystem::path& cacheDir, int players);
}

namespace {
// The frame the engine's game is over on, the flippers mashed: what the table does from a start.
int overAt(const std::vector<unsigned char>& snapshot) {
  encore::illusions::IllusionsEngine engine(snapshot);
  for (int tick = 0; tick < 30000 && !engine.over(); tick++) {
    if (tick % 40 == 10) engine.key(0x2a);
    if (tick % 40 == 22) engine.key(0xaa);
    if (tick % 40 == 16) engine.key(0x36);
    if (tick % 40 == 28) engine.key(0xb6);
    if (tick % 300 == 0) engine.key(0x1c);
    if (tick % 300 == 12) engine.key(0x9c);
    engine.frame();
  }
  return static_cast<int>(engine.frames());
}

// The start-up made with no machine leaves a table that plays as the one the original's program leaves, run in the machine of the referee.
void startsLikeTheOriginal(int table) {
  if (!test::haveIllusions()) return;
  const auto ours = encore::illusionsSnapshot(test::illusionsDir(), table, {});
  const auto theirs = encore::illusionsSnapshotMachine(test::illusionsDir(), table, {}, 1);
  CHECK(!ours.empty());
  CHECK_EQ(overAt(ours), overAt(theirs));
}

void playsToItsEnd(int table) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), table, {});
  CHECK(!snapshot.empty());
  const auto scores = std::filesystem::temp_directory_path() / ("encore-illusions-test" + std::to_string(table) + ".hi");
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
    // (the flippers a few frames apart, as the soak runs of the referee mash them; the plunger every 300)
    if (tick % 40 == 10) game.key(encore::Key::ShiftLeft, true);
    if (tick % 40 == 22) game.key(encore::Key::ShiftLeft, false);
    if (tick % 40 == 16) game.key(encore::Key::ShiftRight, true);
    if (tick % 40 == 28) game.key(encore::Key::ShiftRight, false);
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

// A game played, saved, read back and played again from its keys ends on the same frame, with the same score.
void playsAgain(int table, bool amiga = false, int players = 1) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), table, {}, players);
  encore::IllusionsGame::Setup setup;
  setup.table = table - 1;
  setup.options.players = static_cast<encore::u8>(players);
  setup.options.amiga = amiga;
  encore::IllusionsGame game(snapshot, setup);
  CHECK_EQ(game.playerCount(), players);
  for (int tick = 0; tick < 12000 * players && !game.illusionsRecording(); tick++) {
    if (tick % 40 == 10) game.key(encore::Key::ShiftLeft, true);
    if (tick % 40 == 22) game.key(encore::Key::ShiftLeft, false);
    if (tick % 40 == 16) game.key(encore::Key::ShiftRight, true);
    if (tick % 40 == 28) game.key(encore::Key::ShiftRight, false);
    if (tick % 300 == 0) game.key(encore::Key::Enter, true);
    if (tick % 300 == 12) game.key(encore::Key::Enter, false);
    game.frame();
  }
  CHECK(game.illusionsRecording() != nullptr);
  if (!game.illusionsRecording()) return;
  const auto loaded = encore::IllusionsRecording::load(game.illusionsRecording()->save());
  CHECK(loaded.has_value());
  if (!loaded) return;
  CHECK_EQ(loaded->amiga, amiga);
  CHECK_EQ(loaded->players, players);
  CHECK_EQ(loaded->score, game.illusionsRecording()->score);
  CHECK(loaded->score > 0);
  encore::IllusionsGame::Setup again;
  again.table = table - 1;
  again.again = &*loaded;
  encore::IllusionsGame second(snapshot, again);

  std::size_t next = 0;
  encore::u32 f = 0;
  for (; f < loaded->frames + 5 && !second.askingName() && !second.left(); f++) {
    for (; next < loaded->events.size() && loaded->events[next].frame == f; ++next) second.key(loaded->events[next].key(), loaded->events[next].down());
    second.frame();
  }
  CHECK_EQ(f, loaded->frames);
}
}  // namespace

TEST(illusions_game_is_left_by_the_pause_menus_question_answered_with_y) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {});
  encore::IllusionsGame::Setup setup;
  encore::IllusionsGame game(snapshot, setup);
  for (int i = 0; i < 30; i++) game.frame();
  game.key(encore::Key::Escape, true);  // the pause
  CHECK(game.paused());
  game.key(encore::Key::Escape, true);  // the question (what LEAVE TABLE sends)
  CHECK(game.askingQuit());
  game.key(encore::Key::N, true);
  CHECK(!game.askingQuit());
  game.key(encore::Key::Escape, true);
  game.key(encore::Key::Y, true);
  CHECK(game.left());
}

TEST(illusions_native_start_plays_like_the_originals_on_city_jail) { startsLikeTheOriginal(1); }
TEST(illusions_native_start_plays_like_the_originals_on_vikings) { startsLikeTheOriginal(4); }

TEST(illusions_game_plays_city_jail_to_its_end_and_takes_a_name) { playsToItsEnd(1); }
TEST(illusions_game_plays_babewatch_to_its_end_and_takes_a_name) { playsToItsEnd(2); }
TEST(illusions_game_plays_extreme_sports_to_its_end_and_takes_a_name) { playsToItsEnd(3); }
TEST(illusions_game_plays_vikings_to_its_end_and_takes_a_name) { playsToItsEnd(4); }

TEST(illusions_game_played_again_from_its_keys_ends_the_same_on_city_jail) { playsAgain(1); }
TEST(illusions_game_played_again_from_its_keys_ends_the_same_on_vikings) { playsAgain(4); }
TEST(illusions_game_at_the_amigas_rate_plays_again_the_same_on_babewatch) { playsAgain(2, true); }
TEST(illusions_game_of_three_players_plays_to_its_end_and_again_on_extreme_sports) { playsAgain(3, false, 3); }
