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

TEST(menu_options_change_and_are_saved_on_leaving) {
  Config config;
  config.options.angle = Angle::High;
  Menu m(libraryOf(true, false), config, -1);
  while (m.rows()[static_cast<std::size_t>(m.cursor())].id != 101) m.input(Menu::Input::Down);  // OPTIONS
  m.input(Menu::Input::Take);
  CHECK(m.view() == Menu::View::Options);
  m.input(Menu::Input::Down);  // ANGLE
  m.input(Menu::Input::Take);
  CHECK(m.options().angle == Angle::Higher);
  m.input(Menu::Input::Left);
  CHECK(m.options().angle == Angle::High);
  m.input(Menu::Input::Take);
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
  for (int i = 0; i < 20; ++i) m.input(Menu::Input::Down);  // IMPORT GAME FILES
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
