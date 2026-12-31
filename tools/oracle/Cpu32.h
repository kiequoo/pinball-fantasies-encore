#pragma once
// The referee's processor for Pinball Illusions (docs/illusions.md): a 386 running pMAX's segmented protected-mode
// programs. Selectors are the machine's own table (no descriptor tables in memory): a segment is a base, a limit and
// whether it is 32-bit. The integer instructions are all here; the x87 ones and the system ones are added as the
// game is found to use them (an unknown opcode throws, naming where).
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wconversion"
#endif

namespace oracle32 {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

struct CpuError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct Descriptor {
  u32 base = 0, limit = 0;  ///< the last valid offset
  bool big = false;         ///< 32-bit default operand and address size (code), or 32-bit stack (data)
  bool code = false;
  bool present = false;
};

class Bus {
 public:
  virtual ~Bus() = default;
  virtual u8 read(u32 linear) = 0;
  virtual void write(u32 linear, u8 value) = 0;
  virtual u32 portIn(u16 port, int size) = 0;
  virtual void portOut(u16 port, u32 value, int size) = 0;
  /// A software interrupt. True if the machine answered it; false is an error (there is no vector table).
  virtual bool interrupt(u8 number) = 0;
};

class Cpu32 {
 public:
  enum Reg { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };
  enum Seg { ES, CS, SS, DS, FS, GS };
  enum Flag : u32 { CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, TF = 0x100, IF = 0x200, DF = 0x400, OF = 0x800 };

  explicit Cpu32(Bus& bus) : bus_(bus) { gdt.resize(8); }

  u32 r[8]{};
  u16 sel[6]{};
  Descriptor desc[6]{};
  u32 eip = 0;
  u32 eflags = 2;
  bool halted = false;
  std::vector<Descriptor> gdt;  ///< by selector >> 3 (the machine's own table; index 0 is the null selector)
  /// Called with (cs selector, eip) before each instruction, if set (coverage).
  std::function<void(u16, u32)> trace;
  u64 executed = 0;

  /// Makes a selector for a segment; returns it (the index << 3, requested privilege 0).
  u16 makeSelector(u32 base, u32 limit, bool big, bool code);
  void setSelector(int segment, u16 selector);
  bool flag(u32 f) const { return eflags & f; }
  void setFlag(u32 f, bool on) { eflags = on ? eflags | f : eflags & ~f; }

  u8 read8(int segment, u32 off) { return bus_.read(linear(segment, off, 1)); }
  u16 read16(int segment, u32 off) { return static_cast<u16>(read8(segment, off) | read8(segment, off + 1) << 8); }
  u32 read32(int segment, u32 off) { return read16(segment, off) | u32{read16(segment, off + 2)} << 16; }
  void write8(int segment, u32 off, u8 v) { bus_.write(linear(segment, off, 1), v); }
  void write16(int segment, u32 off, u16 v) { write8(segment, off, v & 255); write8(segment, off + 1, v >> 8); }
  void write32(int segment, u32 off, u32 v) { write16(segment, off, v & 0xffff); write16(segment, off + 2, v >> 16); }
  u32 read(int segment, u32 off, int size) { return size == 1 ? read8(segment, off) : size == 2 ? read16(segment, off) : read32(segment, off); }
  void write(int segment, u32 off, int size, u32 v) { size == 1 ? write8(segment, off, v) : size == 2 ? write16(segment, off, v) : write32(segment, off, v); }

  void push(u32 v, int size);
  u32 pop(int size);
  void step();
  void run(u64 limit);
  /// Calls a far routine (an interrupt handler or callback of the machine's) and runs until it returns (retf, or iretd if `iret`);
  /// every register is as it was afterwards. Returns what the routine left in eax.
  u32 callFar(u16 selector, u32 offset, u64 limit = 100'000'000, bool iret = false);
  /// Calls a near routine of the current code segment with the registers and flags in `regs` (eax to edi in order, flags last), runs it until its `ret`,
  /// leaves what it left in `regs`, and puts every register of the caller back.
  void callNear(u32 entry, u32 (&regs)[8], u32& flags, u64 limit = 100'000'000);

  std::string where() const;
  std::string history() const;
  u32 startEip() const { return startEip_; }  ///< where the instruction being run began

 private:
  struct Operand {
    bool isReg = false;
    int reg = 0;
    int seg = DS;
    u32 off = 0;
  };
  u32 linear(int segment, u32 off, int size);
  u8 fetch8() { u8 v = read8(CS, eip); eip += 1; return v; }
  u16 fetch16() { u16 v = read16(CS, eip); eip += 2; return v; }
  u32 fetch32() { u32 v = read32(CS, eip); eip += 4; return v; }
  u32 fetchImm(int size) { return size == 1 ? fetch8() : size == 2 ? fetch16() : fetch32(); }
  u32 getReg(int n, int size) const;
  void setReg(int n, int size, u32 v);
  Operand modrm(u8 m);
  u32 get(const Operand& o, int size);
  void set(const Operand& o, int size, u32 v);
  void setSzp(u32 v, int size);
  u32 alu(int op, u32 a, u32 b, int size);
  u32 shift(int op, u32 v, int count, int size);
  u32 doubleShift(bool left, u32 dst, u32 src, int count, int size);
  void string(u8 opcode, int size);
  bool condition(int cc) const;
  void twoByte();
  void group3(int size, const Operand& o, int sub);
  void loadSegment(int segment, u16 selector);
  void pushSeg(int segment) { push(sel[segment], opsz_); }
  [[noreturn]] void bad(const char* what, u32 code);

  Bus& bus_;
  int opsz_ = 4, adsz_ = 4;      ///< this instruction's operand and address sizes
  int segOverride_ = -1;
  int rep_ = 0;                  ///< 0 none, 1 repe, 2 repne
  u16 startSel_ = 0;
  u32 startEip_ = 0;
  static constexpr int kHistory = 64;
  u64 history_[kHistory]{};
  int historyAt_ = 0;
  u32 stopAt_ = 0xffffffff;      ///< callFar's return address
};

}  // namespace oracle32
