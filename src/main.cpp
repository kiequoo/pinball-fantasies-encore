// Windows wants its own entry point, which this header provides. On macOS the same header
// hands the application to SDL's Cocoa loop, which then asks it to quit the moment it starts,
// so it stays where it is needed.
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

#include "core/Log.h"
#include "game/App.h"
#include "data/Library.h"
#include "game/IllusionsPlayer.h"
#include "platform/DataLocator.h"

namespace {

void usage() {
  std::puts("Pinball Mirage Anthology\n"
            "  --data <dir>     folder with the original game files (INTRO.PRG, TABLE1.PRG, ...)\n"
            "  --dreams <dir>  Pinball Dreams' folder, and straight to one of its tables\n"
            "  --illusions [dir]  Pinball Illusions, the original program run as it is (folder with ILLUSION.EXE,\n"
            "                   by default ILLUSIONS beside DREAMS); F1 starts, the shift keys are the flippers\n"
            "  --dreams-table <n>    with --dreams: 1 Ignition (the default), 2 Steel Wheel, 3 Beat Box, 4 Nightmare\n"
            "  --import <path>  copy a game in from where you have it: a folder, a zip, a disc image, GOG's\n"
            "                   installer (.sh) or the folder GOG installed. Also by dropping it on the window\n"
            "  --table <1-4>    open a table directly instead of the menu\n"
            "  --fullscreen     start borderless over the whole desktop (F11; DISPLAY in the options picks a screen mode)\n"
            "  --windowed, --borderless  start in a window, or borderless, whatever was saved\n"
            "  --skip-intro     go straight to the table chooser\n"
            "  --square-pixels  do not stretch the picture to the original 4:3 shape\n"
            "  --no-pause-on-focus-loss  keep playing when the window loses focus (otherwise the table is paused)\n"
            "  --smooth, --no-smooth  soften pixel edges, which steadies the picture while scrolling (on unless said; SMOOTH SCROLL in the options)\n"
            "  --crt            CRT look: scanlines, shadow mask, glow (F9 switches it); remembered\n"
            "  --no-crt         the original crisp pixels\n"
            "  --hd, --no-hd    the remastered pictures, or the originals (F10); remembered\n"
            "  --trail, --no-trail  the fading ghosts behind the ball (F8 while paused); remembered\n"
            "  --hd-dir <dir>   HD pictures to use instead of the ones fetched from the server (assets/hd, say)\n"
            "  --res <mode>     screen mode: normal (320x240), high (320x350), full (whole table) or tall\n"
            "                   (whole table with square pixels, for a screen turned on its side)\n"
            "  --scale <n>      window scale factor (default 3)\n"
            "  --screenshot <f> render a frame to a PNG file and quit\n"
            "  --screenshot-frame <n>  which frame to capture (default 30)\n"
            "  --stats          log how long each frame takes\n"
            "  <file.RPL> ...   play recordings one after another, then stay on the last one's table\n"
            "                   (also by dropping one on the program or its window)\n"
            "  --video <dir>    film the recordings instead: a silent clip of each into <dir>, by ffmpeg\n"
            "  --video-from <s>, --video-seconds <n>  which part of each (default from 12 s, for 9 s)\n"
            "  --verbose        debug logging\n");
}

}  // namespace

int main(int argc, char** argv) {
  encore::AppOptions options;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--data") options.dataDir = next();
    else if (a == "--dreams") options.dreams = next();
    else if (a == "--illusions") { const char* d = i + 1 < argc && argv[i + 1][0] != '-' ? argv[++i] : ""; return encore::playIllusions(*d ? std::filesystem::path(d) : encore::preferencesDir() / "ILLUSIONS"); }
    else if (a == "--illusions-native") { const int t = i + 1 < argc && argv[i + 1][0] != '-' ? std::atoi(argv[++i]) : 1; const char* d = i + 1 < argc && argv[i + 1][0] != '-' ? argv[++i] : ""; return encore::playIllusionsNative(*d ? std::filesystem::path(d) : encore::preferencesDir() / "ILLUSIONS", t, encore::preferencesDir() / "cache"); }
    else if (a == "--import") options.imports.push_back(next());
    else if (a == "--dreams-table") options.dreamsTable = std::atoi(next()) - 1;
    else if (a == "--table") options.table = std::atoi(next());
    else if (a == "--fullscreen") options.fullscreen = true;
    else if (a == "--windowed") options.display = encore::DisplayMode::Windowed;
    else if (a == "--borderless") options.display = encore::DisplayMode::Borderless;
    else if (a == "--skip-intro") options.skipIntro = true;
    else if (a == "--square-pixels") options.squarePixels = true;
    else if (a == "--smooth") options.smoothEdges = true;
    else if (a == "--no-smooth") options.smoothEdges = false;
    else if (a == "--no-pause-on-focus-loss") options.keepPlayingUnfocused = true;
    else if (a == "--crt") options.crt = true;
    else if (a == "--no-crt") options.crt = false;
    else if (a == "--hd") options.hd = true;
    else if (a == "--no-hd") options.hd = false;
    else if (a == "--trail") options.trail = true;
    else if (a == "--no-trail") options.trail = false;
    else if (a == "--hd-dir") options.hdDir = next();
    else if (a == "--res") {
      const std::string m = next();
      options.resolution = m == "normal" ? encore::Resolution::Normal
                           : m == "full"   ? encore::Resolution::Full
                           : m == "tall"   ? encore::Resolution::Tall
                                           : encore::Resolution::High;
    }
    else if (a == "--scale") options.windowScale = std::max(1, std::atoi(next()));
    else if (a == "--screenshot") options.screenshot = next();
    else if (a == "--screenshot-frame") options.screenshotFrame = std::max(1, std::atoi(next()));
    else if (a == "--stats") options.stats = true;
    else if (a == "--verbose") encore::log::setMinimumLevel(encore::log::Level::Debug);
    else if (a == "--help" || a == "-h") { usage(); return 0; }
    else if (a.rfind("-psn", 0) == 0) { /* macOS launch services */ }
    else if (a == "--video") options.video = next();
    else if (a == "--video-from") options.videoFrom = std::max(0, std::atoi(next()));
    else if (a == "--video-seconds") options.videoSeconds = std::max(1, std::atoi(next()));
    else if (std::error_code ec; a[0] != '-' && std::filesystem::is_directory(a, ec)) options.imports.push_back(a);
    else if (std::error_code ec; a[0] != '-' && std::filesystem::is_regular_file(a, ec)) {
      // A recording is played; a zip, an installer or a disc image is a game to take in.
      std::string ext = std::filesystem::path(a).extension().string();
      for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      (ext == ".rpl" ? options.replays : options.imports).push_back(a);
    }
    else { usage(); return 2; }
  }
  const std::optional<std::filesystem::path> illusionsDir = encore::findIllusions(encore::preferencesDir());
  for (;;) {
    int illusions = 0;
    {
      encore::AppOptions again = options;
      encore::App app(std::move(again));
      const int rc = app.run();
      illusions = app.illusionsRequest();
      if (!illusions) return rc;
    }
    // (the app has closed its window: a table of Pinball Illusions was chosen; it plays in a window of its own, and the app comes back after it)
    const int rc = encore::playIllusionsNative(*illusionsDir, illusions, encore::preferencesDir() / "cache");  // (--illusions plays the original program itself, as the reference)
    if (rc != 0) return rc;
    options.skipIntro = true;
    options.imports.clear();
    options.replays.clear();
  }
}
