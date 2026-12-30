#include "engine/dreams/BonusCount.h"

#include <algorithm>

namespace encore {
namespace {

namespace pd = dreams::at;

int fromBcd(u16 value) { return (value >> 12 & 15) * 1000 + (value >> 8 & 15) * 100 + (value >> 4 & 15) * 10 + (value & 15); }

}  // namespace

void BonusCount::begin(std::function<void()> done) {
  done_ = std::move(done);
  bonus();
}

/// The bonus counted (pd:2f7a): first as often over as its multiplier, then a digit at a time on to the score.
void BonusCount::bonus() {
  dreams::PdMemory& m = *memory_;
  const u16 record = m.w(pd::playerRecord);
  m.w(0x8f76, 0x46);
  m.w(0x8f78, 0xf);
  m.w(0x8f74, 4);
  for (u16 i = 0; i < 8; ++i) m.b(static_cast<u16>(0x8f7a + i), m.b(static_cast<u16>(0x6544 + i)));  // what a step is worth
  for (u16 i = 0; i < 8; ++i) m.b(static_cast<u16>(0x8f82 + i), m.b(static_cast<u16>(record + 8 + i)));
  m.b(0x664e + 8, '0');
  m.b(0x664e + 9, '1');
  rules_->showTextAt(0x664e);
  const int times = static_cast<int>(m.b(pd::multiplier)) - 1;
  if (times != 0) multiplierStep(times, 1);
  else toCount();
}

void BonusCount::multiplierStep(int left, unsigned char digit) {
  dreams::PdMemory& m = *memory_;
  const u16 record = m.w(pd::playerRecord);
  m.b(pd::soundRequest, 0x10);
  const u8 next = static_cast<u8>(((digit + 1) % 10 + ((digit >> 4) + ((digit & 0xf) == 9 ? 1 : 0)) * 16) & 0xff);
  rules_->showNumberAt(static_cast<u16>(record + 8), 10, 5);
  rules_->lampsFrame();
  script_.after(0x1e, [this, left, next, record] {
    dreams::PdMemory& mm = *memory_;
    if (left == 0) return toCount();
    mm.b(0x664e + 8, static_cast<u8>('0' + (next >> 4)));
    mm.b(0x664e + 9, static_cast<u8>('0' + (next & 0xf)));
    rules_->showTextAt(0x664e);
    rules_->addBcdTo(static_cast<u16>(record + 8), 0x8f82);
    multiplierStep(left - 1, next);
  });
}

void BonusCount::toCount() {
  dreams::PdMemory& m = *memory_;
  const u16 record = m.w(pd::playerRecord);
  for (u16 i = 0; i < 8; ++i) m.b(static_cast<u16>(0x8f82 + i), m.b(static_cast<u16>(record + 8 + i)));
  script_.after(1, [] {});  // (each time round pd:3049 begins with its wait, pd:2a2c)
  script_.until([this] {
    rules_->lampsFrame();
    return rules_->countStep();
  });
  script_.after(0x1e, [this] { rules_->showNumberAt(0x8f82, 10, 5); });
  script_.after(0x1e, [this] { afterBonus(); });
}

void BonusCount::afterBonus() {
  dreams::PdMemory& m = *memory_;
  rules_->showNumberAt(0x8f82, 10, 5);
  script_.after(0x14, [this] {
    dreams::PdMemory& mm = *memory_;
    if (mm.b(pd::bonusHeld) == 0) return millions();
    rules_->showTextAt(0x6aca);  // the bonus is held: it is counted again
    script_.after(0x46, [this] {
      dreams::PdMemory& m2 = *memory_;
      m2.b(pd::bonusHeld, 0);
      const u16 record = m2.w(pd::playerRecord);
      for (u16 i = 0; i < 8; ++i) m2.b(static_cast<u16>(record + 8 + i), m2.b(static_cast<u16>(0x8e82 + i)));
      bonus();
    });
  });
  (void)m;
}

/// What the millions earned are worth, counted out one at a time (pd:17ca).
void BonusCount::millions() {
  dreams::PdMemory& m = *memory_;
  m.w(0x64f9, m.w(static_cast<u16>(m.w(pd::playerRecord) + 0x10)));
  const auto one = std::make_shared<std::function<void()>>();
  *one = [this, one] {
    script_.after(5, [this, one] {
      dreams::PdMemory& mm = *memory_;
      if (mm.w(0x64f9) == 0) {
        script_.after(0x23, [this] { done_(); });
        return;
      }
      mm.b(pd::soundRequest, 0x12);
      const u16 text = mm.w(0x89b2);
      u16 at = static_cast<u16>(text + mm.w(0x8e8a));
      u16 value = mm.w(0x64f9);
      for (int digits = 0; digits < 2 && value != 0; ++digits, value >>= 4) mm.b(--at, static_cast<u8>('0' + (value & 0xf)));
      mm.b(--at, ' ');
      rules_->showTextAt(text);
      rules_->addBcdQuietly(static_cast<u16>(mm.w(pd::playerRecord) + 4), 0x64ff);
      const int left = std::max(fromBcd(mm.w(0x64f9)) - fromBcd(mm.w(0x64fb)), 0);
      mm.w(0x64f9, static_cast<u16>((left / 1000 % 10) << 12 | (left / 100 % 10) << 8 | (left / 10 % 10) << 4 | (left % 10)));
      (*one)();
    });
  };
  (*one)();
}

}  // namespace encore
