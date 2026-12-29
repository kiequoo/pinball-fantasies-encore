#!/usr/bin/env python3
"""Writes src/engine/game/IntroDeluxe.inc: how Pinball Fantasies Deluxe's INTRO.PRG (GOG's
`PFD/FANTASY`) lies against the 1994 release's, for Front to put it back in the 1994 layout, which
is the one it was written from.

The two are the same program rebuilt with changes: the pictures are the same bytes (found by
contents), the data segment lost 500 bytes and the code grew, the first slide is another picture.
The stretches the two share (found by laying the bytes side by side, as re/gendeluxe.py does for
the tables) say where each of the 1994 program's places is in the Deluxe one; the few places that
hold addresses and segments, which differ in value, are named for Front to mend.

  python3 re/genintro.py <1994 FANTASY folder> <Deluxe PFD/FANTASY folder>

Nothing it reads is kept in the repository."""
import difflib, pathlib, struct, sys

here = pathlib.Path(__file__).parent.resolve()
exec(compile((here / 'gendeluxe.py').read_text().split('def main')[0], 'gendeluxe', 'exec'))  # blocks()
here = pathlib.Path(__file__).parent.resolve()
dest = here.parent / 'src' / 'engine' / 'game' / 'IntroDeluxe.inc'

DATA, CODE_BLOCK_OLD, CODE_BLOCK_NEW = 0x80, 0x3499, 0x347a
# word places in the 1994 data segment that hold an address of the data segment (the pages' list,
# the scroll speeds' words) or a segment (the pictures')
POINTERS = [*range(0x4c01, 0x4c13, 2), 0x4e24, 0x4e26, 0x4e28]
SEGMENTS = [0x589e + 2 * i for i in range(7)]


def runs(a, b, shortest):
    sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
    return [(m.a, m.a + m.size, m.b - m.a) for m in sm.get_matching_blocks() if m.size >= shortest]


def main(old_dir, new_dir):
    old, _ = blocks(pathlib.Path(old_dir) / 'INTRO.PRG')
    new, _ = blocks(pathlib.Path(new_dir) / 'INTRO.PRG')
    out = ['// Written by re/genintro.py from the line-up of the two INTRO.PRG. Do not edit.',
           '//   INTRO_DX_SEG(1994 segment, Deluxe segment, length)  a picture: the same bytes',
           '//   INTRO_DX_RUN(block, from, to, shift)  from..to of the 1994 block lies at +shift in the Deluxe one',
           '//   INTRO_DX_POINTER(place, where) / INTRO_DX_SEGMENT(place, where)  a word that holds a data address / a segment, and where it is in the Deluxe one', '']
    used, pairs = set(), {}
    for v, b in old:
        for k, (w, c) in enumerate(new):
            if k not in used and b == c and len(b) > 64:
                pairs[v] = w
                used.add(k)
                break
    od, nd = dict(old), dict(new)
    for v in sorted(pairs): out.append(f'INTRO_DX_SEG(0x{v:04x}, 0x{pairs[v]:04x}, {len(od[v])})')
    for block, (o, n) in enumerate(((od[DATA], nd[DATA]), (od[CODE_BLOCK_OLD], nd[CODE_BLOCK_NEW]))):
        for first, last, shift in runs(o, n, 8): out.append(f'INTRO_DX_RUN({block}, 0x{first:04x}, 0x{last:04x}, {shift})')
    data_runs = runs(od[DATA], nd[DATA], 8)
    def where(place):  # a place that is not in a shared stretch lies as the stretch after it does
        return place + next(sh for first, last, sh in data_runs if last > place)
    for place in POINTERS: out.append(f'INTRO_DX_POINTER(0x{place:04x}, 0x{where(place):04x})')
    for place in SEGMENTS: out.append(f'INTRO_DX_SEGMENT(0x{place:04x}, 0x{where(place):04x})')
    dest.write_text('\n'.join(out) + '\n')
    print(f'{len(pairs)} pictures paired; wrote {dest}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
