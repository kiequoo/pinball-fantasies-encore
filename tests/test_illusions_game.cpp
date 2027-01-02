// Pinball Illusions as the app plays it (src/game/IllusionsGame): the table's start-up as the app makes it (illusionsSnapshot), then our own engine
// plays a whole game with the flippers mashed, on each of the four tables, to its end, and the best-score entry takes a name. Needs ENCORE_ILLUSIONS (the game's
// folder): skipped without it, a failure with ENCORE_REQUIRE_DATA (tests/main.cpp), as for the other games.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>

#include "engine/GameDir.h"
#include "Test.h"
#include "game/IllusionsGame.h"
#include "game/IllusionsPlayer.h"
#include "engine/illusions/IllusionsRecording.h"
#include "engine/illusions/IllusionsEngine.h"
#include "engine/audio/MusicDriver.h"
#include "engine/illusions/LampPictures.h"
#include "engine/illusions/StageFile.h"
#include "data/PmaxLibrary.h"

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
  CHECK(!game.waiting());  // (a game is on: the snapshot is from the game's begin)
  for (int tick = 0; tick < 12000 && !game.left() && !game.waiting(); tick++) {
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
    if (tick % 300 == 0) game.key(encore::Key::ArrowDown, true);
    if (tick % 300 == 12) game.key(encore::Key::ArrowDown, false);
    game.frame();
  }
  CHECK(game.waiting());  // the game's end takes the table back to its start screen, as the original's does, not to the menu
  CHECK(!game.left());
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
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), table, {}, 0);  // (the start screen: the recorded keys begin the game)
  encore::IllusionsGame::Setup setup;
  setup.table = table - 1;
  setup.options.amiga = amiga;
  encore::IllusionsGame game(snapshot, setup);
  const encore::Key start = static_cast<encore::Key>(static_cast<int>(encore::Key::F1) + players - 1);
  for (int tick = 0; tick < 12000 * players && !game.illusionsRecording(); tick++) {
    if (tick == 20) game.key(start, true);
    if (tick == 26) game.key(start, false);
    if (tick > 400) {  // (the flippers a few frames apart, as the soak runs of the referee mash them; the plunger every 300)
      if (tick % 40 == 10) game.key(encore::Key::ShiftLeft, true);
      if (tick % 40 == 22) game.key(encore::Key::ShiftLeft, false);
      if (tick % 40 == 16) game.key(encore::Key::ShiftRight, true);
      if (tick % 40 == 28) game.key(encore::Key::ShiftRight, false);
      if (tick % 300 == 0) game.key(encore::Key::ArrowDown, true);
      if (tick % 300 == 12) game.key(encore::Key::ArrowDown, false);
    }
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
  bool begun = false;  // (it is at its start screen to begin with)
  for (; f < loaded->frames + 5 && !second.askingName() && !second.left() && !(begun && second.waiting()); f++) {
    if (!second.waiting()) begun = true;
    for (; next < loaded->events.size() && loaded->events[next].frame == f; ++next) second.key(loaded->events[next].key(), loaded->events[next].down());
    second.frame();
  }
  CHECK_EQ(f, loaded->frames);
}
}  // namespace

// A table opened at its start screen waits for a game: the scores and the best scores go round, a key of the players' number asks for a game, and Escape asks
// whether to leave.
TEST(illusions_game_opens_on_its_start_screen_and_asks_before_it_is_left) {
  if (!test::haveIllusions()) return;
  for (int table = 1; table <= 4; table++) {
    const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), table, {}, 0);
    encore::IllusionsGame game(snapshot, {});
    CHECK(game.waiting());
    for (int tick = 0; tick < 1500; tick++) game.frame();  // (a round of the start screen's cycle)
    CHECK(game.waiting());
    CHECK(!game.left());
    game.key(encore::Key::Escape, true);
    CHECK(game.askingQuit());
    game.key(encore::Key::N, true);
    game.key(encore::Key::N, false);
    CHECK(!game.askingQuit());
    game.key(encore::Key::Escape, true);
    CHECK(game.askingQuit());
    game.key(encore::Key::Y, true);
    CHECK(game.left());
  }
}

// A ball in hand (the player's +0x10 of the record, which a table's award sets) is played again on the same ball: state 8 is the table's own, not the game's end.
TEST(illusions_a_ball_again_is_played_as_the_same_ball) {
  if (!test::haveIllusions()) return;
  encore::illusions::IllusionsEngine engine(encore::illusionsSnapshot(test::illusionsDir(), 1, {}));
  encore::illusions::Space& m = engine.space();
  m.setB(m.d(m.d(0x14) + 0xd76) + 0x10, 1);
  bool again = false, playedAfter = false;
  int ballBefore = -1;
  for (int tick = 0; tick < 30000 && !engine.over(); tick++) {
    if (tick % 40 == 10) engine.key(0x2a);
    if (tick % 40 == 22) engine.key(0xaa);
    if (tick % 40 == 16) engine.key(0x36);
    if (tick % 40 == 28) engine.key(0xb6);
    if (tick % 300 == 0) engine.key(0x1c);
    if (tick % 300 == 12) engine.key(0x9c);
    const unsigned state = engine.state();
    if (state == 8 && !again) { again = true; ballBefore = m.w(m.d(0x14) + 0xd38); }
    if (again && state == 4) { playedAfter = true; CHECK_EQ(static_cast<int>(m.w(m.d(0x14) + 0xd38)), ballBefore); break; }
    engine.frame();
  }
  CHECK(again);
  CHECK(playedAfter);
}

// The question in a game gives it up (as Pinball Fantasies' does): the table waits at its start screen, no recording is kept; the question there leaves it.
// A game is begun on the table's own start screen by the players' number (F1 to F8 or 1 to 8; Enter is one), and more may join while the first ball is on.
TEST(illusions_game_is_begun_on_its_start_screen_and_players_join_the_first_ball) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {}, 0);
  const auto begun = [&](encore::Key k) {
    auto game = std::make_unique<encore::IllusionsGame>(snapshot, encore::IllusionsGame::Setup{});
    for (int i = 0; i < 100; i++) game->frame();
    CHECK(game->waiting());
    game->key(k, true);
    for (int i = 0; i < 6; i++) game->frame();
    game->key(k, false);
    for (int i = 0; i < 900 && game->waiting(); i++) game->frame();
    return game;
  };
  auto two = begun(encore::Key::F2);
  CHECK(!two->waiting());
  CHECK_EQ(two->playerCount(), 2);
  auto one = begun(encore::Key::Enter);
  CHECK(!one->waiting());
  CHECK_EQ(one->playerCount(), 1);
  auto three = begun(encore::Key::Digit3);
  CHECK_EQ(three->playerCount(), 3);
  for (int i = 0; i < 60; i++) three->frame();  // (the first ball: Enter adds a player, as in Pinball Fantasies)
  three->key(encore::Key::Enter, true);
  for (int i = 0; i < 4; i++) three->frame();
  three->key(encore::Key::Enter, false);
  for (int i = 0; i < 4; i++) three->frame();
  CHECK_EQ(three->playerCount(), 4);
  three->key(encore::Key::F8, true);
  for (int i = 0; i < 4; i++) three->frame();
  CHECK_EQ(three->playerCount(), 8);
}

TEST(illusions_game_is_given_up_by_the_pause_menus_question_and_then_left_by_the_next) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {});
  encore::IllusionsGame::Setup setup;
  encore::IllusionsGame game(snapshot, setup);
  for (int i = 0; i < 30; i++) game.frame();
  game.key(encore::Key::Escape, true);  // the question, with the game waiting for the answer
  CHECK(game.paused() && game.askingQuit());
  game.key(encore::Key::N, true);  // no: the game goes on
  CHECK(!game.askingQuit() && !game.paused());
  game.key(encore::Key::Escape, true);
  game.key(encore::Key::Escape, true);  // (a second Escape is no, as in the other games)
  CHECK(!game.askingQuit() && !game.paused());
  game.key(encore::Key::P, true);  // the pause (what the pause menu's GIVE UP GAME sends Escape into)
  CHECK(game.paused() && !game.askingQuit());
  game.key(encore::Key::Escape, true);
  CHECK(game.askingQuit());
  game.key(encore::Key::Y, true);
  CHECK(!game.left());
  CHECK(game.waiting());
  CHECK(!game.paused());
  CHECK(game.illusionsRecording() == nullptr);
  for (int i = 0; i < 1500; i++) game.frame();  // (the start screen goes round)
  CHECK(game.waiting());
  game.key(encore::Key::Escape, true);
  CHECK(game.askingQuit());
  game.key(encore::Key::Y, true);
  CHECK(game.left());
}

// What the game asks of its sound driver: the music at the start and after its jingle, and a jingle of the second module (9dc7's functions 8 and 10).
TEST(illusions_table_asks_for_its_music_and_its_jingles) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {});
  encore::illusions::IllusionsEngine engine(snapshot);
  std::vector<encore::illusions::MusicRequest> asked;
  engine.onMusic = [&](const encore::illusions::MusicRequest& r) { asked.push_back(r); };
  for (int tick = 0; tick < 3600 && !engine.over(); tick++) {
    if (tick % 40 == 10) engine.key(0x2a);
    if (tick % 40 == 22) engine.key(0xaa);
    if (tick % 40 == 16) engine.key(0x36);
    if (tick % 40 == 28) engine.key(0xb6);
    if (tick % 300 == 0) engine.key(0x1c);
    if (tick % 300 == 12) engine.key(0x9c);
    engine.frame();
  }
  CHECK(asked.size() >= 4);
  if (asked.size() >= 4) {
    CHECK_EQ(asked[0].tune, 0);
    CHECK_EQ(asked[1].tune, 1);  // (the table's tune once the ball is in play)
    CHECK_EQ(asked[2].set, 1);   // (the ball is lost: a tune of the second module)
    CHECK_EQ(asked[2].tune, 22);
    CHECK_EQ(asked[3].set, 0);   // (and then the music again)
    CHECK_EQ(asked[3].tune, 0);
  }
}

// The second module's tunes end as the game's driver ends them: F00 stops the music, and a jingle's jump to its own place ends it.
TEST(illusions_jingles_end_where_the_drivers_rules_say) {
  if (!test::haveIllusions()) return;
  const auto library = encore::PmaxLibrary::open(test::illusionsDir());
  CHECK(library.has_value());
  if (!library) return;
  const auto mod = library->read("DATA\\S001\\MUSIC2.MOD");
  CHECK(mod.has_value());
  if (!mod) return;
  for (auto [tune, selfJump] : {std::pair{22, false}, std::pair{5, true}}) {
    encore::MusicDriver d;
    CHECK(d.load(encore::ByteView(mod->data(), mod->size())));
    d.speedZeroStops = true;
    d.endOnSelfJump = selfJump;
    d.jump(static_cast<encore::u16>(tune));
    d.start();
    d.pass(0.5);
    CHECK(!d.takeFinished());  // (a jingle takes its time)
    d.pass(30);
    CHECK(d.takeFinished());
    CHECK(!d.takeFinished());
  }
  encore::MusicDriver loops;  // (a jump to itself in the music proper is a loop: nothing ends)
  CHECK(loops.load(encore::ByteView(mod->data(), mod->size())));
  loops.speedZeroStops = true;
  loops.jump(5);
  loops.start();
  loops.pass(30);
  CHECK(!loops.takeFinished());
}

// Heard: the music at the start, and the music again after the ball's lost jingle.
TEST(illusions_game_plays_its_music_and_goes_back_to_it_after_a_jingle) {
  if (!test::haveIllusions()) return;
  const auto library = encore::PmaxLibrary::open(test::illusionsDir());
  if (!library) return;
  encore::IllusionsGame::Setup setup;
  if (const auto mod = library->read("DATA\\S001\\MUSIC.MOD")) setup.music.assign(mod->begin(), mod->end());
  if (const auto mod = library->read("DATA\\S001\\MUSIC2.MOD")) setup.jingles.assign(mod->begin(), mod->end());
  CHECK(!setup.music.empty() && !setup.jingles.empty());
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {});
  encore::IllusionsGame game(snapshot, setup);
  std::vector<float> out(1600);
  double early = 0, jingle = 0, after = 0;
  for (int tick = 0; tick < 2000; tick++) {
    if (tick % 40 == 10) game.key(encore::Key::ShiftLeft, true);
    if (tick % 40 == 22) game.key(encore::Key::ShiftLeft, false);
    if (tick % 40 == 16) game.key(encore::Key::ShiftRight, true);
    if (tick % 40 == 28) game.key(encore::Key::ShiftRight, false);
    if (tick % 300 == 0) game.key(encore::Key::ArrowDown, true);
    if (tick % 300 == 12) game.key(encore::Key::ArrowDown, false);
    game.frame();
    game.sound(out.data(), 800);
    double e = 0;
    for (float v : out) e += static_cast<double>(v) * v;
    if (tick >= 200 && tick < 800) early += e;
    if (tick >= 1200 && tick < 1290) jingle += e;  // (the lost ball's jingle: the table asks for it on frame 1200)
    if (tick >= 1500 && tick < 1900) after += e;
  }
  CHECK(early > 0);
  CHECK(jingle > 0);
  CHECK(after > 0);
}

// The redrawn stage goes under the dots of the window that are the stage's: nearly all of the table, none of the dot display.
TEST(illusions_game_maps_the_window_onto_the_stage_for_the_redrawn_picture) {
  if (!test::haveIllusions()) return;
  const auto library = encore::PmaxLibrary::open(test::illusionsDir());
  if (!library) return;
  encore::IllusionsGame::Setup setup;
  if (const auto stage = library->read("DATA\\S001\\STAGE.M")) setup.stage = encore::illusions::readStage(stage->data(), stage->size());
  CHECK_EQ(setup.stage.size(), 384u * 600u);
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {});
  encore::IllusionsGame game(snapshot, setup);
  for (int i = 0; i < 60; i++) game.frame();
  std::vector<encore::u8> frame(static_cast<std::size_t>(game.screenWidth()) * 400);
  std::vector<encore::Rgb> colours(256);
  encore::HdFrame hd;
  game.draw(frame.data(), colours.data(), &hd);
  const int w = hd.width, rows = hd.height - 32;
  int mapped = 0, inDisplay = 0;
  for (int y = 0; y < hd.height; y++)
    for (int x = 0; x < w; x++)
      if ((hd.map[static_cast<std::size_t>(y) * w + x].picture & 0xff) == static_cast<encore::u16>(encore::HdPicture::Illusions1)) (y < rows ? mapped : inDisplay)++;
  CHECK(mapped > rows * w * 85 / 100);
  CHECK_EQ(inDisplay, 0);
  CHECK((hd.used >> static_cast<int>(encore::HdPicture::Illusions1)) & 1);
  CHECK((hd.used >> static_cast<int>(encore::HdPicture::IllusionsOn1)) & 1);  // (the lit picture goes with it)
}

// High shows more of the table than Normal, as in the other games: the same dots of the stage, 110 rows more of them, the display's strip still last.
TEST(illusions_high_screen_shows_a_taller_window_than_normal) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {});
  int heights[2] = {};
  for (int k = 0; k < 2; k++) {
    encore::IllusionsGame::Setup setup;
    setup.options.resolution = k == 0 ? encore::Resolution::Normal : encore::Resolution::High;
    encore::IllusionsGame game(snapshot, setup);
    for (int i = 0; i < 60; i++) game.frame();
    heights[k] = game.screenHeight();
    CHECK_EQ(game.viewRows(), heights[k] - 32);
    std::vector<encore::u8> frame(static_cast<std::size_t>(game.screenWidth()) * static_cast<std::size_t>(heights[k]));
    std::vector<encore::Rgb> colours(256);
    game.draw(frame.data(), colours.data(), nullptr);
    int lit = 0;
    for (std::size_t i = 0; i < frame.size(); i++) lit += frame[i] != 0;
    CHECK(lit > 0);
  }
  CHECK_EQ(heights[1] - heights[0], 110);
}

TEST(illusions_game_has_lamp_pictures_and_puts_the_flippers_and_the_ball_over_the_stage) {
  if (!test::haveIllusions()) return;
  const auto library = encore::PmaxLibrary::open(test::illusionsDir());
  if (!library) return;
  encore::IllusionsGame::Setup setup;
  if (const auto stage = library->read("DATA\\S001\\STAGE.M")) setup.stage = encore::illusions::readStage(stage->data(), stage->size());
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {});
  const auto lamps = encore::illusions::lampPictures(snapshot);
  CHECK(lamps.valid());
  int differ = 0;
  for (std::size_t i = 0; i < lamps.off.size(); i++) differ += lamps.off[i] != lamps.on[i];
  CHECK(differ > 5000 && differ < 20000);  // (City Jail: 9811 dots)
  encore::IllusionsGame game(snapshot, setup);
  for (int i = 0; i < 60; i++) game.frame();
  std::vector<encore::u8> frame(static_cast<std::size_t>(game.screenWidth()) * 400);
  std::vector<encore::Rgb> colours(256);
  encore::HdFrame hd;
  hd.ownSprites = 0x87;  // three flippers and the ball have pictures
  game.draw(frame.data(), colours.data(), &hd);
  int flippers = 0, balls = 0;
  for (const auto& sprite : hd.sprites) (sprite.picture == encore::HdSprite::kBall ? balls : flippers)++;
  CHECK_EQ(flippers, 3);
  CHECK_EQ(balls, 1);
  // none of the lamps is lit when the table starts: no dot is marked lit
  int lit = 0;
  for (const auto& pixel : hd.map) lit += (pixel.picture >> encore::HdFrame::kLitShift) != 0;
  CHECK_EQ(lit, 0);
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

// The screen's size, as the other games have it: R goes Normal, High, Full, Tall; the first two are the original's window (the table is bigger than it,
// and scrolls), the last two show the whole table, with the display's strip under it. What is drawn of the table is the card's memory, so what the window
// shows is the same dots as the whole table has at the window's place.
TEST(illusions_game_shows_the_whole_table_on_the_full_and_tall_screens) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {}, 0);
  encore::IllusionsGame game(snapshot, {});
  const int window = game.screenHeight();
  CHECK_EQ(game.viewRows(), window - game.displayRows());
  CHECK(window < 600 + game.displayRows());
  for (int i = 0; i < 100; i++) game.frame();
  game.key(encore::Key::F1, true);
  game.key(encore::Key::F1, false);
  for (int i = 0; i < 400; i++) game.frame();
  const int tableRows = encore::illusions::kStageHeight;
  std::vector<unsigned char> small(static_cast<std::size_t>(game.screenWidth()) * static_cast<std::size_t>(window));
  std::vector<encore::Rgb> colours(256);
  game.draw(small.data(), colours.data(), nullptr);
  int sizes[4];
  for (int mode = 0; mode < 4; mode++) {
    sizes[mode] = game.screenHeight();
    game.key(encore::Key::R, true);
    game.key(encore::Key::R, false);
  }
  CHECK_EQ(sizes[0], window);  // Normal
  CHECK_EQ(sizes[1], window + 110);  // High (110 rows more, as in the other games)
  CHECK_EQ(sizes[2], tableRows + game.displayRows());  // Full
  CHECK_EQ(sizes[3], tableRows + game.displayRows());  // Tall
  CHECK_EQ(game.screenHeight(), window);  // and round to Normal
  game.key(encore::Key::R, true);
  game.key(encore::Key::R, false);
  game.key(encore::Key::R, true);
  game.key(encore::Key::R, false);  // Full
  CHECK_EQ(game.viewRows(), tableRows);
  std::vector<unsigned char> whole(static_cast<std::size_t>(game.screenWidth()) * static_cast<std::size_t>(game.screenHeight()));
  game.draw(whole.data(), colours.data(), nullptr);
  // the window's table rows are somewhere in the whole table, whole rows at a time; and the display's strip is the same under both
  const std::size_t w = static_cast<std::size_t>(game.screenWidth());
  const int windowRows = game.viewRows() == tableRows ? window - game.displayRows() : 0;
  bool found = false;
  for (int top = 0; top + windowRows <= tableRows && !found; top++)
    found = std::equal(small.begin(), small.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(windowRows) * w), whole.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(top) * w));
  CHECK(found);
  CHECK(std::equal(small.end() - static_cast<std::ptrdiff_t>(static_cast<std::size_t>(game.displayRows()) * w), small.end(), whole.end() - static_cast<std::ptrdiff_t>(static_cast<std::size_t>(game.displayRows()) * w)));
}

// The original nudges with Space (up), Left Alt (left) and Right Alt (right), and reads no arrow: the arrows, which nudge in the other two games, are those
// keys here, and so is the pad's nudge (Space).
TEST(illusions_game_nudges_with_the_arrows_and_the_pads_space) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {}, 0);
  const auto nudge = [&](encore::Key key, int& vertical, int& sideways) {
    encore::IllusionsGame game(snapshot, {});
    for (int i = 0; i < 100; i++) game.frame();
    game.key(encore::Key::F1, true);
    game.key(encore::Key::F1, false);
    for (int i = 0; i < 600; i++) game.frame();
    (void)game.takeFeel();
    game.key(key, true);
    vertical = sideways = 0;
    for (int i = 0; i < 12; i++) {
      game.frame();
      const auto& m = game.engine().space();
      const encore::u32 W = m.d(0x14);
      vertical = std::max<int>(vertical, static_cast<short>(m.w(W + 0xd48)));
      if (std::abs(static_cast<short>(m.w(W + 0xd46))) > std::abs(sideways)) sideways = static_cast<short>(m.w(W + 0xd46));
    }
    game.key(key, false);
    return game.takeFeel().nudge;
  };
  int up = 0, side = 0, left = 0, right = 0, v = 0;
  CHECK(nudge(encore::Key::ArrowUp, up, side) && up > 0 && side == 0);
  CHECK(nudge(encore::Key::Space, v, side) && v == up && side == 0);  // (the pad's B and stick)
  CHECK(nudge(encore::Key::ArrowLeft, v, left) && v == 0 && left != 0);
  CHECK(nudge(encore::Key::ArrowRight, v, right) && v == 0 && right != 0);
  CHECK((left < 0) != (right < 0));
}

// Nudged too hard (the counter at +0x2a78 reaching 200) a table tilts: its message, state 9 with the flippers off until the last ball is lost, then the next ball
// or the game's end as for any other, the table never leaving the game on the way.
TEST(illusions_game_tilts_when_nudged_too_hard_and_goes_on_with_the_next_ball) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {}, 0);
  encore::IllusionsGame game(snapshot, {});
  for (int i = 0; i < 100; i++) game.frame();
  game.key(encore::Key::F1, true);
  game.key(encore::Key::F1, false);
  for (int i = 0; i < 400; i++) game.frame();
  game.key(encore::Key::ArrowDown, true);  // the plunger
  for (int i = 0; i < 60; i++) game.frame();
  game.key(encore::Key::ArrowDown, false);
  for (int i = 0; i < 200; i++) game.frame();
  bool tilted = false, ballTwo = false;
  for (int tick = 0; tick < 20000 && !game.left() && !ballTwo; tick++) {
    if (tick % 6 == 0) {
      game.key(encore::Key::ArrowLeft, true);
      game.key(encore::Key::ArrowUp, true);
    } else if (tick % 6 == 3) {
      game.key(encore::Key::ArrowLeft, false);
      game.key(encore::Key::ArrowUp, false);
    }
    game.frame();
    tilted = tilted || game.engine().state() == 9;
    ballTwo = tilted && game.engine().state() == 6;
  }
  CHECK(tilted);
  CHECK(!game.left());
  CHECK(ballTwo);  // the tilted ball is lost, and the next is waiting in the lane
}

// The pause, as the other games' are: its words on the display in turn, P goes on and the other keys are the options' (not "any key goes on"), Escape asks, and
// what was changed is said.
TEST(illusions_game_pause_says_its_words_and_takes_the_options_keys) {
  if (!test::haveIllusions()) return;
  const auto snapshot = encore::illusionsSnapshot(test::illusionsDir(), 1, {}, 0);
  encore::IllusionsGame game(snapshot, {});
  const auto tap = [&](encore::Key k) { game.key(k, true), game.key(k, false), game.frame(); };
  for (int i = 0; i < 100; i++) game.frame();
  tap(encore::Key::F1);
  for (int i = 0; i < 400; i++) game.frame();
  CHECK(game.line().empty());
  tap(encore::Key::P);
  CHECK(game.paused() && game.line() == "GAME PAUSED");
  for (int i = 0; i < 130; i++) game.frame();
  CHECK_EQ(game.line(), "P TO UNPAUSE");
  for (int i = 0; i < 120; i++) game.frame();
  CHECK_EQ(game.line(), "ASMRD FOR OPTIONS");
  tap(encore::Key::M);
  CHECK(game.paused() && game.line() == "MUSIC OFF" && game.options().noMusic && game.optionsChanged());
  tap(encore::Key::M);
  CHECK(game.line() == "MUSIC ON" && !game.options().noMusic);
  tap(encore::Key::S);  // (a key with no job is not "any key goes on")
  CHECK(game.paused());
  tap(encore::Key::Escape);
  CHECK(game.askingQuit() && game.line() == "REALLY QUIT? Y OR N");
  tap(encore::Key::N);  // (no: the game goes on)
  CHECK(!game.askingQuit() && !game.paused());
  for (int i = 0; i < 130; i++) game.frame();
  CHECK(game.line().empty());  // (what was said has been said)
}
