// Pinball Illusions, played: the original's own program run by the machine of the referee (Cpu32 and IllusionsMachine), in a window.
//
//   encore-illusions-play <game folder>
//
// The keys are the PC's own, sent to the game's keyboard handler as the scancodes it expects: F1 to F8 or Enter starts a game,
// Enter plunges, Space is the table menu, Esc quits. Most of the table's logic and drawing is our own code run in place of the original's; the rest (start-up, sound, the ball's picture) is still the
// original's program (see docs/illusions.md).
#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <thread>

#include <functional>
#include <vector>

#include "IllusionsMachine.h"
#include "engine/illusions/IllusionsEngine.h"
#include "engine/illusions/SoundMixer.h"

namespace {

/// The PC's set 1 scancode of a key, with 0x100 added if it is one of the grey keys (sent after 0xe0); 0 for a key the game never had.
unsigned pcScancode(SDL_Scancode k) {
  static const struct { SDL_Scancode k; unsigned code; } table[] = {
      {SDL_SCANCODE_ESCAPE, 0x01}, {SDL_SCANCODE_1, 0x02}, {SDL_SCANCODE_2, 0x03}, {SDL_SCANCODE_3, 0x04}, {SDL_SCANCODE_4, 0x05},
      {SDL_SCANCODE_5, 0x06}, {SDL_SCANCODE_6, 0x07}, {SDL_SCANCODE_7, 0x08}, {SDL_SCANCODE_8, 0x09}, {SDL_SCANCODE_9, 0x0a},
      {SDL_SCANCODE_0, 0x0b}, {SDL_SCANCODE_BACKSPACE, 0x0e}, {SDL_SCANCODE_TAB, 0x0f}, {SDL_SCANCODE_Q, 0x10}, {SDL_SCANCODE_W, 0x11},
      {SDL_SCANCODE_E, 0x12}, {SDL_SCANCODE_R, 0x13}, {SDL_SCANCODE_T, 0x14}, {SDL_SCANCODE_Y, 0x15}, {SDL_SCANCODE_U, 0x16},
      {SDL_SCANCODE_I, 0x17}, {SDL_SCANCODE_O, 0x18}, {SDL_SCANCODE_P, 0x19}, {SDL_SCANCODE_RETURN, 0x1c}, {SDL_SCANCODE_LCTRL, 0x1d},
      {SDL_SCANCODE_A, 0x1e}, {SDL_SCANCODE_S, 0x1f}, {SDL_SCANCODE_D, 0x20}, {SDL_SCANCODE_F, 0x21}, {SDL_SCANCODE_G, 0x22},
      {SDL_SCANCODE_H, 0x23}, {SDL_SCANCODE_J, 0x24}, {SDL_SCANCODE_K, 0x25}, {SDL_SCANCODE_L, 0x26}, {SDL_SCANCODE_LSHIFT, 0x2a},
      {SDL_SCANCODE_Z, 0x2c}, {SDL_SCANCODE_X, 0x2d}, {SDL_SCANCODE_C, 0x2e}, {SDL_SCANCODE_V, 0x2f}, {SDL_SCANCODE_B, 0x30},
      {SDL_SCANCODE_N, 0x31}, {SDL_SCANCODE_M, 0x32}, {SDL_SCANCODE_COMMA, 0x33}, {SDL_SCANCODE_PERIOD, 0x34}, {SDL_SCANCODE_SLASH, 0x35},
      {SDL_SCANCODE_RSHIFT, 0x36}, {SDL_SCANCODE_LALT, 0x38}, {SDL_SCANCODE_SPACE, 0x39}, {SDL_SCANCODE_F1, 0x3b}, {SDL_SCANCODE_F2, 0x3c},
      {SDL_SCANCODE_F3, 0x3d}, {SDL_SCANCODE_F4, 0x3e}, {SDL_SCANCODE_F5, 0x3f}, {SDL_SCANCODE_F6, 0x40}, {SDL_SCANCODE_F7, 0x41},
      {SDL_SCANCODE_F8, 0x42}, {SDL_SCANCODE_F9, 0x43}, {SDL_SCANCODE_F10, 0x44}, {SDL_SCANCODE_UP, 0x148}, {SDL_SCANCODE_LEFT, 0x14b},
      {SDL_SCANCODE_RIGHT, 0x14d}, {SDL_SCANCODE_DOWN, 0x150}, {SDL_SCANCODE_RCTRL, 0x11d}, {SDL_SCANCODE_RALT, 0x138}};
  for (const auto& e : table)
    if (e.k == k) return e.code;
  return 0;
}

}  // namespace

namespace encore {

/// What the window shows and listens to, the machine's or the engine's.
struct Driver {
  std::function<void(encore::u8)> press;           ///< a scancode as the keyboard sends it (a key going up has bit 7 set; the grey keys come after 0xe0)
  std::function<bool()> over;
  std::function<void()> step;                      ///< one video frame
  std::function<encore::illusions::VgaPicture()> picture;
  std::function<std::vector<encore::u8>()> sound;  ///< this frame's 8-bit mono samples
  std::function<bool()> soundOn;
  std::function<unsigned()> soundRate;
  std::function<encore::u64()> frame;
};

int runWindow(Driver& driver) {
  using namespace encore;
  {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) { std::fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("Pinball Illusions", 960, 700, SDL_WINDOW_RESIZABLE, &window, &renderer)) { std::fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_AudioStream* audio = nullptr;
    unsigned audioRate = 0;
    SDL_Texture* texture = nullptr;
    int texW = 0, texH = 0;
    using Clock = std::chrono::steady_clock;
    const auto frameTime = std::chrono::microseconds(1'000'000 / 70);
    auto next = Clock::now();
    bool running = true;
    bool fullscreen = false, leftTrigger = false, rightTrigger = false;
    auto press = [&](unsigned code, bool up) {  // a PC key to the game: the grey ones are sent after 0xe0
      if (code & 0x100) driver.press(0xe0);
      driver.press(static_cast<encore::u8>((code & 0x7f) | (up ? 0x80 : 0)));
    };
    auto reportAt = Clock::now();
    encore::u64 reportFrame = 0;
    while (running && !driver.over()) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) running = false;
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && (e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)))) {
          fullscreen = !fullscreen;  // (ours, not the game's)
          SDL_SetWindowFullscreen(window, fullscreen);
          continue;
        }
        if ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && !e.key.repeat) {
          const unsigned code = pcScancode(e.key.scancode);
          if (code) press(code, e.type == SDL_EVENT_KEY_UP);
        }
        if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {  // the triggers flip too
          const bool left = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
          bool& held = left ? leftTrigger : rightTrigger;
          const bool now = e.gaxis.value > 12000;
          if (now != held) { held = now; press(left ? 0x2a : 0x36, !now); }
        }
        if (e.type == SDL_EVENT_GAMEPAD_ADDED) SDL_OpenGamepad(e.gdevice.which);
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {  // the shoulders flip, A plunges, Start begins play, Back is the table menu, the pad nudges
          unsigned code = 0;
          switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: code = 0x2a; break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: code = 0x36; break;
            case SDL_GAMEPAD_BUTTON_SOUTH: code = 0x1c; break;
            case SDL_GAMEPAD_BUTTON_START: code = 0x3b; break;
            case SDL_GAMEPAD_BUTTON_BACK: code = 0x39; break;
            case SDL_GAMEPAD_BUTTON_EAST: code = 0x01; break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: code = 0x14b; break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: code = 0x14d; break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: code = 0x148; break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: code = 0x150; break;
            case SDL_GAMEPAD_BUTTON_WEST: code = 0x19; break;  // P: pause
            default: break;
          }
          if (code) press(code, e.type == SDL_EVENT_GAMEPAD_BUTTON_UP);
        }
      }
      driver.step();
      {  // the sound of this frame to the speakers (8-bit mono; the rate is the one the sound has)
        const auto sound = driver.sound();
        if (driver.soundOn() && driver.soundRate() != audioRate) {
          audioRate = driver.soundRate();
          if (std::getenv("ENCORE_NATIVE_LOG")) std::fprintf(stderr, "sound rate %u\n", audioRate);
          SDL_AudioSpec spec{SDL_AUDIO_U8, 1, static_cast<int>(audioRate)};
          if (!audio) { audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr); if (audio) SDL_ResumeAudioStreamDevice(audio); }
          else SDL_SetAudioStreamFormat(audio, &spec, nullptr);
        }
        if (audio && !sound.empty() && SDL_GetAudioStreamQueued(audio) < static_cast<int>(audioRate / 4)) SDL_PutAudioStreamData(audio, sound.data(), static_cast<int>(sound.size()));
      }
      const auto pic = driver.picture();
      if (!texture || pic.width != texW || pic.height != texH) {
        if (texture) SDL_DestroyTexture(texture);
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, pic.width, pic.height);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        texW = pic.width;
        texH = pic.height;
        SDL_SetRenderLogicalPresentation(renderer, pic.width, pic.height, SDL_LOGICAL_PRESENTATION_LETTERBOX);
      }
      SDL_UpdateTexture(texture, nullptr, pic.rgb.data(), pic.width * 3);
      SDL_RenderClear(renderer);
      SDL_RenderTexture(renderer, texture, nullptr, nullptr);
      SDL_RenderPresent(renderer);
      if (Clock::now() - reportAt > std::chrono::seconds(5)) {  // how fast it really goes: 70 is the original's pace
        const double secs = std::chrono::duration<double>(Clock::now() - reportAt).count();
        std::fprintf(stderr, "%.1f frames a second (frame %llu)\n", static_cast<double>(driver.frame() - reportFrame) / secs, static_cast<unsigned long long>(driver.frame()));
        reportAt = Clock::now();
        reportFrame = driver.frame();
      }
      next += frameTime;
      const auto now = Clock::now();
      if (next > now) std::this_thread::sleep_until(next);
      else next = now;  // behind: do not try to catch up
    }
    SDL_Quit();
  }
  return 0;
}


}  // namespace encore

namespace encore {

int playIllusions(const std::filesystem::path& folder, int table) {
  try {
    // Our own routines run the table's rules and drawing in place of the original's (docs/illusions.md); a branch of one that has not been
    // checked yet is undone and the original's runs instead. ENCORE_REPLACE=none plays the original's code alone.
    if (!std::getenv("ENCORE_CHECK")) {
#ifdef _WIN32
      if (!std::getenv("ENCORE_REPLACE")) _putenv_s("ENCORE_REPLACE", "all");
#else
      setenv("ENCORE_REPLACE", "all", 0);
#endif
    }
    oracle32::IllusionsMachine::Config config;
    if (const char* d = std::getenv("ENCORE_SOUND")) config.soundDriver = d;
    if (!std::getenv("ENCORE_SOUND")) config.soundDriver = "SB20";  // a Sound Blaster, which the machine has: the sound is the original driver's own mixing
    config.table = table;
    oracle32::IllusionsMachine machine(folder, config);
    machine.load();
    Driver driver;
    driver.press = [&](u8 code) { machine.key(machine.frame(), code); };
    driver.over = [&] { return machine.cpu.halted; };
    driver.step = [&] { machine.runToFrame(machine.frame() + 1); };
    driver.picture = [&] { return machine.picture(); };
    std::vector<u8> sound;
    driver.sound = [&] { sound = machine.sb.drain(); return sound; };
    driver.soundOn = [&] { return machine.sb.playing(); };
    driver.soundRate = [&] { return static_cast<unsigned>(machine.sb.rate()); };
    driver.frame = [&] { return static_cast<u64>(machine.frame()); };
    return runWindow(driver);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}

std::vector<u8> illusionsSnapshot(const std::filesystem::path& folder, int table, const std::filesystem::path& cacheDir) {
    if (table < 1 || table > 4) table = 1;
    // The program's own start-up (its files, its tables' pictures and sounds laid out in memory) is run by the machine, once, to the moment the first
    // ball waits for its plunger; from there our own routines play the table, with no machine (docs/illusions.md).
    std::vector<u8> snapshot;
    // (what the start-up made is kept in the cache folder, for this game file, so that the next time the table opens at once)
    std::error_code ec;
    const auto exeSize = std::filesystem::file_size(folder / "ILLUSION.EXE", ec);
    const auto cacheFile = cacheDir.empty() ? std::filesystem::path() : cacheDir / ("table" + std::to_string(table) + ".snap");
    if (!cacheFile.empty() && !ec) {
      if (std::FILE* f = std::fopen(cacheFile.string().c_str(), "rb")) {
        std::uint64_t size = 0;
        if (std::fread(&size, 8, 1, f) == 1 && size == exeSize) {
          u8 buf[65536];
          for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) snapshot.insert(snapshot.end(), buf, buf + n);
        }
        std::fclose(f);
      }
    }
    if (snapshot.empty()) {
      oracle32::IllusionsMachine::Config config;
      config.soundDriver = "SB20";
      config.table = table;
      config.skipRetraceWaits = true;
      config.replace = {"pictureToPlanes", "compileStageA", "compileStageB", "pictureToMemory"};
      oracle32::IllusionsMachine machine(folder, config);
      machine.load();
      machine.snapshotAtEntry(0x2b1dc);
      std::fprintf(stderr, "starting the table...\n");
      bool pressed = false;
      u64 waiting = 0;
      while (!machine.cpu.halted && machine.frame() < 6000) {
        machine.runToFrame(machine.frame() + 1);
        if (std::getenv("ENCORE_NATIVE_LOG") && machine.frame() % 50 == 0) std::fprintf(stderr, "frame %llu state %u\n", static_cast<unsigned long long>(machine.frame()), machine.word(0xcbcc));
        if (machine.frame() == 200) { machine.key(201, 0x01); machine.key(230, 0x81); }  // (the intro is skipped)
        if (machine.frame() >= 300 && machine.frame() % 40 == 10 && machine.word(0xcbcc) == 0) { machine.key(machine.frame() + 1, 0x39); machine.key(machine.frame() + 9, 0xb9); }
        if (machine.word(0xcbcc) == 1 && !pressed && ++waiting > 30) {  // the start screen: a game is asked for
          machine.key(machine.frame() + 1, 0x3b);
          machine.key(machine.frame() + 9, 0xbb);
          pressed = true;
        }
      }
      snapshot = machine.snapshot;
      if (std::getenv("ENCORE_NATIVE_LOG")) { machine.hotSpots(); machine.summary(); }
      if (std::getenv("ENCORE_NATIVE_LOG")) std::fprintf(stderr, "started after %llu instructions, frame %llu\n", static_cast<unsigned long long>(machine.cpu.executed), static_cast<unsigned long long>(machine.frame()));
      if (snapshot.empty()) throw std::runtime_error("the table did not start");
      if (!cacheFile.empty() && !ec) {
        std::filesystem::create_directories(cacheDir, ec);
        const auto temporary = std::filesystem::path(cacheFile.string() + ".tmp");
        if (std::FILE* f = std::fopen(temporary.string().c_str(), "wb")) {
          const std::uint64_t size = exeSize;
          std::fwrite(&size, 8, 1, f);
          const bool whole = std::fwrite(snapshot.data(), 1, snapshot.size(), f) == snapshot.size();
          std::fclose(f);
          if (whole) std::filesystem::rename(temporary, cacheFile, ec);
          else std::filesystem::remove(temporary, ec);
        }
      }
    }
    return snapshot;
}

int playIllusionsNative(const std::filesystem::path& folder, int table, const std::filesystem::path& cacheDir) {
  try {
    if (table < 1 || table > 4) table = 1;
    const std::vector<u8> snapshot = illusionsSnapshot(folder, table, cacheDir);
    illusions::IllusionsEngine engine(snapshot);
    Driver driver;
    illusions::SoundMixer mixer;
    engine.onSound = [&](const illusions::SoundRequest& r) { mixer.add(engine.space(), r); };
    driver.press = [&](u8 code) { engine.key(code); };
    bool over = false;
    driver.over = [&] { return over || engine.over(); };
    driver.step = [&] {
      try { engine.frame(); } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); over = true; }
    };
    driver.picture = [&] { return engine.picture(); };
    driver.sound = [&] { return mixer.frame(); };
    driver.soundOn = [] { return true; };
    driver.soundRate = [] { return illusions::SoundMixer::kRate; };
    driver.frame = [&] { return engine.frames(); };
    return runWindow(driver);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}

}  // namespace encore
