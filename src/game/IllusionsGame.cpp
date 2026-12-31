#include "game/IllusionsGame.h"

#include <algorithm>

namespace encore {

namespace {

/// The PC's set 1 scancode of a key (grey ones with 0x100 added), as the game's keyboard handler takes it.
unsigned pcCode(Key k) {
  switch (k) {
    case Key::ShiftLeft: return 0x2a;
    case Key::ShiftRight: return 0x36;
    case Key::ControlLeft: return 0x1d;
    case Key::ControlRight: return 0x11d;
    case Key::AltLeft: return 0x38;
    case Key::AltRight: return 0x138;
    case Key::Space: return 0x39;
    case Key::ArrowDown: return 0x150;
    case Key::ArrowUp: return 0x148;
    case Key::ArrowLeft: return 0x14b;
    case Key::ArrowRight: return 0x14d;
    case Key::Enter: return 0x1c;
    case Key::F1: return 0x3b;
    case Key::F2: return 0x3c;
    case Key::F3: return 0x3d;
    case Key::F4: return 0x3e;
    case Key::F5: return 0x3f;
    case Key::F6: return 0x40;
    case Key::F7: return 0x41;
    case Key::F8: return 0x42;
    case Key::Z: return 0x2c;
    case Key::X: return 0x2d;
    case Key::C: return 0x2e;
    case Key::M: return 0x32;
    default: return 0;
  }
}

}  // namespace

IllusionsGame::IllusionsGame(const std::vector<u8>& snapshot, const Setup& setup)
    : engine_(snapshot), options_(setup.options), best_(setup.highScores) {
  engine_.onSound = [this](const illusions::SoundRequest& r) { mixer_.add(engine_.space(), r); };
  const auto pic = engine_.indexed();
  width_ = pic.width;
  height_ = pic.height;
  if (!setup.music.empty() && music_.load(setup.music)) {
    music_.holdOnStop = true;
    music_.start();
    hasMusic_ = true;
  }
}

void IllusionsGame::key(Key key, bool down) {
  if (down && key == Key::Escape) {  // the pause, and from it the question whether to leave
    if (!paused_) { paused_ = true; asking_ = false; if (hasMusic_) music_.stop(); }
    else if (!asking_) asking_ = true;
    else asking_ = false;
    return;
  }
  if (down && key == Key::P) { paused_ = !paused_; asking_ = false; if (hasMusic_) { if (paused_) music_.stop(); else music_.start(); } return; }
  if (paused_) {
    if (asking_ && down && key == Key::Enter) left_ = true;
    else if (down && !asking_) { paused_ = false; if (hasMusic_) music_.start(); }
    return;
  }
  const unsigned code = pcCode(key);
  if (!code) return;
  if (code & 0x100) engine_.key(0xe0);
  engine_.key(static_cast<u8>((code & 0x7f) | (down ? 0 : 0x80)));
}

void IllusionsGame::frame() {
  if (paused_ || left_) return;
  // the original's frames are seventy a second, ours sixty
  due_ += 70.0 / 60.0;
  while (due_ >= 1 && !left_) {
    due_ -= 1;
    try {
      engine_.frame();
    } catch (const std::exception&) {
      left_ = true;
      return;
    }
    const auto samples = mixer_.frame();
    std::lock_guard<std::mutex> g(lock_);
    if (pending_.size() - read_ < 48000) for (u8 s : samples) pending_.push_back((static_cast<int>(s) - 128) / 128.0f);
    if (engine_.over()) { left_ = true; return; }
  }
}

void IllusionsGame::draw(u8* frame, Rgb* colours, HdFrame*) const {
  const auto pic = engine_.indexed();
  const std::size_t n = std::min<std::size_t>(pic.index.size(), static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_));
  std::copy_n(pic.index.begin(), n, frame);
  const auto& dac = engine_.palette();
  for (int i = 0; i < 256; i++)
    colours[i] = Rgb{static_cast<u8>(dac[static_cast<std::size_t>(i) * 3] * 255 / 63), static_cast<u8>(dac[static_cast<std::size_t>(i) * 3 + 1] * 255 / 63),
                     static_cast<u8>(dac[static_cast<std::size_t>(i) * 3 + 2] * 255 / 63)};
}

std::vector<Cutout> IllusionsGame::flipperPictures() const {
  Cutout none;
  none.width = none.height = 1;
  none.rgba.assign(4, 0);
  return {none, none};
}

Cutout IllusionsGame::ballPicture() const {
  Cutout none;
  none.width = none.height = 1;
  none.rgba.assign(4, 0);
  return none;
}

void IllusionsGame::sound(float* out, int frames) {
  if (hasMusic_) music_.render(out, frames);
  else std::fill_n(out, static_cast<std::size_t>(frames) * 2, 0.0f);
  // the card asks for 48000 a second, stereo; the mixer's 16129 a second mono are stepped through
  std::lock_guard<std::mutex> g(lock_);
  const double step = static_cast<double>(illusions::SoundMixer::kRate) / 48000.0;
  for (int i = 0; i < frames; i++) {
    float v = 0;
    if (read_ < pending_.size()) {
      v = pending_[read_];
      readFraction_ += step;
      while (readFraction_ >= 1 && read_ < pending_.size()) { readFraction_ -= 1; read_++; }
    }
    out[i * 2] += v * 0.7f;
    out[i * 2 + 1] += v * 0.7f;
  }
  if (read_ > 48000) {  // (what has been played is let go)
    pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(read_));
    read_ = 0;
  }
}

}  // namespace encore
