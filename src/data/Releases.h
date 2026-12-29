#pragma once
// The releases of the games this program knows by their contents, in one table, so that a new
// one is a few lines. A release is told apart by the SHA-256 of its files, never by their names:
// the same name is in every release of a game, and an installer, a disc image and an archive all
// hold the same files under other names.
//
// The engine reads each game's data at fixed addresses, so only a release it was written from
// can be played (`Status::Playable`). Another is still recognised by name, so that the player is
// told what they have and what is missing, instead of "wrong files".
#include <cstddef>
#include <string>
#include <vector>

namespace encore {

enum class Status {
  Playable,        ///< the engine reads this release
  RecognisedOnly,  ///< known, but not played (yet)
};

struct ReleaseFile {
  const char* path;     ///< where it goes inside the game's folder, forward slashes
  std::size_t size;
  const char* sha256;   ///< lowercase hex
  bool checked;         ///< false: found by its name beside the others, not by its contents
                        ///< (the 1994 game rewrites INTRO.MOD as part of its copy protection)
};

struct Release {
  const char* id;       ///< stable, for files and logs
  const char* title;    ///< for the player
  const char* game;     ///< Fantasies, Dreams, Illusions
  const char* folder;   ///< the game's folder in its own preferences ("FANTASY"), when playable
  Status status;
  std::vector<ReleaseFile> files;
};

/// Every release known, the playable ones first.
const std::vector<Release>& knownReleases();

}  // namespace encore
