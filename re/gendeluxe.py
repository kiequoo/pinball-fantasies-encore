#!/usr/bin/env python3
"""Writes src/engine/table/MapsDeluxe.inc: where the 1994 release's table programs' addresses are in
Pinball Fantasies Deluxe's (GOG's `PFD/FANTASY`), for the engine to read the Deluxe programs by.

The Deluxe programs are the 1994 ones rebuilt: the same source with a few small changes, linked
with their parts in another order. So, for each table, every instruction lines up (re/align.py:
99.7 of a hundred do), and the line-up says where each variable, routine and number the engine
uses has gone. The engine's own addresses stay the 1994 ones (Maps.inc); this file is the second
step, from a 1994 table's addresses to the same table's in Deluxe.

  python3 re/gendeluxe.py <1994 FANTASY folder> <Deluxe PFD/FANTASY folder>

It needs ndisasm, as re/disasm.py does. Nothing it reads is kept in the repository."""
import collections, difflib, pathlib, re, struct, subprocess, sys, tempfile

here = pathlib.Path(__file__).parent
dest = here.parent / 'src' / 'engine' / 'table' / 'MapsDeluxe.inc'


def blocks(path):
    """The program's segments, as re/disasm.py has them: [(value, bytes)] by value, and the entry cs."""
    d = pathlib.Path(path).read_bytes()
    h = struct.unpack('<14H', d[:28])
    image = d[h[4] * 16:]
    values = set()
    for i in range(h[3]):
        off, seg = struct.unpack_from('<HH', d, h[12] + 4 * i)
        at = seg * 16 + off
        if at + 1 < len(image): values.add(struct.unpack_from('<H', image, at)[0])
    values = sorted(v for v in values if v * 16 < len(image))
    out = []
    for n, v in enumerate(values):
        end = values[n + 1] * 16 if n + 1 < len(values) else len(image)
        out.append((v, image[v * 16:end]))
    return out, h[11]


def pair_segments(t, old_path, new_path):
    """Which of the new program's segments is each of the old one's. The art is the same bytes,
    so those pair by contents; the code, the second code segment and the data, which are not, by
    what they are."""
    old, old_cs = blocks(old_path)
    new, new_cs = blocks(new_path)
    pairs, used = {}, set()
    for v, b in old:
        for k, (w, c) in enumerate(new):
            if k not in used and b == c and len(b) > 64:
                pairs[v] = w
                used.add(k)
                break
    # the rest by role: code (where the program starts), the second code segment (5248 bytes in
    # every table), and the data segment (the one that is left, and nearly as long as the old one)
    left_old = [(v, b) for v, b in old if v not in pairs]
    left_new = [(k, w, c) for k, (w, c) in enumerate(new) if k not in used]
    role = {}
    for v, b in left_old:
        role[v] = 'code' if v == old_cs else 'shared' if len(b) == 5248 else 'data'
    take = {}
    for k, w, c in left_new:
        r = 'code' if w == new_cs else 'shared' if len(c) == 5248 else 'data'
        take[r] = (k, w)
    for v, r in role.items():
        pairs[v] = take[r][1]
    # the frame table, the one block of the four that is the same bytes: it is the first of the
    # old program's blocks after the second code segment
    old_values = [v for v, _ in old]
    return pairs, old_cs, new_cs, role, old_values


def votes(map_file):
    m = {'code': [], 'data': {}, 'idx': {}, 'imm': {}, 'csdata': {}, 'target': {}, 'imm_all': {}}
    for line in pathlib.Path(map_file).read_text().splitlines():
        f = line.split()
        if not f or f[0].startswith('#') or f[0] == 'small': continue
        if f[0] == 'code': m['code'].append((int(f[1], 16), int(f[2], 16), int(f[3], 16)))
        elif int(f[1], 16) <= 0xffff and int(f[2], 16) <= 0xffff:
            m[f[0]][int(f[1], 16)] = int(f[2], 16)
            if f[0] == 'imm': m['imm_all'].setdefault(int(f[1], 16), set()).add(int(f[2], 16))
    return m


def clean_shifts(data):
    """The runs of one shift along the variables' addresses, with the lone votes that disagree with
    both neighbours taken out (a number that happens to look like an address)."""
    keys = sorted(data)
    kept = [(a, data[a] - a) for a in keys]
    changed = True
    while changed:
        changed = False
        for i in range(1, len(kept) - 1):
            if kept[i][1] != kept[i - 1][1] and kept[i - 1][1] == kept[i + 1][1]:
                del kept[i]
                changed = True
                break
    runs, last = [], None
    for a, sh in kept:
        if sh != last: runs.append((a, sh)); last = sh
    return runs


def aligned_shifts(old_path, new_path, old_ds, new_ds):
    """How far each stretch of the data segment has moved, from the two segments laid beside each
    other: the runs of the same bytes of some length ([from, to, shift]). The bytes cannot say
    where a stretch of zeros has gone, which is what the line-up of the code is for; but where
    they match they are the surest word there is."""
    old, _ = blocks(old_path); new, _ = blocks(new_path)
    a = dict(old)[old_ds]; b = dict(new)[new_ds]
    sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
    return [(m.a, m.a + m.size, m.b - m.a) for m in sm.get_matching_blocks() if m.size >= 64]


def settle(data, solid):
    """The line-up's votes for the variables' places, without those a solid stretch of matching
    bytes contradicts, and the runs of shifts (from, shift) there are, the votes' lone strays out
    and the solid stretches in."""
    ok = {a: b for a, b in data.items() if all(not (lo <= a < hi) or b - a == sh for lo, hi, sh in solid)}
    runs = dict(clean_shifts(ok))
    for lo, hi, sh in solid: runs[lo] = sh
    # the shift a stretch's end leaves off with is the next vote's or the next stretch's
    out, last = [], None
    for a in sorted(runs):
        if runs[a] != last: out.append((a, runs[a])); last = runs[a]
    return ok, out


def widen(runs, a, b):
    """Each run of the code's line-up, grown over the bytes beside it that are the same under its
    shift: the line-up is of instructions, and a routine can begin where the 1994 listing was
    reading a data word as one. `a` and `b` are the two code segments' bytes."""
    runs = sorted(runs)
    out = []
    for n, (first, last, to) in enumerate(runs):
        shift = to - first
        floor = out[-1][1] + 1 if out else 0
        while first > floor and 0 <= first - 1 + shift < len(b) and a[first - 1] == b[first - 1 + shift]:
            first -= 1
        ceil = runs[n + 1][0] - 1 if n + 1 < len(runs) else len(a) - 1
        while last < ceil and last + 1 + shift < len(b) and a[last + 1] == b[last + 1 + shift]:
            last += 1
        out.append((first, last, first + shift))
    # a short gap between two runs of one shift is the same code with other operands (or a word the
    # 1994 listing read as an instruction): the runs join if most of its bytes agree under the shift
    joined = [out[0]] if out else []
    for first, last, to in out[1:]:
        pf, pl, pt = joined[-1]
        gap = range(pl + 1, first)
        if to - first == pt - pf and 0 < len(gap) <= 16 and \
           sum(a[i] == b[i + to - first] for i in gap) * 2 >= len(gap):
            joined[-1] = (pf, last, pt)
        else:
            joined.append((first, last, to))
    return joined


def main(old, new):
    old, new = pathlib.Path(old), pathlib.Path(new)
    out = ['// Written by re/gendeluxe.py from the line-up of the 1994 table programs with Deluxe\'s. Do not edit.',
           '//   ENCORE_DX_LAYOUT(table, entry cs, code, second code, frame table, data)  Deluxe\'s own segments',
           '//   ENCORE_DX_SEG(table, 1994 segment, Deluxe segment)',
           '//   ENCORE_DX_DATA / INDEXED / VALUE / CODE_DATA / TARGET(table, 1994 address, Deluxe address)',
           '//   ENCORE_DX_SHIFT(table, from, shift)  the variables from this 1994 address on have moved this far',
           '//   ENCORE_DX_CODE(table, first, last, where the first is in Deluxe)', '']
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        for name, folder in (('old', old), ('new', new)):
            (tmp / (name + '-src')).mkdir()
            for f in ['INTRO', 'TABLE1', 'TABLE2', 'TABLE3', 'TABLE4']:
                (tmp / (name + '-src') / f'{f}.PRG').write_bytes((folder / f'{f}.PRG').read_bytes())
            subprocess.run([sys.executable, str(here / 'disasm.py'), str(tmp / (name + '-src')), str(tmp / name)],
                           check=True, capture_output=True)
        for t in (1, 2, 3, 4):
            subprocess.run([sys.executable, str(here / 'align.py'), str(t), str(t), str(tmp / 'old'), str(tmp / 'new'), str(tmp)],
                           check=True, capture_output=True)
            m = votes(tmp / f'map_{t}_{t}.txt')
            pairs, old_cs, new_cs, role, old_values = pair_segments(t, old / f'TABLE{t}.PRG', new / f'TABLE{t}.PRG')
            new_of = lambda role_name: next(pairs[v] for v, r in role.items() if r == role_name)
            # the frame table: the 1994 block just before the data segment's
            frame_old = old_values[old_values.index(next(v for v, r in role.items() if r == 'data')) - 1]
            out.append(f'ENCORE_DX_LAYOUT({t}, 0x{new_cs:04x}, 0x{new_of("code"):04x}, 0x{new_of("shared"):04x}, '
                       f'0x{pairs[frame_old]:04x}, 0x{new_of("data"):04x})')
            for v in sorted(pairs): out.append(f'ENCORE_DX_SEG({t}, 0x{v:04x}, 0x{pairs[v]:04x})')
            # a 1994 address is a variable, a field of one, or a number: the line-up says it as the
            # first, the second or the third (as Program::data looks them up), and each is kept apart
            old_data = next(v for v, r in role.items() if r == 'data')
            solid = aligned_shifts(old / f'TABLE{t}.PRG', new / f'TABLE{t}.PRG', old_data, new_of('data'))
            data, runs = settle(m['data'], solid)
            dropped = len(m['data']) - len(data)
            def shift_at(a):
                sh = 0
                for f, by in runs:
                    if f > a: break
                    sh = by
                return sh
            # a table's address that the line-up says stayed where it was, in a stretch that moved, or
            # that a solid stretch of matching bytes contradicts, is a stray (the same operand in two
            # instructions that are not the same instruction): left out, the stretch's shift places it
            m['idx'] = {a: b for a, b in m['idx'].items()
                        if all(not (lo <= a < hi) or b - a == sh for lo, hi, sh in solid) and not (a >= 0x100 and b == a and shift_at(a) != 0)}
            # a number the line-up saw as itself, where the data has moved, is a place the program loads
            # as a number (a list's address in a register, a count of the same value elsewhere): what the
            # engine asks about by name is the place, so it is given the place
            # one number can be a place in one instruction and a plain number in another (0adf was a
            # list's address in one and a count's in the next): when some instruction took it as the
            # place its stretch moved to, that is the place
            m['imm'] = {a: (a + shift_at(a) if a >= 0x100 and shift_at(a) != 0 and (b == a or a + shift_at(a) in m['imm_all'].get(a, ())) else b)
                        for a, b in m['imm'].items()}
            for kind, name in (('data', 'DATA'), ('idx', 'INDEXED'), ('imm', 'VALUE')):
                for a in sorted(data if kind == 'data' else m[kind]):
                    b = data[a] if kind == 'data' else m[kind][a]
                    out.append(f'ENCORE_DX_{name}({t}, 0x{a:04x}, 0x{b:04x})')
            for a, sh in runs: out.append(f'ENCORE_DX_SHIFT({t}, 0x{a:04x}, {sh})')
            print(f'  table {t}: {dropped} votes the bytes contradict were dropped; shifts: ' + ' '.join(f'{a:04x}:{sh:+d}' for a, sh in runs))
            for a in sorted(m['csdata']): out.append(f'ENCORE_DX_CODE_DATA({t}, 0x{a:04x}, 0x{m["csdata"][a]:04x})')
            for a in sorted(m['target']): out.append(f'ENCORE_DX_TARGET({t}, 0x{a:04x}, 0x{m["target"][a]:04x})')
            old_blocks, new_blocks = dict(blocks(old / f'TABLE{t}.PRG')[0]), dict(blocks(new / f'TABLE{t}.PRG')[0])
            wide = widen(m['code'], old_blocks[old_cs], new_blocks[new_of('code')])
            for first, last, to in wide: out.append(f'ENCORE_DX_CODE({t}, 0x{first:04x}, 0x{last:04x}, 0x{to:04x})')
            print(f'TABLE{t}: {len(pairs)} segments, {len(data)} data, {len(m["csdata"])} code variables, {len(m["target"])} targets, {len(m["code"])} runs')
    dest.write_text('\n'.join(out) + '\n')


main(sys.argv[1], sys.argv[2])
