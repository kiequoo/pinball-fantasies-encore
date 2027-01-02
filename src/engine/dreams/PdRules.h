#pragma once
// Pinball Dreams' rules (PD.EXE), rewritten: what the ball has hit, the scores, the event
// objects and the lamps. The state is PD.EXE's data segment, at its own addresses, and the
// tables' lists are read from it, so that the referee (tools/oracle/dreams.cpp) can compare
// the two byte for byte. Each routine says where it is in the program ("pd:306c").
//
// Nothing here knows how the ball moves: it is told where the ball is, in the collision map's
// dots, and which line of the map it crossed (docs/dreams.md).
#include <array>
#include <filesystem>
#include <utility>
#include <vector>

#include "core/Types.h"

namespace encore::dreams {

/// PD.EXE's data segment, and the lamps' colours from the segment before it.
struct PdMemory {
  static constexpr std::size_t kSize = 0x10000;
  std::array<u8, kSize> data{};
  Bytes colours;  ///< segment 070c
  u8 ballSpeed = 1;     ///< Deluxe's setting: gravity is 9 + 2 * (speed - 1) at a game's start (pd:1038)
  bool deluxe = false;  ///< from Pinball Dreams Deluxe's PD.EXE: a few of its tables' words are not 1993's
  bool pd2 = false;     ///< from Pinball Dreams 2's PD2.EXE (which is also `deluxe`: the same build): its own four tables

  static PdMemory load(const std::filesystem::path& exe);

  u8 b(u16 at) const { return data[at]; }
  u16 w(u16 at) const { return static_cast<u16>(data[at] | (data[static_cast<u16>(at + 1)] << 8)); }
  void b(u16 at, u8 v) { data[at] = v; }
  void w(u16 at, u16 v) {
    data[at] = static_cast<u8>(v);
    data[static_cast<u16>(at + 1)] = static_cast<u8>(v >> 8);
  }
};

/// PD.EXE as the engine reads it: 1993's as it is; Pinball Dreams Deluxe's put in the same layout
/// (re/genpd.py), by the places in the file the engine looks at.
Bytes legacyPdExe(const std::filesystem::path& exe);

/// (`pd2`: in Pinball Dreams 2's PD2.EXE, by the line-up of re/genpd2.py.)
/// Where 1993's data address, or code address, is in Pinball Dreams Deluxe's PD.EXE (the line-up the
/// shim is made from); -1 where it has none. For the referee, which runs Deluxe's own program.
int deluxeDataAddress(u16 at, bool pd2 = false);
int deluxeCodeAddress(u16 at, bool pd2 = false);
/// The other way round, for a word of Deluxe's memory that is an address: 1993's, or -1.
int legacyDataAddress(u16 at, bool pd2 = false);
int legacyCodeAddress(u16 at, bool pd2 = false);

/// What Pinball Dreams 2's set-up of a table (0 to 3) writes, as words at 1993's places (re/genpd2setup.py), and the value
/// it writes at one place.
const std::vector<std::pair<u16, u16>>& pd2SetupWords(int table);
u16 pd2SetupWord(int table, u16 at);

/// The places in the data segment that are named outside the rules.
namespace at {
constexpr u16 tableNumber = 0x9bdf;  ///< 0 Ignition
constexpr u16 ballX = 0x9c4a, ballY = 0x9c4c;
constexpr u16 mapEvent = 0x9c14;  ///< the number on the line just crossed, FFh none
constexpr u16 ballHeld = 0x8f6d;  ///< a hole has the ball
constexpr u16 lockPending = 0x8f61, ballLocked = 0x8f62;
constexpr u16 bonusHeld = 0x8f6f, extraBall = 0x8f6e, multiplier = 0x8f71;
constexpr u16 soundRequest = 0x8769;  ///< the effect asked for, FFh none
/// Where a hole gives the ball out and how fast: the places in quarters of a map dot, the
/// speeds in 1024ths of a dot a step.
constexpr u16 releaseX = 0x9c27, releaseY = 0x9c2a, releaseVx = 0x9c2e, releaseVy = 0x9c30;
constexpr u16 playerIndex = 0x64de, playerCount = 0x64df, playerRecord = 0x64e0, playerBit = 0x64e2;
constexpr u16 players = 0x89b8;  ///< eight records
constexpr u16 playerSize = 0x98;
constexpr u16 score = 0, bonus = 8;  ///< in a player's record: BCD, the low byte first
constexpr u16 hitRects = 0x64f3, lanesA = 0x64f5, lanesB = 0x64f7;  ///< point at the lists
constexpr u16 holes = 0x9c19;                                        ///< points at the list by map event
constexpr u16 eventTop = 0x6563, eventStack = 0x8fa8;
constexpr u16 lampColours = 0x8e9c, lampCount = 0x8e96;  ///< three bytes a lamp, from colour 40h
constexpr u16 clock = 0x9bb8;
}  // namespace at

class PdRules {
 public:
  explicit PdRules(PdMemory& memory) : m(memory) { line_.fill(' '); }

  /// The table's lists and lamps (pd:07a9 or 0901, and pd:0e08), and the first player. The
  /// table is PD.EXE's number: 0 Ignition, 1 Steel Wheel.
  void setup(int table = 0);
  void newGame();  ///< what a table does at the start of a game beyond its set-up (pd:4338)
  /// The ball gone up onto the ramps or come down, which have their own things to hit (pd:2183).
  void setLevel(bool upper);
  /// Whose turn it is, from 0.
  void setPlayer(int player);
  /// A frame of play (pd:1476, without what only draws): the ball's place and the line it
  /// crossed are in ballX, ballY and mapEvent.
  void frame();
  /// Whether the frame's end waits on a countdown, which takes frames of its own: nothing
  /// else of the rules runs until it is over (the program stands in a loop of its own).
  bool busy() const { return counting_ != 0; }
  /// What the display shows: a line of twenty characters, in the program's codes.
  using Line = std::array<u8, 20>;
  const Line& line() const { return line_; }
  /// The display's turn of a frame, which frame() takes itself (pd:2c65): the message running,
  /// else after a while without score the table's own texts, else the player and the score.
  /// Called alone, with no game on, for those texts.
  void display();
  /// The ball put at its start, in the plunger's lane (pd:1b23).
  void toStart();
  /// A new ball (pd:1b57): what does not carry over from the last is put right.
  void newBall();
  /// The same, and before it everything a player's turn starts from (pd:0fe0): the targets
  /// standing again, the objects and their timers as they were, a lamp picked at random, and
  /// the player's own lamps lit. A ball served while another is locked wants newBall alone.
  void resetBall();
  int resetLamps = 0;  ///< the lamps' frames pd:0fe0 moves them (one for each standing target it puts up)
  /// A locked ball given back, in place of the one that has drained (pd:189b). It stays held
  /// until ballHeld and lockPending are cleared.
  void releaseLocked();
  /// Whether there is something to hit where the ball's middle is.
  bool touches(int x, int y) const;

  /// What the game's flow between balls does with the rules' memory and display (pd:1639 on, pd:2f7a):
  /// the text at a place in PD.EXE's data, a BCD number, a sum, the lamps' turn, the lights of the
  /// player out, and one step of a count on the display (true at its end).
  void showTextAt(u16 text) { showText(text); }
  void showNumberAt(u16 bcd, unsigned column, unsigned bytes) { showNumber(bcd, column, bytes); }
  /// The table's four best scores, as the program keeps them (pd:86d5 + 24h * table: a name of three letters
  /// and six bytes of digits, the first the highest, four times), set from these.
  void setBestScores(int table, const std::array<std::array<u8, 3>, 4>& names, const std::array<std::array<u8, 12>, 4>& digits);
  /// The lines of the best scores' text (pd:0e45): each name, and the score right-aligned.
  void bestScoresText();
  /// What the game over's set-up does to the rest (pd:1931): the objects' flags, the ball number, the lamps' draw flags.
  void attractBegin();     ///< pd:01d1's set-up
  void scrollStep(int by) { scrollBy(by); }  ///< the screen's scroll moved by this much (pd:13fa, pd:1467)
  void attractFrame();     ///< pd:03ce
  void gameOverReset();
  void clearLocks();
  void clearObjectFlags();  ///< pd:1c48
  void tiltBegins();        ///< what the tilt's state does first (pd:126d)
  void tiltFrame();         ///< and a frame of its loop that is not the ball's
  void addBcdTo(u16 to, u16 from) { addBcd(to, from); }
  /// The millions' adder (pd:42b6): the same sum, but it leaves the idle texts' wait as it was.
  void addBcdQuietly(u16 to, u16 from) {
    const u16 wait = m.w(0x654c);
    addBcd(to, from);
    m.w(0x654c, wait);
  }
  void lampsFrame() { ++lampFrames; lamps(); }
  /// Deluxe's serve loop moves the lamps along as a flipper has asked, which 1993's only does in the rules' frame.
  void rotateInLane() { rotateLamps(); }
  int lampFrames = 0;  ///< how often the lamps have been moved (for the referee)
  void lampsOut() { lampsOffPlayer(); }
  bool countStep() { return countdownStep(); }
  void blankDisplay() { line_.fill(' '); }

 private:
  u8 bit() const { return m.b(at::playerBit); }
  void updateTexts();                                    // pd:3962
  bool message(u16 message, bool starting);              // pd:2d49, pd:2d51: false once over
  void showText(u16 text);                               // pd:2eb3
  void showNumber(u16 bcd, unsigned column, unsigned bytes);  // pd:2f30
  void put(unsigned column, u8 c);                       // pd:2a9e
  void addBcd(u16 to, u16 from);  // pd:422b
  void standTargetsUp(u16 rects);  // pd:1ae8
  void lampsOffPlayer();           // pd:1c1b
  void resetObjects();             // pd:1c6c
  void pickRandomLamp();           // pd:3336
  void stopTimers();               // pd:2c4f
  void lampsOfPlayer();            // pd:1d67

  void objectTimers();                        // pd:2c17
  void hitRects();                            // pd:306c
  void lanes(u16 list, u8 sound);             // pd:3121, pd:3119
  void lightHit();                            // pd:316d
  void markHit();                             // pd:3188
  void addHitScore();                         // pd:31c0
  void mapEvent(u8 code);                     // pd:3212
  void groupTick();                           // pd:3362
  void runEvents();                           // pd:33b3
  void finishFrame();                         // the rest of pd:1476, after the events
  void beginCountdown();                      // pd:3f53
  bool countdownStep();                       // pd:3fc1
  void countObject(u16& di);                  // pd:34f5
  void offerMessage(u16 di, u16 message);     // pd:34d7
  void runEvent(u16 object);                  // pd:3a38
  u16 pushEvent(u16 di);                      // pd:3a4f
  bool handle(u16 handler, u16 di);           // the routine at an object's +16h: true when done
  bool roulette();                            // pd:3e71
  void lamps();                               // pd:2c01
  void blinkLamps();                          // pd:3556
  void updateLamps();                         // pd:35b8
  void scrollBy(int by);
  void attractScrollTo();
  void attractLamps();
  void lampColour(u16 lamp, u16 from);        // pd:418e, pd:41bf
  void lampChains();                          // pd:36a2
  void lampRows();                            // pd:374c
  void targetsDone();                         // pd:3790
  void groupDone();                           // pd:37d3
  void clearTargets();                        // pd:382f
  void blinkGroup();                          // pd:385b
  void rotateLamps();                         // pd:38aa
  void standingTargets();                     // pd:38e5
  void holdBall();                            // pd:3915
  void clearHits();                           // pd:2bcc

  PdMemory& m;
  Line line_{};
  u16 counting_ = 0;  ///< the object whose countdown is running
  int wait_ = 0;      ///< frames still to stand, once it has counted down
};

}  // namespace encore::dreams
