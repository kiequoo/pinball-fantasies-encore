#pragma once
// Application shell: owns the window, renderer and audio, and runs either the intro/menu
// screen or a table, both at the original's 60 frames a second.
#include <array>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <cstdio>
#include <filesystem>
#include <future>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "engine/dreams/DreamsData.h"
#include "engine/dreams/DreamsRecording.h"
#include "engine/illusions/IllusionsRecording.h"
#include "data/GameFiles.h"
#include "game/Art.h"
#include "game/Release.h"
#include "game/Config.h"
#include "game/DisplaySetting.h"
#include "game/Online.h"
#include "game/PauseMenu.h"
#include "gfx/Framebuffer.h"
#include "gfx/Letters.h"
#include "game/Menu.h"
#include "game/ScoreList.h"
#include "engine/audio/MusicDriver.h"
#include "gfx/Palette.h"
#include "gfx/Renderer.h"
#include "platform/AudioDevice.h"
#include "data/Library.h"
#include "platform/Window.h"
#include "core/Keys.h"
#include "core/PadMap.h"
#include "core/Rumble.h"
#include "platform/Gamepad.h"
#include "engine/game/PlayableTable.h"
#include "engine/game/TableGame.h"

union SDL_Event;

namespace encore {

struct AppOptions {
  std::optional<std::filesystem::path> dataDir;
  /// A developer's trial: Pinball Dreams' Ignition laid over the first table, read from this
  /// folder rather than one beside the game's own, and opened at once (engine/dreams).
  std::optional<std::filesystem::path> dreams;
  /// Which Dreams table --dreams goes straight to: 0 Ignition, 1 Steel Wheel, 2 Beat Box.
  int dreamsTable = -1;  ///< --dreams-table: a Pinball Dreams table to open at once, 0 to 3
  int table = 0;           ///< open a table directly (1..4), or 0 to start with the intro
  bool fullscreen = false;   ///< --fullscreen: borderless over the desktop
  std::optional<DisplayMode> display;  ///< --windowed, --borderless: overrides the saved display
  bool skipIntro = false;
  bool squarePixels = false;  ///< show the picture unstretched instead of the original 4:3
  bool keepPlayingUnfocused = false;  ///< --no-pause-on-focus-loss: a table plays on when the window loses focus
  std::optional<bool> smoothEdges;  ///< soften the one pixel that straddles two source pixels; overrides the saved choice
  std::optional<Resolution> resolution;  ///< overrides the saved screen mode
  std::optional<bool> crt;               ///< overrides the saved CRT look
  std::optional<bool> hd;                ///< overrides the saved choice of replacement pictures
  std::optional<bool> trail;             ///< overrides the saved choice of the ball's trail
  std::optional<std::filesystem::path> hdDir;  ///< where replacement pictures are read from, instead of the fetched set
  int windowScale = 3;
  bool stats = false;                    ///< log how long each frame takes
  std::optional<std::filesystem::path> screenshot;  ///< render one frame, save it, quit
  std::vector<std::filesystem::path> imports;  ///< copies of the games to take in first (--import, or a folder or installer on the command line)
  std::vector<std::filesystem::path> replays;  ///< recordings to play one after another, as dropped on the program
  /// Film the recordings instead, a clip of each, into this folder (ffmpeg makes the files).
  std::optional<std::filesystem::path> video;
  int videoFrom = 12, videoSeconds = 9;  ///< which seconds of each recording are filmed
  int screenshotFrame = 30;
};

class App {
 public:
  explicit App(AppOptions options);
  int run();
  /// 1 to 4 when the player chose one of Pinball Illusions' tables (the app has ended; main runs the original program), else 0.
  int illusionsRequest() const { return illusionsRequest_; }

 private:
  bool init();
  void update(double dt);
  void render();
  bool askYesNo(std::span<const std::string_view> lines);
  bool askYesNo(std::initializer_list<std::string_view> lines) { return askYesNo(std::span(lines.begin(), lines.size())); }
  void drawWaiting(double seconds, std::string_view line, std::string_view detail = {});
  /// The colours the screens before the game are drawn with (palette_): the letters' own, lifted for
  /// what is chosen and sunk for what is not.
  void askPalette();
  /// The screen to take a copy of a game in from: places to look in, then a folder at a time to find
  /// it among, or a file dropped on the window (game/FileBrowser.h, game/Import.h). Done with the
  /// keyboard or a controller, in the game's own letters. `firstRun`: there are no game files yet, and
  /// it is left once Pinball Fantasies is found (true) or given up (false, and the game ends).
  /// `changed` is set when something was put in the game's folders. False: the game is to end.
  bool importScreen(bool firstRun, bool& changed);
  /// Pinball Dreams, where its folder is, for the page of its own in the menu.
  void loadDreams();
  bool offerArt();
  bool offerRelease();
  void openIntro(int returningFrom);
  /// The anthology menu (game/Menu.h).
  void openMenu(int returningFrom);
  /// What the options page left, saved and carried out .
  void saveMenuOptions();
  void openIllusions(int index, const encore::IllusionsRecording* again = nullptr);
  void openTable(int index, const encore::Recording* recording = nullptr, const encore::DreamsRecording* dreams = nullptr);
  bool openReplay(const std::filesystem::path& path);
  /// Takes a dropped folder, installer or disc image in as a game (game/Import.h) and says what came of it.
  void importDropped(const std::filesystem::path& path);
  bool recordingOver();
  void captureFrame(int width, int height);
  void endClip();
  void newGame();
  void saveRecording();
  void saveDreamsRecording(const encore::DreamsRecording& r);
  void saveIllusionsRecording(const encore::IllusionsRecording& r);
  bool windowEvent(const SDL_Event& e);
  void handleKey(const SDL_Event& e);
  /// A key of the game's, from the keyboard or a controller.
  void applyKey(Key k, bool down);
  /// A controller's buttons, as what they mean on the screen now shown.
  void handlePad(const SDL_Event& e);
  void applyPad(const PadMap::Outputs& outputs);
  PadContext padContext() const;
  /// The controller's pause menu: opened over a game its Start paused, closed when the pause ends.
  bool pausedKey(const SDL_Event& e);
  bool hdForTable() const;
  void openPauseMenu();
  void closePauseMenu();
  /// What a press in the menu does on the row the cursor is on: `by` is 1 for a step on (right,
  /// or A), -1 for a step back; `select` is A.
  void pauseMenuChange(int by, bool select);
  PauseValues pauseValues() const;
  void pressKey(Key k) { applyKey(k, true), applyKey(k, false); }
  void cycleDotMatrix();
  /// Leave table, from the menu: the game given up and the table left, each as the keyboard asks
  /// (escape, then Y), the questions answered as they come.
  void stepLeave();
  /// The frame's size, and how many of its last rows are a table's dot display (0: none).
  int menuWidth() const;  ///< the menu frame's width for the window as it is

  void resizeFrame(int width, int height, double pixelAspect, int displayRows = 0, DotMatrix place = DotMatrix::Bottom,
                   bool displayGrid = true);
  void setCrt(bool on);
  void setSquarePixels(bool on);
  void setSmooth(bool on);
  void setVolume(bool music, int tenths);
  /// The display: the window's mode and size, carried out and kept in display.txt. A screen mode of its own
  /// (exclusive fullscreen) is put back after ten seconds if it is not kept, in case the screen cannot show it.
  void applyDisplay(DisplaySetting next, bool confirm);
  void keepDisplay();
  void undoDisplay();
  void saveDisplay();
  DisplayChoices displayChoices() const;
  int displayConfirmSeconds() const;  ///< seconds left to keep the new screen mode, or 0
  void loadHdPictures();
  /// `dreams`: which of Pinball Dreams' tables (0 to 3) is open, or -1 for one of the four.
  void loadFlipperPictures(int table, int dreams = -1);
  std::filesystem::path hdPicturePath(const std::string& name) const;
  void setHd(bool on);
  void setBalancedSound(bool on);
  /// ARTWORK and AUDIO as they are now, into the options (which the menu shows) and every driver.
  void showLooks();
  void setBallTrail(bool on);
  void setDotMatrix(DotMatrix place);
  DotMatrix placeDotMatrix();
  void resizeTableFrame();
  void setBoards(const std::array<Rgb, 256>& colours);
  void systemKeys(bool off);
  /// PORTABLE changed in the options: the game's things moved to the program's folder, or back.
  void movePortable(bool on);

  AppOptions options_;
  std::filesystem::path shaderDir_, saveDir_;
  std::filesystem::path artDir_;  ///< the fetched HD pictures in use, or empty for none
  std::future<std::optional<ArtSet>> artCheck_;  ///< the server's current set, being asked for
  std::future<std::optional<ReleaseInfo>> releaseCheck_;  ///< the newest release, being asked for
  GameFiles files_;  ///< Pinball Fantasies' files (library_.fantasies, once there is one)
  Library library_;  ///< the games found
  Config config_;
  ScoreBook scores_;  ///< the long lists of best scores (game/ScoreList.h), beside config_'s four
  Window window_;
  DisplaySetting display_;  ///< the window as it is (saved, once kept)
  struct DisplayRevert {
    DisplaySetting previous;
    u64 deadline;  ///< SDL_GetTicks
  };
  std::optional<DisplayRevert> displayRevert_;
  std::optional<DisplaySetting> displayEdit_;  ///< the pause menu's choice of display, not yet applied
  std::optional<u64> displaySaveDue_;  ///< a window dragged to a size: kept once it has settled
  DisplayMode lastFullscreen_ = DisplayMode::Borderless;  ///< what F11 goes to from a window
  u64 displayEventsIgnoredUntil_ = 0;  ///< the window system's word of a change made here is not news
  std::vector<Size> fullscreenSizes_;
  Size desktopSize_;
  bool squarePixels_ = false, smooth_ = true;
  int musicVolume_ = 10, effectsVolume_ = 10;  ///< in tenths, kept in volume.txt
  Renderer renderer_;
  AudioDevice audio_;
  Gamepads pads_;
  PadMap padMap_;
  bool padText_ = false;  ///< a controller is there and the keyboard has not been used since: prompts name buttons
  RumbleMixer rumble_;
  /// The motors told what the pulses still running come to.
  void shake();
  void saveRumble();
  void saveButtonNames();
  void saveAmiga();
  void setPadLayout(bool classic);
  bool padCursor_ = false;  ///< a controller has been used in the menu: its cursor is shown
  Framebuffer frame_;
  AskFont askFont_;  ///< the letters for the screens shown before the game
  Palette palette_;
  HdFrame hd_;
  std::array<int, 2> panelStrip_{};  ///< the size of the picture repeated down the tall menu's panel, if there is one
  u8 ownFlipperPictures_ = 0;  ///< bit per flipper with a picture of its own
  bool sharedFlipper_ = false;  ///< every flipper drawn from flipper.png (TableScreen::sharedFlipper)
  bool ballTrail_ = true;      ///< the fading ghosts behind the ball
  DotMatrix dotMatrix_ = DotMatrix::Bottom;  ///< where the player wants the dot display
  bool balancedSound_ = true;  ///< this version's mixing rather than the driver's (MusicDriver::setBalanced)
  bool portable_ = false;      ///< the game's things are in the program's folder (Options::portable)
  PortableLock portableLock_ = PortableLock::None;  ///< why PORTABLE cannot be changed now, if it cannot
  bool portableError_ = false; ///< the last change of it failed, which the options are yet to show
  std::unique_ptr<Menu> menu_;                 ///< the anthology menu, when it is the one shown
  std::unique_ptr<MusicDriver> menuMusic_;     ///< and its tune
  std::unique_ptr<encore::PlayableTable> table_;
  std::optional<PauseMenu> pauseMenu_;  ///< open while a controller's pause is shown
  std::array<bool, 2> swallowed_{};  ///< Enter, Escape: taken by the menu, their release too
  int menuPending_ = 0;       ///< frames left for the pause a controller's Start asked for to take hold
  bool leavePending_ = false; ///< LEAVE TABLE chosen, and not yet done
  int leaveWait_ = 0, leaveFrames_ = 0;
  std::vector<encore::DreamsData> dreams_;  ///< Pinball Dreams' tables, where its files are
  /// The games that ended on the open table go into its long list (not a played-back one, nor one played with a cheat).
  void keepScores();
  encore::BoardGame boardGame() const;
  int tableIndex_ = 0;  ///< which table is open: 0 to 3, or kDreamsFirst or the next
  std::optional<bool> hdBeforeIgnition_;  ///< the HD pictures' setting, held while Ignition is open
  /// The redrawn pictures are the four tables' own: off for Ignition, and back after it.
  void holdHd(bool ignition);
  bool onDreams() const { return tableIndex_ >= kDreamsFirst && tableIndex_ < kIllusionsFirst; }
  bool onIllusions() const { return tableIndex_ >= kIllusionsFirst; }
  struct Stats {
    double update = 0, draw = 0, wait = 0, worst = 0, seconds = 0;
    int frames = 0;
  } stats_;
  double clock_ = 0;
  double now_ = 0;  ///< when the frames being run were due, in seconds of the steady clock, as of now
  int frameCounter_ = 0;
  Bytes tablePrg_, tableMod_;  ///< the open table's files, for a table of its own per game
  bool recordingSaved_ = false;  ///< the open table's game has been kept
  // A recording being played: the table's keys come from it until its last frame.
  std::optional<encore::Recording> replay_;
  std::optional<encore::DreamsRecording> dreamsReplay_;  ///< or the Pinball Dreams game being played again
  std::optional<encore::IllusionsRecording> illusionsReplay_;  ///< or the Pinball Illusions game
  const std::vector<encore::Recording::Event>& replayEvents() const { return illusionsReplay_ ? illusionsReplay_->events : dreamsReplay_ ? dreamsReplay_->events : replay_->events; }
  u32 replayLength() const { return illusionsReplay_ ? illusionsReplay_->frames : dreamsReplay_ ? dreamsReplay_->frames : replay_->frames; }
  std::size_t replayNext_ = 0;  ///< its next event
  u32 replayFrame_ = 0;         ///< frames of it played
  bool replaying_ = false;
  bool fromReplay_ = false;     ///< the table is the recording's, until a game of one's own
  std::size_t nextReplay_ = 0;  ///< of AppOptions::replays
  // Filming (AppOptions::video): frames go to ffmpeg as they are drawn, a clip per recording.
  std::FILE* clip_ = nullptr;
  int clips_ = 0, clipWidth_ = 0, clipHeight_ = 0;
  std::vector<u8> clipFrame_;
  bool running_ = true;
  int illusionsRequest_ = 0;
  /// The tables' start-ups made in the background (the one asked for first), for the tables to open at once.
  struct IllusionsWarm {
    std::mutex mutex;
    std::condition_variable changed;
    bool ready[5]{};  // (by table 1 to 4)
    int wanted = 0;
    bool finished = false;
  };
  std::shared_ptr<IllusionsWarm> illusionsWarm_;
  bool sound_ = false;            ///< a sound card is playing the music
};

}  // namespace encore
