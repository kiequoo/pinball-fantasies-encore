#include <cstring>
// Pinball Dreams 2 (GOG's DREAMS2: PD2.EXE and its four tables), read through the Dreams engine.
// Needs ENCORE_DREAMS2, the folder; without it the tests pass by doing nothing.
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <map>
#include <string>

#include "core/Png.h"
#include "engine/dreams/DreamsData.h"
#include "engine/dreams/PdRules.h"
#include "Test.h"

using namespace encore;

TEST(dreams2_tables_load_with_their_own_palettes_and_flippers) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  if (!dreams2) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams2, table);
    CHECK(data.pd2());
    CHECK_EQ(data.table(), table);
    if (const char* out = std::getenv("ENCORE_DREAMS2_PPM")) {  // (to look at: the picture in its colours)
      std::ofstream f(std::string(out) + "/dreams2-" + std::to_string(table) + ".ppm", std::ios::binary);
      const int width = 320, rows = static_cast<int>(data.picture().size() / 320);
      f << "P6\n" << width << " " << rows << "\n255\n";
      for (std::size_t i = 0; i < data.picture().size(); ++i) {
        const std::size_t c = data.picture()[i] * 3u;
        for (int k = 0; k < 3; ++k) f.put(static_cast<char>(std::min(255, data.palette()[c + k] * 4)));
      }
    }
    const auto left = data.flipperAxis(0), right = data.flipperAxis(1);
    std::printf("  dreams 2 table %d: flippers turn about %d,%d and %d,%d\n", table, left[0], left[1], right[0], right[1]);
  }
}

#include <random>

#include "engine/dreams/DreamsGame.h"

// A bot plays each table for a while: the plunger, the flippers, a nudge now and then. It ends with the program's own
// words on the first handler that is not written yet (a PD2 handler no 1993 table has); several games (seeds) show more.
TEST(dreams2_bot_plays_each_table) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  if (!dreams2) return;
  const int games = std::getenv("DREAMS2_GAMES") ? std::atoi(std::getenv("DREAMS2_GAMES")) : 2;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams2, table);
    std::map<std::string, int> stopped;
    long frames = 0;
    int balls = 0, overs = 0;
    for (int seed = 0; seed < games; ++seed) {
      DreamsGame::Setup setup;
      setup.options.balls = 3;
      DreamsGame game(data, setup);
      game.key(Key::F1, true);
      game.key(Key::F1, false);
      std::mt19937 rng(7 + static_cast<unsigned>(table) * 1000 + static_cast<unsigned>(seed));
      int lastBall = 0;
      try {
        for (int f = 0; f < 60 * 240; ++f, ++frames) {
          if (f % 97 == 0) game.key(Key::ArrowDown, true);
          if (f % 97 == 60) game.key(Key::ArrowDown, false);
          if (f % 11 == 0) game.key(Key::ShiftLeft, rng() % 2), game.key(Key::ShiftRight, rng() % 2);
          game.frame(), game.noSound();
          if (game.ball() != lastBall) ++balls, lastBall = game.ball();
          if (f > 100 && game.waiting()) { ++overs; break; }
        }
      } catch (const std::exception& e) {
        ++stopped[e.what()];
      }
    }
    std::printf("  dreams 2 table %d: %ld frames, %d balls served, %d games over\n", table, frames, balls, overs);
    for (const auto& [what, n] : stopped) std::printf("    %d x %s\n", n, what.c_str());
  }
}

// (to look at a ball: its place every few hundred frames)
TEST(dreams2_ball_trace) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  if (!dreams2 || !std::getenv("DREAMS2_TRACE")) return;
  const int table = std::atoi(std::getenv("DREAMS2_TRACE"));
  const DreamsData data = DreamsData::load(dreams2, table);
  DreamsGame::Setup setup;
  DreamsGame game(data, setup);
  game.key(Key::F1, true);
  game.key(Key::F1, false);
  for (int f = 0; f < 3000; ++f) {
    if (f == 600) game.key(Key::ArrowDown, true);
    if (f == 670) game.key(Key::ArrowDown, false);
    game.frame(), game.noSound();
    if (f % 100 == 0 || (f > 660 && f < 760 && f % 10 == 0))
      std::printf("    f%4d ball (%d,%d) rows %04x %04x\n", f, game.memory().w(0x9c29 + 1) >> 2, game.memory().w(0x9c4c), game.memory().w(0x9c4a), game.memory().w(0x9c4c));
  }
}

// The lamps' lists of each table (and the records' lists) hold together: every chain ends, and each record is a lamp record.
// (DREAMS2_LAMPS=<table> also prints them)
TEST(dreams2_lamp_lists_hold_together) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  if (!dreams2) return;
  int bad = 0;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams2, table);
    dreams::PdMemory m = data.memory();
    dreams::PdRules rules(m);
    rules.setup(table);
    const bool show = std::getenv("DREAMS2_LAMPS") && std::atoi(std::getenv("DREAMS2_LAMPS")) == table;
    for (u16 list = m.w(0x8982); m.w(list) < 0x8000; list = static_cast<u16>(list + 2)) {
      if (show) std::printf("  group %04x -> %04x:", list, m.w(list));
      int n = 0;
      bool ok = true;
      for (u16 lamp = m.w(m.w(list)); lamp != 0; lamp = m.w(static_cast<u16>(lamp + 6)), ++n) {
        const u16 rec = m.w(static_cast<u16>(lamp + 4));
        if (show) std::printf(" [%04x rec %04x]", lamp, rec);
        if (n > 40 || (rec != 0 && (rec < 0x925d || rec >= 0x925d + 0x26 * static_cast<int>(m.w(0x8e96)) || (rec - 0x925d) % 0x26 != 0))) {
          ok = false;
          break;
        }
      }
      if (show) std::printf("\n");
      if (!ok) {
        ++bad;
        std::printf("  table %d: the chain of group %04x is broken after %d lamps\n", table, list, n);
      }
    }
  }
  CHECK_EQ(bad, 0);
}


// (to look at a list of objects: DREAMS2_LIST=<table>:<variable, in hex>)
TEST(dreams2_object_list) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  const char* spec = std::getenv("DREAMS2_LIST");
  if (!dreams2 || !spec) return;
  const int table = std::atoi(spec);
  const u16 list = static_cast<u16>(std::strtol(std::strchr(spec, ':') + 1, nullptr, 16));
  const DreamsData data = DreamsData::load(dreams2, table);
  dreams::PdMemory m = data.memory();
  dreams::PdRules rules(m);
  rules.setup(table);
  std::printf("  [%04x] -> %04x:", list, m.w(list));
  int n = 0;
  for (u16 at = m.w(list); n < 60; at = static_cast<u16>(at + 2), ++n) {
    std::printf(" %04x", m.w(at));
    if (m.w(at) >= 0xff00) break;
  }
  std::printf("\n");
  rules.resetBall();
  for (u16 at = m.w(list), k = 0; k < 40 && m.w(at) < 0xff00; at = static_cast<u16>(at + 2), ++k)
    std::printf("    object %04x type %02x +1 %02x +22 %02x\n", m.w(at), m.b(m.w(at)), m.b(static_cast<u16>(m.w(at) + 1)), m.b(static_cast<u16>(m.w(at) + 0x22)));
}

// (to read words of a table's memory after its set-up: DREAMS2_DUMP=<table>:<first, hex>:<count>)
TEST(dreams2_dump_words) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  const char* spec = std::getenv("DREAMS2_DUMP");
  if (!dreams2 || !spec) return;
  const int table = std::atoi(spec);
  const char* colon = std::strchr(spec, ':');
  const u16 first = static_cast<u16>(std::strtol(colon + 1, nullptr, 16));
  const int count = std::atoi(std::strchr(colon + 1, ':') + 1);
  const DreamsData data = DreamsData::load(dreams2, table);
  dreams::PdMemory m = data.memory();
  dreams::PdRules rules(m);
  rules.setup(table);
  std::printf("  %04x:", first);
  for (int i = 0; i < count; ++i) std::printf(" %04x", m.w(static_cast<u16>(first + 2 * i)));
  std::printf("\n");
}

// A picture of each table in play, to look at (ENCORE_DREAMS2_PPM names the folder to put them in).
TEST(dreams2_draws_each_table_in_play) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  if (!dreams2) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams2, table);
    DreamsGame::Setup setup;
    setup.options.balls = 3;
    DreamsGame game(data, setup);
    game.ballTrail = false;
    game.displaySideways = table % 2 == 1;  // (the dots beside the table: the others' looks)
    game.key(Key::F1, true);
    game.key(Key::F1, false);
    for (int frame = 0; frame < 1000; ++frame) {
      if (frame == 600) game.key(Key::ArrowDown, true);  // the plunger
      if (frame == 670) game.key(Key::ArrowDown, false);
      game.frame();
    }
    std::vector<u8> pixels(static_cast<std::size_t>(320) * static_cast<std::size_t>(game.screenHeight()));
    std::vector<Rgb> colours(256);
    game.draw(pixels.data(), colours.data(), nullptr);
    CHECK(game.screenHeight() > 200);
    if (const char* out = std::getenv("ENCORE_DREAMS2_PPM")) {
      std::ofstream f(std::string(out) + "/play-" + std::to_string(table) + ".ppm", std::ios::binary);
      f << "P6\n320 " << game.screenHeight() << "\n255\n";
      for (u8 p : pixels) {
        const Rgb c = colours[p];
        f.put(static_cast<char>(c.r)).put(static_cast<char>(c.g)).put(static_cast<char>(c.b));
      }
    }
  }
}

// The sounds each table reads out of PD2.EXE: to look at against what the table's module holds.
TEST(dreams2_prints_its_sound_lists) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  if (!dreams2 || !std::getenv("DREAMS2_SOUNDS")) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams2, table);
    const auto& s = data.sounds();
    std::printf("  table %d: main %d period %d\n   jingles", table, s.mainTune, s.period);
    for (u8 v : s.jingles) std::printf(" %d", v);
    std::printf("\n   effects");
    for (u8 v : s.effects) std::printf(" %d", v);
    std::printf("\n   tunes");
    for (u8 v : s.tunes) std::printf(" %d", v);
    std::printf("\n");
  }
}

// (to look at: the same lists of Pinball Dreams 1993's or Deluxe's tables, ENCORE_DREAMS_SOUNDS)
TEST(dreams_prints_its_sound_lists) {
  const char* dreams = std::getenv("ENCORE_DREAMS");
  if (!dreams || !std::getenv("DREAMS_SOUNDS")) return;
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams, table);
    const auto& s = data.sounds();
    std::printf("  table %d: main %d period %d tunes %d %d\n   jingles", table, s.mainTune, s.period, s.tunes[0], s.tunes[1]);
    for (u8 v : s.jingles) std::printf(" %d", v);
    std::printf("\n");
  }
}

// (the flippers' pictures at rest, for the redrawn ones to be made from: DREAMS2_SPRITES=<folder>; writes
// flipper0_left.png / flipper1_right.png with .alpha.png for each table in <folder>/<table>/, and prints where they are)
TEST(dreams2_dump_sprites) {
  const char* dreams2 = std::getenv("ENCORE_DREAMS2");
  const char* out = std::getenv("DREAMS2_SPRITES");
  if (!dreams2 || !out) return;
  static const char* const kNames[4] = {"neptune", "safari", "revenge", "stallturn"};
  for (int table = 0; table < 4; ++table) {
    const DreamsData data = DreamsData::load(dreams2, table);
    const std::filesystem::path dir = std::filesystem::path(out) / kNames[table];
    std::filesystem::create_directories(dir);
    for (int side = 0; side < 2; ++side) {
      const auto& bat = data.bats().at(static_cast<std::size_t>(side)).front();
      std::vector<u8> rgb(static_cast<std::size_t>(bat.width) * bat.height * 3), alpha(rgb.size());
      for (int i = 0; i < bat.width * bat.height; ++i) {
        const u8 p = bat.pixels[static_cast<std::size_t>(i)];
        for (int k = 0; k < 3; ++k) {
          rgb[static_cast<std::size_t>(i) * 3 + static_cast<std::size_t>(k)] = p ? static_cast<u8>(data.palette()[p * 3 + static_cast<std::size_t>(k)] * 255 / 63) : (k == 1 ? 0 : 255);
          alpha[static_cast<std::size_t>(i) * 3 + static_cast<std::size_t>(k)] = p ? 255 : 0;
        }
      }
      const std::string name = side == 0 ? "flipper0_left.png" : "flipper1_right.png";
      writeRgbPng(dir / name, rgb.data(), bat.width, bat.height);
      writeRgbPng(dir / (name + ".alpha.png"), alpha.data(), bat.width, bat.height);
      const auto axis = data.flipperAxis(side);
      std::printf("  %s %s: %dx%d at (%d,%d) axis (%d,%d) -> rectangle x=%d y=%d\n", kNames[table], side == 0 ? "left" : "right", bat.width, bat.height, bat.x, bat.y - 64, axis[0], axis[1],
                  axis[0] - (side == 0 ? 9 : 48), axis[1] - 26);
    }
  }
}
