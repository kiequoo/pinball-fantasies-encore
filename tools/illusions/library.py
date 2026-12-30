#!/usr/bin/env python3
"""Lists, and takes the packed streams out of, the resource library at the end of Pinball Illusions' ILLUSION.EXE (docs/illusions.md).

    library.py list <ILLUSION.EXE>
    library.py raw  <ILLUSION.EXE> <name> <out file>     the file's packed stream, as it is stored (NLZW, not unpacked)
    library.py extract <ILLUSION.EXE> <folder>            every file, unpacked (tools/illusions/nlzw.py), under its own path

The library begins where the DOS stub ends (the MZ size, 0x5c50 here): a word with the number of files, a word with the length of the
header, and then the header's records: a name of bytes rotated left by 3 and ended by a zero, and three 32-bit numbers: where the file
is (from the library's start), its size unpacked, and the length of its packed stream. Each file is stored as a 32-bit size (the unpacked
one again) and then the stream.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nlzw  # noqa: E402


def read_library(path):
    data = open(path, 'rb').read()
    last, pages = struct.unpack('<HH', data[2:6])  # (the MZ header's bytes in the last page, and its pages)
    start = (pages - 1) * 512 + last
    count, length = struct.unpack('<HH', data[start:start + 4])
    at = start + 4
    entries = []
    for _ in range(count):
        end = data.index(b'\0', at)
        name = bytes(((b >> 3) | (b << 5)) & 255 for b in data[at:end]).decode('latin1')
        offset, size, packed = struct.unpack('<III', data[end + 1:end + 13])
        entries.append((name, offset, size, packed))
        at = end + 13
    if at != start + 4 + length:
        raise SystemExit('the header is %d bytes, not %d' % (at - start - 4, length))
    return data, start, entries


def main(argv):
    if len(argv) >= 3 and argv[1] == 'list':
        _, start, entries = read_library(argv[2])
        print('%d files, the library at 0x%x' % (len(entries), start))
        for name, offset, size, packed in entries:
            print('%-30s at %9d  unpacked %9d  packed %9d' % (name, offset, size, packed))
    elif len(argv) == 5 and argv[1] == 'raw':
        data, start, entries = read_library(argv[2])
        for name, offset, size, packed in entries:
            if name.upper() == argv[3].upper():
                stored_size = struct.unpack('<I', data[start + offset:start + offset + 4])[0]
                if stored_size != size:
                    raise SystemExit('the stored size %d is not the header\'s %d' % (stored_size, size))
                open(argv[4], 'wb').write(data[start + offset + 4:start + offset + 4 + packed])
                return
        raise SystemExit('no such file: ' + argv[3])
    elif len(argv) == 4 and argv[1] == 'extract':
        data, start, entries = read_library(argv[2])
        for name, offset, size, packed in entries:
            stream = data[start + offset + 4:start + offset + 4 + packed]
            unpacked = nlzw.unpack(stream, size)
            target = os.path.join(argv[3], *name.replace('\\', '/').split('/'))
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with open(target, 'wb') as out:
                out.write(unpacked)
            print('%-34s %9d bytes' % (name, len(unpacked)), flush=True)
    else:
        raise SystemExit(__doc__)


main(sys.argv)
