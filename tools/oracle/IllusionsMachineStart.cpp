// What the original's start-up leaves of a Pinball Illusions table, made by running the original's program in the machine of the referee (tools/oracle): a development
// reference for the native start-up (src/engine/illusions/NativeStart), which the app uses (docs/illusions.md).
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <cstring>
#include <vector>

#include "IllusionsMachine.h"
#include "game/IllusionsPlayer.h"

namespace encore {
using u8 = std::uint8_t;
using u64 = std::uint64_t;

std::vector<u8> illusionsSnapshotMachine(const std::filesystem::path& folder, int table, const std::filesystem::path& cacheDir, int players) {
    if (players < 1 || players > 4) players = 1;
    if (table < 1 || table > 4) table = 1;
    // The program's own start-up (its files, its tables' pictures and sounds laid out in memory) is run by the machine, once, to the moment the first
    // ball waits for its plunger; from there our own routines play the table, with no machine (docs/illusions.md).
    std::vector<u8> snapshot;
    // (what the start-up made is kept in the cache folder, for this game file, so that the next time the table opens at once)
    std::error_code ec;
    const auto exeSize = std::filesystem::file_size(folder / "ILLUSION.EXE", ec);
    const auto cacheFile = cacheDir.empty() ? std::filesystem::path() : cacheDir / ("table" + std::to_string(table) + (players > 1 ? "p" + std::to_string(players) : std::string()) + ".snap");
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
      if (!std::getenv("ENCORE_NOREPLACE")) config.replace = {"pictureToPlanes", "compileStageA", "compileStageB", "pictureToMemory", "drawFrame64", "shiftedPlanes", "shiftedPlanesCounted", "changedBlocks", "columnsCopy", "paletteBlend", "spriteStrip", "paletteFade", "glyphToPicture", "pictureTwice", "measureFrameRate", "paletteOut", "patchPointers", "planesFromCard", "planesToCard", "animations", "areasStart", "ballFrameEmpty", "ballTakeOut", "flippers", "framesOfTime", "lampLists", "lampsOffAll", "matrixAnimations", "matrixBoth", "matrixClear", "matrixPicture", "matrixReset", "matrixScripts", "numberText", "objectHome", "objectSweep", "objectsHome", "objectsOut", "overlayRows", "paletteA", "regionsStartGame", "thingStart", "viewTarget", "modesFile", "tableFigures", "tableSettings", "tableProgram", "tableLoad", "clearBlock", "fillBlock", "clearAndFill", "blocksA", "blocksB", "fileAt2791f", "fontFiles", "fontExpand", "fontsMade", "fonts", "memoryStart", "lastColours", "tableStart", "screenStart", "objectAreas", "objectsSetup", "maskFiles", "lightsStart", "figuresSet", "flipperStart", "flipperBlocks", "flipperFrames", "tableNumber", "rowPlaces", "mainPart", "paletteFromEs", "cardMode", "tableSettingsClear", "mainPart"};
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
          machine.key(machine.frame() + 1, static_cast<u8>(0x3a + players));  // (F1 to F4: that many players)
          machine.key(machine.frame() + 9, static_cast<u8>(0xba + players));
          pressed = true;
        }
      }
      if (const char* on = std::getenv("ENCORE_PLAYON")) {  // (a development aid: the original goes on playing, flippers mashed, so that ENCORE_CHECK sees more routines)
        machine.cpu.halted = false;  // (the snapshot stopped it)
        const u64 until = machine.frame() + std::strtoull(on, nullptr, 10);
        while (!machine.cpu.halted && machine.frame() < until) {
          machine.runToFrame(machine.frame() + 1);
          const u64 f = machine.frame() - 0;
          if (std::getenv("ENCORE_MUSICLOG")) {  // the words the sound routine (9dc7) reads to pick the music, when they change
            static unsigned short last[4] = {0xffff, 0xffff, 0xffff, 0xffff};
            const unsigned short now[4] = {static_cast<unsigned short>(machine.word(0xf5be)), static_cast<unsigned short>(machine.word(0xf5c2)), static_cast<unsigned short>(machine.word(0xf5c6)), static_cast<unsigned short>(machine.word(0xf5c8))};
            if (std::memcmp(now, last, sizeof now)) { std::fprintf(stderr, "music f%llu: f5be=%04x f5c2=%04x f5c6=%04x f5c8=%04x\n", static_cast<unsigned long long>(f), now[0], now[1], now[2], now[3]); std::memcpy(last, now, sizeof now); }
          }
          if (f % 40 == 10) machine.key(f + 1, 0x2a);
          if (f % 40 == 22) machine.key(f + 1, 0xaa);
          if (f % 40 == 16) machine.key(f + 1, 0x36);
          if (f % 40 == 28) machine.key(f + 1, 0xb6);
          if (f % 300 == 0) machine.key(f + 1, 0x1c);
          if (f % 300 == 12) machine.key(f + 1, 0x9c);
        }
      }
      snapshot = machine.snapshot;
      if (std::getenv("ENCORE_NATIVE_LOG")) { machine.hotSpots(); machine.profileReport(); machine.summary(); }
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

}  // namespace encore
