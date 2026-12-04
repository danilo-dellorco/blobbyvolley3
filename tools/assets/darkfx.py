"""The dark aura (the dark self, and the reward after it): dark smoke around
the blob that wraps it and rises into fluid tentacles swaying slowly, and a
pair of demonic eyes of fire in the aura's own colour (tinted by the engine).

The engine draws it in layers (DarkAura.cpp, RenderManager::setBlobAura):
behind the blob the smoke, in front of it a thin veil of the same smoke and
the eyes. Pure black (0, 0, 0) is the transparency key of every sprite, so a
sprite cannot fade at its edge: the smoke is LEVELS nested shapes (the outer
ones larger), drawn stacked with a low alpha each, which gives a soft edge
without a single hard line.

FRAMES frames of a seamless loop:
  gfx/darkaura_NN_L.bmp   level L (0 outer .. LEVELS-1 core) of frame NN,
                          greys (the engine tints them), the blob's centre at
                          (CX, CY)
  gfx/darkeye_NN.bmp      the left eye, darkeye_NNr.bmp the right one (mirrored)
  gfx/darkwind.bmp        a gust of black wind (a long wisp, greys, tinted)
  backgrounds/original_void.bmp   the first beach swallowed by the dark (the
                          arena of the dark self, from the split on)

    python -I tools/assets/darkfx.py            the sprites
    python -I tools/assets/darkfx.py --preview  preview.png: frames over a red blob
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

W, H = 152, 184          # aura sprite size (game px at scale 1, stored at full size)
CX, CY = 76, 121         # the blob's centre in it
FRAMES = 24              # played at 12 a second, no crossfade (a crossfade doubled every edge: blurry)
LEVELS = 2
LEVEL_EDGE = (1.12, 1.0) # a thin halo, then the body of the smoke (its shading drawn into the sprite)
TENTACLE_BLUR = 5.0      # supersampled px: blurred before the coverage cutoff, so neighbouring
                         # tentacles melt into one flowing mass instead of reading as separate fingers
AURA_BLOB_DARKEN = 0.72  # the blob itself under a full-strength aura (RenderManagerSDL: SDL_SetTextureColorMod)
EYE_W, EYE_H = 34, 34
EYE_FRAMES = 8

# the tentacles: base angle (degrees from up, clockwise), length, base radius,
# sway amplitude, phase, how many sways per loop (an integer: seamless)
TENTACLES = [
    (-146, 20, 14, 1.3, 4.4, 1),
    (-112, 22, 15, 1.2, 0.7, 1),
    (-84, 24, 16, 1.2, 3.3, 1),
    (-58, 22, 17, 1.2, 0.0, 1),
    (-22, 32, 20, 1.1, 1.9, 1),
    (14, 36, 20, 1.0, 3.6, 1),
    (48, 28, 18, 1.2, 5.0, 1),
    (78, 24, 16, 1.2, 1.4, 1),
    (104, 22, 15, 1.2, 2.6, 1),
    (142, 20, 14, 1.3, 5.6, 1),
]


def field(t, s=1):
    """the smoke as a field on the sprite grid (s pixels per px): below 1
    inside, lower deeper inside. A cloud around the body (it wraps the blob)
    and the tentacles; every motion is periodic in t (0..1)."""
    h, w = H * s, W * s
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    x = x / s
    y = y / s
    tau = 2 * math.pi * t
    # the mass of smoke: the blob's shape, wider, and rising far above it
    # (an egg: tall above the centre, short below), breathing a little
    cy0 = CY - 6
    rx = 52 + 2 * math.sin(tau)
    up = 72 + 4 * math.sin(tau + 1.0)
    down = 62
    ang = np.arctan2(x - CX, cy0 - y)
    # its edge billows in slow waves that roll upwards, more towards the top
    hi = np.clip((cy0 - y) / up, 0, 1)
    bill = (1 + (0.05 + 0.08 * hi) * np.sin(4 * ang - tau + 0.03 * y)
            + (0.03 + 0.05 * hi) * np.sin(7 * ang + 2 * tau + 1))
    dy = np.where(y < cy0, (cy0 - y) / up, (y - cy0) / down)
    # narrower towards the top, like a flame
    dx = (x - CX) / (rx * (1 - 0.35 * hi ** 1.5))
    f = np.sqrt(dx ** 2 + dy ** 2) / bill
    for ang, length, r0, amp, ph, n in TENTACLES:
        a0 = math.radians(ang)
        # its root on the cloud
        px = CX + math.sin(a0) * rx * 0.55
        py = cy0 - math.cos(a0) * up * 0.72
        a = a0
        steps = 26
        ds = length / steps
        best = np.full(x.shape, 9.0, np.float32)
        for i in range(steps + 1):
            u = i / steps
            r = r0 * (1 - u) ** 1.1 + 3.0
            d = np.sqrt((x - px) ** 2 + (y - py) ** 2) / r
            np.minimum(best, d, out=best)
            # a wave runs from the root to the tip, the tip swings the most;
            # the smoke drifts upwards (towards angle 0) as it goes
            wave = amp * math.sin(n * tau - 5.0 * u + ph) * (0.35 + u)
            drift = -1.2 * a * ds / length
            a = a + drift + wave * ds / length * 3.0
            px += math.sin(a) * ds
            py -= math.cos(a) * ds
        np.minimum(f, best, out=f)
    # nothing under the feet (the blob stands on the ground)
    # under the feet (the ground) the smoke thins out softly, it is not cut
    f = f + np.maximum(0, y - (CY + 40)) / 40.0
    return f, x, y


def aura_frame(i):
    t = i / FRAMES
    ss = 3
    f, x, y = field(t, ss)
    tau = 2 * math.pi * t
    # the body: lighter at its rim, darker inside, with soft streaks rising
    # (the engine multiplies these greys by the smoke's colour)
    rim = np.clip(f, 0, 1)
    streak = 0.5 + 0.5 * np.sin(0.13 * x + 0.05 * y + tau) * np.sin(0.045 * y - tau + 0.4 * np.sin(0.08 * x))
    body = 25 + 145 * rim ** 2.4 + 95 * streak * rim ** 0.7
    out = []
    for lvl, edge in enumerate(LEVEL_EDGE):
        inside = f < edge
        v = np.full(f.shape, 200.0, np.float32) if lvl == 0 else body
        a = np.where(inside, np.clip(v, 70, 240), 0).astype(np.float32)
        # blurred before the coverage cutoff: neighbouring tentacles melt
        # into one flowing mass instead of reading as separate fingers
        cover_img = Image.fromarray((inside * 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(TENTACLE_BLUR))
        val_img = Image.fromarray(a.astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(TENTACLE_BLUR))
        # supersampled down: a clean edge, one pixel of it blended with the key...
        cover = cover_img.resize((W, H), Image.BOX)
        val = val_img.resize((W, H), Image.BOX)
        c = np.array(cover, np.float32) / 255
        v2 = np.array(val, np.float32) / np.maximum(c, 1e-3)
        # ... so a pixel is in when half covered, with the colour of its inside part
        arr = np.where(c >= 0.5, np.clip(v2, 70, 240), 0).astype(np.uint8)
        out.append(Image.fromarray(arr, "L"))
    return out


def eye_frame(i):
    """the left eye: an angry slanted almond of fire, flames licking up from it"""
    t = i / EYE_FRAMES
    tau = 2 * math.pi * t
    s = 4
    y, x = np.mgrid[0:EYE_H * s, 0:EYE_W * s].astype(np.float32) / s
    cx, cy = EYE_W * 0.55, EYE_H * 0.66
    # slanted down towards the nose (the right side of the left eye)
    c, sn = math.cos(0.42), math.sin(0.42)
    u = (x - cx) * c + (y - cy) * sn
    v = -(x - cx) * sn + (y - cy) * c
    almond = (u / 8.5) ** 2 + (v / (5.0 * (1 - 0.45 * np.clip(u / 8.5, -1, 1)))) ** 2
    # flames: tongues rising from the upper edge, flickering
    flame = np.full(x.shape, 9.0, np.float32)
    for k, (off, hgt, ph) in enumerate(((-8, 13, 0.0), (-3, 16, 2.1), (3, 10, 4.0))):
        # the flames lean outwards (away from the nose: left) as they rise
        fx = cx + off - 0.45 * (cy - y) + 1.6 * np.sin(tau * (k % 2 + 1) + ph + (cy - y) * 0.4)
        top = cy - 2 - hgt * (0.8 + 0.2 * math.sin(tau * 2 + ph))
        w = 2.6 * np.clip((y - top) / max(1.0, cy - top), 0, 1) ** 0.7
        inside = (y > top) & (y < cy + 1)
        d = np.where(inside, np.abs(x - fx) / np.maximum(w, 0.01), 9.0)
        flame = np.minimum(flame, d)
    # bright greys: the engine tints them with the aura's fire colour (a
    # multiply), so a dark sprite would stay black whatever the tint
    a = np.where(almond < 1, 250, np.where(flame < 1, 190, 0)).astype(np.uint8)
    img = Image.fromarray(a, "L").resize((EYE_W, EYE_H), Image.BOX)
    arr = np.array(img)
    arr = np.where(arr < 60, 0, np.maximum(arr, 140)).astype(np.uint8)
    return Image.fromarray(arr, "L")


def wind():
    """a gust of black wind: a long wisp, thick in the middle, frayed into
    thin streaks towards both ends"""
    w, h, ss = 256, 48, 4
    y, x = np.mgrid[0:h * ss, 0:w * ss].astype(np.float32) / ss
    u = x / w                                   # 0 .. 1 along the gust
    centre = h / 2 + 6 * np.sin(u * math.pi * 2.2 + 0.6) * (0.4 + u)
    half = 14 * np.sin(u * math.pi) ** 0.8 + 0.5
    d = np.abs(y - centre) / half
    # streaks along it: thin lines that come and go
    streak = 0.5 + 0.5 * np.sin((y - centre) * 1.7 + u * 9.0)
    inside = (d < 1) & ((d < 0.45) | (streak > 0.35))
    v = np.where(inside, 120 + 100 * (1 - d) * (0.6 + 0.4 * streak), 0).astype(np.uint8)
    img = Image.fromarray(v, "L").resize((w, h), Image.BOX)
    arr = np.array(img)
    arr = np.where(arr < 40, 0, np.maximum(arr, 60)).astype(np.uint8)
    return Image.fromarray(arr, "L")


def void_background(src):
    """the first beach in the dark: much darker, its colours almost gone, a
    cold violet in the shadows"""
    a = np.array(Image.open(src).convert("RGB"), np.float32)
    grey = a @ np.array([0.3, 0.59, 0.11], np.float32)
    a = grey[..., None] + 0.25 * (a - grey[..., None])
    a = a * 0.3 + np.array([8, 5, 15], np.float32)
    # darker still towards the top (the sky goes black)
    k = np.linspace(0.55, 1.0, a.shape[0], dtype=np.float32)[:, None, None]
    a = np.clip(a * k, 1, 255)   # never pure black: not a key here, but keep it a picture
    return Image.fromarray(a.astype(np.uint8), "RGB")


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    gfx = os.path.join(root, "assets", "gfx")
    frames = [aura_frame(i) for i in range(FRAMES)]
    eyes = [eye_frame(i) for i in range(EYE_FRAMES)]
    if "--preview" in sys.argv:
        preview(frames, eyes, os.path.join(root, "preview.png"), gfx)
        return
    for old in os.listdir(gfx):
        if old.startswith("darkaura_") or old.startswith("darkeye_"):
            os.remove(os.path.join(gfx, old))   # a former set (other frame / level counts)
    for i, levels in enumerate(frames):
        for lvl, img in enumerate(levels):
            img.save(os.path.join(gfx, "darkaura_%02d_%d.bmp" % (i, lvl)))
    for i, img in enumerate(eyes):
        img.save(os.path.join(gfx, "darkeye_%02d.bmp" % i))
        img.transpose(Image.FLIP_LEFT_RIGHT).save(os.path.join(gfx, "darkeye_%02dr.bmp" % i))
    wind().save(os.path.join(gfx, "darkwind.bmp"))
    bgs = os.path.join(root, "assets", "backgrounds")
    void_background(os.path.join(bgs, "original.bmp")).save(os.path.join(bgs, "original_void.bmp"))
    for old in os.listdir(gfx):
        if old.startswith("fx_tendril") or old.startswith("darkaura_fill") or old.startswith("darkaura_line"):
            os.remove(os.path.join(gfx, old))
    print("wrote %d aura frames and %d eye frames to %s" % (FRAMES, EYE_FRAMES, os.path.normpath(gfx)))


# alphas of the levels behind the blob and of the veil in front (DarkAura.cpp)
BACK_ALPHA = (0.22, 0.75)
FRONT_ALPHA = (0.0, 0.14)


def preview(frames, eyes, path, gfx):
    """frames over a red blob, drawn the way the engine draws them"""
    tint = np.array([62, 16, 18], np.float32) / 255.0   # a red blob's smoke (DarkAura.cpp: smoke())
    blob = np.array(Image.open(os.path.join(gfx, "blobbym1.bmp")).convert("L"), np.float32)
    cells = []
    for k in range(0, FRAMES, 8):
        img = np.full((H, W, 3), (150, 140, 120), np.float32)

        def layer(sprite, alpha, at=(0, 0), flip=False, colour=tint):
            a = np.array(sprite, np.float32)
            if flip:
                a = a[:, ::-1]
            m = (a > 0)[..., None]
            c = a[..., None] * colour
            y0, x0 = at
            sub = img[y0:y0 + a.shape[0], x0:x0 + a.shape[1]]
            sub[:] = np.where(m, sub * (1 - alpha) + c * alpha, sub)

        big = frames[k]
        for lvl, s in enumerate(big):
            layer(s, BACK_ALPHA[lvl])
        bx, by = CX - 37, CY - 44
        m = (blob > 0)[..., None]
        # the blob itself a little darker: the aura wraps it, rather than
        # just sitting behind it (RenderManagerSDL: SDL_SetTextureColorMod)
        col = np.stack([blob, blob * 0.28, blob * 0.28], -1) * AURA_BLOB_DARKEN
        sub = img[by:by + 89, bx:bx + 75]
        sub[:] = np.where(m, col, sub)
        for lvl, s in enumerate(big):
            if FRONT_ALPHA[lvl] > 0:
                layer(s, FRONT_ALPHA[lvl])
        e = eyes[k % EYE_FRAMES]
        ex, ey = CX - 14 - int(EYE_W * 0.55), CY - 14 - int(EYE_H * 0.66)
        layer(e, 0.95, (ey, ex))
        layer(e, 0.95, (ey, CX + 14 - (EYE_W - int(EYE_W * 0.55))), flip=True)
        cells.append(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)))
    strip = Image.new("RGB", (W * len(cells), H))
    for k, c in enumerate(cells):
        strip.paste(c, (k * W, 0))
    strip.resize((strip.width * 2, strip.height * 2), Image.LANCZOS).save(path)


if __name__ == "__main__":
    main()
