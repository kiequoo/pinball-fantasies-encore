#pragma once
// What a Pinball Dreams table brings to the Fantasies engine, read from the player's own copy
// of Pinball Dreams: its picture, flippers, ball, sounds and maps. Party Land is loaded as ever
// (DreamsTable), and these put in the place of its own.
#include <array>
#include <filesystem>
#include <vector>

#include "core/Types.h"
#include "engine/dreams/PdPhysics.h"
#include "engine/dreams/PdRules.h"
#include "engine/view/TableScreen.h"

namespace encore {

class Engine;

class DreamsData {
 public:
  /// Reads PD.EXE, the table's picture and maps, and PDTIT.VGA from `dir`. The table is PD.EXE's
  /// number for it: 0 Ignition, 1 Steel Wheel. Throws DataError.
  static DreamsData load(const std::filesystem::path& dir, int table = 0);
  int table() const { return table_; }
  bool pd2() const { return pd2_; }  ///< from Pinball Dreams 2's folder: the table is one of its four

  /// The table's music (LEVELn.MOD), and what PD.EXE plays of it for each thing it asks for.
  struct Sounds {
    std::array<u8, 18> jingles{};  ///< a jingle's place in the module
    std::array<u8, 8> tunes{};     ///< a tune's
    std::array<u8, 19> effects{};  ///< an effect's sample
    u8 mainTune = 0;               ///< the place played between balls
    u16 period = 0;                ///< the period the effects are played at
  };
  const Sounds& sounds() const { return sounds_; }
  const Bytes& music() const { return music_; }

  /// PD.EXE's display is sixteen segments to a letter (pd:2a9e), each a few dots of a cell 16 across
  /// and 22 down, and each letter says for every segment whether it is lit (0ffh) or not (0feh).
  /// A letter is indexed by its character less 2fh, a space being the first.
  struct Segments {
    struct Dot { u8 x, y; };
    std::array<std::vector<Dot>, 16> dots;
    std::vector<std::array<u8, 16>> letters;
  };
  /// What the table's lamps are: a lamp is a colour of the picture (from 40h), and is lit when the video card has it at the lit
  /// values PD.EXE keeps for it rather than the unlit ones. `areas` is the playfield's dots, the lamp (from 1) each belongs to
  /// or 0; `unlit` and `lit` are three bytes (6 bits each) for every lamp.
  struct Lamps {
    int table = 0;  ///< 0 Ignition, 1 Steel Wheel, 2 Beat Box, 3 Nightmare
    Bytes areas, unlit, lit;
  };
  const Segments& segments() const { return segments_; }
  /// The table's lamps, for its redrawn pictures.
  const Lamps& lamps() const { return lamps_; }
  /// The picture in Party Land's size, 320 by 576.
  const Bytes& picture() const { return picture_; }
  /// PD.EXE's data as loaded, for the rules and the ball.
  const dreams::PdMemory& memory() const { return memory_; }
  /// The ball's maps: what PD.EXE holds in their segment, and the table's files for the two
  /// levels (the upper empty where there are no ramps).
  const Bytes& mapSegment() const { return mapSegment_; }
  const Bytes& lowerMap() const { return lowerMap_; }
  const Bytes& upperMap() const { return upperMap_; }
  /// The table's 256 colours, 6 bits a part, as the video card takes them (the lamps' are changed as the rules light them).
  const std::array<u8, 768>& palette() const { return palette_; }
  /// What hides a ball under it on the lower level (one bit a dot, 40 bytes a row, in Party Land's 576 rows), empty without ramps.
  const Bytes& cover() const { return cover_; }
  /// Ignition's ball, in its own colours.
  const BallSprite& ball() const { return ball_; }
  /// The plunger's own picture (a coil spring), 9 by 22 dots, drawn where PD.EXE's sprite list has it.
  const BallSprite& plunger() const { return plunger_; }
  /// Ignition's own pictures of its flippers, left then right, each from at rest to raised.
  const std::vector<std::vector<TableScreen::Bat>>& bats() const { return bats_; }
  /// Where a flipper turns about, in Dreams' dots (x, and y from the top of the picture), found
  /// from its pictures: PD.EXE draws it as five of them and has no axis of its own to read.
  std::array<int, 2> flipperAxis(int side) const { return axes_.at(static_cast<std::size_t>(side)); }

 private:
  int table_ = 0;
  bool pd2_ = false;
  Bytes picture_;
  Lamps lamps_;
  std::array<u8, 768> palette_{};  ///< 6 bits a part, as the video card takes them
  dreams::PdMemory memory_;
  BallSprite ball_, plunger_;
  Sounds sounds_;
  Bytes music_;
  Bytes title_;                         ///< PDTIT.VGA: the four tables' banners, one under another
  std::array<u8, 768> titleColours_{};  ///< and their colours, 6 bits a part
  Bytes mapSegment_, lowerMap_, upperMap_;
  Bytes cover_;  ///< what of the picture hides a ball under it, empty without ramps
  std::vector<std::vector<TableScreen::Bat>> bats_;
  std::array<std::array<int, 2>, 2> axes_{};
  Segments segments_;
};

}  // namespace encore
