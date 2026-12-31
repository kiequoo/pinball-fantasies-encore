#include <algorithm>
#include "Test.h"
#include "game/PauseMenu.h"

using namespace encore;

TEST(pause_menu_has_the_artwork_row_only_where_there_is_artwork) {
  const auto has = [](const PauseMenu& m) {
    for (const PauseItem i : m.items())
      if (i == PauseItem::Artwork) return true;
    return false;
  };
  CHECK(has(PauseMenu(true)));
  CHECK(!has(PauseMenu(false)));
}

TEST(pause_menu_cursor_goes_round_the_ends_and_starts_on_resume) {
  PauseMenu m(true);
  CHECK(m.current() == PauseItem::Resume);
  m.move(-1);
  CHECK(m.current() == PauseItem::Leave);
  m.move(1);
  CHECK(m.current() == PauseItem::Resume);
  m.move(2);
  CHECK(m.current() == PauseItem::Scrolling);
}

TEST(pause_menu_settings_say_their_values_and_actions_say_none) {
  PauseValues v;
  CHECK(PauseMenu::value(PauseItem::Angle, v) == "HIGH");
  v.angle = Angle::Higher;
  v.resolution = Resolution::Tall;
  v.lamps = 2;
  CHECK(PauseMenu::value(PauseItem::Angle, v) == "HIGHER");
  CHECK(PauseMenu::value(PauseItem::Resolution, v) == "TALL");
  CHECK(PauseMenu::value(PauseItem::Lamps, v) == "ALL OFF");
  CHECK(PauseMenu::value(PauseItem::Leave, v).empty());
  CHECK(PauseMenu::values(PauseItem::Resolution) == 4);
  CHECK(PauseMenu::values(PauseItem::GiveUp) == 0);
}

TEST(pause_menu_panel_is_as_wide_as_a_row_of_its_letters_and_lit_where_chosen) {
  PauseMenu m(true);
  const DotBoard b = m.board(PauseValues{}, PadStyle::Xbox);
  CHECK(b.width == 191);
  CHECK(static_cast<int>(b.dots.size()) == b.width * b.height);
  // the cursor's dots are in the brightest colour of the panel
  int brightest = 0;
  for (const Rgb& c : b.dots) brightest = std::max<int>(brightest, c.g);
  CHECK(brightest == 214);
}

TEST(pause_menu_has_no_angle_where_the_table_has_none) {
  const PauseMenu dreams(false, false);
  for (const PauseItem i : dreams.items()) CHECK(i != PauseItem::Angle);
  CHECK(PauseMenu(true, true).items().size() == dreams.items().size() + 2);
}

TEST(pause_menu_footer_names_the_keys_for_the_keyboard_and_the_buttons_for_a_controller) {
  const PauseMenu m(true);
  const DotBoard keys = m.board(PauseValues{}, PadStyle::Keys), xbox = m.board(PauseValues{}, PadStyle::Xbox);
  CHECK(keys.width == xbox.width);
  CHECK(keys.height == xbox.height);
  bool differs = false;
  for (std::size_t i = 0; i < keys.dots.size(); ++i)
    if (keys.dots[i].g != xbox.dots[i].g || keys.dots[i].r != xbox.dots[i].r) differs = true;
  CHECK(differs);
}

// The rumble's strength is in the menu, off to strong in three steps, as it is on the options page.
TEST(pause_menu_has_the_rumbles_strength) {
  const PauseMenu menu(true, true);
  bool has = false;
  for (const PauseItem i : menu.items()) has = has || i == PauseItem::Rumble;
  CHECK(has);
  CHECK_EQ(PauseMenu::values(PauseItem::Rumble), 3);
  PauseValues v;
  v.rumble = RumbleStrength::Off;
  CHECK(PauseMenu::value(PauseItem::Rumble, v) == "OFF");
  v.rumble = RumbleStrength::Light;
  CHECK(PauseMenu::value(PauseItem::Rumble, v) == "LIGHT");
  v.rumble = RumbleStrength::Strong;
  CHECK(PauseMenu::value(PauseItem::Rumble, v) == "STRONG");
}

// The pad's and the screen's settings are in the menu too, with the words the options page has.
TEST(pause_menu_has_the_pad_the_buttons_and_the_screen) {
  PauseValues v;
  CHECK(PauseMenu::value(PauseItem::PadLayout, v) == "SHOULDER");
  v.classicPad = true;
  CHECK(PauseMenu::value(PauseItem::PadLayout, v) == "CLASSIC");
  CHECK_EQ(PauseMenu::values(PauseItem::ButtonNames), 4);
  const char* names[4] = {"AUTO", "XBOX", "SONY", "NINTENDO"};
  for (int i = 0; i < 4; ++i) {
    v.buttonNames = static_cast<u8>(i);
    CHECK(PauseMenu::value(PauseItem::ButtonNames, v) == names[i]);
  }
  CHECK(PauseMenu::value(PauseItem::Display, v) == "WINDOWED");
  v.display = DisplayMode::Fullscreen;
  v.size = "1280X720";
  CHECK(PauseMenu::value(PauseItem::Display, v) == "FULLSCREEN");
  CHECK(PauseMenu::value(PauseItem::WindowSize, v) == "1280X720");
  v.confirm = 7;  // (a new screen mode waits to be kept)
  CHECK(PauseMenu::value(PauseItem::Display, v) == "KEEP? 7");
  CHECK(PauseMenu::value(PauseItem::WindowSize, v) == "KEEP? 7");
  CHECK(PauseMenu::label(PauseItem::Resolution) == "SCREEN");
  CHECK(PauseMenu::label(PauseItem::WindowSize) == "RESOLUTION");
  v.rumbleNudge = false;
  CHECK(PauseMenu::value(PauseItem::RumbleNudge, v) == "OFF");
  CHECK(PauseMenu::value(PauseItem::RumbleBumpers, v) == "ON");
}
