"""The dark and the divine aura from drawings: tools/assets/art/<aura>_poses.jpg.

Each drawing is a 2x2 sheet of 4 key poses of one flat cartoon flame on pure
green, each around a pure magenta blob placeholder that has the same size and
place in every cell (the anchor). Its flat tones become nested levels, each a
grey the engine tints (DarkAura.cpp, DivineAura.cpp):
  darkaura:   0 the silhouette (the mauve rim), 1 inside the rim (the black fill)
  divineaura: 0 the silhouette (light blue: no outline, it jarred with the
              game's look), 1 the white core, 2 its glow (blurred wide, added);
              all soft and drawn as a tint (the grey is the opacity) and/or
              added: an angelic light, not a cartoon
Around the placeholder the drawing's outline of the blob counts as the
innermost level (no ring around the game's blob).
The 24 frames of the 2 s loop morph from one pose into the next (the
silhouettes' signed distances blended, eased): 1 -> 2 -> 3 -> 4 -> 1.

    python -I tools/assets/auraart.py dark|divine              writes gfx/<aura>_NN_L.bmp
    python -I tools/assets/auraart.py dark|divine --preview P  an animated png over the desert
"""
import math
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
ART = os.path.join(os.path.dirname(os.path.abspath(__file__)), "art", "%s_poses.jpg")
# per aura: the luminance thresholds of its nested levels (inside the green),
# the grey of each level, the preview's colours of each level (DarkAura.cpp,
# DivineAura.cpp: the same formulas), its frame rate
AURAS = {
    # width: game px across the first pose's flame; flow: per level, how much the
    # currents rising through it change its grey (the colour of the dark, the
    # opacity of the light)
    "darkaura": dict(levels=(None, (0, 45)), greys=(230, 115), fps=12, width=122.0, flow=(0.0, 0.42)),
    "divineaura": dict(levels=(None, (210, 256), (210, 256)), greys=(255, 255, 255), fps=8,
                       width=130.0, flow=(0.25, 0.15, 0.2),
                       soft=(3.0, 4.5, 10.0),
                       # per level: (tint opacity, added opacity) as DivineAura.cpp draws it
                       blend=((0.85, 0.0), (0.9, 0.35), (0.0, 0.55))),
}

W, H = 152, 208          # game px of a frame (DarkAura.cpp: WIDTH, CENTRE_DY)
CX, CY = 76, 158         # the blob's centre in it
BLOB_W, BLOB_H = 75, 89  # the game's blob
GROUND = CY + BLOB_H / 2.0 + 3.0   # where the flame's base closes, just under the blob
WAVE = 4.5               # game px the whole flame sways in waves rising from its base
WAVES = 2                # waves (and currents) per loop: whole numbers, the loop stays seamless
FRAMES = 24
RES = 2                  # stored at twice the game px
SS = 2                   # supersampling per stored px
DROP_RISE = 8.0          # game px a pose's drops rise while they fade into the next pose's
INNER_RIM = 30           # drawing px around the placeholder: its outline, counted as fill


def load(aura):
    """per pose: the signed distances of each level (drawing px, < 0 inside),
    its drops apart, and the drawing px -> sprite mapping"""
    spec = AURAS[aura]
    a = np.array(Image.open(ART % aura).convert("RGB")).astype(np.float32)
    h2, w2 = a.shape[0] // 2, a.shape[1] // 2
    poses = []
    for q in range(4):
        c = a[(q // 2) * h2:(q // 2 + 1) * h2, (q % 2) * w2:(q % 2 + 1) * w2]
        r, g, b = c[..., 0], c[..., 1], c[..., 2]
        green = (g > 170) & (r < 160) & (b < 160)
        magenta = ndimage.binary_fill_holes((r > 170) & (b > 170) & (g < 130))   # a glint drawn on it too
        flame = ndimage.binary_opening(~green, iterations=2)
        lum = 0.3 * r + 0.59 * g + 0.11 * b
        near_blob = ndimage.distance_transform_edt(~magenta) < INNER_RIM
        masks = [flame]
        for lo_hi in spec["levels"][1:]:
            m = (((lum >= lo_hi[0]) & (lum < lo_hi[1])) | near_blob) & masks[-1]
            masks.append(ndimage.binary_opening(ndimage.binary_closing(m, iterations=3), iterations=2) & masks[-1])
        sdf = lambda m: ndimage.distance_transform_edt(~m) - ndimage.distance_transform_edt(m)
        # the drops: the pieces not joined to the flame; they do not morph, they rise and fade
        lab, nl = ndimage.label(flame)
        sizes = ndimage.sum(flame, lab, range(1, nl + 1))
        body = lab == 1 + int(np.argmax(sizes))
        drops = []
        for k in range(nl):
            if k + 1 != 1 + int(np.argmax(sizes)) and sizes[k] > 150:
                m = lab == k + 1
                dy, dx = np.nonzero(m)
                drops.append(dict(levels=[sdf(m & lv) for lv in masks], c=(dx.mean(), dy.mean())))
        ys, xs = np.nonzero(magenta)
        fy = np.nonzero(flame.any(axis=1))[0]
        fx = np.nonzero(flame.any(axis=0))[0]
        poses.append(dict(levels=[sdf(lv & body) for lv in masks], drops=drops, cx=(xs.min() + xs.max()) / 2.0,
                          bottom=float(fy[-1]), width=float(fx[-1] - fx[0])))
    scale = spec["width"] / poses[0]["width"]    # game px per drawing px, the same for all
    return poses, scale


def frame(i, poses, scale, greys, soft=None, flow=None):
    n = len(poses)
    pos = i * n / FRAMES
    p0, p1 = poses[int(pos) % n], poses[(int(pos) + 1) % n]
    w = pos - int(pos)
    w = w * w * (3 - 2 * w)                      # eased: it lingers a little on each pose
    step = 1.0 / (RES * SS)
    oy, ox = np.mgrid[0:H * RES * SS, 0:W * RES * SS].astype(np.float32) * step   # game px
    # the whole body sways: a wave rising from the base (still) to the tips
    t = 2 * np.pi * WAVES * i / FRAMES
    up = np.clip((GROUND - oy) / (GROUND - 20.0), 0, 1)
    ox = ox - WAVE * up ** 1.3 * np.sin(t - (GROUND - oy) / 14.0)

    def sample(p, key):
        x = p["cx"] + (ox - CX) / scale
        y = p["bottom"] + (oy - GROUND) / scale
        return ndimage.map_coordinates(p["levels"][key], [y, x], order=1, cval=1e3)

    def drops(p, key, size, rise):
        """the pose's drops, each scaled about its centre and moved up by rise game px"""
        d = np.full(oy.shape, 1e3, np.float32)
        if size < 0.06:
            return d
        x = p["cx"] + (ox - CX) / scale
        y = p["bottom"] + (oy - GROUND + rise) / scale
        for dr in p["drops"]:
            cx, cy = dr["c"]
            v = ndimage.map_coordinates(dr["levels"][key], [(y - cy) / size + cy, (x - cx) / size + cx], order=1, cval=1e3)
            d = np.minimum(d, v * size)
        return d

    px = scale * RES * SS                        # output sub px per drawing px
    # currents rising through the flame with the waves: bands that wobble sideways
    gy, gx = np.mgrid[0:H * RES, 0:W * RES].astype(np.float32) / RES
    def bands(key):
        band = np.sin(t + (GROUND - gy) / 9.0 + 0.9 * np.sin(gx / 11.0 - t * 0.5 + key))
        return ndimage.gaussian_filter(band, 2.0 * RES)

    def current(key, grey):
        a = flow[key] if flow else 0.0
        if a <= 0:
            return 1.0
        band = bands(key)
        # a full grey can only dim (the light's opacity), a mid one goes both ways (the dark's colour)
        return 1 - a * (1 - band) if grey >= 250 else 1 + a * band
    levels = []
    for key, grey in enumerate(greys):
        d = (1 - w) * sample(p0, key) + w * sample(p1, key)
        d = np.minimum(d, drops(p0, key, (1 - w) ** 0.7, DROP_RISE * w))
        d = np.minimum(d, drops(p1, key, w ** 0.7, -DROP_RISE * (1 - w) * 0.5))
        cov = np.clip(0.5 - d * px, 0, 1)
        cov = cov.reshape(H * RES, SS, W * RES, SS).mean(axis=(1, 3))
        if soft is None:
            lv = np.where(cov > 0.08, grey * np.clip(cov * 1.1, 0, 1), 0)
            lv = lv * current(key, grey)
        else:
            # blurred: the grey is the opacity (drawn as a tint), fading out at the edge
            cov = ndimage.gaussian_filter(cov, soft[key] * RES)
            lv = grey * np.clip(cov * 1.15, 0, 1) ** 1.3 * current(key, grey)
            lv = np.where(lv >= 6, lv, 0)
        levels.append(Image.fromarray(np.round(lv).astype(np.uint8)).convert("RGB"))
    return levels


def colours(aura, blob):
    """each level's colour for a blob colour (the engine's formulas)"""
    b = np.array(blob, np.float32)
    if aura == "darkaura":
        return [(1 - DARK_RIM_HUE) * np.array((82, 65, 79)) + DARK_RIM_HUE * 0.55 * b,
                0.85 * np.array((66, 51, 64)) + 0.15 * 0.35 * b]
    # the blob's colour, lightened (light, not paint), then mixed into each tone
    light = b + (255 - b) * DIVINE_LIGHTEN
    return [(1 - h) * np.array(c, np.float32) + h * light for c, h in zip(DIVINE, DIVINE_HUE)]


DIVINE = ((101, 208, 251), (218, 247, 253), (218, 247, 253))   # the drawing's light blue, core, its glow
# how much of the blob's colour (lightened) they take: the blurred edge mostly
# (a pink blob, a pink light), the white core a trace
DIVINE_HUE = (0.7, 0.1, 0.1)
DIVINE_LIGHTEN = 0.4
DARK_RIM_HUE = 0.3   # the dark's rim: a little of the blob's colour (darkened)


def preview(aura, frames, path):
    gfx = os.path.join(ROOT, "assets", "gfx")
    bg = Image.open(os.path.join(ROOT, "assets", "backgrounds", "desert.bmp")).convert("RGB")
    bg = np.array(bg.crop((40, 330, 40 + W * 2, 330 + H)).resize((W * 2 * RES, H * RES)), np.float32)
    blob = np.array(Image.open(os.path.join(gfx, "blobbym1.bmp")).convert("L").resize((BLOB_W * RES, BLOB_H * RES), Image.LANCZOS), np.float32)
    out = []
    for lv in frames:
        img = bg.copy()
        for c, blobc in enumerate(((150, 40, 110), (60, 90, 230))):
            cell = img[:, c * W * RES:(c + 1) * W * RES]
            blend = AURAS[aura].get("blend")
            for n, (a, col) in enumerate(zip(lv, colours(aura, blobc))):
                a = np.array(a.convert("L"), np.float32)
                if blend:   # a tint (the grey is the opacity) and/or added
                    o = (a / 255.0 * blend[n][0])[..., None]
                    cell[:] = cell * (1 - o) + col * o
                    cell[:] = cell + col * (a / 255.0 * blend[n][1])[..., None]
                else:
                    cell[:] = np.where((a > 0)[..., None], a[..., None] / 255.0 * col, cell)
            bx, by = int((CX - BLOB_W / 2) * RES), int((CY - BLOB_H / 2) * RES)
            m = (blob > 20)[..., None]
            col = np.stack([blob * blobc[j] / 255.0 for j in range(3)], -1)
            sub = cell[by:by + BLOB_H * RES, bx:bx + BLOB_W * RES]
            sub[:] = np.where(m, col, sub)
        out.append(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)))
    out[0].save(path, save_all=True, append_images=out[1:], duration=1000 // AURAS[aura]["fps"], loop=0)
    sheet = Image.new("RGB", (W * 2 * RES, H * RES * 4))
    for k, f in enumerate((0, 6, 12, 18)):
        sheet.paste(out[f], (0, k * H * RES))
    sheet.save(path.replace(".png", "_frames.png"))


def main():
    aura = sys.argv[1] + "aura"
    poses, scale = load(aura)
    frames = [frame(i, poses, scale, AURAS[aura]["greys"], AURAS[aura].get("soft"), AURAS[aura].get("flow")) for i in range(FRAMES)]
    if "--preview" in sys.argv:
        preview(aura, frames, sys.argv[sys.argv.index("--preview") + 1])
        return
    gfx = os.path.join(ROOT, "assets", "gfx")
    for i, levels in enumerate(frames):
        for lvl, img in enumerate(levels):
            img.save(os.path.join(gfx, "%s_%02d_%d.bmp" % (aura, i, lvl)))
    print("wrote %d aura frames to %s" % (FRAMES, os.path.normpath(gfx)))


if __name__ == "__main__":
    main()
