// What every table does, whichever of the three games it belongs to, checked through `PlayableTable` alone, which is all the app knows of them: the table
// opens waiting for a game; Escape asks whether to leave while it waits and N stays; the start key begins a game; Escape in a game asks, N goes on, Y gives the
// game up and the table waits for another, which it is then not left from; Escape and Y while it waits leave. Each game is tried on one table, with its own files (skipped without them,
// a failure with ENCORE_REQUIRE_DATA, as for the rest).
#include <cstdio>
#include <functional>
#include <memory>
#include <string>

#include "Test.h"
#include "core/File.h"
#include "engine/GameDir.h"
#include "engine/dreams/DreamsGame.h"
#include "engine/game/PlayableTable.h"
#include "engine/game/TableGame.h"
#include "game/IllusionsGame.h"
#include "game/IllusionsPlayer.h"

// (CHECK says where; which game it was is said first)
#define CHECK_MSG(cond, msg) do { const bool ok_ = (cond); if (!ok_) std::printf("  FAILED: %s\n", std::string(msg).c_str()); CHECK(ok_); } while (0)

namespace {
using namespace encore;

struct Made {
  std::unique_ptr<PlayableTable> table;
  std::shared_ptr<void> keep;  // (what the table looks at, kept as long as it)
};

Bytes readGame(const std::string& name) {
  const auto path = file::findCaseInsensitive(test::gameDir(), name);
  return path ? file::readAll(*path).value_or(Bytes{}) : Bytes{};
}

void behaves(const std::string& game, bool asksInGame, const std::function<Made()>& make) {
  Made made = make();
  PlayableTable& t = *made.table;
  const auto run = [&](int frames) {
    for (int i = 0; i < frames; ++i) t.frame(), t.noSound();
  };
  const auto tap = [&](Key k) { t.key(k, true), run(2), t.key(k, false), run(2); };
  const auto until = [&](const std::function<bool()>& done, int frames = 1200) {
    for (int i = 0; i < frames && !done(); ++i) run(1);
    return done();
  };
  run(150);
  CHECK_MSG(t.waiting(), game + ": opens waiting for a game");
  tap(Key::Escape);
  CHECK_MSG(until([&] { return t.askingQuit(); }), game + ": Escape asks while it waits");
  tap(Key::N);
  CHECK_MSG(until([&] { return !t.askingQuit(); }) && t.waiting() && !t.left(), game + ": N stays");
  tap(Key::Enter);
  CHECK_MSG(until([&] { return !t.waiting(); }), game + ": the start key begins a game");
  run(300);
  CHECK_MSG(!t.askingQuit() && !t.left(), game + ": and plays on");
  if (asksInGame) {
    // Escape in a game asks, with the game waiting for the answer; N goes on with it; Y gives it up and the table waits for another (the same on all three:
    // Pinball Fantasies' own Escape ends a game at once, and this version asks first); the next question leaves.
    tap(Key::Escape);
    CHECK_MSG(until([&] { return t.askingQuit(); }), game + ": Escape asks in a game");
    tap(Key::N);
    CHECK_MSG(until([&] { return !t.askingQuit(); }) && !t.waiting() && !t.left(), game + ": N goes on with the game");
    run(120);
    tap(Key::Escape);
    CHECK_MSG(until([&] { return t.askingQuit(); }), game + ": Escape asks again");
    tap(Key::Y);
    CHECK_MSG(until([&] { return t.waiting() && !t.askingQuit(); }, 3000), game + ": Y gives the game up, and the table waits");
    run(600);  // (and stays: it is not left by a fade that was begun)
    CHECK_MSG(t.waiting() && !t.left() && !t.askingQuit(), game + ": still waiting, not left");
  } else {
    tap(Key::Escape);  // the game ended at once
    CHECK_MSG(until([&] { return t.waiting(); }, 3000), game + ": Escape ends the game");
    run(300);
  }
  tap(Key::Escape);
  CHECK_MSG(until([&] { return t.askingQuit(); }), game + ": Escape asks while it waits");
  tap(Key::Y);
  CHECK_MSG(until([&] { return t.left(); }, 3000), game + ": Y leaves");
}
}  // namespace

TEST(every_game_opens_waiting_starts_on_the_start_key_asks_before_a_game_is_given_up_and_leaves_the_same_way) {
  if (test::haveTables()) {
    behaves("Pinball Fantasies", true, [] {
      TableGame::Setup setup;
      setup.picture = false;
      setup.askFirst = true;
      Made m;
      m.table = std::make_unique<TableGame>(readGame("TABLE1.PRG"), readGame("TABLE1.MOD"), 0, setup);
      return m;
    });
  }
  if (test::haveDreams()) {
    behaves("Pinball Dreams", true, [] {
      auto data = std::make_shared<DreamsData>(DreamsData::load(test::dreamsDir(), 0));
      DreamsGame::Setup setup;
      setup.options.balls = 3;
      Made m;
      m.keep = data;
      m.table = std::make_unique<DreamsGame>(*data, setup);
      return m;
    });
  }
  if (test::haveDreams2()) {
    static const char* const kNames[4] = {"Neptune", "Safari", "Revenge of the Robot Warriors", "Stall Turn"};
    for (int table = 0; table < 4; ++table)
      behaves(std::string("Pinball Dreams 2, ") + kNames[table], true, [table] {
        auto data = std::make_shared<DreamsData>(DreamsData::load(test::dreams2Dir(), table));
        DreamsGame::Setup setup;
        setup.options.balls = 3;
        Made m;
        m.keep = data;
        m.table = std::make_unique<DreamsGame>(*data, setup);
        return m;
      });
  }
  if (test::haveIllusions()) {
    behaves("Pinball Illusions", true, [] {
      Made m;
      m.table = std::make_unique<IllusionsGame>(illusionsSnapshot(test::illusionsDir(), 1, {}, 0), IllusionsGame::Setup{});
      return m;
    });
  }
}
