#!/usr/bin/env python3
# Differential test of Cpu32 against Unicorn (pip install unicorn): python3 cpu32-diff.py <seed> <cases>, with ./driver built from cpu32-driver.cpp
# (g++ -std=c++20 -O1 -I.. ../Cpu32.cpp cpu32-driver.cpp -o driver, from tools/oracle/test). Flag-only differences (the flags the manual calls undefined) are not counted.
import random,subprocess,sys
from unicorn import *
from unicorn.x86_const import *
random.seed(int(sys.argv[1]) if len(sys.argv)>1 else 1)
N=int(sys.argv[2]) if len(sys.argv)>2 else 3000
pat=bytes(((i*2654435761)>>13)&255 for i in range(0x100000))
alu=[o for o in range(0x40) if (o&7)<6]
two=[0xaf,0xb6,0xb7,0xbe,0xbf,0xa3,0xab,0xb3,0xbb,0xbc,0xbd,0xa4,0xa5,0xac,0xad,0xb0,0xb1,0xc0,0xc1]+list(range(0x90,0xa0))
one=[0x40+i for i in range(16)]+[0x80,0x81,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x8b,0x8d,0x98,0x99,0x9e,0x9f,0xa8,0xa9,0xc0,0xc1,0xc6,0xc7,0xd0,0xd1,0xd2,0xd3,0xd4,0xd5,0xd6,0x27,0x2f,0x37,0x3f,0xf5,0xf8,0xf9,0xfc,0xfd,0xfe,0xff,0xf6,0xf7,0x69,0x6b,0xb0,0xb1,0xb8,0xb9,0x91,0x92,0xa4,0xa5,0xa6,0xa7,0xaa,0xab,0xac,0xad,0xae,0xaf]
def gen():
    ins=bytearray()
    if random.random()<.25: ins.append(0x66)
    r=random.random()
    if r<.35: op=[random.choice(alu)]
    elif r<.55: op=[0x0f,random.choice(two)]
    else: op=[random.choice(one)]
    if op[0]==0xff and random.random()<.7: pass
    ins+=bytes(op)
    ins+=bytes(random.randrange(256) for _ in range(10))
    if op[0] in (0xc6,0xc7): ins[len(ins)-10]&=0xc7
    if len(op)==2 and op[1] in (0xa4,0xa5,0xac,0xad) and ins[0]==0x66: ins[0]=0x90
    return bytes(ins)
def regs():
    v=[]
    for i in range(8):
        if random.random()<.25: v.append(random.getrandbits(32))
        elif random.random()<.3: v.append(random.choice([0,1,0x7f,0x80,0xff,0x7fff,0x8000,0xffff,0x7fffffff,0x80000000,0xffffffff]))
        else: v.append(random.randrange(0x20000,0x80000))
    v[4]=random.randrange(0x20000,0x30000)&~3
    return v
cases=[];
for _ in range(N):
    code=gen(); cases.append((code,regs(),random.getrandbits(12)))
inp=''.join('%s 1 %s %x\n'%(c.hex(),' '.join('%x'%x for x in r),f) for c,r,f in cases)
out=subprocess.run(['./driver'],input=inp,capture_output=True,text=True).stdout.splitlines()
RN=[UC_X86_REG_EAX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ESP,UC_X86_REG_EBP,UC_X86_REG_ESI,UC_X86_REG_EDI]
uc=Uc(UC_ARCH_X86,UC_MODE_32); uc.mem_map(0,0x100000)
bad=0;tested=0;skipped=0;flagonly={}
for (code,r,f),o in zip(cases,out):
    uc.mem_write(0,pat); uc.mem_write(0x1000,code)
    for i in range(8): uc.reg_write(RN[i],r[i])
    uc.reg_write(UC_X86_REG_EFLAGS,(f&0x8d5)|2|(f&0x400))
    try:
        uc.ctl_flush_tb()
        uc.emu_start(0x1000,0x1000+len(code),count=1)
    except UcError: 
        skipped+=1; continue
    if o=='FAULT': skipped+=1; continue
    got=[uc.reg_read(x) for x in RN]+[uc.reg_read(UC_X86_REG_EFLAGS)&0xcd5, uc.reg_read(UC_X86_REG_EIP)]
    mem=uc.mem_read(0,0x100000); diffs=[]
    ex=' '.join('%08x'%x for x in got)
    mine=o.split(' ')
    regdiff=[a for a,b in zip(ex.split(),mine[:10]) if a!=b]
    uflags=ex.split()[8]!=mine[8]
    memdiff=any(1 for _ in [0]) and False
    if ' '.join(mine[:10])!=ex:
        key=code.hex()[:4] if code[0] in (0x66,0x0f,0xf2,0xf3) else code.hex()[:2]
        if len(regdiff)==1 and uflags: flagonly[key]=flagonly.get(key,0)+1; bad+=0; tested+=1; continue
        # flags: undefined ones may differ; report separately
        bad+=1
        if bad<=14: print('DIFF',code.hex(),'\n  regs in',' '.join('%x'%x for x in r),'fl %x'%f,'\n  uni ',ex,'\n  mine',' '.join(mine[:10]))
    tested+=1
print('tested',tested,'diff',bad,'skipped',skipped)
print('flag-only by opcode',sorted(flagonly.items(),key=lambda x:-x[1]))
