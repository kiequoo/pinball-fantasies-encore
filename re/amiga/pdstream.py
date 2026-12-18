import struct
TR=0x1862
def load(n):
    d=open('dsk/pd%d.dsk'%n,'rb').read()
    nt=struct.unpack('>H',d[6:8])[0]; bpt=struct.unpack('>H',d[8:10])[0]
    tr={}
    for t in range(nt):
        h=d[12+t*bpt:12+(t+1)*bpt]
        typ=struct.unpack('>H',h[:2])[0]; off,ln=struct.unpack('>II',h[16:24])
        if typ==78: tr[t]=d[off:off+ln]
        elif typ==1: tr[t]=None
    return tr
class Stream:
    def __init__(s,n): s.tr=load(n)
    def read(s,off,n):
        out=bytearray()
        while n>0:
            t,o=divmod(off,TR); b=s.tr.get(t)
            if b is None: raise KeyError('track %d not custom data'%t)
            k=min(n,TR-o); out+=b[o:o+k]; off+=k; n-=k
        return bytes(out)
