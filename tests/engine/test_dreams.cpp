// Pinball Dreams' tables on this engine. The ball and the rules are PD.EXE's by the referee
// (tools/oracle/dreams.cpp); these see that the engine and they work together.
// Needs TABLE1.PRG and TABLE1.MOD (GameDir.h) and Pinball Dreams' files (ENCORE_DREAMS);
// skipped without them.
#include <algorithm>
#include <cstdlib>
#include <random>
#include <utility>

#include "GameDir.h"
#include "Test.h"
#include "core/File.h"
#include "engine/dreams/DreamsData.h"
#include "engine/dreams/PdRules.h"
#include "engine/game/TableGame.h"
#include "engine/table/Engine.h"

using namespace encore;

// Where a flipper turns about comes from PD.EXE's pictures of it (it has no axis of its own).
// Ignition's and Steel Wheel's were checked in play; Beat Box, Steel Wheel and Nightmare share the
// same pictures at the same places.
TEST(dreams_flippers_turn_about_where_their_pictures_say) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams, table);
    const auto left = data.flipperAxis(0), right = data.flipperAxis(1);
    std::printf("  table %d: left %d,%d right %d,%d\n", table + 1, left[0], left[1], right[0], right[1]);
    CHECK_EQ(left[0], table == 0 ? 89 : 92);
    CHECK_EQ(right[0], table == 0 ? 200 : 204);
    CHECK_EQ(left[1], table == 0 ? 460 : 471);
    CHECK_EQ(right[1], table == 0 ? 460 : 471);
  }
}

// An object that counts the bonus into the score (pd:3f53) does it once: the program's turn for a
// running object ends when the count is over. It must not start again, paying the bonus over and
// over (Nightmare's object at 317Ch, which a ball reaches rarely, did that).
TEST(dreams_bonus_counted_into_the_score_is_paid_once) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const DreamsData data = DreamsData::load(dreams, 3);
  dreams::PdMemory memory = data.memory();
  dreams::PdRules rules(memory);
  rules.setup(3);
  rules.newGame();
  const u16 player = memory.w(dreams::at::playerRecord);
  memory.b(static_cast<u16>(player + dreams::at::bonus + 1), 0x25);  // 25000 of bonus
  memory.w(dreams::at::eventTop, static_cast<u16>(dreams::at::eventStack + 4));
  memory.w(dreams::at::eventStack, 0);
  memory.w(static_cast<u16>(dreams::at::eventStack + 2), 0x317c);
  int counts = 0;
  bool was = false;
  for (int frame = 0; frame < 3000; ++frame) {
    rules.frame();
    if (rules.busy() && !was) ++counts;
    was = rules.busy();
  }
  CHECK_EQ(counts, 1);
}

// A table's lamps, for its redrawn pictures: a lamp is a colour from 40h and each has an unlit and
// a lit value, the lit ones from PD.EXE. Nightmare has 62, the dots they cover are the picture's
// own, and every lit colour is a colour (not left empty) that differs from the unlit.
TEST(dreams_lamps_are_the_pictures_colours_from_40h_with_a_lit_value_each) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams) return;
  const int lamps[4] = {61, 46, 51, 62};
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams, table);
    const TableScreen::DreamsLamps& l = data.lamps();
    CHECK_EQ(l.table, table);
    CHECK_EQ(static_cast<int>(l.unlit.size()), lamps[table] * 3);
    CHECK_EQ(static_cast<int>(l.lit.size()), lamps[table] * 3);
    CHECK_EQ(l.areas.size(), data.picture().size());
    int differ = 0;
    for (int i = 0; i < lamps[table]; ++i)
      for (int part = 0; part < 3; ++part)
        if (l.lit[static_cast<std::size_t>(i * 3 + part)] != l.unlit[static_cast<std::size_t>(i * 3 + part)]) {
          ++differ;
          break;
        }
    // (nearly every lamp lights to a colour of its own)
    CHECK(differ > lamps[table] * 3 / 4);
    // no dot is a lamp that does not exist, and the lamps do not all vanish
    const int top = *std::max_element(l.areas.begin(), l.areas.end());
    CHECK(top >= 1 && top <= lamps[table]);
  }
}
