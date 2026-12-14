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
AURA_BLOB_DARKEN = 0.72  # the blob itself under a full-strength aura (RenderManagerSDL: SDL_SetTextureColorMod)
EYE_W, EYE_H = 34, 34
EYE_FRAMES = 8

RES = 2                  # stored at twice the game px (drawn at W wide: crisp on a phone)
SS = 4                   # supersampling per game px
OUTLINE = 3.0            # px of the mauve rim around the flame
FILL_GREY = 115          # the fill's grey: x the fill colour = near black, never the key

# one cartoon flame around the blob (the designer's key poses): a wide base
# that wraps the blob down to the ground and tongues in an S, full in the
# middle, the tip bent aside. Each tongue: root x, root y (from the blob's
# centre), tip x, tip y, root half width, bend (the belly of the S), hook
# (where the tip turns), phase, how far its tip sways
TONGUES = [
    (0, -30, -2, -114, 17, -7, 8, 0.00, 6),      # the tall one in the middle
    (-22, -30, -32, -90, 12, -6, 6, 0.33, 5),    # left of it
    (24, -28, 34, -88, 12, 6, -6, 0.66, 5),      # right of it
    (-42, -6, -52, -60, 11, -7, 5, 0.15, 4),     # the outer left: out, then up
    (44, -4, 54, -56, 11, 7, -5, 0.50, 4),       # the outer right
    (-48, 30, -68, 2, 9, -3, 2, 0.80, 3),      # small licks low on the sides
    (50, 32, 70, 4, 9, 3, -2, 0.40, 3),
]


def tongue(x0, y0, xt, yt, w0, bend, hook, ph, sway, t):
    """the outline of one tongue: wide at its root, full in the middle, a
    sharp tip that turns aside; the S sways and the height breathes"""
    tau = 2 * math.pi
    k = math.sin(tau * (t + ph))
    xt = xt + sway * k
    yt = yt + 5 * math.sin(tau * (t + ph) + 1.3)
    n = 48
    left, right = [], []
    for i in range(n + 1):
        u = i / n
        cx = (x0 + (xt - x0) * u + (bend + 3 * k) * math.sin(math.pi * u)
              + (hook + 2 * k) * max(0.0, u - 0.55) ** 2 / 0.2)
        cy = y0 + (yt - y0) * u
        w = w0 * (1 - u) ** 0.8 * (1 + 0.2 * math.sin(math.pi * min(1.0, u * 1.3)))
        # one side fuller than the other: the belly of the S
        lean = 0.3 * math.sin(math.pi * u) * (1 if bend > 0 else -1)
        left.append((cx - w * (1 - lean), cy))
        right.append((cx + w * (1 + lean), cy))
    return left + right[::-1]


def drops(t):
    """drops breaking off the flame and rising, turning slowly: (x, y, size)"""
    out = []
    for k, (x0, y0) in enumerate(((10, -112), (-48, -66), (44, -70))):
        ph = (t + k * 0.37) % 1.0
        x = x0 + 4 * math.sin(2 * math.pi * (ph + k * 0.2))
        y = y0 - 34 * ph
        size = 4.2 * (1 - ph) ** 0.5 * (0.6 + 0.4 * min(1.0, ph * 5))
        out.append((CX + x, CY + y, size))
    return out


def silhouette(t, s=SS):
    """the flame as a supersampled mask"""
    from PIL import ImageDraw
    img = Image.new("L", (W * s, H * s), 0)
    d = ImageDraw.Draw(img)
    tau = 2 * math.pi * t
    # the base: wider than the blob, down to the ground under it, its sides
    # bulging softly
    edge = []
    for k in range(120):
        a = 2 * math.pi * k / 120
        up = math.cos(a) > 0
        r = 1 + 0.03 * math.sin(4 * a - tau)
        rx = (50 if up else 56) * r
        ry = (44 if up else 50) * r
        edge.append(((CX + math.sin(a) * rx) * s, (CY + 2 - math.cos(a) * ry) * s))
    d.polygon(edge, fill=255)
    for x0, y0, xt, yt, w0, bend, hook, ph, sway in TONGUES:
        pts = tongue(CX + x0, CY + y0, CX + xt, CY + yt, w0, bend, hook, ph, sway, t)
        d.polygon([(x * s, y * s) for x, y in pts], fill=255)
    # melted into one flame: the joins rounded, the tips kept sharp
    img = img.filter(ImageFilter.GaussianBlur(1.6 * s)).point(lambda v: 255 if v > 128 else 0)
    for x, y, r in drops(t):
        if r > 0.8:
            # a drop: a little bean, taller than wide
            d2 = ImageDraw.Draw(img)
            d2.ellipse([(x - r * 0.8) * s, (y - r * 1.5) * s, (x + r * 0.8) * s, (y + r * 1.2) * s], fill=255)
    return img


def down(img):
    """supersampled down: a pixel is in when half covered (the key is black)"""
    c = np.array(img.resize((W * RES, H * RES), Image.BOX), np.float32) / 255
    return c >= 0.5


def aura_frame(i):
    """level 0: the rim (the flame grown by OUTLINE), level 1: the fill. The
    engine draws the rim in mauve and the near-black fill over it (DarkAura.cpp):
    two flat tones, as in the key poses"""
    t = i / FRAMES
    sil = silhouette(t)
    grown = sil.filter(ImageFilter.GaussianBlur(OUTLINE * 0.55 * SS)).point(lambda v: 255 if v > 14 else 0)
    rim = down(grown)
    inside = down(sil)
    lv0 = np.where(rim, 230, 0).astype(np.uint8)
    lv1 = np.where(inside, FILL_GREY, 0).astype(np.uint8)
    return [Image.fromarray(lv0, "L"), Image.fromarray(lv1, "L")]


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
        preview(frames, eyes, sys.argv[sys.argv.index("--preview") + 1] if len(sys.argv) > sys.argv.index("--preview") + 1
                else os.path.join(root, "preview.png"), gfx)
        return
    for old in os.listdir(gfx):
        if old.startswith("darkeye_"):
            os.remove(os.path.join(gfx, old))   # a former set (other frame / level counts)
    # the flames themselves: tools/assets/auraart.py dark, from the drawing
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


# how DarkAura.cpp draws them: the rim in mauve, the fill over it (alphas
# behind the blob; in front only a faint veil of the fill)
BACK_ALPHA = (1.0, 1.0)
FRONT_ALPHA = (0.0, 0.08)


def colours(blob):
    """the rim's and the fill's colour for a blob colour (DarkAura.cpp:
    rimColour, fillColour): a mauve and a pitch black leaning a little to
    the blob's hue"""
    b = np.array(blob, np.float32) * 0.35
    rim = 0.75 * np.array([82, 65, 79], np.float32) + 0.25 * b
    fill = 0.85 * np.array([66, 51, 64], np.float32) + 0.15 * b
    return rim / 255.0, fill / 255.0


def preview(frames, eyes, path, gfx):
    """an animated png over the desert, a magenta and a blue blob, drawn the
    way the engine draws them"""
    root = os.path.join(gfx, "..")
    blob = np.array(Image.open(os.path.join(gfx, "blobbym1.bmp")).convert("L"), np.float32)
    bg = Image.open(os.path.join(root, "backgrounds", "desert.bmp")).convert("RGB")
    bgc = np.asarray(bg.crop((280, 600 - 60 - H, 280 + 2 * W, 600 - 60)).resize((2 * W * RES, H * RES), Image.LANCZOS), np.float32)
    blob = np.array(Image.open(os.path.join(gfx, "blobbym1.bmp")).convert("L").resize((75 * RES, 89 * RES), Image.LANCZOS), np.float32)
    eyes = [e.resize((EYE_W * RES, EYE_H * RES), Image.LANCZOS) for e in eyes]
    out = []
    for k in range(FRAMES):
        img = bgc.copy()
        for c, blobc in enumerate(((150, 40, 110), (60, 90, 230))):
            cell = img[:, c * W * RES:(c + 1) * W * RES]
            rimc, fillc = colours(blobc)

            def layer(sprite, alpha, colour, at=(0, 0), flip=False):
                a = np.array(sprite, np.float32)
                if flip:
                    a = a[:, ::-1]
                m = (a > 0)[..., None]
                col = a[..., None] * colour
                y0, x0 = at
                sub = cell[y0:y0 + a.shape[0], x0:x0 + a.shape[1]]
                sub[:] = np.where(m, sub * (1 - alpha) + col * alpha, sub)

            lv = frames[k]
            layer(lv[0], BACK_ALPHA[0], rimc)
            layer(lv[1], BACK_ALPHA[1], fillc)
            bx, by = (CX - 37) * RES, (CY - 44) * RES
            m = (blob > 20)[..., None]
            col = np.stack([blob * blobc[j] / 255.0 for j in range(3)], -1) * AURA_BLOB_DARKEN
            sub = cell[by:by + 89 * RES, bx:bx + 75 * RES]
            sub[:] = np.where(m, col, sub)
            layer(lv[1], FRONT_ALPHA[1], fillc)
            e = eyes[k % EYE_FRAMES]
            ex, ey = (CX - 13 - int(EYE_W * 0.55)) * RES, (CY - 11 - int(EYE_H * 0.66)) * RES
            layer(e, 0.95, rimc * 1.6, (ey, ex))
            layer(e, 0.95, rimc * 1.6, (ey, (CX + 13 - (EYE_W - int(EYE_W * 0.55))) * RES), flip=True)
        out.append(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)))
    out[0].save(path, save_all=True, append_images=out[1:], duration=1000 // 12, loop=0)
    sheet = Image.new("RGB", (out[0].width, out[0].height * 3))
    for i, k in enumerate((0, 8, 16)):
        sheet.paste(out[k], (0, i * out[0].height))
    sheet.save(path.replace(".png", "_frames.png"))


if __name__ == "__main__":
    main()
