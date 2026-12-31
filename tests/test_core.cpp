// Pure-logic tests that need no game files.
#include "gfx/DotRaster.h"
#include "gfx/Layout.h"
#include "Test.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "core/Bcd.h"
#include "core/DataMove.h"
#include "core/File.h"
#include "core/Log.h"
#include "core/Sha256.h"

using namespace encore;

TEST(bcd_arithmetic) {
  CHECK(Bcd::of("999") + Bcd::of("1") == Bcd::of("1000"));
  CHECK(Bcd::of("1250") * 4 == Bcd::of("5000"));
  CHECK(Bcd::of("123").leadingZeros() == 9);
  CHECK(Bcd::kZero.isZero());
  const auto a = Bcd::of("1030060").toAscii();
  CHECK(std::string(a.begin(), a.end()) == "     1030060");
  const auto z = Bcd::kZero.toAscii();
  CHECK(std::string(z.begin(), z.end()) == "           0");
  CHECK(Bcd::of("50000000") > Bcd::of("25000000"));
}

TEST(sha256_known_vectors) {
  const std::string abc = "abc";
  CHECK_EQ(sha256Hex(ByteView(reinterpret_cast<const u8*>(abc.data()), abc.size())),
           std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
  CHECK_EQ(sha256Hex(ByteView()), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
}

// SDL gives folders, dropped files and the command line as UTF-8 text, and the game makes paths
// of it as text: a file named so is the file named so in UTF-8. On Windows that holds only with
// the program's manifest (packaging/windows/utf8.manifest); without it the text is read in the
// language's code page, and C:\Users\José is not found.
TEST(utf8_text_names_the_file_it_says) {
  const std::string name = "Jos\xc3\xa9-\xc3\xb1-\xe6\xb5\x8b\xe8\xaf\x95";  // José-ñ-测试
  const std::u8string name8(reinterpret_cast<const char8_t*>(name.data()), name.size());
  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / "encore-utf8-test";
  std::filesystem::create_directories(dir, ec);
  const std::filesystem::path fromText = dir / std::filesystem::path(name.c_str());
  CHECK(fromText == dir / std::filesystem::path(name8));
  const std::string body = "hello";
  CHECK(file::writeAll(fromText, ByteView(reinterpret_cast<const u8*>(body.data()), body.size())));
  CHECK(std::filesystem::exists(dir / std::filesystem::path(name8)));
  std::filesystem::remove_all(dir, ec);
}

// --- the game's things moved between their two homes (core/DataMove.h)

namespace {

namespace fs = std::filesystem;

/// A folder with the game's things in it, in little: files, folders and one that is not the
/// game's (and stays).
void makeTree(const fs::path& dir) {
  std::error_code ec;
  fs::remove_all(dir, ec);
  for (const char* sub : {"art/1", "replays/outbox", "FANTASY", "backup"}) fs::create_directories(dir / sub, ec);
  const auto put = [&](const char* name, std::size_t size) {
    const std::vector<u8> bytes(size, static_cast<u8>(size));
    CHECK(file::writeAll(dir / name, ByteView(bytes.data(), bytes.size())));
  };
  put("PINBALL.CFG", 6);
  put("table1.hi", 64);  // (as the DOS game would leave it, in its own case)
  put("online.txt", 65);
  put("art/1/x.png", 3000);
  put("art/set.txt", 10);
  put("replays/outbox/a.rpl", 700);
  put("FANTASY/TABLE1.PRG", 5000);
  put("backup/keep.txt", 7);
}

/// Every file under a folder, by its path within it, with its size.
std::map<std::string, std::uintmax_t> snapshot(const fs::path& dir) {
  std::map<std::string, std::uintmax_t> files;
  std::error_code ec;
  if (!fs::exists(dir, ec)) return files;
  for (const auto& entry : fs::recursive_directory_iterator(dir, ec))
    if (entry.is_regular_file(ec)) files[entry.path().lexically_relative(dir).generic_string()] = entry.file_size(ec);
  return files;
}

const fs::path kFrom = fs::temp_directory_path() / "encore-move-from", kTo = fs::temp_directory_path() / "encore-move-to";
const std::map<std::string, std::uintmax_t> kGameFiles = {
    {"PINBALL.CFG", 6}, {"table1.hi", 64}, {"online.txt", 65}, {"art/1/x.png", 3000}, {"art/set.txt", 10},
    {"replays/outbox/a.rpl", 700}, {"FANTASY/TABLE1.PRG", 5000}};

void cleanUp() {
  std::error_code ec;
  fs::remove_all(kFrom, ec);
  fs::remove_all(kTo, ec);
}

}  // namespace

TEST(the_games_things_move_there_and_back) {
  makeTree(kFrom);
  CHECK_EQ(dataSize(kFrom), std::uintmax_t{6 + 64 + 65 + 3000 + 10 + 700 + 5000});
  int commits = 0;
  std::uintmax_t told = 0;
  const MoveReport there = moveData(kFrom, kTo, [&] { ++commits; return std::string(); }, [&](std::uintmax_t done) { told = done; });
  CHECK(there.ok);
  CHECK_EQ(commits, 1);
  CHECK_EQ(told, dataSize(kTo));
  CHECK(snapshot(kTo) == kGameFiles);
  CHECK((snapshot(kFrom) == std::map<std::string, std::uintmax_t>{{"backup/keep.txt", 7}}));  // (not the game's: stays)
  std::error_code ec;
  CHECK(!fs::exists(kTo / ".encore-move", ec));
  const MoveReport back = moveData(kTo, kFrom, [&] { ++commits; return std::string(); });
  CHECK(back.ok);
  CHECK_EQ(commits, 2);
  auto expected = kGameFiles;
  expected["backup/keep.txt"] = 7;
  CHECK(snapshot(kFrom) == expected);
  CHECK(snapshot(kTo).empty());
  cleanUp();
}

TEST(what_the_target_had_of_the_same_names_is_replaced) {
  makeTree(kFrom);
  std::error_code ec;
  fs::create_directories(kTo / "art" / "9", ec);
  const std::vector<u8> old(2, 1);
  CHECK(file::writeAll(kTo / "PINBALL.CFG", ByteView(old.data(), old.size())));
  CHECK(file::writeAll(kTo / "art" / "9" / "old.png", ByteView(old.data(), old.size())));
  CHECK(moveData(kFrom, kTo, [] { return std::string(); }).ok);
  CHECK(snapshot(kTo) == kGameFiles);
  cleanUp();
}

TEST(a_renamed_games_folder_is_moved_to_the_new_one_once) {
  makeTree(kFrom);
  std::error_code ec;
  fs::create_directories(kTo, ec);  // (what the system's folder call leaves: made, and empty)
  const auto moved = migrateRenamedFolder(kFrom, kTo);
  CHECK(moved.has_value());
  CHECK(moved && moved->ok);
  CHECK(snapshot(kTo) == kGameFiles);
  CHECK((snapshot(kFrom) == std::map<std::string, std::uintmax_t>{{"backup/keep.txt", 7}}));
  CHECK(!migrateRenamedFolder(kFrom, kTo).has_value());  // (nothing of the game's is left to move)
  cleanUp();
}

TEST(a_renamed_games_folder_does_not_replace_what_the_new_one_has) {
  makeTree(kFrom);
  std::error_code ec;
  fs::create_directories(kTo, ec);
  const std::vector<u8> newer(3, 9);
  CHECK(file::writeAll(kTo / "PINBALL.CFG", ByteView(newer.data(), newer.size())));
  const auto before = snapshot(kFrom);
  CHECK(!migrateRenamedFolder(kFrom, kTo).has_value());
  CHECK(snapshot(kFrom) == before);
  CHECK((snapshot(kTo) == std::map<std::string, std::uintmax_t>{{"PINBALL.CFG", 3}}));
  cleanUp();
  CHECK(!migrateRenamedFolder(kFrom, kTo).has_value());  // (no old folder at all)
}

TEST(a_move_that_cannot_begin_leaves_the_source_as_it_was) {
  makeTree(kFrom);
  const auto before = snapshot(kFrom);
  // (a file where the target folder has to be made)
  const std::vector<u8> old(2, 1);
  CHECK(file::writeAll(kTo, ByteView(old.data(), old.size())));
  int commits = 0;
  const MoveReport r = moveData(kFrom, kTo, [&] { ++commits; return std::string(); });
  CHECK(!r.ok);
  CHECK(!r.step.empty());
  CHECK_EQ(commits, 0);
  CHECK(snapshot(kFrom) == before);
  std::error_code ec;
  CHECK(fs::is_regular_file(kTo, ec));
  cleanUp();
}

TEST(a_commit_that_fails_puts_the_target_back) {
  makeTree(kFrom);
  const auto before = snapshot(kFrom);
  std::error_code ec;
  fs::create_directories(kTo / "art" / "9", ec);
  const std::vector<u8> old(2, 1);
  CHECK(file::writeAll(kTo / "PINBALL.CFG", ByteView(old.data(), old.size())));
  CHECK(file::writeAll(kTo / "art" / "9" / "old.png", ByteView(old.data(), old.size())));
  const auto target = snapshot(kTo);
  const MoveReport r = moveData(kFrom, kTo, [] { return std::string("no marker today"); });
  CHECK(!r.ok);
  CHECK_EQ(r.why, std::string("no marker today"));
  CHECK(snapshot(kFrom) == before);
  CHECK(snapshot(kTo) == target);
  CHECK(!fs::exists(kTo / ".encore-move", ec));
  cleanUp();
}

TEST(a_move_left_half_done_is_cleared_away) {
  std::error_code ec;
  fs::create_directories(kTo / ".encore-move" / "new" / "art", ec);
  const std::vector<u8> some(3, 1);
  CHECK(file::writeAll(kTo / ".encore-move" / "new" / "art" / "x.png", ByteView(some.data(), some.size())));
  CHECK(file::writeAll(kTo / "PINBALL.CFG", ByteView(some.data(), some.size())));
  discardStaleMove(kTo);
  CHECK(!fs::exists(kTo / ".encore-move", ec));
  CHECK((snapshot(kTo) == std::map<std::string, std::uintmax_t>{{"PINBALL.CFG", 3}}));
  discardStaleMove(kTo);  // (nothing there: nothing happens)
  cleanUp();
}

TEST(sizes_and_writability_are_told_as_they_are) {
  std::error_code ec;
  fs::create_directories(kFrom, ec);
  const std::vector<u8> some(5, 1);
  CHECK(file::writeAll(kFrom / "sfx.txt", ByteView(some.data(), some.size())));
  CHECK_EQ(dataSize(kFrom), std::uintmax_t{5});  // (the rest of the items are not there)
  CHECK(writable(kFrom));
  CHECK(writable(kTo));  // (made)
  CHECK(!writable(kFrom / "sfx.txt" / "under-a-file"));
  CHECK(freeSpace(kFrom).has_value());
  cleanUp();
}

// --- the log kept in a file as well (core/Log.h)

TEST(the_log_file_has_every_line_including_those_before_it) {
  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / "encore-log-test";
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  auto text = [](const std::filesystem::path& path) {
    const auto bytes = file::readAll(path);
    return bytes ? std::string(bytes->begin(), bytes->end()) : std::string();
  };
  log::info("before the file");
  log::toFile(dir / "log.txt");
  log::warn("in the file");
  log::toFile({});
  log::error("while it moves");
  log::toFile(dir / "log.txt");  // (added to, not written over)
  log::toFile({});
  const std::string kept = text(dir / "log.txt");
  // (with whatever the tests before this one logged, held from before there was a file)
  const std::string expected = "[info ] before the file\n[warn ] in the file\n[error] while it moves\n";
  CHECK(kept.size() >= expected.size() && kept.compare(kept.size() - expected.size(), expected.size(), expected) == 0);
  std::filesystem::remove_all(dir, ec);
}

// The boards on a screen of their own (gfx/Layout.h, gfx/DotBoard.h): the display flat, the numbers
// under it or beside it, whichever the screen suits, dots square, nothing off the screen.
TEST(the_dot_boards_fill_a_screen_of_their_own) {
  const int numbersWide = 2 * kNumbersWide + 2, numbersRows = 90;
  const int shapes[][2] = {{1920, 1080}, {1240, 1080}, {1920, 480}, {1080, 1920}, {800, 600}, {640, 360}};
  for (const auto& shape : shapes) {
    const int w = shape[0], h = shape[1];
    const ScreenRects r = screenRects(w, h, numbersWide, numbersRows);
    for (const BoardPlace* b : {&r.display, &r.numbers}) {
      CHECK(b->dotWide == b->dotHigh && b->dotWide > 0);
      CHECK(b->side.x >= 0 && b->side.y >= 0 && b->side.x + b->side.w <= w && b->side.y + b->side.h <= h);
    }
    // each board inside its own side, and the two sides apart
    CHECK(r.display.dotWide * kTurnedHigh <= r.display.side.w + 0.001 && r.display.dotHigh * kTurnedWide <= r.display.side.h + 0.001);
    CHECK(r.numbers.dotWide * (numbersWide + 2) <= r.numbers.side.w + 0.001 && r.numbers.dotHigh * (numbersRows + 2) <= r.numbers.side.h + 0.001);
    const bool above = r.display.side.w == w;
    if (above) CHECK(r.numbers.side.y + r.numbers.side.h <= r.display.side.y);
    else CHECK(r.display.side.x + r.display.side.w <= r.numbers.side.x);
  }
  // a tall or squarish screen has the display across its top; a wide short one has the numbers beside it
  CHECK(screenRects(1240, 1080, numbersWide, numbersRows).display.side.w == 1240);
  CHECK(screenRects(1080, 1920, numbersWide, numbersRows).display.side.w == 1080);
  CHECK(screenRects(1920, 480, numbersWide, numbersRows).display.side.w < 1920);
  CHECK(screenRects(0, 0, numbersWide, numbersRows).display.dotWide == 0);
  // the numbers in two columns have dots well larger than the one tall column's, on the Thor's panel
  CHECK(screenRects(1240, 1080, numbersWide, 63).numbers.dotWide > 1.7 * screenRects(1240, 1080, kNumbersWide, 125).numbers.dotWide);

  // the numbers board in two columns: the same dots, cut between two blocks, the columns even
  BoardGame wideGame;
  wideGame.balls = 5;
  wideGame.scores[0] = Bcd::of("1234567");
  for (int players = 1; players <= BoardGame::kMaxPlayers; ++players) {
    wideGame.players = players;
    const Rgb on{255, 160, 0}, off{14, 14, 14};
    const DotBoard tall = numbersBoard(wideGame, on, off), wide = numbersBoardWide(wideGame, on, off);
    CHECK(wide.width == 2 * kNumbersWide + 2);
    CHECK(wide.height < tall.height && wide.height * 3 < tall.height * 2 + 10);
    const auto lit = [&](const DotBoard& b) {
      std::size_t n = 0;
      for (const Rgb& d : b.dots) n += d.r == 255;
      return n;
    };
    CHECK(lit(wide) == lit(tall));  // (every dot of the tall board is in one column)
    CHECK(wide.dots.front().r == 14);
    // its height depends only on how many play, as the tall board's
    wideGame.scores[0] = Bcd::of("9");
    CHECK(numbersBoardWide(wideGame, on, off).height == wide.height);
    wideGame.scores[0] = Bcd::of("1234567");
  }

  // a panel with its left edge up shows the picture's top at that edge: turned a quarter anticlockwise
  CHECK(degreesForOrientation("Left Side Up") == 270 && degreesForOrientation("Right Side Up") == 90);
  CHECK(degreesForOrientation("Upside Down") == 180 && degreesForOrientation("Normal") == 0 && degreesForOrientation("") == 0);
  {
    const Point top = panelPixel(5, 0, 1240, 1080, turnFromDegrees(degreesForOrientation("Left Side Up")));
    CHECK(top.x == 0);  // (the picture's top row on the panel's left column)
    const Point topRight = panelPixel(5, 0, 1240, 1080, turnFromDegrees(degreesForOrientation("Right Side Up")));
    CHECK(topRight.x == 1239);
  }

  // the display as it is, with a dot of margin round it
  std::vector<Rgb> display(DotBoard::kDisplayWide * DotBoard::kDisplayHigh, Rgb{0, 0, 0});
  display[0] = {255, 0, 0};
  display[static_cast<std::size_t>(DotBoard::kDisplayWide * DotBoard::kDisplayHigh - 1)] = {0, 255, 0};
  const DotBoard flat = flatBoard(display, {1, 2, 3});
  CHECK(flat.width == kTurnedHigh && flat.height == kTurnedWide);
  CHECK(flat.dots.front().b == 3 && flat.dots.back().b == 3);  // (the margin)
  CHECK(flat.dots[static_cast<std::size_t>(1 * flat.width + 1)].r == 255);
  CHECK(flat.dots[static_cast<std::size_t>(DotBoard::kDisplayHigh * flat.width + DotBoard::kDisplayWide)].g == 255);
  CHECK(flatBoard({}, {1, 2, 3}).dots.size() == static_cast<std::size_t>(kTurnedHigh * kTurnedWide));
}

// The boards drawn on the CPU for a panel the system hands over (gfx/DotRaster.h): the same places
// as the shader's, a panel mounted turned meeting the picture turned back.
TEST(the_dot_boards_are_drawn_on_the_cpu_for_a_leased_panel) {
  // a turn puts each pixel of the upright picture on one pixel of the panel, and the turns agree
  CHECK(turnFromDegrees(90) == Turn::Quarter && turnFromDegrees(-90) == Turn::ThreeQuarters && turnFromDegrees(450) == Turn::Quarter);
  CHECK(turnFromDegrees(45) == Turn::None);
  const int pw = 7, ph = 5;
  for (const Turn turn : {Turn::None, Turn::Quarter, Turn::Half, Turn::ThreeQuarters}) {
    const PanelSize up = uprightSize(pw, ph, turn);
    std::vector<int> seen(static_cast<std::size_t>(pw * ph), 0);
    for (int y = 0; y < up.h; ++y)
      for (int x = 0; x < up.w; ++x) {
        const Point p = panelPixel(x, y, pw, ph, turn);
        CHECK(p.x >= 0 && p.y >= 0 && p.x < pw && p.y < ph);
        ++seen[static_cast<std::size_t>(p.y * pw + p.x)];
      }
    CHECK(std::count(seen.begin(), seen.end(), 1) == pw * ph);
  }
  // the top left of the upright picture goes to the corner the turn says: a quarter turn clockwise to the top right
  CHECK(panelPixel(0, 0, pw, ph, Turn::Quarter).x == pw - 1 && panelPixel(0, 0, pw, ph, Turn::Quarter).y == 0);
  CHECK(panelPixel(0, 0, pw, ph, Turn::Half).x == pw - 1 && panelPixel(0, 0, pw, ph, Turn::Half).y == ph - 1);
  CHECK(panelPixel(0, 0, pw, ph, Turn::ThreeQuarters).x == 0 && panelPixel(0, 0, pw, ph, Turn::ThreeQuarters).y == ph - 1);

  // a board's lit dot comes out as a block of lit pixels where the layout puts it, and the rest is dark or unlit
  const Rgb on{255, 128, 0}, off{10, 10, 10};
  std::vector<Rgb> dots(DotBoard::kDisplayWide * DotBoard::kDisplayHigh, off);
  dots[0] = on;
  const DotBoard display = flatBoard(dots, off);
  BoardGame game;
  game.players = 1;
  game.scores[0] = Bcd::of("1234567");
  const DotBoard numbers = numbersBoard(game, on, off);
  for (const Turn turn : {Turn::None, Turn::Quarter, Turn::ThreeQuarters}) {
    const int w = 1240, h = 1080;
    std::vector<u32> pixels(static_cast<std::size_t>(w * h), 0xdeadbeef);
    drawBoardsInto(pixels.data(), static_cast<std::size_t>(w), w, h, turn, display, numbers);
    const u32 lit = (255u << 16) | (128u << 8);
    const auto count = [&](u32 colour) { return std::count(pixels.begin(), pixels.end(), colour); };
    CHECK(count(0xdeadbeef) == 0);  // every pixel of the panel written
    CHECK(count(lit) > 100);        // the score and the display's one dot
    CHECK(count(0x0a0a0a) > 1000);  // the unlit dots
    CHECK(count(0) > 0);            // and the gaps between
  }
  // a panel too small for anything draws nothing it should not
  std::vector<u32> tiny(4, 7);
  drawBoardsInto(tiny.data(), 2, 2, 2, Turn::None, display, numbers);
}

// The boards beside the table: the display turned on one side and the numbers on the other,
// where a window has room for both (gfx/Layout.h, gfx/DotBoard.h).
TEST(the_dot_boards_stand_beside_the_table_where_there_is_room) {
  const double full = (4.0 / 3.0) / (320.0 / 350);
  CHECK(boardsFit(1920, 1080, 320, 576, full));
  CHECK(boardsFit(1920, 1080, 320, 240, 1.0));
  CHECK(boardsFit(1920, 1200, 320, 240, 1.0));
  CHECK(!boardsFit(1600, 1200, 320, 240, 1.0));
  CHECK(!boardsFit(1080, 1920, 320, 576, full));
  for (const bool left : {false, true}) {
    const BesideRects r = besideRects(320, 240, 1.0, 100, left, 1920, 1080);
    CHECK(r.table.w == 1440 && r.table.h == 1080);
    const Rect& l = left ? r.display.side : r.numbers.side;
    const Rect& n = left ? r.numbers.side : r.display.side;
    // each side all dots, from the window's edge to the table's
    CHECK(l.x == 0 && l.w == 240 && n.x == 1680 && n.w == 240 && l.h == 1080 && n.h == 1080);
    CHECK(r.display.dotWide * kTurnedWide <= 240.001 && r.display.dotHigh * kTurnedHigh <= 1080.001);
    CHECK(r.display.dotWide == r.display.dotHigh);
    CHECK((1080 - r.display.dotHigh * kTurnedHigh) / 2 >= 30);  // clear of the top and bottom
    CHECK(r.numbers.dotWide * kNumbersWide <= 240 && r.numbers.dotHigh * 100 <= 1080.001);
  }
  CHECK((board::groups(Bcd::of("12450000")) == std::vector<std::string>{"12", "450", "000"}));
  CHECK(board::brief(Bcd::of("0")) == "0" && board::brief(Bcd::of("12450000")) == "12M");
  // a score of any length is one line, none of it cut off at the board's sides
  for (const char* score : {"0", "950", "45000", "1234567", "12450000", "123456789", "999999999999"}) {
    BoardGame game;
    game.players = 1;
    game.scores[0] = Bcd::of(score);
    const Rgb on{255, 255, 255}, off{0, 0, 0};
    const DotBoard b = numbersBoard(game, on, off);
    int lit = 0, edge = 0;
    for (int y = 0; y < b.height; ++y)
      for (int x = 0; x < b.width; ++x)
        if (b.dots[static_cast<std::size_t>(y * b.width + x)].r) {
          ++lit;
          edge += x == 0 || x == b.width - 1;
        }
    CHECK(lit > 0 && edge == 0);
  }
  CHECK(numbersBoard(BoardGame{1}, {1, 1, 1}, {0, 0, 0}).height == numbersBoard(BoardGame{1, 1, 1, 5, {Bcd::of("1234567")}}, {1, 1, 1}, {0, 0, 0}).height);
  {
    // the board is as tall whatever it says, and what it says is inside it
    BoardGame plain{1, 1, 1, 5, {Bcd::of("1234567")}};
    BoardGame full = plain;
    full.toBeat = Bcd::of("999999999999");
    full.beatRank = 3;
    full.bonusMultiplier = 10;
    const Rgb on{255, 255, 255}, off{0, 0, 0};
    const DotBoard p = numbersBoard(plain, on, off), f = numbersBoard(full, on, off);
    const auto litDots = [](const DotBoard& d) { return std::count_if(d.dots.begin(), d.dots.end(), [](const Rgb& c) { return c.r != 0; }); };
    CHECK(p.height == f.height && litDots(f) > litDots(p));
    for (const DotBoard* b : {&p, &f})
      for (int y = 0; y < b->height; ++y) CHECK(!b->dots[static_cast<std::size_t>(y * b->width)].r && !b->dots[static_cast<std::size_t>(y * b->width + b->width - 1)].r);
    CHECK(board::textWidth("BONUS", 1) <= kNumbersWide && board::textWidth("X10", 2) <= kNumbersWide);
    // the tenth place is told too, inside the board ("RANK 10" would be a dot too wide, so it is closed up)
    CHECK(board::textWidth("RANK 10", 1) > kNumbersWide && board::textWidth("RANK10", 1) <= kNumbersWide);
    BoardGame tenth = full;
    tenth.beatRank = 10;
    const DotBoard t = numbersBoard(tenth, on, off);
    CHECK(t.height == f.height && litDots(t) > litDots(p));
    for (int y = 0; y < t.height; ++y) CHECK(!t.dots[static_cast<std::size_t>(y * t.width)].r && !t.dots[static_cast<std::size_t>(y * t.width + t.width - 1)].r);
  }
  CHECK(board::textWidth("000", 2) <= kNumbersWide && board::textWidth("PLAYER", 1) <= kNumbersWide);

  // the display's first dot: read from the bottom on the left, from the top on the right
  std::vector<Rgb> display(DotBoard::kDisplayWide * DotBoard::kDisplayHigh);
  display[0] = {255, 0, 0};
  CHECK(turnedBoard(display, true, {}).dots[static_cast<std::size_t>(160 * kTurnedWide + 1)].r == 255);
  CHECK(turnedBoard(display, false, {}).dots[static_cast<std::size_t>(1 * kTurnedWide + 16)].r == 255);
}
