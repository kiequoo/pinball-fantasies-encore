// encore-illusions-native <snapshot> [--frames n] [--keys <frame>:<scancode>,...] [--png file]: Pinball Illusions run by the engine alone,
// from a snapshot of the machine (ENCORE_SNAPSHOT), with no machine: what the original has that is not ours is listed as missing.
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <map>

#include "core/Png.h"
#include "engine/illusions/IllusionsEngine.h"
#include "engine/illusions/LampPictures.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::puts("usage: encore-illusions-native <snapshot> [--frames n] [--keys frame:scancode,...] [--png file]");
    return 2;
  }
  try {
    if (const char* lamps = std::getenv("ENCORE_LAMPS")) {  // ENCORE_LAMPS=<prefix>: the card's stage with every lamp off and on, written as <prefix>_off.bin and <prefix>_on.bin
      std::vector<unsigned char> snap;
      if (std::FILE* f = std::fopen(argv[1], "rb")) { unsigned char b[65536]; std::size_t n; while ((n = std::fread(b, 1, sizeof b, f)) > 0) snap.insert(snap.end(), b, b + n); std::fclose(f); }
      const auto pictures = encore::illusions::lampPictures(snap);
      std::size_t differ = 0;
      for (std::size_t i = 0; i < pictures.off.size(); i++) differ += pictures.off[i] != pictures.on[i];
      std::fprintf(stderr, "lamps: valid %d, %zu dots differ between off and on\n", pictures.valid() ? 1 : 0, differ);
      for (const char* which : {"off", "on"})
        if (std::FILE* o = std::fopen((std::string(lamps) + "_" + which + ".bin").c_str(), "wb")) { const auto& v = which[1] == 'f' ? pictures.off : pictures.on; std::fwrite(v.data(), 1, v.size(), o); std::fclose(o); }
    }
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
      if (std::getenv("ENCORE_FLIPLOG") && f % 50 == 0) {  // the flippers' records (kind, place, angle, turn) and the ball's object, for the HD sprites
        auto& m = engine.space();
        unsigned rec = m.d(m.d(0x14) + 0x28fe);
        for (int n = 0; n < 4; n++, rec += 0x1f7)
          std::fprintf(stderr, "f%lu flip%d kind %u x %u y %u a6 %u turn %d shown %u w10 %u w12 %u\n", f, n, m.b(rec), m.w(rec + 2), m.w(rec + 4), m.w(rec + 6), static_cast<short>(m.w(rec + 0x1a)), m.w(rec + 0x1f4), m.w(rec + 0x10), m.w(rec + 0x12));
        if (f == 0) for (unsigned i : {9u, 22u, 50u, 0u, 30u, 60u}) std::fprintf(stderr, "pic %u: %u %u %u %u\n", i, m.b(0x14e4e + i * 4), m.b(0x14e4f + i * 4), m.b(0x14e50 + i * 4), m.b(0x14e51 + i * 4));
        const unsigned world = m.d(0x14), count = m.w(world + 0xd32);
        for (unsigned i = 0; i < count && i < 8; i++) {
          const unsigned o = m.d(world + 0x1046 + i * 4);
          std::fprintf(stderr, "f%lu obj%u at %x: b0 %u b1 %u b9 %u x %d y %d (%d %d) shape %u\n", f, i, o, m.b(o), m.b(o + 1), m.b(o + 9), static_cast<short>(m.w(o + 0x12)), static_cast<short>(m.w(o + 0x14)), static_cast<short>(m.w(o + 0xe)), static_cast<short>(m.w(o + 0x10)), m.b(0xa311));
        }
      }
      if (const char* sf = std::getenv("ENCORE_BALLCAL")) {  // ENCORE_BALLCAL=<stage.raw>: where the ball's pixels are against its object's place (the card's picture against the stage, in a window round it)
        static std::vector<unsigned char> stageRaw;
        if (stageRaw.empty()) if (std::FILE* o = std::fopen(sf, "rb")) { stageRaw.resize(336u * 600u); if (std::fread(stageRaw.data(), 1, stageRaw.size(), o) != stageRaw.size()) stageRaw.clear(); std::fclose(o); }
        auto& m = engine.space();
        const auto& vga = engine.vga();
        const unsigned world = m.d(0x14);
        if (!stageRaw.empty() && m.w(world + 0xd32) >= 1) {
          const unsigned o = m.d(world + 0x1046);
          const int ox = static_cast<short>(m.w(o + 0x12)), oy = static_cast<short>(m.w(o + 0x14));
          int x0 = 999, x1 = -1, y0 = 999, y1 = -1, n = 0;
          for (int y = oy - 6; y < oy + 26; y++)
            for (int x = ox - 6; x < ox + 26; x++) {
              if (x < 0 || x >= 336 || y < 0 || y >= 600) continue;
              const unsigned char v = vga.planes[x & 3][((y + 64) * 84 + (x >> 2)) & 0xffff];
              if (v != stageRaw[static_cast<std::size_t>(y) * 336 + static_cast<std::size_t>(x)]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); n++; }
            }
          if (n > 0) std::fprintf(stderr, "ball f%lu obj %d,%d bbox %d..%d x %d..%d (w %d h %d n %d) rel x %d..%d y %d..%d\n", f, ox, oy, x0, x1, y0, y1, x1 - x0 + 1, y1 - y0 + 1, n, x0 - ox, x1 - ox, y0 - oy, y1 - oy);
        }
      }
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
    if (const char* stageFile = std::getenv("ENCORE_DUMPSTAGE")) {  // the whole stage as the card holds it (336 by 600 indexes, after the 64 rows above it), after the last frame
      const auto& vga = engine.vga();
      std::vector<unsigned char> out(336u * 600u);
      for (unsigned y = 0; y < 600; y++)
        for (unsigned x = 0; x < 336; x++) out[y * 336 + x] = vga.planes[x & 3][((y + 64) * 84 + (x >> 2)) & 0xffff];
      if (std::FILE* o = std::fopen(stageFile, "wb")) { std::fwrite(out.data(), 1, out.size(), o); std::fclose(o); }
      if (std::FILE* o = std::fopen((std::string(stageFile) + ".pal").c_str(), "wb")) {  // the card's palette as 8-bit colours
        std::vector<unsigned char> rgb(768);
        for (std::size_t i = 0; i < 768; i++) rgb[i] = static_cast<unsigned char>(engine.palette()[i] * 255 / 63);
        std::fwrite(rgb.data(), 1, rgb.size(), o);
        std::fclose(o);
      }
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
