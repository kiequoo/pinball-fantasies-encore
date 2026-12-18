import struct,sys
def parse(path):
    d=open(path,'rb').read(); p=0
    def u32():
        nonlocal p; v=struct.unpack('>I',d[p:p+4])[0]; p+=4; return v
    assert u32()==0x3f3
    while u32(): pass
    n=u32(); f=u32(); l=u32()
    sizes=[u32() for _ in range(l-f+1)]
    out=[]
    while p<len(d):
        t=u32()&0x3fffffff
        if t in(0x3e9,0x3ea,0x3eb):
            n=u32(); 
            data=d[p:p+n*4] if t!=0x3eb else b''
            if t!=0x3eb: p+=n*4
            out.append([t,n*4,data,[]])
        elif t==0x3ec:
            while True:
                c=u32()
                if c==0:break
                h=u32(); offs=[u32() for _ in range(c)]
                out[-1][3].append((h,offs))
        elif t==0x3f2: pass
        elif t==0x3f0 or t==0x3f1: 
            n=u32(); p+=n*4
        else: print('hunk',hex(t),p); break
    return sizes,out
if __name__=='__main__':
    s,o=parse(sys.argv[1]); print([hex(x) for x in s])
    for t,n,data,r in o: print(hex(t),n,len(data),sum(len(x[1]) for x in r))
