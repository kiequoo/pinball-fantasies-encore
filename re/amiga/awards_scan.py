import sys,struct,json
sys.path.insert(0,'.')
from hunks import parse
def valid(b): return all((x>>4)<10 and (x&15)<10 for x in b)
def val(b): return int(''.join('%02x'%x for x in b))
def scan(path):
    s,h=parse(path); c=h[0][2]; rows=[]
    o=4
    while o<len(c)-16:
        p=struct.unpack('>I',c[o-4:o])[0]
        if 0x23000<=p<0x26000 and c[o:o+2]==b'\0\0' and valid(c[o+2:o+8]) and c[o+8:o+10]==b'\0\0' and valid(c[o+10:o+16]):
            sc=val(c[o+2:o+8]); bo=val(c[o+10:o+16])
            if sc or bo:
                rows.append((o-4,p,sc,bo,c[o+16:o+34].hex(' ',2)))
                o+=16; continue
        o+=2
    return rows,c
if __name__=='__main__':
    rows,c=scan(sys.argv[1])
    for r in rows: print(f'@{r[0]:06x} tune {r[1]:x} score {r[2]:>9} bonus {r[3]:>8}  | {r[4]}')
    print(len(rows),'records')
