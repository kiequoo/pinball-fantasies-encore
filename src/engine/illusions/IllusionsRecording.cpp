#include "engine/illusions/IllusionsRecording.h"

#include <cstring>

namespace encore {

namespace {
constexpr char kMagic[4u] = {'I', 'L', 'R', 'P'};
constexpr const char* kTableCodes[4] = {"CITYJAIL", "BABEWATCH", "XSPORTS", "VIKINGS"};
}  // namespace

Bytes IllusionsRecording::save() const {
  Bytes out(kMagic, kMagic + 4u);
  const auto u8_ = [&](u8 v) { out.push_back(v); };
  const auto le = [&](u64 v, int n) { for (int i = 0; i < n; ++i) out.push_back(static_cast<u8>(v >> (8 * i))); };
  const auto var = [&](u32 v) {  // seven bits at a time, low first
    while (v >= 0x80) { out.push_back(static_cast<u8>(v | 0x80)); v >>= 7; }
    out.push_back(static_cast<u8>(v));
  };
  le(kFormat, 2);
  u8_(static_cast<u8>(table)), u8_(balls), u8_(players), u8_(amiga ? (ntsc ? 2 : 1) : 0);
  out.insert(out.end(), scores.begin(), scores.end());
  le(frames, 4);
  le(score, 8);
  le(static_cast<u32>(events.size()), 4);
  u32 last = 0;
  for (const Recording::Event& e : events) {
    var(e.frame - last);
    last = e.frame;
    u8_(e.down() ? 1 : 0);
    u8_(static_cast<u8>(e.value));
  }
  return out;
}

std::optional<IllusionsRecording> IllusionsRecording::load(ByteView data) {
  if (data.size() < 6 || std::memcmp(data.data(), kMagic, 4) != 0) return std::nullopt;
  std::size_t at = 4;
  bool ok = true;
  const auto u8_ = [&]() -> u8 {
    if (at >= data.size()) return ok = false, u8{0};
    return data[at++];
  };
  const auto le = [&](int n) {
    u64 v = 0;
    for (int i = 0; i < n; ++i) v |= u64{u8_()} << (8 * i);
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
  if (le(2) != kFormat) return std::nullopt;
  IllusionsRecording r;
  r.table = u8_();
  r.balls = u8_();
  r.players = u8_();
  const u8 physics = u8_();
  r.amiga = physics != 0;
  r.ntsc = physics == 2;
  if (r.table > 3 || r.players < 1 || r.players > 4 || physics > 2) return std::nullopt;
  for (u8& b : r.scores) b = u8_();
  r.frames = static_cast<u32>(le(4));
  r.score = le(8);
  const u32 events = static_cast<u32>(le(4));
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
  if (!ok || at != data.size()) return std::nullopt;
  return r;
}

std::string IllusionsRecording::fileName(const std::string& when) const {
  return std::string("ILLUSIONS-") + kTableCodes[table & 3] + "-" + std::to_string(score) + "-" + when + ".RPL";
}

}  // namespace encore
