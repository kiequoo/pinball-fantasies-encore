# PowerPacker 2.0 (PP20) decruncher, as the Pinball Dreams (Amiga) disk's own routine at 0x1ab6 does it.
def pp20(buf):
    assert buf[:4] == b'PP20', buf[:4]
    eff = list(buf[4:8])
    pos = len(buf)
    def nextlong():
        nonlocal pos
        pos -= 4
        return int.from_bytes(buf[pos:pos + 4], 'big')
    tail = nextlong(); size = tail >> 8; skip = tail & 0xff
    out = bytearray(size); a3 = size
    d5 = 1
    def getbit():
        nonlocal d5
        c = d5 & 1; d5 >>= 1
        if d5 == 0:
            d5 = nextlong()
            c2 = d5 & 1
            d5 = (d5 >> 1) | 0x80000000  # roxr with X = 1 (the sentinel shifted out)
            return c2
        return c
    def bits(n):
        v = 0
        for _ in range(n): v = (v << 1) | getbit()
        return v
    if skip:
        getbit(); d5 >>= (skip - 1)
    while True:
        if getbit() == 0:                     # a run of literals
            n = 0
            while True:
                t = bits(2); n += t
                if t != 3: break
            for _ in range(n + 1):
                a3 -= 1; out[a3] = bits(8)
            if a3 <= 0: break
        idx = bits(2); nb = eff[idx]; length = idx
        if idx == 3:
            if getbit() == 0: nb = 7
            off = bits(nb)
            while True:
                t = bits(3); length += t
                if t != 7: break
        else:
            off = bits(nb)
        length += 2  # addq #1 and then dbra: one more again
        for _ in range(length):
            out[a3 - 1] = out[a3 + off]; a3 -= 1  # move.b (a3,d3.w),-(a3): the source is read before the decrement
        if a3 <= 0: break
    return bytes(out)
