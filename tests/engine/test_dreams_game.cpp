// A Pinball Dreams table played on its own (engine/dreams/DreamsGame), with nothing of Pinball
// Fantasies. Needs Pinball Dreams' files (ENCORE_DREAMS); skipped without them.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <random>

#include "Test.h"
#include "core/File.h"
#include "engine/dreams/DreamsGame.h"

using namespace encore;

namespace {

DreamsGame::Setup setup(int balls = 3) {
  DreamsGame::Setup s;
  s.options.balls = static_cast<u8>(balls);
  return s;
}

void run(DreamsGame& game, int frames) {
  for (int i = 0; i < frames; ++i) game.frame(), game.noSound();
}

long long number(const Bcd& b) {
  long long v = 0;
  for (const u8 d : b.digits) v = v * 10 + d;
  return v;
}

}  // namespace

TEST(dreamsgame_waits_for_a_game_and_shows_its_texts) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  DreamsGame game(data, setup());
  CHECK(game.waiting());
  run(game, 600);
  CHECK(game.waiting());
  CHECK(game.display().find_first_not_of(' ') != std::string::npos);  // the table's texts, after a while
  game.key(Key::Enter, true);
  game.key(Key::Enter, false);
  // (PD.EXE's attract state takes a moment to begin the game: its message, a wait and the screen scrolling to the table, 97 frames of
  // Deluxe's, referee: ORACLE start)
  int waited = 0;
  while (game.waiting() && waited < 400) run(game, 1), ++waited;
  CHECK(waited > 60 && waited < 400);
  CHECK(!game.waiting());
  CHECK_EQ(game.players(), 1);
  CHECK_EQ(game.ball(), 1);
}

TEST(dreamsgame_plunger_sends_the_ball_up_the_table) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams, table);
    DreamsGame game(data, setup());
    game.key(Key::F1, true);
    game.key(Key::F1, false);
    run(game, 600);  // the jingles, and the ball waiting in its lane
    const auto ballY = [&] { return game.memory().w(0x9c29 + 1) >> 2; };
    const auto before = ballY();
    game.key(Key::ArrowDown, true);
    run(game, 70);
    game.key(Key::ArrowDown, false);
    run(game, 240);
    std::printf("  table %d: the ball went from %d to %d\n", table + 1, before, ballY());
    CHECK(ballY() != before);
    CHECK(!game.waiting());
  }
}

TEST(dreamsgame_games_score_and_come_to_an_end) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams, table);
    int ended = 0;
    long long best = 0;
    Feel felt;
    const unsigned games = table == 3 ? 10 : 4;
    for (unsigned seed = 1; seed <= games; ++seed) {
      DreamsGame game(data, setup(3));
      std::mt19937 rng(seed);
      run(game, 30);
      game.key(Key::F2, true);  // two players
      game.key(Key::F2, false);
      bool began = false, named = false;
      for (int frame = 0; frame < 60 * 60 * 25; ++frame) {
        if (frame % 90 == 0) game.key(Key::ArrowDown, true);
        if (frame % 90 == 45) game.key(Key::ArrowDown, false);
        if (rng() % 12 == 0) game.key(Key::ShiftLeft, rng() & 1);
        if (rng() % 12 == 0) game.key(Key::ShiftRight, rng() & 1);
        if (frame % 600 == 599) game.key(Key::Space, true);
        if (frame % 600 == 2) game.key(Key::Space, false);
        if (game.askingName()) {
          for (const Key k : {Key::A, Key::B, Key::C, Key::Enter}) game.key(k, true), game.key(k, false);
          named = true;
        }
        game.frame();
        game.noSound();
        const Feel now = game.takeFeel();
        felt.bumper |= now.bumper, felt.sling |= now.sling, felt.flipper |= now.flipper;
        felt.launch |= now.launch, felt.nudge |= now.nudge, felt.drain |= now.drain;
        began = began || !game.waiting();
        if (began && game.waiting()) {
          ++ended;
          break;
        }
      }
      const long long one = number(game.boardGame().scores[0]);
      best = std::max(best, one);
      std::printf("  seed %u: ended %d, named %d, best scores' first %lld\n", seed, game.waiting(), named, number(game.highScores()[0].score));
    }
    CHECK_EQ(ended, static_cast<int>(games));
    std::printf("  table %d felt: bumper %d sling %d flipper %d launch %d nudge %d drain %d\n", table + 1, felt.bumper, felt.sling, felt.flipper, felt.launch,
                felt.nudge, felt.drain);
    CHECK(felt.flipper);
    CHECK(felt.launch);
    CHECK(felt.drain);
  }
}

TEST(dreamsgame_a_score_good_enough_asks_for_a_name_and_keeps_it) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  DreamsGame game(data, setup(3));
  std::mt19937 rng(7);
  game.key(Key::Enter, true);
  game.key(Key::Enter, false);
  bool asked = false;
  for (int frame = 0; frame < 60 * 60 * 25 && !(asked && game.waiting()); ++frame) {
    if (frame % 90 == 0) game.key(Key::ArrowDown, true);
    if (frame % 90 == 45) game.key(Key::ArrowDown, false);
    if (rng() % 12 == 0) game.key(Key::ShiftLeft, rng() & 1);
    if (rng() % 12 == 0) game.key(Key::ShiftRight, rng() & 1);
    if (game.askingName() && !asked) {
      asked = true;
      for (const Key k : {Key::Z, Key::E, Key::D, Key::Enter}) game.key(k, true), game.key(k, false);
    }
    game.frame();
    game.noSound();
  }
  CHECK(asked);
  CHECK(game.waiting());
  CHECK(game.highScoresChanged());
  const HighScores best = game.highScores();
  CHECK(number(best[0].score) > 0);
  CHECK_EQ(static_cast<int>(best[0].name[0]), static_cast<int>('Z'));
}

// With the anthology's long list on, a score that takes no place among the four is still asked a name for, if it is above
// the list's floor; the four are left as they were, and the recording has the letters. Without a floor the game is PD.EXE's.
TEST(dreamsgame_a_score_below_the_four_asks_a_name_only_with_a_floor) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  for (const bool withFloor : {false, true}) {
    DreamsGame::Setup s = setup(3);
    for (HighScore& h : s.highScores) h = {Bcd::of("99999999999"), {'T', 'O', 'P'}};  // (nothing a game plays reaches these)
    if (withFloor) s.longFloor = Bcd{};
    DreamsGame game(data, s);
    std::mt19937 rng(7);
    game.key(Key::Enter, true);
    game.key(Key::Enter, false);
    bool asked = false;
    for (int frame = 0; frame < 60 * 60 * 25 && !(asked && game.waiting()) && !(game.waiting() && frame > 600); ++frame) {
      if (frame % 90 == 0) game.key(Key::ArrowDown, true);
      if (frame % 90 == 45) game.key(Key::ArrowDown, false);
      if (rng() % 12 == 0) game.key(Key::ShiftLeft, rng() & 1);
      if (rng() % 12 == 0) game.key(Key::ShiftRight, rng() & 1);
      if (game.askingName() && !asked) {
        asked = true;
        for (const Key k : {Key::Z, Key::E, Key::D, Key::Enter}) game.key(k, true), game.key(k, false);
      }
      game.frame();
      game.noSound();
    }
    CHECK_EQ(asked, withFloor);
    CHECK(game.waiting());
    CHECK(!game.highScoresChanged());  // the four are not touched
    CHECK(game.highScores()[3].name == (std::array<u8, 3>{'T', 'O', 'P'}));
    const DreamsRecording& r = game.played();
    CHECK(r.longFloor.has_value() == withFloor);
    CHECK(!r.games.empty());
    if (withFloor && !r.games.empty() && !r.games[0].names.empty())
      CHECK(r.games[0].names[0] == (std::array<u8, 3>{'Z', 'E', 'D'}));
    else if (withFloor)
      CHECK(false);
    // a recording with the floor is kept and read back whole
    const auto back = DreamsRecording::load(r.save());
    CHECK(back && back->longFloor.has_value() == withFloor && back->games == r.games);
  }
}

// With the Amiga option a table plays as the Amiga's does: the ball still leaves its lane and goes
// up the table, and the third press of the nudge key tilts it.
TEST(dreamsgame_amiga_mode_plays_and_tilts_on_the_third_nudge) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  DreamsGame::Setup s = setup();
  s.options.amiga = true;
  DreamsGame game(data, s);
  game.key(Key::F1, true);
  game.key(Key::F1, false);
  run(game, 600);
  const auto ballY = [&] { return game.memory().w(0x9c29 + 1) >> 2; };
  game.key(Key::ArrowDown, true);
  run(game, 60);
  game.key(Key::ArrowDown, false);
  int highest = ballY();
  for (int i = 0; i < 200; ++i) run(game, 1), highest = std::min(highest, ballY());
  CHECK(highest < 250);
  for (int n = 1; n <= 3; ++n) {
    CHECK(game.memory().b(0x8e93) != 0xff);  // not before the third
    game.key(Key::Space, true);
    run(game, 3);
    game.key(Key::Space, false);
    run(game, 3);
  }
  CHECK_EQ(game.memory().b(0x8e93), 0xff);
}

// An NTSC Amiga makes 240 moves of the ball a second where a PAL one makes 200: the same plunger
// pull takes the ball further in the same frames.
TEST(dreamsgame_amiga_ntsc_moves_the_ball_a_fifth_faster_than_pal) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  int risen[2] = {0, 0};
  for (int ntsc = 0; ntsc < 2; ++ntsc) {
    DreamsGame::Setup s = setup();
    s.options.amiga = true;
    s.options.ntsc = ntsc != 0;
    DreamsGame game(data, s);
    game.key(Key::F1, true);
    game.key(Key::F1, false);
    run(game, 600);
    const int start = game.memory().w(0x9c29 + 1) >> 2;
    game.key(Key::ArrowDown, true);
    run(game, 60);
    game.key(Key::ArrowDown, false);
    run(game, 20);
    risen[ntsc] = start - (game.memory().w(0x9c29 + 1) >> 2);
  }
  std::printf("  risen in 20 frames: PAL %d, NTSC %d\n", risen[0], risen[1]);
  CHECK(risen[1] > risen[0]);
}

// A ball lost pays its bonus, times the multiplier, into the score, and goes on to the next ball.
TEST(dreamsgame_a_lost_ball_pays_its_bonus_times_the_multiplier) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  const int multipliers[2] = {1, 3};
  long long gain[2] = {0, 0};
  for (int which = 0; which < 2; ++which) {
    DreamsGame game(data, setup());
    game.key(Key::F1, true);
    game.key(Key::F1, false);
    run(game, 600);
    game.key(Key::ArrowDown, true);
    run(game, 60);
    game.key(Key::ArrowDown, false);
    run(game, 300);
    CHECK_EQ(game.ball(), 1);
    dreams::PdMemory& m = game.memory();
    const u16 record = m.w(0x64e0);
    for (u16 i = 0; i < 8; ++i) m.b(static_cast<u16>(record + 8 + i), 0);
    m.b(static_cast<u16>(record + 9), 0x25);  // a bonus
    m.b(0x8f71, static_cast<u8>(multipliers[which]));
    m.b(0x8f6f, 0);  // (not held)
    m.b(0x8f94, 0xff);  // the ball drains
    const long long before = number(game.score(0));
    for (int i = 0; i < 60 * 90 && game.ball() == 1; ++i) run(game, 1);
    CHECK_EQ(game.ball(), 2);
    gain[which] = number(game.score(0)) - before;
  }
  std::printf("  bonus paid: x1 %lld, x3 %lld\n", gain[0], gain[1]);
  CHECK(gain[0] > 0);
  CHECK_EQ(gain[1], gain[0] * 3);
}

// The redrawn pictures: with the flippers' own pictures the frame has the playfield mapped, the
// two flippers turned as far as they are swung, and the ball where the original draws it (to a dot).
TEST(dreamsgame_draws_the_redrawn_pictures_where_the_original_draws_them) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  DreamsGame game(data, setup());
  game.ballTrail = false;
  game.key(Key::F1, true);
  game.key(Key::F1, false);
  run(game, 600);
  std::vector<u8> pixels(static_cast<std::size_t>(320) * static_cast<std::size_t>(game.screenHeight()));
  std::vector<Rgb> colours(256);
  HdFrame hd;
  hd.ownSprites = 3;
  game.draw(pixels.data(), colours.data(), &hd);
  CHECK(hd.used != 0);
  CHECK_EQ(hd.sprites.size(), std::size_t{3});  // two flippers and the ball in its lane
  if (hd.sprites.size() != 3) return;
  CHECK(std::abs(hd.sprites[0].angle) < 0.01f && std::abs(hd.sprites[1].angle) < 0.01f);  // at rest
  CHECK(hd.sprites[0].pivotFrameX < hd.sprites[1].pivotFrameX);
  CHECK(hd.sprites[2].pivotFrameX > 290);  // the lane, on the right
  game.key(Key::ShiftLeft, true);
  game.key(Key::ShiftRight, true);
  run(game, 12);
  HdFrame inLane;
  inLane.ownSprites = 3;
  game.draw(pixels.data(), colours.data(), &inLane);
  CHECK(std::abs(inLane.sprites[0].angle) < 0.01f && std::abs(inLane.sprites[1].angle) < 0.01f);  // the flippers are off while the ball waits in the lane (pd:054b)
  game.key(Key::ShiftLeft, false);
  game.key(Key::ShiftRight, false);
  game.key(Key::ArrowDown, true);  // the ball is let go, and the flippers work
  run(game, 40);
  game.key(Key::ArrowDown, false);
  run(game, 200);
  game.key(Key::ShiftLeft, true);
  game.key(Key::ShiftRight, true);
  run(game, 12);
  HdFrame raised;
  raised.ownSprites = 3;
  game.draw(pixels.data(), colours.data(), &raised);
  CHECK(raised.sprites[0].angle < -0.5f);  // the left one's far end goes up
  CHECK(raised.sprites[1].angle > 0.5f);   // and the right one's
}

TEST(dreamsgame_plunger_is_pd_exes_spring_and_moves_down_as_it_is_drawn_back) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams, table);
    CHECK_EQ(data.plunger().width, 9);  // (pd:7caa's sprite: 9 by 22 dots, from ds:7ec1)
    CHECK_EQ(data.plunger().height, 22);
    DreamsGame game(data, setup());
    game.key(Key::F1, true);
    game.key(Key::F1, false);
    run(game, 380 + 120);  // (the game begins a moment after the key: its message and the screen scrolling to the table)
    CHECK_EQ(game.memory().w(0x7cac), 304);  // (where pd:0731 puts it)
    const int rest = game.memory().w(0x7cae);
    game.key(Key::ArrowDown, true);
    run(game, 24);
    CHECK_EQ(game.memory().w(0x7cac), 304);
    CHECK(game.memory().w(0x7cae) > rest);
  }
}

namespace {

/// A player who mashes the keys at random (the same every time for a seed): serves, flips, nudges and
/// pauses, and types a name when one is asked for, until the game is over.
DreamsRecording botGame(const DreamsData& data, DreamsGame::Setup s, unsigned seed, int cap = 250000) {
  DreamsGame game(data, s);
  std::mt19937 dice(seed);
  static constexpr Key kKeys[] = {Key::ShiftLeft, Key::ShiftRight, Key::ShiftLeft, Key::ShiftRight, Key::Space, Key::ArrowDown, Key::ArrowDown};
  game.key(Key::Enter, true);
  game.key(Key::Enter, false);
  bool held[std::size(kKeys)] = {};
  for (int f = 0; f < cap && game.played().games.empty(); ++f) {
    if (game.askingName()) {
      if (f % 7 == 0) {
        const Key letter = static_cast<Key>(static_cast<int>(Key::A) + static_cast<int>(dice() % 26));
        game.key(dice() % 5 == 0 ? Key::Enter : letter, true);
      }
    } else if (dice() % 9 == 0) {
      const std::size_t i = dice() % std::size(kKeys);
      held[i] = !held[i];
      game.key(kKeys[i], held[i]);
    } else if (dice() % 900 == 0) {
      game.key(Key::P, true), game.key(Key::P, false);
      game.frame();
      game.key(Key::P, true), game.key(Key::P, false);
    }
    game.frame(), game.noSound();
  }
  return game.played();
}

}  // namespace

TEST(dreamsgame_a_recorded_game_plays_again_to_the_same_scores) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams, table);
    for (const u8 rules : {u8{1}, u8{2}}) {
      DreamsGame::Setup s = setup(2);
      s.options.dreamsRules = rules;
      const DreamsRecording played = botGame(data, s, static_cast<unsigned>(table * 10 + rules));
      CHECK_EQ(played.games.size(), std::size_t{1});
      CHECK(!played.events.empty());
      const auto loaded = DreamsRecording::load(played.save());
      CHECK(loaded.has_value());
      if (!loaded) continue;
      CHECK(loaded->events == played.events);
      CHECK(loaded->games == played.games);
      const DreamsRecording again = replay(data, *loaded);
      CHECK(again.games == played.games);
      CHECK(again.events == played.events);
      CHECK(again.frames == played.frames);
      std::printf("  table %d, rules %d: %zu keys, %u frames, score %lld\n", table + 1, rules, played.events.size(), played.frames,
                  played.games.empty() || played.games[0].scores.empty() ? 0 : number(played.games[0].scores[0]));
    }
  }
}

// The games kept in tests/recordings/dreams must play again to the same end, whatever is changed in
// how the tables play. (ENCORE_WRITE_DREAMS=<folder> makes new ones of the bot's games, to be kept.)
TEST(kept_dreams_recordings_play_again_exactly) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  if (const char* out = std::getenv("ENCORE_WRITE_DREAMS")) {
    std::filesystem::create_directories(out);
    for (int table = 0; table < 4; ++table) {
      const DreamsData data = DreamsData::load(dreams, table);
      for (const u8 rules : {u8{1}, u8{2}}) {
        DreamsGame::Setup s = setup(3);
        s.options.dreamsRules = rules;
        const DreamsRecording r = botGame(data, s, static_cast<unsigned>(100 + table * 10 + rules));
        const std::string name = r.fileName("bot");
        const Bytes bytes = r.save();
        CHECK(file::writeAll(std::filesystem::path(out) / (name.substr(0, name.size() - 4) + "-" + (rules == 1 ? "1993" : "DELUXE") + ".RPL"), bytes));
      }
    }
  }
  const auto dir = std::filesystem::path(ENCORE_SOURCE_DIR) / "tests" / "recordings" / "dreams";
  if (!std::filesystem::exists(dir)) return;
  int played = 0;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    if (entry.path().extension() != ".RPL") continue;
    const auto bytes = file::readAll(entry.path());
    const auto kept = bytes ? DreamsRecording::load(*bytes) : std::nullopt;
    CHECK(kept.has_value());
    if (!kept) continue;
    const DreamsData data = DreamsData::load(dreams, kept->table);
    const DreamsRecording again = replay(data, *kept);
    std::printf("  %s\n", entry.path().filename().string().c_str());
    CHECK(again.games == kept->games);
    CHECK(again.events == kept->events);
    CHECK(again.frames == kept->frames);
    ++played;
  }
  CHECK(played == 8);
}

TEST(dreamsgame_a_game_without_its_flipper_keys_plays_out_differently) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 1);
  bool differs = false;
  for (unsigned seed = 21; seed < 27 && !differs; ++seed) {  // (a game whose flippers all come while the ball waits in the lane would play the same: they are off there)
    DreamsRecording played = botGame(data, setup(2), seed);
    CHECK_EQ(played.games.size(), std::size_t{1});
    if (played.games.size() != 1) return;
    std::erase_if(played.events, [](const Recording::Event& e) { return e.key() == Key::ShiftLeft || e.key() == Key::ShiftRight; });
    const DreamsRecording again = replay(data, played);
    differs = again.games.empty() || again.games[0].scores != played.games[0].scores || again.games[0].endFrame != played.games[0].endFrame;
  }
  CHECK(differs);
}

TEST(dreamsrecording_refuses_what_is_not_one) {
  CHECK(!DreamsRecording::load({}).has_value());
  const Bytes junk = {'P', 'D', 'R', 'P', 9, 9, 9};
  CHECK(!DreamsRecording::load(junk).has_value());
  DreamsRecording r;
  r.events.push_back({3, Recording::Event::Kind::KeyDown, static_cast<u32>(Key::Enter)});
  Bytes b = r.save();
  CHECK(DreamsRecording::load(b).has_value());
  b.push_back(0);  // (more than it has)
  CHECK(!DreamsRecording::load(b).has_value());
  b.resize(b.size() - 3);
  CHECK(!DreamsRecording::load(b).has_value());
}

// With no game on, Escape asks first, as PD.EXE does: on a waiting table and over the final scores.
TEST(dreamsgame_asks_before_a_table_is_left) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams, table);
    DreamsGame game(data, setup());
    const auto tap = [&](Key k) { game.key(k, true), game.key(k, false), run(game, 2); };
    const auto leaves = [&] {
      run(game, 200);
      return game.left();
    };
    run(game, 100);
    tap(Key::Escape);
    CHECK(game.askingQuit() && !leaves());
    CHECK(game.display().find("REALLY QUIT? Y OR N") != std::string::npos);
    tap(Key::N);
    CHECK(!game.askingQuit() && game.waiting() && !leaves());
    game.padText = PadStyle::Xbox;
    tap(Key::Escape);
    CHECK(game.display().find("REALLY QUIT? A OR B") != std::string::npos);
    tap(Key::Escape);  // (a second Escape is no, as in a game)
    CHECK(!game.askingQuit() && !leaves());
    game.padText = PadStyle::Keys;
    tap(Key::Enter);
    run(game, 5);
    CHECK(game.waiting());  // (a game chosen in the attract mode begins after its message, as PD.EXE's does: docs/dreams-flow.md)
    run(game, 150);
    CHECK(!game.waiting());
    DreamsGame other(data, setup());
    run(other, 100);
    other.key(Key::Escape, true), other.key(Key::Escape, false), run(other, 2);
    other.key(Key::Y, true), other.key(Key::Y, false), run(other, 200);
    CHECK(other.left());
  }
}

// As Pinball Fantasies' does: the question in a game gives the game up and the table waits for another; the next question leaves.
TEST(dreamsgame_gives_a_game_up_on_the_question_and_leaves_on_the_next) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  DreamsGame game(data, setup());
  const auto tap = [&](Key k) { game.key(k, true), game.key(k, false), run(game, 2); };
  run(game, 100);
  tap(Key::Enter);
  run(game, 400);
  CHECK(!game.waiting());  // a game is on
  tap(Key::Escape);
  CHECK(game.askingQuit());
  tap(Key::Y);
  run(game, 200);
  CHECK(game.waiting() && !game.left() && !game.paused() && game.dreamsRecording()->games.empty());
  tap(Key::Escape);
  CHECK(game.askingQuit());
  tap(Key::Y);
  run(game, 200);
  CHECK(game.left());
}

TEST(dreamsgame_asks_before_a_table_is_left_over_the_final_scores) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  DreamsGame game(data, setup(3));
  std::mt19937 rng(1);
  game.key(Key::Enter, true), game.key(Key::Enter, false);
  for (int frame = 0; frame < 60 * 60 * 25 && game.probe() != DreamsGame::Probe::Over; ++frame) {
    if (frame % 90 == 0) game.key(Key::ArrowDown, true);
    if (frame % 90 == 45) game.key(Key::ArrowDown, false);
    if (rng() % 12 == 0) game.key(Key::ShiftLeft, rng() & 1);
    if (rng() % 12 == 0) game.key(Key::ShiftRight, rng() & 1);
    if (game.askingName())
      for (const Key k : {Key::A, Key::B, Key::C, Key::Enter}) game.key(k, true), game.key(k, false);
    run(game, 1);
  }
  CHECK(game.probe() == DreamsGame::Probe::Over);
  const auto tap = [&](Key k) { game.key(k, true), game.key(k, false), run(game, 2); };
  tap(Key::Escape);
  run(game, 2000);  // (the scores wait with the question)
  CHECK(game.askingQuit() && !game.left() && game.probe() == DreamsGame::Probe::Over);
  tap(Key::N);
  CHECK(!game.askingQuit() && !game.left());
  tap(Key::Escape);
  tap(Key::Y);
  run(game, 200);
  CHECK(game.left());
}

// PD.EXE does not draw the ball while a ball is served until the intro's waits are over (Deluxe's pd:053a, fifteen
// frames before the lane): the ball is not on the screen for the first four seconds of the serve, then is.
TEST(dreamsgame_draws_the_served_ball_only_when_the_intro_is_over) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  DreamsGame game(data, setup());
  game.probeStart(1);
  if (!game.memory().deluxe) return;  // (1993's serve draws it from the start)
  run(game, 10);
  CHECK(!game.ballDrawn());
  run(game, 60 * 4);
  CHECK(!game.ballDrawn() && game.probe() == DreamsGame::Probe::Intro);
  for (int f = 0; f < 600 && game.probe() != DreamsGame::Probe::Lane; ++f) run(game, 1);
  CHECK(game.probe() == DreamsGame::Probe::Lane);
  CHECK(game.ballDrawn());
}

// Waiting in the lane the plunger's spring moves the ball a third of a dot and back; PD.EXE draws whole dots, so nothing
// shakes there, and neither may the redrawn ball.
TEST(dreamsgame_does_not_shake_the_ball_waiting_in_the_lane) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 0);
  DreamsGame game(data, setup());
  game.probeStart(1);
  for (int f = 0; f < 900 && game.probe() != DreamsGame::Probe::Lane; ++f) run(game, 1);
  CHECK(game.probe() == DreamsGame::Probe::Lane);
  run(game, 60);
  const auto still = game.fineBall();
  for (int f = 0; f < 120; ++f) {
    run(game, 1);
    CHECK(game.fineBall() == still);
  }
}

// PD.EXE's level byte for a ball up on the ramps is 0xc0 in 1993's and 0xff in Deluxe's: the ball up a ramp is drawn above
// the artwork on both, and not hidden by the ramp it is on.
TEST(dreamsgame_draws_the_ball_up_a_ramp_on_both_releases) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const auto dir = std::filesystem::path(ENCORE_SOURCE_DIR) / "tests" / "recordings" / "dreams";
  if (!std::filesystem::exists(dir)) return;
  int rampFrames = 0;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    if (entry.path().extension() != ".RPL") continue;
    const auto bytes = file::readAll(entry.path());
    const auto kept = bytes ? DreamsRecording::load(*bytes) : std::nullopt;
    if (!kept) continue;
    const DreamsData data = DreamsData::load(dreams, kept->table);
    DreamsGame::Setup s;
    s.options.balls = kept->balls, s.options.ballSpeed = kept->ballSpeed, s.options.dreamsRules = kept->rules;
    s.highScores = kept->highScores;
    DreamsGame game(data, s);
    std::size_t next = 0;
    for (u32 f = 0; f < kept->frames && !game.left(); ++f) {
      for (; next < kept->events.size() && kept->events[next].frame == f; ++next) game.key(kept->events[next].key(), kept->events[next].down());
      game.frame();
      const u8 level = game.memory().b(0x7c4b);
      CHECK(game.ballOnRamps() == (level >= 0xc0));
      rampFrames += level >= 0xc0;
    }
  }
  CHECK(rampFrames > 0);  // (some kept game does go up a ramp)
}

// Pinball Dreams 2's kept games play again to the same end as well: two of the bot's on each table. (ENCORE_WRITE_DREAMS2=<folder>
// makes new ones, to be kept.)
TEST(kept_dreams_2_recordings_play_again_exactly) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  if (!dreams2) return;
  if (const char* out = std::getenv("ENCORE_WRITE_DREAMS2")) {
    std::filesystem::create_directories(out);
    for (int table = 0; table < 4; ++table) {
      const DreamsData data = DreamsData::load(dreams2, table);
      for (const unsigned which : {1u, 2u}) {
        const DreamsRecording r = botGame(data, setup(3), 200 + static_cast<unsigned>(table) * 10 + which);
        const std::string name = r.fileName("bot");
        CHECK(file::writeAll(std::filesystem::path(out) / (name.substr(0, name.size() - 4) + "-PD2-" + std::to_string(which) + ".RPL"), r.save()));
      }
    }
  }
  const auto dir = std::filesystem::path(ENCORE_SOURCE_DIR) / "tests" / "recordings" / "dreams2";
  if (!std::filesystem::exists(dir)) return;
  int played = 0;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    if (entry.path().extension() != ".RPL") continue;
    const auto bytes = file::readAll(entry.path());
    const auto kept = bytes ? DreamsRecording::load(*bytes) : std::nullopt;
    CHECK(kept.has_value());
    if (!kept) continue;
    CHECK(kept->table >= 4 && kept->table < 8);
    const DreamsData data = DreamsData::load(dreams2, kept->table & 3);
    const DreamsRecording again = replay(data, *kept);
    std::printf("  %s\n", entry.path().filename().string().c_str());
    CHECK(again.games == kept->games);
    CHECK(again.events == kept->events);
    CHECK(again.frames == kept->frames);
    ++played;
  }
  CHECK(played == 8);
}
