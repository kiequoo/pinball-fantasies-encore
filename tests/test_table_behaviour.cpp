// What every table does, whichever of the three games it belongs to, checked through `PlayableTable` alone, which is all the app knows of them: the table
// opens waiting for a game; Escape asks whether to leave and N stays; the start key begins a game; Escape and Y in a game give it up and the table waits for
// another, which leaves no recording to keep; Escape and Y while it waits leave. Each game is tried on one table, with its own files (skipped without them,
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

void behaves(const std::string& game, const std::function<Made()>& make) {
  Made made = make();
  PlayableTable& t = *made.table;
  const auto run = [&](int frames) {
    for (int i = 0; i < frames; ++i) t.frame(), t.noSound();
  };
  const auto tap = [&](Key k) { t.key(k, true), run(2), t.key(k, false), run(2); };
  // (Escape in a game pauses it in Pinball Fantasies and Illusions, and a second asks; Pinball Dreams, as PD.EXE does, asks at once)
  const auto ask = [&] {
    for (int presses = 0; presses < 2 && !t.askingQuit(); ++presses) {
      tap(Key::Escape);
      run(30);
    }
    return t.askingQuit();
  };
  const auto until = [&](const std::function<bool()>& done, int frames = 1200) {
    for (int i = 0; i < frames && !done(); ++i) run(1);
    return done();
  };
  run(150);
  CHECK_MSG(t.waiting(), game + ": opens waiting for a game");
  tap(Key::Escape);
  CHECK_MSG(until([&] { return t.askingQuit(); }), game + ": Escape asks");
  tap(Key::N);
  CHECK_MSG(until([&] { return !t.askingQuit(); }) && t.waiting() && !t.left(), game + ": N stays");
  tap(Key::Enter);
  CHECK_MSG(until([&] { return !t.waiting(); }), game + ": the start key begins a game");
  run(300);
  CHECK_MSG(ask(), game + ": Escape asks in a game");
  tap(Key::Y);
  CHECK_MSG(until([&] { return t.waiting() && !t.askingQuit(); }, 3000) && !t.left(), game + ": Y gives the game up, and the table waits");
  CHECK_MSG(ask(), game + ": Escape asks while it waits");
  tap(Key::Y);
  CHECK_MSG(until([&] { return t.left(); }, 3000), game + ": Y leaves");
}
}  // namespace

TEST(every_game_opens_waiting_starts_on_the_start_key_gives_up_and_leaves_the_same_way) {
  if (test::haveTables()) {
    behaves("Pinball Fantasies", [] {
      TableGame::Setup setup;
      setup.picture = false;
      Made m;
      m.table = std::make_unique<TableGame>(readGame("TABLE1.PRG"), readGame("TABLE1.MOD"), 0, setup);
      return m;
    });
  }
  if (test::haveDreams()) {
    behaves("Pinball Dreams", [] {
      auto data = std::make_shared<DreamsData>(DreamsData::load(test::dreamsDir(), 0));
      DreamsGame::Setup setup;
      setup.options.balls = 3;
      Made m;
      m.keep = data;
      m.table = std::make_unique<DreamsGame>(*data, setup);
      return m;
    });
  }
  if (test::haveIllusions()) {
    behaves("Pinball Illusions", [] {
      Made m;
      m.table = std::make_unique<IllusionsGame>(illusionsSnapshot(test::illusionsDir(), 1, {}, 0), IllusionsGame::Setup{});
      return m;
    });
  }
}
