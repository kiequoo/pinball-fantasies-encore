#!/usr/bin/env python3
"""Writes src/engine/dreams/PdDeluxe.inc: how Pinball Dreams Deluxe's PD.EXE (GOG's `DREAMS1`) lies
against the 1993 release's, for the Dreams engine to read the Deluxe program by.

The Dreams engine is written from the 1993 program's data segment, at its addresses. The Deluxe
program is the same game rebuilt (3000-3fff of its rules line up instruction for instruction), with
a data segment of 39600 bytes in place of 40816, the stretches they share in other places, and the
words that hold addresses of the data and the routines moved with them. So the Deluxe data segment is
put back in the 1993 layout when it is loaded: each stretch the two share where 1993 has it, and each
word that differs read through a table of the Deluxe values and what 1993 has for them.

  python3 re/genpd.py <1993 DREAMS folder> <Deluxe DREAMS1 folder>

Nothing it reads is kept in the repository."""
import collections, difflib, pathlib, subprocess, sys, tempfile

here = pathlib.Path(__file__).parent.resolve()
exec(compile((here / 'gendeluxe.py').read_text().split('def main')[0], 'gendeluxe', 'exec'))  # blocks()
here = pathlib.Path(__file__).parent.resolve()
dest = here.parent / 'src' / 'engine' / 'dreams' / 'PdDeluxe.inc'

OLD_DATA, NEW_DATA = 0x0a59, 0x08bd
# 1993's sound segment (PD.EXE 1c0d) and the file offset of the ball's picture, which Deluxe carries
# in other places (its lists of the sounds are in the small block after the data segment, 1268)
OLD_SOUND, NEW_SOUND, BALL_AT = 0x1c0d, 0x1268, 0x12724
JINGLE_LISTS, EFFECT_LISTS, MAIN_TUNES, PERIODS, TUNE_LISTS = 0x3ae, 0x4ba7, 0x3ba, 0x4baf, 0x3a2 + 4

fuzzy = set()
votes = []


def pieces(cells):
    out, s = [], None
    for i in cells:
        if s and i == s[1]: s[1] = i + 1
        else:
            s = [i, i + 1]
            out.append(s)
    return out


def align_map(old_dir, new_dir):
    """the line-up of the two programs' code and variables that re/align.py makes"""
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        for name, folder in (('old', old_dir), ('new', new_dir)):
            (tmp / (name + '-src')).mkdir()
            (tmp / (name + '-src') / 'PD.EXE').write_bytes((pathlib.Path(folder) / 'PD.EXE').read_bytes())
            subprocess.run([sys.executable, str(here / 'disasm.py'), str(tmp / (name + '-src')), str(tmp / name)],
                           check=True, capture_output=True)
        for name in ('old', 'new'):
            (tmp / (name + '-t')).mkdir()
            (tmp / (name + '-t') / 'TABLE8_seg0010.asm').write_bytes((tmp / name / 'PD_EXE_seg0000.asm').read_bytes())
        subprocess.run([sys.executable, str(here / 'align.py'), '8', '8', str(tmp / 'old-t'), str(tmp / 'new-t'), str(tmp)],
                       check=True, capture_output=True)
        return (tmp / 'map_8_8.txt').read_text().splitlines()


def chain(points):
    """the longest run of the code's (1993 address, Deluxe address) pairs that keeps their order: a wrong
    vote is one that crosses its fellows"""
    points = sorted(set(points))
    best, prev = [], []
    for k, (a, b) in enumerate(points):
        best.append(1), prev.append(-1)
        for m in range(k):
            if points[m][1] < b and points[m][0] < a and best[m] + 1 > best[k]: best[k], prev[k] = best[m] + 1, m
    k = max(range(len(points)), key=lambda q: best[q]) if points else -1
    out = []
    while k >= 0:
        out.append(points[k])
        k = prev[k]
    out = out[::-1]
    # a mark that lies far from both of its fellows is a wrong vote, not a move of the data
    keep = [m for q, m in enumerate(out)
            if q == 0 or q == len(out) - 1 or min(abs((m[1] - m[0]) - (out[r][1] - out[r][0])) for r in (q - 1, q + 1)) <= 100]
    return keep


def line_up(o, n):
    """for each byte of the 1993 segment, the place of its fellow in the Deluxe one (or None). The code
    says where some of the variables went; between two of them the bytes of the two programs are
    lined up (they are in the same order), and what is left of a stretch that has the same length in
    both is taken as it stands (the addresses it holds changed, not its places)."""
    where = [None] * len(o)
    fuzzy.clear()
    marks = [(0, 0)] + [(a, b) for a, b in chain(votes) if 0 < a < len(o) and 0 < b < len(n)] + [(len(o), len(n))]
    for (a0, b0), (a1, b1) in zip(marks, marks[1:]):
        if a1 <= a0 or b1 <= b0: continue
        oo, nn = o[a0:a1], n[b0:b1]
        if a1 - a0 == b1 - b0:
            for k in range(a1 - a0): where[a0 + k] = b0 + k
            fuzzy.update(k for k in range(a0, a1) if o[k] != n[b0 + k - a0])
            continue
        got = [False] * (a1 - a0)
        blocks_ = [m for m in difflib.SequenceMatcher(None, oo, nn, autojunk=False).get_matching_blocks()
                   if m.size >= 4 or m.size >= 2 and (m.a == 0 or m.a + m.size == a1 - a0)]
        # (records that look alike match a record off: a short stretch must lie where the marks on either
        # side of the window, or a long stretch in it, say)
        allowed = {b0 - a0, b1 - a1} | {m.b - m.a for m in blocks_ if m.size >= 16}
        keep = [m for m in blocks_ if m.size >= 16]
        for m in keep:
            for k in range(m.size): where[a0 + m.a + k], got[m.a + k] = b0 + m.b + k, True
        # between them, only at the shifts that are allowed, the longest stretches first
        runs_ = []
        for sh in allowed:
            k = 0
            while k < a1 - a0:
                if 0 <= k + sh < b1 - b0 and oo[k] == nn[k + sh]:
                    e = k
                    while e < a1 - a0 and 0 <= e + sh < b1 - b0 and oo[e] == nn[e + sh]: e += 1
                    if e - k >= 4: runs_.append((e - k, k, sh))
                    k = e
                else: k += 1
        taken = [False] * (b1 - b0)
        for k in range(a1 - a0):
            if got[k]: taken[where[a0 + k] - b0] = True
        for size, k, sh in sorted(runs_, reverse=True):
            if any(got[c] or taken[c + sh] for c in range(k, k + size)): continue
            for c in range(k, k + size): where[a0 + c], got[c], taken[c + sh] = b0 + c + sh, True, True
        # what is between two matched stretches of one shift, shorter than a record, changed in place
        k = 0
        while k < a1 - a0:
            if got[k]: k += 1; continue
            e = k
            while e < a1 - a0 and not got[e]: e += 1
            before = where[a0 + k - 1] - (a0 + k - 1) if k > 0 and got[k - 1] else None
            after = where[a0 + e] - (a0 + e) if e < a1 - a0 and got[e] else None
            shift = before if before is not None else after
            if shift is not None and (before == after or before is None or after is None ) and e - k < 64 \
                    and 0 <= a0 + k + shift and a0 + e + shift <= len(n):
                for c in range(k, e): where[a0 + c] = a0 + c + shift
                fuzzy.update(range(a0 + k, a0 + e))
            k = e
    fuzzy.update({k ^ 1 for k in fuzzy if k ^ 1 < len(o) and where[k ^ 1] is not None})
    return where


def main(old_dir, new_dir):
    old, _ = blocks(pathlib.Path(old_dir) / 'PD.EXE')
    new, _ = blocks(pathlib.Path(new_dir) / 'PD.EXE')
    o, n = dict(old)[OLD_DATA], dict(new)[NEW_DATA]
    map_lines = align_map(old_dir, new_dir)
    votes[:] = [(int(f[1], 16), int(f[2], 16)) for f in (l.split() for l in map_lines) if len(f) >= 3 and f[0] in ('data', 'idx')]
    where = line_up(o, n)
    codes = [(int(f[1], 16), int(f[2], 16), int(f[3], 16)) for f in (l.split() for l in map_lines) if f and f[0] == 'code']
    out = ['// Written by re/genpd.py from the line-up of the two PD.EXE. Do not edit.',
           '//   PD_DX_RUN(first, last, shift)  1993 data segment first..last lies at +shift in the Deluxe one',
           '//   PD_DX_FIX / PD_DX_CODE / sounds: see below', '']
    runs, s = [], None
    for i, j in enumerate(where):
        if j is None: s = None; continue
        if s and s[2] == j - i and s[1] == i: s[1] = i + 1
        else:
            s = [i, i + 1, j - i]
            runs.append(s)
    for first, last, shift in runs: out.append(f'PD_DX_RUN(0x{first:04x}, 0x{last:04x}, {shift})')
    # the sounds: where each table's lists are in Deluxe's small block, found by what 1993 has in them
    raw_old = (pathlib.Path(old_dir) / 'PD.EXE').read_bytes()
    raw_new = (pathlib.Path(new_dir) / 'PD.EXE').read_bytes()
    sound_old = raw_old[1024 + OLD_SOUND * 16: 1024 + OLD_SOUND * 16 + 0x4c10]
    sound_new = dict(new)[NEW_SOUND]
    word = lambda b, at: b[at] | (b[at + 1] << 8)
    out += ['', '//   PD_DX_JINGLES(table, place)  the 18 jingles of a table are at place in the block after the Deluxe data segment',
            '//   PD_DX_EFFECTS(table, place)  its 19 effects are records of four bytes from there, the sample the third',
            '//   PD_DX_KEPT(table, tune0, tune1, period, main tune)  what Deluxe has no list of, or keeps unchanged: 1993\'s',
            '//   PD_DX_BALL(offset in the program\'s image)  the ball\'s picture, which is the same bytes']
    for t in range(4):
        jingles = sound_old[word(sound_old, JINGLE_LISTS + 2 * t):][:18]
        effects = sound_old[word(sound_old, EFFECT_LISTS + 2 * t):][:19]
        j = [k for k in range(len(sound_new) - 18) if sound_new[k] == jingles[0] and sound_new[k + 2:k + 18] == jingles[2:18]]
        e = [k for k in range(len(sound_new) - 80) if all(sound_new[k + 4 * i + 2] == effects[i] for i in range(19))]
        assert len(j) == 1 and len(e) == 1, (t, j, e)
        tunes = sound_old[word(sound_old, TUNE_LISTS + 2 * t):][:2]
        out += [f'PD_DX_JINGLES({t}, 0x{j[0]:04x})', f'PD_DX_EFFECTS({t}, 0x{e[0]:04x})',
                f'PD_DX_KEPT({t}, {tunes[0]}, {tunes[1]}, {word(sound_old, PERIODS + 2 * t)}, {sound_old[MAIN_TUNES + t]})']
    ball = raw_new.find(raw_old[BALL_AT:BALL_AT + 48])
    assert ball >= 0
    out.append(f'PD_DX_BALL(0x{ball - word(raw_new, 8) * 16:04x})')
    out += ['', '//   PD_DX_CODE(first, last, where the first is in Deluxe)  1993 code (cs:) first..last']
    out += [f'PD_DX_CODE(0x{a:04x}, 0x{b:04x}, 0x{c:04x})' for a, b, c in codes]
    back = {j: i for i, j in enumerate(where) if j is not None}
    marks = chain(votes)
    counted = collections.Counter(b - a for a, b in marks)
    shifts = {k for k, c in counted.items() if c >= 3 and k != 0}

    def of_data(w):  # what 1993 calls the data the Deluxe word w is the address of
        if w in back: return back[w]
        return [w - (b - a) for a, b in [(a, b) for a, b in marks if b <= w][-3:]]

    def of_code(w, v):
        return any(first - 0x80 <= v <= last + 0x80 and w - v == to - first for first, last, to in codes)

    out += ['', '//   PD_DX_FIX(1993 address, value)  the word there is an address in Deluxe, which 1993 has as this']
    fixed = set()
    for c in list(range(0, len(o) - 1, 2)) + list(range(1, len(o) - 1, 2)):
        if where[c] is None or where[c + 1] != where[c] + 1 or c in fixed or c + 1 in fixed: continue
        w, v = n[where[c]] | (n[where[c] + 1] << 8), o[c] | (o[c + 1] << 8)
        if w == v: continue
        mark = len(out)
        if (w, v) == (NEW_DATA, OLD_DATA): out.append(f'PD_DX_FIX(0x{c:04x}, 0x{v:04x})')  # (the segment itself)
        elif of_code(w, v): out.append(f'PD_DX_FIX(0x{c:04x}, 0x{v:04x})')  # (the code's line-up and the cells agree)
        elif (x := of_data(w)) is not None and (x == v if isinstance(x, int) else v in x): out.append(f'PD_DX_FIX(0x{c:04x}, 0x{v:04x})')
        elif w >= 0x100 and v >= 0x100 and w - v in shifts: out.append(f'PD_DX_FIX(0x{c:04x}, 0x{v:04x})')  # (moved as a whole stretch of the data moved)
        if len(out) > mark: fixed.update((c, c + 1))
    # (the engine lays the maps out as 1993 did, and these are places in them: the flippers' shapes)
    out += ['', '//   the places of the flippers\' shapes in the maps, which the engine lays out as 1993 did']
    for c in (0x80b3, 0x80b5, 0x80b7, 0x80b9, 0x80bb, 0x80bd):
        out.append(f'PD_DX_FIX(0x{c:04x}, 0x{o[c] | (o[c + 1] << 8):04x})')
    dest.write_text('\n'.join(out) + '\n')
    mapped = sum(1 for j in where if j is not None)
    print(f'{mapped} of {len(o)} bytes placed in {len(runs)} stretches; {sum(1 for l in out if l.startswith("PD_DX_FIX"))} addresses; wrote {dest}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
