#include "engine/dreams/DreamsRecording.h"

#include <cstring>
#include <utility>

namespace encore {

namespace {

constexpr char kMagic[4u] = {'P', 'D', 'R', 'P'};

}  // namespace

Bytes DreamsRecording::save() const {
  Bytes out(kMagic, kMagic + 4u);
  const auto u8_ = [&](u8 v) { out.push_back(v); };
  const auto u32_ = [&](u32 v) { for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>(v >> (8 * i))); };
  const auto var = [&](u32 v) {  // seven bits at a time, low first
    while (v >= 0x80) {
      out.push_back(static_cast<u8>(v | 0x80));
      v >>= 7;
    }
    out.push_back(static_cast<u8>(v));
  };
  const auto bcd = [&](const Bcd& b) { out.insert(out.end(), b.digits.begin(), b.digits.end()); };
  u8_(static_cast<u8>(kFormat)), u8_(static_cast<u8>(kFormat >> 8));
  u8_(static_cast<u8>(table)), u8_(balls), u8_(ballSpeed), u8_(rules);
  u8_(amiga ? (ntsc ? 2 : 1) : 0);
  for (const HighScore& h : highScores) {
    bcd(h.score);
    out.insert(out.end(), h.name.begin(), h.name.end());
  }
  u32_(frames);
  u32_(static_cast<u32>(events.size()));
  u32 last = 0;
  for (const Recording::Event& e : events) {
    var(e.frame - last);
    last = e.frame;
    u8_(e.down() ? 1 : 0);
    u8_(static_cast<u8>(e.value));
  }
  u32_(static_cast<u32>(games.size()));
  for (const Recording::Game& g : games) {
    u32_(g.endFrame);
    u8_(g.abandoned);
    u8_(static_cast<u8>(g.scores.size()));
    for (const Bcd& s : g.scores) bcd(s);
    out.insert(out.end(), g.initials.begin(), g.initials.end());
  }
  if (longFloor) {  // (a trailer, so that a recording made without the long list is as it always was)
    u8_(1);
    bcd(*longFloor);
    for (const Recording::Game& g : games) {
      u8_(static_cast<u8>(g.names.size()));
      for (const auto& n : g.names) out.insert(out.end(), n.begin(), n.end());
    }
  }
  return out;
}

std::optional<DreamsRecording> DreamsRecording::load(ByteView data) {
  if (data.size() < 6 || std::memcmp(data.data(), kMagic, 4) != 0) return std::nullopt;
  std::size_t at = 4;
  bool ok = true;
  const auto u8_ = [&]() -> u8 {
    if (at >= data.size()) return ok = false, u8{0};
    return data[at++];
  };
  const auto le = [&](int n) {
    u32 v = 0;
    for (int i = 0; i < n; ++i) v |= u32{u8_()} << (8 * i);
    return v;
  };
  const auto var = [&]() {
    u32 v = 0;
    for (int shift = 0; shift < 35; shift += 7) {
      const u8 b = u8_();
      v |= u32{static_cast<u8>(b & 0x7f)} << shift;
      if (!(b & 0x80)) return v;
    }
    ok = false;
    return u32{0};
  };
  const auto bcd = [&]() {
    Bcd b;
    for (u8& d : b.digits) {
      d = u8_();
      if (d > 9) ok = false;
    }
    return b;
  };
  if (le(2) != kFormat) return std::nullopt;
  DreamsRecording r;
  r.table = u8_();
  r.balls = u8_();
  r.ballSpeed = u8_();
  r.rules = u8_();
  const u8 physics = u8_();
  r.amiga = physics != 0;
  r.ntsc = physics == 2;
  if (r.table > 7 || r.rules > 2 || physics > 2) return std::nullopt;
  for (HighScore& h : r.highScores) {
    h.score = bcd();
    for (u8& c : h.name) c = u8_();
  }
  r.frames = le(4);
  const u32 events = le(4);
  u32 frame = 0;
  for (u32 i = 0; i < events && ok; ++i) {
    Recording::Event e;
    frame += var();
    e.frame = frame;
    e.kind = u8_() ? Recording::Event::Kind::KeyDown : Recording::Event::Kind::KeyUp;
    e.value = u8_();
    if (e.value > static_cast<u32>(Key::Z)) return std::nullopt;
    r.events.push_back(e);
  }
  const u32 games = le(4);
  for (u32 i = 0; i < games && ok; ++i) {
    Recording::Game g;
    g.endFrame = le(4);
    g.abandoned = u8_() != 0;
    const u8 n = u8_();
    for (u8 j = 0; j < n && ok; ++j) g.scores.push_back(bcd());
    for (u8& c : g.initials) c = u8_();
    r.games.push_back(std::move(g));
  }
  if (ok && at < data.size()) {
    if (u8_() != 1) return std::nullopt;
    r.longFloor = bcd();
    for (Recording::Game& g : r.games) {
      const u8 n = u8_();
      for (u8 j = 0; j < n && ok; ++j) {
        std::array<u8, 3> name{};
        for (u8& c : name) c = u8_();
        g.names.push_back(name);
      }
    }
  }
  if (!ok || at != data.size()) return std::nullopt;
  return r;
}

std::string DreamsRecording::fileName(const std::string& when) const {
  std::string initials, score = "0";
  if (!games.empty()) {
    for (u8 c : games[0].initials) initials += c >= 'A' && c <= 'Z' ? static_cast<char>(c) : c == ' ' ? '_' : '\0';
    if (initials.find('\0') != std::string::npos) initials.clear();
    if (!games[0].scores.empty()) {
      const auto digits = games[0].scores[0].toAscii();
      score.assign(digits.begin(), digits.end());
      score.erase(0, score.find_first_not_of(' '));
    }
  }
  if (initials.empty()) initials = "---";
  return std::string("DREAMS-") + kTableCodes[table & 7] + "-" + initials + "-" + score + "-" + when + ".RPL";
}

}  // namespace encore
