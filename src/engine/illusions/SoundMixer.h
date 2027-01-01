#pragma once
// The table's sound effects: the samples the game asks for (IllusionsEngine's onSound) mixed into 8-bit mono at the rate the original's sound driver
// ran the card at (16129 a second). The samples are signed bytes in the program's memory, a few thousand long, played once.
#include <algorithm>
#include <vector>

#include "../Values.h"
#include "IllusionsEngine.h"

namespace encore::illusions {

class SoundMixer {
 public:
  static constexpr unsigned kRate = 16129;

  /// A request of the game (the sample is copied out of its memory now).
  void add(Space& m, const SoundRequest& r) {
    if (r.kind != 0 || r.length == 0 || r.length > 0x20000) return;
    Voice v;
    v.volume = std::min<u32>(m.w(r.record + 6), 64);
    v.data.resize(r.length);
    for (u32 i = 0; i < r.length; i++) v.data[i] = m.sb(r.data + i);
    if (voices_.size() >= 8) voices_.erase(voices_.begin());
    voices_.push_back(std::move(v));
  }

  /// The next video frame's samples (kRate / the frames a second: the original's seventy, or the Amiga's fifty or sixty).
  std::vector<u8> frame(double hz = 70.0) {
    due_ += static_cast<double>(kRate) / hz;
    const int n = static_cast<int>(due_);
    due_ -= n;
    std::vector<u8> out(static_cast<std::size_t>(n), 128);
    for (int i = 0; i < n; i++) {
      int sum = 0;
      for (Voice& v : voices_)
        if (v.pos < v.data.size()) sum += v.data[v.pos++] * static_cast<int>(v.volume) / 64;
      out[static_cast<std::size_t>(i)] = static_cast<u8>(128 + std::clamp(sum, -128, 127));
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.pos >= v.data.size(); }), voices_.end());
    return out;
  }
  bool active() const { return !voices_.empty(); }

 private:
  struct Voice { std::vector<i8> data; std::size_t pos = 0; u32 volume = 64; };
  std::vector<Voice> voices_;
  double due_ = 0;
};

}  // namespace encore::illusions
