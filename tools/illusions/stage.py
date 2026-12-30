#!/usr/bin/env python3
"""Draws the four tables' pictures from an unpacked Pinball Illusions library (docs/illusions.md).

    library.py extract <ILLUSION.EXE> <library folder>
    stage.py <library folder> <output folder>          writes table1.png .. table4.png

A table's picture is DATA/S00n/STAGE.M with the palette STAGE.C. The picture is an Amiga bitmap: 384 dots across and 600 rows, 8
bitplanes, each row's planes one after another (48 bytes a plane), the first plane the lowest bit of a dot's colour, the dot at the
high bit of a byte the leftmost. STAGE.C is 256 colours of three bytes (red, green, blue).
"""
import os
import sys

from PIL import Image

WIDTH_BYTES, ROWS, PLANES = 48, 600, 8


def read_stage(folder, table):
    base = os.path.join(folder, 'DATA', 'S00%d' % table)
    bits = open(os.path.join(base, 'STAGE.M'), 'rb').read()
    palette = open(os.path.join(base, 'STAGE.C'), 'rb').read()
    if len(bits) != WIDTH_BYTES * ROWS * PLANES or len(palette) != 768:
        raise SystemExit('STAGE.M or STAGE.C of table %d is not the size it should be' % table)
    width = WIDTH_BYTES * 8
    dots = bytearray(width * ROWS)
    for y in range(ROWS):
        for plane in range(PLANES):
            start = (y * PLANES + plane) * WIDTH_BYTES
            for xb in range(WIDTH_BYTES):
                value = bits[start + xb]
                if value:
                    for bit in range(8):
                        if value >> (7 - bit) & 1:
                            dots[y * width + xb * 8 + bit] |= 1 << plane
    picture = Image.frombytes('P', (width, ROWS), bytes(dots))
    picture.putpalette(palette)
    return picture.convert('RGB')


def main(argv):
    if len(argv) != 3:
        raise SystemExit(__doc__)
    os.makedirs(argv[2], exist_ok=True)
    for table in range(1, 5):
        read_stage(argv[1], table).save(os.path.join(argv[2], 'table%d.png' % table))
        print('table%d.png' % table)


main(sys.argv)
