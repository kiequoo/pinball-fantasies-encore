#include "Test.h"
#include "game/DisplaySetting.h"
#include "game/Menu.h"

using namespace encore;

TEST(display_setting_is_kept_and_read_back) {
  DisplaySetting s;
  s.mode = DisplayMode::Fullscreen;
  s.fullscreen = {1280, 720};
  s.window = {960, 720};
  const auto back = parseDisplay(formatDisplay(s));
  CHECK(back.has_value());
  CHECK(back && *back == s);
  CHECK(!parseDisplay("").has_value());
  CHECK(!parseDisplay("sideways 1x1 1x1").has_value());
  // a size that is nonsense is none
  const auto odd = parseDisplay("borderless 0x0 99999x5");
  CHECK(odd && odd->mode == DisplayMode::Borderless && odd->fullscreen.empty() && odd->window.empty());
}

TEST(display_setting_from_before_there_were_three_modes) {
  CHECK(displayFromLegacy("1").mode == DisplayMode::Borderless);
  CHECK(displayFromLegacy("0").mode == DisplayMode::Windowed);
  CHECK(displayFromLegacy("").mode == DisplayMode::Windowed);
}

TEST(window_sizes_that_fit_the_desktop_and_the_one_dragged_to) {
  const auto sizes = windowSizes({1920, 1080}, {1000, 700});
  bool big = false, mine = false;
  for (const Size s : sizes) {
    CHECK((s.w <= 1920 && s.h <= 1080) || s == Size(1000, 700));
    big |= s.w > 1920;
    mine |= s == Size(1000, 700);
  }
  CHECK(!big);
  CHECK(mine);
  for (std::size_t i = 1; i < sizes.size(); ++i) CHECK(sizes[i - 1].w <= sizes[i].w);
}

TEST(display_steps_through_modes_and_sizes) {
  DisplayChoices c;
  c.desktop = {1920, 1080};
  c.windowed = {{640, 480}, {1280, 720}};
  c.fullscreen = {{1920, 1080}, {1280, 720}, {800, 600}};
  c.setting.window = {1280, 720};
  CHECK(shownSize(c) == Size(1280, 720));
  // the window's sizes, round the ends
  CHECK(stepSize(c, 1).window == Size(640, 480));
  CHECK(stepSize(c, -1).window == Size(640, 480));
  // windowed -> borderless -> fullscreen -> windowed, and back
  c.setting = stepMode(c, 1);
  CHECK(c.setting.mode == DisplayMode::Borderless);
  CHECK(shownSize(c) == c.desktop);
  CHECK(stepSize(c, 1) == c.setting);  // (the desktop's size is not to choose)
  c.setting = stepMode(c, 1);
  CHECK(c.setting.mode == DisplayMode::Fullscreen);
  CHECK(c.setting.fullscreen == c.desktop);  // (a screen mode of its own begins at the desktop's)
  CHECK(stepSize(c, 1).fullscreen == Size(1280, 720));
  CHECK(stepSize(c, -1).fullscreen == Size(800, 600));
  CHECK(stepMode(c, 1).mode == DisplayMode::Windowed);
  CHECK(stepMode(c, -1).mode == DisplayMode::Borderless);
  // a size in no list goes on from the nearest
  c.setting.fullscreen = {1366, 768};
  CHECK(stepSize(c, 1).fullscreen == Size(800, 600));
}

TEST(options_page_changes_the_display_at_once_and_waits_for_it_to_be_kept) {
  Library library;
  Config config;
  Menu menu(library, config, -1);
  DisplayChoices c;
  c.desktop = {1920, 1080};
  c.windowed = {{640, 480}, {1280, 720}};
  c.fullscreen = {{1920, 1080}, {1280, 720}};
  c.setting.window = {640, 480};
  menu.setDisplay(c, 0);
  // into the options and down to DISPLAY
  const auto go = [&](Menu::Input in) { menu.input(in); };
  go(Menu::Input::Down);  // (the main list's first row is a header's; the options are further on)
  while (menu.view() == Menu::View::Main) {
    const auto& rows = menu.rows();
    if (rows[static_cast<std::size_t>(menu.cursor())].text == "OPTIONS") go(Menu::Input::Take);
    else go(Menu::Input::Down);
  }
  while (menu.rows()[static_cast<std::size_t>(menu.cursor())].text != "VIDEO") go(Menu::Input::Down);
  go(Menu::Input::Take);
  while (menu.rows()[static_cast<std::size_t>(menu.cursor())].text != "DISPLAY") go(Menu::Input::Down);
  // left and right only choose: nothing is asked of the window until A
  go(Menu::Input::Right);
  CHECK(menu.frame().kind == Menu::Action::Kind::None);
  go(Menu::Input::Right);
  go(Menu::Input::Left);
  CHECK(menu.frame().kind == Menu::Action::Kind::None);
  go(Menu::Input::Take);
  Menu::Action a = menu.frame();
  CHECK(a.kind == Menu::Action::Kind::Display);
  CHECK(a.display.mode == DisplayMode::Borderless);
  // A again, with nothing new chosen, asks for nothing
  menu.setDisplay([&] { DisplayChoices n = c; n.setting = a.display; return n; }(), 0);
  go(Menu::Input::Take);
  CHECK(menu.frame().kind == Menu::Action::Kind::None);
  // a choice let go on leaving the page is not kept
  go(Menu::Input::Right);
  go(Menu::Input::Back);
  go(Menu::Input::Take);
  while (menu.rows()[static_cast<std::size_t>(menu.cursor())].text != "DISPLAY") go(Menu::Input::Down);
  CHECK(menu.rows()[static_cast<std::size_t>(menu.cursor())].value == "BORDERLESS");
  // told a screen mode waits, the menu takes nothing but keeping it or putting it back
  c.setting.mode = DisplayMode::Fullscreen;
  menu.setDisplay(c, 9);
  go(Menu::Input::Down);
  CHECK(menu.frame().kind == Menu::Action::Kind::None);
  go(Menu::Input::Right);  // (keeping is the deliberate press)
  CHECK(menu.frame().kind == Menu::Action::Kind::DisplayKeep);
  go(Menu::Input::Take);  // A puts the old one back
  CHECK(menu.frame().kind == Menu::Action::Kind::DisplayUndo);
  go(Menu::Input::Back);
  CHECK(menu.frame().kind == Menu::Action::Kind::DisplayUndo);
  go(Menu::Input::Left);
  CHECK(menu.frame().kind == Menu::Action::Kind::DisplayUndo);
}
