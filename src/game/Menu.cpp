#include "game/Menu.h"

#include <algorithm>

namespace encore {
namespace {

// The main list's own rows, after the tables (a table's id is its number, 0 to 7).
constexpr int kScores = 100, kOptions = 101, kCredits = 102, kQuit = 103, kHeader = -1;
constexpr int kGroupFirst = 200;  // the options page's sub-pages, by number

// The options, by id.
enum Option : int {
  oBalls, oAngle, oScroll, oMusic, oMusicVol, oEffectsVol, oScreen, oDisplay, oSize, oShape, oSmooth, oColour, oArtwork, oAudio, oDots, oPad, oButtons, oRumble,
  oBumpers, oFlippers, oLaunch, oNudge, oAmiga, oSpeed, oRules, oPlayers, oPortable, oImport, oBack, oCount
};
constexpr const char* kOptionLabel[oCount] = {
    "BALLS",   "ANGLE",   "SCROLLING", "MUSIC",   "MUSIC VOLUME", "EFFECTS VOLUME", "SCREEN",        "DISPLAY", "RESOLUTION", "SHAPE", "SMOOTH SCROLL", "COLOUR",       "ARTWORK",
    "AUDIO MIX","DOTS",    "PAD",       "BUTTONS", "RUMBLE",        "BUMPERS",      "FLIPPERS",
    "LAUNCH",  "NUDGE",   "PHYSICS", "BALL SPEED", "DREAMS RULES", "PLAYERS", "PORTABLE", "IMPORT GAME FILES", "BACK"};

// The options page is a list of sub-pages, each with its own rows.
struct OptionGroup {
  const char* name;
  std::vector<int> options;
};
const std::vector<OptionGroup>& optionGroups() {
  static const std::vector<OptionGroup> groups = {
      {"GAME", {oBalls, oAngle, oScroll, oAmiga, oSpeed, oRules, oPlayers}},
      {"VIDEO", {oScreen, oDisplay, oSize, oShape, oSmooth, oColour, oArtwork, oDots}},
      {"SOUND", {oMusic, oMusicVol, oEffectsVol, oAudio}},
      {"CONTROLLER", {oPad, oButtons, oRumble, oBumpers, oFlippers, oLaunch, oNudge}},
      {"FILES", {oPortable, oImport}},
  };
  return groups;
}

const char* kCredit[] = {"ORIGINAL GAMES BY", "DIGITAL ILLUSIONS", "PUBLISHED BY",   "21ST CENTURY ENTERTAINMENT",
                         "",                  "THIS ANTHOLOGY IS A FAN", "PROJECT, NOT AFFILIATED", "WITH THEM"};

std::string upper(std::string s) {
  for (char& c : s) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
  return s;
}

}  // namespace

std::vector<MenuGame> gameList(const Library& library) {
  std::vector<MenuGame> games;
  if (library.fantasies)
    games.push_back({GameId::Fantasies, "PINBALL FANTASIES", 0, {"PARTY LAND", "SPEED DEVILS", "BILLION DOLLAR GAMESHOW", "STONES N BONES"}});
  if (library.dreams)
    games.push_back({GameId::Dreams, "PINBALL DREAMS", kDreamsFirst, {"IGNITION", "STEEL WHEEL", "BEAT BOX", "NIGHTMARE"}});
  if (library.dreams2)
    games.push_back({GameId::Dreams2, "PINBALL DREAMS 2", kDreams2First, {"NEPTUNE", "SAFARI", "REVENGE OF THE ROBOT WARRIORS", "STALL TURN"}});
  if (library.illusions)
    games.push_back({GameId::Illusions, "PINBALL ILLUSIONS", kIllusionsFirst, {"CITY JAIL", "BABEWATCH", "EXTREME SPORTS", "VIKINGS"}});
  return games;
}

Menu::Menu(const Library& library, const Config& config, int returningFrom, PortableLock portableLock, bool portableError)
    : games_(gameList(library)), config_(config), options_(config.options), portableLock_(portableLock), portableError_(portableError) {
  rebuild();
  if (returningFrom >= 0)
    for (std::size_t i = 0; i < rows_.size(); ++i)
      if (rows_[i].id == returningFrom) at_ = mainAt_ = static_cast<int>(i);
}

void Menu::rebuild() {
  rows_.clear();
  switch (view_) {
    case View::Main:
      for (const MenuGame& g : games_) {
        if (!rows_.empty()) rows_.push_back({"", "", kHeader, false});
        rows_.push_back({g.title, "", kHeader, false});
        for (int t = 0; t < 4; ++t) rows_.push_back({g.tables[static_cast<std::size_t>(t)], "", g.firstTable + t, true});
      }
      rows_.push_back({"", "", kHeader, false});
      rows_.push_back({"BEST SCORES", "", kScores, true});
      rows_.push_back({"OPTIONS", "", kOptions, true});
      rows_.push_back({"CREDITS", "", kCredits, true});
      rows_.push_back({"QUIT", "", kQuit, true});
      break;
    case View::Options:
      if (group_ < 0) {
        for (std::size_t g = 0; g < optionGroups().size(); ++g)
          rows_.push_back({optionGroups()[g].name, "", kGroupFirst + static_cast<int>(g), true});
      } else {
        const OptionGroup& group = optionGroups()[static_cast<std::size_t>(group_)];
        rows_.push_back({group.name, "", kHeader, false});
        for (const int o : group.options) rows_.push_back({kOptionLabel[o], valueOf(o), o, true});
      }
      rows_.push_back({kOptionLabel[oBack], "", oBack, true});
      break;
    case View::Scores:
    case View::Credits: break;
  }
  at_ = std::clamp(at_, 0, std::max(0, static_cast<int>(rows_.size()) - 1));
  if (!rows_.empty() && !rows_[static_cast<std::size_t>(at_)].selectable) move(1);
}

std::string Menu::valueOf(int o) const {
  const Options& v = options_;
  const auto on = [](bool b) { return std::string(b ? "ON" : "OFF"); };
  switch (o) {
    case oBalls: return std::to_string(v.balls);
    case oAngle: return v.angle == Angle::Low ? "LOW" : v.angle == Angle::Higher ? "HIGHER" : "HIGH";
    case oScroll: return v.scrollSpeed == ScrollSpeed::Hard ? "HARD" : v.scrollSpeed == ScrollSpeed::Soft ? "SOFT" : "MEDIUM";
    case oMusic: return on(!v.noMusic);
    case oMusicVol: return std::to_string(v.musicVolume * 10);
    case oEffectsVol: return std::to_string(v.effectsVolume * 10);
    case oScreen: return v.resolution == Resolution::Normal ? "NORMAL" : v.resolution == Resolution::High ? "HIGH" : v.resolution == Resolution::Full ? "FULL" : "TALL";
    case oDisplay: return std::string(displayModeName(display_.setting.mode)) + (display_.setting.mode != applied_.mode ? " *" : "");
    case oSize: {
      const Size now = shownSize(display_);
      if (now.empty()) return "";
      DisplayChoices was = display_;
      was.setting = applied_;
      return sizeText(now) + (now != shownSize(was) ? " *" : "");
    }
    case oShape: return v.squarePixels ? "SQUARE" : "4:3";
    case oSmooth: return on(v.smoothScroll);
    case oColour: return v.mono ? "MONO" : "COLOUR";
    case oArtwork: return v.originalPictures ? "ORIGINAL" : "REMASTERED";
    case oAudio: return v.sound == Mixing::Original ? "DOS" : v.sound == Mixing::Amiga ? "AMIGA" : "REMASTERED";
    case oDots: return v.dotMatrix == DotMatrix::Bottom ? "BOTTOM" : v.dotMatrix == DotMatrix::Top ? "TOP" : v.dotMatrix == DotMatrix::Left ? "LEFT" : "RIGHT";
    case oPad: return v.classicPad ? "CLASSIC" : "SHOULDERS";
    case oButtons: return v.buttonNames == 1 ? "XBOX" : v.buttonNames == 2 ? "SONY" : v.buttonNames == 3 ? "NINTENDO" : "AUTO";
    case oRumble: return v.rumble == RumbleStrength::Off ? "OFF" : v.rumble == RumbleStrength::Strong ? "STRONG" : "LIGHT";
    case oBumpers: return on(v.rumbleBumpers);
    case oFlippers: return on(v.rumbleFlippers);
    case oLaunch: return on(v.rumbleLaunch);
    case oNudge: return on(v.rumbleNudge);
    case oAmiga: return !v.amiga ? "PC" : v.ntsc ? "AMIGA NTSC" : "AMIGA PAL";
    case oSpeed: return v.ballSpeed == 1 ? "NORMAL" : v.ballSpeed == 2 ? "FAST" : "FASTER";
    case oRules: return v.dreamsRules == 1 ? "1993" : v.dreamsRules == 2 ? "DELUXE" : "FROM FILES";
    case oPlayers: return std::to_string(v.players);
    case oPortable:
      if (portableError_) return "ERROR";
      return portableLock_ != PortableLock::None ? "LOCKED" : on(v.portable);
    default: return "";
  }
}

void Menu::change(int o, int dir) {
  Options& v = options_;
  const auto step = [&](int now, int count) { return (now + dir + count) % count; };
  switch (o) {
    case oBalls: v.balls = v.balls == 5 ? 3 : 5; break;
    case oAngle: {
      const Angle order[] = {Angle::Low, Angle::High, Angle::Higher};
      v.angle = order[step(static_cast<int>(v.angle), 3)];
      break;
    }
    case oScroll: v.scrollSpeed = static_cast<ScrollSpeed>(step(static_cast<int>(v.scrollSpeed), 3)); break;
    case oMusic: v.noMusic = !v.noMusic; break;
    case oMusicVol: v.musicVolume = static_cast<u8>(step(v.musicVolume, 11)); break;
    case oEffectsVol: v.effectsVolume = static_cast<u8>(step(v.effectsVolume, 11)); break;
    case oScreen: v.resolution = static_cast<Resolution>(step(static_cast<int>(v.resolution), 4)); break;
    case oDisplay:  // (a choice, not yet a change: A applies it, see input)
      display_.setting = stepMode(display_, dir);
      break;
    case oSize:
      if (display_.setting.mode == DisplayMode::Borderless) return;
      display_.setting = stepSize(display_, dir);
      break;
    case oShape: v.squarePixels = !v.squarePixels; break;
    case oSmooth: v.smoothScroll = !v.smoothScroll; break;
    case oColour: v.mono = !v.mono; break;
    case oArtwork: v.originalPictures = !v.originalPictures; break;
    case oAudio: v.sound = nextMixing(v.sound); break;
    case oDots: v.dotMatrix = static_cast<DotMatrix>(step(static_cast<int>(v.dotMatrix), 4)); break;
    case oPad: v.classicPad = !v.classicPad; break;
    case oButtons: v.buttonNames = static_cast<u8>(step(v.buttonNames, 4)); break;
    case oRumble: v.rumble = static_cast<RumbleStrength>(step(static_cast<int>(v.rumble), 3)); break;
    case oBumpers: v.rumbleBumpers = !v.rumbleBumpers; break;
    case oFlippers: v.rumbleFlippers = !v.rumbleFlippers; break;
    case oLaunch: v.rumbleLaunch = !v.rumbleLaunch; break;
    case oNudge: v.rumbleNudge = !v.rumbleNudge; break;
    case oAmiga:  // PC, then the Amiga's at PAL's 50 Hz, then at NTSC's 60
      if (!v.amiga) v.amiga = true, v.ntsc = false;
      else if (!v.ntsc) v.ntsc = true;
      else v.amiga = v.ntsc = false;
      break;
    case oSpeed: v.ballSpeed = static_cast<u8>(1 + step(v.ballSpeed - 1, 3)); break;
    case oRules: v.dreamsRules = static_cast<u8>(step(v.dreamsRules, 3)); break;
    case oPlayers: v.players = static_cast<u8>(1 + step(v.players - 1, 4)); break;
    case oPortable:
      // (not while it cannot be changed, or its last change is being shown to have failed)
      if (portableLock_ == PortableLock::None && !portableError_) v.portable = !v.portable;
      if (portableError_) portableErrorShown_ = true;
      break;
    default: return;
  }
  if (o != oDisplay && o != oSize) dirty_ = true;
  rows_[static_cast<std::size_t>(at_)].value = valueOf(o);
}

void Menu::setLooks(Mixing sound, bool originalPictures, DotMatrix dotMatrix, bool portable, PortableLock portableLock,
                    bool portableError, bool squarePixels, bool smoothScroll, u8 musicVolume, u8 effectsVolume) {
  options_.musicVolume = musicVolume;
  options_.effectsVolume = effectsVolume;
  options_.squarePixels = squarePixels;
  options_.smoothScroll = smoothScroll;
  options_.sound = sound;
  options_.originalPictures = originalPictures;
  options_.dotMatrix = dotMatrix;
  options_.portable = portable;
  portableLock_ = portableLock;
  portableError_ = portableError;
  if (view_ == View::Options) rebuild();
}

void Menu::setDisplay(const DisplayChoices& choices, int confirmSeconds) {
  // What is chosen on the page is kept until it is applied or the window changes some other way (F11, a refused mode).
  DisplayChoices now = choices;
  if (choices.setting == applied_) now.setting = display_.setting;
  const bool same = display_.setting == now.setting && display_.desktop == now.desktop && applied_ == choices.setting &&
                    display_.windowed == now.windowed && display_.fullscreen == now.fullscreen && confirm_ == confirmSeconds;
  if (same) return;
  applied_ = choices.setting;
  display_ = now;
  confirm_ = confirmSeconds;
  if (view_ == View::Options) rebuild();
}

void Menu::move(int by) {
  if (rows_.empty()) return;
  const int n = static_cast<int>(rows_.size());
  for (int i = 0; i < n; ++i) {
    at_ = (at_ + by + n) % n;
    if (rows_[static_cast<std::size_t>(at_)].selectable) return;
  }
}

void Menu::show(View view) {
  display_.setting = applied_;  // (a choice not applied is let go)
  if (view_ == View::Main) mainAt_ = at_;
  view_ = view;
  at_ = view == View::Main ? mainAt_ : 0;
  rebuild();
}

/// Back from a sub-page to the list of them, and from the list to the main page (saving what was changed).
void Menu::leaveGroup() {
  if (group_ < 0) {
    leaveOptions(false);
    return;
  }
  display_.setting = applied_;  // (a choice not applied is let go)
  const int was = group_;
  group_ = -1;
  rebuild();
  for (std::size_t i = 0; i < rows_.size(); ++i)
    if (rows_[i].id == kGroupFirst + was) at_ = static_cast<int>(i);
}

void Menu::leaveOptions(bool importToo) {
  group_ = -1;
  if (dirty_ || importToo) pending_.kind = Action::Kind::SaveOptions;
  pending_.importFiles = importToo;
  dirty_ = false;
  show(View::Main);
}

void Menu::input(Input in) {
  if (confirm_ > 0) {  // a screen mode just chosen: kept, or put back (nothing else until then)
    // (A and Back put the old one back, as does time running out: keeping is the deliberate press, right)
    if (in == Input::Right) pending_.kind = Action::Kind::DisplayKeep;
    else if (in != Input::Up && in != Input::Down) pending_.kind = Action::Kind::DisplayUndo;
    return;
  }
  const bool wasArmed = quitArmed_;
  quitArmed_ = false;
  switch (view_) {
    case View::Main: {
      if (in == Input::Up || in == Input::Left) move(-1);
      else if (in == Input::Down || in == Input::Right) move(1);
      else if (in == Input::Back) {
        // (a controller's B is Escape too: one press only says how to quit)
        if (wasArmed) pending_.kind = Action::Kind::Quit;
        else quitArmed_ = true;
      } else if (in == Input::Take && !rows_.empty()) {
        const int id = rows_[static_cast<std::size_t>(at_)].id;
        if (id >= 0 && id < 100) {
          pending_.kind = Action::Kind::OpenTable;
          pending_.table = id;
        } else if (id == kScores) {
          show(View::Scores);
        } else if (id == kOptions) {
          show(View::Options);
        } else if (id == kCredits) {
          show(View::Credits);
        } else if (id == kQuit) {
          pending_.kind = Action::Kind::Quit;
        }
      }
      break;
    }
    case View::Options:
      if (in == Input::Up) move(-1);
      else if (in == Input::Down) move(1);
      else if (in == Input::Back) leaveGroup();
      else {
        const int id = rows_[static_cast<std::size_t>(at_)].id;
        if (id >= kGroupFirst) {  // a sub-page
          if (in == Input::Take) {
            group_ = id - kGroupFirst;
            at_ = 0;
            rebuild();
          }
        } else if (id == oBack) leaveGroup();
        else if (id == oImport) leaveOptions(true);
        else if (id == oDisplay || id == oSize) {
          // Left and right choose; A applies, with the screen asking whether to keep it
          if (in == Input::Take) {
            if (!(display_.setting == applied_)) {
              pending_.kind = Action::Kind::Display;
              pending_.display = display_.setting;
            }
          } else {
            change(id, in == Input::Left ? -1 : 1);
            rows_[static_cast<std::size_t>(at_)].value = valueOf(id);
            rebuild();
          }
        } else {  // left and right choose a value, and A steps on to the next, as it always did
          change(id, in == Input::Left ? -1 : 1);
        }
      }
      break;
    case View::Scores: {
      int count = 0;
      for (const MenuGame& g : games_) count += static_cast<int>(g.tables.size());
      if (in == Input::Back) {
        show(View::Main);
      } else if (in == Input::Take) {  // (the PC's physics' list, or the Amiga's)
        scoresAmiga_ = !scoresAmiga_;
      } else if (count > 0) {  // another table
        scoresTable_ = (scoresTable_ + (in == Input::Left || in == Input::Up ? -1 : 1) + count) % count;
      }
      break;
    }
    case View::Credits: show(View::Main); break;
  }
}

void Menu::key(Key k, bool down) {
  if (!down) return;
  switch (k) {
    case Key::ArrowUp: input(Input::Up); break;
    case Key::ArrowDown: input(Input::Down); break;
    case Key::ArrowLeft: input(Input::Left); break;
    case Key::ArrowRight: input(Input::Right); break;
    case Key::Enter: case Key::Space: input(Input::Take); break;
    case Key::Escape: input(Input::Back); break;
    default:
      if (k >= Key::F1 && k <= Key::F8) {
        const int table = static_cast<int>(k) - static_cast<int>(Key::F1);
        for (const MenuGame& g : games_)
          if (table >= g.firstTable && table < g.firstTable + 4) {
            pending_.kind = Action::Kind::OpenTable;
            pending_.table = table;
          }
      }
      break;
  }
}

int Menu::bannerTable() const {
  if (!banners_ || view_ != View::Main || at_ < 0 || at_ >= static_cast<int>(rows_.size())) return -1;
  const int id = rows_[static_cast<std::size_t>(at_)].id;
  return id >= 0 && id < 8 ? id : -1;
}

Menu::Action Menu::frame() {
  const Action a = pending_;
  pending_ = {};
  return a;
}

int Menu::scoresTableNumber() const {
  int n = scoresTable_;
  for (const MenuGame& g : games_) {
    if (n >= 4) {
      n -= 4;
      continue;
    }
    return g.firstTable + n;
  }
  return -1;
}

ScoreList Menu::shownScores() const {
  const int table = scoresTableNumber();
  if (table < 0 || table >= static_cast<int>(ScoreBook::kTables)) return {};
  if (scores_) return scores_->list(table, scoresAmiga_);
  ScoreList list;  // (no long lists: the four the DOS game keeps, for the PC's physics)
  if (!scoresAmiga_)
    for (const HighScore& h : config_.highScores[static_cast<std::size_t>(table)]) addScore(list, ScoreEntry{h.score, h.name, {}});
  return list;
}

static_assert(static_cast<int>(kScoreListSize) <= Menu::kScoreRows, "the scores page shows a whole list");

namespace {
/// " 1. ABC      1234567 2026-12-31": 31 letters, which the page's 640 dots hold.
std::string scoreLine(int rank, const ScoreEntry& e) {
  std::string line = (rank < 10 ? " " : "") + std::to_string(rank) + ". ";
  for (u8 c : e.name) line += (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ? static_cast<char>(c) : ' ';
  line += ' ';
  for (u8 c : e.score.toAscii()) line += static_cast<char>(c);
  line += ' ' + e.date + std::string(e.date.size() < 10 ? 10 - e.date.size() : 0, ' ');
  return line;
}
}  // namespace

void Menu::draw(Framebuffer& frame, const AskFont& font) const {
  frame.clear(0);
  putTextCentred(frame, font, "PINBALL MIRAGE ANTHOLOGY", 8, 0x20);
  constexpr int kTop = 52, kStep = kLetterH + 2;
  const int bottom = banners_ && view_ == View::Main ? kBannerY - 8 : kHeight - 40;
  const int visible = (bottom - kTop) / kStep;
  const int ox = (frame.width() - kWidth) / 2;  // (the page is 640 wide; a wider screen gets it in the middle, the lists spread to its edges)
  const auto hint = [&](std::string_view text) { putTextCentred(frame, font, text, kHeight - 34, 0x30); };

  if (view_ == View::Credits) {
    int y = 90;
    for (const char* line : kCredit) {
      putTextCentred(frame, font, line, y, 0x10);
      y += kStep;
    }
    hint(pad_ ? "A:BACK" : "ENTER:BACK");
    return;
  }
  if (view_ == View::Scores) {
    int n = scoresTable_;
    for (const MenuGame& g : games_) {
      if (n >= 4) {
        n -= 4;
        continue;
      }
      const std::string& table = g.tables[static_cast<std::size_t>(n)];
      putTextCentred(frame, font, g.title + (scoresAmiga_ ? " - AMIGA PHYSICS" : " - PC PHYSICS"), kTop + 6, 0x30);
      putTextCentred(frame, font, table, kTop + 6 + kStep + 8, 0x20);
      const ScoreList list = shownScores();
      const int y0 = kTop + 6 + 2 * kStep + 12;
      if (list.empty()) putTextCentred(frame, font, "NO SCORES YET", y0, 0x30);
      for (std::size_t i = 0; i < list.size() && static_cast<int>(i) < kScoreRows; ++i)
        putTextCentred(frame, font, scoreLine(static_cast<int>(i) + 1, list[i]), y0 + static_cast<int>(i) * kStep, 0x10);
      break;
    }
    // (the letters have no slash or angle brackets)
    hint(pad_ ? "DPAD:TABLE  A:LIST  B:BACK" : "ARROWS:TABLE  ENTER:LIST  ESC:BACK");
    return;
  }

  const int first = std::clamp(at_ - visible / 2, 0, std::max(0, static_cast<int>(rows_.size()) - visible));
  for (int i = first; i < static_cast<int>(rows_.size()) && i < first + visible; ++i) {
    const Row& r = rows_[static_cast<std::size_t>(i)];
    const int y = kTop + (i - first) * kStep;
    const bool chosen = i == at_;
    if (!r.selectable) {
      putText(frame, font, r.text, ox + 24, y, 0x30);
      continue;
    }
    const int sub = view_ == View::Options && r.id >= oBumpers && r.id <= oNudge ? 2 * kLetterW : 0;  // (the rumble's own, under RUMBLE)
    const int x = view_ == View::Main ? (r.id >= 0 && r.id < kIllusionsFirst + 4 ? 80 : 24) : 40 + sub;
    const int xs = ox + x;  // (tables stand in under their game's name; the rest is at the edge)
    putText(frame, font, r.text, xs, y, chosen ? 0x20 : 0x10);
    if (!r.value.empty()) putText(frame, font, r.value, ox + 40 + 20 * kLetterW, y, chosen ? 0x20 : 0x10);
    if (chosen) putArrow(frame, xs - kLetterW - 6, y + kLetterH / 2 - 10, 1);
  }
  if (first > 0) putMore(frame, ox + 612, kTop - 6, true, 1);
  if (first + visible < static_cast<int>(rows_.size())) putMore(frame, ox + 612, kTop + visible * kStep, false, 1);
  if (confirm_ > 0) hint((pad_ ? "KEEP? A:UNDO  RIGHT:KEEP  " : "KEEP? ENTER:UNDO  RIGHT:KEEP  ") + std::to_string(confirm_));
  else if (view_ == View::Options && !(display_.setting == applied_)) hint(pad_ ? "A:APPLY DISPLAY  B:BACK" : "ENTER:APPLY DISPLAY  ESC:BACK");
  else if (quitArmed_) hint(pad_ ? "PRESS B AGAIN TO QUIT" : "PRESS ESC AGAIN TO QUIT");
  else if (view_ == View::Main) hint(pad_ ? "A:PLAY" : "ENTER:PLAY  F1-F8:TABLE");
  else {  // the options: what the buttons do on the row (left and right choose; A opens a sub-page or goes back)
    const int id = rows_.empty() ? -1 : rows_[static_cast<std::size_t>(at_)].id;
    if (id >= kGroupFirst) hint(pad_ ? "A:OPEN  B:BACK" : "ENTER:OPEN  ESC:BACK");
    else if (id == oBack || id == oImport) hint(pad_ ? "A:SELECT  B:BACK" : "ENTER:SELECT  ESC:BACK");
    else hint(pad_ ? "A:NEXT  LEFT RIGHT:CHANGE" : "ENTER:NEXT  LEFT RIGHT:CHANGE");
  }
}

}  // namespace encore
