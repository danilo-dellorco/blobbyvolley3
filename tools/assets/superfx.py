"""The super blob's aura (Ability::SUPER_BLOB): a light in the style of a
super saiyan aura. Flame tongues that rise straight up and flicker fast
(spiky at the top), bright at the rim, streaks of light running up through
them, rising sparks and now and then a crackle of lightning. It is light,
not smoke: the engine draws it additively (SuperAura.cpp), tinted by a pale
version of the blob's colour, and faint (the blob stays the main thing).

Prototype: doc/dev/ngpp/lightaura_preview.py (first meant for the ng++).

FRAMES frames of a seamless loop, LEVELS greys each (the engine tints them):
  gfx/superaura_NN_0.bmp   the body of the flames and their glow (the aura's colour)
  gfx/superaura_NN_1.bmp   the highlights: the rim, the core, sparks, bolts (near white)
the blob's centre at (CX, CY). Pure black is the transparency key.

    python -I tools/assets/superfx.py            the sprites
    python -I tools/assets/superfx.py --preview  preview_super.png: frames over blobs
"""
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

W, H = 152, 184          # sprite size (game px at scale 1)
CX, CY = 76, 121         # the blob's centre in it (as the dark aura)
FRAMES = 16              # played at 16 a second: a 1 s loop, the flames tremble fast
LEVELS = 2
SS = 3                   # supersampling of the field


def tongues(seed=7):
    """the flame tongues: angle from up (deg), height, half width (deg), phase, speed"""
    rnd = random.Random(seed)
    out = []
    for a in np.linspace(-165, 165, 23):
        up = math.cos(math.radians(a))          # 1 on top, -1 below
        h = (8 + 30 * max(0.0, up) ** 1.6) * rnd.uniform(0.75, 1.25)
        out.append((a + rnd.uniform(-5, 5), h, rnd.uniform(7, 12), rnd.uniform(0, 6.28), rnd.choice((1, 2, 3))))
    return out


TONGUES = tongues()


def field(t):
    """below 1 inside the aura; periodic in t (0..1)"""
    h, w = H * SS, W * SS
    y, x = np.mgrid[0:h, 0:w].astype(np.float32) / SS
    tau = 2 * math.pi * t
    cy0 = CY - 4
    # the flames rise: a wave rolling up the aura
    xs = x + 2.0 * np.sin(0.09 * y + 2 * tau) * np.clip((cy0 - y) / 60, 0, 1)
    ang = np.degrees(np.arctan2(xs - CX, cy0 - y))
    # an egg around the blob, taller above
    rx, up, down = 46.0, 60.0, 52.0
    dy = np.where(y < cy0, (cy0 - y) / up, (y - cy0) / down)
    dx = (xs - CX) / rx
    r = np.sqrt(dx ** 2 + dy ** 2)
    edge = np.ones_like(r)
    for a, hgt, wid, ph, sp in TONGUES:
        flick = 0.75 + 0.25 * math.sin(sp * tau + ph) + 0.12 * math.sin(2 * sp * tau + 2 * ph)
        d = np.abs(ang - a) / wid
        bump = np.clip(1 - d, 0, 1) ** 1.7 * (hgt * flick / up)
        edge = np.maximum(edge, 1 + bump)
    f = r / edge
    # the feet stand on the sand: the aura thins out below them
    f = f + np.maximum(0, y - (CY + 38)) / 16.0
    return f, x, y, tau


def down(a):
    """a supersampled field (0..1) to the sprite grid"""
    img = Image.fromarray(np.clip(a * 255, 0, 255).astype(np.uint8), "L")
    return np.array(img.resize((W, H), Image.BOX), np.float32) / 255


def bolts(k, rnd):
    """jagged lightning around the blob, in a few frames only"""
    if k % 8 not in (2, 3):
        return []
    segs = []
    for _ in range(2 if k % 8 == 2 else 1):
        a = rnd.uniform(-2.3, 2.3)
        r0 = rnd.uniform(26, 34)
        px, py = CX + math.sin(a) * r0, CY - 6 - math.cos(a) * r0 * 1.15
        pts = [(px, py)]
        for _ in range(6):
            a += rnd.uniform(-0.9, 0.9)
            step = rnd.uniform(5, 9)
            px += math.sin(a) * step
            py -= abs(math.cos(a)) * step * 0.9
            pts.append((px, py))
        segs.append(pts)
    return segs


def aura_frame(k):
    t = k / FRAMES
    rnd = random.Random(1000 + k)
    f, x, y, tau = field(t)
    inside = (f < 1).astype(np.float32)
    rim = np.clip((f - 0.62) / 0.38, 0, 1) ** 2.2
    # streaks of light running up the flames
    sway = 1.6 * np.sin(0.05 * y - 2 * tau)
    lines = np.clip(np.sin(0.34 * x + sway), 0, 1) ** 6
    run = 0.5 + 0.5 * np.sin(0.11 * y + 4 * tau + 0.2 * x)
    upper = np.clip((CY + 30 - y) / 120, 0, 1)
    body = inside * (0.1 + 0.62 * rim + 0.5 * lines * run * upper * (1 - rim))
    bodyi = Image.fromarray(np.clip(body * 255, 0, 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(1.2 * SS))
    b = np.array(bodyi.resize((W, H), Image.BOX), np.float32) / 255
    mask = Image.fromarray((inside * 255).astype(np.uint8), "L")
    halo = np.array(mask.filter(ImageFilter.GaussianBlur(6 * SS)).resize((W, H), Image.BOX), np.float32) / 255
    # level 0: the body and its glow
    lvl0 = np.clip(b * 0.95 + halo * 0.16, 0, 1)
    # level 1: the bright rim, a pale core around the blob, sparks, bolts
    ys, xs = np.mgrid[0:H, 0:W].astype(np.float32)
    dcore = np.sqrt(((xs - CX) / 38) ** 2 + ((ys - CY + 4) / 46) ** 2)
    core = np.clip(1.2 - dcore, 0, 1) ** 1.5
    rimd = down(inside * rim)
    lvl1 = np.clip(rimd ** 1.5 * 0.8 + core * 0.22, 0, 1)
    hi = Image.fromarray(np.clip(lvl1 * 255, 0, 255).astype(np.uint8), "L")
    d = ImageDraw.Draw(hi)
    for i in range(14):
        ph = (i * 0.137 + t * (1 + (i % 3))) % 1.0
        sx = CX + rnd.uniform(-44, 44) + 3 * math.sin(6.28 * (ph + i))
        sy = CY + 28 - ph * 120
        a = int(255 * (1 - ph))
        d.point((sx, sy), fill=a)
        if ph < 0.5:
            d.point([(sx - 1, sy), (sx + 1, sy), (sx, sy - 1), (sx, sy + 1)], fill=a // 2)
    segs = bolts(k, rnd)
    if segs:
        core_l = Image.new("L", (W * SS, H * SS), 0)
        dl = ImageDraw.Draw(core_l)
        for pts in segs:
            dl.line([(px * SS, py * SS) for px, py in pts], fill=255, width=SS)
        glow = core_l.filter(ImageFilter.GaussianBlur(2.5 * SS))
        c = np.array(core_l.resize((W, H), Image.BOX), np.float32) / 255
        g = np.array(glow.resize((W, H), Image.BOX), np.float32) / 255
        lvl1 = np.maximum(np.array(hi, np.float32) / 255, np.clip(c * 1.3 + g * 1.2, 0, 1))
    else:
        lvl1 = np.array(hi, np.float32) / 255
    out = []
    for a in (lvl0, lvl1):
        v = np.clip(a * 255, 0, 255).astype(np.uint8)
        v[v < 6] = 0   # below this nothing shows anyway (additive): no stray specks
        out.append(Image.fromarray(v, "L"))
    return out


# how the engine draws it (SuperAura.cpp): additive alphas behind the blob,
# the veil in front, and the colours (from the blob's)
BACK_ALPHA = (0.75, 0.30)
FRONT_ALPHA = (0.08, 0.0)


def palette(colour):
    """the aura's colours as the engine makes them (SuperAura.cpp): a
    saturated light near the blob's hue, turned 25 degrees; gold for grey"""
    import colorsys
    r, g, b = (c / 255.0 for c in colour)
    h, sat, v = colorsys.rgb_to_hsv(r, g, b)
    hue = 45.0 if sat <= 0.15 else h * 360.0 + 25.0
    main = np.array(colorsys.hsv_to_rgb((hue % 360) / 360, 0.85, 1.0), np.float32) * 255
    pale = np.array(colorsys.hsv_to_rgb((hue % 360) / 360, 0.6, 1.0), np.float32) * 255
    return main, pale


def preview(frames, path):
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    gfx = os.path.join(root, "assets", "gfx")
    blob = np.array(Image.open(os.path.join(gfx, "blobbym1.bmp")).convert("L"), np.float32)
    cells = []
    for bg in ((40, 40, 48), (214, 196, 150)):
        for colour in ((0, 0, 255), (255, 0, 0), (40, 200, 60), (150, 150, 165)):
            main, pale = palette(colour)
            for k in (0, 3):
                img = np.full((H, W, 3), bg, np.float32)
                for lvl, tint in enumerate((main, pale)):
                    a = np.array(frames[k][lvl], np.float32)[..., None] / 255
                    if lvl == 0:   # the body: brightness as opacity (drawSpriteTint)
                        img = img * (1 - a * BACK_ALPHA[0]) + tint * a * BACK_ALPHA[0]
                    else:          # rim, sparks: added light (drawSpriteAdd)
                        img += a * tint * BACK_ALPHA[lvl]
                bx, by = CX - 37, CY - 44
                m = (blob > 0)[..., None]
                col = blob[..., None] / 255 * np.asarray(colour, np.float32)
                sub = img[by:by + 89, bx:bx + 75]
                sub[:] = np.where(m, col, sub)
                a = np.array(frames[k][0], np.float32)[..., None] / 255
                img = img * (1 - a * FRONT_ALPHA[0]) + main * a * FRONT_ALPHA[0]
                cells.append(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)))
    cols = 8
    rows = (len(cells) + cols - 1) // cols
    sheet = Image.new("RGB", (W * cols, H * rows))
    for n, c in enumerate(cells):
        sheet.paste(c, ((n % cols) * W, (n // cols) * H))
    sheet.resize((sheet.width * 2, sheet.height * 2), Image.NEAREST).save(path)


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    gfx = os.path.join(root, "assets", "gfx")
    frames = [aura_frame(i) for i in range(FRAMES)]
    if "--preview" in sys.argv:
        out = sys.argv[sys.argv.index("--preview") + 1] if len(sys.argv) > sys.argv.index("--preview") + 1 \
            else os.path.join(root, "preview_super.png")
        preview(frames, out)
        return
    for old in os.listdir(gfx):
        if old.startswith("superaura_"):
            os.remove(os.path.join(gfx, old))
    for i, levels in enumerate(frames):
        for lvl, img in enumerate(levels):
            img.save(os.path.join(gfx, "superaura_%02d_%d.bmp" % (i, lvl)))
    print("wrote %d super aura frames to %s" % (FRAMES, os.path.normpath(gfx)))


if __name__ == "__main__":
    main()
