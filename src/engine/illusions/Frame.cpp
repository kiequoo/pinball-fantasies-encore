// Pinball Illusions: the table's frame, written again in C++ (docs/illusions.md). The routines here put the others in order: what a frame
// does with the balls, the lists of timed things and the game's flow. Each names the address of the original it comes from.
#include <stdexcept>

#include "engine/illusions/Decimal.h"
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
void actionStack(Space& m, Regs& r) {  // 3086d
  const u32 W = m.d(0x14);
  const u32 edi = m.d(W + 0x2a60);
  m.setD(4, edi);
  if (edi == 0xf920) return;  // nothing waits
  // An action: a word (which), the argument (a pointer, put in [0]), and the stack moves on by six. Two kinds are known: 0 does nothing,
  // 1 sets the lamp of the record the argument points to (its colour is the byte at +0xb).
  const u32 which = m.w(edi);
  const u32 arg = m.d(edi + 2);
  m.setD(0, arg);
  m.setD(4, edi + 6);
  m.setD(W + 0x2a60, edi + 6);
  if (which == 0) return;
  if (which != 1) throw std::runtime_error("illusions: an action on the stack at 3086d of a kind never seen");
  m.setD(0x20, (m.d(0x20) & ~0xffu) | m.b(arg + 0xb));
  callPlain(m, r, 0x28e5d);
}

void waitingList(Space& m, Regs&) {  // 30799
  const u32 W = m.d(0x14);
  if (m.w(W + 0x2ad8) != 0) {  // 307a9: counting down; at zero the entry's chain of records (its first at the pointer +0x2ad4, the next at +0x1e of each) goes on the action stack at +0x2a60
    const u16 left = static_cast<u16>(m.w(W + 0x2ad8) - 1);
    m.setW(W + 0x2ad8, left);
    if (left != 0) return;
    const u32 first = m.d(W + 0x2ad4);
    m.setD(0xc, first);
    u32 top = m.d(W + 0x2a60);
    m.setD(8, top);
    u32 rec = m.d(first);
    m.setD(0, rec);
    for (;;) {  // 30822
      m.setB(rec + 0xb, 0);
      top -= 4;
      m.setD(top, rec);
      top -= 2;
      m.setD(8, top);
      m.setW(top, 1);
      const u32 next = m.d(rec + 0x1e);
      m.setD(0x20, next);
      if (next == 0) break;
      m.setD(0, next);
      rec = next;
    }
    m.setD(m.d(0x14) + 0x2a60, top);
    return;
  }
  const u32 edi = m.d(W + 0x2ad0);
  m.setD(0, edi);
  if (edi != 0xfa24) {  // 307df: an entry: a count of 100, then its next pointer (from the data) and the place after it
    const u32 W2 = m.d(0x14);
    m.setW(W2 + 0x2ad8, 0x64);
    m.setD(W2 + 0x2ad4, m.d(edi));
    m.setD(0, edi + 4);
    m.setD(W2 + 0x2ad0, edi + 4);
    return;
  }
}

// 30996: the timed object (the record at world +0x2a68: a ball held by a kicker or lock, its count at +4, the ball's number at +1, bit 1 of its
// first byte which of two ways it is set). A count below zero waits (counting up to zero); above it counts down (from 0x4c at the start): at 0x3c
// the ball is let go (30cde): its place (+6, +8) and speed (+0xa, +0xc) put in the object, the way it leaves (+0xe: 0 or 1) loading the areas it then
// looks at; from 0x32 to 0 the sounds (+0x10 of the record's partner) and the lamp (28e7b) are played every eight counts. With none running (30bd6)
// the next waiting one is taken from the stack at +0x2a64.
void timedObject(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto sx = [](u32 x) { return static_cast<u32>(static_cast<i32>(static_cast<i16>(x & 0xffff))); };
  auto clearBit = [&](u32 at, int bit) { m.setB(at, static_cast<u8>(m.b(at) & ~(1u << bit))); };
  // The object the record (+1) holds is found in the world's list at +0x107a.
  auto findObject = [&](u32 rec) {
    u32 ebx = lo16(0, m.b(rec + 1));
    ebx = lo16(ebx, ebx - 1);
    S(0x20, ebx);
    const u32 obj = m.d(V(0x14) + sx(ebx) * 4 + 0x107a);
    S(0x10, obj);
    return obj;
  };
  auto release = [&](u32 holder) {  // 30cfb
    S(0, holder);
    const u32 obj = V(0x10);
    const u32 x = sx(m.w(holder + 6)), y = sx(m.w(holder + 8));
    m.setW(obj + 0x12, static_cast<u16>(x));
    m.setW(obj + 0x14, static_cast<u16>(y));
    S(0x28, 0xa);
    m.setD(obj + 0x1e, x << 10);
    m.setD(obj + 0x22, y << 10);
    const u32 vx = sx(m.w(holder + 0xa)), vy = sx(m.w(holder + 0xc));
    S(0x20, vx);
    m.setD(obj + 0xe, m.d(obj + 0xe) & 0xff00ffu);
    m.setW(obj + 0xe, static_cast<u16>(m.w(obj + 0xe) + vx));
    m.setW(obj + 0x10, static_cast<u16>(m.w(obj + 0x10) + vy));
    const u32 kind = m.w(holder + 0xe);
    S(0x24, lo16(V(0x24), kind));
    if (kind == 0) loadAreas(m, 0x28a6, 0);
    else if (kind == 1) loadAreas(m, 0x28be, 0xff);
    else throw std::runtime_error("illusions: a ball let go another way at 30d78, never seen");
  };
  u32 W = V(0x14);
  const u32 first = m.d(W + 0x2a68);
  S(0x20, first);
  if (first == 0) {  // 30bd6
    const u32 at = m.d(W + 0x2a64);
    S(4, at);
    if (at == 0xfa48) return;
    m.setD(W + 0x2a64, at + 4);
    const u32 rec = m.d(at);
    S(0, rec);
    S(4, at + 4);
    const bool partner = m.b(rec) & 2;
    const bool nothing = partner ? m.d(m.d(rec + 0x34) + 0x30) == 0 : m.d(rec + 0x30) == 0;
    m.setW(rec + 4, nothing ? 0xffce : 0x4c);
    m.setD(V(0x14) + 0x2a68, rec);
    return;
  }
  const u32 rec = first;
  S(0, rec);
  const bool partner = m.b(rec) & 2;
  if (partner) S(4, m.d(rec + 0x34));
  if (static_cast<i16>(m.w(rec + 4)) < 0) {
    m.setW(rec + 4, static_cast<u16>(m.w(rec + 4) + 1));
    if (m.w(rec + 4) != 0) return;
    // 30c5c: the wait is over, the ball is let go
    m.setD(W + 0x2a68, 0);
    const u32 obj = findObject(rec);
    clearBit(obj + 1, 7);
    m.setB(rec + 1, 0);
    const bool old = m.b(rec) & 2;
    clearBit(rec, 1);
    release(old ? m.d(rec + 0x34) : rec);
    return;
  }
  m.setW(rec + 4, static_cast<u16>(m.w(rec + 4) - 1));
  if (m.w(rec + 4) == 0) {
    m.setD(W + 0x2a68, 0);
    if (partner) {
      const u32 obj = findObject(rec);
      clearBit(obj + 1, 7);
      clearBit(rec, 1);
      m.setB(rec + 1, 0);
    } else {
      S(0x24, rec);
      S(0, 0x100e8);
      callPlain(m, r, 0x3007a);
      S(0, V(0x24));
      const u32 obj = findObject(rec);
      clearBit(obj + 1, 7);
      m.setB(rec + 1, 0);
    }
  }
  const u32 di = m.w(rec + 4);
  S(0x20, lo16(V(0x20), di));
  if (di > 0x3c) return;
  if (di == 0x3c) {  // 30cad
    findObject(rec);
    release(partner ? m.d(rec + 0x34) : rec);
    return;
  }
  if (di >= 0x32) return;
  S(0x24, lo16(V(0x24), di & 7));
  if ((di & 7) == 0) {
    const u32 sound = m.d(V(4) + 0x10);
    S(0x24, sound);
    if (sound == 0) return;
    if (!partner) S(0x28, rec);
    S(0, sound);
    callPlain(m, r, 0x9f2c);
    if (!partner) S(0, V(0x28));
  }
  S(0x20, lo16(V(0x20), V(0x20) & 4));
  S(0, partner ? m.d(V(4) + 0x30) : m.d(V(0) + 0x30));
  callPlain(m, r, 0x28e7b);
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
}  // namespace
void frameDraw(Space& m, Regs& r);
namespace {
void frameDrawImpl(Space& m, Regs& r) {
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

// The frame of the end of a ball: the same work as a table's frame, without the balls' loss and the keys.
void endOfBallFrame(Space& m, Regs& r) {
  frameDraw(m, r);
  callPlain(m, r, 0x2b49a);
  callPlain(m, r, 0x1023e);
  callPlain(m, r, 0x2b4b9);
  callPlain(m, r, 0x2b4ec);
  callPlain(m, r, 0x2f35c);
  callPlain(m, r, 0x27a0e);
}

/// Whether the queue at `list` (its counter at `counter`) still has something in it at the place the counter says.
bool endOfBallQueueBusy(Space& m, u32 counter, u32 list) {
  const auto sx = [](u32 x) { return static_cast<u32>(static_cast<i32>(static_cast<i16>(x & 0xffff))); };
  const u32 w = m.d(0x14);
  m.setD(0x24, lo16(m.d(0x24), m.w(w + counter)));
  const u32 first = m.d(m.d(w + list) + sx(m.w(w + counter)) * 4);
  m.setD(0x20, first);
  return first != 0;
}

// 2b9f6: the end of a ball with no message running (or, from state 9, the tilted ball's): +0xd51 and 2bad3 are set while the frames run until the scripts' queues
// and the lamps' are empty; the result code (+0x8e) is then 5.
void ballEndsNoMessage(Space& m, Regs& r) {
  u32 W = m.d(0x14);
  m.setB(W + 0xd51, 0xff);
  m.setB(0x2bad3, 0xff);
  do {
    endOfBallFrame(m, r);
    W = m.d(0x14);
  } while (endOfBallQueueBusy(m, 0x2a28, 0x2a2a) || m.d(W + 0x2a2e) != 0 || endOfBallQueueBusy(m, 0x2a1c, 0x2a1e) || m.d(W + 0xd5e) != 0);
  W = m.d(0x14);
  m.setB(W + 0xd51, 0);
  m.setB(0x2bad3, 0);
  m.setW(W + 0x8e, 5);
}

// 2b922: the last ball is gone. Its flag byte (+4 of the record the pointer at +0x290a gives) is cleared. If the message timer (+0xd3e) runs, the
// frame's work goes on (without the balls' loss and the keys) until the scripts' queues are empty, and the ball counter (+0xd3a) goes up, the
// result code (+0x8e) is 7; with none (2b9f6) the same loop runs with +0xd51 and 2bad3 set, ends with them clear and the result 5.
void ballEnds(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = V(0x14);
  const u32 record = m.d(m.d(W + 0x290a) + 4);
  S(0x20, record);
  if (record != 0) { S(4, record); m.setB(record, 0); }
  W = V(0x14);
  if (m.w(W + 0xd3e) == 0) return ballEndsNoMessage(m, r);
  do {
    endOfBallFrame(m, r);
    W = V(0x14);
  } while (endOfBallQueueBusy(m, 0x2a28, 0x2a2a) || m.d(W + 0x2a2e) != 0);
  W = V(0x14);
  const u32 edi = m.d(W + 0x2a5c);
  S(0x24, edi);
  if (edi != 0) {
    S(0, edi);
    m.setW(edi + 0x12, m.w(edi + 0x22));
    m.setD(edi + 0x16, 0);
  }
  m.setW(W + 0xd3a, static_cast<u16>(m.w(W + 0xd3a) + 1));
  m.setW(W + 0x8e, 7);
}

// ---------------------------------------------------------------------------------------------------------------------------------
// State 7 (2bad5): the wait after a ball has gone, one frame at a time: the display, the frame's rules, the message of 2bb2b on the matrix, and,
// when balls are left in play (+0xd32) and none is held (+0xd3c), the result code (+0x8e) goes to 4: the table plays again.
// ---------------------------------------------------------------------------------------------------------------------------------
void stateWait(Space& m, Regs& r) {
  frameDraw(m, r);
  callPlain(m, r, 0x2b49a);
  callPlain(m, r, 0x1023e);
  callPlain(m, r, 0x2b4b9);
  callPlain(m, r, 0x2b4ec);
  callPlain(m, r, 0x2fba8);
  m.setD(0, 0x2bb2b);
  callPlain(m, r, 0x27783);
  callPlain(m, r, 0x2b3be);
  const u32 W = m.d(0x14);
  if (m.w(W + 0xd32) != 0 && m.b(W + 0xd3c) == 0) m.setW(W + 0x8e, 4);
}

// The handlers of what the ball meets (the table at the object's +0x64 names them): 12336 and 12359 take the ball into the areas of the first or
// the second list (2c414, 2c467), stop it (+0xe) and ask for the sound at 0x100b4.
void meetsSend(Space& m, Regs& r, u32 from, u8 up) {
  loadAreas(m, from, up);
  m.setD(m.d(0x10) + 0xe, 0);
  m.setD(0, 0x100b4);
  callPlain(m, r, 0x9f2c);
}
void meetsFirst(Space& m, Regs& r) { meetsSend(m, r, 0x28a6, 0); }       // 12336
void meetsSecond(Space& m, Regs& r) { meetsSend(m, r, 0x28be, 0xff); }   // 12359

// 122c1, 122ea, 122f8 and 12304: a value in [0x2c] is made a byte of the object (unless the world's +0x2a75 is set): 122c1 takes 0xf off a word of
// it and puts the byte at +4; 122ea and 122f8 set the object's +6 to 0x190 or 0xfe70 and go on to 12304, which makes the byte at +5 from
// ((word - 0x16) / 2 + 1).
void meetsDraw5(Space& m) {  // 12304
  const u32 W = m.d(0x14);
  if (m.b(W + 0x2a75) != 0) return;
  u32 di = m.d(0x2c);
  di = (di & 0xffff0000u) | ((((di & 0xffff) - 0x16) & 0xffff) >> 1);
  di = (di & 0xffff0000u) | ((di + 1) & 0xffff);
  m.setD(0x2c, di);
  m.setB(m.d(0x10) + 5, static_cast<u8>(di));
}
void meetsSix(Space& m, Regs&) { m.setW(m.d(0x10) + 6, 0x190); meetsDraw5(m); }     // 122ea
void meetsSixNeg(Space& m, Regs&) { m.setW(m.d(0x10) + 6, 0xfe70); meetsDraw5(m); }  // 122f8
void meetsByte4(Space& m, Regs&) {  // 122c1
  const u32 W = m.d(0x14);
  if (m.b(W + 0x2a75) != 0) return;
  u32 v = m.d(0x2c);
  v = (v & 0xffff0000u) | ((v - 0xf) & 0xffff);
  m.setD(0x2c, v);
  m.setB(m.d(0x10) + 4, static_cast<u8>(v));
}

// 2994a: the video memory's 0x54 dwords at 0xd9e0, all four planes, cleared. 2996f: the object's +0x70 is set to 0xdbd8.
void clearStrip(Space& m, Regs&) {
  const u32 es = m.base(static_cast<u16>(m.w(0xa117)));
  m.portOut(0x3c4, 2);
  m.portOut(0x3c5, 0xf);
  for (u32 i = 0; i < 0x54 * 4; i++) m.setLB(es + 0xd9e0 + i, 0);
}
void objectSeventy(Space& m, Regs&) { m.setW(m.d(0x10) + 0x70, 0xdbd8); }

// ---------------------------------------------------------------------------------------------------------------------------------
// The score on the matrix (2758b, 275e4): the eight bytes of a score at [0] (the world's +0xd76 points to it, its header first) are laid out as
// digits (the nibbles, leading zeros left out) with a comma at every third, into the string that ends at 27711, and drawn by 27783 with the header
// (place [0x2c], [0x30], and the two [0x34], [0x38]) in front of it. Carry is set (and nothing drawn) for a nibble above 9.
// ---------------------------------------------------------------------------------------------------------------------------------
// `top`: where the score's digit bytes are counted from, as 2750d (275e4: 7) and 2754c (275d7: 5, for a best score's record, which has a name before it) have it.
void scoreTextFrom(Space& m, Regs& r, u32 top) {
  const u32 edi0 = m.d(0);
  m.setB(0x26ecb, 0);  // 2750d / 2754c: the digits in the order they are shown
  m.setB(0x26ecc, 0);
  m.setB(0x26ecd, m.b(edi0 - top));
  m.setB(0x26ece, m.b(edi0 - top - 1));
  m.setB(0x26ecf, m.b(edi0 - 1));
  m.setB(0x26ed0, m.b(edi0 - 2));
  m.setB(0x26ed1, m.b(edi0 - 3));
  m.setB(0x26ed2, m.b(edi0 - 4));
  m.setD(0, 0x26ed3);
  u32 edi = 0x26ed3 - 8;
  u32 ebp = 0;
  do {
    if (m.b(edi) & 0xf0) break;
    ebp++;
    if (m.b(edi) & 0x0f) break;
    ebp++;
    edi++;
  } while (ebp < 0x10);
  u32 esi = 0x26ed3 - 1;
  m.setB(0x2771a, 0xff);
  edi = 0x27711;
  m.setB(edi, 0);
  edi--;
  m.setD(0x2771f, 0);
  const u32 count = 0x10 - ebp;
  m.setD(0x2771b, count);
  ebp = 0;
  do {
    if (m.d(0x2771f) >= 3) {
      m.setB(edi--, 0x2c);
      m.setD(0x2771f, 0);
    }
    m.setD(0x2771f, m.d(0x2771f) + 1);
    u32 al = m.b(esi);
    if (m.b(0x2771a) == 0xff) {
      al &= 0xf;
      if (al > 9) { r.flags |= CF; return; }
      m.setB(edi--, static_cast<u8>(al + 0x30));
      m.setB(0x2771a, 0);
    } else {
      al >>= 4;
      if (al > 9) { r.flags |= CF; return; }
      m.setB(edi--, static_cast<u8>(al + 0x30));
      esi--;
      m.setB(0x2771a, 0xff);
    }
    ebp++;
  } while (ebp < m.d(0x2771b));
  edi = edi + 1 - 8;
  m.setD(0, edi);
  m.setW(edi, m.w(0x2c));
  m.setW(edi + 2, m.w(0x30));
  m.setW(edi + 4, m.w(0x34));
  m.setW(edi + 6, m.w(0x38));
  callPlain(m, r, 0x27783);
  r.flags &= ~CF;
}

void scoreText(Space& m, Regs& r) { scoreTextFrom(m, r, 7); }  // 275e4
void scoreBest(Space& m, Regs& r) { scoreTextFrom(m, r, 5); }  // 275d7

void scoreShown(Space& m, Regs& r) {  // 2758b
  m.setD(0x2c, 0x140);
  m.setD(0x30, 2);
  m.setD(0x34, 1);
  m.setD(0x38, 1);
  const u32 eax = m.d(m.d(0x14) + 0xd76) + 8;
  m.setD(0, eax);
  if (m.w(eax - 8) != 0) m.setD(0x34, m.d(0x34) + 2);
  scoreText(m, r);
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The wait after the bonus (2c037): for [0x20] / 50 of the speed (+0x50) frames of the display (29889 and the rest of a frame's lists), less once a key
// (a016) has been struck in the second half. The two counters are kept in the code's own data (2c0c3, 2c0c5), and so they are here.
// ---------------------------------------------------------------------------------------------------------------------------------
void delayFrames(Space& m, Regs& r) {
  const u32 saved = m.d(0x10);
  const u32 W = m.d(0x14);
  const u32 product = (m.d(0x20) & 0xffff) * m.w(W + 0x50);
  const u32 quotient = product / 0x32;
  m.setW(0x2c0c3, static_cast<u16>(quotient));
  m.setW(0x2c0c5, static_cast<u16>(m.w(m.d(0x14) + 0x50) >> 1));
  for (;;) {
    frameDraw(m, r);
    callPlain(m, r, 0x301c9);
    callPlain(m, r, 0x156c3);
    callPlain(m, r, 0x1048b);
    callPlain(m, r, 0x2ed15);
    callPlain(m, r, 0x2ef7a);
    if (m.w(0x2c0c5) != 0) m.setW(0x2c0c5, static_cast<u16>(m.w(0x2c0c5) - 1));
    else if (m.b(0xa016) != 0) break;
    m.setW(0x2c0c3, static_cast<u16>(m.w(0x2c0c3) - 1));
    if (m.w(0x2c0c3) == 0) break;
  }
  m.setD(0x10, saved);
}

// 2bd95: the bonus. The player's bonus (six packed bytes at the record's +8) is added as many times as the multiplier (+0x12) says into the sum at world
// +0x2ac8, the display runs a frame, the table's own routine (+0x2926) is called, and the totals are added to the score sums (+0x2ac0): "PLAYER n" and
// the score are shown, and the wait of delayFrames follows unless there is one player.
void bonusTotal(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = V(0x14);
  if (m.b(W + 0x2a75) == 0) {
    m.setD(W + 0x2ac0, 0);
    m.setD(W + 0x2ac4, 0);
    const u32 rec = m.d(W + 0xd76);
    S(0, rec);
    u32 ebp = (V(0x20) & 0xffff0000u) | m.w(rec + 0x12);
    S(0x20, ebp);
    if ((ebp & 0xffff) != 0) { ebp = (ebp & 0xffff0000u) | ((ebp - 1) & 0xffff); S(0x20, ebp); }
    W = V(0x14);
    m.setD(W + 0x2ac8, 0);
    m.setD(W + 0x2acc, 0);
    for (;;) {
      W = V(0x14);
      S(4, W + 0x2ad0);
      S(8, V(0) + 0x10);
      Decimal d{r.flags};
      addPoints(m, d, V(8), V(4));
      S(8, V(8) - 6);
      S(4, V(4) - 6);
      const u32 w = V(0x20);
      const bool borrow = (w & 0xffff) == 0;
      S(0x20, (w & 0xffff0000u) | ((w - 1) & 0xffff));
      if (borrow) break;
    }
    frameDraw(m, r);
    callPlain(m, r, 0x301c9);
    callPlain(m, r, 0x156c3);
    callPlain(m, r, 0x1048b);
    callPlain(m, r, 0x2ed15);
    callPlain(m, r, 0x2ef7a);
    callPlain(m, r, 0x2fba8);
    m.setB(0xa016, 0);
    S(0x10, 0x2cd10);
    W = V(0x14);
    callPlain(m, r, m.d(W + 0x2926));
    callPlain(m, r, 0x2fba8);
    W = V(0x14);
    const u32 rec2 = m.d(W + 0xd76);
    S(0, rec2);
    S(4, rec2 + 8);
    S(8, W + 0x2ac8);
    Decimal d{r.flags};
    addPoints(m, d, V(4), V(8));
    S(8, V(8) - 6);
    S(4, V(4) - 6);
    W = V(0x14);
    const u32 edi = (V(0x20) & 0xffff0000u) | m.w(W + 0xd72);
    const u32 ebx = (edi & ~0xffu) | ((edi + 0x31) & 0xff);
    S(0x20, ebx);
    m.setB(0x2a965, static_cast<u8>(ebx));
    S(0, 0x2a95a);
    callPlain(m, r, 0x27783);
    W = V(0x14);
    S(0, m.d(W + 0xd76) + 8);
    m.setW(0x2c, 0x140);
    m.setW(0x30, 2);
    m.setW(0x34, 1);
    m.setW(0x38, 1);
    callPlain(m, r, 0x275e4);
  }
  W = V(0x14);
  if (m.w(W + 0xd70) != 1) {
    m.setW(0x20, 0x4b);
    delayFrames(m, r);
  }
}

// 2bbc6: state 5, the next ball or player. The bonus is made (2bd95); with balls left to the player (+0x10 of the record) the ball goes on with the result code 8,
// otherwise the next player takes his turn (+0xd72, with the bit +0xd74), a game with none left over (+0xd36 down to nothing) is ended (the objects put out, code 3) and
// code 6 says the next ball. Then the table is made ready again for it (the reset routines) and the table's own routine (+0x294a) is called.
void stateNextBall(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = V(0x14);
  m.setB(W + 0x92, 0xff);
  m.setB(W + 0x2a7f, 0);
  bonusTotal(m, r);
  W = V(0x14);
  m.setB(W + 0x2a75, 0);
  m.setW(W + 0x2a78, 0);
  const u32 rec = m.d(W + 0xd76);
  S(0, rec);
  if (m.b(rec + 0x10) != 0) {
    m.setB(rec + 0x10, static_cast<u8>(m.b(rec + 0x10) - 1));
    m.setW(W + 0x8e, 8);
  } else {
    m.setB(W + 0xd30, 0);
    u32 edi = (V(0x20) & 0xffff0000u) | m.w(W + 0xd72);
    edi = (edi & 0xffff0000u) | ((edi + 1) & 0xffff);
    S(0x20, edi);
    m.setW(W + 0xd74, static_cast<u16>(m.w(W + 0xd74) << 1));
    if ((edi & 0xffff) >= m.w(W + 0xd70)) {
      S(0x20, 0);
      m.setW(W + 0xd74, 1);
      W = V(0x14);
      m.setW(W + 0xd36, static_cast<u16>(m.w(W + 0xd36) - 1));
      if (m.w(W + 0xd36) == 0) {  // the game is over
        callPlain(m, r, 0x29af9);
        W = V(0x14);
        m.setW(W + 0x8e, 3);
        m.setB(W + 0x2a7f, 0);
        return;
      }
      W = V(0x14);
      m.setW(W + 0xd38, static_cast<u16>(m.w(W + 0xd38) + 1));
    }
    const u32 si = V(0x20) & 0xffff;
    W = V(0x14);
    m.setW(W + 0xd72, static_cast<u16>(si));
    const u32 offs = si * 0x16;
    S(0x20, offs);
    const u32 ebx = W + static_cast<u32>(static_cast<i16>(offs & 0xffff)) + 0xd7a;
    S(0, ebx);
    m.setD(W + 0xd76, ebx);
    m.setW(W + 0x8e, 6);
  }
  callPlain(m, r, 0x29ab3);
  callPlain(m, r, 0x29be1);
  callPlain(m, r, 0x2a113);
  callPlain(m, r, 0x29ce3);
  callPlain(m, r, 0x2a30e);
  callPlain(m, r, 0x2a421);
  callPlain(m, r, 0x2a4b1);
  const u32 esi = V(0);
  if (m.b(esi + 0x10) != 0) {
    W = V(0x14);
    const u32 ebx = m.d(m.d(W + 0x290a));
    S(0x20, ebx);
    if (ebx != 0) {
      S(4, ebx);
      m.setB(ebx + 5, 0xff);
    }
  }
  W = V(0x14);
  m.setW(W + 0xd32, 1);
  m.setB(W + 0xd3c, 0xff);
  m.setW(W + 0xd3e, 0);
  m.setB(W + 0xd3d, 0);
  m.setW(W + 0xd3a, 0);
  m.setB(W + 0x92, 0);
  S(0, 0x1009a);
  callPlain(m, r, 0x9f2c);
  W = V(0x14);
  callPlain(m, r, m.d(W + 0x294a));
  W = V(0x14);
  m.setB(W + 0x2a7f, 0xff);
}

// 2b1dc: state 6, the ball is made ready: the player's turn is announced on the matrix ("PLAYER n", or the number of players, and the ball) with the table's own start
// message (the one at +0x292e), and the frame runs (the display, the balls and the lists, the scores and the keys) while the message timer (+0xd3c) is set. A start key
// (+0xe47) sends to state 1; the end of the timer to state 4 (the game).
void stateReady(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = V(0x14);
  // The original stays in this routine until the ball is launched or a key is struck, with the interrupts delivering the keys; here a call is one pass of its loop
  // (a frame), and the byte +0xd2f, which the start sets and the launch clears, says that the start has been made.
  if (m.b(W + 0xd2f) == 0) {
    const u32 edi = m.w(W + 0xe42) * m.w(W + 0x50);
    S(0x20, edi);
    m.setW(W + 0xd3e, static_cast<u16>(edi));
    m.setB(W + 0xd2f, 0xff);
    S(0, m.d(W + 0x292e));
    callPlain(m, r, 0x2f85c);
  }
  frameDraw(m, r);
  for (u32 entry : {0x2b49au, 0x1023eu, 0x2c1dau, 0x2f2afu, 0x2fba8u}) callPlain(m, r, entry);
  W = V(0x14);
  auto number = [&](u32 value, u32 text) {
    S(0x20, (V(0x20) & 0xffff0000u) | (value & 0xffff));
    callPlain(m, r, 0x30368);
    S(0, text);
    callPlain(m, r, 0x27783);
  };
  if (m.b(W + 0xd30) == 0) {
    S(0, 0x2b39a);
    number(m.w(W + 0xd72) + 1, 0x2b38a);
  } else {
    S(0, 0x2b3ad);
    number(m.w(W + 0xd70), 0x2b39c);
  }
  S(0, 0x2b3bc);
  W = V(0x14);
  number(m.w(W + 0xd38) + 1, 0x2b3ae);
  for (u32 entry : {0x2758bu, 0x2ed15u, 0x2b3beu}) callPlain(m, r, entry);
  W = V(0x14);
  if (m.b(W + 0xe47) != 0) {
    m.setB(W + 0xe47, 0);
    m.setB(W + 0xe35, 1);
    m.setW(W + 0x8e, 1);
    m.setW(W + 0x2a88, 1);
    m.setW(W + 0x2a8a, 0);
    m.setW(W + 0x2a84, 0xfffe);
    m.setB(W + 0xd2f, 0);
    return;
  }
  if (m.b(W + 0xd3c) != 0) return;  // (the next pass)
  m.setW(W + 0x2a78, 0);
  m.setB(W + 0x2a75, 0);
  m.setW(W + 0x8e, 4);
}

// 2a976: state 2, a game begins: the balls of the game (+0xe38 set by the start screen) go to +0xd36, the player and the ball counters to nothing, the first player's record
// (world +0xd7a, 0x16 bytes each, eight of them) and the other players' are cleared, the table is made ready (the objects, the lists, the regions, the lamps, the matrix), the
// first ball is announced (the sound at 0x1009a) and the table's own start (the routine at +0x2946) is run; the next state is 6.
void stateStartGame(Space& m, Regs& r) {
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = m.d(0x14);
  m.setW(W + 0xd36, m.w(W + 0xe38));
  S(0x24, 0);
  m.setW(W + 0xd38, 0);
  m.setW(W + 0xd72, 0);
  m.setW(W + 0xd74, 1);
  S(0, W + 0xd7a);
  m.setD(W + 0xd76, W + 0xd7a);
  for (int i = 0; i < 8; i++) {
    const u32 at = m.d(0);
    m.setD(at, 0);
    m.setD(at + 4, 0);
    m.setD(at + 8, 0);
    m.setD(at + 0xc, 0);
    m.setB(at + 0x10, 0);
    m.setW(at + 0x12, 0);
    m.setB(at + 0x11, 0);
    m.setB(at + 0x14, 0);
    S(0, at + 0x16);
  }
  S(0x20, (m.d(0x20) & 0xffff0000u) | 0xffff);
  for (u32 entry : {0x29ab3u, 0x29af9u, 0x29ffau, 0x29ed6u, 0x2a39au, 0x2a30eu}) callPlain(m, r, entry);
  W = m.d(0x14);
  m.setW(W + 0xd32, 1);
  m.setB(W + 0xd3c, 0xff);
  m.setB(W + 0xd3d, 0);
  m.setW(W + 0xd3a, 0);
  m.setB(W + 0xd30, 0xff);
  S(0, 0x1009a);
  callPlain(m, r, 0x9f2c);
  W = m.d(0x14);
  m.setB(W + 0x2a7f, 0xff);
  callPlain(m, r, m.d(W + 0x2946));
  W = m.d(0x14);
  m.setW(W + 0x2a78, 0);
  m.setW(W + 0x8e, 6);
}

// 2a4f8: state 1, the start screen, one pass (a frame) a call. The players' count is cleared; the display, the view, the lists and the lamps run; then the matrix
// shows, in turn, the player's own score (+0xe34 set: the players' scores one after another, each for 0x64 passes, the byte's sign saying which half) or, with it clear,
// the best scores, one a time of the four (+0x2a6e4, each for three times the speed's passes), a message (+0x292a) once in a cycle. A key of the eight at +0xe81 (the
// last found, from the top) sets the count of players to its index plus one and the state (+0x8e) to 2. The quit key (+0xe47: the question at 2a8ab) and the
// keyboard's other key (+0xec5) are for the shell here, which sees the Escape key first; they were never seen in the game's code.
void stateStartScreen(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = V(0x14);
  m.setB(W + 0x2a7f, 0);
  m.setW(W + 0xd70, 0);
  W = V(0x14);
  if (m.b(W + 0xec5) != 0) throw std::runtime_error("illusions: the key at 2a51d, never seen");
  frameDraw(m, r);
  for (u32 entry : {0x30114u, 0x156c3u, 0x1048bu}) callPlain(m, r, entry);
  W = V(0x14);
  const u8 mode = m.b(W + 0xe34);
  if (mode != 0) {
    callPlain(m, r, 0x2fba8);
    if (mode & 0x80) {  // 2a559
      S(0, 0x2a92c);
      callPlain(m, r, 0x27783);
    } else {  // 2a573: "PLAYER n" and the score
      W = V(0x14);
      u32 edi = (V(0x20) & 0xffff0000u) | m.w(W + 0xd72);
      const u32 ebx = (edi & 0xffffff00u) | ((edi + 0x31) & 0xff);
      S(0x20, ebx);
      m.setB(0x2a965, static_cast<u8>(ebx));
      S(0, 0x2a95a);
      callPlain(m, r, 0x27783);
      W = V(0x14);
      u32 ebp = (V(0x20) & 0xffff0000u) | m.w(W + 0xd72);
      ebp = (ebp & 0xffff) * 0x16;
      S(0x20, ebp);
      S(0, W + 0xd7a + static_cast<u32>(static_cast<i16>(ebp & 0xffff)) + 8);
      m.setW(0x2c, 0x140);
      m.setW(0x30, 2);
      m.setW(0x34, 1);
      m.setW(0x38, 1);
      callPlain(m, r, 0x275e4);
    }
    // 2a607: the time of this half
    W = V(0x14);
    m.setW(W + 0xe36, static_cast<u16>(m.w(W + 0xe36) - 1));
    if (m.w(W + 0xe36) != 0) goto keys;
    {
      const u8 negated = static_cast<u8>(-mode);
      m.setB(W + 0xe34, negated);
      if (negated & 0x80) {
        m.setW(W + 0xd72, static_cast<u16>(m.w(W + 0xd72) + 1));
        m.setW(W + 0xe2a, static_cast<u16>(m.w(W + 0xe2a) - 1));
        if (m.w(W + 0xe2a) == 0) {  // 2a649
          m.setW(0x2a92a, static_cast<u16>(m.w(0x2a92a) - 1));
          if (m.w(0x2a92a) == 0) {
            m.setB(W + 0xe34, 0);  // 2a67e
          } else {
            m.setW(W + 0xe36, 0x64);
            m.setW(W + 0xe2a, m.w(0x2a928));
            m.setW(W + 0xd72, 0);
          }
          goto keys;
        }
      }
      m.setW(W + 0xe36, 0x64);  // 2a635
    }
    goto keys;
  }
  // 2a690: the best scores
  callPlain(m, r, 0x2f35c);
  callPlain(m, r, 0x27a0e);
  W = V(0x14);
  {
    const u8 phase = m.b(W + 0xe35);
    if (phase & 0x80) {
      // (2a6fa: the next best score)
    } else if (phase != 0) {  // 2a6c1: the message of the table, once
      m.setB(W + 0xe35, 0);
      S(0, m.d(W + 0x292a));
      callPlain(m, r, 0x2fedb);
      goto keys;
    } else {
      if (m.d(W + 0x2a2e) != 0) goto keys;
      m.setB(W + 0xe35, 0xff);
      m.setW(0x2a6e4, 0);  // 2a6e8
      m.setW(0x2a6e6, 0);
    }
    if (m.w(0x2a6e6) == 0) {  // 2a708: the next best score, its rank, its name and its score
      callPlain(m, r, 0x2fba8);
      const u32 si = m.w(0x2a6e4);
      u32 ebx = (V(0x24) & 0xffff0000u) | si;
      ebx = (ebx & 0xffffff00u) | ((ebx + 0x31) & 0xff);
      S(0x24, ebx);
      m.setB(0x2a970, static_cast<u8>(ebx));
      S(0x20, si * 10);
      const u32 rec = V(0x14) + 0xcfc + static_cast<u32>(static_cast<i16>((si * 10) & 0xffff));
      m.setB(0x2a972, m.b(rec));
      m.setB(0x2a973, m.b(rec + 1));
      m.setB(0x2a974, m.b(rec + 2));
      S(0, rec + 10);
      m.setW(0x2c, 0x140);
      S(0x30, 2);
      S(0x34, 1);
      S(0x38, 1);
      callPlain(m, r, 0x275d7);
      S(0, 0x2a968);
      callPlain(m, r, 0x27783);
      const u32 wait = 3 * m.w(V(0x14) + 0x50);
      S(0x20, wait);
      m.setW(0x2a6e6, static_cast<u16>(wait));
    } else {  // 2a7d4
      m.setW(0x2a6e6, static_cast<u16>(m.w(0x2a6e6) - 1));
      if (m.w(0x2a6e6) == 0) {
        m.setW(0x2a6e4, static_cast<u16>(m.w(0x2a6e4) + 1));
        if (m.w(0x2a6e4) >= 5) m.setB(V(0x14) + 0xe35, 1);
      }
    }
  }
keys:
  W = V(0x14);
  if (m.b(W + 0xe47) != 0) throw std::runtime_error("illusions: the quit key at 2a8ab, never seen");
  S(0x20, 7);
  S(0, W + 0xe81);
  for (;;) {  // 2a826: from the eighth down to the first
    const u32 si = V(0x20) & 0xffff;
    const u32 at = V(0) + static_cast<u32>(static_cast<i16>(si));
    if (m.b(at) != 0) {
      m.setB(at, 0);
      break;
    }
    S(0x20, (V(0x20) & 0xffff0000u) | ((si - 1) & 0xffff));
    if (si == 0) {  // (the borrow: none was found)
      S(0x20, 0);
      W = V(0x14);
      if (m.b(W + 0xee2) == 0) return;
      m.setB(W + 0xee2, 0);
      goto found;
    }
  }
found:
  W = V(0x14);
  m.setW(W + 0x8e, 2);
  m.setW(0x20, static_cast<u16>(m.w(0x20) + 1));
  m.setW(W + 0xd70, static_cast<u16>(m.w(W + 0xd70) + (V(0x20) & 0xffff)));
  (void)r;
}

// 2bb3e: state 8, a ball again (the player had a ball to spare: stateNextBall's +0x10): the table's start message (+0x292e) is put on the matrix once (+0xd2f set, as
// the launch clears it), then each pass is a frame of the table, with the lamps' timers and the message, until the message timer (+0xd3c) ends; the state is then 4.
void stateAgain(Space& m, Regs& r) {
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  u32 W = m.d(0x14);
  if (m.b(W + 0xd2f) == 0) {
    m.setB(W + 0xd2f, 0xff);
    S(0, m.d(W + 0x292e));
    callPlain(m, r, 0x2f85c);
  }
  frameDraw(m, r);
  for (u32 entry : {0x2b49au, 0x1023eu, 0x2c1dau, 0x2f2afu, 0x2ed15u, 0x2e8cdu, 0x2b3beu, 0x2fba8u}) callPlain(m, r, entry);
  S(0, 0x2bbb2);
  callPlain(m, r, 0x27783);
  W = m.d(0x14);
  if (m.b(W + 0xd3c) == 0) m.setW(W + 0x8e, 4);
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
  if (lost.flags & SF) { ballEnds(m, r); return; }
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
  if (m.b(W + 0x2a75) != 0) {  // 2b8ff: the table is tilted (+0x2a75, set when the nudges add up): the tilt message (+0x293e) is put on the matrix, and the state is 9
    S(0, m.d(W + 0x293e));
    callPlain(m, r, 0x2f85c);
    W = V(0x14);
    m.setW(W + 0x8e, 9);
  }
}

// 2b716: state 9, the tilted table, a frame at a time: the flippers are off (+0x2a7f) and the ball counter (+0xd3a) is cleared, the frame's work goes on with the
// balls' loss, and the matrix says TILT (the record at 2b761) each pass, until the last ball is lost, which is the end of a ball (2b9f6).
void stateTilt(Space& m, Regs& r) {
  u32 W = m.d(0x14);
  m.setB(W + 0x2a7f, 0);
  m.setW(W + 0xd3a, 0);
  frameDraw(m, r);
  callPlain(m, r, 0x2b49a);
  callPlain(m, r, 0x1023e);
  const Regs lost = callPlain(m, r, 0x2c0c7);
  if (lost.flags & SF) { ballEndsNoMessage(m, r); return; }
  callPlain(m, r, 0x2b4b9);
  callPlain(m, r, 0x2fba8);
  m.setD(0, 0x2b761);
  callPlain(m, r, 0x27783);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// 2f35c: the dot matrix's scripts, run as 2d080 runs the others: a message waits (+0x2a40) or is held (+0x2a3c, with +0x2a3e frames); with none
// running a new one is taken from the queue of 0x40 places (+0x2a2a, its counter +0x2a28) and the screen cleared (2fba8); each call runs the next
// step of the running one (the word at +4 of it says where; the table at 2f621 gives the step's routine and its length), and at its end the
// message is cleared. The byte 2f35b says the screen has changed. With nothing to run, the screen is drawn again once (2758b).
// ---------------------------------------------------------------------------------------------------------------------------------
void matrixScripts(Space& m, Regs& r) {
  auto V = [&](u32 o) { return m.d(o); };
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto sx = [](u32 x) { return static_cast<u32>(static_cast<i32>(static_cast<i16>(x & 0xffff))); };
  u32 W = V(0x14);
  if (m.w(W + 0x2a40) != 0) {
    m.setW(W + 0x2a40, static_cast<u16>(m.w(W + 0x2a40) - 1));
    m.setB(0x2f35b, 0xff);
    return;
  }
  if (m.b(W + 0x2a3c) != 0) {
    if (m.d(W + 0x2a50) != 0) return;
    if (m.w(W + 0x2a3e) != 0) {
      m.setW(W + 0x2a3e, static_cast<u16>(m.w(W + 0x2a3e) - 1));
      m.setB(0x2f35b, 0xff);
      return;
    }
    m.setB(W + 0x2a3c, 0);
  }
  u32 edi = m.d(W + 0x2a2e);
  S(0x20, edi);
  if (edi == 0) {
    u32 ebp = lo16(V(0x24), m.w(W + 0x2a28));
    S(0x24, ebp);
    const u32 queue = m.d(W + 0x2a2a);
    edi = m.d(queue + sx(ebp) * 4);
    S(0x20, edi);
    if (edi == 0) {  // 2f51a: nothing waits
      m.setB(W + 0x2a3a, 0);
      m.setB(W + 0x2a3b, 0);
      if (m.d(W + 0x2a50) != 0) return;
      const u32 other = m.d(W + 0x2a58);
      S(0x20, other);
      if (other != 0) {  // 2f54f: the message's script runs to its end at once, a step after another
        u32 rec = other;
        for (;;) {
          S(0, rec);
          const u32 W2 = V(0x14);
          S(0x38, sx(m.w(W2 + 0xd72)));
          S(0x3c, sx(m.w(W2 + 0xd74)));
          const u32 at = rec + sx(m.w(rec + 4)) + 6;
          S(4, at);
          u32 dx = lo16(V(0x20), m.w(at));
          S(0x20, dx);
          if ((dx & 0xffff) == 0) {
            m.setW(rec + 4, 0);
            m.setB(0x2f35b, 0xff);
            return;
          }
          const u32 entry = sx(dx) * 4 + 0x2f621;
          const u32 off = sx(m.w(entry)), size = sx(m.w(entry + 2));
          S(0x20, off);
          S(0x24, size);
          m.setW(rec + 4, static_cast<u16>(m.w(rec + 4) + (size & 0xffff)));
          Regs c;
          c.eax() = off; c.ecx() = rec; c.edx() = off; c.ebp() = size; c.edi() = entry;
          c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
          c.flags = r.flags;
          m.call(off + 0x2f625, c);
        }
      }
      if (m.w(W + 0x8e) == 1) return;
      if (m.b(W + 0x2a74) != 0) return;
      if (m.b(0x2f35b) != 0xff) return;
      m.setB(0x2f35b, 0);
      callPlain(m, r, 0x2fba8);
      callPlain(m, r, 0x2758b);
      return;
    }
    m.setD(queue + sx(ebp) * 4, 0);
    m.setW(W + 0x2a28, static_cast<u16>((m.w(W + 0x2a28) + 1) & 0x3f));
    m.setD(W + 0x2a2e, edi);
    S(0, edi);
    m.setW(edi + 4, 0);
    callPlain(m, r, 0x2fba8);
    S(0x20, edi);
    S(0x24, ebp);
    S(0, edi);
  }
  const u32 script = V(0x20);
  S(0, script);
  W = V(0x14);
  S(0x38, sx(m.w(W + 0xd72)));
  S(0x3c, sx(m.w(W + 0xd74)));
  const u32 step = sx(m.w(script + 4));
  const u32 at = script + step + 6;
  S(4, at);
  u32 esi = lo16(script, m.w(at));
  S(0x20, esi);
  if ((esi & 0xffff) == 0) {  // 2f4d5: the script is over
    m.setW(V(0) + 4, 0);
    W = V(0x14);
    m.setD(W + 0x2a2e, 0);
    m.setW(W + 0x2a40, 0);
    m.setW(W + 0x2a3e, 0);
    m.setD(W + 0x2a50, 0);
    callPlain(m, r, 0x2fba8);
    m.setB(0x2f35b, 0xff);
    return;
  }
  const u32 entry = sx(esi) * 4 + 0x2f621;
  esi = sx(m.w(entry));
  S(0x20, esi);
  const u32 ecx = sx(m.w(entry + 2));
  S(0x24, ecx);
  m.setW(script + 4, static_cast<u16>(m.w(script + 4) + (ecx & 0xffff)));
  Regs c;
  c.eax() = sx(esi); c.ebx() = sx(esi) + 0x2f625; c.ecx() = ecx; c.esi() = esi; c.edi() = script; c.ebp() = at;
  c.edx() = sx(m.w(W + 0xd74));
  c.r[Regs::ESP] = r.r[Regs::ESP] - 4;
  c.flags = r.flags;
  m.call(sx(esi) + 0x2f625, c);
  m.setB(0x2f35b, 0xff);
}


// ---------------------------------------------------------------------------------------------------------------------------------
// The dot matrix's animations. 27c2a steps one record (the one at ebp: its picture's place +6, the run at +0x16, the picture's width +0x1a and rows
// +0x1e, the frames' time +0x22, the number +0x24 in the table at the segment of 278d2): the run is bytes where 0 to 4 are a dot of that
// shade (the matrix's pictures keep shades as the byte less four) and above 4 a skip of that many less four; with no run (+0x16 zero) the
// record's picture is found first. It returns the run's place in ebx. 27cec clears the picture (0x1400 bytes) to the shade 0xfc.
// ---------------------------------------------------------------------------------------------------------------------------------
u32 matrixStep(Space& m, u32 ebp) {
  const u32 fs = m.base(static_cast<u16>(m.w(0x278d2)));
  auto f8 = [&](u32 o) { return static_cast<u32>(m.lb(fs + o)); };
  auto f16 = [&](u32 o) { return f8(o) | f8(o + 1) << 8; };
  auto f32 = [&](u32 o) { return f16(o) | f16(o + 2) << 16; };
  if (m.d(ebp + 0x16) == 0) {  // 27c98
    u32 ebx = m.d(ebp + 0x24);
    if (!(ebx < f32(0))) ebx = 1;
    ebx = f32(ebx * 4);
    m.setD(ebp + 0x16, ebx + 6);
    m.setD(ebp + 0x1a, f16(ebx));
    m.setD(ebp + 0x1e, f16(ebx + 2));
    m.setW(ebp + 0x22, static_cast<u16>(f16(ebx + 4)));
    m.setW(ebp + 0x12, static_cast<u16>(f16(ebx + 4)));
  }
  const u32 es = m.base(static_cast<u16>(m.w(0x27d02)));
  u32 edi = static_cast<u32>(m.w(ebp + 6)) << 2;
  u32 ebx = m.d(ebp + 0x16);
  u32 ecx = m.d(ebp + 0x1e);
  const u32 width = m.d(ebp + 0x1a);
  for (;;) {
    u32 edx = width;
    for (;;) {
      const u32 al = f8(ebx++);
      if (al <= 4) {
        m.setLB(es + edi++, static_cast<u8>(al + 0xfc));
        if (--edx != 0) continue;
      } else {
        const u32 skip = al - 4;
        edi += skip;
        edx -= skip;
        if (edx != 0) continue;
      }
      break;
    }
    edi = edi - width + 0xa0;
    if (--ecx == 0) break;
  }
  m.setD(4, ebx);
  return ebx;
}

void matrixPicture(Space& m, Regs&) {  // 27cec
  const u32 es = m.base(static_cast<u16>(m.w(0x27d02)));
  for (u32 i = 0; i < 0x1400; i++) m.setLB(es + i, 0xfc);
}

void matrixClear(Space& m, Regs&) {  // 27259: the dot matrix's lit picture (27d00) cleared to dark, 0x1400 bytes
  const u32 es = m.base(static_cast<u16>(m.w(0x27d00)));
  for (u32 i = 0; i < 0x1400; i++) m.setLB(es + i, 0);
}

void matrixBoth(Space& m, Regs& r) {  // 2fba8: both pictures cleared
  matrixClear(m, r);
  matrixPicture(m, r);
}

// The places the original's code has a bare `ret` at, which its callers name (14c44/14c45, 14de0/14de1, 156c3).
void returnOnly(Space&, Regs&) {}

// 11804: esi and the scratch [0x20] are cleared (and the flags are those of `or esi, esi` on zero: ZF and PF).
void clearSi(Space& m, Regs& r) {
  r.esi() = 0;
  m.setD(0x20, 0);
  r.flags = (r.flags & ~0x8c5u) | 0x44u;
}

// 298ef: the first of the display's four routines: the sound driver's work (9dc7) and its tick (9c0c) around a clear of the registers.
void displaySound(Space& m, Regs& r) {
  callPlain(m, r, 0x9dc7);
  for (int i = 0; i < 8; i++) if (i != Regs::ESP) r.r[i] = 0;
  r.eax() = 6;  // (9c0c asks the sound driver for its function 6 and the driver gives the number back)
}

void matrixStepRoutine(Space& m, Regs& r) {  // 27c2a
  r.ebx() = matrixStep(m, r.ebp());
}

// 27a0e: the list of the matrix's animations (the first at world +0x2a50, the last +0x2a54; each record's next at +0): every record counts down its
// time (+0x10 against +0x11) and steps (27c2a); when its frames are up (+0x12), it repeats (+0xe times) or is taken from the list. A byte (27a7d)
// says no message is running (+0x2a50 empty): then only the one at +0x2a5c (the idle animation) steps and never ends.
void matrixAnimations(Space& m, Regs&) {
  auto S = [&](u32 o, u32 v) { m.setD(o, v); };
  auto V = [&](u32 o) { return m.d(o); };
  const u32 W = V(0x14);
  m.setB(0x27a7d, 0);
  S(8, 0);
  S(0x20, m.d(W + 0x2a50));
  if (V(0x20) == 0) {
    m.setB(0x27a7d, 0xff);
    bool idle = m.w(W + 0x2a2e) != 0;
    if (!idle) {
      S(0x20, m.d(W + 0x2a5c));
      if (V(0x20) != 0) goto walk;
    }
    const u32 ebx = m.d(W + 0x2a5c);
    m.setW(ebx + 0x12, m.w(ebx + 0x22));
    m.setD(ebx + 0x16, 0);
    return;
  }
  S(0x24, m.d(W + 0x2a5c));
  if (V(0x24) != 0) {
    S(0, V(0x24));
    const u32 e = V(0);
    m.setW(e + 0x12, m.w(e + 0x22));
    m.setD(e + 0x16, 0);
  }
walk:
  S(0, V(0x20));
  u32 ebp = V(0);
  for (;;) {
    if (m.b(ebp + 0x10) > 0) { m.setB(ebp + 0x10, static_cast<u8>(m.b(ebp + 0x10) - 1)); return; }
    m.setB(ebp + 0x10, m.b(ebp + 0x11));
    S(0x20, m.d(ebp + 0x16));
    const u32 ebx = matrixStep(m, ebp);
    m.setD(ebp + 0x16, V(4));
    (void)ebx;
    bool next = true;  // goes on to the next record (27bf2)
    if (m.b(0x27a7d) != 0) {
      m.setW(ebp + 0x12, static_cast<u16>(m.w(ebp + 0x12) - 1));
      if (m.w(ebp + 0x12) != 0) return;
      m.setW(ebp + 0x12, m.w(ebp + 0x22));
      m.setD(ebp + 0x16, 0);
      return;
    }
    m.setW(ebp + 0x12, static_cast<u16>(m.w(ebp + 0x12) - 1));
    if (m.w(ebp + 0x12) == 0) {
      bool goOn = false;
      if (m.w(ebp + 0xe) != 0) {
        m.setW(ebp + 0xe, static_cast<u16>(m.w(ebp + 0xe) - 1));
        m.setW(ebp + 0x12, m.w(ebp + 0x22));
        const bool had = m.d(ebp + 0x16) != 0;
        m.setD(ebp + 0x16, 0);
        goOn = had;
      }
      if (!goOn) {
        const u32 following = m.d(ebp);
        S(0x20, following);
        if (following != 0) {
          if (V(8) != 0) m.setD(V(8), following);
          else m.setD(W + 0x2a50, following);
        } else if (V(8) != 0) {
          m.setD(V(8), 0);
          m.setD(W + 0x2a54, V(8));
        } else {
          m.setD(W + 0x2a50, V(8));
          m.setD(W + 0x2a54, V(8));
        }
        m.setD(ebp, 0);
      }
    }
    (void)next;
    S(8, V(0));
    S(0x20, m.d(ebp));
    if (V(0x20) == 0) return;
    S(0, V(0x20));
    ebp = V(0);
  }
}

}  // namespace

void frameDraw(Space& m, Regs& r) { frameDrawImpl(m, r); }

void addFrameRoutines(std::vector<Routine>& into) {
  into.push_back({0x2c0c7, "ballsLost", ballsLost, (1u << Regs::ESI) | (1u << Regs::EDI) | kFlagsOut, 0, 60, false});
  into.push_back({0x3086d, "actionStack", actionStack, 0, 0, 10, false});
  into.push_back({0x30799, "waitingList", waitingList, 0, 0, 10, false});
  into.push_back({0x30996, "timedObject", timedObject, 0, 0, 15, false});
  into.push_back({0x30784, "timers", timers, 0, 0, 200, false});
  into.push_back({0x2f35c, "matrixScripts", matrixScripts, 0, 0, 80, false});
  into.push_back({0x27a0e, "matrixAnimations", matrixAnimations, 0, 0, 800, false});
  into.push_back({0x27c2a, "matrixStep", matrixStepRoutine, 1u << 3, 0, 300, false});
  for (u32 at : {0x14c44u, 0x14c45u, 0x14de0u, 0x14de1u, 0x156c3u}) into.push_back({at, "returnOnly", returnOnly, 0, 0, 1, false});
  into.push_back({0x11804, "clearSi", clearSi, (1u << Regs::ESI) | kFlagsOut, 0, 5, false});
  into.push_back({0x298ef, "displaySound", displaySound, 0xff & ~(1u << Regs::ESP), 0, 5, false});
  into.push_back({0x27259, "matrixClear", matrixClear, 0, 0, 7, false});
  into.push_back({0x2fba8, "matrixBoth", matrixBoth, 0, 0, 17, false});
  into.push_back({0x27cec, "matrixPicture", matrixPicture, 0, 0, 7, false});
  into.push_back({0x2c037, "delayFrames", delayFrames, 0, 0, 50000, false, true});
  into.push_back({0x2bd95, "bonusTotal", bonusTotal, 0, 0, 3000, false, true});
  into.push_back({0x2bbc6, "stateNextBall", stateNextBall, 0, 0, 3000, false, true});
  into.push_back({0x2bb3e, "stateAgain", stateAgain, 0, 0, 3000, false});
  into.push_back({0x2a4f8, "stateStartScreen", stateStartScreen, 0, 0, 1500, false});
  into.push_back({0x275d7, "scoreBest", scoreBest, kFlagsOut, 0, 280, true});
  into.push_back({0x2a976, "stateStartGame", stateStartGame, 0, 0, 12000, false, true});
  into.push_back({0x2b1dc, "stateReady", stateReady, 0, 0, 170000, false});
  into.push_back({0x2bad5, "stateWait", stateWait, 0, 0, 200, false});
  into.push_back({0x12336, "meetsFirst", meetsFirst, 0, 0, 40, false});
  into.push_back({0x12359, "meetsSecond", meetsSecond, 0, 0, 40, false});
  into.push_back({0x122c1, "meetsByte4", meetsByte4, 0, 0, 20, false});
  into.push_back({0x122ea, "meetsSix", meetsSix, 0, 0, 20, false});
  into.push_back({0x122f8, "meetsSixNeg", meetsSixNeg, 0, 0, 20, false});
  into.push_back({0x2994a, "clearStrip", clearStrip, 0, 0, 20, true});
  into.push_back({0x2996f, "objectSeventy", objectSeventy, 0, 0, 5, false});
  into.push_back({0x2758b, "scoreShown", scoreShown, kFlagsOut, 0, 300, true});
  into.push_back({0x275e4, "scoreText", scoreText, kFlagsOut, 0, 280, true});
  into.push_back({0x2b49a, "frameStart", frameStart, 0, 0, 300, false});
  into.push_back({0x2b4b9, "frameRules", frameRules, 0, 0, 3000, false});
  into.push_back({0x2b76e, "tableFrame", tableFrame, 0, 0, 800000, false});
  into.push_back({0x2b716, "stateTilt", stateTilt, 0, 0, 800000, false});
  into.push_back({0x14c46, "viewTarget", viewTarget, 0, 0, 80, false});
}

}  // namespace encore::illusions
