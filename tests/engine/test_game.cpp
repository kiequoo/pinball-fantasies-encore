// Whole games on the tables, against the real game files (looked for as GameDir.h says, and
// skipped when they are not there).
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>

#include "GameDir.h"
#include "Test.h"
#include "core/File.h"
#include "core/PadMap.h"
#include "data/GameVersion.h"
#include "engine/game/TableGame.h"

using namespace encore;

namespace {

bool haveData() {
  static const bool ok = test::haveTables();
  if (!ok) std::printf("  (skipped: no supported table files at %s)\n", test::gameDir().string().c_str());
  return ok;
}

/// The menu's files too (INTRO.PRG, MOD2.MOD), for the tests of the menu.
bool haveMenu() {
  static const bool ok = test::haveMenu();
  if (!ok) std::printf("  (skipped: no supported menu files at %s)\n", test::gameDir().string().c_str());
  return ok;
}

Bytes read(const std::string& name) {
  const auto path = file::findCaseInsensitive(test::gameDir(), name);
  return path ? file::readAll(*path).value_or(Bytes{}) : Bytes{};
}

/// One game from the key that starts it, played by keys at random, the same for a seed: the
/// table is made, the game started at once (after `typedFirst`, typed a letter at a time, a
/// space for each *), and it is played to its end or for `frames`.
Recording play(int table, int frames, unsigned seed, const HighScores& best = Config::defaults().highScores[0],
               const std::function<void(TableGame&)>& each = {}, std::string_view typedFirst = {}, bool amiga = false, std::optional<Bcd> floor = {}) {
  TableGame::Setup setup;
  setup.longFloor = floor;
  setup.options.balls = 3;
  setup.options.amiga = amiga;
  setup.highScores = best;
  setup.seed = static_cast<u64>(seed);
  setup.picture = false;
  const std::string n = std::to_string(table + 1);
  TableGame game(read("TABLE" + n + ".PRG"), read("TABLE" + n + ".MOD"), table, setup);
  unsigned rng = seed * 2654435761u + 1;
  auto random = [&] { rng = rng * 1664525u + 1013904223u; return rng >> 16; };
  bool left = false, right = false, pulled = false;
  for (const char c : typedFirst) {
    const Key k = c == '*' ? Key::Space : static_cast<Key>(static_cast<int>(Key::A) + (c - 'A'));
    game.key(k, true), game.frame(), game.key(k, false), game.frame();
  }
  game.key(Key::Enter, true), game.key(Key::Enter, false);
  for (int f = 0; f < frames && game.recording().games.empty() && !game.left(); ++f) {
    if (each) each(game);
    if (!game.askingName()) {
      if (random() % 23 == 0) game.key(Key::ShiftLeft, left = !left);
      if (random() % 23 == 0) game.key(Key::ShiftRight, right = !right);
      if (!pulled && f % 300 == 100) game.key(Key::ArrowDown, pulled = true);
      else if (pulled && random() % 40 == 0) game.key(Key::ArrowDown, pulled = false);
    }
    game.frame();
    game.noSound();
  }
  return game.recording();
}

}  // namespace

TEST(every_table_plays_a_game_to_its_end) {
  if (!haveData()) return;
  for (int table = 0; table < 4; ++table) {
    const Recording r = play(table, 60000, 3);
    CHECK(r.games.size() == 1);
    if (r.games.empty()) continue;
    CHECK(!r.games[0].abandoned);
    CHECK(!r.games[0].scores.empty() && !r.games[0].scores[0].isZero());
  }
}

TEST(the_same_keys_give_the_same_game) {
  if (!haveData()) return;
  const Recording a = play(1, 60000, 5), b = play(1, 60000, 5);
  CHECK(a.games == b.games);
  CHECK(a.events == b.events);
  CHECK(a.frames == b.frames);
}

TEST(recorded_games_play_again_exactly) {
  if (!haveData()) return;
  for (int table = 0; table < 4; ++table) {
    const Recording played = play(table, 60000, 7);
    const auto loaded = Recording::load(played.save());
    CHECK(loaded.has_value());
    if (!loaded) continue;
    const std::string n = std::to_string(table + 1);
    const Recording again = replay(read("TABLE" + n + ".PRG"), read("TABLE" + n + ".MOD"), *loaded);
    CHECK(again.games == played.games);
    CHECK(again.events == played.events);
  }
}

// Games played and kept by earlier versions (tests/recordings), among them players' games from
// the online board: each still plays again to the game it was, score, last frame and every
// event. The score checking is built from the newest code, and checks games sent by released
// versions: a change that plays any of these differently is one it must not have.
//
// The games that ended in a best score were made while the game asked, after the initials, whether
// to send the game online: the table stood still for the question and its answer key was kept.
// When that question was removed, those recordings were converted (the standing-still frames cut
// out, the answer's keys and every frame number after them taken back with them), and each plays
// again to the very same scores, initials and events the player had.
TEST(kept_recordings_play_again_exactly) {
  if (!haveData()) return;
  const auto dir = std::filesystem::path(ENCORE_SOURCE_DIR) / "tests" / "recordings";
  int played = 0;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    if (entry.path().extension() != ".RPL") continue;
    const auto data = file::readAll(entry.path());
    const auto kept = data ? Recording::load(*data) : std::nullopt;
    CHECK(kept.has_value());
    if (!kept) continue;
    const std::string n = std::to_string(kept->table + 1);
    const Recording again = replay(read("TABLE" + n + ".PRG"), read("TABLE" + n + ".MOD"), *kept);
    std::printf("  %s\n", entry.path().filename().string().c_str());
    CHECK(again.games == kept->games);
    CHECK(again.events == kept->events);
    CHECK(again.frames == kept->frames);
    ++played;
  }
  CHECK(played == 16);
}

// A best score asks for initials and then whether to send the game online; both answers are
// keys, so the recording has them and plays them again, initials and all.
TEST(initials_are_recorded) {
  if (!haveData()) return;
  bool typed = false;
  int letters = 0, wait = 0;
  const Recording played = play(1, 60000, 5, HighScores{}, [&](TableGame& t) {
    if (t.askingName() && letters < 3 && ++wait % 10 == 0) {  // (a letter at a time, as fingers do)
      static constexpr Key kName[3] = {Key::R, Key::D, Key::X};
      t.key(kName[letters], true), t.key(kName[letters], false);
      typed = ++letters == 3;
    }
  });
  CHECK(typed);
  CHECK(played.games.size() == 1);
  if (played.games.empty()) return;
  CHECK((played.games[0].initials == std::array<u8, 3>{'R', 'D', 'X'}));
  const Recording again = replay(read("TABLE2.PRG"), read("TABLE2.MOD"), *Recording::load(played.save()));
  CHECK(again.games == played.games);
}

// With the anthology's long list on, a score the four have no place for is still asked a name for, and the four are left alone;
// the recording has the letters and the floor, plays again the same, and is read back from its file. Without a floor, nothing
// is asked and the recording is as it always was.
TEST(a_score_below_the_four_is_asked_a_name_when_the_long_list_has_a_floor) {
  if (!haveData()) return;
  HighScores high{};
  for (HighScore& h : high) h = {Bcd::of("99999999999"), {'T', 'O', 'P'}};
  for (const bool withFloor : {false, true}) {
    bool asked = false;
    int letters = 0, wait = 0;
    const Recording played = play(1, 60000, 5, high, [&](TableGame& t) {
      if (t.askingName()) asked = true;
      if (t.askingName() && letters < 3 && ++wait % 10 == 0) {
        static constexpr Key kName[3] = {Key::R, Key::D, Key::X};
        t.key(kName[letters], true), t.key(kName[letters], false);
        ++letters;
      }
    }, {}, false, withFloor ? std::optional<Bcd>(Bcd{}) : std::nullopt);
    CHECK_EQ(asked, withFloor);
    CHECK_EQ(played.games.size(), std::size_t{1});
    if (played.games.empty()) continue;
    CHECK(played.longFloor.has_value() == withFloor);
    if (withFloor) {
      CHECK_EQ(played.games[0].names.size(), std::size_t{1});
      if (!played.games[0].names.empty()) CHECK((played.games[0].names[0] == std::array<u8, 3>{'R', 'D', 'X'}));
      CHECK((played.games[0].initials == std::array<u8, 3>{}));  // (no place among the four)
    } else {
      CHECK(played.games[0].names.empty());
    }
    const auto loaded = Recording::load(played.save());
    CHECK(loaded.has_value());
    if (!loaded) continue;
    CHECK(loaded->games == played.games);
    CHECK(replay(read("TABLE2.PRG"), read("TABLE2.MOD"), *loaded).games == played.games);
  }
}

// A game played with a cheat that makes it easier is not counted: no tilt, the other pace, or
// more balls than the options give.
TEST(cheated_games_are_not_counted) {
  if (!haveData()) return;
  const Bytes prg = read("TABLE2.PRG"), mod = read("TABLE2.MOD");
  const Recording honest = play(1, 60000, 5);
  CHECK(honest.games.size() == 1);
  CHECK(verify(prg, mod, honest).ok);
  Recording pace = honest, earthquake = honest, extra = honest;
  pace.carry.otherSteps = true;
  earthquake.carry.noTilt = true;
  extra.carry.balls = 5;
  for (const Recording* r : {&pace, &earthquake, &extra}) {
    const Verdict v = verify(prg, mod, *r);
    CHECK(!v.ok);
    CHECK(v.reason == "played with cheats");
  }
}

// The same cheats typed into the recording itself, before the key that starts the game, as a
// recording made by hand could have them: the header says nothing of them, but the table has
// them as the game starts.
TEST(cheats_typed_before_the_start_are_not_counted) {
  if (!haveData()) return;
  const Bytes prg = read("TABLE2.PRG"), mod = read("TABLE2.MOD");
  for (const std::string_view word : {"EARTHQUAKE", "SNAIL", "EXTRA*BALLS"}) {
    const Recording typed = play(1, 60000, 5, Config::defaults().highScores[0], {}, word);
    CHECK(typed.games.size() == 1);
    CHECK(!typed.cheated());
    const Verdict v = verify(prg, mod, typed);
    CHECK(!v.ok);
    CHECK(v.reason == "played with cheats");
  }
  // (a word typed and taken back is no cheat)
  CHECK(verify(prg, mod, play(1, 60000, 5, Config::defaults().highScores[0], {}, "EARTHQUAKEFAIR*PLAY")).ok);
}

// The angle can be changed while paused; a game counts as played at the gentlest it had.
TEST(a_game_counts_at_the_gentlest_angle_it_had) {
  if (!haveData()) return;
  const Bytes prg = read("TABLE2.PRG"), mod = read("TABLE2.MOD");
  // keys pressed a few frames apart, from the frame given
  auto changes = [](int from, std::vector<Key> keys) {
    return [from, keys, f = 0](TableGame& t) mutable {
      const int at = f++ - from;
      if (at >= 0 && at % 10 == 0 && static_cast<std::size_t>(at / 10) < keys.size()) {
        const Key k = keys[static_cast<std::size_t>(at / 10)];
        t.key(k, true), t.key(k, false);
      }
    };
  };
  const Recording honest = play(1, 60000, 5);
  CHECK(honest.games.size() == 1);
  if (honest.games.empty()) return;
  CHECK_EQ(verify(prg, mod, honest).angle, 1);  // high, as the options have it
  // (a third of the way into the game)
  const int during = static_cast<int>(honest.games[0].endFrame / 3);
  // high, paused for higher and then low, and back to high
  const Recording low = play(1, 60000, 5, Config::defaults().highScores[0],
                             changes(during, {Key::P, Key::A, Key::A, Key::P, Key::P, Key::A, Key::P}));
  CHECK(low.games.size() == 1);
  CHECK(low.options.angle == Angle::High);
  const Verdict v = verify(prg, mod, low);
  CHECK(v.ok);
  CHECK_EQ(v.angle, 0);
  // high, and then higher: high is the gentlest
  const Recording higher = play(1, 60000, 5, Config::defaults().highScores[0], changes(during, {Key::P, Key::A, Key::P}));
  CHECK_EQ(verify(prg, mod, higher).angle, 1);
}

// A game left paused is not a longer game: only the time played counts towards the limit.
TEST(the_pause_does_not_count_towards_the_length_limit) {
  if (!haveData()) return;
  const Bytes prg = read("TABLE2.PRG"), mod = read("TABLE2.MOD");
  const Recording honest = play(1, 60000, 5);
  CHECK(honest.games.size() == 1);
  if (honest.games.empty()) return;
  // paused a third of the way in, for as long as the whole game took
  const int length = static_cast<int>(honest.games[0].endFrame), during = length / 3;
  const Recording paused = play(1, 60000 + length, 5, Config::defaults().highScores[0], [=, f = 0](TableGame& t) mutable {
    if (f == during || f == during + length) t.key(Key::P, true), t.key(Key::P, false);
    ++f;
  });
  CHECK(paused.games.size() == 1);
  CHECK(paused.frames > static_cast<u32>(length));
  // allowed half the pause and more: taken; allowed less than was played: not
  VerifyLimits limits;
  limits.maxPlayed = paused.frames - static_cast<u32>(length / 2);
  CHECK(verify(prg, mod, paused, limits).ok);
  limits.maxPlayed = (paused.frames - static_cast<u32>(length)) / 2;
  const Verdict v = verify(prg, mod, paused, limits);
  CHECK(!v.ok);
  CHECK(v.reason == "longer than allowed");
}

// A soft shot that dies on the steel edge at the top of Party Land, right of the tower, balances
// there; with soft hits traded as their numbers say, no nudge used to shake it off, and the game
// could only be quit. A player's own game where that happened (tests/recordings/stuck, stopped
// four minutes after it stuck): the ball is there before the first nudge after it stuck, and
// rolling away down the right side two seconds after it.
TEST(a_ball_balanced_on_party_lands_top_edge_is_nudged_off) {
  if (!haveData()) return;
  const auto data = file::readAll(std::filesystem::path(ENCORE_SOURCE_DIR) / "tests" / "recordings" / "stuck" /
                                  "FANTASY-PARTYLND-stuck-at-the-top.RPL");
  const auto rec = data ? Recording::load(*data) : std::nullopt;
  CHECK(rec.has_value());
  if (!rec) return;
  TableGame::Setup setup;
  setup.options = rec->options;
  setup.highScores = rec->highScores;
  setup.seed = rec->seed;
  setup.carry = rec->carry;
  setup.picture = false;
  TableGame t(read("TABLE1.PRG"), read("TABLE1.MOD"), rec->table, setup);
  t.playBack(&*rec);
  constexpr u32 kNudge = 20495;  // (5:41.58, the player's first nudge after the ball stuck)
  std::size_t next = 0;
  auto ball = [&] { return std::pair<int, int>{t.engine().W(at::ballX).s(), t.engine().W(at::ballY).s()}; };
  for (u32 f = 0; f < kNudge + 120; ++f) {
    for (; next < rec->events.size() && rec->events[next].frame == f; ++next)
      if (rec->events[next].isKey()) t.key(rec->events[next].key(), rec->events[next].down());
    t.frame();
    if (f == kNudge - 30) CHECK((ball() == std::pair<int, int>{187, 15}));  // resting on the edge
  }
  CHECK(ball().first > 250);  // and two seconds after the nudge, well away down the right
}

// The same on Billion Dollar Gameshow: a ball that dies on the steel edge at the top left
// balances there, and a nudge only lifted it. A game played by random keys where that happened
// (tests/recordings/stuck): the ball is there before the nudge, and down the left side two
// seconds after it.
TEST(a_ball_balanced_on_gameshows_top_left_edge_is_nudged_off) {
  if (!haveData()) return;
  const auto data = file::readAll(std::filesystem::path(ENCORE_SOURCE_DIR) / "tests" / "recordings" / "stuck" /
                                  "FANTASY-GAMESHOW-stuck-at-the-top-left.RPL");
  const auto rec = data ? Recording::load(*data) : std::nullopt;
  CHECK(rec.has_value());
  if (!rec) return;
  TableGame::Setup setup;
  setup.options = rec->options;
  setup.highScores = rec->highScores;
  setup.seed = rec->seed;
  setup.carry = rec->carry;
  setup.picture = false;
  TableGame t(read("TABLE3.PRG"), read("TABLE3.MOD"), rec->table, setup);
  t.playBack(&*rec);
  constexpr u32 kNudge = 2186;
  std::size_t next = 0;
  auto ball = [&] { return std::pair<int, int>{t.engine().W(at::ballX).s(), t.engine().W(at::ballY).s()}; };
  for (u32 f = 0; f < kNudge + 120; ++f) {
    for (; next < rec->events.size() && rec->events[next].frame == f; ++next)
      if (rec->events[next].isKey()) t.key(rec->events[next].key(), rec->events[next].down());
    t.frame();
    if (f == kNudge - 10) CHECK((ball() == std::pair<int, int>{121, 30}));  // resting on the edge
  }
  CHECK(ball().first < 60 && ball().second > 150);  // and two seconds after the nudge, down the left side
}

// A flipper's replacement picture turns about the point its own artwork hinges on, which is
// not always where the table has the ball bounce off it: the upper bats of Party Land and
// Speed Devils are the lower bats' pictures, hinged several dots from there.
TEST(flipper_pictures_turn_about_the_artwork_hinge) {
  if (!haveData()) return;
  struct Expected { int table, flipper; float x, y; };
  // Fractions of the flipper's rectangle, measured on the tables' own flipper pictures.
  for (const Expected& e : {Expected{0, 0, 15.14f / 64, 26.17f / 53}, Expected{0, 2, 6.23f / 48, 7.53f / 51},
                            Expected{1, 1, 43.86f / 64, 26.17f / 53}, Expected{1, 2, 43.60f / 64, 26.00f / 53},
                            Expected{3, 0, 15.14f / 64, 26.17f / 53}}) {
    const std::string n = std::to_string(e.table + 1);
    TableGame game(read("TABLE" + n + ".PRG"), read("TABLE" + n + ".MOD"), e.table, {});
    std::vector<u8> pixels(320 * (576 + 33));
    std::vector<Rgb> colours(256);
    HdFrame hd;
    game.draw(pixels.data(), colours.data(), &hd);
    CHECK(hd.sprites.size() > static_cast<std::size_t>(e.flipper));
    if (hd.sprites.size() <= static_cast<std::size_t>(e.flipper)) continue;
    const HdSprite& s = hd.sprites[static_cast<std::size_t>(e.flipper)];
    CHECK(std::abs(s.pivotSpriteX - e.x) < 0.02f);
    CHECK(std::abs(s.pivotSpriteY - e.y) < 0.02f);
  }
}

// The tall screen shows the whole table, with the dot matrix under it, and never scrolls; it is
// kept in PINBALL.CFG, and left out of the recordings, which every viewer sees in their own size.
TEST(the_tall_screen_shows_the_whole_table) {
  if (!haveData()) return;
  TableGame::Setup setup;
  setup.options.resolution = Resolution::Tall;
  TableGame game(read("TABLE1.PRG"), read("TABLE1.MOD"), 0, setup);
  CHECK(game.screenHeight() == 576 + 33);
  for (int f = 0; f < 600; ++f) {  // the ball served and played up the table, unshaken
    game.frame();
    CHECK(game.viewTop() == 0);
  }
  const auto again = Recording::load(game.recording().save());
  CHECK(again && again->options.resolution == Resolution::Normal);
  const auto dir = std::filesystem::temp_directory_path() / "encore-tall-test";
  std::filesystem::create_directories(dir);
  Config::saveOptions(dir, setup.options);
  CHECK(Config::load(dir).options.resolution == Resolution::Tall);
  std::filesystem::remove_all(dir);
}

// With the display turned beside it, a scrolling screen shows that many more rows of the table.
TEST(the_display_beside_the_table_shows_more_of_it) {
  if (!haveData()) return;
  TableGame game(read("TABLE1.PRG"), read("TABLE1.MOD"), 0, {});
  CHECK(game.screenHeight() == 240);
  game.displaySideways = true;
  CHECK(game.screenHeight() == 240 + 33 && game.viewRows() == 240);
  for (int f = 0; f < 600; ++f) {
    game.frame();
    CHECK(game.viewTop() <= 576 - 240 + 8);  // (the shake's lift aside)
  }
  const auto again = Recording::load(game.recording().save());
  CHECK(again && again->options.resolution == Resolution::Normal);
}

// Leaving a table from the pause is not a cut: its picture fades away over 128 frames, as
// the original's does, and only then is the table left.
TEST(a_table_left_fades_out) {
  if (!haveData()) return;
  TableGame game(read("TABLE1.PRG"), read("TABLE1.MOD"), 0, {});
  std::vector<u8> pixels(320 * 350);
  std::vector<Rgb> colours(256);
  auto brightness = [&] {
    game.draw(pixels.data(), colours.data());
    long sum = 0;
    for (const Rgb& c : colours) sum += c.r + c.g + c.b;
    return sum;
  };
  auto tap = [&](Key k) { game.key(k, true), game.key(k, false); };
  auto run = [&](int frames) {
    for (int f = 0; f < frames; ++f) game.frame(), game.noSound();
  };
  tap(Key::Enter);
  run(200);
  const long full = brightness();
  tap(Key::P);
  run(5);
  tap(Key::Escape);
  run(5);
  tap(Key::Y);
  run(5);
  CHECK(!game.left());
  run(60);
  const long half = brightness();
  CHECK(!game.left());
  CHECK(half < full * 3 / 4 && half > full / 8);
  run(70);
  CHECK(game.left());
}

// The Amiga's physics: 200 moves of the ball a second, as three, three and four in frames of 60,
// against the 240 a second the 240-line screen has; the same ball waiting on the plunger either way.
TEST(the_amiga_moves_the_ball_two_hundred_times_a_second) {
  if (!haveData()) return;
  int moves[2] = {};
  for (const bool amiga : {false, true}) {
    TableGame::Setup setup;
    setup.options.balls = 3;
    setup.options.amiga = amiga;
    setup.picture = false;
    TableGame game(read("TABLE1.PRG"), read("TABLE1.MOD"), 0, setup);
    int& n = moves[amiga];
    game.engine().beforeProbe = [&n] { ++n; };
    game.key(Key::Enter, true), game.key(Key::Enter, false);
    for (int f = 0; f < 30; ++f) game.frame(), game.noSound();  // (past the game's start)
    n = 0;
    for (int f = 0; f < 300; ++f) game.frame(), game.noSound();
  }
  std::printf("  moves in 300 frames: %d, on the Amiga %d\n", moves[0], moves[1]);
  // (not every frame makes its moves, in either: the ones when the table's rules are still busy do not)
  CHECK(moves[0] > 900);
  CHECK(std::abs(moves[1] * 6 - moves[0] * 5) <= 12);  // 200 a second against 240
}

// Its shakes of the table are a row of bits: the first is 1, the second 3 (the warning) and the
// third 7 (the tilt), where the PC adds up a count that runs down.
TEST(the_amiga_tilts_on_the_third_shake) {
  if (!haveData()) return;
  TableGame::Setup setup;
  setup.options.balls = 3;
  setup.options.amiga = true;
  setup.picture = false;
  TableGame game(read("TABLE1.PRG"), read("TABLE1.MOD"), 0, setup);
  game.key(Key::Enter, true), game.key(Key::Enter, false);
  for (int f = 0; f < 60; ++f) game.frame(), game.noSound();
  Engine& e = game.engine();
  e.B(at::ballUntouched) = 0;
  int shakes[3] = {};
  for (int i = 0; i < 3; ++i) {
    game.key(Key::Space, true);
    game.frame(), game.noSound();
    game.key(Key::Space, false);
    game.frame(), game.noSound();
    shakes[i] = e.W(at::tiltCounter);
  }
  std::printf("  the shakes' row of bits: %d, %d, %d\n", shakes[0], shakes[1], shakes[2]);
  CHECK(shakes[0] == 1);
  CHECK(shakes[1] == 3);
  CHECK(shakes[2] == 7);
  CHECK(e.B(at::tilted) == kSet);
}

// A game on the Amiga's physics plays again exactly from its recording, which says so in its
// format, and is not one the online scores take; every other recording is still the format it was.
TEST(amiga_games_play_again_and_are_not_sent_online) {
  if (!haveData()) return;
  const Recording pc = play(0, 60000, 9);
  const Bytes pcBytes = pc.save();
  CHECK(pcBytes[4] == 3);
  for (int table = 0; table < 4; ++table) {
    const Recording amiga = play(table, 60000, 9, Config::defaults().highScores[0], {}, {}, true);
    CHECK(amiga.options.amiga);
    CHECK(amiga.games.size() == 1);
    CHECK(amiga.cheated());
    const Bytes bytes = amiga.save();
    CHECK(bytes[4] == 4);
    const auto loaded = Recording::load(bytes);
    CHECK(loaded.has_value());
    if (!loaded) continue;
    CHECK(loaded->options.amiga);
    const std::string n = std::to_string(table + 1);
    const Bytes prg = read("TABLE" + n + ".PRG"), mod = read("TABLE" + n + ".MOD");
    const Recording again = replay(prg, mod, *loaded);
    CHECK(again.games == amiga.games);
    CHECK(again.events == amiga.events);
    CHECK(again.frames == amiga.frames);
    const Verdict v = verify(prg, mod, *loaded);
    CHECK(!v.ok);
    CHECK(v.reason == "played with cheats");
  }
  // and it is another game: the same keys and seed come to another end
  CHECK(!(play(0, 60000, 9, Config::defaults().highScores[0], {}, {}, true).games == pc.games));
}

// A table with no game on can be left, whenever Escape is pressed: it asks, N stays, Y leaves.
TEST(a_waiting_table_can_be_left_whenever_escape_is_pressed) {
  if (!haveData()) return;
  for (int table = 0; table < 4; ++table) {
    const std::string n = std::to_string(table + 1);
    const Bytes prg = read("TABLE" + n + ".PRG"), mod = read("TABLE" + n + ".MOD");
    for (int when = 0; when <= 3000; when += 61) {
      TableGame::Setup setup;
      setup.picture = false;
      TableGame game(prg, mod, table, setup);
      auto run = [&](int frames) {
        for (int f = 0; f < frames; ++f) game.frame(), game.noSound();
      };
      auto tap = [&](Key k) { game.key(k, true), run(2), game.key(k, false); };
      auto asked = [&] {
        for (int f = 0; f < 120 && !game.askingQuit(); ++f) run(1);
        return game.askingQuit();
      };
      run(when);
      tap(Key::Escape);
      const bool first = asked();
      run(600);  // (the question waits for an answer)
      const bool stayed = game.askingQuit();
      tap(Key::N);
      run(30);
      const bool back = !game.askingQuit() && game.waiting() && !game.left();
      tap(Key::Escape);
      const bool again = asked();
      tap(Key::Y);
      for (int f = 0; f < 400 && !game.left(); ++f) run(1);
      if (!(first && stayed && back && again && game.left()))
        std::printf("  table %d, Escape at frame %d: %d %d %d %d %d\n", table + 1, when, first, stayed, back, again, game.left());
      CHECK(first && stayed && back && again && game.left());
    }
  }
}

// And after a game given up at the plunger.
TEST(a_table_can_be_left_after_a_game_given_up) {
  if (!haveData()) return;
  for (int table = 0; table < 4; ++table) {
    const std::string n = std::to_string(table + 1);
    const Bytes prg = read("TABLE" + n + ".PRG"), mod = read("TABLE" + n + ".MOD");
    for (const int when : {1, 10, 60, 200, 400, 1000}) {
      TableGame::Setup setup;
      setup.picture = false;
      TableGame game(prg, mod, table, setup);
      auto run = [&](int frames) {
        for (int f = 0; f < frames; ++f) game.frame(), game.noSound();
      };
      auto tap = [&](Key k) { game.key(k, true), run(2), game.key(k, false); };
      tap(Key::Enter);
      run(600);  // (the ball at the plunger)
      tap(Key::Escape);
      run(when);
      // Escape until it asks, as a player would
      for (int tries = 0; tries < 10 && !game.askingQuit(); ++tries) tap(Key::Escape), run(60);
      const bool asked = game.waiting() && game.askingQuit();
      tap(Key::Y);
      for (int f = 0; f < 400 && !game.left(); ++f) run(1);
      if (!(asked && game.left())) std::printf("  table %d, %d frames after giving up: %d %d\n", table + 1, when, asked, game.left());
      CHECK(asked && game.left());
    }
  }
}

// The same with a controller alone: Back asks, B stays, Back and then A leaves.
TEST(a_waiting_table_can_be_left_with_a_controller) {
  if (!haveData()) return;
  for (int table = 0; table < 4; ++table) {
    const std::string n = std::to_string(table + 1);
    TableGame::Setup setup;
    setup.picture = false;
    TableGame game(read("TABLE" + n + ".PRG"), read("TABLE" + n + ".MOD"), table, setup);
    PadMap pad;
    auto run = [&](int frames) {
      for (int f = 0; f < frames; ++f) game.frame(), game.noSound();
    };
    auto apply = [&](const PadMap::Outputs& out) {
      for (const PadOutput& o : out)
        if (o.kind != PadOutput::Kind::Command) game.key(o.key, o.kind == PadOutput::Kind::KeyDown);
    };
    auto press = [&](PadButton b) {  // (on the screen App::padContext() would say it is)
      apply(pad.setContext(game.askingQuit() ? PadContext::Question : PadContext::Table));
      apply(pad.press(b));
      run(2);
      apply(pad.release(b));
      run(60);
    };
    run(100);
    press(PadButton::Back);
    CHECK(game.askingQuit());
    press(PadButton::B);
    CHECK(!game.askingQuit() && !game.left());
    press(PadButton::Back);
    press(PadButton::A);
    run(400);
    CHECK(game.left());
  }
}
