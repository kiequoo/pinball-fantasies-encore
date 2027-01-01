#pragma once
// What the app asks of a table it is playing, whatever the table is made of: Pinball Fantasies'
// (TableGame, Party Land and its brothers) or Pinball Dreams' own (DreamsGame). The app holds one
// of these, gives it keys and frames, and draws and listens to it.
#include <string>
#include <string_view>
#include <optional>
#include <vector>

#include "core/Keys.h"
#include "core/PadMap.h"
#include "engine/Values.h"
#include "engine/audio/MusicDriver.h"
#include "engine/game/Recording.h"
#include "gfx/DotBoard.h"
#include "gfx/HdLayer.h"
#include "gfx/Palette.h"
#include "engine/view/TableScreen.h"
#include "game/Config.h"

namespace encore {

struct DreamsRecording;
struct IllusionsRecording;

class PlayableTable {
 public:
  virtual ~PlayableTable() = default;

  virtual void key(Key key, bool down) = 0;
  /// One frame of the game: a sixtieth of a second of it.
  virtual void frame() = 0;
  /// The music is taken from this recording instead of the sound card's playing (none: the card's again).
  virtual void playBack(const Recording* recording) = 0;

  /// No game is being played: the table waits for one.
  virtual bool waiting() const = 0;
  /// Whether this key, pressed now, would start a game.
  virtual bool startsGame(Key key) const = 0;
  virtual bool paused() const = 0;
  /// The table was left: back to the menu.
  virtual bool left() const = 0;
  virtual bool askingQuit() const = 0;
  /// Initials are being typed for a best score.
  virtual bool askingName() const = 0;

  virtual BoardGame boardGame() const = 0;
  virtual u8 litDot() const = 0;
  virtual u8 unlitDot() const = 0;

  /// The options as they now are, the ones changed while paused among them; true once after each change.
  virtual Options options() const = 0;
  virtual bool optionsChanged() = 0;
  virtual HighScores highScores() const = 0;
  virtual bool highScoresChanged() = 0;
  /// What a game started from this table takes over from it.
  virtual Recording::Carry carryOver() const = 0;
  virtual const Recording& recording() const = 0;
  /// A Pinball Dreams table's game as it is played (engine/dreams/DreamsRecording.h); the others have none.
  virtual const DreamsRecording* dreamsRecording() const { return nullptr; }
  /// A Pinball Illusions game, once it is over (engine/illusions/IllusionsRecording.h); the others have none.
  virtual const IllusionsRecording* illusionsRecording() const { return nullptr; }
  /// The games that have ended on this table since this was last asked, each as the recording has it (with every player's
  /// `names` when the long list is on). A recording keeps the first game only; a Pinball Dreams table plays one after another.
  virtual std::vector<Recording::Game> takeFinishedGames() { return {}; }
  /// Whether the game on the table is being played with a cheat that makes it easier (the long list has no place for it).
  virtual bool playedWithCheats() const { return false; }
  /// The long list's floor for the games to come (a table that plays several, which is Pinball Dreams'; the others are made again for each).
  virtual void setLongFloor(const std::optional<Bcd>&) {}
  /// What has happened on the table since this was last asked.
  virtual Feel takeFeel() = 0;

  /// The names the display's prompts use for the buttons: padText, or the player's own choice.
  virtual PadStyle buttons() const = 0;

  /// The screen: 320 across and this many rows, each dot one of 256 colours.
  virtual int screenHeight() const = 0;
  /// Across (320, except where a table's picture is wider) and the rows of the picture the display takes (a table that draws its own display in the picture: 0).
  virtual int screenWidth() const { return 320; }
  virtual int displayRows() const { return TableScreen::kDisplayRows; }
  /// The rows of the display's strip before its first row of dots (the strip's last `displayRows()` rows of the frame).
  virtual int displayGap() const { return TableScreen::kDisplayGap; }
  virtual int viewRows() const = 0;
  /// The display's rows are a grid of dots on every second dot (the renderer draws them round); false when they are
  /// drawn dot by dot, as Pinball Dreams' sixteen segments are, and are shown as they are.
  virtual bool dotGridDisplay() const { return true; }
  /// `hd`: also what the pictures drawn again at high resolution need (gfx/HdLayer.h).
  virtual void draw(u8* frame, Rgb* colours, HdFrame* hd = nullptr) const = 0;
  virtual std::vector<Cutout> flipperPictures() const = 0;
  virtual std::vector<bool> flipperIsLeft() const = 0;
  virtual Cutout ballPicture() const = 0;
  /// Says something on the display, as the pause's options do when one is changed.
  virtual void say(std::string_view text) = 0;
  /// The lamps as the game has them (0), all lit (1) or all out (2): for looking at the artwork.
  virtual int lamps() const = 0;

  /// The next of the sound, for the sound card (48000 a second, left and right), from its thread.
  virtual void sound(float* out, int frames) = 0;
  /// With no sound card, a frame's worth of the music is played to nobody instead.
  virtual void noSound() = 0;
  /// The moment the next frame belongs to, in seconds of the steady clock.
  virtual void stampSound(double seconds) = 0;
  virtual MusicDriver& music() = 0;

  // What the viewer sets, which is not the game's: drawn, never played.
  u8 offeredLetter = 0;      ///< a letter offered for the next initial, shown where it will go (0 none)
  PadStyle padText = PadStyle::Keys;  ///< the display's prompts name a controller's buttons rather than keys
  bool ballTrail = true;
  bool dotMatrixTop = false;      ///< the display above the table
  bool displaySideways = false;   ///< the display beside the table
  bool menuShown = false;         ///< a controller's pause menu is open over the table
  bool silent = false;            ///< plays, but hands out silence
};

}  // namespace encore
