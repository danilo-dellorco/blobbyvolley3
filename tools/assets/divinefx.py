"""The divine aura (the reward of the ng++, NG_PLUS_PLUS.md): the exact
opposite of the dark aura the champion burnt away. The same build as
darkfx.py (a mass of light around the blob, the same ten tentacles at the
same angles, so the final's transformation can turn the dark ones white one
by one), but calm: the tentacles are thin veils that rise slowly and fray
towards the top, no spikes, no lightning (those belong to the super blob,
superfx.py). White and cold, the blob's hue only a trace (the engine tints
the greys, DivineAura.cpp).

FRAMES frames of a seamless loop, played slowly (a breath, not a flicker):
  gfx/divineaura_NN_L.bmp   level L of frame NN: 0 the soft halo (drawn as a
                            tint, plus a faint shadow so it holds on light
                            sand), 1 the light itself (added); greys, the
                            blob's centre at (CX, CY)

Pure black is the transparency key, as in darkfx.py.

    python -I tools/assets/divinefx.py            the sprites
    python -I tools/assets/divinefx.py --preview  preview_divine.png: frames over a blue blob, sand and dark sand
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

W, H = 152, 184          # as darkfx.py: the engine places both the same way
CX, CY = 76, 121
FRAMES = 24              # played at 8 a second: a 3 s breath
LEVEL_EDGE = (1.18, 1.0) # the halo, then the light
VEIL_BLUR = 6.0          # supersampled px: the veils melt into the mass

# darkfx.TENTACLES' angles (the transformation keeps them in place), thinner,
# longer, swaying less: veils of light rising, not limbs
VEILS = [
    (-146, 22, 6, 0.9, 4.4, 1),
    (-112, 28, 7, 0.9, 0.7, 1),
    (-84, 36, 7, 0.9, 3.3, 1),
    (-58, 42, 8, 0.8, 0.0, 1),
    (-22, 54, 8, 0.7, 1.9, 1),
    (14, 58, 8, 0.7, 3.6, 1),
    (48, 44, 8, 0.8, 5.0, 1),
    (78, 36, 7, 0.9, 1.4, 1),
    (104, 28, 7, 0.9, 2.6, 1),
    (142, 22, 6, 0.9, 5.6, 1),
]


def field(t, s=1):
    """below 1 inside the light, lower deeper inside (as darkfx.field)"""
    h, w = H * s, W * s
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    x = x / s
    y = y / s
    tau = 2 * math.pi * t
    # a calm mass hugging the blob, a little taller than it, breathing
    cy0 = CY - 4
    rx = 46 + 1.5 * math.sin(tau)
    up = 60 + 3 * math.sin(tau + 1.0)
    down = 54
    ang = np.arctan2(x - CX, cy0 - y)
    hi = np.clip((cy0 - y) / up, 0, 1)
    bill = 1 + 0.03 * np.sin(3 * ang - tau) + 0.02 * np.sin(5 * ang + tau + 1)
    dy = np.where(y < cy0, (cy0 - y) / up, (y - cy0) / down)
    dx = (x - CX) / (rx * (1 - 0.3 * hi ** 1.5))
    f = np.sqrt(dx ** 2 + dy ** 2) / bill
    for ang0, length, r0, amp, ph, n in VEILS:
        a0 = math.radians(ang0)
        px = CX + math.sin(a0) * rx * 0.6
        py = cy0 - math.cos(a0) * up * 0.75
        a = a0
        steps = 28
        ds = length / steps
        best = np.full(x.shape, 9.0, np.float32)
        for i in range(steps + 1):
            u = i / steps
            # thin from the root, a thread at the tip; it frays (a ripple
            # along it that eats its edge towards the top)
            r = r0 * (1 - u) ** 1.1 + 1.2
            fray = 1 + 0.35 * u * math.sin(9 * u - 2 * tau + ph)
            d = np.sqrt((x - px) ** 2 + (y - py) ** 2) / (r * fray)
            np.minimum(best, d, out=best)
            wave = amp * math.sin(n * tau - 5.0 * u + ph) * (0.25 + u)
            # rising: the veils bend upwards much more than the dark tentacles
            drift = -2.4 * a * ds / length
            a = a + drift + wave * ds / length * 2.0
            px += math.sin(a) * ds
            py -= math.cos(a) * ds
        np.minimum(f, best, out=f)
    f = f + np.maximum(0, y - (CY + 38)) / 30.0
    return f, x, y


def aura_frame(i):
    t = i / FRAMES
    ss = 3
    f, x, y = field(t, ss)
    tau = 2 * math.pi * t
    # bright at the heart, softer outwards; faint streaks rising slowly
    rim = np.clip(f, 0, 1)
    streak = 0.5 + 0.5 * np.sin(0.05 * x + 0.09 * y + tau) * np.sin(0.03 * y - tau)
    light = 50 + 195 * (1 - rim) ** 1.3 + 25 * streak * (1 - rim)
    out = []
    for lvl, edge in enumerate(LEVEL_EDGE):
        inside = f < edge
        v = (50 + 150 * (1 - np.clip(f / edge, 0, 1)) ** 0.8) if lvl == 0 else light
        a = np.where(inside, np.clip(v, 40, 245), 0).astype(np.float32)
        cover_img = Image.fromarray((inside * 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(VEIL_BLUR))
        val_img = Image.fromarray(a.astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(VEIL_BLUR))
        cover = cover_img.resize((W, H), Image.BOX)
        val = val_img.resize((W, H), Image.BOX)
        c = np.array(cover, np.float32) / 255
        v2 = np.array(val, np.float32) / np.maximum(c, 1e-3)
        if lvl == 1:
            # the light fades out towards its edge (added light: a dim pixel
            # adds little, so no hard rim even with the colour key)
            v2 = v2 * np.clip(c * 1.6 - 0.3, 0, 1)
        arr = np.where(c >= 0.5, np.clip(v2, 40, 245), 0).astype(np.uint8)
        out.append(Image.fromarray(arr, "L"))
    return out


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    gfx = os.path.join(root, "assets", "gfx")
    frames = [aura_frame(i) for i in range(FRAMES)]
    if "--preview" in sys.argv:
        preview(frames, os.path.join(root, "preview_divine.png"), gfx)
        return
    for old in os.listdir(gfx):
        if old.startswith("divineaura_"):
            os.remove(os.path.join(gfx, old))
    for i, levels in enumerate(frames):
        for lvl, img in enumerate(levels):
            img.save(os.path.join(gfx, "divineaura_%02d_%d.bmp" % (i, lvl)))
    print("wrote %d divine aura frames to %s" % (FRAMES, os.path.normpath(gfx)))


# how the engine draws them (DivineAura.cpp): the halo's shadow, the halo
# as a tint, the light added; in front a thin veil of the light
SHADOW_ALPHA = 0.12
HALO_ALPHA = 0.45
LIGHT_ALPHA = 0.5
FRONT_ALPHA = 0.10


def divine_colour(blob):
    """white, a trace of the blob's hue, a cold edge (DivineAura.cpp: colour())"""
    b = np.array(blob, np.float32)
    c = 0.82 * np.array([236, 244, 255], np.float32) + 0.18 * b
    return np.clip(c + np.array([0, 6, 14], np.float32), 0, 255)


def preview(frames, path, gfx):
    blobc = (60, 90, 230)
    tint = divine_colour(blobc) / 255.0
    blob = np.array(Image.open(os.path.join(gfx, "blobbym1.bmp")).convert("L"), np.float32)
    rows = []
    for bg in ((214, 196, 150), (90, 80, 70)):
        cells = []
        for k in range(0, FRAMES, 6):
            img = np.full((H, W, 3), bg, np.float32)

            def layer(sprite, alpha, colour, mode):
                a = np.array(sprite, np.float32)
                m = (a > 0)[..., None]
                c = a[..., None] * colour
                if mode == "add":
                    img[:] = np.where(m, np.minimum(255, img + c * alpha), img)
                elif mode == "tint":
                    # the sprite's brightness as its opacity, in its colour
                    k2 = (a[..., None] / 255.0) * alpha
                    img[:] = np.where(m, img * (1 - k2) + colour * 255 * k2, img)
                else:
                    img[:] = np.where(m, img * (1 - alpha) + c * alpha, img)

            halo, light = frames[k]
            layer(halo, SHADOW_ALPHA, np.array([0.1, 0.1, 0.15]), "normal")
            layer(halo, HALO_ALPHA, tint, "tint")
            layer(light, LIGHT_ALPHA, tint, "add")
            bx, by = CX - 37, CY - 44
            m = (blob > 0)[..., None]
            col = np.stack([blob * blobc[0], blob * blobc[1], blob * blobc[2]], -1) / 255.0
            sub = img[by:by + 89, bx:bx + 75]
            sub[:] = np.where(m, col, sub)
            layer(light, FRONT_ALPHA, tint, "add")
            cells.append(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)))
        row = Image.new("RGB", (W * len(cells), H))
        for i, c in enumerate(cells):
            row.paste(c, (i * W, 0))
        rows.append(row)
    sheet = Image.new("RGB", (rows[0].width, H * len(rows)))
    for i, r in enumerate(rows):
        sheet.paste(r, (0, i * H))
    sheet.resize((sheet.width * 2, sheet.height * 2), Image.LANCZOS).save(path)


if __name__ == "__main__":
    main()
