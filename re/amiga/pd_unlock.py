import machine68k as m
R=m.Register
t0=open('pdraw/track0.bin','rb').read()
mc=m.Machine(m.CPUType.M68000, 16384); mem=mc.mem; cpu=mc.cpu
mem.w_block(0x7aa00,t0); cpu.w_sp(0x7aa00); cpu.w_pc(0x7aa36); cpu.w_sr(0x2700)
steps=0; traced=0
while steps<3_000_000:
    pc=cpu.r_pc()
    if pc==0x7aaae: cpu.w_pc(0x7aac0); pc=0x7aac0
    if pc==0x7ae1e: print('reached the loader at 7ae1e after',steps,'steps,',traced,'traced'); break
    if pc==0x7abd4: print('FAILED: protection trap at',steps); break
    t=cpu.r_sr()&0x8000
    cpu.execute(1); steps+=1
    if t:  # the trace handler at 7ab62, by its effects
        nxt=cpu.r_pc(); a5=cpu.r_reg(R.A5)
        mem.w32(a5, (mem.r32(a5)^nxt)&0xffffffff)
        cpu.w_reg(R.D7, ((cpu.r_reg(R.D7)+nxt)^0x7ab6c)&0xffffffff)
        cpu.w_reg(R.D0, 0x7ab6c); traced+=1
else: print('no end; pc',hex(cpu.r_pc()))
out=bytes(mem.r_block(0x7aa00,len(t0)))
open('pdraw/track0_dec.bin','wb').write(out)
print('PROT?',out[0x420:0x424])
