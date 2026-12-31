#include <algorithm>
#include "Test.h"
#include "game/PauseMenu.h"

using namespace encore;

TEST(pause_menu_has_the_artwork_row_only_where_there_is_artwork) {
  CHECK(PauseMenu(true).has(PauseItem::Artwork));
  CHECK(!PauseMenu(false).has(PauseItem::Artwork));
}

TEST(pause_menu_cursor_goes_round_the_ends_and_starts_on_resume) {
  PauseMenu m(true);
  CHECK(m.current() == PauseItem::Resume);
  m.move(-1);
  CHECK(m.current() == PauseItem::Leave);
  m.move(1);
  CHECK(m.current() == PauseItem::Resume);
  m.move(2);
  CHECK(m.current() == PauseItem::GroupVideo);
}

TEST(pause_menu_settings_are_on_sub_pages_that_go_back_to_their_row) {
  PauseMenu m(true);
  CHECK(!m.inGroup());
  m.move(2);  // VIDEO
  m.enter(m.current());
  CHECK(m.inGroup());
  CHECK(m.current() == PauseItem::Resolution);
  bool display = false;
  for (const PauseItem i : m.items()) display = display || i == PauseItem::Display;
  CHECK(display);
  CHECK(m.items().back() == PauseItem::Back);
  CHECK(m.back());
  CHECK(!m.inGroup());
  CHECK(m.current() == PauseItem::GroupVideo);  // (the cursor is on the row it went in by)
  CHECK(!m.back());
  // a sub-page's panel is shorter than the list of everything was
  m.enter(PauseItem::GroupSound);
  CHECK(m.items().size() == 5);  // (music, its volume, the effects' volume, the sound, back)
}

TEST(pause_menu_settings_say_their_values_and_actions_say_none) {
  PauseValues v;
  v.musicVolume = 7;
  v.effectsVolume = 0;
  CHECK(PauseMenu::value(PauseItem::MusicVolume, v) == "70%");
  CHECK(PauseMenu::value(PauseItem::EffectsVolume, v) == "0%");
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
  CHECK(PauseMenu(true, true).has(PauseItem::Angle));
  CHECK(!dreams.has(PauseItem::Angle));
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
  CHECK(menu.has(PauseItem::Rumble));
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
