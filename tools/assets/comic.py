"""Comic graphic style for Blobby Volley Enhanced.

Builds themes/comic.zip: the same file names as the base (flat) data, mounted
in front of it by the engine's GraphicStyle. Engine constraints are the ones
documented in generate.py (black = colour key, greyscale blobs tinted at
runtime, font highlight = +60 per channel, ...).

The look is a printed comic page with street-art colours (the 2D layer of
"mixed media" games like NFS Unbound), built from four rules applied to every
asset instead of hand-drawing a new set:

  * ink:      thick near-black contour on every shape boundary (edge detection
              on the flat render, so the line follows the real silhouette);
  * steps:    shading in 2 hard bands (light / shadow), no smooth gradients;
  * halftone: Ben-Day dots on a fixed 45 degree screen carry what the flat
              render had as a gradient (sky, floor, shadow transitions);
  * stickers: icons get a white cut line, an ink rim and a hard offset shadow.

Geometry is taken from generate.py (scenes, pole, floor, goals, blob
silhouettes), so hit shapes and court lines stay identical to the flat style.

The theme also replaces the gameplay effect sprites (gfx/fx_*.bmp, tinted by
the engine): impacts become comic bursts, trails become toon smoke puffs,
sparks become lightning bolts and the additive glow gets hard steps with a
halftone fade, so the effects follow the style without engine changes.

Usage: python -I tools/assets/comic.py --out assets/themes/comic.zip
"""
from __future__ import annotations

import argparse
import io
import math
import random
import shutil
import tempfile
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))  # sibling modules, also under python -I
import generate as G  # noqa: E402
import blobparts      # noqa: E402

KEY = (0, 0, 0)

# ------------------------------------------------------------------ palette ---
INK = (22, 18, 32)          # china ink: never pure black (that is the colour key)
INK_SHADOW = (40, 30, 64)   # hard offset shadow behind stickers and letters
PAPER = (252, 248, 236)
YELLOW = (255, 212, 0)
ORANGE = (255, 140, 0)
MAGENTA = (240, 40, 130)
MAGENTA_DK = (170, 20, 96)
CYAN = (0, 186, 240)
CYAN_DK = (0, 120, 190)
PANEL = (36, 32, 70)
PANEL_DOT = (62, 56, 112)


# ------------------------------------------------------------------ helpers ---
def save(zf: zipfile.ZipFile, name: str, img: Image.Image, mode="RGB"):
    img = img.convert("RGB")
    if mode == "P":
        img = img.quantize(colors=256, method=Image.MEDIANCUT, dither=Image.NONE)
    buf = io.BytesIO()
    img.save(buf, format="BMP")
    zf.writestr(name, buf.getvalue())


def screen(h: int, w: int, cell: float, angle: float = 45.0) -> np.ndarray:
    """Halftone screen: distance of every pixel from the centre of its dot cell
    (in cell units, 0 .. 0.71) on a grid rotated by `angle`."""
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float64)
    a = math.radians(angle)
    u = (xx * math.cos(a) + yy * math.sin(a)) / cell
    v = (-xx * math.sin(a) + yy * math.cos(a)) / cell
    fu, fv = u - np.floor(u) - 0.5, v - np.floor(v) - 0.5
    return np.sqrt(fu * fu + fv * fv)


def dots(scr: np.ndarray, coverage) -> np.ndarray:
    """Pixels inked by round dots covering `coverage` (0..~0.75) of each cell."""
    return scr < np.sqrt(np.clip(coverage, 0, 0.78) / math.pi)


def mask_of(img: Image.Image) -> np.ndarray:
    return np.asarray(img.convert("RGB")).max(axis=2) > 0


def dilate(m: np.ndarray, r: int) -> np.ndarray:
    if r <= 0:
        return m
    im = Image.fromarray(m.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(2 * r + 1))
    return np.asarray(im) > 127


def shift(m: np.ndarray, dx: int, dy: int) -> np.ndarray:
    out = np.zeros_like(m)
    h, w = m.shape[:2]
    out[max(dy, 0):h + min(dy, 0), max(dx, 0):w + min(dx, 0)] = \
        m[max(-dy, 0):h + min(-dy, 0), max(-dx, 0):w + min(-dx, 0)]
    return out


def edges(arr: np.ndarray, thr: int) -> np.ndarray:
    """Pixels on a colour boundary stronger than `thr` (sum of |dR|+|dG|+|dB|)."""
    a = arr.astype(np.int16)
    e = np.zeros(a.shape[:2], bool)
    dx = np.abs(a[:, 1:] - a[:, :-1]).sum(axis=2) > thr
    dy = np.abs(a[1:] - a[:-1]).sum(axis=2) > thr
    e[:, :-1] |= dx
    e[:-1] |= dy
    return e


def burst(cx, cy, r_out, r_in, n, seed=0, jitter=0.22, rot=0.0, aspect=1.0):
    """Jagged comic explosion outline (alternating spikes and notches),
    squashed vertically by `aspect`."""
    rng = random.Random(seed)
    pts = []
    for i in range(2 * n):
        a = rot - math.pi / 2 + i * math.pi / n + rng.uniform(-0.25, 0.25) * math.pi / n
        r = (r_out if i % 2 == 0 else r_in) * (1 + rng.uniform(-jitter, jitter * 0.5))
        pts.append((cx + r * math.cos(a), cy + r * aspect * math.sin(a)))
    return pts


def sticker(icon: Image.Image, cut: int = 2, rim: int = 1, drop: int = 3) -> Image.Image:
    """Comic sticker: the icon, a white cut line around it, an ink rim and a
    hard ink shadow down-right. The icon is shrunk to leave room for them."""
    w, h = icon.size
    s = 4
    W, H = w * s, h * s
    src = icon.convert("RGB")
    bb = src.getbbox()
    if not bb:
        return src
    src = src.crop(bb)
    room = (cut + rim) * 2 + drop
    k = min((w - room) / src.width, (h - room) / src.height)
    big = src.resize((max(1, int(src.width * k * s)), max(1, int(src.height * k * s))), Image.LANCZOS)
    canvas = Image.new("RGB", (W, H), KEY)
    ox = (W - drop * s - big.width) // 2
    oy = (H - drop * s - big.height) // 2
    layer = Image.new("RGB", (W, H), KEY)
    layer.paste(big, (ox, oy))
    m = mask_of(layer)
    m_cut = dilate(m, cut * s)
    m_rim = dilate(m_cut, rim * s)
    m_shadow = shift(m_rim, drop * s, drop * s)
    arr = np.zeros((H, W, 3), np.uint8)
    arr[m_shadow] = INK_SHADOW
    arr[m_rim] = INK
    arr[m_cut] = PAPER
    lay = np.asarray(layer)
    arr[m] = lay[m]
    canvas = Image.fromarray(arr, "RGB")
    return canvas.resize((w, h), Image.BOX)


def keyed_paste(dst: Image.Image, src: Image.Image, xy):
    dst.paste(src, xy, Image.fromarray(mask_of(src).astype(np.uint8) * 255))


# ============================================================ COMIC FILTER ===
def ink_lines(img: Image.Image, blur: float = 2.4, thr: float = 15.0) -> np.ndarray:
    """Ink mask of a flat render drawn with hard edges. Edges are measured on a
    blurred copy: specks and thin details (stars, plank seams) fade below the
    threshold, while the line on a real shape boundary gets wider the stronger
    the contrast -> variable line weight, like a brush."""
    soft = np.asarray(img.convert("RGB").filter(ImageFilter.GaussianBlur(blur))).astype(np.int16)
    g = np.zeros(soft.shape[:2], np.float64)
    g[:, 1:-1] = np.abs(soft[:, 2:] - soft[:, :-2]).sum(axis=2) / 2
    g[1:-1] = np.maximum(g[1:-1], np.abs(soft[2:] - soft[:-2]).sum(axis=2) / 2)
    return drop_specks(g > thr)


def box_count(m: np.ndarray, r: int) -> np.ndarray:
    """Number of set pixels in the (2r+1)^2 box around every pixel."""
    c = np.pad(m.astype(np.int32), ((r + 1, r), (r + 1, r))).cumsum(0).cumsum(1)
    n = 2 * r + 1
    return c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]


def drop_specks(ink: np.ndarray, inner: int = 11, outer: int = 19) -> np.ndarray:
    """Remove ink rings around specks (snowflakes, stars): a pixel whose
    component fits in the inner box has no ink in the ring between the inner
    and the outer box."""
    isolated = box_count(ink, outer) == box_count(ink, inner)
    return ink & ~isolated


def comic_filter(img: Image.Image, colors: int = 30, cell: float = 14, gain: float = 8.0,
                 blur: float = 2.4, thr: float = 15.0) -> Image.Image:
    """Flat render (drawn at 2x, hard edges) -> comic page at the same size.

    Colours are posterized into flat cels; whatever gradient the posterization
    removes comes back as halftone dots on a 45 degree screen (darker dots
    where the original was darker than its cel, lighter ones where it was
    lighter), then the ink goes on top (see ink_lines)."""
    rgb = img.convert("RGB")
    a = np.asarray(rgb).astype(np.float64)
    b = np.asarray(rgb.quantize(colors=colors, method=Image.MEDIANCUT, kmeans=2, dither=Image.NONE)
                   .convert("RGB")).astype(np.float64)
    lum = np.array([0.299, 0.587, 0.114])
    res = a @ lum - b @ lum
    scr = screen(*a.shape[:2], cell)
    out = b.copy()
    dark = dots(scr, -res / gain)
    light = dots(scr, res / gain) & ~dark
    out[dark] = b[dark] * 0.72 + np.array(INK) * 0.1
    out[light] = b[light] * 0.6 + 255 * 0.4
    out[ink_lines(rgb, blur, thr)] = INK
    return Image.fromarray(out.clip(0, 255).astype(np.uint8), "RGB")


# ===================================================================== BLOB ===
def make_blobs(zf):
    """Greyscale blob (tinted by the player colour): flat body, a hard
    crescent shadow, a halftone band where shadow meets light, a comic
    gloss (curved stroke + dot) and a heavy ink contour."""
    k = 4
    for i in range(1, 6):
        src = Image.open(G.MASK_DIR / f"blobbym{i}.bmp").convert("L")
        w, h = src.size
        W, H = w * k, h * k
        mask = src.point(lambda x: 255 if x > 8 else 0)
        big = mask.resize((W, H), Image.BILINEAR).filter(ImageFilter.GaussianBlur(k * 0.6))
        big = big.point(lambda x: 255 if x > 127 else 0)
        m = np.asarray(big) > 0
        bx0, by0, bx1, by1 = big.getbbox()
        bw, bh = bx1 - bx0, by1 - by0

        body = np.zeros((H, W), np.float64)
        body[m] = 236
        shadow = m & ~shift(m, -int(bw * 0.13), -int(bh * 0.10))
        band = m & ~shift(m, -int(bw * 0.24), -int(bh * 0.19)) & ~shadow
        scr = screen(H, W, 4 * k)
        body[shadow] = 150
        body[band & dots(scr, 0.42)] = 150

        gloss = Image.new("L", (W, H), 0)
        gd = ImageDraw.Draw(gloss)
        hx, hy = bx0 + bw * 0.16, by0 + bh * 0.10
        gd.arc([hx, hy, hx + bw * 0.46, hy + bh * 0.46], 195, 255, fill=255, width=int(k * 3.2))
        gd.ellipse([hx + bw * 0.40, hy + bh * 0.005, hx + bw * 0.48, hy + bh * 0.075], fill=255)
        body[(np.asarray(gloss) > 0) & m] = 255

        rim = m & ~(np.asarray(big.filter(ImageFilter.MinFilter(2 * int(k * 1.6) + 1))) > 0)
        body[rim] = 56
        body[~m] = 0
        out = Image.fromarray(body.astype(np.uint8), "L").convert("RGB").resize((w, h), Image.BOX)
        save(zf, f"gfx/blobbym{i}.bmp", out, mode="P")


def make_blobparts(zf):
    """Faces and accessories: the flat parts with a heavier ink stroke."""
    geos = {f: blobparts.Geo(f, bold=1.45) for f in range(1, 6)}
    for cat, names in blobparts.PARTS.items():
        for name in names:
            for f in range(1, 6):
                save(zf, f"gfx/blob/{cat}_{name}_{f}.bmp", blobparts.render(cat, name, f, geos[f]))


def make_shadows(zf):
    """Halftone floor shadows: dense dots in the middle, thinning to the rim
    (the engine draws them half transparent)."""
    def sprite(w, h, box):
        s = 4
        W, H = w * s, h * s
        x0, y0, x1, y1 = [v * s for v in box]
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float64)
        cx, cy, rx, ry = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2
        r = np.sqrt(((xx - cx) / rx) ** 2 + ((yy - cy) / ry) ** 2)
        cov = np.where(r < 0.55, 0.78, 0.78 * np.clip((1 - r) / 0.45, 0, 1))
        on = dots(screen(H, W, 4 * s), cov) & (r < 1)
        arr = np.zeros((H, W, 3), np.uint8)
        arr[on] = (34, 30, 44)
        return Image.fromarray(arr, "RGB").resize((w, h), Image.BOX)

    for i, box in enumerate(G.SHADOW_BOXES, start=1):
        save(zf, f"gfx/sch1{i}.bmp", sprite(128, 32, box))
    save(zf, "gfx/schball.bmp", sprite(69, 17, (1, 1, 68, 16)))


# ===================================================================== BALL ===
def render_comic_ball(size: int, spin: float, pattern: str = "default", ss: int = 2) -> Image.Image:
    """Flat surface pattern with ink seams, a hard shadow band, halftone dots
    on a fixed screen between light and shadow (print dots do not rotate with
    the ball), a comic shine and a heavy ink rim."""
    n = size * ss
    r = (n / 2) - 0.5 * ss
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float64)
    u = (xx + 0.5 - n / 2) / r
    v = (yy + 0.5 - n / 2) / r
    rr = u * u + v * v
    inside = rr <= 1.0
    z = np.sqrt(np.clip(1 - rr, 0, 1))
    normal = np.stack([u, -v, z], axis=-1)

    m = G._rot(0, 0, spin) @ G._rot(math.radians(-28), math.radians(32), 0)
    p = normal @ m
    col, seam = (G._pattern_steel if pattern == "steel" else G.BALL_PATTERNS[pattern])(p)
    col[seam] = INK

    light = np.array([-0.55, 0.62, 0.56])
    light /= np.linalg.norm(light)
    d = normal @ light
    scr = screen(n, n, size / 14 * ss)
    shade = np.ones_like(d)
    shade[d < 0.02] = 0.68
    trans = (d >= 0.02) & (d < 0.34)
    shade[trans & dots(scr, 0.55 * (0.34 - d) / 0.32)] = 0.68
    col *= shade[..., None]
    col[seam] = INK

    # shine: a crescent stroke and a dot, top-left
    sx, sy = u + 0.36, v + 0.38
    ring = np.sqrt(sx * sx + sy * sy)
    ang = np.arctan2(sy, sx)
    shine = (np.abs(ring - 0.30) < 0.055) & (ang > math.radians(-185)) & (ang < math.radians(-95))
    shine |= ((u + 0.02) ** 2 + (v + 0.63) ** 2) < 0.065 ** 2
    col[shine & inside] = PAPER

    col[rr > (1 - 0.085) ** 2] = INK
    col[~inside] = 0
    img = Image.fromarray(col.clip(0, 255).astype(np.uint8), "RGB")
    return G.downsample(img, (size, size))


def make_balls(zf):
    for name in G.BALL_PATTERNS:
        for i in range(16):
            save(zf, G.ball_file(name, i + 1), render_comic_ball(128, -i * 2 * math.pi / 16, name))


# ===================================================================== FONT ===
SHEAR = 0.16  # italic slant of the comic lettering


def shear_img(img: Image.Image, k: float = SHEAR) -> Image.Image:
    """Slant right (top moves right) by k, widening the image."""
    w, h = img.size
    extra = int(math.ceil(k * h))
    return img.transform((w + extra, h), Image.AFFINE, (1, k, -k * h, 0, 1, 0),
                         resample=Image.BICUBIC, fillcolor=KEY)


def comic_text(text: str, size: int, top_col, bot_col, stroke: float, drop: float, split: float = 0.55,
               weight: int = 700) -> Image.Image:
    """Comic lettering on the black key: two-tone fill split at `split` of the
    cap height, ink outline, hard offset shadow, slanted."""
    f = G.font(size, weight=weight)
    st = max(1, int(stroke))
    bb = f.getbbox(text, stroke_width=st)
    pad = st + int(drop) + 4
    W, H = bb[2] - bb[0] + 2 * pad, bb[3] - bb[1] + 2 * pad
    o = (pad - bb[0], pad - bb[1])
    fill = Image.new("L", (W, H), 0)
    ImageDraw.Draw(fill).text(o, text, font=f, fill=255)
    full = Image.new("L", (W, H), 0)
    ImageDraw.Draw(full).text(o, text, font=f, fill=255, stroke_width=st, stroke_fill=255)
    fm, om = np.asarray(fill) > 127, np.asarray(full) > 127
    cap = f.getbbox("H")
    y_split = o[1] + cap[1] + (cap[3] - cap[1]) * split
    rows = np.arange(H)[:, None]
    arr = np.zeros((H, W, 3), np.uint8)
    dm = shift(om, int(drop), int(drop))
    arr[dm] = INK_SHADOW
    arr[om] = INK
    arr[fm & (rows < y_split)] = top_col
    arr[fm & (rows >= y_split)] = bot_col
    return shear_img(Image.fromarray(arr, "RGB"))


def render_comic_char(ch: str) -> Image.Image:
    """24x24 font cell, same baseline rules as the flat font (generate.py)."""
    ss = 4
    n = 24 * ss
    img = Image.new("RGB", (n, n), KEY)
    if ch == " ":
        return G.downsample(img, (24, 24))
    f = G.font(22 * ss, weight=700)
    cap_top, cap_bot = f.getbbox("H")[1], f.getbbox("H")[3]
    k = (17 * ss) / (cap_bot - cap_top)
    stroke = 2.0 * ss / k
    glyph = comic_text(ch, 22 * ss, YELLOW, ORANGE, stroke, 1.4 * ss / k, split=0.5)
    gb = glyph.getbbox()
    if not gb:
        return G.downsample(img, (24, 24))
    # glyph image origin: pad - bb[0]; recover the baseline from the font metrics
    st = max(1, int(stroke))
    bb = f.getbbox(ch, stroke_width=st)
    pad = st + int(1.4 * ss / k) + 4
    base_y = pad - bb[1] + cap_bot          # baseline row inside the glyph image
    crop = glyph.crop(gb)
    base_in_crop = base_y - gb[1]
    baseline_cell = 20 * ss + 2 * ss
    top = baseline_cell - base_in_crop * k
    if top < 0:
        k = baseline_cell / base_in_crop
        top = 0
    kx = k * min(1.0, (23 * ss) / max(crop.width * k, 1))
    cw, chh = max(1, int(crop.width * kx)), max(1, int(crop.height * k))
    crop = crop.resize((cw, chh), Image.LANCZOS)
    x = (n - cw) // 2
    y = max(0, min(n - chh, int(round(top))))
    img.paste(crop, (x, y))
    return G.downsample(img, (24, 24))


def make_font(zf):
    for idx, ch in G.FONT_CHARS.items():
        save(zf, f"gfx/font{idx:02d}.bmp", render_comic_char(ch))
    for idx, fn in {57: G._eye, 58: G._lock}.items():
        save(zf, f"gfx/font{idx:02d}.bmp", G._icon(fn))


# ======================================================== ICONS & STICKERS ===
def make_ability_icons(zf):
    for i in range(16):
        save(zf, G.HEAVY_BALL_FILE.format(i + 1), render_comic_ball(128, -i * 2 * math.pi / 16, "steel"))
    for kind in G.ABILITY_IDS:
        save(zf, f"gfx/ability_{kind}.bmp", sticker(G._ability_icon(kind)))
    ninja = G.ROOT / "assets" / "gfx" / "ability_ninja.bmp"
    if ninja.exists():
        save(zf, "gfx/ability_ninja.bmp", sticker(Image.open(ninja)))


def make_menu_icons(zf):
    for kind in G.MENU_IDS:
        save(zf, f"gfx/menu_{kind}.bmp", sticker(G._menu_icon(kind)))
    save(zf, "gfx/menu_tile.bmp", comic_panel(224, 136))


def make_tab_icons(zf):
    for tab in ("audio", "controls", "game", "graphics", "more", "network"):
        p = G.ROOT / "assets" / "gfx" / f"tab_{tab}.bmp"
        if p.exists():
            save(zf, f"gfx/tab_{tab}.bmp", sticker(Image.open(p)))


def comic_panel(w: int, h: int) -> Image.Image:
    """Menu tile as a comic panel: hard ink shadow, ink frame with a white
    keyline, night-blue fill with a halftone fade from the top-left corner and
    a slanted yellow/magenta tape at the foot (the label sits above it)."""
    s = 4
    W, H = w * s, h * s
    drop, frame, key = 5 * s, 4 * s, 2 * s
    arr = np.zeros((H, W, 3), np.uint8)
    box = np.zeros((H, W), bool)
    box[0:H - drop, 0:W - drop] = True
    arr[shift(box, drop, drop)] = INK_SHADOW
    arr[box] = INK
    inner = shift(np.pad(np.ones((H - drop - 2 * frame, W - drop - 2 * frame), bool),
                         ((0, drop + 2 * frame), (0, drop + 2 * frame))), frame, frame)
    arr[inner] = PAPER
    fill = shift(np.pad(np.ones((H - drop - 2 * frame - 2 * key, W - drop - 2 * frame - 2 * key), bool),
                        ((0, drop + 2 * frame + 2 * key), (0, drop + 2 * frame + 2 * key))),
                 frame + key, frame + key)
    arr[fill] = PANEL
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float64)
    fade = np.clip(1 - np.sqrt((xx / W) ** 2 + (yy / H) ** 2) / 0.9, 0, 1)
    arr[fill & dots(screen(H, W, 7 * s), 0.7 * fade)] = PANEL_DOT
    img = Image.fromarray(arr, "RGB")
    d = ImageDraw.Draw(img)
    ty = H - drop - frame - key - 9 * s
    x0, x1 = frame + key, W - drop - frame - key
    d.polygon([(x0, ty + 3 * s), (x1, ty - 2 * s), (x1, ty + 4 * s), (x0, ty + 9 * s)], fill=YELLOW)
    d.polygon([(x0, ty + 9 * s), (x1, ty + 4 * s), (x1, ty + 9 * s), (x0, ty + 9 * s)], fill=MAGENTA)
    d.line([(x0, ty + 3 * s), (x1, ty - 2 * s)], fill=INK, width=int(1.5 * s))
    return img.resize((w, h), Image.BOX)


def make_guide(zf):
    """Guide pages framed as comic panels (thick ink frame, white keyline)."""
    out = G.ROOT / "assets"
    for name, fn in G.GUIDE_PAGES.items():
        img = fn(out).convert("RGB")
        d = ImageDraw.Draw(img)
        w, h = img.size
        d.rectangle([0, 0, w - 1, h - 1], outline=INK, width=4)
        d.rectangle([4, 4, w - 5, h - 5], outline=PAPER, width=2)
        save(zf, f"gfx/guide_{name}.bmp", img)


# ======================================================================= UI ===
def ui_icon(draw, size=(24, 24), drop=2) -> Image.Image:
    """Small UI glyph: drawn in white at 4x by `draw(d, s)`, then coloured
    yellow with an orange lower half, ink outline and a hard shadow."""
    s = 4
    w, h = size
    W, H = w * s, h * s
    m = Image.new("L", (W, H), 0)
    draw(ImageDraw.Draw(m), s)
    fm = np.asarray(m) > 127
    om = dilate(fm, int(1.5 * s))
    arr = np.zeros((H, W, 3), np.uint8)
    arr[shift(om, drop * s // 2, drop * s // 2)] = INK_SHADOW
    arr[om] = INK
    rows = np.arange(H)[:, None]
    ys = np.nonzero(fm.any(axis=1))[0]
    split = (ys.min() + ys.max()) / 2 if len(ys) else H / 2
    arr[fm & (rows < split)] = YELLOW
    arr[fm & (rows >= split)] = ORANGE
    return Image.fromarray(arr, "RGB").resize(size, Image.BOX)


def make_ui(zf):
    def arrow(d, s):  # pointing left
        d.polygon([(4 * s, 12 * s), (12 * s, 4 * s), (12 * s, 9 * s), (20 * s, 9 * s),
                   (20 * s, 15 * s), (12 * s, 15 * s), (12 * s, 20 * s)], fill=255)

    left = ui_icon(arrow)
    save(zf, "gfx/pfeil_links.bmp", left, mode="P")
    save(zf, "gfx/pfeil_rechts.bmp", ui_icon(lambda d, s: d.polygon(
        [(20 * s, 12 * s), (12 * s, 4 * s), (12 * s, 9 * s), (4 * s, 9 * s),
         (4 * s, 15 * s), (12 * s, 15 * s), (12 * s, 20 * s)], fill=255)), mode="P")
    save(zf, "gfx/pfeil_oben.bmp", ui_icon(lambda d, s: d.polygon(
        [(12 * s, 3 * s), (20 * s, 11 * s), (15 * s, 11 * s), (15 * s, 19 * s),
         (9 * s, 19 * s), (9 * s, 11 * s), (4 * s, 11 * s)], fill=255)), mode="P")
    save(zf, "gfx/pfeil_unten.bmp", ui_icon(lambda d, s: d.polygon(
        [(12 * s, 20 * s), (20 * s, 12 * s), (15 * s, 12 * s), (15 * s, 4 * s),
         (9 * s, 4 * s), (9 * s, 12 * s), (4 * s, 12 * s)], fill=255)), mode="P")

    save(zf, "gfx/btn_play.bmp", ui_icon(lambda d, s: d.polygon([(7 * s, 4 * s), (19 * s, 12 * s), (7 * s, 20 * s)], fill=255)))

    def pause(d, s):
        d.rectangle([6 * s, 5 * s, 10 * s, 19 * s], fill=255)
        d.rectangle([14 * s, 5 * s, 18 * s, 19 * s], fill=255)
    save(zf, "gfx/btn_pause.bmp", ui_icon(pause))

    def fast(d, s):
        d.polygon([(3 * s, 5 * s), (11 * s, 12 * s), (3 * s, 19 * s)], fill=255)
        d.polygon([(11 * s, 5 * s), (19 * s, 12 * s), (11 * s, 19 * s)], fill=255)
    save(zf, "gfx/btn_fast.bmp", ui_icon(fast))

    def slow(d, s):
        d.polygon([(19 * s, 5 * s), (11 * s, 12 * s), (19 * s, 19 * s)], fill=255)
        d.polygon([(11 * s, 5 * s), (3 * s, 12 * s), (11 * s, 19 * s)], fill=255)
    save(zf, "gfx/btn_slow.bmp", ui_icon(slow))

    def knob(d, s):
        d.rounded_rectangle([4 * s, 3 * s, 17 * s, 20 * s], radius=3 * s, fill=255)
    kn = ui_icon(knob, size=(22, 24))
    kd = ImageDraw.Draw(kn)
    for y in (9, 12, 15):
        kd.line([(8, y), (13, y)], fill=INK, width=1)
    save(zf, "gfx/scrollbar.bmp", kn)
    make_tab_icons(zf)


# ============================================================ TROPHY/TITLE ===
def make_trophy(zf):
    tmp = Path(tempfile.mkdtemp(prefix="comic_trophy_"))
    try:
        G.make_trophy(tmp)
        img = Image.open(tmp / "gfx" / "pokal.bmp").convert("RGB")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    w, h = img.size
    big = img.resize((w * 2, h * 2), Image.NEAREST)
    ink = comic_filter(big, colors=12, cell=9, thr=22)
    arr = np.asarray(ink).copy()
    arr[~mask_of(big)] = 0
    save(zf, "gfx/pokal.bmp", sticker(Image.fromarray(arr).resize((w, h), Image.BOX), cut=3, rim=2, drop=5))


def make_coins(zf):
    """the toss coin, inked and screened like the trophy (no sticker: the
    faces and the rim must stay centred and of the same size)"""
    for face in G.COIN_FACES:
        img = G._coin(face)
        w, h = img.size
        big = img.resize((w * 2, h * 2), Image.NEAREST)
        ink = comic_filter(big, colors=10, cell=8, thr=22)
        arr = np.asarray(ink).copy()
        arr[~mask_of(big)] = 0
        save(zf, G.COIN_FILE.format(face), Image.fromarray(arr).resize((w, h), Image.BOX))


def make_title(zf):
    """BLOBBY / VOLLEY in slanted comic lettering on a cyan/magenta explosion,
    a "3" in a yellow burst and the ball over the O."""
    w, h, s = 426, 246, 3
    W, H = w * s, h * s
    canvas = Image.new("RGB", (W, H), KEY)
    d = ImageDraw.Draw(canvas)

    # background explosion: magenta outer burst, cyan inner one, halftone dots
    d.polygon(burst(W / 2, H / 2, 206 * s, 150 * s, 16, seed=4, aspect=0.56), fill=MAGENTA, outline=INK, width=4 * s)
    d.polygon(burst(W / 2, H / 2, 168 * s, 124 * s, 14, seed=9, rot=0.2, aspect=0.56),
              fill=CYAN, outline=INK, width=3 * s)
    arr = np.asarray(canvas).copy()
    is_mag = np.all(arr == MAGENTA, axis=2)
    is_cy = np.all(arr == CYAN, axis=2)
    scr = screen(H, W, 8 * s)
    yy, xx = np.mgrid[0:H, 0:W]
    fade = np.clip(np.sqrt(((xx - W / 2) / (W / 2)) ** 2 + ((yy - H / 2) / (H / 2)) ** 2), 0, 1)
    arr[is_mag & dots(scr, 0.55 * fade)] = MAGENTA_DK
    arr[is_cy & dots(scr, 0.45 * fade)] = CYAN_DK
    canvas = Image.fromarray(arr, "RGB")

    top = comic_text("BLOBBY", 64 * s, YELLOW, ORANGE, 5 * s, 6 * s)
    bot = comic_text("VOLLEY", 62 * s, PAPER, (205, 214, 232), 5 * s, 6 * s)
    overlap = 12 * s
    y1 = (H - (top.height + bot.height - overlap)) // 2
    x1 = (W - top.width - 58 * s) // 2 + 6 * s
    keyed_paste(canvas, top, (x1, y1))

    # "3" in a yellow burst after BLOBBY
    badge = Image.new("RGB", (70 * s, 70 * s), KEY)
    bd = ImageDraw.Draw(badge)
    bpts = burst(35 * s, 35 * s, 33 * s, 24 * s, 9, seed=2)
    bd.polygon([(x + 3 * s, y + 3 * s) for x, y in bpts], fill=INK_SHADOW)
    bd.polygon(bpts, fill=YELLOW, outline=INK, width=3 * s)
    three = comic_text("3", 40 * s, MAGENTA, MAGENTA_DK, 3 * s, 0)
    keyed_paste(badge, three, ((badge.width - three.width) // 2 - s, (badge.height - three.height) // 2 - 2 * s))
    keyed_paste(canvas, badge, (x1 + top.width - 4 * s, y1 + (top.height - badge.height) // 2))

    y2 = y1 + top.height - overlap
    x2 = (W - bot.width) // 2
    keyed_paste(canvas, bot, (x2, y2))

    # ball over the O: measure the unslanted letters, then follow the slant
    f = G.font(62 * s, weight=700)
    st = 5 * s
    bb = f.getbbox("VOLLEY", stroke_width=st)
    pad = st + 6 * s + 4
    vo_l = f.getlength("V")
    o_box = f.getbbox("O")
    cap = f.getbbox("H")
    o_cx = pad - bb[0] + vo_l + (o_box[0] + o_box[2]) / 2
    o_cy = pad - bb[1] + (cap[1] + cap[3]) / 2
    o_cx += SHEAR * (bot.height - o_cy)
    dia = int((o_box[3] - o_box[1]) * 1.12)
    ball = render_comic_ball(dia, 0.3)
    keyed_paste(canvas, ball, (int(x2 + o_cx - ball.width / 2), int(y2 + o_cy - ball.height / 2)))

    save(zf, "gfx/titel.bmp", canvas.resize((w, h), Image.BOX))


# ======================================================== GAMEPLAY EFFECTS ===
def make_fx(zf):
    """Comic versions of the effect sprites (white fill = tinted by the engine,
    ink stays dark). Same sizes and orientation as generate.make_fx_sprites."""
    s = 4

    def canvas(n):
        img = Image.new("RGB", (n * s, n * s), KEY)
        return img, ImageDraw.Draw(img)

    # fx_star: impact burst, irregular spikes, halftone ring inside
    img, d = canvas(96)
    d.polygon(burst(48 * s, 48 * s, 46 * s, 25 * s, 11, seed=7), fill=(255, 255, 255), outline=INK, width=3 * s)
    arr = np.asarray(img).copy()
    white = np.all(arr == 255, axis=2)
    yy, xx = np.mgrid[0:96 * s, 0:96 * s]
    r = np.sqrt((xx - 48 * s) ** 2 + (yy - 48 * s) ** 2) / (48 * s)
    arr[white & dots(screen(96 * s, 96 * s, 6 * s), np.clip((r - 0.22) * 1.4, 0, 0.6))] = (196, 196, 196)
    save(zf, "gfx/fx_star.bmp", Image.fromarray(arr).resize((96, 96), Image.BOX))

    # fx_ring: shock ring of tapered impact strokes around a broken ink ring
    img, d = canvas(96)
    rng = random.Random(3)
    c = 48 * s
    for i in range(16):
        a = i * 2 * math.pi / 16 + rng.uniform(-0.08, 0.08)
        r0, r1 = (30 + rng.uniform(-2, 3)) * s, (44 + rng.uniform(-4, 2)) * s
        wdt = 0.11
        pts = [(c + r0 * math.cos(a - wdt), c + r0 * math.sin(a - wdt)),
               (c + r1 * math.cos(a), c + r1 * math.sin(a)),
               (c + r0 * math.cos(a + wdt), c + r0 * math.sin(a + wdt))]
        d.polygon(pts, fill=(255, 255, 255), outline=INK, width=int(1.5 * s))
    for i in range(8):
        a0 = i * 45 + rng.uniform(4, 10)
        d.arc([c - 27 * s, c - 27 * s, c + 27 * s, c + 27 * s], a0, a0 + 30, fill=INK, width=7 * s)
        d.arc([c - 25.5 * s, c - 25.5 * s, c + 25.5 * s, c + 25.5 * s], a0 + 2, a0 + 28, fill=(255, 255, 255), width=4 * s)
    save(zf, "gfx/fx_ring.bmp", img.resize((96, 96), Image.BOX))

    # fx_spark: a lightning bolt pointing right
    img, d = canvas(48)
    bolt = [(2, 17), (22, 11), (19, 20), (46, 24), (25, 31), (28, 38), (2, 29), (15, 24)]
    d.polygon([(x * s, y * s) for x, y in bolt], fill=(255, 255, 255), outline=INK, width=int(2.5 * s))
    save(zf, "gfx/fx_spark.bmp", img.resize((48, 48), Image.BOX))

    # fx_puff: toon smoke cloud: bulbous lobes, hard shadow band, ink rim
    img, d = canvas(64)
    lobes = [(32, 34, 20), (19, 36, 13), (45, 36, 13), (25, 22, 12), (40, 23, 12), (32, 46, 13)]
    m = Image.new("L", img.size, 0)
    md = ImageDraw.Draw(m)
    for x, y, r in lobes:
        md.ellipse([(x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s], fill=255)
    mm = np.asarray(m) > 0
    rim = mm & ~(np.asarray(m.filter(ImageFilter.MinFilter(2 * int(2.6 * s) + 1))) > 0)
    shade = mm & ~shift(mm, -5 * s, -5 * s)
    arr = np.zeros(mm.shape + (3,), np.uint8)
    arr[mm] = 255
    arr[shade] = 178
    hl = Image.new("L", img.size, 0)
    ImageDraw.Draw(hl).ellipse([20 * s, 15 * s, 29 * s, 22 * s], fill=255)
    arr[(np.asarray(hl) > 0) & mm & ~shade] = 255
    arr[rim] = INK
    save(zf, "gfx/fx_puff.bmp", Image.fromarray(arr).resize((64, 64), Image.BOX))

    # fx_glow (additive): solid core, one hard step, then a halftone fade
    n = 128
    yy, xx = np.mgrid[0:n * s, 0:n * s].astype(np.float64)
    r = np.sqrt((xx + 0.5 - n * s / 2) ** 2 + (yy + 0.5 - n * s / 2) ** 2) / (n * s / 2)
    v = np.zeros_like(r)
    v[r < 0.62] = 120
    v[r < 0.34] = 230
    halo = (r >= 0.62) & (r < 1.0) & dots(screen(n * s, n * s, 9 * s), 0.6 * (1 - r) / 0.38)
    v[halo] = 120
    img = Image.fromarray(np.stack([v] * 3, -1).astype(np.uint8), "RGB").resize((n, n), Image.BOX)
    save(zf, "gfx/fx_glow.bmp", img)


# ============================================================== BACKGROUNDS ===
def comic_pole(img: Image.Image, style: dict) -> None:
    """Net pole in place of generate.Scene.pole (same frame x 392..408, top at
    y 276), drawn on the 2x canvas after the filter: heavy ink, flat colour, a
    hard shadow side with a halftone edge, a white gloss stroke, and the floor
    shadow printed as dots instead of a transparent band."""
    s = G.BS
    X = lambda x: (x + G.OX) * s  # frame x -> canvas x
    col, dk = style["col"][:3], style["col_dk"][:3]
    stripe = style["stripe"][:3] if style["stripe"] else None
    sh = style["shadow"]
    arr = np.asarray(img).copy()
    H, W = arr.shape[:2]

    # floor shadow: same footprint as the flat one, dots darken the floor
    m = Image.new("L", (W, H), 0)
    ImageDraw.Draw(m).polygon([(X(394), 600 * s), (X(407), 600 * s), (X(537), 450 * s), (X(520), 450 * s)], fill=255)
    fm = (np.asarray(m) > 0) & dots(screen(H, W, 9), 0.55)
    arr[fm] = (arr[fm] * 0.6 + np.array(sh[:3], float) * 0.25).clip(0, 255)

    pole = Image.fromarray(arr, "RGB")
    d = ImageDraw.Draw(pole)
    d.rounded_rectangle([X(390), 274 * s, X(410), 606 * s], radius=10 * s, fill=INK)
    d.rounded_rectangle([X(394), 278 * s, X(406), 606 * s], radius=6 * s, fill=col)
    if stripe:
        for y in range(300, 600, 44):
            d.rectangle([X(394), y * s, X(406), (y + 18) * s], fill=stripe)
    arr = np.asarray(pole).copy()
    # shadow side: right third solid, a halftone column before it
    yy = np.arange(H)[:, None]
    xx = np.arange(W)[None, :]
    body = (yy >= 284 * s) & (xx >= X(394)) & (xx < X(406))
    solid = body & (xx >= X(402))
    edge = body & (xx >= X(399)) & (xx < X(402)) & dots(screen(H, W, 5), 0.5)
    for msk in (solid, edge):
        arr[msk] = (arr[msk] * 0.70 + np.array(INK) * 0.08).astype(np.uint8)
    pole = Image.fromarray(arr, "RGB")
    d = ImageDraw.Draw(pole)
    d.rounded_rectangle([X(396), 284 * s, X(398), 596 * s], radius=1 * s, fill=PAPER)
    d.ellipse([X(396), 280 * s, X(400), 284 * s], fill=PAPER)
    img.paste(pole)


def make_backgrounds(zf):
    """The flat scenes of generate.py (same floor, goals, layout), inked and
    printed with halftone dots; the pole is redrawn in comic style on top."""
    G.Scene.DRAW_POLE = False
    try:
        for name, fn in G.BACKGROUNDS.items():
            scene = fn()
            page = comic_filter(scene.img.convert("RGB"))  # 2x canvas, hard edges
            if getattr(scene, "pole_style", None):
                comic_pole(page, scene.pole_style)
            save(zf, f"backgrounds/{name}", page.resize((G.BW, G.BH), Image.BOX))
    finally:
        G.Scene.DRAW_POLE = True


# ===================================================================== MAIN ===
STEPS = ("balls", "blobs", "blobparts", "shadows", "ability_icons", "menu_icons", "guide", "font", "ui",
         "trophy", "title", "fx", "coins", "backgrounds")


def build(out: Path, only=None):
    out.parent.mkdir(parents=True, exist_ok=True)
    steps = [s for s in STEPS if not only or s in only]
    if only:
        # partial build: keep the other entries of an existing archive
        old = {}
        if out.exists():
            with zipfile.ZipFile(out) as zin:
                old = {n: zin.read(n) for n in zin.namelist()}
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
            for step in steps:
                print(f"  comic: {step}")
                globals()[f"make_{step}"](zf)
            fresh = set(zf.namelist())
            for n, data in old.items():
                if n not in fresh:
                    zf.writestr(n, data)
        out.write_bytes(buf.getvalue())
    else:
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
            for step in steps:
                print(f"  comic: {step}")
                globals()[f"make_{step}"](zf)
    print(f"  -> {out} ({out.stat().st_size / 1e6:.1f} MB)")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=G.ROOT / "assets" / "themes" / "comic.zip")
    ap.add_argument("--only", nargs="*", choices=STEPS, help="rebuild only these parts")
    a = ap.parse_args()
    build(a.out, a.only)
