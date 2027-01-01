#!/usr/bin/env python3
"""Unpacks the `TSL!` files of the Amiga Pinball Illusions (main.bin, intro.bin, Table00n.bin) into hunk bodies, one file each.

    venv/bin/python3 re/amiga/tsl_unpack.py <Pinball (the loader, from disk 1)> <file.bin> <out dir>

A file is `TSL!`, a word with the number of hunks, a table of (memory flags, size) for each, and then each hunk as it is loaded:
`ATN!`, the unpacked length, the packed length, the packed bytes and a 38-byte trailer. The packing is a cruncher the loader
takes apart at $7be of its code; that routine is run here as it is, on a 68000 (machine68k, which amitools installs), so that
no unpacker is written again from its listing (a first one, by hand, went wrong on the fifth hunk). A hunk body is the offset
of its relocation table, the code or data, and the relocations. Nothing it makes is kept in the repo (the game's files stay on
the machine). Needs: pip install amitools machine68k capstone.
"""
import struct, sys, os
sys.path.insert(0, '/home/kiequoo/dev/pinball-mirage-anthology/re/amiga')
from machine68k import CPUType, Machine
from hunks import parse

def load_decruncher(pinball):
    s, h = parse(pinball)
    return h[0][2][0x7be:0x930]

def unpack_all(code, blob_list):
    outs = []
    for blob, size in blob_list:
        m = Machine(CPUType.M68000, 4096)
        mem = m.mem
        mem.w_block(0x7be, code)
        mem.w16(0xa00, 0x60fe)
        mem.w32(4, 0x30000)
        mem.w16(0x30000 - 0x27c, 0x4e75)
        base = 0x40000
        mem.w_block(base, blob)
        sp = 0x3f000
        m.cpu.w_sp(sp - 4)
        mem.w32(sp - 4, 0xa00)
        m.cpu.w_reg(8, base)  # a0 (register 8 = a0)
        m.cpu.w_pc(0x7be)
        for _ in range(100000):
            m.cpu.execute(10000)
            if m.cpu.r_pc() == 0xa00: break
        else:
            raise RuntimeError('did not finish')
        outs.append(bytes(mem.r_block(base, size)))
    return outs

if __name__ == '__main__':
    pinball, path, outdir = sys.argv[1:4]
    code = load_decruncher(pinball)
    d = open(path, 'rb').read()
    n = struct.unpack_from('>H', d, 4)[0]
    ents = [struct.unpack_from('>II', d, 6 + 8 * i) for i in range(n)]
    at = 6 + 8 * n
    os.makedirs(outdir, exist_ok=True)
    blobs = []
    for flags, size in ents:
        if d[at:at+4] != b'ATN!':
            print('not packed at', at, d[at:at+8].hex()); break
        packed = struct.unpack_from('>I', d, at + 8)[0]
        blobs.append((d[at:at + packed + 50], size))
        at += packed + 50
    for i, o in enumerate(unpack_all(code, blobs)):
        open(os.path.join(outdir, 'hunk%02d.bin' % i), 'wb').write(o)
        print(i, len(o), o[:8].hex())
    print('end', at, len(d))
