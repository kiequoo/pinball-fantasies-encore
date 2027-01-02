#pragma once
// Where the tests find the game's files: ENCORE_DATA, or the FANTASY folder beside the project.
// None of them is in the repository: without them the tests that need them are skipped, unless
// ENCORE_REQUIRE_DATA is set (as CI does with the games' files, docs/building.md), when the table files missing, and
// Pinball Dreams' too (ENCORE_DREAMS), fail the run instead.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "data/GameVersion.h"

namespace test {
inline std::filesystem::path gameDir() {
  if (const char* d = std::getenv("ENCORE_DATA")) return d;
  return std::filesystem::path(ENCORE_SOURCE_DIR) / ".." / ".." / "FANTASY";
}

/// The game's files of the supported version that are missing or not that version: all of them,
/// or only the tables' (TABLE1.PRG ... TABLE4.MOD, all a game or a recording needs; the menu's
/// INTRO.PRG and MOD2.MOD are left out).
inline std::vector<std::string> missingGameFiles(bool menuToo) {
  auto bad = encore::unsupportedGameFiles(gameDir());
  if (!menuToo)
    std::erase_if(bad, [](const std::string& name) { return name == "INTRO.PRG" || name == "MOD2.MOD"; });
  return bad;
}
inline bool haveTables() { return missingGameFiles(false).empty(); }

/// Where the tests find Pinball Dreams' files: ENCORE_DREAMS (the Dreams tests skip without it).
inline std::filesystem::path dreamsDir() {
  const char* d = std::getenv("ENCORE_DREAMS");
  return d ? std::filesystem::path(d) : std::filesystem::path();
}
inline bool haveDreams() {
  const auto dir = dreamsDir();
  std::error_code ec;
  return !dir.empty() && std::filesystem::exists(dir / "PD.EXE", ec);
}
/// Where the tests find Pinball Dreams 2's files: ENCORE_DREAMS2 (its tests skip without it).
inline std::filesystem::path dreams2Dir() {
  const char* d = std::getenv("ENCORE_DREAMS2");
  return d ? std::filesystem::path(d) : std::filesystem::path();
}
inline bool haveDreams2() {
  const auto dir = dreams2Dir();
  std::error_code ec;
  return !dir.empty() && std::filesystem::exists(dir / "PD2.EXE", ec);
}
/// Where the tests find Pinball Illusions' files: ENCORE_ILLUSIONS (the Illusions tests skip without it, and CI requires it).
inline std::filesystem::path illusionsDir() {
  const char* d = std::getenv("ENCORE_ILLUSIONS");
  return d ? std::filesystem::path(d) : std::filesystem::path();
}
inline bool haveIllusions() {
  const auto dir = illusionsDir();
  std::error_code ec;
  return !dir.empty() && std::filesystem::exists(dir / "ILLUSION.EXE", ec);
}
inline bool haveMenu() { return missingGameFiles(true).empty(); }
}  // namespace test
