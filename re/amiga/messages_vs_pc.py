import re
def ok(s):
    if len(s)<6 or len(s)>70: return False
    if re.search(r"[^A-Z0-9 >\-!?.,'^:]",s): return False
    letters=sum(c.isalpha() for c in s)
    words=[w for w in s.split(' ') if len(w)>=2]
    return letters>=0.65*len(s) and len(words)>=1 and re.search(r'[AEIOU]',s) and not re.search(r'(.)\1\1',s) and all(re.search(r'[AEIOUY]',w) or not w.isalpha() for w in words)
def msgs(path,amiga):
    d=open(path,'rb').read(); out=set()
    for m in re.finditer(rb"[ -~]{5,}",d):
        s=m.group().decode()
        if amiga: s=s.replace('_',' ')
        s=s.replace('^','>'); s=re.sub(r' +',' ',s).strip()
        if ok(s): out.add(s)
    return out
pairs={'TABLE1':'pfa2/pinfilea','TABLE2':'pfa1/pinfileb','TABLE3':'pfa3/pinfilec','TABLE4':'pfa4/pinfiled'}
for t,a in pairs.items():
    pc=msgs(f'PCDIR/{t}.PRG',False); am=msgs(f'x/{a}.dat',True)
    print(f'=== {t}: pc {len(pc)} amiga {len(am)} common {len(pc&am)}')
    print(' PC only    :',' | '.join(sorted(pc-am)))
    print(' AMIGA only :',' | '.join(sorted(am-pc)))
