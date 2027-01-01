#pragma once
// A Sound Blaster 2.0 as Pinball Illusions' SB20 driver uses it: the DSP at 220h (reset, time constant, block size, high-speed and normal
// auto-init 8-bit output), the mixer, and the 8237 DMA controller the sound goes through. The driver mixes the sound itself into a buffer and
// lets the card play it round and round; so all that is wanted of the card is to say where in the buffer it has got to (the DMA count it reads
// back), raise its interrupt at the end of each block, and hand the played bytes to the speakers.
#include <cstdint>
#include <deque>
#include <functional>
#include <vector>

namespace oracle32 {

class SoundBlaster {
 public:
  using u8 = std::uint8_t;
  using u32 = std::uint32_t;
  using u64 = std::uint64_t;

  static constexpr unsigned kBase = 0x220, kTicksPerSecond = 1193182;

  /// The machine's clock, in timer ticks (the PIT's 1,193,182 a second), and a read of its memory.
  std::function<u64()> clock;
  std::function<u8(u32)> memory;

  bool handles(unsigned port) const {
    return (port >= kBase && port < kBase + 16) || (port <= 0x0f) || port == 0x81 || port == 0x82 || port == 0x83 || port == 0x87;
  }

  u32 portIn(unsigned port) {
    if (port >= kBase && port < kBase + 16) {
      switch (port - kBase) {
        case 0x5: return mixerReg_[mixerIndex_];
        case 0xa: if (out_.empty()) return 0xff; { const u8 v = out_.front(); out_.pop_front(); return v; }
        case 0xc: return 0;  // never busy
        case 0xe: interrupt_ = false; return out_.empty() ? 0x00 : 0x80;  // data ready; reading it acknowledges the interrupt
        default: return 0xff;
      }
    }
    if (port <= 7) {  // address and count of the four channels: the current ones, a byte at a time
      const unsigned ch = port >> 1;
      const bool flip = flip_;
      flip_ = !flip_;
      const u32 v = (port & 1) ? count(ch) : address(ch);
      return flip ? (v >> 8) & 0xff : v & 0xff;
    }
    if (port == 0x08) return 0;
    return 0xff;
  }

  void portOut(unsigned port, u32 v) {
    v &= 0xff;
    if (port >= kBase && port < kBase + 16) {
      switch (port - kBase) {
        case 0x4: mixerIndex_ = static_cast<u8>(v); break;
        case 0x5: mixerReg_[mixerIndex_] = static_cast<u8>(v); break;
        case 0x6:  // reset: a 1 and then a 0
          if (v == 1) resetting_ = true;
          else if (resetting_) { reset(); out_.push_back(0xaa); }
          break;
        case 0xc: command(static_cast<u8>(v)); break;
        default: break;
      }
      return;
    }
    if (port <= 7) {  // the address and the count, low byte first
      const unsigned ch = port >> 1;
      u32& reg = (port & 1) ? baseCount_[ch] : baseAddress_[ch];
      reg = flip_ ? (reg & 0xff) | (v << 8) : (reg & 0xff00) | v;
      flip_ = !flip_;
      return;
    }
    switch (port) {
      case 0x0a: masked_[v & 3] = (v & 4) != 0; if (!masked_[v & 3]) dmaStart_ = clock(); break;
      case 0x0b: mode_[v & 3] = static_cast<u8>(v); break;
      case 0x0c: flip_ = false; break;
      case 0x0d: flip_ = false; for (bool& m : masked_) m = true; break;
      case 0x81: page_[2] = static_cast<u8>(v); break;
      case 0x82: page_[3] = static_cast<u8>(v); break;
      case 0x83: page_[1] = static_cast<u8>(v); break;
      case 0x87: page_[0] = static_cast<u8>(v); break;
      default: break;
    }
  }

  /// Which DMA channel the card plays through: the one whose controller is set to read the memory and not masked, when the card plays.
  bool playing() const { return playing_ && !paused_; }
  unsigned rate() const { return 1000000u / (256u - timeConstant_); }

  /// True once when the card's interrupt is due (the end of a block of the auto-init output).
  bool interruptDue() {
    if (!playing()) return false;
    const u64 t = clock();
    if (t < nextInterrupt_) return false;
    nextInterrupt_ += blockTicks();
    interrupt_ = true;
    return true;
  }

  /// The bytes played since the last call (unsigned 8-bit mono, at rate()).
  std::vector<u8> drain() {
    std::vector<u8> out;
    if (!playing()) { emitted_ = total(); return out; }
    const u64 upTo = total();
    const u32 len = baseCount_[channel_] + 1;
    const u32 at = (static_cast<u32>(page_[channel_]) << 16) | baseAddress_[channel_];
    if (upTo - emitted_ > 20000) emitted_ = upTo - 20000;  // (a long wait: do not play it all at once)
    for (u64 i = emitted_; i < upTo; i++) out.push_back(memory(at + static_cast<u32>((i - startSample_) % len)));
    emitted_ = upTo;
    return out;
  }

 private:
  void reset() {
    resetting_ = false;
    out_.clear();
    playing_ = paused_ = interrupt_ = false;
    speaker_ = false;
  }
  u64 blockTicks() const { return static_cast<u64>(blockSize_ + 1) * kTicksPerSecond / rate(); }
  u64 total() const { return playing_ ? startSample_ + (clock() - dmaStart_) * rate() / kTicksPerSecond : 0; }
  u32 position(unsigned ch) const {  // bytes the card has taken from the buffer, round the buffer
    if (!playing() || ch != channel_) return 0;
    return static_cast<u32>(((clock() - dmaStart_) * rate() / kTicksPerSecond) % (baseCount_[ch] + 1));
  }
  u32 address(unsigned ch) const { return baseAddress_[ch] + position(ch); }
  u32 count(unsigned ch) const { return baseCount_[ch] - position(ch); }

  void command(u8 byte) {
    if (pending_) {  // the arguments of a command, byte by byte
      args_.push_back(byte);
      if (args_.size() < needed_) return;
      run(cmd_);
      pending_ = false;
      return;
    }
    cmd_ = byte;
    args_.clear();
    switch (byte) {
      case 0x10: case 0x40: needed_ = 1; break;
      case 0x14: case 0x24: case 0x48: needed_ = 2; break;
      case 0xe0: case 0xe4: needed_ = 1; break;
      default: needed_ = 0; break;
    }
    if (needed_) { pending_ = true; return; }
    run(byte);
  }

  void run(u8 c) {
    switch (c) {
      case 0x40: timeConstant_ = args_[0]; break;
      case 0x48: blockSize_ = args_[0] | (args_[1] << 8); break;
      case 0x1c: case 0x90: case 0x14: case 0x24: case 0x91: startOutput(); break;
      case 0xd0: paused_ = true; break;
      case 0xd4: paused_ = false; break;
      case 0xda: case 0xd5: playing_ = false; break;
      case 0xd1: speaker_ = true; break;
      case 0xd3: speaker_ = false; break;
      case 0xd8: out_.push_back(speaker_ ? 0xff : 0x00); break;
      case 0xe0: out_.push_back(static_cast<u8>(~args_[0])); break;
      case 0xe1: out_.push_back(2); out_.push_back(1); break;  // DSP 2.01
      case 0xf2: interrupt_ = true; break;
      default: break;
    }
  }

  void startOutput() {
    for (unsigned ch = 0; ch < 4; ch++)  // the channel the controller is set up to read from the memory
      if (!masked_[ch] && (mode_[ch] & 0x0c) == 0x08) channel_ = ch;
    playing_ = true;
    paused_ = false;
    dmaStart_ = clock();
    startSample_ = 0;
    emitted_ = 0;
    nextInterrupt_ = dmaStart_ + blockTicks();
  }

  std::deque<u8> out_;
  u8 mixerReg_[256]{}, mixerIndex_ = 0;
  bool resetting_ = false, playing_ = false, paused_ = false, interrupt_ = false, speaker_ = false, flip_ = false, pending_ = false;
  u8 cmd_ = 0, timeConstant_ = 131;
  std::vector<u8> args_;
  size_t needed_ = 0;
  u32 blockSize_ = 2047, baseAddress_[4]{}, baseCount_[4]{};
  u8 mode_[4]{}, page_[4]{};
  bool masked_[4] = {true, true, true, true};
  unsigned channel_ = 0;
  u64 dmaStart_ = 0, nextInterrupt_ = 0, startSample_ = 0, emitted_ = 0;
};

}  // namespace oracle32
