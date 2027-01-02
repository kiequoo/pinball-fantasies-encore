// The anthology menu: its rows follow the games installed, and it asks the app for what was chosen.
#include "Test.h"
#include "game/Menu.h"

using namespace encore;

namespace {

Library libraryOf(bool fantasies, bool dreams) {
  Library library;
  if (fantasies) {
    library.fantasies = GameFiles{};
  }
  if (dreams) library.dreams = std::filesystem::path("DREAMS");
  return library;
}

int tablesListed(const Menu& m) {
  int n = 0;
  for (const auto& r : m.rows()) n += r.id >= 0 && r.id < 100;
  return n;
}

}  // namespace

TEST(menu_lists_only_the_games_installed) {
  Config config;
  CHECK(tablesListed(Menu(libraryOf(true, false), config, -1)) == 4);
  CHECK(tablesListed(Menu(libraryOf(false, true), config, -1)) == 4);
  CHECK(tablesListed(Menu(libraryOf(true, true), config, -1)) == 8);
  CHECK(tablesListed(Menu(libraryOf(false, false), config, -1)) == 0);
}

TEST(menu_dreams_alone_starts_on_its_first_table) {
  Config config;
  Menu m(libraryOf(false, true), config, -1);
  CHECK(m.rows()[static_cast<std::size_t>(m.cursor())].id == kDreamsFirst);
  m.input(Menu::Input::Take);
  const auto a = m.frame();
  CHECK(a.kind == Menu::Action::Kind::OpenTable && a.table == kDreamsFirst);
  CHECK(m.frame().kind == Menu::Action::Kind::None);
}

TEST(menu_comes_back_to_the_table_left) {
  Config config;
  Menu m(libraryOf(true, true), config, 6);
  CHECK(m.rows()[static_cast<std::size_t>(m.cursor())].id == 6);
}

TEST(menu_function_keys_play_a_table_only_where_its_game_is) {
  Config config;
  Menu m(libraryOf(false, true), config, -1);
  m.key(Key::F1, true);
  CHECK(m.frame().kind == Menu::Action::Kind::None);
  m.key(Key::F6, true);
  const auto a = m.frame();
  CHECK(a.kind == Menu::Action::Kind::OpenTable && a.table == 5);
}

TEST(menu_quits_on_the_second_escape) {
  Config config;
  Menu m(libraryOf(true, true), config, -1);
  m.key(Key::Escape, true);
  CHECK(m.frame().kind == Menu::Action::Kind::None);
  m.key(Key::Escape, true);
  CHECK(m.frame().kind == Menu::Action::Kind::Quit);
  m.key(Key::Escape, true);
  m.key(Key::ArrowDown, true);
  m.key(Key::Escape, true);
  CHECK(m.frame().kind == Menu::Action::Kind::None);
}

TEST(menu_music_and_effects_have_their_own_volumes) {
  Config config;
  Menu m(libraryOf(true, false), config, -1);
  while (m.rows()[static_cast<std::size_t>(m.cursor())].id != 101) m.input(Menu::Input::Down);  // OPTIONS
  m.input(Menu::Input::Take);
  m.input(Menu::Input::Down);
  m.input(Menu::Input::Down);
  m.input(Menu::Input::Take);  // the SOUND sub-page: MUSIC, MUSIC VOLUME, EFFECTS VOLUME, AUDIO
  m.input(Menu::Input::Down);
  CHECK(m.options().musicVolume == 10 && m.options().effectsVolume == 10);
  m.input(Menu::Input::Left);
  CHECK(m.options().musicVolume == 9 && m.options().effectsVolume == 10);
  m.input(Menu::Input::Down);
  m.input(Menu::Input::Left);
  CHECK(m.options().musicVolume == 9 && m.options().effectsVolume == 9);
  m.input(Menu::Input::Right);
  m.input(Menu::Input::Right);  // (round the end, to nothing)
  CHECK(m.options().effectsVolume == 0);
}

TEST(menu_options_change_and_are_saved_on_leaving) {
  Config config;
  config.options.angle = Angle::High;
  Menu m(libraryOf(true, false), config, -1);
  while (m.rows()[static_cast<std::size_t>(m.cursor())].id != 101) m.input(Menu::Input::Down);  // OPTIONS
  m.input(Menu::Input::Take);
  CHECK(m.view() == Menu::View::Options);
  m.input(Menu::Input::Take);  // the GAME sub-page
  m.input(Menu::Input::Down);  // ANGLE (BALLS is the first row)
  m.input(Menu::Input::Take);  // (A steps on to the next value, left and right choose either way)
  CHECK(m.options().angle == Angle::Higher);
  m.input(Menu::Input::Left);
  CHECK(m.options().angle == Angle::High);
  m.input(Menu::Input::Right);
  CHECK(m.options().angle == Angle::Higher);
  m.input(Menu::Input::Left);
  m.input(Menu::Input::Take);
  m.input(Menu::Input::Back);  // to the list of sub-pages: nothing saved yet
  CHECK(m.view() == Menu::View::Options);
  CHECK(m.frame().kind == Menu::Action::Kind::None);
  m.input(Menu::Input::Back);
  const auto a = m.frame();
  CHECK(m.view() == Menu::View::Main);
  CHECK(a.kind == Menu::Action::Kind::SaveOptions && !a.importFiles);
  CHECK(m.options().angle == Angle::Higher);
}

TEST(menu_import_is_asked_for_after_saving) {
  Config config;
  Menu m(libraryOf(false, false), config, -1);
  while (m.rows()[static_cast<std::size_t>(m.cursor())].id != 101) m.input(Menu::Input::Down);
  m.input(Menu::Input::Take);
  while (m.rows()[static_cast<std::size_t>(m.cursor())].text != "FILES") m.input(Menu::Input::Down);
  m.input(Menu::Input::Take);
  while (m.rows()[static_cast<std::size_t>(m.cursor())].text != "IMPORT GAME FILES") m.input(Menu::Input::Down);
  m.input(Menu::Input::Take);
  const auto a = m.frame();
  CHECK(a.kind == Menu::Action::Kind::SaveOptions && a.importFiles);
}

TEST(menu_draws_without_a_font) {
  Config config;
  Menu m(libraryOf(true, true), config, -1);
  Framebuffer fb(Menu::kWidth, Menu::kHeight);
  AskFont font;
  m.draw(fb, font);
  m.input(Menu::Input::Take);
  for (int i = 0; i < 20; ++i) m.input(Menu::Input::Down);
  m.draw(fb, font);
}

namespace {
/// The menu on the scores page of a book with `n` scores on the first table's PC list.
Menu& onScoresPage(Menu& m) {
  while (m.rows()[static_cast<std::size_t>(m.cursor())].id != 100) m.input(Menu::Input::Down);  // BEST SCORES
  m.input(Menu::Input::Take);
  return m;
}
}  // namespace

TEST(menu_scores_page_switches_physics_and_table) {
  Config config;
  ScoreBook book;
  for (int i = 1; i <= 12; ++i) addScore(book.list(0, false), ScoreEntry{Bcd::of(std::to_string(i * 1000)), {'A', 'B', 'C'}, "2026-12-31"});
  CHECK_EQ(book.list(0, false).size(), kScoreListSize);  // (ten are kept, and the page has room for all of them)
  addScore(book.list(0, true), ScoreEntry{Bcd::of("77"), {'X', 'Y', 'Z'}, "2026-12-31"});
  Menu m(libraryOf(true, true), config, -1);
  m.setScores(&book);
  onScoresPage(m);
  CHECK(m.view() == Menu::View::Scores);
  CHECK(m.scoresTableShown() == 0 && !m.scoresAmiga());
  m.input(Menu::Input::Right);  // another table
  CHECK_EQ(m.scoresTableShown(), 1);
  m.input(Menu::Input::Up);
  CHECK_EQ(m.scoresTableShown(), 0);
  m.input(Menu::Input::Left);  // (round the games' eight tables)
  CHECK_EQ(m.scoresTableShown(), 7);
  m.input(Menu::Input::Down);
  CHECK_EQ(m.scoresTableShown(), 0);
  m.input(Menu::Input::Take);  // the Amiga physics' list
  CHECK(m.scoresAmiga());
  m.input(Menu::Input::Take);
  CHECK(!m.scoresAmiga());
  Framebuffer fb(Menu::kWidth, Menu::kHeight);
  AskFont font;
  m.draw(fb, font);  // (it draws, as every page does)
  m.input(Menu::Input::Back);
  CHECK(m.view() == Menu::View::Main);
}

TEST(menu_scores_page_without_the_long_lists_shows_the_four_of_the_config) {
  Config config = Config::defaults();
  Menu m(libraryOf(true, false), config, -1);
  onScoresPage(m);
  CHECK(m.view() == Menu::View::Scores);
  Framebuffer fb(Menu::kWidth, Menu::kHeight);
  AskFont font;
  m.draw(fb, font);
}

// Pinball Dreams 2 has a page of its own, only where its folder was imported.
TEST(menu_has_a_page_for_dreams_2_only_when_it_is_there) {
  Config config;
  Library library = libraryOf(false, true);
  CHECK(tablesListed(Menu(library, config, -1)) == 4);
  library.dreams2 = std::filesystem::path("DREAMS2");
  CHECK(tablesListed(Menu(library, config, -1)) == 8);
  bool second = false;
  const Menu both(library, config, -1);  // (kept: rows() refers into it)
  for (const auto& r : both.rows())
    if (r.id == kDreams2First) second = true;
  CHECK(second);
  Library alone;
  alone.dreams2 = std::filesystem::path("DREAMS2");
  Menu m(alone, config, -1);
  CHECK(m.rows()[static_cast<std::size_t>(m.cursor())].id == kDreams2First);
}
