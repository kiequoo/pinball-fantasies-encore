// encore-illusions-native <snapshot> [--frames n] [--keys <frame>:<scancode>,...] [--png file]: Pinball Illusions run by the engine alone,
// from a snapshot of the machine (ENCORE_SNAPSHOT), with no machine: what the original has that is not ours is listed as missing.
#include <string>
#include <vector>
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
    unsigned long nowFrame = 0;
    engine.onMusic = [&](const encore::illusions::MusicRequest& r) { if (std::getenv("ENCORE_MUSICLOG")) std::fprintf(stderr, "music request f%lu: tune %u set %u%s\n", nowFrame, r.tune, r.set, r.over ? " (a jingle over the music)" : ""); };
    for (unsigned long f = 0; f < frames; f++) {
      nowFrame = f;
      for (auto [it, end] = keys.equal_range(f); it != end; ++it) engine.key(static_cast<encore::u8>(it->second));
      engine.frame();
      if (const char* dump = std::getenv("ENCORE_DUMPFRAMES")) {  // ENCORE_DUMPFRAMES=<prefix>:<every n frames>: the indexed picture (w, h as 32-bit, then the bytes) for the art's work
        const unsigned long every = std::strtoul(std::strchr(dump, ':') ? std::strchr(dump, ':') + 1 : "100", nullptr, 10);
        if (every && f % every == 0) {
          const auto ix = engine.indexed();
          std::fprintf(stderr, "frame %lu: start %zu pitch %u\n", f, engine.vga().startAddress(), static_cast<unsigned>(engine.vga().crtc[0x13]));
          const std::string name = std::string(dump, std::strchr(dump, ':') ? static_cast<std::size_t>(std::strchr(dump, ':') - dump) : std::strlen(dump)) + std::to_string(f) + ".ix";
          if (std::FILE* o = std::fopen(name.c_str(), "wb")) {
            const int wh[2] = {ix.width, ix.height};
            std::fwrite(wh, 4, 2, o);
            std::fwrite(ix.index.data(), 1, ix.index.size(), o);
            std::fclose(o);
          }
        }
      }
      { static unsigned long lastKicks = 0, kickFrames = 0, kickTotal = 0; const auto k = engine.space().kicks; if (k != lastKicks) { kickFrames++; kickTotal += k - lastKicks; lastKicks = k; } if (f + 1 == frames || engine.over()) if (std::getenv("ENCORE_KICKLOG")) std::fprintf(stderr, "kicks %lu in %lu frames (%lu kick frames)\n", kickTotal, f + 1, kickFrames); }
      if (std::getenv("ENCORE_MUSICLOG")) {  // the words the game's sound routine (9dc7) reads to pick music: f5be (CD track), f5c2 (request), f5c6, f5c8 (tune, set)
        static unsigned short last[4] = {0xffff, 0xffff, 0xffff, 0xffff};
        auto& m = engine.space();
        const unsigned short now[4] = {m.w(0xf5be), m.w(0xf5c2), m.w(0xf5c6), m.w(0xf5c8)};
        if (std::memcmp(now, last, sizeof now)) { std::fprintf(stderr, "music f%lu: f5be=%04x f5c2=%04x f5c6=%04x f5c8=%04x\n", f, now[0], now[1], now[2], now[3]); std::memcpy(last, now, sizeof now); }
      }
      if (const char* wl = std::getenv("ENCORE_WLOG")) {  // the words of the world (+0xd00 to +0xf00) that changed since the last frame, from frame WLOG on
        static std::vector<unsigned short> prev; static bool first = true;
        const unsigned long from = std::strtoul(wl, nullptr, 10);
        if (f >= from) {
          auto& m = engine.space(); const unsigned W = m.d(0x14);
          std::vector<unsigned short> now; for (unsigned i = 0xd00; i < 0xf00; i += 2) now.push_back(m.w(W + i));
          if (!first) for (std::size_t i = 0; i < now.size(); i++) if (now[i] != prev[i]) std::fprintf(stderr, "f%lu W+%x %04x -> %04x\n", f, 0xd00 + 2 * static_cast<unsigned>(i), prev[i], now[i]);
          prev = now; first = false;
        }
      }
      if (std::getenv("ENCORE_STATELOG")) { static unsigned last = 99; const unsigned st = engine.space().w(0xcbcc); if (st != last) { std::fprintf(stderr, "frame %lu state %u\n", f, st); last = st; } }
      if (engine.over()) { std::fprintf(stderr, "over at frame %lu\n", f); frames = f + 1; break; }
    }
    if (std::getenv("ENCORE_SCORELOG")) {
      auto& m = engine.space(); const unsigned W = m.d(0x14);
      for (unsigned i = 0; i < 4; i++) std::fprintf(stderr, "best%u: %04x %08x  bytes:", i, m.w(W + 0xcfc + i * 10 + 4), m.d(W + 0xcfc + i * 10 + 6));
      std::fprintf(stderr, "\n");
      for (unsigned i = 0; i < 40; i++) std::fprintf(stderr, "%02x ", m.b(W + 0xcfc + i));
      std::fprintf(stderr, "\nscore p1 bytes:"); for (unsigned i = 0; i < 22; i++) std::fprintf(stderr, " %02x", m.b(W + 0xd7a + i)); std::fprintf(stderr, "\n");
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
