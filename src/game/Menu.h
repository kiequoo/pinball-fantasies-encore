#pragma once
// The menu the games are chosen from. It belongs to no game: its rows come from the library of
// installed games (data/Library.h), so it shows Pinball Fantasies, Pinball Dreams or both, and a
// game added later is a few lines in `gameList`. It is drawn in the app's own letters
// (gfx/Letters.h), as the import screen is, and holds no file of any game.
//
// A table is named by its number as the app has it: 0 to 3 Pinball Fantasies', 4 to 7 Pinball Dreams'
// (kDreamsFirst), 8 to 11 Pinball Dreams 2' (kDreams2First), which is what App::openTable, the high scores and the recordings use.
#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "core/Keys.h"
#include "core/PadMap.h"
#include "data/Library.h"
#include "game/Config.h"
#include "game/DisplaySetting.h"
#include "game/ScoreList.h"
#include "gfx/Framebuffer.h"
#include "gfx/Letters.h"

namespace encore {

constexpr int kDreamsFirst = 4;
constexpr int kDreams2First = 8;  ///< Pinball Dreams 2's four (Neptune, Safari, Revenge of the Robot Warriors, Stall Turn)
constexpr int kIllusionsFirst = 12;  ///< Pinball Illusions' four, played by our own engine (IllusionsGame)

/// An installed game as the menu lists it.
struct MenuGame {
  GameId id;
  std::string title;
  int firstTable;                    ///< the app's number for its first table
  std::array<std::string, 4> tables;
};

/// The games in `library`, in the order they are listed.
std::vector<MenuGame> gameList(const Library& library);

class Menu {
 public:
  static constexpr int kWidth = 640, kHeight = 480;  ///< the page; a wider screen gets a wider frame, the page in its middle
  /// The frame's width for a window of w by h: 640, or wider to fill the window (as far as 1280).
  static int frameWidth(int w, int h) { return h <= 0 ? kWidth : std::clamp((w * kHeight / h + 1) & ~1, +kWidth, 2 * kWidth); }

  /// `returningFrom` is the table come back from, which the cursor starts on, or -1.
  Menu(const Library& library, const Config& config, int returningFrom, PortableLock portableLock = PortableLock::None,
       bool portableError = false);

  /// What the player asked for; each is reported once, by frame().
  struct Action {
    enum class Kind { None, OpenTable, SaveOptions, Quit, Display, DisplayKeep, DisplayUndo } kind = Kind::None;
    DisplaySetting display;  ///< with Display: the window as the options page now has it
    int table = 0;
    bool importFiles = false;  ///< IMPORT GAME FILES was chosen; it comes after any saving
  };

  enum class View { Main, Options, Scores, Credits };
  View view() const { return view_; }

  enum class Input { Up, Down, Left, Right, Take, Back };
  void input(Input in);
  /// The keys as the keyboard and (through PadMap) a controller give them. F1 to F8 play the
  /// table of that number when its game is installed.
  void key(Key key, bool down);
  Action frame();

  const Options& options() const { return options_; }

  /// The long lists of best scores, which the scores page shows (twenty a table, the PC's physics and the Amiga's apart).
  /// Without them it shows the four the config has, as the DOS game keeps them. The book must outlive the menu.
  void setScores(const ScoreBook* scores) { scores_ = scores; }
  /// What the scores page shows now, for tests: the app's number of the table, and which list.
  int scoresTableShown() const { return scoresTableNumber(); }
  bool scoresAmiga() const { return scoresAmiga_; }
  static constexpr int kScoreRows = 10;  ///< lines of the list the page has room for: all of it
  /// What the options page shows that the app changes elsewhere (keys, a failed move).
  void setLooks(Mixing sound, bool originalPictures, DotMatrix dotMatrix, bool portable, PortableLock portableLock,
                bool portableError, bool squarePixels, bool smoothScroll, u8 musicVolume, u8 effectsVolume);
  /// The window as it is and what it can be, every frame; `confirmSeconds` while a new screen mode waits to be kept (0: none).
  void setDisplay(const DisplayChoices& choices, int confirmSeconds);
  bool portableErrorShown() const { return portableErrorShown_; }
  void setPadText(PadStyle style) { pad_ = style != PadStyle::Keys; }

  /// The table banners (440 by 95 dots at kBannerX, kBannerY) are drawn by the app, over the frame,
  /// when it has their pictures: the main list then leaves their place free, and `bannerTable`
  /// says which table's is shown, or -1 for none.
  static constexpr int kBannerX = 100, kBannerY = 343, kBannerW = 440, kBannerH = 95;
  void setBanners(bool on) { banners_ = on; }
  int bannerTable() const;

  /// Draws into `frame` (kWidth by kHeight) with `font`: banks 0x10 plain, 0x20 chosen, 0x30 dim,
  /// and colour 1 for the arrow, as App::askPalette sets them.
  void draw(Framebuffer& frame, const AskFont& font) const;

  /// The options page's rows, for tests: label and value as shown.
  struct Row {
    std::string text, value;
    int id = -1;           ///< a table's number, an option's, or a main row's (see Menu.cpp)
    bool selectable = true;
  };
  const std::vector<Row>& rows() const { return rows_; }
  int cursor() const { return at_; }

 private:
  void rebuild();
  void move(int by);
  void change(int option, int dir);
  void leaveOptions(bool importToo);
  void leaveGroup();
  void show(View view);
  std::string valueOf(int option) const;
  int scoresTableNumber() const;  ///< the app's number for the table the scores page shows, or -1
  ScoreList shownScores() const;

  std::vector<MenuGame> games_;
  const Config& config_;
  Options options_;
  View view_ = View::Main;
  std::vector<Row> rows_;
  int at_ = 0;
  const ScoreBook* scores_ = nullptr;
  bool scoresAmiga_ = false;  ///< the page shows the Amiga physics' list, not the PC's
  int scoresTable_ = 0;  ///< the table the scores page shows: an index into every table of every game listed
  int mainAt_ = 0;       ///< where the cursor was in the main list, for coming back to it
  DisplayChoices display_;  ///< what the page shows: the window as chosen on it, not yet applied if it differs from `applied_`
  DisplaySetting applied_;  ///< the window as it is
  int confirm_ = 0;
  int group_ = -1;  ///< the options sub-page shown, or -1 for the list of them
  bool quitArmed_ = false, dirty_ = false, pad_ = false, banners_ = false;
  PortableLock portableLock_;
  bool portableError_, portableErrorShown_ = false;
  Action pending_;
};

}  // namespace encore
