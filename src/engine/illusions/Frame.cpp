// Pinball Illusions: the table's frame, written again in C++ (docs/illusions.md). The routines here put the others in order: what a frame
// does with the balls, the lists of timed things and the game's flow. Each names the address of the original it comes from.
#include <stdexcept>

#include "engine/illusions/Routines.h"

namespace encore::illusions {
namespace {

u32 lo16(u32 x, u32 v) { return (x & 0xffff0000u) | (v & 0xffff); }

/// The flags `or r, r` leaves: carry and overflow clear, zero, sign and parity of the register.
u32 orFlags(u32 flags, u32 value) {
  u32 f = flags & ~0x8c5u;
  if (value == 0) f |= ZF;
  if (value & 0x80000000u) f |= SF;
  int ones = 0;
  for (int i = 0; i < 8; i++) ones += value >> i & 1;
  if (!(ones & 1)) f |= PF;
  return f;
}

Regs callPlain(Space& m, Regs& r, u32 entry) {
  Regs c = r;
  c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
  m.call(entry, c);
  return c;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// 2c0c7: the balls that have been lost. Each object of the table (the list at world +0x1046, the count at +0xd32 and the ones kept out at +0xd3a)
// whose +9 is set is taken off the list and put on the back of it (its place at the end of the list given up: the list's own pointer moves
// down), and the sound for it (the effect 0x10080) is asked for. Leaves the sign set (js) when no ball is left in play, else clear.
// ---------------------------------------------------------------------------------------------------------------------------------
void ballsLost(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = V(0x14);
  u32 edi = lo16(V(0x20), m.w(W + 0xd32));
  edi = lo16(edi, edi + m.w(W + 0xd3a));
  S(0x20, edi);
  if ((edi & 0xffff) == 0) { r.edi() = edi; S(0x20, 0xffffffffu); r.esi() = 0xffffffffu; r.flags = orFlags(r.flags, 0xffffffffu); return; }
  m.setW(W + 0xd34, static_cast<u16>(edi));
  edi = lo16(edi, edi - 1);
  S(0x20, edi);
  S(0xc, W + 0x1046);
  S(8, W + 0x1046);
  u32 lastEdi = 0;
  for (;;) {
    const u32 at = V(0xc);
    const u32 obj = m.d(at);
    S(0x10, obj);
    S(0xc, at + 4);
    if (m.b(obj + 9) != 0) {
      m.setB(obj + 9, 0);
      S(0, 0x10080);
      callPlain(m, r, 0x9f2c);
      const u32 esi = V(0x20);
      const u32 index = static_cast<u32>(static_cast<i32>(static_cast<i16>(esi & 0xffff)));
      const u32 list = V(8);
      const u32 ebx = m.d(list + index * 4);
      const u32 ecx = V(0xc) - 4;
      S(0xc, ecx);
      m.setD(ecx, ebx);
      m.setD(list + index * 4, V(0x10));
      lastEdi = callPlain(m, r, 0x14dd6).edi();
      callPlain(m, r, 0x2994a);
      callPlain(m, r, 0x2996f);
      W = V(0x14);
      const u16 left = static_cast<u16>(m.w(W + 0xd32) - 1);
      m.setW(W + 0xd32, left);
      if (left == 0) { r.edi() = lastEdi; S(0x20, 0xffffffffu); r.esi() = 0xffffffffu; r.flags = orFlags(r.flags, 0xffffffffu); return; }
      if (m.w(W + 0xd3e) != 0) m.setW(W + 0xd3a, static_cast<u16>(m.w(W + 0xd3a) + 1));
    }
    W = V(0x14);
    const u16 again = static_cast<u16>(m.w(W + 0xd34) - 1);
    m.setW(W + 0xd34, again);
    if (again == 0) break;
  }
  S(0x20, 0);
  r.edi() = 0;
  r.flags = orFlags(r.flags, 0);
}

// ---------------------------------------------------------------------------------------------------------------------------------
// 14c46: the place the view follows. Of the objects of the table (their count at +0xd32) the first's y (+0x12) is kept at world +0xd5a; then each
// one, whose y is not negative (taken as 0 if it is) and x (+0x14) is under 600 (0x258), counts when it is the only one or is not marked (+0xb):
// the lowest of them (+0xd5c the greatest x) is kept with its y. The balls are then drawn (2690e, 269d7: the display's, called as they are).
// ---------------------------------------------------------------------------------------------------------------------------------
void viewTarget(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = V(0x14);
  S(0, W + 0x1046);
  S(0x3c, lo16(V(0x3c), m.w(W + 0xd32)));
  if (m.w(W + 0xd32) == 0) return;
  {
    const u32 obj = m.d(V(0));
    S(0x10, obj);
    m.setD(V(0x14) + 0xd5a, m.d(obj + 0x12));
  }
  u32 list = V(0);
  for (;;) {
    const u32 obj = m.d(list);
    list += 4;
    S(0, list);
    S(0x10, obj);
    u32 ebx = lo16(V(0x20), m.w(obj + 0x12));
    S(0x20, ebx);
    if (ebx & 0x8000) { ebx = 0; S(0x20, ebx); }
    u32 edi = lo16(V(0x24), m.w(V(0x10) + 0x14));
    S(0x24, edi);
    if (edi & 0x8000) { edi = 0; S(0x24, edi); }
    if ((edi & 0xffff) < 0x258) {
      W = V(0x14);
      if (m.w(W + 0xd32) == 1 || m.b(V(0x10) + 0xb) == 0) {
        if ((edi & 0xffff) >= m.w(W + 0xd5c)) {
          m.setW(W + 0xd5a, static_cast<u16>(V(0x20)));
          m.setW(W + 0xd5c, static_cast<u16>(edi));
        }
      }
    }
    S(0, list);
    const u32 left = lo16(V(0x3c), V(0x3c) - 1);
    S(0x3c, left);
    if ((left & 0xffff) == 0) break;
  }
  W = V(0x14);
  list = W + 0x1046;
  S(0, list);
  S(0x3c, lo16(V(0x3c), m.w(W + 0xd32)));
  do {
    const u32 obj = m.d(list);
    list += 4;
    S(0, list);
    S(0x10, obj);
    callPlain(m, r, 0x2690e);
    callPlain(m, r, 0x269d7);
    list = V(0);
    const u32 left = lo16(V(0x3c), V(0x3c) - 1);
    S(0x3c, left);
    if ((left & 0xffff) == 0) break;
  } while (true);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 30784: the lists of timed things. 3086d takes the next action off the stack at world +0x2a60 (only the empty stack is here), 308e7 counts
// the timed bytes (timedBytes), 30996 the timed object at +0x2a68 and 30799 the waiting list at +0x2ad0 (the empty stack, too).
// ---------------------------------------------------------------------------------------------------------------------------------
void actionStack(Space& m, Regs&) {  // 3086d
  const u32 W = m.d(0x14);
  const u32 edi = m.d(W + 0x2a60);
  m.setD(4, edi);
  if (edi != 0xf920) throw std::runtime_error("illusions: an action on the stack at 3086d, never seen");
}

void waitingList(Space& m, Regs&) {  // 30799
  const u32 W = m.d(0x14);
  if (m.w(W + 0x2ad8) != 0) throw std::runtime_error("illusions: the waiting list counts at 307a9, never seen");
  const u32 edi = m.d(W + 0x2ad0);
  m.setD(0, edi);
  if (edi != 0xfa24) throw std::runtime_error("illusions: the waiting list has an entry at 307df, never seen");
}

void timedObject(Space& m, Regs&) {  // 30996
  const u32 W = m.d(0x14);
  const u32 edi = m.d(W + 0x2a68);
  m.setD(0x20, edi);
  if (edi != 0) throw std::runtime_error("illusions: a timed object at 309b0, never seen");
  const u32 at = m.d(W + 0x2a64);
  m.setD(4, at);
  if (at != 0xfa48) throw std::runtime_error("illusions: the timed objects wait at 30bf0, never seen");
}

void timers(Space& m, Regs& r) {  // 30784
  callPlain(m, r, 0x3086d);
  callPlain(m, r, 0x308e7);
  callPlain(m, r, 0x30996);
  callPlain(m, r, 0x30799);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// The frame's order of work. 2b49a: the view follows (301c9), the balls' marks are drawn (156c3, 14de1: nothing), the animations run (2ef7a),
// the timed things count (30784). 2b4b9: the rules: triggers (2c1da), what was touched (2c7fc), the scripts (2d080), the plunger (2f2af),
// the lamp lists (2ed15), the lamp timers (2e8cd), the modes (2cd3c), the moving and timed records (2eac9, 2cb69) and the countdowns (2cbcf).
// ---------------------------------------------------------------------------------------------------------------------------------
void frameStart(Space& m, Regs& r) {  // 2b49a
  for (u32 entry : {0x301c9u, 0x156c3u, 0x14de1u, 0x2ef7au, 0x30784u, 0x14c45u}) callPlain(m, r, entry);
}

void frameRules(Space& m, Regs& r) {  // 2b4b9
  for (u32 entry : {0x2c1dau, 0x2c7fcu, 0x2d080u, 0x2f2afu, 0x2ed15u, 0x2e8cdu, 0x2cd3cu, 0x2eac9u, 0x2cb69u, 0x2cbcfu}) callPlain(m, r, entry);
}


// 29889 less its wait: the display's sweeps (the table at the pointer in 2982e: 298ef, the overlay 27d0a, the sprites 29033 and 28f41) while the
// frame's time lasts (the flag at bad1, which the timer's interrupt sets; here nothing sets it, so all are done), the balls (14de2), the moving things
// (28ea6, with the flag clear), the view target (14c46) and the flippers (156c4). The wait for the next tick is the machine's (or the timer's, in the
// finished engine); what follows it sees the flag set.
void frameDraw(Space& m, Regs& r) {
  m.setB(0xbad1, 0);
  const u32 table = m.d(0x2982e);
  for (u32 i = 0; i < 4; i++) {
    if (m.b(0xbad1) == 0xff) break;
    callPlain(m, r, m.d(table + i * 4));
  }
  m.setW(0x2982a, 0);
  m.setB(0xbad1, 0xff);
  callPlain(m, r, 0x14de2);
  const u8 al = m.b(0xbad1);
  m.setB(0xbad1, 0);
  callPlain(m, r, 0x28ea6);
  m.setB(0xbad1, al);
  callPlain(m, r, 0x14c46);
  callPlain(m, r, 0x156c4);
}

// 2b76e: one frame of the table. The display's sweep and the wait for the frame's time (29889) come first, then the frame's work (2b49a); with
// the game on (+0xfc5 clear) the balls are stepped (1023e) and the lost ones taken off (2c0c7; the sign set when none is left, which goes to the
// end of the ball, 2b922: not here); then the rules (2b4b9), the pause keys (2b4ec), the scripts (2f35c) and the dot matrix (27a0e); the message
// timer (+0xd3e) counts down, sets or clears the message's byte, and the keys that pick the display (2b3be) are read.
void tableFrame(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  frameDraw(m, r);
  callPlain(m, r, 0x2b49a);
  u32 W = V(0x14);
  if (m.b(W + 0xe47) != 0) throw std::runtime_error("illusions: the quit key at 2bab5, never seen");
  if (m.b(W + 0xec5) != 0) throw std::runtime_error("illusions: a key at 2b798, never seen");
  if (m.b(W + 0xfc5) != 0) throw std::runtime_error("illusions: the game is off at 2b85e, never seen");
  callPlain(m, r, 0x1023e);
  const Regs lost = callPlain(m, r, 0x2c0c7);
  if (lost.flags & SF) throw std::runtime_error("illusions: the ball has ended at 2b922, never seen");
  callPlain(m, r, 0x2b4b9);
  callPlain(m, r, 0x2b4ec);
  callPlain(m, r, 0x2f35c);
  callPlain(m, r, 0x27a0e);
  W = V(0x14);
  if (m.w(W + 0xd3e) != 0) {
    m.setW(W + 0xd3e, static_cast<u16>(m.w(W + 0xd3e) - 1));
    W = V(0x14);
    const u32 record = m.d(m.d(W + 0x290a) + 4);
    S(0x20, record);
    if (record != 0) {
      S(4, record);
      u32 ebp = lo16(V(0x20), m.w(W + 0xd3e));
      S(0x20, ebp);
      u8 on;
      if ((ebp & 0xffff) > 0x64) { S(0x20, lo16(ebp, ebp & 4)); on = (ebp & 4) != 0; }
      else if ((ebp & 0xffff) > 0x32) { S(0x20, lo16(ebp, ebp & 1)); on = (ebp & 1) != 0; }
      else { m.setB(record, 0); goto message; }
      m.setB(record, on);
    }
  }
message:
  callPlain(m, r, 0x2b3be);
  W = V(0x14);
  if (m.b(W + 0x2a75) != 0) throw std::runtime_error("illusions: 2b8ff never seen");
}

}  // namespace

void addFrameRoutines(std::vector<Routine>& into) {
  into.push_back({0x2c0c7, "ballsLost", ballsLost, (1u << Regs::ESI) | (1u << Regs::EDI) | kFlagsOut, 0, 60, false});
  into.push_back({0x3086d, "actionStack", actionStack, 0, 0, 10, false});
  into.push_back({0x30799, "waitingList", waitingList, 0, 0, 10, false});
  into.push_back({0x30996, "timedObject", timedObject, 0, 0, 15, false});
  into.push_back({0x30784, "timers", timers, 0, 0, 200, false});
  into.push_back({0x2b49a, "frameStart", frameStart, 0, 0, 300, false});
  into.push_back({0x2b4b9, "frameRules", frameRules, 0, 0, 3000, false});
  into.push_back({0x2b76e, "tableFrame", tableFrame, 0, 0, 800000, false});
  into.push_back({0x14c46, "viewTarget", viewTarget, 0, 0, 80, false});
}

}  // namespace encore::illusions
