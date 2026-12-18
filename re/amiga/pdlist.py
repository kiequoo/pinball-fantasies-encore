import sys,capstone
name=sys.argv[1]; start=int(sys.argv[2],16); end=int(sys.argv[3],16)
d=open('pdraw/%s_prog.bin'%name,'rb').read()
md=capstone.Cs(capstone.CS_ARCH_M68K,capstone.CS_MODE_M68K_000)
off=start-0x3000; lines=[]
while off<end-0x3000 and off<len(d)-12:
    got=False
    for i in md.disasm(d[off:off+12],0x3000+off,1):
        lines.append('%06x  %s %s'%(i.address,i.mnemonic,i.op_str)); off+=i.size; got=True
    if not got: lines.append('%06x  .word %04x'%(0x3000+off,int.from_bytes(d[off:off+2],'big'))); off+=2
open('pdraw/%s.lst'%name,'w').write('\n'.join(lines))
print(len(lines),'lines')
