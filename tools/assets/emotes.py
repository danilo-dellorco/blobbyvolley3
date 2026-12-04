"""Emote icons of the quick chat (gfx/emote_*.bmp, 64x64).

The font has no emoji, so the quick chat draws these as images (QuickChat.cpp).
Same conventions as generate.py: pure black is the transparency key, the navy
outline keeps the antialiased edges non-black, BOX downsampling.

Usage:  python -I tools/assets/emotes.py --out assets
"""
from __future__ import annotations

import argparse
import math
from pathlib import Path

from PIL import Image, ImageDraw

INK = (27, 35, 64)
YELLOW = (255, 206, 60)
YELLOW_DK = (232, 162, 30)
WHITE = (250, 249, 244)
BLUE = (90, 180, 245)
CORAL = (255, 105, 92)
RED = (226, 62, 52)
ORANGE = (255, 150, 40)
SKIN = (255, 204, 120)

N = 64
SS = 4
W = int(2.6 * SS)   # outline width


def P(*v):
    return [x * SS for x in v]


def canvas():
    img = Image.new("RGB", (N * SS, N * SS), (0, 0, 0))
    return img, ImageDraw.Draw(img)


def face(d, col=YELLOW):
    d.ellipse(P(4, 4, 60, 60), fill=col)
    # a darker chin, then the outline over it
    d.chord(P(4, 4, 60, 60), 40, 140, fill=YELLOW_DK if col == YELLOW else tuple(int(c * 0.85) for c in col))
    d.ellipse(P(4, 4, 60, 60), outline=INK, width=W)


def eyes(d, y=26, r=4.2):
    for x in (23, 41):
        d.ellipse(P(x - r, y - r * 1.25, x + r, y + r * 1.25), fill=INK)


def happy(d):
    face(d)
    eyes(d)
    d.arc(P(18, 24, 46, 48), 25, 155, fill=INK, width=W)


def laugh(d):
    face(d)
    for x in (23, 41):   # squeezed eyes
        d.arc(P(x - 6, 22, x + 6, 32), 200, 340, fill=INK, width=W)
    d.chord(P(17, 30, 47, 52), 0, 180, fill=INK)
    d.chord(P(21, 40, 43, 52), 20, 160, fill=CORAL)
    for x0 in (6, 50):   # tears
        d.ellipse(P(x0, 30, x0 + 8, 40), fill=BLUE, outline=INK, width=int(1.4 * SS))


def cool(d):
    face(d)
    d.rounded_rectangle(P(12, 20, 30, 33), radius=4 * SS, fill=INK)
    d.rounded_rectangle(P(34, 20, 52, 33), radius=4 * SS, fill=INK)
    d.line(P(28, 23, 36, 23), fill=INK, width=W)
    d.line(P(15, 23, 20, 23), fill=(110, 130, 190), width=int(1.6 * SS))
    d.arc(P(24, 32, 46, 48), 20, 120, fill=INK, width=W)


def wow(d):
    face(d)
    for x in (23, 41):
        d.ellipse(P(x - 6, 18, x + 6, 32), fill=WHITE, outline=INK, width=int(1.8 * SS))
        d.ellipse(P(x - 3, 22, x + 3, 29), fill=INK)
    d.ellipse(P(26, 37, 38, 51), fill=INK)


def sad(d):
    face(d)
    eyes(d, 27)
    d.arc(P(20, 40, 44, 56), 200, 340, fill=INK, width=W)
    d.polygon(P(44, 33, 40, 43, 48, 43), fill=BLUE)
    d.ellipse(P(40, 39, 48, 47), fill=BLUE, outline=INK, width=int(1.4 * SS))


def angry(d):
    face(d, (250, 120, 70))
    d.line(P(15, 18, 28, 24), fill=INK, width=int(3.4 * SS))
    d.line(P(49, 18, 36, 24), fill=INK, width=int(3.4 * SS))
    eyes(d, 30, 3.6)
    d.arc(P(20, 40, 44, 56), 200, 340, fill=INK, width=W)


def thumbs(d):
    # the fist with the thumb up
    d.rounded_rectangle(P(16, 28, 50, 58), radius=7 * SS, fill=SKIN, outline=INK, width=W)
    d.rounded_rectangle(P(22, 6, 34, 34), radius=6 * SS, fill=SKIN, outline=INK, width=W)
    d.rectangle(P(24, 26, 32, 33), fill=SKIN)
    for y in (36, 43, 50):   # fingers
        d.line(P(30, y, 48, y), fill=INK, width=int(1.8 * SS))
    d.rounded_rectangle(P(6, 30, 16, 58), radius=3 * SS, fill=BLUE, outline=INK, width=W)


def fire(d):
    outer = [(32, 4), (40, 16), (50, 22), (54, 38), (48, 54), (32, 60), (16, 54), (10, 38), (16, 26), (22, 30), (24, 16)]
    d.polygon(P(*[c for p in outer for c in p]), fill=ORANGE, outline=INK, width=W)
    inner = [(32, 24), (40, 36), (42, 46), (32, 54), (22, 46), (24, 36), (28, 38)]
    d.polygon(P(*[c for p in inner for c in p]), fill=YELLOW)
    d.ellipse(P(27, 44, 37, 54), fill=(255, 240, 170))


EMOTES = {
    "happy": happy, "laugh": laugh, "cool": cool, "wow": wow,
    "sad": sad, "angry": angry, "thumbs": thumbs, "fire": fire,
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="assets")
    out = Path(ap.parse_args().out) / "gfx"
    out.mkdir(parents=True, exist_ok=True)
    for name, fn in EMOTES.items():
        img, d = canvas()
        fn(d)
        img.resize((N, N), Image.BOX).save(out / f"emote_{name}.bmp", format="BMP")


if __name__ == "__main__":
    main()
