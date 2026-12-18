#!/usr/bin/env python3
"""Fits a repainted Pinball Dreams banner into the menu's frame: dreamN.png for assets/hd.

    dreams_ai_banner.py <picture> <n> [--out <dir>] [--stretch <f>]

The picture is cropped of any black bars round it, set across the frame (about 2.33 to 1 as the
menu shows it) with its edges melting into a blurred, darker stretch of itself above and below,
and then squeezed to 1320 by 285, the shape the game draws back out. <stretch> is how much
taller than its own shape the picture is drawn (1.4 by default). Needs Pillow.
"""
import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageEnhance, ImageFilter

OUT_W, OUT_H, SHAPE = 1320, 285, 2.33


def crop_bars(im, level=12):
    """Takes off rows and columns along the edges that are black all the way across."""
    import numpy as np
    v = np.asarray(im.convert("L"))
    rows = np.where(v.max(axis=1) > level)[0]
    cols = np.where(v.max(axis=0) > level)[0]
    if not len(rows) or not len(cols):
        return im
    return im.crop((cols[0], rows[0], cols[-1] + 1, rows[-1] + 1))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("picture", type=Path)
    ap.add_argument("n", type=int)
    ap.add_argument("--out", type=Path, default=Path(__file__).resolve().parent.parent / "assets/hd")
    ap.add_argument("--stretch", type=float, default=1.4)
    a = ap.parse_args()

    art = crop_bars(Image.open(a.picture).convert("RGB"))
    w, h = OUT_W, round(OUT_W / SHAPE)  # the frame as seen
    shown = min(h, round(w * art.height / art.width * a.stretch))
    back = art.resize((w, h), Image.BICUBIC).filter(ImageFilter.GaussianBlur(h / 12))
    back = ImageEnhance.Brightness(back).enhance(0.6)
    sharp = art.resize((w, shown), Image.LANCZOS)
    top = (h - shown) // 2
    fade = min(36, shown // 4)
    mask = Image.new("L", (w, shown), 255)
    px = mask.load()
    for y in range(fade):
        v = round(255 * y / fade)
        for x in range(w):
            px[x, y] = px[x, shown - 1 - y] = v
    back.paste(sharp, (0, top), mask)
    a.out.mkdir(parents=True, exist_ok=True)
    path = a.out / f"dream{a.n}.png"
    back.resize((OUT_W, OUT_H), Image.LANCZOS).save(path, optimize=True)
    print(path)


main()
