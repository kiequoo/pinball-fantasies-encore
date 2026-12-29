// The folder browser of the import screen: what it lists, how the cursor goes, how names are shown.
#include <filesystem>
#include <fstream>
#include <string>

#include "Test.h"
#include "game/FileBrowser.h"

using namespace encore;

namespace {

std::filesystem::path scratchFolder(const char* name) {
  const auto dir = std::filesystem::temp_directory_path() / (std::string("encore-test-") + name);
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}

void touch(const std::filesystem::path& p) {
  std::filesystem::create_directories(p.parent_path());
  std::ofstream(p).put('x');
}

}  // namespace

TEST(browser_lists_folders_then_sources_and_leaves_the_rest_out) {
  const auto dir = scratchFolder("browser-list");
  touch(dir / "setup_pinball.SH");
  touch(dir / "notes.txt");
  touch(dir / ".hidden.zip");
  touch(dir / "Zed" / "inside.zip");
  touch(dir / "alpha" / "inside.zip");
  touch(dir / "disc.ISO");
  FileBrowser b(dir);
  const auto& rows = b.rows();
  CHECK_EQ(rows.size(), 5u);  // import here, alpha, Zed, disc.ISO, setup_pinball.SH (no ".." at the top)
  CHECK(rows[0].kind == FileBrowser::RowKind::ImportHere);
  CHECK(rows[1].kind == FileBrowser::RowKind::Folder && rows[1].name == "alpha");
  CHECK(rows[2].kind == FileBrowser::RowKind::Folder && rows[2].name == "Zed");
  CHECK(rows[3].kind == FileBrowser::RowKind::File && rows[3].name == "disc.ISO");
  CHECK(rows[4].kind == FileBrowser::RowKind::File && rows[4].name == "setup_pinball.SH");
  std::filesystem::remove_all(dir);
}

TEST(browser_opens_folders_goes_back_to_where_it_was_and_stops_at_the_top) {
  const auto dir = scratchFolder("browser-walk");
  touch(dir / "a" / "b" / "x.zip");
  touch(dir / "c" / "y.zip");
  FileBrowser b(dir);
  CHECK(!b.back());
  b.move(1);  // a
  auto taken = b.take();
  CHECK(taken.kind == FileBrowser::Taken::Kind::Opened);
  CHECK(b.folder() == dir / "a");
  CHECK(b.rows()[1].kind == FileBrowser::RowKind::Up);
  CHECK(b.back());
  CHECK(b.folder() == dir);
  CHECK(b.rows()[b.cursor()].name == "a");  // the cursor is on the one left
  b.move(1);
  CHECK(b.rows()[b.cursor()].name == "c");
  b.take();
  b.move(1);  // ".." is the first row after import-here
  b.move(1);  // y.zip
  taken = b.take();
  CHECK(taken.kind == FileBrowser::Taken::Kind::Import);
  CHECK(taken.path == dir / "c" / "y.zip");
  std::filesystem::remove_all(dir);
}

TEST(browser_import_here_takes_the_folder) {
  const auto dir = scratchFolder("browser-here");
  FileBrowser b(dir);
  const auto taken = b.take();
  CHECK(taken.kind == FileBrowser::Taken::Kind::Import && taken.path == dir);
  std::filesystem::remove_all(dir);
}

TEST(browser_unreadable_folder_is_only_its_two_rows) {
  FileBrowser b(std::filesystem::temp_directory_path() / "encore-test-no-such-folder");
  CHECK(!b.readable());
  CHECK_EQ(b.rows().size(), 1u);
}

TEST(browser_cursor_wraps_pages_and_scrolls_to_stay_in_view) {
  const auto dir = scratchFolder("browser-scroll");
  for (int i = 0; i < 25; ++i) touch(dir / ("f" + std::to_string(100 + i)) / "x.zip");
  FileBrowser b(dir);
  CHECK_EQ(b.rows().size(), 26u);
  b.move(-1);
  CHECK_EQ(b.cursor(), 25u);
  CHECK_EQ(b.firstRow(9), 17u);
  b.move(1);
  CHECK_EQ(b.cursor(), 0u);
  CHECK_EQ(b.firstRow(9), 0u);
  b.page(1, 9);
  CHECK_EQ(b.cursor(), 9u);
  CHECK_EQ(b.firstRow(9), 1u);
  b.page(1, 9);
  b.page(1, 9);
  CHECK_EQ(b.cursor(), 25u);  // stops at the end
  b.page(-1, 9);
  b.page(-1, 9);
  b.page(-1, 9);
  CHECK_EQ(b.cursor(), 0u);
  CHECK_EQ(b.firstRow(9), 0u);
  std::filesystem::remove_all(dir);
}

TEST(browser_names_are_shown_in_the_letters_there_are) {
  CHECK(displayText("Pinball Gold_Pack/v1.2") == "PINBALL GOLD-PACK>V1.2");
  CHECK(displayText("caf\xc3\xa9 [x]") == "CAF? ?X?");
  CHECK(displayText("Game (GOG)") == "GAME  GOG");
  CHECK(fitText("SHORT", 10, true) == "SHORT");
  CHECK(fitText("A LONG FOLDER NAME", 10, true) == "..DER NAME");
  CHECK(fitText("A LONG FOLDER NAME", 10, false) == "A LONG F..");
}

TEST(browser_knows_what_could_hold_a_game) {
  CHECK(couldHoldAGame("setup.sh"));
  CHECK(couldHoldAGame("DISC.ISO"));
  CHECK(couldHoldAGame("a/b/pack.Zip"));
  CHECK(!couldHoldAGame("readme.txt"));
  CHECK(!couldHoldAGame("noextension"));
}
