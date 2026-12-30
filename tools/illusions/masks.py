#!/usr/bin/env python3
"""Draws a table's 1-bit layers from an unpacked Pinball Illusions library (docs/illusions.md).

    masks.py <library folder> <table 1-4> <output.png>      HIDE1.M, HIDE2.M and MASK2 side by side

Each is 336 dots across and 600 rows, 1 bit a dot, the high bit of a byte leftmost (42 bytes a row, 25,200 bytes).
"""
import os
import sys

from PIL import Image

WB, ROWS = 42, 600


def layer(path):
    data = open(path, 'rb').read()
    if len(data) != WB * ROWS:
        raise SystemExit('%s is not %d bytes' % (path, WB * ROWS))
    image = Image.new('L', (WB * 8, ROWS))
    pixels = image.load()
    for y in range(ROWS):
        for xb in range(WB):
            value = data[y * WB + xb]
            for bit in range(8):
                pixels[xb * 8 + bit, y] = 255 if value >> (7 - bit) & 1 else 0
    return image


def main(argv):
    if len(argv) != 4:
        raise SystemExit(__doc__)
    base = os.path.join(argv[1], 'DATA', 'S00%s' % argv[2])
    layers = [layer(os.path.join(base, n)) for n in ('HIDE1.M', 'HIDE2.M', 'MASK2')]
    sheet = Image.new('L', (WB * 8 * 3 + 20, ROWS), 128)
    for i, image in enumerate(layers):
        sheet.paste(image, (i * (WB * 8 + 10), 0))
    sheet.save(argv[3])


main(sys.argv)
