#include "game/App.h"
#include "data/PmaxLibrary.h"
#include "engine/illusions/StageFile.h"
#include "game/IllusionsGame.h"
#include "game/IllusionsPlayer.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <bit>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <ctime>
#include <memory>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>

#include "core/DataMove.h"
#include "core/Error.h"
#include "core/File.h"
#include "core/Log.h"
#include "gfx/Layout.h"
#include "core/Png.h"
#include "game/Art.h"
#include "game/FileBrowser.h"
#include "game/Import.h"
#include "game/Release.h"
#include "platform/DataLocator.h"
#include "data/Library.h"
#include "engine/dreams/DreamsGame.h"
#include "gfx/Letters.h"
#include "platform/ImageFile.h"
#include "platform/SystemKeys.h"

namespace encore {
namespace {

constexpr double kFrame = 1.0 / 60.0;  ///< the menu and the tables both run 60 frames a second

/// The table's 240- and 350-line screens fill a 4:3 display, so their pixels are not
/// square. The full-height mode keeps the 350-line pixel shape and shows the whole table; the
/// tall one shows it with square pixels, as the 240-line screen has them.
double tablePixelAspect(const encore::PlayableTable& table) {
  if (table.options().resolution == Resolution::Tall) return 1.0;
  // (Pinball Illusions' 336-wide picture is drawn for square dots: its bumpers are round in it, and stretched to 4:3 they come out squashed. Its Normal and
  // High keep the square dots; Full is stretched as the other games' Full is, so that the three sizes mean the same on every table)
  if (table.screenWidth() != 320) return table.options().resolution == Resolution::Full ? (4.0 / 3.0) / (table.screenWidth() / 350.0) : 1.0;
  // (by the screen's own height: with the display beside it, a scrolling screen's frame is
  // taller than the screen whose pixels it keeps)
  const int shaped = table.options().resolution == Resolution::Normal ? 240 : 350;
  return (4.0 / 3.0) / (320.0 / shaped);
}

/// The log, kept beside the game's other things so that a player can send it with a report:
/// this start's, and the one before it, since a start that goes wrong is usually followed by
/// another, which would otherwise write over what it found.
constexpr const char* kLogFile = "log.txt";
constexpr const char* kPreviousLogFile = "log-previous.txt";

void startLog(const std::filesystem::path& dir) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (std::filesystem::exists(dir / kLogFile, ec)) std::filesystem::rename(dir / kLogFile, dir / kPreviousLogFile, ec);
  log::toFile(dir / kLogFile);
  const std::time_t now = std::time(nullptr);
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", std::localtime(&now));
  const std::string_view version = thisRelease().empty() ? "dev" : thisRelease();
  log::info("Pinball Mirage Anthology " + std::string(version) + " on " + SDL_GetPlatform() + ", started " + stamp);
}


/// The font picture, as slots into the handful of colours it is drawn with.
AskFont loadAskFont(const std::filesystem::path& path) {
  AskFont font;
  const auto image = loadImageFile(path);
  if (!image) {
    log::error("cannot read the letters in " + path.string());
    return font;
  }
  font.width = image->width;
  font.height = image->height;
  font.index.resize(static_cast<std::size_t>(font.width) * font.height);
  for (std::size_t i = 0; i < font.index.size(); ++i) {
    const Rgb c{image->pixels[i * 4], image->pixels[i * 4 + 1], image->pixels[i * 4 + 2]};
    std::size_t slot = 0;
    while (slot < font.colors.size() &&
           (font.colors[slot].r != c.r || font.colors[slot].g != c.g || font.colors[slot].b != c.b))
      ++slot;
    // The picture is drawn with a few colours, as the original's font was; anything past
    // what a bank of the palette holds takes the nearest slot already known, the first.
    if (slot == font.colors.size()) {
      if (font.colors.size() >= 16) slot = 0;
      else font.colors.push_back(c);
    }
    font.index[i] = static_cast<u8>(slot);
  }
  return font;
}

std::filesystem::path executableDir() {
  const char* base = SDL_GetBasePath();
  return base ? std::filesystem::path(base) : std::filesystem::current_path();
}

/// Whether there is something at the path; what cannot be looked at is not there. On Windows a
/// drive with no card or disc in it answers "not ready", and the build's own folder, looked for
/// first, can be on such a drive (D:, on GitHub's builders).
bool present(const std::filesystem::path& path) {
  std::error_code ec;
  return std::filesystem::exists(path, ec);
}

/// A picture, if it is there and can be read; otherwise nothing, and why not (nothing said when
/// it is simply not there). A drive can fail to answer for a moment (a card, a machine just
/// woken), so what cannot be looked at or read is tried once more before it is given up.
std::optional<RgbaImage> readPicture(const std::filesystem::path& path, std::string& why) {
  why.clear();
  for (int attempt = 0; attempt < 2; ++attempt) {
    std::error_code ec;
    const bool there = std::filesystem::exists(path, ec);
    if (ec) {
      why = path.string() + " cannot be looked at (" + ec.message() + ")";
      continue;
    }
    if (!there) {
      why.clear();
      return std::nullopt;
    }
    if (auto picture = loadImageFile(path)) return picture;
    why = path.string() + " cannot be read";
  }
  return std::nullopt;
}

/// The keys the game understands, from SDL key codes (the original layout: Shift, Ctrl or
/// Alt for the flippers, Space to nudge, Down to pull the plunger, F1-F4 for the tables).
Key keyFor(SDL_Keycode k) {
  switch (k) {
    case SDLK_LSHIFT: return Key::ShiftLeft;
    case SDLK_RSHIFT: return Key::ShiftRight;
    case SDLK_LCTRL: return Key::ControlLeft;
    case SDLK_RCTRL: return Key::ControlRight;
    case SDLK_LALT: return Key::AltLeft;
    case SDLK_RALT: return Key::AltRight;
    case SDLK_SPACE: return Key::Space;
    case SDLK_DOWN: return Key::ArrowDown;
    case SDLK_UP: return Key::ArrowUp;
    case SDLK_LEFT: return Key::ArrowLeft;
    case SDLK_RIGHT: return Key::ArrowRight;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return Key::Enter;
    case SDLK_ESCAPE: return Key::Escape;
    default: break;
  }
  if (k >= SDLK_F1 && k <= SDLK_F8) return static_cast<Key>(static_cast<int>(Key::F1) + static_cast<int>(k - SDLK_F1));
  if (k >= SDLK_1 && k <= SDLK_8) return static_cast<Key>(static_cast<int>(Key::Digit1) + static_cast<int>(k - SDLK_1));
  if (k >= SDLK_A && k <= SDLK_Z) return static_cast<Key>(static_cast<int>(Key::A) + static_cast<int>(k - SDLK_A));
  return Key::None;
}

}  // namespace

App::App(AppOptions options) : options_(std::move(options)), frame_(640, 480) {}

bool App::init() {
  // Who this is, for the system: on Linux the identifier is the window's app id, which is how
  // the desktop matches the window to its menu entry and icon (see packaging/linux).
  SDL_SetAppMetadata("Pinball Mirage Anthology", nullptr, "org.encore.pinball-mirage-anthology");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
    log::error(std::string("SDL_Init: ") + SDL_GetError());
    return false;
  }
  // Portable (a portable.txt beside the program) is read first: the system's folder is then
  // not so much as made.
  portable_ = portableMode();
  // (before the log is started: it is one of the things that move, and a new one would stop the move)
  migrateOldPreferences();
  saveDir_ = preferencesDir();
  startLog(saveDir_);
  if (portable_) log::info("portable: the game's things are in " + saveDir_.string());
  discardStaleMove(saveDir_);
  shaderDir_ = executableDir() / "shaders";
  // Whether the server has newer HD pictures is asked at once, so that the answer is usually
  // there by the time the question could be put.
  if (!options_.hdDir && !options_.video && !options_.screenshot)
    artCheck_ = std::async(std::launch::async, [] {
      std::string error;
      auto set = fetchArtSet(&error);
      if (!set) log::info("HD pictures: no word from the server (" + error + ")");
      return set;
    });
  // And, for a release, whether there is a newer one.
  if (!thisRelease().empty() && !options_.video && !options_.screenshot)
    releaseCheck_ = std::async(std::launch::async, [] {
      std::string error;
      auto release = fetchLatestRelease(&error);
      if (!release) log::info("new release: no word from the server (" + error + ")");
      return release;
    });

  if (!window_.create("Pinball Mirage Anthology", 640 * std::max(1, options_.windowScale) / 2,
                      480 * std::max(1, options_.windowScale) / 2))
    return false;
  // In a window, borderless or in a screen mode of its own, as it was left last time, unless told otherwise.
  {
    DisplaySetting d;
    if (const auto saved = file::readAll(saveDir_ / "display.txt")) {
      if (const auto parsed = parseDisplay(std::string(saved->begin(), saved->end()))) d = *parsed;
    } else if (const auto old = file::readAll(saveDir_ / "fullscreen.txt")) {
      d = displayFromLegacy(std::string(old->begin(), old->end()));  // (from before there were three)
    }
    // (a recording filmed, or a picture taken, is in a window of its own, unless asked for otherwise)
    const bool plain = options_.video || options_.screenshot;
    if (plain) d = DisplaySetting{};
    if (options_.fullscreen) d.mode = d.mode == DisplayMode::Windowed ? DisplayMode::Borderless : d.mode;
    if (options_.display) d.mode = *options_.display;
    if (options_.video) d.mode = DisplayMode::Windowed;
    desktopSize_ = window_.desktopSize();
    fullscreenSizes_ = window_.fullscreenSizes();
    if (d.window.empty()) d.window = window_.pixelSize();
    else if (!plain) window_.setDisplay(DisplayMode::Windowed, d.window);
    if (d.mode != DisplayMode::Windowed) {
      // macOS slides into fullscreen over about a second, stretching whatever the window last
      // showed to the shape of the screen as it goes: the first frames of the intro would be
      // seen pulled wide and then snap back. So the window shows black while it goes, and
      // nothing is drawn until it has arrived; the intro then starts at its final size.
      glClearColor(0, 0, 0, 1);
      glClear(GL_COLOR_BUFFER_BIT);
      window_.swap();
      window_.setDisplay(d.mode, d.mode == DisplayMode::Fullscreen ? d.fullscreen : Size{});
      d.mode = window_.mode();
      const auto before = std::chrono::steady_clock::now();
      SDL_SyncWindow(window_.handle());
      const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - before);
      log::info(std::string(displayModeName(d.mode)) + " reached in " + std::to_string(waited.count()) + " ms");
      lastFullscreen_ = d.mode;
    }
    display_ = d;
    displayEventsIgnoredUntil_ = SDL_GetTicks() + 1000;
  }
  // The window's context is current from here, so the driver can be asked for its functions.
  if (!loadGlFunctions()) {
    log::error("this computer's OpenGL is missing what the renderer needs (4.1 core)");
    return false;
  }
  if (!renderer_.init(shaderDir_, 640, 480, 1.0)) return false;
  {
    const auto shape = file::readAll(saveDir_ / "shape.txt");
    squarePixels_ = options_.squarePixels || (shape && !shape->empty() && (*shape)[0] == '1');
    const auto smooth = file::readAll(saveDir_ / "smooth.txt");
    smooth_ = options_.smoothEdges.value_or(smooth && !smooth->empty() ? (*smooth)[0] == '1' : true);
  }
  renderer_.setSmoothEdges(smooth_);
  {
    const auto saved = file::readAll(saveDir_ / "volume.txt");  // "music effects", in tenths
    int m = 10, e = 10;
    if (saved && std::sscanf(std::string(saved->begin(), saved->end()).c_str(), "%d %d", &m, &e) == 2) {
      musicVolume_ = std::clamp(m, 0, 10);
      effectsVolume_ = std::clamp(e, 0, 10);
    }
  }
  {
    const auto saved = file::readAll(saveDir_ / "crt.txt");
    setCrt(options_.crt.value_or(saved && !saved->empty() && (*saved)[0] == '1'));
  }
  {
    // The letters come with this version, not from the original, so the questions about the
    // remastered pictures and a newer release can be put before a single game file is there. The fetched set has them too, so
    // that they can change without a release: once there, they are used instead (and --hd-dir's
    // before either). If those cannot be read, the application's own still can.
    const std::filesystem::path own = executableDir() / "font.png";
    std::filesystem::path letters = own;
    if (options_.hdDir && present(*options_.hdDir / "font.png")) letters = *options_.hdDir / "font.png";
    else if (const auto fetched = installedArt(saveDir_); fetched && present(fetched->dir / "font.png"))
      letters = fetched->dir / "font.png";
    askFont_ = loadAskFont(letters);
    if (askFont_.width == 0 && letters != own) askFont_ = loadAskFont(own);
    // Without letters there is no way to put a question, and no question means no offer.
    if (askFont_.width == 0) log::error("the letters could not be read; not offering the remastered pictures");
  }
  // Copies of the games the player asked to take in (--import), before they are looked for.
  for (const auto& path : options_.imports) {
    const ImportResult result = importGame(path, preferencesDir());
    std::fputs((result.message + "\n").c_str(), stdout);
  }
  // The player's own copies of the games: the game does not fetch them.
  library_ = scanLibrary(locateGameData(options_.dataDir), options_.dreams, preferencesDir());
  if (library_.empty() && !options_.dataDir && askFont_.width != 0) {
    // Nothing to play yet: the player is shown where to take a copy in from, in the window.
    log::info("no game files were found; offering to import them");
    bool changed = false;
    if (!importScreen(true, changed)) {
      running_ = false;
      return true;
    }
    library_ = scanLibrary(locateGameData(options_.dataDir), options_.dreams, preferencesDir());
  }
  if (library_.empty()) {
    log::error("no game files were found");
    reportMissingGameData();
    return false;
  }
  if (library_.fantasies) {
    files_ = *library_.fantasies;
    log::info("Pinball Fantasies: " + files_.directory.string());
  }
  if (library_.dreams) log::info("Pinball Dreams: " + library_.dreams->string());
  if (library_.dreams2) log::info("Pinball Dreams 2: " + library_.dreams2->string());
  // Options and high scores live in this version's own folder, never in the game folder.
  config_ = Config::load(saveDir_, library_.fantasies ? library_.fantasies->directory : std::filesystem::path());
  if (options_.resolution) config_.options.resolution = *options_.resolution;
  config_.options.portable = portable_;
  scores_ = encore::ScoreBook::load(saveDir_, config_);

  if (!offerArt()) return false;
  // Gone to fetch the new release: the game ends here, as when it is quit.
  if (!offerRelease()) {
    running_ = false;
    return true;
  }
  loadHdPictures();
  {
    const auto saved = file::readAll(saveDir_ / "hd.txt");
    renderer_.setHdEnabled(options_.hd.value_or(!saved || saved->empty() || (*saved)[0] != '0'));
    if (options_.hd) setHd(*options_.hd);
  }
  {
    // '1' balanced, '0' the driver's own, '2' the Amiga's (and anything else balanced)
    const auto saved = file::readAll(saveDir_ / "sfx.txt");
    const char c = saved && !saved->empty() ? static_cast<char>((*saved)[0]) : '1';
    mixing_ = c == '0' ? Mixing::Original : c == '2' ? Mixing::Amiga : Mixing::Balanced;
  }
  {
    const auto saved = file::readAll(saveDir_ / "dotmatrix.txt");
    const int c = saved && !saved->empty() ? (*saved)[0] - '0' : 0;
    dotMatrix_ = c >= 0 && c <= 3 ? static_cast<DotMatrix>(c) : DotMatrix::Bottom;
  }
  {
    const auto saved = file::readAll(saveDir_ / "pad.txt");
    config_.options.classicPad = saved && !saved->empty() && (*saved)[0] == '1';
    padMap_.layout = config_.options.classicPad ? PadLayout::Classic : PadLayout::Shoulders;
  }
  if (const auto saved = file::readAll(saveDir_ / "amiga.txt"); saved && !saved->empty()) {
    config_.options.amiga = (*saved)[0] == '1';
    config_.options.ntsc = saved->size() > 1 && (*saved)[1] == '1';
    if (saved->size() > 2 && (*saved)[2] >= '1' && (*saved)[2] <= '3') config_.options.ballSpeed = static_cast<u8>((*saved)[2] - '0');
    if (saved->size() > 3 && (*saved)[3] >= '0' && (*saved)[3] <= '2') config_.options.dreamsRules = static_cast<u8>((*saved)[3] - '0');
    if (saved->size() > 4 && (*saved)[4] >= '1' && (*saved)[4] <= '4') config_.options.players = static_cast<u8>((*saved)[4] - '0');
  }
  if (const auto saved = file::readAll(saveDir_ / "buttons.txt"); saved && !saved->empty())
    if ((*saved)[0] >= '0' && (*saved)[0] <= '3') config_.options.buttonNames = static_cast<u8>((*saved)[0] - '0');
  if (const auto saved = file::readAll(saveDir_ / "rumble.txt"); saved && saved->size() >= 5) {
    const Bytes& r = *saved;
    Options& o = config_.options;
    if (r[0] >= '0' && r[0] <= '2') o.rumble = static_cast<RumbleStrength>(r[0] - '0');
    o.rumbleBumpers = r[1] == '1';
    o.rumbleFlippers = r[2] == '1';
    o.rumbleLaunch = r[3] == '1';
    o.rumbleNudge = r[4] == '1';
  }
  {
    const auto saved = file::readAll(saveDir_ / "trail.txt");
    ballTrail_ = options_.trail.value_or(!saved || saved->empty() || (*saved)[0] != '0');
    if (options_.trail) setBallTrail(*options_.trail);
  }
  sound_ = audio_.open(48000);

  loadDreams();
  // (--dreams-table 1 to 4: Pinball Dreams' tables; 5 to 8: Pinball Dreams 2's)
  if (options_.dreamsTable >= 0 && (options_.dreamsTable < 4 ? !dreams_.empty() : !dreams2_.empty())) {
    openTable(kDreamsFirst + std::min(options_.dreamsTable, 7));
  } else if (!options_.replays.empty() && openReplay(options_.replays[0])) {
    nextReplay_ = 1;
  } else if (options_.table >= kIllusionsFirst + 1 && options_.table <= kIllusionsFirst + 4 && library_.illusions) {
    openTable(options_.table - 1);  // (--table 9 to 12)
  } else if (options_.table >= 1 && options_.table <= 4 && library_.fantasies) {
    openTable(options_.table - 1);
  } else {
    openIntro(options_.skipIntro ? 0 : -1);
  }
  return true;
}

/// The CRT look on or off, remembered for next time.
void App::setSquarePixels(bool on) {
  squarePixels_ = on;
  const char c = on ? '1' : '0';
  file::writeAll(saveDir_ / "shape.txt", ByteView(reinterpret_cast<const u8*>(&c), 1));
  log::info(std::string("picture shape: ") + (on ? "square pixels" : "the original's 4:3"));
}

/// The music's or the effects' volume, in tenths, remembered for next time.
void App::setVolume(bool music, int tenths) {
  (music ? musicVolume_ : effectsVolume_) = std::clamp(tenths, 0, 10);
  const std::string text = std::to_string(musicVolume_) + " " + std::to_string(effectsVolume_);
  file::writeAll(saveDir_ / "volume.txt", ByteView(reinterpret_cast<const u8*>(text.data()), text.size()));
  log::info("volume: music " + std::to_string(musicVolume_ * 10) + "%, effects " + std::to_string(effectsVolume_ * 10) + "%");
  showLooks();
}

void App::setSmooth(bool on) {
  smooth_ = on;
  renderer_.setSmoothEdges(on);
  const char c = on ? '1' : '0';
  file::writeAll(saveDir_ / "smooth.txt", ByteView(reinterpret_cast<const u8*>(&c), 1));
  log::info(std::string("smooth scrolling ") + (on ? "on" : "off"));
}

void App::saveDisplay() {
  const std::string text = formatDisplay(display_);
  file::writeAll(saveDir_ / "display.txt", ByteView(reinterpret_cast<const u8*>(text.data()), text.size()));
  displaySaveDue_.reset();
}

DisplayChoices App::displayChoices() const {
  DisplayChoices c;
  c.setting = display_;
  c.desktop = desktopSize_;
  c.windowed = windowSizes(desktopSize_, display_.window);
  c.fullscreen = fullscreenSizes_;
  return c;
}

int App::displayConfirmSeconds() const {
  if (!displayRevert_) return 0;
  const u64 now = SDL_GetTicks();
  return now >= displayRevert_->deadline ? 1 : static_cast<int>((displayRevert_->deadline - now + 999) / 1000);
}

void App::applyDisplay(DisplaySetting next, bool confirm) {
  const DisplaySetting previous = display_;
  if (next.mode == DisplayMode::Fullscreen && next.fullscreen.empty()) next.fullscreen = desktopSize_;
  window_.setDisplay(next.mode, next.mode == DisplayMode::Fullscreen ? next.fullscreen : next.mode == DisplayMode::Windowed ? next.window : Size{});
  next.mode = window_.mode();  // (borderless, where the screen mode was not to be had)
  SDL_SyncWindow(window_.handle());
  displayEventsIgnoredUntil_ = SDL_GetTicks() + 1000;
  desktopSize_ = window_.desktopSize();
  fullscreenSizes_ = window_.fullscreenSizes();
  if (next.mode != DisplayMode::Windowed) lastFullscreen_ = next.mode;
  display_ = next;
  log::info("window is " + sizeText(window_.pixelSize()) + " (" + (SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?") + ")");
  log::info(std::string("display: ") + displayModeName(next.mode) + " " + sizeText(next.mode == DisplayMode::Fullscreen ? next.fullscreen : next.mode == DisplayMode::Windowed ? next.window : desktopSize_));
  // A screen mode of its own may be one the screen cannot show: it stays only if it is kept.
  const bool risky = next.mode == DisplayMode::Fullscreen && (previous.mode != DisplayMode::Fullscreen || previous.fullscreen != next.fullscreen);
  if (confirm && risky) {
    const DisplaySetting back = displayRevert_ ? displayRevert_->previous : previous;
    displayRevert_ = DisplayRevert{back, SDL_GetTicks() + 10000};
  } else {
    displayRevert_.reset();
    saveDisplay();
  }
}

void App::keepDisplay() {
  displayRevert_.reset();
  saveDisplay();
}

void App::undoDisplay() {
  if (!displayRevert_) return;
  const DisplaySetting back = displayRevert_->previous;
  displayRevert_.reset();
  applyDisplay(back, false);
}

void App::setCrt(bool on) {
  renderer_.setCrt(on);
  const char c = on ? '1' : '0';
  file::writeAll(saveDir_ / "crt.txt", ByteView(reinterpret_cast<const u8*>(&c), 1));
  log::info(std::string("CRT look ") + (on ? "on" : "off"));
}

/// High-resolution replacements for the intro's pictures, named after HdPicture
/// (slide1.png ... slide5.png, left.png, table1.png ... table4.png, hiscores.png). Each file
/// must show the whole original picture, edge to edge, at any size. They come from --hd-dir
/// when it is given (assets/hd, to see changes to them at once), and otherwise from the set
/// fetched from the server (game/Art.h); with neither, the original pictures are shown.
std::filesystem::path App::hdPicturePath(const std::string& name) const {
  if (options_.hdDir) return *options_.hdDir / name;
  return artDir_.empty() ? std::filesystem::path() : artDir_ / name;
}

void App::loadHdPictures() {
  int count = 0;
  for (std::size_t i = 1; i < HdFrame::kCount; ++i) {
    const auto p = static_cast<HdPicture>(i);
    const auto path = hdPicturePath(std::string(hdPictureName(p)) + ".png");
    if (!present(path)) continue;
    const auto image = loadImageFile(path);
    if (!image) {
      log::error("cannot read " + path.string());
      continue;
    }
    renderer_.setHdPicture(p, image->width, image->height, image->pixels.data());
    if (p == HdPicture::LeftRepeat) panelStrip_ = {image->width, image->height};
    ++count;
  }
  if (count) log::info("replacement pictures: " + std::to_string(count));
}

/// The flippers drawn at any angle: a picture of each on its own, if there is one, and
/// otherwise the flipper cut out of the original artwork.
void App::loadFlipperPictures(int table, int dreams) {
  renderer_.clearSpritePictures();
  if (onIllusions()) {  // Pinball Illusions' flippers: one picture for each side, turned about the hinge by the table (the same bat on every table)
    ownFlipperPictures_ = 0;
    sharedFlipper_ = false;
    const auto sides = table_->flipperIsLeft();
    std::string why;
    for (std::size_t f = 0; f < sides.size() && f < 3; ++f)
      if (const auto picture = readPicture(hdPicturePath(sides[f] ? "illusions_flipper_left.png" : "illusions_flipper_right.png"), why)) {
        renderer_.setSpritePicture(f, picture->width, picture->height, picture->pixels.data());
        ownFlipperPictures_ = static_cast<u8>(ownFlipperPictures_ | (1u << f));
      }
    if (const auto ball = readPicture(hdPicturePath("ball.png"), why)) {
      renderer_.setSpritePicture(HdSprite::kBall, ball->width, ball->height, ball->pixels.data());
      ownFlipperPictures_ = static_cast<u8>(ownFlipperPictures_ | 0x80);  // (bit 7: the ball has a picture too)
    }
    if (ownFlipperPictures_) log::info("flipper pictures of Illusions: " + std::to_string(std::popcount(static_cast<unsigned>(ownFlipperPictures_ & 0x7f))));
    return;
  }
  const auto cutOut = table_->flipperPictures();
  const auto sides = table_->flipperIsLeft();
  ownFlipperPictures_ = 0;
  sharedFlipper_ = false;
  // One picture of a bat for every flipper of every table (TableScreen::sharedFlipper), when there
  // is one; otherwise each flipper's own, or the one cut out of the original artwork.
  std::string why;
  // (a Pinball Dreams table has pictures of its own or none: the bat shared by the four tables is not its own)
  if (const auto picture = dreams >= 0 ? std::nullopt : readPicture(hdPicturePath("flipper.png"), why)) {
    renderer_.setSpritePicture(0, picture->width, picture->height, picture->pixels.data());
    ownFlipperPictures_ = static_cast<u8>((1u << cutOut.size()) - 1);
    sharedFlipper_ = true;
    log::info("flipper picture: one for all, " + std::to_string(picture->width) + "x" + std::to_string(picture->height));
  } else if (!why.empty()) {
    log::error("flipper picture: " + why);
  }
  std::array<int, 2> seen{};
  int own = 0;
  for (std::size_t f = 0; f < cutOut.size() && !sharedFlipper_; ++f) {
    const bool left = sides[f];
    const int nth = ++seen[left ? 0 : 1];
    const std::string name = (dreams >= 0 ? "dream_flipper" + std::to_string(dreams + 1) : "flipper" + std::to_string(table + 1)) + (left ? "_left" : "_right") +
                             (nth > 1 ? std::to_string(nth) : "") + ".png";
    const auto picture = readPicture(hdPicturePath(name), why);
    if (!why.empty()) log::error("flipper picture: " + why + "; the original's instead");
    if (picture) {
      renderer_.setSpritePicture(f, picture->width, picture->height, picture->pixels.data());
      ownFlipperPictures_ = static_cast<u8>(ownFlipperPictures_ | (1u << f));
      ++own;
    } else {
      renderer_.setSpritePicture(f, cutOut[f].width, cutOut[f].height, cutOut[f].rgba.data());
    }
  }
  if (own) log::info("flipper pictures: " + std::to_string(own) + " of " + std::to_string(cutOut.size()));

  // What hides the ball, drawn to the replacement playfield, if there is a picture of it: on
  // the playfield and on the ramps, each on its own. Black hides the ball, white does not, and
  // pure red is clear plastic, which shows it greyed.
  renderer_.clearCoverPictures();
  for (int layer = 0; layer < 2; ++layer) {
    const auto path = hdPicturePath((dreams >= 0 ? "dream_hides_ball" + std::to_string(dreams + 1) : "hides_ball" + std::to_string(table + 1)) + (layer ? "_ramps" : "_playfield") + ".png");
    const auto cover = readPicture(path, why);
    if (!cover) {
      if (!why.empty()) log::error("what hides the ball: " + why);
      continue;
    }
    renderer_.setCoverPicture(layer, cover->width, cover->height, cover->pixels.data(), TableData::kWidth, TableData::kHeight);
    log::info("what hides the ball: " + path.filename().string());
  }

  // The ball: its own picture if there is one, and otherwise the original's, saying why.
  auto ball = dreams >= 0 ? readPicture(hdPicturePath("dream_ball.png"), why) : std::nullopt;
  if (!ball && dreams >= 0) why.clear();
  if (!ball && dreams < 0) ball = readPicture(hdPicturePath("ball.png"), why);
  if (ball) {
    renderer_.setSpritePicture(HdSprite::kBall, ball->width, ball->height, ball->pixels.data());
    log::info("ball picture: " + std::to_string(ball->width) + "x" + std::to_string(ball->height));
  } else {
    const auto original = table_->ballPicture();
    renderer_.setSpritePicture(HdSprite::kBall, original.width, original.height, original.rgba.data());
    if (!why.empty()) log::error("ball picture: the original's, as " + why);
    else log::info(std::string("ball picture: the original's, as ") + (artDir_.empty() && !options_.hdDir ? "there are no HD pictures" : "there is none in the HD pictures"));
  }
}

/// The replacement pictures on or off, remembered for next time.
void App::setHd(bool on) {
  renderer_.setHdEnabled(on);
  const char c = on ? '1' : '0';
  file::writeAll(saveDir_ / "hd.txt", ByteView(reinterpret_cast<const u8*>(&c), 1));
  log::info(std::string("replacement pictures ") + (on ? "on" : "off"));
  showLooks();
}

/// How the music and the sounds are mixed, remembered for next time.
void App::setMixing(Mixing m) {
  mixing_ = m;
  const char c = m == Mixing::Original ? '0' : m == Mixing::Amiga ? '2' : '1';
  file::writeAll(saveDir_ / "sfx.txt", ByteView(reinterpret_cast<const u8*>(&c), 1));
  log::info(std::string("sound ") + (m == Mixing::Original ? "as the DOS game's driver mixes it"
                                     : m == Mixing::Amiga  ? "as an Amiga 500 plays it"
                                                           : "remastered"));
  showLooks();
}

/// Where the dot display goes, remembered for next time.
void App::setDotMatrix(DotMatrix place) {
  dotMatrix_ = place;
  const char c = static_cast<char>('0' + static_cast<int>(place));
  file::writeAll(saveDir_ / "dotmatrix.txt", ByteView(reinterpret_cast<const u8*>(&c), 1));
  static constexpr const char* kWhere[] = {"below the table", "above the table", "left of the table", "right of the table"};
  log::info(std::string("the dot display ") + kWhere[static_cast<int>(place)]);
  showLooks();
}

/// Where it goes in this window: beside the table only where there is room on both its sides
/// with the table as tall as the window (a narrower window draws it below). Tells the table
/// too, whose scrolling screens show more rows of it with the display gone from under it.
DotMatrix App::placeDotMatrix() {
  DotMatrix place = dotMatrix_;
  table_->displaySideways = false;
  if (place == DotMatrix::Left || place == DotMatrix::Right) {
    table_->displaySideways = true;
    int w = 0, h = 0;
    window_.drawableSize(w, h);
    const double aspect = squarePixels_ ? 1.0 : tablePixelAspect(*table_);
    if (!boardsFit(w, h, table_->screenWidth(), table_->viewRows(), aspect)) {
      table_->displaySideways = false;
      place = DotMatrix::Bottom;
    }
  }
  table_->dotMatrixTop = place == DotMatrix::Top;
  return place;
}

/// The frame made as big as the table's screen is now, and the renderer told where its display goes.
void App::resizeTableFrame() {
  const DotMatrix place = placeDotMatrix();
  resizeFrame(table_->screenWidth(), table_->screenHeight(), tablePixelAspect(*table_), table_->displayRows(), place, table_->dotGridDisplay());
}

void App::showLooks() {
  config_.options.sound = mixing_;
  config_.options.originalPictures = !renderer_.hdEnabled();
  config_.options.dotMatrix = dotMatrix_;
  config_.options.portable = portable_;
  config_.options.squarePixels = squarePixels_;
  config_.options.smoothScroll = smooth_;
  config_.options.musicVolume = static_cast<u8>(musicVolume_);
  config_.options.effectsVolume = static_cast<u8>(effectsVolume_);
  if (menu_) {
    menu_->setLooks(config_.options.sound, config_.options.originalPictures, dotMatrix_, portable_, portableLock_,
                    portableError_, squarePixels_, smooth_, config_.options.musicVolume, config_.options.effectsVolume);
    if (menuMusic_) menuMusic_->setMixing(mixing_);
    if (menuMusic_) menuMusic_->setVolumes(static_cast<float>(musicVolume_) / 10, static_cast<float>(effectsVolume_) / 10);
  }
  if (table_) {
    table_->music().setMixing(mixing_);
    table_->music().setVolumes(static_cast<float>(musicVolume_) / 10, static_cast<float>(effectsVolume_) / 10);
  }
}

/// The ball's trail on or off, remembered for next time.
void App::setBallTrail(bool on) {
  ballTrail_ = on;
  const char c = on ? '1' : '0';
  file::writeAll(saveDir_ / "trail.txt", ByteView(reinterpret_cast<const u8*>(&c), 1));
  log::info(std::string("ball trail ") + (on ? "on" : "off"));
}

int App::menuWidth() const {
  int w = 0, h = 0;
  window_.drawableSize(w, h);
  return Menu::frameWidth(w, h);
}

void App::resizeFrame(int width, int height, double pixelAspect, int displayRows, DotMatrix place, bool displayGrid) {
  if (frame_.width() != width || frame_.height() != height) frame_ = Framebuffer(width, height);
  renderer_.setPixelAspect(squarePixels_ ? 1.0 : pixelAspect);
  renderer_.setDisplay(displayRows, place, displayGrid);
}

/// Pinball Dreams, where its folder is beside this game's: a page of its own in the menu.
void App::loadDreams() {
  library_.dreams = findDreams(options_.dreams, library_.fantasies ? library_.fantasies->directory : std::filesystem::path(), preferencesDir());
  if (library_.dreams) {
    try {
      std::vector<encore::DreamsData> tables;
      for (int table = 0; table < 4; ++table) tables.push_back(encore::DreamsData::load(*library_.dreams, table));
      dreams_ = std::move(tables);
    } catch (const std::exception& e) {
      log::error(std::string("Pinball Dreams is left out: ") + e.what());
      library_.dreams.reset();
    }
  }
  // Pinball Dreams 2 is a release of its own: it is here when its folder was imported, and from that folder only
  library_.dreams2 = findDreams2(library_.fantasies ? library_.fantasies->directory : std::filesystem::path(), preferencesDir());
  dreams2_.clear();
  if (library_.dreams2) {
    try {
      std::vector<encore::DreamsData> tables;
      for (int table = 0; table < 4; ++table) tables.push_back(encore::DreamsData::load(*library_.dreams2, table));
      dreams2_ = std::move(tables);
    } catch (const std::exception& e) {
      log::error(std::string("Pinball Dreams 2 is left out: ") + e.what());
      library_.dreams2.reset();
    }
  }
}

void App::openMenu(int returningFrom) {
  audio_.setSource({});
  closePauseMenu();
  leavePending_ = false;
  table_.reset();
  replaying_ = fromReplay_ = false;
  showLooks();  // (into the options the menu is made with)
  portableLock_ = portableLock(!portable_, dataSize(saveDir_));
  menu_ = std::make_unique<Menu>(library_, config_, returningFrom, portableLock_, portableError_);
  menu_->setScores(&scores_);
  // The tune is an installed game's: Pinball Fantasies' menu music, or the music Pinball Dreams chooses its tables to.
  menuMusic_ = std::make_unique<MusicDriver>(48000);
  std::optional<Bytes> mod;
  if (library_.fantasies) mod = file::readAll(library_.fantasies->menuMusic);
  else if (library_.dreams)
    if (const auto select = file::findCaseInsensitive(*library_.dreams, "SELECT.MOD")) mod = file::readAll(*select);
  if (mod && menuMusic_->load(*mod)) menuMusic_->start();
  holdHd(false);
  showLooks();
  resizeFrame(menuWidth(), Menu::kHeight, 1.0);
  audio_.setSource([m = menuMusic_.get()](float* out, int frames) { m->render(out, frames); });
}

void App::openIntro(int returningFrom) { openMenu(returningFrom); }

void App::holdHd(bool ignition) {
  if (ignition && !hdBeforeIgnition_) {
    hdBeforeIgnition_ = renderer_.hdEnabled();
    renderer_.setHdEnabled(false);
  } else if (!ignition && hdBeforeIgnition_) {
    renderer_.setHdEnabled(*hdBeforeIgnition_);
    hdBeforeIgnition_.reset();
  }
}

/// A table to play on; with `recording`, the table that recording was played on, which then
/// plays it back.
/// A Pinball Illusions table: the original's start-up is run (or taken from the cache) to the first ball, and our engine plays it from there.
void App::openIllusions(int index, const encore::IllusionsRecording* again) {
  audio_.setSource({});
  menu_.reset();
  menuMusic_.reset();
  closePauseMenu();
  leavePending_ = false;
  table_.reset();
  tableIndex_ = index;
  const auto where = findIllusions(preferencesDir());
  if (!where) throw DataError("Pinball Illusions is not here");
  IllusionsGame::Setup setup;
  setup.options = config_.options;
  setup.table = index - kIllusionsFirst;
  setup.again = again;
  if (again) { setup.options.amiga = again->amiga; setup.options.ntsc = again->ntsc; }
  setup.scoresFile = saveDir_ / ("illusions" + std::to_string(index - kIllusionsFirst + 1) + (setup.options.amiga ? "a" : "") + ".hi");
  if (const auto library = PmaxLibrary::open(*where)) {
    const std::string dir = "DATA\\S00" + std::to_string(index - kIllusionsFirst + 1) + "\\";
    if (const auto stage = library->read(dir + "STAGE.M")) setup.stage = encore::illusions::readStage(stage->data(), stage->size());
    for (const char* name : {"MUSIC.MOD", "MUSIC2.MOD"})
      if (const auto mod = library->read(dir + name)) (name[5] == '2' ? setup.jingles : setup.music).assign(mod->begin(), mod->end());
  }
  const auto snapshot = illusionsSnapshot(*where, index - kIllusionsFirst + 1, preferencesDir() / "cache", 0);  // (the table's start screen: a game is begun there)
  holdHd(!renderer_.hasHdPicture(static_cast<HdPicture>(static_cast<int>(HdPicture::Illusions1) + index - kIllusionsFirst)));  // (its redrawn stage, when it has one)
  table_ = std::make_unique<IllusionsGame>(snapshot, setup);
  loadFlipperPictures(index - kIllusionsFirst);
  showLooks();
  recordingSaved_ = again != nullptr;
  replaying_ = fromReplay_ = again != nullptr;
  replayNext_ = 0;
  replayFrame_ = 0;
  resizeTableFrame();
  audio_.setSource([t = table_.get()](float* out, int frames) { t->sound(out, frames); });
  log::info("opened a Pinball Illusions table");
}

void App::openTable(int index, const encore::Recording* recording, const encore::DreamsRecording* dreams) {
  audio_.setSource({});
  menu_.reset();
  menuMusic_.reset();
  closePauseMenu();
  leavePending_ = false;
  table_.reset();
  if (index >= kIllusionsFirst) { openIllusions(index); return; }
  // A Dreams table is played on its own (engine/dreams/DreamsGame); the others, on their own programs.
  const bool theirs = index >= kDreamsFirst;
  const int program = theirs ? 0 : index;
  tableIndex_ = index;
  if (theirs) {
    encore::DreamsGame::Setup setup;
    setup.options = config_.options;
    setup.highScores = config_.highScores[static_cast<std::size_t>(index)];
    setup.longFloor = scoreFloor(scores_.list(index, setup.options.amiga));
    if (dreams) {  // played as it was, and seen as this player sees every table
      setup.options.balls = dreams->balls;
      setup.options.ballSpeed = dreams->ballSpeed;
      setup.options.dreamsRules = dreams->rules;
      setup.options.amiga = dreams->amiga;
      setup.options.ntsc = dreams->ntsc;
      setup.highScores = dreams->highScores;
      setup.longFloor = dreams->longFloor;  // (as it was asked then)
    }
    // (Pinball Dreams' table has the redrawn pictures only when it has a picture of its own)
    const bool second = index >= kDreams2First;
    holdHd(!renderer_.hasHdPicture(dreamPlayfieldOff(index - kDreamsFirst)));
    if (second) setup.options.amiga = false;  // (the Amiga's physics are Pinball Dreams')
    table_ = std::make_unique<encore::DreamsGame>(second ? dreams2_.at(static_cast<std::size_t>(index - kDreams2First)) : dreams_.at(static_cast<std::size_t>(index - kDreamsFirst)), setup);
  } else {
    const auto prg = file::readAll(files_.tables[static_cast<std::size_t>(program)]);
    const auto mod = file::readAll(files_.tableMusic[static_cast<std::size_t>(program)]);
    if (!prg || !mod) throw DataError("cannot read the table files");
    tablePrg_ = *prg;
    tableMod_ = *mod;
    encore::TableGame::Setup setup;
    if (recording) {
      // played as it was, and seen as this player sees every table
      setup.options = recording->options;
      setup.options.resolution = config_.options.resolution;
      setup.highScores = recording->highScores;
      setup.longFloor = recording->longFloor;
      setup.seed = recording->seed;
      setup.carry = recording->carry;
    } else {
      setup.options = config_.options;
      setup.highScores = config_.highScores[static_cast<std::size_t>(index)];
      setup.longFloor = scoreFloor(scores_.list(index, setup.options.amiga));
      setup.seed = static_cast<u64>(std::chrono::steady_clock::now().time_since_epoch().count());
      setup.askFirst = true;
    }
    holdHd(false);
    table_ = std::make_unique<encore::TableGame>(tablePrg_, tableMod_, program, setup);
  }
  showLooks();
  if (recording) table_->playBack(recording);
  // A game played back is the recording's, not one to keep or send.
  const bool again = recording != nullptr || dreams != nullptr;
  recordingSaved_ = again;
  replaying_ = fromReplay_ = again;
  replayNext_ = 0;
  replayFrame_ = 0;
  resizeTableFrame();
  audio_.setSource([t = table_.get()](float* out, int frames) { t->sound(out, frames); });
  loadFlipperPictures(program, theirs ? index - kDreamsFirst : -1);
  log::info(theirs ? std::string(index >= kDreams2First ? "opened a Pinball Dreams 2 table" : "opened a Pinball Dreams table") : "opened table " + std::to_string(index + 1));
}

/// Plays a recording, dropped on the program or its window or named on its command line, on
/// the table it was played on. Once it is over the table stays, for a game of one's own.
void App::importDropped(const std::filesystem::path& path) {
  // A recording is played; anything else is a copy of a game to take in.
  std::string ext = path.extension().string();
  for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  std::error_code ec;
  if (ext == ".rpl" && std::filesystem::is_regular_file(path, ec)) {
    openReplay(path);
    return;
  }
  const ImportResult result = importGame(path, preferencesDir());
  if (!result.changed && !(result.imported && menu_)) {
    reportNotice(result.message);
  } else if (menu_) {
    // From the menu, what was taken in is there at once (Pinball Dreams' page, say).
    loadDreams();
    openIntro(0);
    reportNotice(result.message);
  } else {
    reportNotice(result.message + "\nStart the game again to see it.");
  }
}

bool App::openReplay(const std::filesystem::path& path) {
  const auto data = file::readAll(path);
  auto recording = data ? encore::Recording::load(*data) : std::nullopt;
  auto dreams = data && !recording ? encore::DreamsRecording::load(*data) : std::nullopt;
  auto illusions = data && !recording && !dreams ? encore::IllusionsRecording::load(*data) : std::nullopt;
  if (!recording && !dreams && !illusions) {
    log::error("not a recording this version can play: " + path.string());
    return false;
  }
  if (dreams && (dreams->table < 4 ? dreams_.size() <= static_cast<std::size_t>(dreams->table) : dreams2_.size() <= static_cast<std::size_t>(dreams->table - 4))) {
    log::error("this recording is of a Pinball Dreams or Pinball Dreams 2 table that is not here: " + path.string());
    return false;
  }
  audio_.setSource({});
  table_.reset();  // before the recording it may be playing goes
  replay_ = std::move(recording);
  dreamsReplay_ = std::move(dreams);
  illusionsReplay_ = std::move(illusions);
  if (illusionsReplay_) openIllusions(kIllusionsFirst + illusionsReplay_->table, &*illusionsReplay_);
  else if (dreamsReplay_) openTable(kDreamsFirst + dreamsReplay_->table, nullptr, &*dreamsReplay_);
  else openTable(replay_->table, &*replay_);
  if (options_.video) table_->silent = true;  // filmed in silence
  log::info("playing " + path.filename().string());
  return true;
}

/// A recording has played to its end, or as far as it is filmed: on to the next one, if there
/// is one; true when the table is no longer the one that was playing.
bool App::recordingOver() {
  replaying_ = false;
  if (table_) table_->playBack(nullptr);
  if (clip_) endClip();
  if (nextReplay_ < options_.replays.size()) {
    if (!openReplay(options_.replays[nextReplay_++])) return recordingOver();
    return true;
  }
  if (options_.video) {
    running_ = false;
    return true;
  }
  log::info("the recording is over; the table is yours");
  return false;
}

/// A drawn frame, to the clip being filmed: raw pixels down a pipe to ffmpeg, which makes the
/// file, so every frame is in it however long the drawing took.
void App::captureFrame(int width, int height) {
  if (!clip_) {
    std::error_code ec;
    std::filesystem::create_directories(*options_.video, ec);
    const auto out = *options_.video / ("clip" + std::to_string(++clips_) + ".mp4");
    const std::string command = "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s " + std::to_string(width) +
                                "x" + std::to_string(height) + " -r 60 -i - -vf vflip -c:v libx264 -crf 16 " +
                                "-pix_fmt yuv420p \"" + out.string() + "\"";
#ifdef _WIN32
    clip_ = _popen(command.c_str(), "wb");
#else
    clip_ = popen(command.c_str(), "w");
#endif
    if (!clip_) {
      log::error("cannot start ffmpeg to film");
      running_ = false;
      return;
    }
    clipWidth_ = width;
    clipHeight_ = height;
    log::info("filming " + out.string());
  }
  if (width != clipWidth_ || height != clipHeight_) return;  // the window changed size: not this frame
  clipFrame_.resize(static_cast<std::size_t>(width) * height * 3);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, clipFrame_.data());
  std::fwrite(clipFrame_.data(), 1, clipFrame_.size(), clip_);
}

void App::endClip() {
#ifdef _WIN32
  _pclose(clip_);
#else
  pclose(clip_);
#endif
  clip_ = nullptr;
}

/// Every game is played on a table of its own, made as the key that starts it is pressed, so
/// that its recording depends on nothing played before it. The new table takes over what the
/// old one had that the game would play differently without: the options and high scores as
/// they are now, any cheats typed while it waited, and where its screen was looking.
void App::newGame() {
  closePauseMenu();
  leavePending_ = false;
  const int index = tableIndex_;
  encore::TableGame::Setup setup;
  setup.options = config_.options;
  setup.highScores = config_.highScores[static_cast<std::size_t>(index)];
  setup.carry = table_->carryOver();
  if (fromReplay_) {
    // After a recording, one's own options and high scores, and none of its cheats.
    setup.carry.noTilt = setup.carry.otherSteps = false;
    setup.carry.balls = 0;
    fromReplay_ = false;
  } else {
    setup.options = table_->options();
    setup.highScores = table_->highScores();
  }
  setup.longFloor = scoreFloor(scores_.list(index, setup.options.amiga));
  setup.seed = static_cast<u64>(std::chrono::steady_clock::now().time_since_epoch().count());
  setup.askFirst = true;  // (a game of one's own: Escape asks before a game is given up, as in the other games)
  audio_.setSource({});
  table_ = std::make_unique<encore::TableGame>(tablePrg_, tableMod_, index, setup);
  showLooks();
  audio_.setSource([t = table_.get()](float* out, int frames) { t->sound(out, frames); });
  recordingSaved_ = false;
}

void App::keepScores() {
  // (a game that is played back is the recording's: the games are taken all the same, so they are not kept later)
  const std::vector<encore::Recording::Game> games = table_->takeFinishedGames();
  if (fromReplay_ || games.empty()) return;
  const bool amiga = onDreams() ? table_->dreamsRecording() && table_->dreamsRecording()->amiga : table_->recording().options.amiga;
  if (!table_->playedWithCheats())
    for (const encore::Recording::Game& g : games) {
      if (g.abandoned) continue;
      encore::addGameScores(scores_.list(tableIndex_, amiga), g.scores, g.names, encore::today());
    }
  scores_.save(saveDir_);
  // (a table that plays several games, as Pinball Dreams' does, asks for names by the list as it now is)
  table_->setLongFloor(encore::scoreFloor(scores_.list(tableIndex_, amiga)));
}

/// The game just over, kept beside the high scores in replays/, named by Replay::fileName.
void App::saveRecording() {
  const std::time_t now = std::time(nullptr);
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M", std::localtime(&now));
  const encore::Recording& r = table_->recording();
  auto path = saveDir_ / "replays" / r.fileName(stamp);
  // Two games ending in the same minute with the same score keep both.
  for (int n = 2; present(path); ++n)
    path = saveDir_ / "replays" / r.fileName(std::string(stamp) + "-" + std::to_string(n));
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (!file::writeAll(path, r.save())) {
    log::error("cannot write " + path.string());
    return;
  }
  log::info("recorded: " + path.string());
}

/// A Pinball Dreams game just over, kept in replays/ as well. Nothing is sent anywhere.
void App::saveDreamsRecording(const encore::DreamsRecording& r) {
  const std::time_t now = std::time(nullptr);
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M", std::localtime(&now));
  auto path = saveDir_ / "replays" / r.fileName(stamp);
  for (int n = 2; present(path); ++n) path = saveDir_ / "replays" / r.fileName(std::string(stamp) + "-" + std::to_string(n));
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (!file::writeAll(path, r.save())) {
    log::error("cannot write " + path.string());
    return;
  }
  log::info("recorded: " + path.string());
}

/// A Pinball Illusions game just over, kept in replays/ as well. Nothing is sent anywhere.
void App::saveIllusionsRecording(const encore::IllusionsRecording& r) {
  const std::time_t now = std::time(nullptr);
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M", std::localtime(&now));
  auto path = saveDir_ / "replays" / r.fileName(stamp);
  for (int n = 2; present(path); ++n) path = saveDir_ / "replays" / r.fileName(std::string(stamp) + "-" + std::to_string(n));
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (!file::writeAll(path, r.save())) {
    log::error("cannot write " + path.string());
    return;
  }
  log::info("recorded: " + path.string());
}

/// What belongs to the window rather than to the game, on every screen, the questions before the
/// game included: fullscreen on F11 (and Command+F on a Mac, as Windows keeps Windows+F for
/// itself), and fullscreen remembered for next time however it came about -- the key, or the
/// system's own button on the title bar. True when the event was one of these.
bool App::windowEvent(const SDL_Event& e) {
  // (here so that a controller plugged in is opened whichever screen is up)
  if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
    pads_.handle(e);
    padText_ = true;
    return true;
  }
  if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
      (e.key.key == SDLK_F11 || (e.key.key == SDLK_F && (e.key.mod & SDL_KMOD_GUI)))) {
    DisplaySetting next = display_;
    next.mode = display_.mode == DisplayMode::Windowed ? lastFullscreen_ : DisplayMode::Windowed;
    applyDisplay(next, true);
    return true;
  }
  const bool settled = SDL_GetTicks() >= displayEventsIgnoredUntil_;
  if (e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
    // The system's own button on the title bar, or its own shortcut: kept for next time as the key is.
    const bool on = e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
    if (settled && window_.fullscreen() != on) {
      DisplaySetting next = display_;
      next.mode = on ? DisplayMode::Borderless : DisplayMode::Windowed;
      applyDisplay(next, false);
    }
    return true;
  }
  if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST && settled && !options_.keepPlayingUnfocused && table_ && !replaying_ &&
      !options_.video && !table_->waiting() && !table_->paused() && !table_->askingName() && padContext() == PadContext::Table) {
    // Alt-Tab, or the Steam overlay: a game in play waits, as it does for a controller lost
    log::info("the window lost focus: the table is paused");
    pressKey(Key::P);
    if (padText_) menuPending_ = 12;
  }
  if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED && settled && display_.mode == DisplayMode::Windowed) {
    // A window dragged to a size keeps it, once it has stopped (not a write for every pixel of the drag).
    display_.window = window_.pixelSize();
    displaySaveDue_ = SDL_GetTicks() + 1000;
  }
  return false;
}

/// The keys of the pause that are the viewer's and not the game's (so not in a recording): Tab
/// opens and closes the menu; with it open the arrows, Enter and Escape are its own; and Page
/// Up and Down scroll the table by hand, as the arrows do when there is no menu. True when taken.
bool App::pausedKey(const SDL_Event& e) {
  const SDL_Keycode sym = e.key.key;
  const bool down = e.type == SDL_EVENT_KEY_DOWN;
  const bool paused = table_ && !replaying_ && table_->paused() && !table_->askingQuit();
  if (sym == SDLK_PAGEUP || sym == SDLK_PAGEDOWN) {
    // (a key let go is passed on whatever has happened since, so that none stays held)
    if (table_ && (!down || paused)) applyKey(sym == SDLK_PAGEUP ? Key::ArrowUp : Key::ArrowDown, down);
    return true;
  }
  // Enter and Escape let go after the menu has taken them are not the game's either
  const bool enter = sym == SDLK_RETURN || sym == SDLK_KP_ENTER, escape = sym == SDLK_ESCAPE;
  if (!down && (enter || escape) && std::exchange(swallowed_[escape ? 1 : 0], false)) return true;
  if (!paused) return false;
  if (sym == SDLK_TAB) {
    if (down) pauseMenu_ ? closePauseMenu() : openPauseMenu();
    padText_ = false;
    return true;
  }
  if (!pauseMenu_) return false;
  // (an arrow let go goes on to the table, in case it was held down before the menu opened)
  const bool arrow = sym == SDLK_UP || sym == SDLK_DOWN;
  if (arrow && !down) return false;
  if (arrow || sym == SDLK_LEFT || sym == SDLK_RIGHT || sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_ESCAPE) {
    padText_ = false;
    if (!down) return true;
    if (enter || escape) swallowed_[escape ? 1 : 0] = true;
    if (sym == SDLK_UP) pauseMenu_->move(-1);
    else if (sym == SDLK_DOWN) pauseMenu_->move(1);
    else if (sym == SDLK_LEFT) pauseMenuChange(-1, false);
    else if (sym == SDLK_RIGHT) pauseMenuChange(1, false);
    else if (sym == SDLK_ESCAPE) {  // (from a sub-page, back to the list; from the list, the menu is closed)
      displayEdit_.reset();
      if (!pauseMenu_->back()) closePauseMenu();
    }
    else pauseMenuChange(1, true);
    return true;
  }
  return false;
}

void App::handleKey(const SDL_Event& e) {
  if (e.type != SDL_EVENT_KEY_DOWN && e.type != SDL_EVENT_KEY_UP) return;
  if (e.key.repeat) return;
  if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F9) {
    setCrt(!renderer_.crt());
    return;
  }
  if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F10) {
    if (table_ ? hdForTable() : renderer_.hasHdPictures()) setHd(!renderer_.hdEnabled());
    return;
  }
  // and the sound's, beside them: 0, which nothing in the game uses
  if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_0) {
    setMixing(nextMixing(mixing_));
    return;
  }
  // While paused, beside the lamps on F7: the ball's trail, for looking at it either way.
  if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F8 && table_ && table_->paused()) {
    setBallTrail(!ballTrail_);
    return;
  }
  // And beside the pause's options (A, S, M, R): where the dot display goes.
  // The viewer's, like the trail: not one of the game's keys, and not in its recording.
  if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_D && table_ && table_->paused()) {
    cycleDotMatrix();
    return;
  }
  if (pausedKey(e)) return;
  const Key k = keyFor(e.key.key);
  if (k == Key::None) return;
  const bool down = e.type == SDL_EVENT_KEY_DOWN;
  // the keyboard has the menu as it always was
  if (down) padText_ = false;
  applyKey(k, down);
}

/// The dot display to its next place, and said on the display.
void App::cycleDotMatrix() {
  setDotMatrix(static_cast<DotMatrix>((static_cast<int>(dotMatrix_) + 1) % 4));
  static constexpr const char* kSays[] = {"DOT MATRIX BOTTOM", "DOT MATRIX TOP", "DOT MATRIX LEFT", "DOT MATRIX RIGHT"};
  if (table_) table_->say(kSays[static_cast<int>(dotMatrix_)]);
}

void App::applyKey(Key k, bool down) {
  if (table_ && replaying_) {
    // The recording plays the table; Escape stops it and goes back to the menu.
    if (down && k == Key::Escape) openIntro(tableIndex_);
    return;
  }
  if (table_ && down && table_->startsGame(k)) newGame();
  if (table_) table_->key(k, down);
  else if (menu_) menu_->key(k, down);
}

PadContext App::padContext() const {
  if (menu_) return PadContext::Options;  // (up and down, A to take, B to go back)
  if (!table_ || replaying_) return PadContext::Table;
  if (table_->askingQuit()) return PadContext::Question;
  if (table_->askingName()) return PadContext::Name;
  if (!table_->paused()) return PadContext::Table;
  return pauseMenu_ ? PadContext::PauseMenu : PadContext::Paused;
}

void App::handlePad(const SDL_Event& e) {
  for (const Gamepads::Press& p : pads_.handle(e)) {
    applyPad(padMap_.setContext(padContext()));
    padMap_.playing = table_ && !table_->waiting();
    if (p.down) padText_ = true;
    // Start in a game pauses it, and the pause then has the menu
    if (p.down && p.button == PadButton::Start && padMap_.context() == PadContext::Table && padMap_.playing && !replaying_ && !table_->paused())
      menuPending_ = 12;
    applyPad(p.down ? padMap_.press(p.button) : padMap_.release(p.button));
  }
  // the battery, or the cable: a game played with it waits (unless the keyboard has taken over)
  if (pads_.lostInUse() && padText_ && table_ && !replaying_ && padContext() == PadContext::Table && !table_->waiting()) {
    pressKey(Key::P);
    menuPending_ = 12;
  }
}

void App::applyPad(const PadMap::Outputs& outputs) {
  for (const PadOutput& o : outputs) {
    if (o.kind != PadOutput::Kind::Command) {
      applyKey(o.key, o.kind == PadOutput::Kind::KeyDown);
      continue;
    }
    switch (o.command) {
      case PadCommand::ToggleCrt: setCrt(!renderer_.crt()); break;
      case PadCommand::ToggleArt:
        if (renderer_.hasHdPictures()) setHd(!renderer_.hdEnabled());
        break;
      case PadCommand::Letter: break;  // (drawn from padMap_.letter())
      case PadCommand::MenuUp: if (pauseMenu_) pauseMenu_->move(-1); break;
      case PadCommand::MenuDown: if (pauseMenu_) pauseMenu_->move(1); break;
      case PadCommand::MenuLeft: pauseMenuChange(-1, false); break;
      case PadCommand::MenuRight: pauseMenuChange(1, false); break;
      case PadCommand::MenuSelect: pauseMenuChange(1, true); break;
    }
  }
}

/// The table open has redrawn pictures to show: the four tables' own, and a Dreams table's when it has one.
bool App::hdForTable() const {
  if (!renderer_.hasHdPictures()) return false;
  if (onIllusions()) return renderer_.hasHdPicture(static_cast<HdPicture>(static_cast<int>(HdPicture::Illusions1) + tableIndex_ - kIllusionsFirst));
  if (!onDreams()) return true;
  return renderer_.hasHdPicture(dreamPlayfieldOff(tableIndex_ - kDreamsFirst));
}

void App::openPauseMenu() {
  displayEdit_.reset();
  pauseMenu_.emplace(hdForTable(), !onDreams() && !onIllusions(), !onIllusions());
  if (table_) table_->menuShown = true;
}

void App::closePauseMenu() {
  menuPending_ = 0;
  displayEdit_.reset();
  if (!pauseMenu_) return;
  pauseMenu_.reset();
  renderer_.clearOverlay();
  if (table_) table_->menuShown = false;
}

PauseValues App::pauseValues() const {
  const Options o = table_->options();
  PauseValues v;
  v.angle = o.angle;
  v.scrolling = o.scrollSpeed;
  v.resolution = o.resolution;
  v.musicOff = o.noMusic;
  v.dots = dotMatrix_;
  v.lamps = table_->lamps();
  v.trail = ballTrail_;
  v.crt = renderer_.crt();
  v.remastered = renderer_.hdEnabled();
  v.sound = mixing_;
  v.rumble = config_.options.rumble;
  v.rumbleBumpers = config_.options.rumbleBumpers;
  v.rumbleFlippers = config_.options.rumbleFlippers;
  v.rumbleLaunch = config_.options.rumbleLaunch;
  v.rumbleNudge = config_.options.rumbleNudge;
  v.classicPad = padMap_.layout == PadLayout::Classic;
  v.buttonNames = config_.options.buttonNames;
  DisplayChoices shown = displayChoices();
  if (displayEdit_) shown.setting = *displayEdit_;
  v.display = shown.setting.mode;
  v.size = sizeText(shownSize(shown));
  v.displayPending = displayEdit_ && !(*displayEdit_ == display_);
  if (v.displayPending) {
    DisplayChoices now = displayChoices();
    v.modePending = shown.setting.mode != display_.mode;
    v.sizePending = shownSize(shown) != shownSize(now);
    v.displayPending = v.modePending || v.sizePending;
  }
  v.confirm = displayConfirmSeconds();
  v.squarePixels = squarePixels_;
  v.smooth = smooth_;
  v.musicVolume = musicVolume_;
  v.effectsVolume = effectsVolume_;
  return v;
}

void App::pauseMenuChange(int by, bool select) {
  if (!pauseMenu_ || !table_) return;
  const PauseItem item = pauseMenu_->current();
  switch (item) {
    case PauseItem::Resume:
      if (select) pressKey(Key::P);
      return;
    case PauseItem::GroupGame: case PauseItem::GroupVideo: case PauseItem::GroupSound: case PauseItem::GroupController:
      if (select) pauseMenu_->enter(item);
      return;
    case PauseItem::Back:
      if (select) {
        displayEdit_.reset();  // (a display chosen and not applied is let go)
        pauseMenu_->back();
      }
      return;
    case PauseItem::GiveUp:
      if (select) pressKey(Key::Escape);
      return;
    case PauseItem::Leave:
      if (select) {
        leavePending_ = true;
        leaveWait_ = leaveFrames_ = 0;
        leaveAsked_ = leaveConfirmed_ = false;
        pressKey(Key::Escape);
      }
      return;
    default: break;
  }
  if (item == PauseItem::Display || item == PauseItem::WindowSize) {
    if (displayRevert_) {  // a new screen mode waits: right keeps it, anything else (A too) puts the old one back
      if (by > 0 && !select) keepDisplay();
      else undoDisplay();
      return;
    }
    if (select) {  // A applies what left and right chose
      if (displayEdit_ && !(*displayEdit_ == display_)) applyDisplay(*displayEdit_, true);
      displayEdit_.reset();
      return;
    }
    DisplayChoices c = displayChoices();
    if (displayEdit_) c.setting = *displayEdit_;
    displayEdit_ = item == PauseItem::Display ? stepMode(c, by) : stepSize(c, by);
    return;
  }
  if (item == PauseItem::MusicVolume || item == PauseItem::EffectsVolume) {  // (one step either way, round the ends)
    const bool music = item == PauseItem::MusicVolume;
    setVolume(music, ((music ? musicVolume_ : effectsVolume_) + (by < 0 ? -1 : 1) + 11) % 11);
    return;
  }
  // A step back is the way round the others on: the keys only go one way.
  const int times = by >= 0 ? 1 : PauseMenu::values(item) - 1;
  for (int i = 0; i < times; ++i) {
    switch (item) {
      case PauseItem::Angle: pressKey(Key::A); break;
      case PauseItem::Scrolling: pressKey(Key::S); break;
      case PauseItem::Resolution: pressKey(Key::R); break;
      case PauseItem::Music: pressKey(Key::M); break;
      case PauseItem::Lamps: pressKey(Key::F7); break;
      case PauseItem::DotMatrix: cycleDotMatrix(); break;
      case PauseItem::Trail: setBallTrail(!ballTrail_); break;
      case PauseItem::Crt: setCrt(!renderer_.crt()); break;
      case PauseItem::Artwork: setHd(!renderer_.hdEnabled()); break;
      case PauseItem::Sound: setMixing(nextMixing(mixing_)); break;
      case PauseItem::Rumble:
        config_.options.rumble = static_cast<RumbleStrength>((static_cast<int>(config_.options.rumble) + 1) % 3);
        saveRumble();
        rumble_.clear();
        break;
      case PauseItem::RumbleBumpers: config_.options.rumbleBumpers = !config_.options.rumbleBumpers; saveRumble(); break;
      case PauseItem::RumbleFlippers: config_.options.rumbleFlippers = !config_.options.rumbleFlippers; saveRumble(); break;
      case PauseItem::RumbleLaunch: config_.options.rumbleLaunch = !config_.options.rumbleLaunch; saveRumble(); break;
      case PauseItem::RumbleNudge: config_.options.rumbleNudge = !config_.options.rumbleNudge; saveRumble(); break;
      case PauseItem::PadLayout: setPadLayout(!config_.options.classicPad); break;
      case PauseItem::ButtonNames:
        config_.options.buttonNames = static_cast<u8>((config_.options.buttonNames + 1) % 4);
        saveButtonNames();
        break;
      case PauseItem::Shape: setSquarePixels(!squarePixels_); break;
      case PauseItem::Smooth: setSmooth(!smooth_); break;
      default: break;
    }
  }
}

void App::stepLeave() {
  if (!table_) {
    leavePending_ = false;
    return;
  }
  if (!leaveConfirmed_) {
    // The player answers the question themselves: yes confirms (the table is given up, or gone), anything else cancels.
    if (table_->askingQuit()) {
      leaveAsked_ = true;
    } else if (leaveAsked_) {
      if (table_->waiting() && !table_->paused()) leaveConfirmed_ = true;
      else leavePending_ = false;
      leaveFrames_ = 0;
      leaveWait_ = 20;
    } else if (++leaveFrames_ > 900) {  // (the question never came)
      leavePending_ = false;
    }
    return;
  }
  if (++leaveFrames_ > 900) {  // (a quarter of a minute: something did not ask)
    leavePending_ = false;
    return;
  }
  if (leaveWait_ > 0) {
    --leaveWait_;
    return;
  }
  if (table_->askingQuit()) {
    pressKey(Key::Y);  // (already agreed to: the second question, for the table itself)
    leaveWait_ = 20;
  } else if (table_->waiting() && !table_->paused()) {
    pressKey(Key::Escape);  // the game given up: now the table
    leaveWait_ = 20;
  }
}

/// Where the rumble's settings are kept: its strength, and which of the four kinds are felt.
void App::saveRumble() {
  const Options& o = config_.options;
  const u8 r[5] = {static_cast<u8>('0' + static_cast<int>(o.rumble)), static_cast<u8>('0' + o.rumbleBumpers),
                   static_cast<u8>('0' + o.rumbleFlippers), static_cast<u8>('0' + o.rumbleLaunch),
                   static_cast<u8>('0' + o.rumbleNudge)};
  file::writeAll(saveDir_ / "rumble.txt", ByteView(r, 5));
}

/// Whether games are played on the Amiga's physics, remembered for next time.
void App::saveAmiga() {
  const u8 c[5] = {static_cast<u8>(config_.options.amiga ? '1' : '0'), static_cast<u8>(config_.options.ntsc ? '1' : '0'),
                   static_cast<u8>('0' + config_.options.ballSpeed), static_cast<u8>('0' + config_.options.dreamsRules),
                   static_cast<u8>('0' + config_.options.players)};
  file::writeAll(saveDir_ / "amiga.txt", ByteView(c, 5));
}

void App::saveButtonNames() {
  const u8 names = static_cast<u8>('0' + config_.options.buttonNames);
  file::writeAll(saveDir_ / "buttons.txt", ByteView(&names, 1));
}

/// The pad's buttons as the original has them (`classic`) or on the shoulders, and remembered.
void App::setPadLayout(bool classic) {
  config_.options.classicPad = classic;
  padMap_.layout = classic ? PadLayout::Classic : PadLayout::Shoulders;
  const char pad = classic ? '1' : '0';
  file::writeAll(saveDir_ / "pad.txt", ByteView(reinterpret_cast<const u8*>(&pad), 1));
}

void App::shake() {
  // still while there is no game to feel: in the menu, paused, or in another window
  if (!table_ || table_->paused() || !(SDL_GetWindowFlags(window_.handle()) & SDL_WINDOW_INPUT_FOCUS)) rumble_.clear();
  if (const auto motors = rumble_.update(SDL_GetTicks())) pads_.rumble(motors->low, motors->high, motors->ms);
}

/// What the options page left, saved and carried out: `config_.options` is already what it said.
void App::saveMenuOptions() {
  const bool wantPortable = config_.options.portable;
  Config::saveOptions(saveDir_, config_.options);
  // and this version's own, as the page left them
  if (config_.options.sound != mixing_) setMixing(config_.options.sound);
  if (config_.options.originalPictures == renderer_.hdEnabled()) setHd(!config_.options.originalPictures);
  if (config_.options.dotMatrix != dotMatrix_) setDotMatrix(config_.options.dotMatrix);
  if (config_.options.squarePixels != squarePixels_) setSquarePixels(config_.options.squarePixels);
  if (config_.options.smoothScroll != smooth_) setSmooth(config_.options.smoothScroll);
  if (config_.options.musicVolume != musicVolume_) setVolume(true, config_.options.musicVolume);
  if (config_.options.effectsVolume != effectsVolume_) setVolume(false, config_.options.effectsVolume);
  if (config_.options.classicPad != (padMap_.layout == PadLayout::Classic)) setPadLayout(config_.options.classicPad);
  {
    saveRumble();
    saveButtonNames();
    saveAmiga();
  }
  // (last: everything above is saved where the things are now, and goes with them)
  if (wantPortable != portable_) movePortable(wantPortable);
}

void App::update(double dt) {
  if (displayRevert_ && SDL_GetTicks() >= displayRevert_->deadline) undoDisplay();
  if (displaySaveDue_ && SDL_GetTicks() >= *displaySaveDue_ && !displayRevert_) saveDisplay();
  clock_ += dt;
  // (a frame is due a hair early too: so many refreshes' worth, added up, may fall that short)
  while (clock_ >= kFrame - 1e-9) {
    clock_ -= kFrame;
    if (menu_) {
      using Kind = Menu::Action::Kind;
      menu_->setPadText(padText_ ? pads_.style() : PadStyle::Keys);
      menu_->setDisplay(displayChoices(), displayConfirmSeconds());
      const Menu::Action a = menu_->frame();
      // (without a sound card nothing else moves the music on)
      if (!sound_) menuMusic_->pass(1.0 / 60);
      if (portableError_ && menu_->portableErrorShown()) portableError_ = false;
      switch (a.kind) {
        case Kind::OpenTable:
          config_.options = menu_->options();
          openTable(a.table);
          return;
        case Kind::SaveOptions: config_.options = menu_->options(); saveMenuOptions(); break;
        case Kind::Quit: running_ = false; return;
        case Kind::Display: applyDisplay(a.display, true); break;
        case Kind::DisplayKeep: keepDisplay(); break;
        case Kind::DisplayUndo: undoDisplay(); break;
        case Kind::None: break;
      }
      if (a.importFiles) {
        audio_.setSource({});
        menu_.reset();
        menuMusic_.reset();
        bool changed = false;
        if (!importScreen(false, changed)) {
          running_ = false;
          return;
        }
        loadDreams();
        clock_ = 0;
        openIntro(0);
        return;
      }
    } else if (table_) {
      if (replaying_) {
        const auto& events = replayEvents();
        for (; replayNext_ < events.size() && events[replayNext_].frame == replayFrame_; ++replayNext_)
          if (events[replayNext_].isKey()) table_->key(events[replayNext_].key(), events[replayNext_].down());
      }
      // the moment this frame was due, which its sounds keep to however late it is run
      table_->stampSound(now_ - clock_);
      table_->padText = padText_ && !replaying_ ? pads_.style() : PadStyle::Keys;
      table_->frame();
      if (menuPending_ > 0) {
        if (table_->paused() && !table_->askingQuit()) {
          openPauseMenu();
          menuPending_ = 0;
        } else {
          --menuPending_;
        }
      }
      if (pauseMenu_ && !table_->paused()) closePauseMenu();
      if (leavePending_) stepLeave();
      // (taken whether or not it is felt, so that none of it is left over for later)
      if (const Feel feel = table_->takeFeel(); !replaying_) rumble_.add(feel, config_.options, SDL_GetTicks());
      if (replaying_) {
        ++replayFrame_;
        const bool filmed =
            options_.video && replayFrame_ >= static_cast<u32>((options_.videoFrom + options_.videoSeconds) * 60);
        if ((replayFrame_ >= replayLength() || filmed) && recordingOver()) return;
      }
      if (!sound_) table_->noSound();
      // (no recording of a Dreams table is sent: the online scores are Pinball Fantasies')
      if (!recordingSaved_ && onDreams() && table_->dreamsRecording() && !table_->dreamsRecording()->games.empty()) {
        saveDreamsRecording(*table_->dreamsRecording());
        recordingSaved_ = true;
      } else if (onIllusions() && !recordingSaved_ && table_->illusionsRecording()) {
        saveIllusionsRecording(*table_->illusionsRecording());
        recordingSaved_ = true;
      } else if (!onDreams() && !onIllusions() && !recordingSaved_ && !table_->recording().games.empty()) {
        saveRecording();
        recordingSaved_ = true;
      }
      keepScores();
      const int index = tableIndex_;
      // A recording's table has the recording's options and high scores: none are kept.
      if (table_->optionsChanged() && !fromReplay_) {
        config_.options = table_->options();
        showLooks();  // (the table's copy is from when it opened)
        Config::saveOptions(saveDir_, config_.options);
      }
      if (table_->highScoresChanged() && !fromReplay_) {
        config_.highScores[static_cast<std::size_t>(index)] = table_->highScores();
        Config::saveHighScores(saveDir_, index, table_->highScores());
      }
      if (table_->left()) {
        if (!fromReplay_) config_.options = table_->options();
        showLooks();
        openIntro(index);
        return;
      }
      if (table_) resizeTableFrame();
    }
  }
}

void App::askPalette() {
  palette_[0] = Rgb{0x10, 0x10, 0x18};
  palette_[1] = Rgb{0xff, 0xc8, 0x50};  // the arrow
  // Three banks of the font's own colours: as they are for the question, lifted towards
  // white for what is chosen, sunk towards the background for what is not. The first
  // colour is what fills a letter's cell, and it stays the screen's own: lifting it too
  // would put a pale block behind the word instead of leaving letters on a dark screen.
  for (std::size_t i = 0; i < askFont_.colors.size(); ++i) {
    const Rgb c = askFont_.colors[i];
    const auto lift = [](u8 v) { return static_cast<u8>(v + (0xff - v) * 3 / 5); };
    const auto sink = [](u8 v) { return static_cast<u8>(v * 2 / 5); };
    palette_[0x10 + i] = i == 0 ? palette_[0] : c;
    palette_[0x20 + i] = i == 0 ? palette_[0] : Rgb{lift(c.r), lift(c.g), lift(c.b)};
    palette_[0x30 + i] = i == 0 ? palette_[0] : Rgb{sink(c.r), sink(c.g), sink(c.b)};
  }
}

/// A question in the intro's letters, a line or more of it, with YES and NO under it: the
/// arrows or Tab move between them, Enter or Space takes the one chosen, Y and N answer at
/// once, Escape (or closing the window) is no.
bool App::askYesNo(std::span<const std::string_view> lines) {
  bool yes = true;
  for (;;) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) return false;
      if (windowEvent(event)) continue;
      for (const Gamepads::Press& p : pads_.handle(event)) {
        if (!p.down) continue;
        if (p.button == PadButton::A || p.button == PadButton::Start) return yes;
        if (p.button == PadButton::B || p.button == PadButton::Back) return false;
        if (p.button == PadButton::Left || p.button == PadButton::Right || p.button == PadButton::Up ||
            p.button == PadButton::Down)
          yes = !yes;
      }
      if (event.type != SDL_EVENT_KEY_DOWN) continue;
      switch (event.key.key) {
        case SDLK_LEFT: case SDLK_RIGHT: case SDLK_UP: case SDLK_DOWN: case SDLK_TAB: yes = !yes; break;
        case SDLK_Y: return true;
        case SDLK_N: case SDLK_ESCAPE: return false;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return yes;
        default: break;
      }
    }
    frame_.clear(0);
    askPalette();
    // A short question sits a little above the middle; a long one is centred, to fit.
    const int lineH = kLetterH + 6;
    const int top = lines.size() <= 3 ? frame_.height() / 2 - 3 * kLetterH
                                      : (frame_.height() - static_cast<int>(lines.size() + 2) * lineH) / 2;
    int y = top;
    for (const auto line : lines) {
      putTextCentred(frame_, askFont_, line, y);
      y += kLetterH + 6;
    }
    const int row = y + kLetterH + 6;
    const int left = (frame_.width() - 11 * kLetterW) / 2;
    putText(frame_, askFont_, "YES", left, row, yes ? 0x20 : 0x30);
    putText(frame_, askFont_, "NO", left + 7 * kLetterW, row, yes ? 0x30 : 0x20);
    putArrow(frame_, (yes ? left : left + 7 * kLetterW) - kLetterW - 6, row + kLetterH / 2 - 10, 1);
    int w = 0, h = 0;
    window_.drawableSize(w, h);
    renderer_.setPalette(palette_);
    renderer_.draw(frame_, w, h);
    window_.swap();
    SDL_Delay(16);
  }
}

/// While a set of pictures is being fetched: a line of text and a ring of dots turning, in
/// the game's own window, so the wait does not look like a hang. The game has drawn nothing
/// yet at this point, so the palette is this drawing's own.
void App::drawWaiting(double seconds, std::string_view line, std::string_view detail) {
  constexpr int kDots = 8, kSize = 10;
  constexpr double kRadius = 44.0;
  frame_.clear(0);
  palette_[0] = Rgb{0x10, 0x10, 0x18};
  // (the font's first colour fills a letter's cell: it is the screen's own, as askPalette has it, or each letter would sit in a black box)
  for (std::size_t i = 0; i < askFont_.colors.size(); ++i) palette_[0x10 + i] = i == 0 ? palette_[0] : askFont_.colors[i];
  putTextCentred(frame_, askFont_, line, frame_.height() / 2 - 3 * kLetterH);
  const int cx = frame_.width() / 2, cy = frame_.height() / 2 + kLetterH;
  for (int i = 0; i < kDots; ++i) {
    const double angle = (seconds * 1.5 + static_cast<double>(i) / kDots) * 2.0 * 3.14159265358979;
    const double fade = 1.0 - static_cast<double>(i) / kDots;
    const auto shade = [&](int full) { return static_cast<u8>(0x18 + (full - 0x18) * fade * fade); };
    palette_[static_cast<std::size_t>(i) + 1] = Rgb{shade(0xff), shade(0xc0), shade(0x40)};
    const Rect dot{cx + static_cast<int>(std::cos(angle) * kRadius) - kSize / 2,
                   cy + static_cast<int>(std::sin(angle) * kRadius) - kSize / 2, kSize, kSize};
    frame_.fillRect(dot, static_cast<u8>(i + 1));
  }
  if (!detail.empty()) putTextCentred(frame_, askFont_, detail, cy + static_cast<int>(kRadius) + kLetterH);
  int w = 0, h = 0;
  window_.drawableSize(w, h);
  renderer_.setPalette(palette_);
  renderer_.draw(frame_, w, h);
  window_.swap();
}

/// What a choice on the import screen was.
namespace {
enum class Choice { None, Up, Down, PageUp, PageDown, Take, Back };
constexpr int kListTop = 92, kListRows = 9, kListStep = kLetterH + 6;

const char* outcomeWord(ImportOutcome o) {
  switch (o) {
    case ImportOutcome::Imported: return "IMPORTED";
    case ImportOutcome::AlreadyThere: return "ALREADY THERE";
    case ImportOutcome::FolderTaken: return "FOLDER IN USE";
    case ImportOutcome::NotPlayable: return "NOT PLAYABLE YET";
    case ImportOutcome::WriteFailed: return "COULD NOT WRITE";
  }
  return "";
}
}  // namespace

bool App::importScreen(bool firstRun, bool& changed) {
  std::string last;
  if (const auto saved = file::readAll(saveDir_ / "importdir.txt")) last.assign(saved->begin(), saved->end());
  const char* downloads = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
  const std::vector<Place> places = importPlaces(last, downloads ? downloads : "", preferencesDir());
  std::optional<FileBrowser> browser;
  std::size_t placeAt = 0, placeFirst = 0;
  bool closed = false;

  resizeFrame(640, 480, 1.0);
  frame_.clear(0);

  // A key or a controller's button as what it asks; a controller's first press shows its prompts.
  const auto choice = [&](const SDL_Event& event) {
    for (const Gamepads::Press& p : pads_.handle(event)) {
      if (!p.down) continue;
      padText_ = true;
      switch (p.button) {
        case PadButton::A: case PadButton::Start: return Choice::Take;
        case PadButton::B: case PadButton::Back: return Choice::Back;
        case PadButton::Up: return Choice::Up;
        case PadButton::Down: return Choice::Down;
        case PadButton::Left: case PadButton::L1: return Choice::PageUp;
        case PadButton::Right: case PadButton::R1: return Choice::PageDown;
        default: break;
      }
    }
    if (event.type != SDL_EVENT_KEY_DOWN) return Choice::None;
    padText_ = false;
    switch (event.key.key) {
      case SDLK_UP: return Choice::Up;
      case SDLK_DOWN: return Choice::Down;
      case SDLK_LEFT: case SDLK_PAGEUP: return Choice::PageUp;
      case SDLK_RIGHT: case SDLK_PAGEDOWN: return Choice::PageDown;
      case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return Choice::Take;
      case SDLK_ESCAPE: case SDLK_BACKSPACE: return Choice::Back;
      default: return Choice::None;
    }
  };
  const auto show = [&] {
    int w = 0, h = 0;
    window_.drawableSize(w, h);
    renderer_.setPalette(palette_);
    renderer_.draw(frame_, w, h);
    window_.swap();
  };
  // Two lines of heading, a list of rows with the cursor on one, and what the buttons do.
  const auto drawList = [&](const std::string& head, const std::string& hint, const std::vector<std::string>& rows,
                            std::size_t at, std::size_t first) {
    frame_.clear(0);
    askPalette();
    putTextCentred(frame_, askFont_, fitText(head, 35, true), 10);
    putTextCentred(frame_, askFont_, fitText(hint, 35, false), 10 + kListStep, 0x30);
    for (std::size_t i = first; i < rows.size() && i < first + kListRows; ++i) {
      const int y = kListTop + static_cast<int>(i - first) * kListStep;
      putText(frame_, askFont_, rows[i], 40, y, i == at ? 0x20 : 0x10);
      if (i == at) putArrow(frame_, 14, y + kLetterH / 2 - 10, 1);
    }
    // more above, more below
    if (first > 0) putMore(frame_, 612, kListTop - 6, true, 1);
    if (first + kListRows < rows.size()) putMore(frame_, 612, kListTop + kListRows * kListStep, false, 1);
    putText(frame_, askFont_, padText_ ? "A:OK  B:BACK  PAD:PAGE" : "ENTER:OK  ESC:BACK", 40, 448, 0x30);
    show();
  };

  // One screen of what an import came to, with what to do next: carry on (when the game can start, or
  // the menu be gone back to) or import more, which is how Pinball Fantasies and Pinball Dreams can be
  // taken in one after the other. -1: the window was closed; 0: look for more; 1: carry on.
  const auto showResult = [&](const ImportResult& result, bool canLeave) {
    std::vector<std::pair<std::string, u8>> lines;
    for (const ImportLine& l : result.lines) {
      lines.emplace_back(fitText(displayText(l.title), 33, false), 0x10);
      lines.emplace_back(std::string("  ") + outcomeWord(l.outcome), 0x20);
    }
    if (result.lines.empty()) {
      if (!result.closest.empty()) {
        lines.emplace_back("LOOKS LIKE", 0x10);
        lines.emplace_back(fitText(displayText(result.closest), 33, false), 0x20);
        lines.emplace_back("BUT SOME OF IT IS MISSING", 0x10);
        lines.emplace_back("OR IS ANOTHER VERSION", 0x10);
      } else {
        lines.emplace_back("NO GAME THIS PROGRAM KNOWS", 0x10);
        lines.emplace_back("WAS FOUND IN IT", 0x10);
      }
    }
    // (Pinball Dreams alone cannot start the game yet: the menu and its tables are built on Fantasies')
    if (result.imported && !canLeave) {
      lines.emplace_back("", 0x10);
      lines.emplace_back("PINBALL FANTASIES IS STILL NEEDED", 0x10);
    }
    std::vector<const char*> buttons;
    if (canLeave) buttons = {"CONTINUE", "IMPORT MORE"};
    else buttons = {result.imported ? "IMPORT MORE" : "TRY ANOTHER"};
    std::size_t at = 0;
    for (;;) {
      SDL_Event event;
      while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) return -1;
        if (windowEvent(event)) continue;
        const Choice c = choice(event);
        if (c == Choice::Up || c == Choice::Down || c == Choice::PageUp || c == Choice::PageDown)
          at = (at + 1) % buttons.size();
        else if (c == Choice::Back) return canLeave ? 1 : 0;
        else if (c == Choice::Take) return canLeave && at == 0 ? 1 : 0;
      }
      frame_.clear(0);
      askPalette();
      putTextCentred(frame_, askFont_, result.imported ? "ALL DONE" : "NOTHING WAS IMPORTED", 10);
      int y = 10 + 2 * kListStep;
      for (const auto& [text, bank] : lines) {
        putTextCentred(frame_, askFont_, text, y, bank);
        y += kListStep;
      }
      for (std::size_t i = 0; i < buttons.size(); ++i) {
        const int row = 370 + static_cast<int>(i) * kListStep;
        const int left = (frame_.width() - 11 * kLetterW) / 2;  // (the widest, IMPORT MORE, sets the column)
        putText(frame_, askFont_, buttons[i], left, row, i == at ? 0x20 : 0x10);
        if (i == at) putArrow(frame_, left - kLetterW - 6, row + kLetterH / 2 - 10, 1);
      }
      show();
      SDL_Delay(16);
    }
  };

  // Looks at `path` for games to take in, with the waiting screen up meanwhile. `leave` says whether
  // the screen is to be left now (something was imported and the player is done).
  const auto takeIn = [&](const std::filesystem::path& path, bool& leave) {
    leave = false;
    std::error_code ec;
    const std::filesystem::path where = std::filesystem::is_directory(path, ec) ? path : path.parent_path();
    const std::string remembered = where.string();
    file::writeAll(saveDir_ / "importdir.txt", ByteView(reinterpret_cast<const u8*>(remembered.data()), remembered.size()));
    ImportResult result;
    std::atomic<bool> finished{false};
    std::thread worker([&] {
      result = importGame(path, preferencesDir());
      finished = true;
    });
    const auto began = std::chrono::steady_clock::now();
    while (!finished) {
      SDL_Event event;
      while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) closed = true;
        windowEvent(event);
      }
      drawWaiting(std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(), "LOOKING AT YOUR FILES");
      SDL_Delay(16);
    }
    worker.join();
    std::fputs((result.message + "\n").c_str(), stdout);
    if (result.changed) changed = true;
    // (a game taken in is a game to play: either one is enough)
    const bool canLeave = result.imported && (!firstRun || !scanLibrary(locateGameData(options_.dataDir), options_.dreams, preferencesDir()).empty());
    const int next = closed ? -1 : showResult(result, canLeave);
    if (next < 0) {
      closed = true;
      return;
    }
    leave = next == 1;
  };

  for (;;) {
    // what is shown
    std::vector<std::string> rows;
    std::string head, hint;
    std::size_t browserFirst = 0;
    if (browser) {
      std::string where = browser->folder().string();
      while (where.size() > 1 && (where.back() == '/' || where.back() == '\\')) where.pop_back();
      head = displayText(where);
      hint = browser->readable() ? "PICK A FILE OR A FOLDER" : "THIS FOLDER CANNOT BE READ";
      for (const auto& row : browser->rows()) {
        switch (row.kind) {
          case FileBrowser::RowKind::ImportHere: rows.emplace_back("IMPORT THIS FOLDER"); break;
          case FileBrowser::RowKind::Up: rows.emplace_back(".."); break;
          case FileBrowser::RowKind::Folder: rows.push_back(fitText(displayText(row.name), 28, false) + " >"); break;
          case FileBrowser::RowKind::File: rows.push_back(fitText(displayText(row.name), 32, true)); break;
        }
      }
      browserFirst = browser->firstRow(kListRows);
    } else {
      head = firstRun ? "NO GAME FILES FOUND" : "IMPORT GAME FILES";
      hint = "LOOK BELOW OR DROP YOUR COPY HERE";
      for (const Place& p : places) rows.push_back(p.label);
      rows.emplace_back(firstRun ? "QUIT" : "BACK");
      placeAt = std::min(placeAt, rows.size() - 1);
      if (placeAt < placeFirst) placeFirst = placeAt;
      if (placeAt >= placeFirst + kListRows) placeFirst = placeAt + 1 - kListRows;
    }
    const std::size_t shownAt = browser ? browser->cursor() : placeAt;
    const std::size_t shownFirst = browser ? browserFirst : placeFirst;
    drawList(head, hint, rows, shownAt, shownFirst);
    SDL_Delay(16);

    // what is asked
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) return false;
      if (windowEvent(event)) continue;
      bool leave = false;
      if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) {
        takeIn(std::filesystem::path(event.drop.data), leave);
        if (closed) return false;
        if (leave) return true;
        break;
      }
      const Choice c = choice(event);
      if (c == Choice::None) continue;
      if (browser) {
        if (c == Choice::Up) browser->move(-1);
        else if (c == Choice::Down) browser->move(1);
        else if (c == Choice::PageUp) browser->page(-1, kListRows);
        else if (c == Choice::PageDown) browser->page(1, kListRows);
        else if (c == Choice::Back) {
          if (!browser->back()) browser.reset();
        } else {
          const FileBrowser::Taken taken = browser->take();
          if (taken.kind == FileBrowser::Taken::Kind::Import) {
            takeIn(taken.path, leave);
            if (closed) return false;
            if (leave) return true;
            break;
          }
        }
      } else {
        const std::size_t count = rows.size();
        if (c == Choice::Up) placeAt = (placeAt + count - 1) % count;
        else if (c == Choice::Down) placeAt = (placeAt + 1) % count;
        else if (c == Choice::PageUp) placeAt = placeAt > kListRows ? placeAt - kListRows : 0;
        else if (c == Choice::PageDown) placeAt = std::min(placeAt + kListRows, count - 1);
        else if (c == Choice::Back || placeAt == places.size()) return !firstRun;
        else browser.emplace(places[placeAt].path);
      }
    }
  }
}

namespace {

/// Bytes as whole megabytes for the screens, rounded up: 1 MB at the least.
std::string megabytes(u64 bytes) { return std::to_string(std::max<u64>(1, (bytes + 1048575) / 1048576)) + " MB"; }

}  // namespace

/// The HD pictures: the set fetched before, if there is one, and the server's newer set when
/// there is one and the player wants it. The first time, nothing is there and the question is
/// whether to fetch the pictures at all; after that, whether to fetch the new version. Turned
/// down, a version is not offered again. False only when the window was closed meanwhile.
bool App::offerArt() {
  if (options_.hdDir) return true;
  auto have = installedArt(saveDir_);
  if (have) artDir_ = have->dir;
  if (!artCheck_.valid() || askFont_.width == 0) return true;

  // Usually the answer is in already; if not, it is waited for a little, and otherwise asked
  // for again at the next start.
  const auto start = std::chrono::steady_clock::now();
  while (artCheck_.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready) {
    const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (waited > 3.0) {
      log::info("HD pictures: the server is slow to answer; asking again next time");
      return true;
    }
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) return false;
      windowEvent(event);
    }
    if (waited > 0.3) drawWaiting(waited, "LOOKING FOR REMASTERED ARTWORK");
  }
  const auto set = artCheck_.get();
  if (!set) return true;
  if (set->format > kArtFormat) {
    log::info("HD pictures: version " + std::to_string(set->version) + " needs a newer game");
    return true;
  }
  if (have && have->set.version >= set->version) return true;

  // A version with nothing new to download (a picture taken out, say) is not worth a question:
  // it is put in place from the pictures there are.
  const u64 bytes = artBytesToFetch(*set, have);
  if (bytes == 0) {
    ArtProgress progress;
    std::string error;
    if (fetchArt(saveDir_, *set, have, progress, &error)) {
      if (auto now = installedArt(saveDir_)) artDir_ = now->dir;
    } else {
      log::error("HD pictures: version " + std::to_string(set->version) + " not put in place: " + error);
    }
    return true;
  }
  if (declinedArt(saveDir_) >= set->version) return true;

  const bool wanted = have ? askYesNo({"UPDATE THE", "REMASTERED ARTWORK?", megabytes(bytes)})
                           : askYesNo({"DOWNLOAD THE", "REMASTERED ARTWORK?", megabytes(bytes)});
  if (!wanted) {
    declineArt(saveDir_, set->version);
    log::info("HD pictures: version " + std::to_string(set->version) + " turned down");
    return true;
  }

  // Fetched in the background while the screen shows how far it has got; Escape stops it, and
  // the pictures there were before stay.
  ArtProgress progress;
  progress.total = bytes;
  std::string error;
  bool fetched = false;
  std::atomic<bool> finished{false};
  std::thread worker([&] {
    fetched = fetchArt(saveDir_, *set, have, progress, &error);
    finished = true;
  });
  bool closed = false;
  const auto began = std::chrono::steady_clock::now();
  while (!finished) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) closed = true;
      if (windowEvent(event)) continue;
      if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) progress.cancel = true;
      for (const Gamepads::Press& p : pads_.handle(event))
        if (p.down && (p.button == PadButton::B || p.button == PadButton::Back)) progress.cancel = true;
      if (closed) progress.cancel = true;
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    const u64 done = progress.done;
    drawWaiting(seconds, "DOWNLOADING REMASTERED ARTWORK",
                progress.cancel ? std::string("STOPPING") : (std::to_string(done / 1048576) + " OF " + megabytes(bytes)));
    SDL_Delay(16);
  }
  worker.join();
  if (closed) return false;
  if (!fetched) {
    log::error("HD pictures: version " + std::to_string(set->version) + " not fetched: " + error);
    return true;
  }
  if (auto now = installedArt(saveDir_)) artDir_ = now->dir;
  return true;
}

/// A release newer than this one: what it brings, and whether to open its page. Asked once for
/// each version, whatever the answer; the game does not update itself. False when the page was
/// opened, which ends the game, so that the new version can be put in its place.
bool App::offerRelease() {
  if (!releaseCheck_.valid() || askFont_.width == 0) return true;
  // The question about the pictures has usually given it all the time it needs.
  if (releaseCheck_.wait_for(std::chrono::seconds(1)) != std::future_status::ready) return true;
  const auto release = releaseCheck_.get();
  if (!release || !newerVersion(release->version, thisRelease())) return true;
  const std::string offered = offeredRelease(saveDir_);
  if (!offered.empty() && !newerVersion(release->version, offered)) return true;

  std::vector<std::string> lines{"NEW VERSION " + release->version};
  if (!release->lines.empty()) {
    lines.emplace_back();
    lines.insert(lines.end(), release->lines.begin(), release->lines.end());
  }
  lines.emplace_back();
  lines.emplace_back("OPEN THE DOWNLOAD PAGE?");
  std::vector<std::string_view> views(lines.begin(), lines.end());
  const bool open = askYesNo(views);
  rememberOffered(saveDir_, release->version);
  log::info("new release " + release->version + (open ? ": opening its page, and ending" : ": not now"));
  if (!open) return true;
  // If no browser could be asked to open it, the game carries on rather than just vanishing.
  if (!SDL_OpenURL(release->url.c_str())) {
    log::error(std::string("cannot open the page: ") + SDL_GetError());
    return true;
  }
  return false;
}

/// What the numbers' board says. While a game is played, the score to beat is the next of the table's best ten above the
/// player's, from the long list (twenty kept, game/ScoreList.h), not only the four the table keeps; the game as played
/// back is the recording's, and keeps the table's own.
encore::BoardGame App::boardGame() const {
  encore::BoardGame game = table_->boardGame();
  if (!game.inGame || fromReplay_) return game;
  const bool amiga = onDreams() ? table_->dreamsRecording() && table_->dreamsRecording()->amiga : table_->recording().options.amiga;
  const int player = std::clamp(game.player, 1, std::max(game.players, 1));
  const auto chase = encore::chaseScore(scores_.list(tableIndex_, amiga), game.scores[static_cast<std::size_t>(player - 1)]);
  game.toBeat = chase ? std::optional<Bcd>(chase->score) : std::nullopt;
  game.beatRank = chase ? chase->rank : 0;
  return game;
}

/// The boards beside the table: the display's dots out of the frame as it has just been drawn,
/// turned, and the game's own numbers.
void App::setBoards(const std::array<Rgb, 256>& colours) {
  std::vector<Rgb> display;
  // (a dot to every two of the frame's columns: 160 for the 320-wide tables, 168 for Illusions' 336)
  const int wide = std::max(encore::DotBoard::kDisplayWide, frame_.width() / 2);
  display.reserve(static_cast<std::size_t>(wide * encore::DotBoard::kDisplayHigh));
  const int first = frame_.height() - table_->displayRows() + table_->displayGap();
  for (int y = 0; y < encore::DotBoard::kDisplayHigh; ++y)
    for (int x = 0; x < wide; ++x)
      display.push_back(first + y * 2 < frame_.height() && x * 2 < frame_.width() ? colours[frame_.row(first + y * 2)[x * 2]] : colours[table_->unlitDot()]);
  // (the dots not lit kept faint: they fill the sides of the screen, and must not draw the eye
  // from the table)
  const Rgb grid = colours[table_->unlitDot()];
  // (a table whose unlit dots are black, as Pinball Illusions', has them shown as faintly as the others' -- the same grey -- and every dot
  // well below the lit colour counts as one not lit: its picture shades them)
  const Rgb lit = colours[table_->litDot()];
  const bool black = grid.r == 0 && grid.g == 0 && grid.b == 0;
  const Rgb unlit = black ? Rgb{27, 27, 27} : Rgb{static_cast<u8>(grid.r / 3), static_cast<u8>(grid.g / 3), static_cast<u8>(grid.b / 3)};
  const int dim = std::max({lit.r, lit.g, lit.b}) / 3;
  for (Rgb& dot : display)
    if ((dot.r == grid.r && dot.g == grid.g && dot.b == grid.b) || (black && std::max({dot.r, dot.g, dot.b}) < dim)) dot = unlit;
  renderer_.setBoards(encore::turnedBoard(display, dotMatrix_ == DotMatrix::Left, unlit),
                      encore::numbersBoard(boardGame(), colours[table_->litDot()], unlit));
}

void App::render() {
  std::array<Rgb, 256> colors{};
  // Only when the replacements will really be drawn: the table leaves the flippers out of the
  // frame for the renderer to put back, so with them off it must draw everything itself.
  HdFrame* const hd = renderer_.hasHdPictures() && renderer_.hdEnabled() ? &hd_ : nullptr;
  hd_.ownSprites = ownFlipperPictures_;
  hd_.sharedFlipper = sharedFlipper_;
  hd_.ballTrail = ballTrail_;
  // The frame drawn into is as big as the screen is now, not as it was after the last frame
  // of the game: a resolution changed in the pause menu takes effect at once, and with the
  // display faster than the game the screen is drawn again before another frame has run.
  if (table_)
    resizeTableFrame();
  else if (menu_)
    resizeFrame(menuWidth(), Menu::kHeight, 1.0);
  if (table_) {
    table_->ballTrail = ballTrail_;
    const bool blink = (SDL_GetTicks() / 300) % 2 == 0;
    table_->offeredLetter = padMap_.context() == PadContext::Name ? (blink ? padMap_.letter() : u8{' '}) : u8{0};
    table_->draw(frame_.data(), colors.data(), hd);
    if (pauseMenu_ && !table_->askingQuit()) renderer_.setOverlay(pauseMenu_->board(pauseValues(), table_->buttons()));
    else renderer_.clearOverlay();
    if (table_->displaySideways) setBoards(colors);
  }
  else if (menu_) {
    askPalette();
    menu_->setBanners(hd != nullptr);
    menu_->draw(frame_, askFont_);
    hd_.reset(frame_.width(), Menu::kHeight);  // (nothing of the frame is replaced but the table's banner)
    if (const int t = menu_->bannerTable(); t >= 0) {
      const HdPicture is = static_cast<HdPicture>(static_cast<int>(t < kDreamsFirst ? HdPicture::Table1 : HdPicture::Dream1) + t % kDreamsFirst);
      const auto id = static_cast<std::size_t>(is);
      const int bannerX = Menu::kBannerX + (frame_.width() - Menu::kWidth) / 2;
      for (int y = 0; y < Menu::kBannerH; ++y)
        for (int x = 0; x < Menu::kBannerW; ++x)
          hd_.map[static_cast<std::size_t>(Menu::kBannerY + y) * static_cast<std::size_t>(frame_.width()) + static_cast<std::size_t>(bannerX + x)] =
              HdPixel{static_cast<u16>(x * 8), static_cast<u16>(y * 8), static_cast<u16>(id), 0};
      hd_.used |= u64{1} << id;
      hd_.size[id] = {Menu::kBannerW, Menu::kBannerH};
    }
    for (std::size_t i = 0; i < colors.size(); ++i) colors[i] = palette_[i];
  }
  palette_.set(0, std::vector<Rgb>(colors.begin(), colors.end()));
  int w = 0, h = 0;
  window_.drawableSize(w, h);
  renderer_.setPalette(palette_);
  const auto beforeDraw = std::chrono::steady_clock::now();
  renderer_.draw(frame_, w, h, &hd_);
  if (options_.video && replaying_ && replayFrame_ >= static_cast<u32>(options_.videoFrom * 60)) captureFrame(w, h);
  if (options_.screenshot && ++frameCounter_ >= options_.screenshotFrame) {
    std::vector<u8> rgb(static_cast<std::size_t>(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    writeRgbPng(*options_.screenshot, rgb.data(), w, h, true);
    log::info("screenshot written to " + options_.screenshot->string());
    running_ = false;
  }
  const auto beforeSwap = std::chrono::steady_clock::now();
  window_.swap();
  if (options_.stats) {
    using ms = std::chrono::duration<double, std::milli>;
    stats_.draw += ms(beforeSwap - beforeDraw).count();
    stats_.wait += ms(std::chrono::steady_clock::now() - beforeSwap).count();
  }
}

int App::run() {
  try {
    if (!init()) return 1;
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    auto last = start;
    double reloadTimer = 0;
    while (running_) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) running_ = false;
        if (windowEvent(e)) continue;
        // Nothing in the game is played with the mouse, so the pointer keeps out of the way
        // while it is over the window, and comes back when it leaves or the window does. Moving
        // over the window hides it too, for when it was already there at the start.
        if (e.type == SDL_EVENT_WINDOW_MOUSE_ENTER || e.type == SDL_EVENT_MOUSE_MOTION ||
            (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED && SDL_GetMouseFocus() == window_.handle()))
          window_.hidePointer(true);
        if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE || e.type == SDL_EVENT_WINDOW_FOCUS_LOST) window_.hidePointer(false);
        if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) importDropped(e.drop.data);
        handleKey(e);
        handlePad(e);
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED && pads_.none()) padText_ = false;
      }
      applyPad(padMap_.setContext(padContext()));
      const auto nowT = clock::now();
      // Filming, every drawn frame is one of the game's, however long it takes; and what comes
      // before the part filmed is played through without being drawn.
      const double took = std::min(0.1, std::chrono::duration<double>(nowT - last).count());
      double dt = options_.video ? kFrame : took;
      // On a screen of 60 Hz or a multiple, each refresh is taken to be exactly its share of a
      // frame, rather than what the clock says, which wavers: a frame then runs every refresh,
      // or every second, never none and then two (a jerk). A refresh missed or late by half is
      // still counted as the clock has it, so the game keeps up.
      if (const int n = options_.video ? 0 : window_.refreshesPerFrame(); n > 0 && std::abs(took - kFrame / n) < kFrame / n / 2)
        dt = kFrame / n;
      last = nowT;
      now_ = std::chrono::duration<double>(nowT.time_since_epoch()).count();
      const auto beforeUpdate = clock::now();
      if (options_.video)
        while (running_ && replaying_ && replayFrame_ < static_cast<u32>(options_.videoFrom * 60)) update(kFrame);
      update(dt);
      shake();
      systemKeys(table_ && !replaying_ && !table_->waiting() && !table_->paused() &&
                 (SDL_GetWindowFlags(window_.handle()) & SDL_WINDOW_INPUT_FOCUS) != 0);
      if (options_.stats) {
        using ms = std::chrono::duration<double, std::milli>;
        stats_.update += ms(clock::now() - beforeUpdate).count();
        stats_.worst = std::max(stats_.worst, took * 1000);
        stats_.seconds += took;
        if (++stats_.frames >= 60 && stats_.seconds > 0) {
          const double n = stats_.frames;
          log::info("stats: " + std::to_string(n / stats_.seconds).substr(0, 5) + " frames a second, update " +
                    std::to_string(stats_.update / n).substr(0, 4) + " ms, draw " +
                    std::to_string(stats_.draw / n).substr(0, 4) + " ms, waiting for the screen " +
                    std::to_string(stats_.wait / n).substr(0, 4) + " ms, longest frame " +
                    std::to_string(stats_.worst).substr(0, 5) + " ms");
          stats_ = {};
        }
      }
      reloadTimer += dt;
      if (reloadTimer > 1.0) {
        reloadTimer = 0;
        renderer_.pollShaderReload();
      }
      render();
    }
  } catch (const std::exception& e) {
    // Whatever went wrong, it is said out loud rather than ending the program in silence.
    log::error(e.what());
    systemKeys(false);
    reportError(e.what());
    audio_.close();
    pads_.close();
    SDL_Quit();
    return 1;
  }
  if (clip_) endClip();
  systemKeys(false);
  audio_.setSource({});
  audio_.close();
  pads_.close();
  SDL_Quit();
  return 0;
}

/// The system's shortcuts are a key away from the game's: on macOS Cmd+Space opens Spotlight,
/// which a thumb heading for the space bar to nudge the table finds too easily, and the Globe
/// key the emoji; on Windows Shift pressed five times asks about Sticky Keys, and the right
/// flipper held for eight seconds about Filter Keys. While a ball is in play in the window in
/// front, the keys are the game's and those shortcuts are off; they are back as soon as it is
/// not: paused, between games, in the menu, in another window.
void App::systemKeys(bool off) {
  window_.setPlaying(off);
  systemShortcutsOff(off);
}

/// Everything the game keeps goes to the program's own folder, with a portable.txt beside the
/// program to say so, or back to the system's folder for it (core/DataMove.h): one copy of it
/// all, so a score made while portable comes home with it. Only from the menu, with no table
/// open and nothing being sent. Should it fail, nothing has moved, and the options say so
/// (PORTABLE: ERROR) the next time they are opened; the log says why.
void App::movePortable(bool on) {
  const std::filesystem::path from = saveDir_, to = on ? programDir() : osPreferencesDir(), marker = portableMarker();
  // (a game being sent has its recording open, which could not be moved from under it)
  const auto began = std::chrono::steady_clock::now();
  const auto seconds = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(); };
  bool closed = false;
  const auto pollEvents = [&] {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) closed = true;
      windowEvent(event);
    }
  };
  // The log goes with the rest; it is let go of while it moves (Windows will not move a file
  // that is open), and what is said meanwhile is held for it.
  log::toFile({});

  const std::uintmax_t bytes = dataSize(from);
  std::atomic<std::uintmax_t> done{0};
  std::atomic<bool> finished{false};
  MoveReport report;
  std::thread worker([&] {
    report = moveData(
        from, to,
        [&]() -> std::string {
          std::error_code ec;
          if (on) return file::writeAll(marker, ByteView(reinterpret_cast<const u8*>("1"), 1)) ? "" : "cannot write " + marker.string();
          std::filesystem::remove(marker, ec);
          return ec ? "cannot remove " + marker.string() + ": " + ec.message() : "";
        },
        [&](std::uintmax_t copied) { done = copied; });
    finished = true;
  });
  while (!finished) {
    pollEvents();
    drawWaiting(seconds(), on ? "MOVING THE GAME'S FILES TO ITS FOLDER" : "MOVING THE GAME'S FILES HOME",
                std::to_string(done / 1048576) + " OF " + megabytes(bytes));
    SDL_Delay(16);
  }
  worker.join();
  if (closed) running_ = false;
  log::toFile((report.ok ? to : from) / kLogFile);

  if (report.ok) {
    portable_ = on;
    saveDir_ = to;
    log::info("portable: the game's things are now in " + saveDir_.string());
    if (!options_.dataDir && library_.fantasies) {
      try {
        files_ = GameFiles::fromDirectory(saveDir_ / "FANTASY");
      } catch (const DataError& e) {
        log::error(std::string("portable: ") + e.what());
      }
    }
  } else {
    log::error("portable: the game's files could not be moved, " + report.step + ": " + report.why);
    portableError_ = true;
  }
  portableLock_ = portableLock(!portable_, dataSize(saveDir_));
  showLooks();
}

}  // namespace encore
