// encore-illusions-native <snapshot> [--frames n] [--keys <frame>:<scancode>,...] [--png file]: Pinball Illusions run by the engine alone,
// from a snapshot of the machine (ENCORE_SNAPSHOT), with no machine: what the original has that is not ours is listed as missing.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "core/Png.h"
#include "engine/illusions/IllusionsEngine.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::puts("usage: encore-illusions-native <snapshot> [--frames n] [--keys frame:scancode,...] [--png file]");
    return 2;
  }
  try {
    encore::illusions::IllusionsEngine engine(argv[1]);
    unsigned long frames = 1000;
    std::multimap<unsigned long, unsigned> keys;
    const char* png = nullptr;
    for (int i = 2; i + 1 < argc; i++) {
      if (!std::strcmp(argv[i], "--frames")) frames = std::strtoul(argv[i + 1], nullptr, 10);
      if (!std::strcmp(argv[i], "--png")) png = argv[i + 1];
      if (!std::strcmp(argv[i], "--keys"))
        for (const char* p = argv[i + 1]; *p;) {
          char* end = nullptr;
          const unsigned long at = std::strtoul(p, &end, 10);
          if (*end != ':') break;
          const unsigned long code = std::strtoul(end + 1, &end, 16);
          keys.insert({at, static_cast<unsigned>(code)});
          p = *end == ',' ? end + 1 : end;
        }
    }
    if (std::getenv("ENCORE_TOUCH")) engine.space().trackTouches();
    std::size_t sounds = 0;
    engine.onSound = [&](const encore::illusions::SoundRequest& r) {
      if (sounds++ < 6 && std::getenv("ENCORE_SOUNDLOG")) {
        std::fprintf(stderr, "sound kind %u rec:", r.kind);
        for (unsigned i = 0; i < 0x28; i++) std::fprintf(stderr, " %02x", engine.space().b(r.record + i));
        std::fprintf(stderr, "\n");
      }
    };
    for (unsigned long f = 0; f < frames; f++) {
      for (auto [it, end] = keys.equal_range(f); it != end; ++it) engine.key(static_cast<encore::u8>(it->second));
      engine.frame();
      { static unsigned long lastKicks = 0, kickFrames = 0, kickTotal = 0; const auto k = engine.space().kicks; if (k != lastKicks) { kickFrames++; kickTotal += k - lastKicks; lastKicks = k; } if (f + 1 == frames || engine.over()) if (std::getenv("ENCORE_KICKLOG")) std::fprintf(stderr, "kicks %lu in %lu frames (%lu kick frames)\n", kickTotal, f + 1, kickFrames); }
      if (std::getenv("ENCORE_STATELOG")) { static unsigned last = 99; const unsigned st = engine.space().w(0xcbcc); if (st != last) { std::fprintf(stderr, "frame %lu state %u\n", f, st); last = st; } }
      if (engine.over()) { std::fprintf(stderr, "over at frame %lu\n", f); frames = f + 1; break; }
    }
    std::fprintf(stderr, "%lu frames, %zu sounds asked for, %zu routines of the original missing\n", frames, sounds, engine.missing().size());
    for (const auto& [entry, n] : engine.missing()) std::fprintf(stderr, "  missing %x: %llu calls\n", entry, static_cast<unsigned long long>(n));
    if (const char* out = std::getenv("ENCORE_TOUCH")) {  // what was read before it was written, in runs (gaps up to 32 bytes joined)
      auto& t = engine.space().touched;
      std::FILE* f = std::fopen(out, "w");
      std::size_t total = 0, runs = 0;
      for (std::size_t i = 0; i < t.size();) {
        if (t[i] != 1) { i++; continue; }
        std::size_t start = i, end = i, gap = 0;
        for (; i < t.size() && gap <= 32; i++) { if (t[i] == 1) { end = i; gap = 0; } else gap++; }
        std::size_t n = 0;
        for (std::size_t k = start; k <= end; k++) n += t[k] == 1;
        total += n; runs++;
        if (f) std::fprintf(f, "%06zx %06zx %zu\n", start, end + 1, n);
      }
      if (f) std::fclose(f);
      std::fprintf(stderr, "read before written: %zu bytes in %zu runs\n", total, runs);
    }
    if (png) {
      const auto pic = engine.picture();
      encore::writeRgbPng(png, pic.rgb.data(), pic.width, pic.height);
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}
