import sys,struct
sys.path.insert(0,'.')
from hunks import parse
from capstone import *
path,out=sys.argv[1],sys.argv[2]
sizes,h=parse(path)
code=h[0][2]
md=Cs(CS_ARCH_M68K,CS_MODE_M68K_000|CS_MODE_BIG_ENDIAN)
md.skipdata=True
relocs=set()
for hh,offs in h[0][3]:
    for o in offs: relocs.add((o,hh))
f=open(out,'w')
for i in md.disasm(code,0):
    mark=''
    f.write(f'{i.address:06x}  {code[i.address:i.address+i.size].hex():<24} {i.mnemonic} {i.op_str}\n')
