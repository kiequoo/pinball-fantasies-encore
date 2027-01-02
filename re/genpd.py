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

USE_GAPS = False  # (homes in the unplaced stretches of 1993's data were tried: too little room, and a top bit ends a list: see PdRules.cpp negative())
NEEDED = set()  # (the homes' objects that lie over the end of their stretch: they are copied whole, by a second run)
HOME = 0xc000  # where Pinball Dreams 2's own lists are put, above 1993's data segment (which ends at 9f70)
OLD_DATA, NEW_DATA = 0x0a59, 0x08bd
# (Pinball Dreams 2's PD2.EXE is the same build: its data segment and sounds are elsewhere; see re/genpd2.py)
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


def code_entry_points(raw, blocks_, data_segment):
    """the places the program's code calls (near calls: e8 and the distance), for telling a routine's address from a
    data one in a list that holds both"""
    code = dict(blocks_)[0]
    return {(p + 3 + (code[p + 1] | code[p + 2] << 8 | (-0x10000 if code[p + 2] & 0x80 else 0))) & 0xffff
            for p in range(len(code) - 2) if code[p] == 0xe8}


def ball_shape(b, at):
    """whether a sprite of four planes of 15 rows (a skip, a count of at most 6, and that many dots) is at `at`"""
    p = at
    for _ in range(4):
        if b[p] != 15: return False
        p += 1
        for _ in range(15):
            skip, count = b[p], b[p + 1]
            if skip > 6 or not 0 < count <= 6: return False
            p += 2 + count
    return True


def align_map(old_dir, new_dir, new_exe='PD.EXE'):
    """the line-up of the two programs' code and variables that re/align.py makes"""
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        for name, folder, exe in (('old', old_dir, 'PD.EXE'), ('new', new_dir, new_exe)):
            (tmp / (name + '-src')).mkdir()
            (tmp / (name + '-src') / 'PD.EXE').write_bytes((pathlib.Path(folder) / exe).read_bytes())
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


def main(old_dir, new_dir, new_exe='PD.EXE', new_data=None, new_sound=None, prefix='PD_DX', out_path=None, pointers=False, extra_runs=(), old_data=None, only_maps=False, copies=()):
    """`pointers`: the new program's lists of the effects are read from the words at 3ba of its small block
    (Pinball Dreams 2 has the jingles of Deluxe's block, and its own effects), not found by 1993's contents"""
    new_data = new_data or NEW_DATA
    old_data = old_data or OLD_DATA
    new_sound = new_sound or NEW_SOUND
    old, _ = blocks(pathlib.Path(old_dir) / 'PD.EXE')
    new, _ = blocks(pathlib.Path(new_dir) / new_exe)
    o, n = dict(old)[old_data], dict(new)[new_data]
    map_lines = align_map(old_dir, new_dir, new_exe)
    votes[:] = [(int(f[1], 16), int(f[2], 16)) for f in (l.split() for l in map_lines) if len(f) >= 3 and f[0] in ('data', 'idx')]
    where = line_up(o, n)
    for first, last, shift, *force in extra_runs:  # stretches the line-up cannot place, by hand (1993 first..last, at +shift; True: whatever it placed there is wrong)
        for i in range(first, last):
            assert force or where[i] is None, hex(i)
            where[i] = i + shift
    homes = []
    copy_of = {}
    copy_sizes = {}
    def tgt(w):  # the place a word that is the address w in the new program lies at in 1993's layout: a copy of the object, or the place
        if w in back and back[w] >= HOME and w in copy_of: return copy_of[w]
        if w in back and back[w] >= HOME:
            for first, last in homes:
                if first <= w < last:
                    if last - w < 0x28 and w not in copy_of: NEEDED.add(w)
                    break
        return back[w]
    home_places = set()
    if pointers:
        # a short stretch lined up elsewhere, between two long ones at the same shift, is a false match (the same kind of record lies in
        # another list): the data around it did not move, so it did not either
        changed = True
        while changed:
            changed = False
            stretches = []
            for i, j in enumerate(where):
                if j is None: continue
                if stretches and stretches[-1][1] == i - 1 and stretches[-1][2] == j - i: stretches[-1][1] = i
                else: stretches.append([i, i, j - i])
            for k in range(1, len(stretches) - 1):
                (f0, l0, s0), (f1, l1, s1), (f2, l2, s2) = stretches[k - 1], stretches[k], stretches[k + 1]
                if s0 == s2 != s1 and l1 - f1 < 40 and (l0 - f0 >= 40 or l2 - f2 >= 40) and f2 - l0 < l1 - f1 + 12:
                    for i in range(l0 + 1, f2): where[i] = i + s0
                    changed = True
                    break
                # (or several, between two long ones at one shift: what lies between them did not change in length)
                if changed: break
                for m_ in range(k + 1, min(k + 6, len(stretches))):
                    fa, la, sa = stretches[k - 1]
                    fb, lb, sb = stretches[m_]
                    if sa == sb and la - fa >= 60 and lb - fb >= 60 and fb - la <= 400 and any(st[2] != sa for st in stretches[k:m_]):
                        for i in range(la + 1, fb): where[i] = i + sa
                        changed = True
                        break
                if changed: break
    if pointers:
        # a stretch between two that lie at the same shift is the same data changed in place (1993's variables there)
        cells = [(i, j) for i, j in enumerate(where) if j is not None]
        prev = None
        for i, j in cells:
            if prev and j - i == prev[1] - prev[0] and i - prev[0] > 1:
                if all(where[k] is None for k in range(prev[0] + 1, i)):
                    for k in range(prev[0] + 1, i): where[k] = k + (j - i)
            prev = (i, j)
    if pointers:
        # Pinball Dreams 2's tables have lists of other lengths than 1993's: what the line-up could not place has a
        # home above 1993's data segment (a000 on), in the order it lies in
        used = {j for j in where if j is not None}
        j = 0
        while j < len(n):
            if j in used: j += 1; continue
            first = j
            while j < len(n) and j not in used: j += 1
            homes.append((first, min(j + 1, len(n))))  # (a byte over: an address may straddle the end)
        # (first in the places of 1993's data below 8000 that the line-up left unplaced: the engine takes an address with its top bit
        # set for the end of a list; what does not fit there goes above a000)
        free = []
        i = 0x0200
        while i < 0x8000:
            if i < len(where) and where[i] is None:
                f = i
                while i < 0x8000 and i < len(where) and where[i] is None: i += 1
                if USE_GAPS and i - f >= 24: free.append([f + 4, i - 4])  # (a gap of some length, its ends left as they are)
            else: i += 1
        home_places.clear()
        rest = []
        for first, last in homes:
            size = last - first
            for slot in free:
                if slot[1] - slot[0] >= size + 2:  # (two bytes of air between neighbours)
                    for k in range(size): where[slot[0] + 1 + k] = first + k; home_places.add(slot[0] + 1 + k)
                    slot[0] += size + 2
                    break
            else: rest.append((first, last))
        print('homes above a000:', sum(l - f for f, l in rest), 'bytes in', len(rest), 'stretches; below 8000:', sum(l - f for f, l in homes) - sum(l - f for f, l in rest))
        where.extend([None] * (HOME - len(where)))
        for first, last in rest:
            for k in range(first, last): where.append(k); home_places.add(len(where) - 1)
        # an object that lies over the end of a placed stretch into a home is copied whole to a home of its own (the engine reads
        # its fields at fixed distances from the address); the words that point to it point to the copy
        for first, size in copies:
            start = len(where)
            for k in range(size): where.append(first + k); home_places.add(len(where) - 1)
            copy_of[first] = start; copy_sizes[first] = size
        assert len(where) <= 0x10000, hex(len(where))
    codes = [(int(f[1], 16), int(f[2], 16), int(f[3], 16)) for f in (l.split() for l in map_lines) if f and f[0] == 'code']
    out = [f'// Written by re/genpd.py from the line-up of the 1993 PD.EXE and {new_exe}. Do not edit.',
           f'//   {prefix}_RUN(first, last, shift)  1993 data segment first..last lies at +shift in {new_exe}\'s',
           f'//   {prefix}_FIX / {prefix}_CODE / sounds: see below', '']
    runs, s = [], None
    for i, j in enumerate(where):
        if j is None: s = None; continue
        if s and s[2] == j - i and s[1] == i: s[1] = i + 1
        else:
            s = [i, i + 1, j - i]
            runs.append(s)
    for first, last, shift in runs: out.append(f'{prefix}_RUN(0x{first:04x}, 0x{last:04x}, {shift})')
    if only_maps:  # (the referee's: Deluxe's program against PD2.EXE: the data's runs and the code's)
        out += ['', f'//   {prefix}_CODE(first, last, where the first is in {new_exe})  the old program\'s code (cs:) first..last']
        out += [f'{prefix}_CODE(0x{a:04x}, 0x{b:04x}, 0x{c:04x})' for a, b, c in codes]
        (out_path or dest).write_text('\n'.join(out) + '\n')
        print(f'{sum(1 for j in where if j is not None)} of {len(o)} bytes placed in {len(runs)} stretches, {len(codes)} of code; wrote {out_path or dest}')
        return
    # the sounds: where each table's lists are in Deluxe's small block, found by what 1993 has in them
    raw_old = (pathlib.Path(old_dir) / 'PD.EXE').read_bytes()
    raw_new = (pathlib.Path(new_dir) / new_exe).read_bytes()
    sound_old = raw_old[1024 + OLD_SOUND * 16: 1024 + OLD_SOUND * 16 + 0x4c10]
    sound_new = dict(new)[new_sound]
    word = lambda b, at: b[at] | (b[at + 1] << 8)
    out += ['', f'//   {prefix}_JINGLES(table, place)  the 18 jingles of a table are at place in the block after the data segment',
            f'//   {prefix}_EFFECTS(table, place)  its 19 effects are records of four bytes from there, the sample the third',
            f'//   {prefix}_KEPT(table, tune0, tune1, period, main tune)  what the program has no list of, or keeps unchanged: 1993\'s',
            f'//   {prefix}_BALL(offset in the program\'s image)  the ball\'s picture, which is the same bytes']
    for t in range(4):
        jingles = sound_old[word(sound_old, JINGLE_LISTS + 2 * t):][:18]
        effects = sound_old[word(sound_old, EFFECT_LISTS + 2 * t):][:19]
        j = [k for k in range(len(sound_new) - 18) if sound_new[k] == jingles[0] and sound_new[k + 2:k + 18] == jingles[2:18]]
        e = [k for k in range(len(sound_new) - 80) if all(sound_new[k + 4 * i + 2] == effects[i] for i in range(19))]
        if pointers: e = [word(sound_new, 0x3ba + 2 * t)]
        assert len(j) == 1 and len(e) == 1, (t, j, e)
        tunes = sound_old[word(sound_old, TUNE_LISTS + 2 * t):][:2]
        out += [f'{prefix}_JINGLES({t}, 0x{j[0]:04x})', f'{prefix}_EFFECTS({t}, 0x{e[0]:04x})',
                f'{prefix}_KEPT({t}, {tunes[0]}, {tunes[1]}, {word(sound_old, PERIODS + 2 * t)}, {sound_old[MAIN_TUNES + t]})']
    ball = raw_new.find(raw_old[BALL_AT:BALL_AT + 48])
    if pointers and ball < 0:  # Dreams 2 has a ball of its own colours: found as the sprite it is, four planes of 15 rows
        ball = next(k for k in range(word(raw_new, 8) * 16, len(raw_new) - 400) if ball_shape(raw_new, k))
    assert ball >= 0
    out.append(f'{prefix}_BALL(0x{ball - word(raw_new, 8) * 16:04x})')
    out += ['', f'//   {prefix}_CODE(first, last, where the first is in {new_exe})  1993 code (cs:) first..last']
    out += [f'{prefix}_CODE(0x{a:04x}, 0x{b:04x}, 0x{c:04x})' for a, b, c in codes]
    back = {}
    for i, j in enumerate(where):
        if j is not None and (j not in back or i not in home_places): back[j] = i
    marks = chain(votes)
    counted = collections.Counter(b - a for a, b in marks)
    shifts = {k for k, c in counted.items() if c >= 3 and k != 0}

    def of_data(w):  # what 1993 calls the data the Deluxe word w is the address of
        if w in back: return back[w]
        return [w - (b - a) for a, b in [(a, b) for a, b in marks if b <= w][-3:]]

    def of_code(w, v):
        return any(first - 0x80 <= v <= last + 0x80 and w - v == to - first for first, last, to in codes)

    out += ['', f'//   {prefix}_FIX(1993 address, value)  the word there is an address in {new_exe}, which 1993 has as this']
    fixed = set()
    fixed_targets = set()
    targets_lamps = set(range(0x700, 0x900))

    def texty(c):  # the word lies in the middle of a text (its bytes and the ones around them are letters)
        if where[c] is None: return False
        at = where[c]
        if at < 2 or at + 4 > len(n): return False
        if any(n[k] == 0x4b and n[k + 1] == 0x05 for k in (at - 1, at + 1) if k + 1 < len(n)): return True  # (a segment word, 054b, of a pair with a colours' offset)
        around = n[at - 2:at + 4]
        return all(0x20 <= x < 0x5f for x in around) and sum(1 for x in around if 0x41 <= x <= 0x5a) >= 3
    for c in list(range(0, len(o) - 1, 2)) + list(range(1, len(o) - 1, 2)):
        if where[c] is None or where[c + 1] != where[c] + 1 or c in home_places or c + 1 in home_places or texty(c): continue
        w = n[where[c]] | (n[where[c] + 1] << 8)
        if w in copy_of:
            out.append(f'{prefix}_FIX(0x{c:04x}, 0x{copy_of[w]:04x})'); fixed.update((c, c + 1))
    for c in list(range(0, len(o) - 1, 2)) + list(range(1, len(o) - 1, 2)):
        if where[c] is None or where[c + 1] != where[c] + 1 or c in fixed or c + 1 in fixed or c in home_places or c + 1 in home_places or texty(c): continue
        w, v = n[where[c]] | (n[where[c] + 1] << 8), o[c] | (o[c + 1] << 8)
        if w == v: continue
        mark = len(out)
        if (w, v) == (new_data, OLD_DATA): out.append(f'{prefix}_FIX(0x{c:04x}, 0x{v:04x})')  # (the segment itself)
        elif of_code(w, v): out.append(f'{prefix}_FIX(0x{c:04x}, 0x{v:04x})')  # (the code's line-up and the cells agree)
        elif (x := of_data(w)) is not None and (x == v if isinstance(x, int) else v in x): out.append(f'{prefix}_FIX(0x{c:04x}, 0x{v:04x})'); fixed_targets.add(w)
        elif w >= 0x100 and v >= 0x100 and w - v in shifts:  # (moved as a whole stretch of the data moved)
            # (Pinball Dreams 2's lists differ in length, so where the word points is the place it has in 1993's layout, not what 1993 had)
            out.append(f'{prefix}_FIX(0x{c:04x}, 0x{(tgt(w) if pointers and w in back else v):04x})'); fixed_targets.add(w)
        if len(out) > mark: fixed.update((c, c + 1))
    # an address with a flag in its top bits (8000: arm it, 4000: an event): the address is the word's low 14 bits
    for c in list(range(0, len(o) - 1, 2)) + list(range(1, len(o) - 1, 2)):
        if where[c] is None or where[c + 1] != where[c] + 1 or c in fixed or c + 1 in fixed or c in home_places or c + 1 in home_places or texty(c): continue
        w, v = n[where[c]] | (n[where[c] + 1] << 8), o[c] | (o[c + 1] << 8)
        if w == v or not (w & 0xc000) or (w & 0xc000) != (v & 0xc000) or w == 0xffff: continue
        wb, vb = w & 0x3fff, v & 0x3fff
        if wb >= 0x100 and vb >= 0x100 and (back.get(wb) == vb or (wb in back and False)):
            out.append(f'{prefix}_FIX(0x{c:04x}, 0x{v:04x})'); fixed.update((c, c + 1)); fixed_targets.add(wb)
    if pointers:
        # the lamp addresses in the tables' targets (0900..0d80, the word after the flags): PD2's number is the same as
        # 1993's by chance, but it is PD2's address of the lamp, and 1993's place for that lamp is another
        for c in range(0x200, 0x8000, 2):
            if where[c] is None or where[c + 1] != where[c] + 1 or c in fixed or c + 1 in fixed or c in home_places or c + 1 in home_places: continue
            w, v = n[where[c]] | (n[where[c] + 1] << 8), o[c] | (o[c + 1] << 8)
            if 0x900 <= c < 0xd80 or (o[c - 2] in (4, 5, 6, 7, 8) and o[c - 1] in (0, 0xff)):
                pass
            else: continue
            if w == v and 0x700 <= w < 0x900 and w in back and back[w] != w and 0x700 <= back[w] < 0x900 and (w in targets_lamps):
                out.append(f'{prefix}_FIX(0x{c:04x}, 0x{back[w]:04x})'); fixed.update((c, c + 1))
        # the words that lead to what has a home: where the 1993 word at the same place is an address too (the list
        # the two have is the same kind), and in the lists of PD2's own (no 1993 word to ask: the values that the
        # aligned lists point at, and a PD2 address that is the start of a home, say it is an address)
        targets = {t for t in (fixed_targets) if t >= 0x200}
        code_targets = {t for t in (code_entry_points(raw_new, new, new_data)) }
        in_home = lambda a: a in back and back[a] in home_places
        home_starts = {first for first, last in homes}
        home_back = {j: i for i, j in enumerate(where) if j is not None and i in home_places}
        home_fixes = 0
        out += ['', f'//   and the addresses of what has a home, and the addresses among what has one']
        for c in list(range(0, len(o) - 1, 2)) + list(range(1, len(o) - 1, 2)):
            if where[c] is None or where[c + 1] != where[c] + 1 or c in fixed or c + 1 in fixed or c in home_places or c + 1 in home_places or texty(c): continue
            w, v = n[where[c]] | (n[where[c] + 1] << 8), o[c] | (o[c + 1] << 8)
            if w != v and in_home(w) and v >= 0x200 and w not in code_targets and (c % 2 == 0 or w in targets or w in home_starts):
                out.append(f'{prefix}_FIX(0x{c:04x}, 0x{tgt(w):04x})'); fixed.update((c, c + 1)); home_fixes += 1
        # a placed word that holds the address of something other words point at, where 1993 has another word (0 say)
        for c in range(0, len(o) - 1, 2):
            if where[c] is None or where[c + 1] != where[c] + 1 or c in fixed or c + 1 in fixed or c in home_places or texty(c): continue
            w, v = n[where[c]] | (n[where[c] + 1] << 8), o[c] | (o[c + 1] << 8)
            if w != v and w in targets and w not in code_targets and w in back and 0x300 <= w < 0x9000:
                out.append(f'{prefix}_FIX(0x{c:04x}, 0x{tgt(w):04x})'); fixed.update((c, c + 1)); home_fixes += 1
        for first, last in homes:
            for a in range(first, last - 1):
                d = home_back.get(a)
                if d is None or d in fixed or d + 1 in fixed or home_back.get(a + 1) != d + 1: continue
                w = n[a] | (n[a + 1] << 8)
                if w < 0x200 or w not in back or w in code_targets and w not in targets: continue
                if w in targets or (in_home(w) and w in home_starts) or (d % 2 == 0 and 0x300 <= w < 0x9000 and w in back and back[w] % 2 == 0 and back[w] < 0x9000 and (w & 0xff) != 0 and not texty(d)):
                    out.append(f'{prefix}_FIX(0x{d:04x}, 0x{tgt(w):04x})'); fixed.update((d, d + 1)); home_fixes += 1
        for first, start in copy_of.items():
            for off in range(0, copy_sizes[first] - 1):
                d, a = start + off, first + off
                if d in fixed or d + 1 in fixed: continue
                w = n[a] | (n[a + 1] << 8)
                if w < 0x200 or w not in back or (w in code_targets and w not in targets): continue
                if w in targets or (d % 2 == 0 and w < 0x9000 and w in back and back[w] % 2 == 0 and back[w] < 0x9000 and (w & 0xff) != 0 and not texty(d)) or in_home(w):
                    out.append(f'{prefix}_FIX(0x{d:04x}, 0x{tgt(w):04x})'); fixed.update((d, d + 1))
        print(f'{home_fixes} addresses lead to what has a home, or lie in it')
    # (the engine lays the maps out as 1993 did, and these are places in them: the flippers' shapes)
    out += ['', '//   the places of the flippers\' shapes in the maps, which the engine lays out as 1993 did']
    for c in (0x80b3, 0x80b5, 0x80b7, 0x80b9, 0x80bb, 0x80bd):
        v = o[c] | (o[c + 1] << 8)
        if pointers and c == 0x80bb and where[c] is not None: v = n[where[c]] | (n[where[c] + 1] << 8)  # (the sines' place in the colours' segment: PD2's own)
        out.append(f'{prefix}_FIX(0x{c:04x}, 0x{v:04x})')
    (out_path or dest).write_text('\n'.join(out) + '\n')
    mapped = sum(1 for j in where if j is not None)
    print(f'{mapped} of {len(o)} bytes placed in {len(runs)} stretches; {sum(1 for l in out if l.startswith(prefix + "_FIX"))} addresses; wrote {out_path or dest}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
