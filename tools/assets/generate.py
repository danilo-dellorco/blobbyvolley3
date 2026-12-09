"""Procedural generator for the Blobby Volley Enhanced flat-vector art set.

Writes every in-game graphic (backgrounds, ball, blob, font, UI, trophy, logo)
and the Android launcher icons. Everything is drawn from code so the whole set
shares one palette, one outline weight and one lighting direction.

Engine constraints (from libblobby.so / the original assets):
  * BMP files, pure black (0,0,0) is the transparency colour key -> never use it
    inside a sprite; the navy outline keeps antialiased edges non-black.
  * backgrounds 800x600; the net pole is painted into the background at
    x 393..407, rounded top at y~277, down to the bottom of the screen.
    The playing floor is y >= ~440, blobs stand on y = 500.
  * ball%02d.bmp: 16 rotation frames, 128x128.
  * blobbym%d.bmp: 5 animation frames 75x89, greyscale (tinted at runtime by
    multiplying with the player colour). Silhouettes are taken from
    art/blob-masks so the hit shape stays identical.
  * font%02d.bmp: 59 glyphs 24x24, fixed 24 px advance. The engine builds the
    "highlighted" font by adding +60 per channel, so the base colour must not
    be white.
  * backgrounds/strand2.bmp is the hard-coded fallback background.

Usage:  python -I tools/assets/generate.py --out assets [--res android/app/src/main/res]
"""
from __future__ import annotations

import argparse
import math
import random
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
FONT_PATH = ROOT / "art" / "fonts" / "Fredoka.ttf"
MASK_DIR = ROOT / "art" / "blob-masks"

# ---------------------------------------------------------------- palette ---
INK = (27, 35, 64)          # outline / dark navy
INK_SOFT = (52, 62, 102)
YELLOW = (255, 198, 46)
YELLOW_LT = (255, 226, 122)
YELLOW_DK = (222, 152, 22)
BLUE = (46, 134, 222)
BLUE_DK = (30, 96, 176)
WHITE = (250, 249, 244)
WHITE_DK = (214, 220, 232)
CORAL = (255, 105, 92)
CORAL_DK = (214, 70, 64)

SS = 4  # supersampling factor for sprites


# ---------------------------------------------------------------- helpers ---
def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def downsample(img: Image.Image, size) -> Image.Image:
    # BOX never overshoots, so edges blend monotonically into the black key
    return img.resize(size, Image.BOX)


def font(size_px: int, weight: int = 700, width: int = 100) -> ImageFont.FreeTypeFont:
    f = ImageFont.truetype(str(FONT_PATH), size_px)
    try:
        f.set_variation_by_axes([weight, width])
    except Exception:
        pass
    return f


def save_bmp(img: Image.Image, path: Path, mode: str = "RGB"):
    path.parent.mkdir(parents=True, exist_ok=True)
    img = img.convert("RGB")
    if mode == "P":
        img = img.quantize(colors=256, method=Image.MEDIANCUT, dither=Image.NONE)
    img.save(path, format="BMP")


def vgradient(w, h, stops):
    """stops: list of (pos 0..1, rgb). Returns RGB image."""
    ys = np.linspace(0, 1, h)
    out = np.zeros((h, 3))
    pos = [s[0] for s in stops]
    for c in range(3):
        out[:, c] = np.interp(ys, pos, [s[1][c] for s in stops])
    arr = np.repeat(out[:, None, :], w, axis=1)
    return Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGB")


# =============================================================== BALL =======
def _rot(ax, ay, az):
    cx, sx = math.cos(ax), math.sin(ax)
    cy, sy = math.cos(ay), math.sin(ay)
    cz, sz = math.cos(az), math.sin(az)
    rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return rz @ ry @ rx


PHI = (1 + 5 ** 0.5) / 2


def _unit(v):
    v = np.array(v, dtype=float)
    return v / np.linalg.norm(v, axis=-1, keepdims=True)


# truncated icosahedron: 12 pentagon centres (icosahedron vertices) and 20
# hexagon centres (dodecahedron vertices)
_PENT = _unit([(0, sy, sz * PHI) for sy in (-1, 1) for sz in (-1, 1)] +
              [(sx, sy * PHI, 0) for sx in (-1, 1) for sy in (-1, 1)] +
              [(sx * PHI, 0, sz) for sx in (-1, 1) for sz in (-1, 1)])
_HEX = _unit([(sx, sy, sz) for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)] +
             [(0, sy / PHI, sz * PHI) for sy in (-1, 1) for sz in (-1, 1)] +
             [(sx / PHI, sy * PHI, 0) for sx in (-1, 1) for sy in (-1, 1)] +
             [(sx * PHI, 0, sz / PHI) for sx in (-1, 1) for sz in (-1, 1)])


def _pattern_panels(p, section_cols):
    """volleyball: 6 sections x 3 strips"""
    n = p.shape[0]
    ap = np.abs(p)
    axis = np.argmax(ap, axis=-1)
    major = np.take_along_axis(ap, axis[..., None], -1)[..., 0]
    b_idx = (axis + 1) % 3
    q = np.take_along_axis(p, b_idx[..., None], -1)[..., 0] / np.maximum(major, 1e-6)
    second = np.sort(ap, axis=-1)[..., 1]
    strip = np.where(q < -1 / 3, 0, np.where(q > 1 / 3, 2, 1))
    col = np.zeros((n, n, 3))
    for a in range(3):
        for s in range(3):
            col[(axis == a) & (strip == s)] = section_cols[a][s]
    seam_w = 0.045
    seam = (np.abs(np.abs(q) - 1 / 3) < seam_w) | ((major - second) < seam_w * 0.9)
    return col, seam


def _pattern_volley(p):
    return _pattern_panels(p, {0: (YELLOW, WHITE, YELLOW), 1: (BLUE, WHITE, BLUE), 2: (YELLOW, BLUE, YELLOW)})


def _pattern_classic(p):
    # the original white Blobby ball, modernised: white panels, soft grey seams
    w2, w3 = (228, 233, 243), (238, 241, 248)
    return _pattern_panels(p, {0: (WHITE, w2, WHITE), 1: (w3, WHITE, w3), 2: (WHITE, w2, WHITE)})


def _pattern_beach(p):
    n = p.shape[0]
    gores = [CORAL, WHITE, BLUE, YELLOW, WHITE, (60, 190, 110)]
    theta = np.arctan2(p[..., 1], p[..., 0])
    t = (theta + np.pi) / (2 * np.pi) * len(gores)
    idx = np.floor(t).astype(int) % len(gores)
    col = np.zeros((n, n, 3))
    for i, c in enumerate(gores):
        col[idx == i] = c
    rad = np.sqrt(p[..., 0] ** 2 + p[..., 1] ** 2)
    f = t - np.floor(t)
    w = 0.05 / np.maximum(rad, 0.15)
    seam = (f < w) | (f > 1 - w)
    cap = np.abs(p[..., 2]) > 0.9
    col[cap] = WHITE
    seam = (seam & ~cap) | (np.abs(np.abs(p[..., 2]) - 0.9) < 0.025)
    return col, seam


def _pattern_soccer(p):
    n = p.shape[0]
    centres = np.vstack([_PENT, _HEX])
    dots = p @ centres.T
    order = np.argsort(dots, axis=-1)
    best = np.take_along_axis(dots, order[..., -1:], -1)[..., 0]
    second = np.take_along_axis(dots, order[..., -2:-1], -1)[..., 0]
    pent = order[..., -1] < len(_PENT)
    col = np.zeros((n, n, 3))
    col[...] = WHITE
    col[pent] = (44, 46, 60)
    seam = (best - second) < 0.018
    return col, seam


def _pattern_basket(p):
    n = p.shape[0]
    col = np.zeros((n, n, 3))
    col[...] = (232, 118, 44)
    w = 0.035
    seam = (np.abs(p[..., 0]) < w) | (np.abs(p[..., 2]) < w) | (np.abs(np.abs(p[..., 1]) - 0.72) < w)
    return col, seam


def _pattern_tennis(p):
    n = p.shape[0]
    col = np.zeros((n, n, 3))
    col[...] = (206, 226, 64)
    f = p[..., 2] - 1.15 * (p[..., 0] ** 2 - p[..., 1] ** 2)
    line = np.abs(f) < 0.13
    col[line] = (248, 248, 236)
    seam = np.abs(np.abs(f) - 0.13) < 0.03
    return col, seam


BALL_PATTERNS = {
    "default": _pattern_volley,   # gfx/ballNN.bmp
    "classic": _pattern_classic,
    "beach": _pattern_beach,
    "soccer": _pattern_soccer,
    "basket": _pattern_basket,
    "tennis": _pattern_tennis,
}


def ball_file(name: str, frame: int) -> str:
    return f"gfx/ball{frame:02d}.bmp" if name == "default" else f"gfx/ball_{name}_{frame:02d}.bmp"


def _pattern_steel(p):
    """heavy ball (ability): brushed steel, a darker band with rivets"""
    n = p.shape[0]
    col = np.zeros((n, n, 3))
    base = np.array((150, 160, 178), dtype=np.float64)
    # faint brushing along the band direction
    col[...] = base * (0.975 + 0.025 * np.sin(p[..., 1] * 14.0))[..., None]
    band = np.abs(p[..., 1]) < 0.16
    col[band] = (104, 112, 130)
    theta = np.arctan2(p[..., 2], p[..., 0])
    rivet = band & (np.abs(((theta / (2 * np.pi) * 8) % 1.0) - 0.5) < 0.09) & (np.abs(p[..., 1]) < 0.08)
    col[rivet] = (205, 212, 226)
    seam = band & (np.abs(np.abs(p[..., 1]) - 0.16) < 0.025)
    return col, seam


HEAVY_BALL_FILE = "gfx/heavyball{:02d}.bmp"   # not a ball_<set>_NN set: not selectable


def render_ball(size: int, spin: float, outline: float = 0.05, ss: int = SS, pattern: str = "default") -> Image.Image:
    """Flat-shaded ball with the given surface pattern, fixed light from top-left."""
    n = size * ss
    r = (n / 2) - 0.5 * ss
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float64)
    u = (xx + 0.5 - n / 2) / r
    v = (yy + 0.5 - n / 2) / r
    rr = u * u + v * v
    inside = rr <= 1.0
    z = np.sqrt(np.clip(1 - rr, 0, 1))
    normal = np.stack([u, -v, z], axis=-1)  # view space, y up

    # object space: tilt so three sections are visible, then spin in-plane
    m = _rot(0, 0, spin) @ _rot(math.radians(-28), math.radians(32), 0)
    p = normal @ m  # == (m^T n) per pixel
    col, seam = (_pattern_steel if pattern == "steel" else BALL_PATTERNS[pattern])(p)
    col[seam] = col[seam] * 0.55 + np.array(INK) * 0.45

    # cel shading
    light = np.array([-0.55, 0.62, 0.56])
    light /= np.linalg.norm(light)
    d = normal @ light
    shade = np.where(d < 0.18, 0.80, 1.0)
    col *= shade[..., None]
    hl = (d > 0.93) & ~seam
    col[hl] = col[hl] * 0.55 + np.array(WHITE) * 0.45

    # outline ring
    ring = rr > (1 - outline) ** 2
    col[ring] = INK
    col[~inside] = 0
    img = Image.fromarray(col.clip(0, 255).astype(np.uint8), "RGB")
    return downsample(img, (size, size))


def make_balls(out: Path):
    for name in BALL_PATTERNS:
        for i in range(16):
            img = render_ball(128, -i * 2 * math.pi / 16, pattern=name)
            save_bmp(img, out / ball_file(name, i + 1))


# =============================================================== BLOB =======
def make_blobs(out: Path):
    """Greyscale blob frames; the engine multiplies them by the team colour."""
    for i in range(1, 6):
        body, _ = shade_blob(i, 8)
        w, h = body.width // 8, body.height // 8
        small = downsample(body.convert("RGB"), (w, h))
        save_bmp(small, out / "gfx" / f"blobbym{i}.bmp", mode="P")


def shade_blob(i: int, k: int, smooth: float = 0.6, eyes: bool = False):
    """Re-shade an original silhouette at k x resolution: flat body, crescent
    shadow, rim, highlight and optionally a pair of eyes (the in-game sprite has
    none: faces are separate, customisable parts, see blobparts.py).
    Returns (L image, mask)."""
    src = Image.open(MASK_DIR / f"blobbym{i}.bmp").convert("L")
    w, h = src.size
    mask = src.point(lambda x: 255 if x > 8 else 0)
    big = mask.resize((w * k, h * k), Image.BILINEAR).filter(ImageFilter.GaussianBlur(k * smooth))
    big = big.point(lambda x: 255 if x > 127 else 0)
    W, H = big.size
    bbox = big.getbbox()
    bx0, by0, bx1, by1 = bbox
    bw, bh = bx1 - bx0, by1 - by0

    body = Image.new("L", (W, H), 0)
    body.paste(232, mask=big)
    # crescent shadow: part of the body not covered by an up-left shifted copy
    shifted = ImageChops.offset(big, -int(bw * 0.10), -int(bh * 0.08))
    crescent = ImageChops.subtract(big, shifted)
    body.paste(186, mask=crescent)
    # highlight blob top-left
    hl = Image.new("L", (W, H), 0)
    hd = ImageDraw.Draw(hl)
    hx, hy = bx0 + bw * 0.22, by0 + bh * 0.16
    hd.ellipse([hx, hy, hx + bw * 0.20, hy + bh * 0.16], fill=255)
    hd.ellipse([hx + bw * 0.24, hy - bh * 0.01, hx + bw * 0.31, hy + bh * 0.05], fill=255)
    hl = ImageChops.multiply(hl, big)
    body.paste(255, mask=hl)
    # eyes (launcher icon only)
    ed = ImageDraw.Draw(body)
    ex = bx0 + bw * 0.5
    ey = by0 + bh * 0.36
    ew, eh = bw * 0.085, bh * 0.15
    gap = bw * 0.12
    for sx in ((-1, 1) if eyes else ()):
        cx = ex + sx * gap
        ed.ellipse([cx - ew, ey - eh, cx + ew, ey + eh], fill=34)
        ed.ellipse([cx - ew * 0.15, ey - eh * 0.72, cx + ew * 0.55, ey - eh * 0.12], fill=250)
    # rim
    eroded = big.filter(ImageFilter.MinFilter(2 * int(k * 1.1) + 1))
    rim = ImageChops.subtract(big, eroded)
    body.paste(92, mask=rim)
    body = ImageChops.multiply(body, big)
    return body, big


# ============================================================ SHADOWS =======
# Bounding boxes of the original blob shadow frames (the engine skews/places
# them itself); we keep the footprint and draw a clean flat ellipse.
SHADOW_BOXES = [(19, 6, 86, 28), (17, 7, 88, 28), (16, 8, 89, 28), (15, 9, 90, 28), (14, 10, 91, 28)]
SHADOW_COL = (51, 51, 51)  # the engine renders shadows semi-transparent


def make_shadows(out: Path):
    def ellipse_sprite(w, h, box):
        img = Image.new("RGB", (w * SS, h * SS), (0, 0, 0))
        ImageDraw.Draw(img).ellipse([v * SS for v in box], fill=SHADOW_COL)
        return downsample(img, (w, h))

    for i, box in enumerate(SHADOW_BOXES, start=1):
        save_bmp(ellipse_sprite(128, 32, box), out / "gfx" / f"sch1{i}.bmp")
    save_bmp(ellipse_sprite(69, 17, (1, 1, 68, 16)), out / "gfx" / "schball.bmp")


# =============================================================== FONT =======
FONT_CHARS = {i: str(i) for i in range(10)}
FONT_CHARS.update({10 + i: chr(ord("A") + i) for i in range(26)})
FONT_CHARS.update({
    36: ".", 37: "!", 38: "(", 39: ")", 40: "ß", 41: "Ä", 42: "Ö", 43: "Ü",
    44: "'", 45: ":", 46: ";", 47: "?", 48: ",", 49: "/", 50: "_",
    51: " ", 52: "-", 53: "%", 54: "+", 55: "Ì", 56: "¿",
})
# see RenderManager::getNextFontIndex; 57 (eye) and 58 (lock) are UI icons


def _glyph_canvas():
    n = 24 * SS
    return Image.new("RGB", (n, n), (0, 0, 0)), n


def _render_char(ch: str) -> Image.Image:
    img, n = _glyph_canvas()
    if ch == " ":
        return downsample(img, (24, 24))
    stroke = int(1.6 * SS)
    f = font(int(22 * SS), weight=650)
    d = ImageDraw.Draw(img)
    # fixed baseline: cap height of "H" sits between y=3 and y=20
    cap_top, cap_bot = f.getbbox("H")[1], f.getbbox("H")[3]
    scale_y = (17 * SS) / (cap_bot - cap_top)
    # render big then scale to keep the baseline consistent
    tmp = Image.new("RGB", (n * 3, n * 3), (0, 0, 0))
    td = ImageDraw.Draw(tmp)
    ox, oy = n, n
    td.text((ox, oy), ch, font=f, fill=YELLOW, stroke_width=int(stroke / scale_y), stroke_fill=INK)
    bb = tmp.getbbox()
    if not bb:
        return downsample(img, (24, 24))
    # vertical placement: map the glyph's own baseline onto the cell baseline
    baseline_cell = 20 * SS + stroke  # bottom of a capital incl. its outline
    k = scale_y
    top = baseline_cell - (oy + cap_bot - bb[1]) * k
    if top < 0:  # tall glyphs (umlauts): shrink, keep the baseline
        k = baseline_cell / ((oy + cap_bot) - bb[1])
        top = 0
    gw = (bb[2] - bb[0]) * k
    kx = k * min(1.0, (23 * SS) / max(gw, 1))
    crop = tmp.crop((bb[0], bb[1], bb[2], bb[3]))
    cw, chh = max(1, int(crop.width * kx)), max(1, int(crop.height * k))
    crop = crop.resize((cw, chh), Image.LANCZOS)
    x = (n - cw) // 2
    y = max(0, min(n - chh, int(round(top))))
    img.paste(crop, (x, y))
    return downsample(img, (24, 24))


def _icon(draw_fn) -> Image.Image:
    img, n = _glyph_canvas()
    d = ImageDraw.Draw(img)
    s = SS
    draw_fn(d, s)
    return downsample(img, (24, 24))


def _pencil(d, s):
    # body along the diagonal from tip (4,20) to the end (20,4), half width 3.6
    ux, uy = 1 / math.sqrt(2), -1 / math.sqrt(2)
    nx, ny = -uy, ux
    hw = 3.6

    def pt(t, w):
        return ((4 + ux * t + nx * w) * s, (20 + uy * t + ny * w) * s)

    L = 21.5
    body = [pt(0, 0), pt(6, hw), pt(L, hw), pt(L, -hw), pt(6, -hw)]
    d.polygon(body, fill=YELLOW, outline=INK, width=int(1.5 * s))
    d.polygon([pt(6, hw), pt(6, -hw), pt(0, 0)], fill=WHITE_DK, outline=INK, width=int(1.5 * s))
    d.polygon([pt(0, 0), pt(2.4, 1.4), pt(2.4, -1.4)], fill=INK)
    d.line([pt(L - 4.5, hw), pt(L - 4.5, -hw)], fill=INK, width=int(1.5 * s))
    d.polygon([pt(L - 4.5, hw - 0.8), pt(L - 0.8, hw - 0.8), pt(L - 0.8, -hw + 0.8), pt(L - 4.5, -hw + 0.8)], fill=CORAL)


def _info(d, s):
    d.ellipse([3 * s, 3 * s, 21 * s, 21 * s], fill=YELLOW, outline=INK, width=int(1.6 * s))
    d.rounded_rectangle([10.6 * s, 10 * s, 13.4 * s, 17.5 * s], radius=1.4 * s, fill=INK)
    d.ellipse([10.5 * s, 5.8 * s, 13.5 * s, 8.8 * s], fill=INK)


def _eye(d, s):
    d.chord([2 * s, 5 * s, 22 * s, 21 * s], 180, 360, fill=YELLOW, outline=INK, width=int(1.5 * s))
    d.chord([2 * s, 3 * s, 22 * s, 19 * s], 0, 180, fill=YELLOW, outline=INK, width=int(1.5 * s))
    d.ellipse([8 * s, 8 * s, 16 * s, 16 * s], fill=INK)
    d.ellipse([10 * s, 9.5 * s, 12.5 * s, 12 * s], fill=WHITE)


def _lock(d, s):
    d.arc([7 * s, 2.5 * s, 17 * s, 14 * s], 180, 360, fill=INK, width=int(3.2 * s))
    d.line([(7.8 * s, 8 * s), (7.8 * s, 11 * s)], fill=INK, width=int(3.2 * s))
    d.line([(16.2 * s, 8 * s), (16.2 * s, 11 * s)], fill=INK, width=int(3.2 * s))
    d.rounded_rectangle([4 * s, 10 * s, 20 * s, 22 * s], radius=3 * s, fill=YELLOW, outline=INK, width=int(1.5 * s))
    d.ellipse([10.5 * s, 13.5 * s, 13.5 * s, 16.5 * s], fill=INK)
    d.rectangle([11.3 * s, 15 * s, 12.7 * s, 19 * s], fill=INK)


def make_font(out: Path):
    for idx, ch in FONT_CHARS.items():
        save_bmp(_render_char(ch), out / "gfx" / f"font{idx:02d}.bmp")
    for idx, fn in {57: _eye, 58: _lock}.items():
        save_bmp(_icon(fn), out / "gfx" / f"font{idx:02d}.bmp")


# ================================================================= UI =======
def _arrow(direction: str) -> Image.Image:
    def fn(d, s):
        pts = [(4, 12), (12, 4), (12, 9), (20, 9), (20, 15), (12, 15), (12, 20)]  # pointing left
        d.polygon([(x * s, y * s) for x, y in pts], fill=YELLOW, outline=INK, width=int(1.6 * s))
    img = _icon(fn)
    return {"links": img, "rechts": img.transpose(Image.FLIP_LEFT_RIGHT),
            "oben": img.transpose(Image.ROTATE_270), "unten": img.transpose(Image.ROTATE_90)}[direction]


def make_ui(out: Path):
    g = out / "gfx"
    for dname in ("links", "rechts", "oben", "unten"):
        save_bmp(_arrow(dname), g / f"pfeil_{dname}.bmp", mode="P")

    def tri(d, s, x0, col=YELLOW):
        d.polygon([(x0 * s, 5 * s), ((x0 + 10) * s, 12 * s), (x0 * s, 19 * s)], fill=col, outline=INK, width=int(1.5 * s))

    def play(d, s): tri(d, s, 7)
    def fast(d, s): tri(d, s, 3, CORAL); tri(d, s, 11, CORAL)
    def slow(d, s):
        for x0 in (21, 13):
            d.polygon([(x0 * s, 5 * s), ((x0 - 10) * s, 12 * s), (x0 * s, 19 * s)], fill=BLUE, outline=INK, width=int(1.5 * s))
    def pause(d, s):
        for x0 in (6, 13):
            d.rounded_rectangle([x0 * s, 5 * s, (x0 + 5) * s, 19 * s], radius=1.5 * s, fill=YELLOW, outline=INK, width=int(1.5 * s))

    for name, fn in {"play": play, "fast": fast, "slow": slow, "pause": pause}.items():
        save_bmp(_icon(fn), g / f"btn_{name}.bmp")

    # scrollbar knob 22x24
    img = Image.new("RGB", (22 * SS, 24 * SS), (0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([2 * SS, 2 * SS, 20 * SS, 22 * SS], radius=6 * SS, fill=YELLOW, outline=INK, width=int(1.8 * SS))
    for y in (9, 12, 15):
        d.line([(7 * SS, y * SS), (15 * SS, y * SS)], fill=YELLOW_DK, width=int(1.4 * SS))
    save_bmp(downsample(img, (22, 24)), g / "scrollbar.bmp")


# ============================================================ TROPHY ========
def make_trophy(out: Path):
    W, H, s = 184, 360, SS
    img = Image.new("RGB", (W * s, H * s), (0, 0, 0))
    d = ImageDraw.Draw(img)
    S = lambda *v: [x * s for x in v]
    ow = int(4 * s)
    # plinth
    d.rounded_rectangle(S(22, 300, 162, 352), radius=10 * s, fill=INK_SOFT, outline=INK, width=ow)
    d.rounded_rectangle(S(44, 316, 140, 338), radius=4 * s, fill=YELLOW, outline=INK, width=int(2.5 * s))
    d.rounded_rectangle(S(40, 282, 144, 304), radius=6 * s, fill=YELLOW_DK, outline=INK, width=ow)
    # stem
    d.polygon(S(76, 284, 108, 284, 100, 222, 84, 222), fill=YELLOW, outline=INK, width=ow)
    d.ellipse(S(70, 206, 114, 232), fill=YELLOW_DK, outline=INK, width=ow)
    # handles
    for flip in (False, True):
        box = S(10, 118, 66, 186) if not flip else S(118, 118, 174, 186)
        d.arc(box, 90 if not flip else 270, 270 if not flip else 90, fill=INK, width=int(15 * s))
        d.arc(box, 90 if not flip else 270, 270 if not flip else 90, fill=YELLOW_DK, width=int(8 * s))
    # cup
    cup = S(34, 112, 150, 112, 140, 170, 118, 202, 92, 212, 66, 202, 44, 170)
    d.polygon(cup, fill=YELLOW, outline=INK, width=ow)
    d.polygon(S(52, 118, 70, 118, 66, 172, 80, 200, 66, 196, 52, 168), fill=YELLOW_LT)
    d.polygon(S(124, 118, 144, 118, 136, 166, 118, 196, 104, 206, 120, 176), fill=YELLOW_DK)
    d.line(S(34, 112, 150, 112), fill=INK, width=ow)
    d.rounded_rectangle(S(28, 104, 156, 120), radius=6 * s, fill=YELLOW_DK, outline=INK, width=ow)
    # star
    cx, cy, R = 92 * s, 156 * s, 17 * s
    star = []
    for k in range(10):
        a = -math.pi / 2 + k * math.pi / 5
        rr = R if k % 2 == 0 else R * 0.45
        star.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    d.polygon(star, fill=WHITE, outline=INK, width=int(2.5 * s))
    img = downsample(img, (W, H))
    ball = render_ball(92, 0.5, outline=0.05)
    img.paste(ball, (46, 12), mask=ball.convert("L").point(lambda x: 255 if x else 0))
    save_bmp(img, out / "gfx" / "pokal.bmp")


# ============================================================= TITLE ========
def _outlined_text(img, xy, text, f, fill, stroke, shadow=(0, 0)):
    d = ImageDraw.Draw(img)
    x, y = xy
    if shadow != (0, 0):
        d.text((x + shadow[0], y + shadow[1]), text, font=f, fill=INK, stroke_width=stroke, stroke_fill=INK)
    d.text((x, y), text, font=f, fill=fill, stroke_width=stroke, stroke_fill=INK)


def _word(text, size, fill, ball_letter=None):
    """Render an outlined word at SS scale; returns (image, ball_box) where
    ball_box is the box of `ball_letter` (index) in image coordinates."""
    s = SS
    f = font(size * s, weight=700)
    st = 7 * s
    shadow = 7 * s
    pad = st + 2 * s
    b = f.getbbox(text, stroke_width=st)
    w, h = b[2] - b[0] + 2 * pad, b[3] - b[1] + 2 * pad + shadow
    img = Image.new("RGB", (w, h), (0, 0, 0))
    org = (pad - b[0], pad - b[1])
    _outlined_text(img, org, text, f, fill, st, (0, shadow))
    box = None
    if ball_letter is not None:
        x0 = org[0] + f.getlength(text[:ball_letter])
        x1 = org[0] + f.getlength(text[:ball_letter + 1])
        lb = f.getbbox(text[ball_letter])
        box = (x0, org[1] + lb[1], x1, org[1] + lb[3])
    return img, box


def make_title(out: Path):
    W, H, s = 426, 246, SS
    canvas = Image.new("RGB", (W * s, H * s), (0, 0, 0))

    top, _ = _word("BLOBBY", 78, YELLOW)
    bot, obox = _word("VOLLEY", 76, WHITE, ball_letter=1)

    badge_d = 66 * s
    gap = 6 * s
    row1_w = top.width + gap + badge_d
    x1 = (W * s - row1_w) // 2
    x2 = (W * s - bot.width) // 2
    y2 = min(H * s - bot.height, 6 * s + top.height - 6 * s)
    shift = (H * s - (y2 + bot.height)) // 2  # centre both rows vertically
    canvas.paste(top, (x1, 6 * s + shift))
    y2 += shift
    canvas.paste(bot, (x2, y2))

    # "3" badge after BLOBBY
    bx, by = x1 + top.width + gap, 6 * s + shift + (top.height - badge_d) // 2 - 6 * s
    bd = ImageDraw.Draw(canvas)
    bd.ellipse([bx, by + 7 * s, bx + badge_d, by + badge_d + 7 * s], fill=INK)
    bd.ellipse([bx, by, bx + badge_d, by + badge_d], fill=CORAL, outline=INK, width=int(6 * s))
    f3 = font(50 * s, weight=700)
    tb = f3.getbbox("3")
    bd.text((bx + badge_d / 2 - (tb[0] + tb[2]) / 2, by + badge_d / 2 - (tb[1] + tb[3]) / 2), "3", font=f3, fill=WHITE)

    img = downsample(canvas, (W, H))
    # ball replaces the O of VOLLEY
    cx = (x2 + (obox[0] + obox[2]) / 2) / s
    cy = (y2 + (obox[1] + obox[3]) / 2) / s
    d = int((obox[3] - obox[1]) / s) + 16
    ball = render_ball(d, 0.3, outline=0.1)
    m = ball.convert("L").point(lambda x: 255 if x else 0)
    img.paste(ball, (int(cx - d / 2), int(cy - d / 2)), mask=m)
    save_bmp(img, out / "gfx" / "titel.bmp")


# ======================================================== BACKGROUNDS =======
BW, BH, BS = 1400, 600, 2  # backgrounds are drawn at 2x then reduced
# Scenes are written in the 800x600 game frame; the background is wider so it
# fills wide screens: frame x 0..800 sits at canvas x OX..OX+800.
OX = (BW - 800) // 2
L, R = -OX, 800 + OX  # left/right edge of the canvas in frame coordinates


class _OffsetDraw:
    """ImageDraw proxy that shifts every x by OX (already in canvas pixels)."""

    def __init__(self, img):
        self._d = ImageDraw.Draw(img)

    @staticmethod
    def _shift(xy):
        dx = OX * BS
        if xy and isinstance(xy[0], (tuple, list)):
            return [(x + dx, y) for x, y in xy]
        out = list(xy)
        for i in range(0, len(out), 2):
            out[i] += dx
        return out

    def __getattr__(self, name):
        fn = getattr(self._d, name)

        def call(xy, *a, **k):
            return fn(self._shift(xy), *a, **k)
        return call


class Scene:
    def __init__(self, sky):
        self.img = vgradient(BW * BS, BH * BS, sky).convert("RGBA")
        self.rng = random.Random(7)

    @staticmethod
    def D(img):
        """drawing context in frame coordinates (x shifted into the canvas)"""
        return _OffsetDraw(img)

    # coordinates are given in 800x600 space
    def P(self, pts):
        return [(x * BS, y * BS) for x, y in pts]

    def layer(self):
        return Image.new("RGBA", self.img.size, (0, 0, 0, 0))

    def put(self, layer):
        self.img = Image.alpha_composite(self.img, layer)

    def poly(self, pts, fill):
        l = self.layer()
        self.D(l).polygon(self.P(pts), fill=fill)
        self.put(l)

    def ellipse(self, box, fill, outline=None, width=0):
        l = self.layer()
        self.D(l).ellipse([v * BS for v in box], fill=fill, outline=outline, width=width * BS)
        self.put(l)

    def rect(self, box, fill, radius=0):
        l = self.layer()
        self.D(l).rounded_rectangle([v * BS for v in box], radius=radius * BS, fill=fill)
        self.put(l)

    def band(self, y0, y1, stops):
        g = vgradient(BW * BS, int((y1 - y0) * BS), stops).convert("RGBA")
        self.img.paste(g, (0, int(y0 * BS)))

    def ridge(self, base, waves, fill, x0=L - 10, x1=R + 10, bottom=600, seed=0):
        pts = []
        for x in np.linspace(x0, x1, 220):
            y = base + sum(a * math.sin(x * f + p + seed) for a, f, p in waves)
            pts.append((x, y))
        pts += [(x1, bottom), (x0, bottom)]
        self.poly(pts, fill)

    def cloud(self, x, y, w, col=(255, 255, 255, 235), shade=(225, 235, 248, 235)):
        h = w * 0.42
        blobs = [(0.0, 0.55, 0.42), (0.22, 0.25, 0.5), (0.52, 0.12, 0.56), (0.78, 0.4, 0.4)]
        l = self.layer()
        d = self.D(l)
        for bx, by, br in blobs:
            r = br * w * 0.5
            cx, cy = x + bx * w + r * 0.6, y + by * h + r * 0.4
            d.ellipse([(cx - r) * BS, (cy - r) * BS, (cx + r) * BS, (cy + r) * BS], fill=col)
        d.rounded_rectangle([x * BS, (y + h * 0.55) * BS, (x + w * 1.05) * BS, (y + h) * BS], radius=h * 0.45 * BS, fill=col)
        # flat underside shade
        sh = self.layer()
        sd = self.D(sh)
        sd.rounded_rectangle([x * BS, (y + h * 0.78) * BS, (x + w * 1.05) * BS, (y + h) * BS], radius=h * 0.22 * BS, fill=shade)
        sh = Image.composite(sh, Image.new("RGBA", sh.size, (0, 0, 0, 0)), l.split()[3])
        self.put(l)
        self.put(sh)

    def stars(self, n, y_max, col=(255, 255, 255)):
        l = self.layer()
        d = self.D(l)
        for _ in range(n):
            x, y = self.rng.uniform(L, R), self.rng.uniform(0, y_max)
            r = self.rng.choice([0.8, 1.0, 1.2, 1.8])
            a = self.rng.randint(120, 255)
            d.ellipse([(x - r) * BS, (y - r) * BS, (x + r) * BS, (y + r) * BS], fill=col + (a,))
        self.put(l)

    def palm(self, x, y, h, lean, trunk=(120, 84, 60, 255), leaf=(46, 160, 110, 255), leaf_dk=(30, 124, 92, 255)):
        l = self.layer()
        d = self.D(l)
        top = (x + lean, y - h)
        segs = 14
        for i in range(segs):
            t0, t1 = i / segs, (i + 1) / segs
            p0 = (x + lean * t0 ** 1.6, y - h * t0)
            p1 = (x + lean * t1 ** 1.6, y - h * t1)
            wdt = 13 - 6 * t0
            d.line([(p0[0] * BS, p0[1] * BS), (p1[0] * BS, p1[1] * BS)], fill=trunk, width=int(wdt * BS))
            if i % 2 == 0:
                d.line([((p0[0] - wdt / 2) * BS, p0[1] * BS), ((p0[0] + wdt / 2) * BS, p0[1] * BS)], fill=(96, 66, 48, 255), width=BS * 2)
        for k, ang in enumerate([-160, -125, -90, -55, -20, 15, -200]):
            a = math.radians(ang)
            L = h * (0.52 if k != 2 else 0.4)
            pts = []
            for side in (1, -1):
                for j in range(9) if side == 1 else range(8, -1, -1):
                    t = j / 8
                    droop = 0.55 * L * t * t
                    px = top[0] + math.cos(a) * L * t
                    py = top[1] + math.sin(a) * L * t + droop
                    wv = math.sin(math.pi * t) * L * 0.13 * side
                    nx, ny = -math.sin(a), math.cos(a)
                    pts.append(((px + nx * wv) * BS, (py + ny * wv) * BS))
            d.polygon(pts, fill=leaf if k % 2 == 0 else leaf_dk)
        self.put(l)

    def pine(self, x, y, h, col, snow=None):
        l = self.layer()
        d = self.D(l)
        d.rectangle([(x - 3) * BS, (y - h * 0.15) * BS, (x + 3) * BS, y * BS], fill=(90, 70, 60, 255))
        for i in range(3):
            t = i / 3
            w = h * (0.42 - 0.1 * i)
            yb = y - h * 0.12 - h * 0.26 * i
            yt = yb - h * 0.45
            d.polygon([((x - w) * BS, yb * BS), ((x + w) * BS, yb * BS), (x * BS, yt * BS)], fill=col)
            if snow:
                d.polygon([((x - w * 0.35) * BS, (yt + h * 0.16) * BS), ((x + w * 0.35) * BS, (yt + h * 0.16) * BS), (x * BS, yt * BS)], fill=snow)
        self.put(l)

    # The pixel theme draws its own grid-aligned pole: it sets this to False and
    # reads the colours back from `pole_style`.
    DRAW_POLE = True

    def pole(self, col, col_dk, stripe=None, shadow=(0, 0, 0, 60), shadow_len=(120, -150)):
        self.pole_style = dict(col=col, col_dk=col_dk, stripe=stripe, shadow=shadow)
        if not Scene.DRAW_POLE:
            return
        # cast shadow on the floor (to the right, receding)
        dx, dy = shadow_len
        self.poly([(394, 600), (407, 600), (407 + dx + 10, 600 + dy), (400 + dx, 600 + dy)], shadow)
        l = self.layer()
        d = self.D(l)
        d.rounded_rectangle([392 * BS, 276 * BS, 408 * BS, 606 * BS], radius=8 * BS, fill=INK + (255,))
        d.rounded_rectangle([394 * BS, 278 * BS, 406 * BS, 606 * BS], radius=6 * BS, fill=col)
        d.rectangle([402 * BS, 284 * BS, 406 * BS, 606 * BS], fill=col_dk)
        if stripe:
            for y in range(300, 600, 44):
                d.rectangle([394 * BS, y * BS, 406 * BS, (y + 18) * BS], fill=stripe)
                d.rectangle([402 * BS, y * BS, 406 * BS, (y + 18) * BS], fill=mix(stripe[:3], INK, 0.18) + (255,))
        d.rounded_rectangle([396 * BS, 282 * BS, 399 * BS, 600 * BS], radius=2 * BS, fill=(255, 255, 255, 110))
        self.put(l)

    def save(self, path: Path):
        img = self.img.convert("RGB").resize((BW, BH), Image.LANCZOS)
        save_bmp(img, path)


def bg_beach_day():
    s = Scene([(0, (64, 156, 232)), (0.55, (150, 214, 248)), (1, (150, 214, 248))])
    s.ellipse([610, 50, 700, 140], (255, 236, 150, 255))
    s.ellipse([590, 30, 720, 160], (255, 236, 150, 60))
    for x, y, w in [(-260, 100, 140), (60, 70, 150), (300, 40, 110), (470, 120, 170), (700, 180, 90), (930, 60, 160)]:
        s.cloud(x, y, w)
    s.ridge(318, [(14, 0.012, 0.4), (6, 0.04, 1.0)], (96, 170, 160, 255), x0=520, x1=820)
    s.band(330, 440, [(0, (36, 150, 196)), (1, (70, 196, 214))])
    for y, x0, x1 in [(350, 80, 210), (372, 520, 700), (395, 230, 330), (414, 600, 760)]:
        s.rect([x0, y, x1, y + 3], (255, 255, 255, 110), radius=2)
    s.ridge(436, [(3, 0.05, 0.0), (2, 0.11, 1.0)], (240, 248, 250, 255))
    s.ridge(442, [(3, 0.05, 0.3), (2, 0.11, 1.4)], (245, 218, 160, 255))
    s.ridge(520, [(4, 0.02, 0.3)], (238, 206, 146, 255))
    s.palm(-190, 480, 210, 50)
    s.palm(40, 470, 230, 70)
    s.palm(762, 460, 190, -60)
    s.palm(990, 476, 240, -70)
    s.pole((255, 255, 255, 255), WHITE_DK + (255,), stripe=CORAL + (255,), shadow=(150, 110, 70, 70))
    return s


def bg_beach_sunset():
    s = Scene([(0, (70, 52, 120)), (0.32, (214, 96, 120)), (0.58, (255, 168, 110)), (1, (255, 168, 110))])
    s.ellipse([330, 200, 470, 340], (255, 220, 140, 255))
    s.ellipse([300, 170, 500, 370], (255, 220, 140, 50))
    for x, y, w in [(-270, 130, 150), (40, 90, 170), (560, 60, 150), (640, 170, 110), (950, 100, 140)]:
        s.cloud(x, y, w, col=(255, 190, 170, 220), shade=(226, 140, 150, 220))
    s.band(330, 440, [(0, (120, 72, 132)), (1, (86, 60, 120))])
    for y, x0, x1 in [(338, 360, 440), (352, 340, 460), (370, 350, 450), (392, 365, 435), (415, 380, 420)]:
        s.rect([x0, y, x1, y + 4], (255, 210, 140, 170), radius=2)
    s.ridge(442, [(3, 0.05, 0.3), (2, 0.11, 1.4)], (176, 112, 112, 255))
    s.ridge(520, [(4, 0.02, 0.3)], (156, 96, 108, 255))
    s.palm(36, 480, 250, 80, trunk=(70, 40, 70, 255), leaf=(60, 34, 70, 255), leaf_dk=(48, 28, 60, 255))
    s.palm(1010, 486, 220, -60, trunk=(70, 40, 70, 255), leaf=(60, 34, 70, 255), leaf_dk=(48, 28, 60, 255))
    s.pole(YELLOW + (255,), YELLOW_DK + (255,), shadow=(60, 30, 60, 70))
    return s


def bg_gym():
    s = Scene([(0, (44, 62, 110)), (1, (60, 84, 140))])
    # wall panels
    for x in range(L, R, 100):
        s.rect([x + 4, 40, x + 96, 300], (70, 96, 156, 255), radius=6)
    # banner
    s.rect([L, 300, R, 360], CORAL + (255,))
    s.rect([L, 352, R, 360], CORAL_DK + (255,))
    for x in range(L + 30, R, 160):
        s.ellipse([x, 312, x + 36, 348], (255, 255, 255, 200))
    # bleacher shadow strip
    s.rect([L, 360, R, 440], (36, 50, 92, 255))
    # lights
    for x in (120, 400, 680):
        s.rect([x - 40, 0, x + 40, 14], (230, 236, 255, 255), radius=4)
        s.poly([(x - 40, 14), (x + 40, 14), (x + 140, 300), (x - 140, 300)], (255, 255, 255, 18))
    # wooden floor with planks
    s.band(440, 600, [(0, (226, 170, 104)), (1, (240, 188, 120))])
    for y in range(452, 600, 18):
        s.rect([L, y, R, y + 2], (206, 150, 90, 255))
    for i, y in enumerate(range(440, 600, 18)):
        off = (i * 137) % 200
        for x in range(L + off, R, 200):
            s.rect([x, y, x + 2, y + 18], (206, 150, 90, 255))
    s.rect([L, 446, R, 452], (255, 255, 255, 230))
    s.rect([60, 452, 66, 600], (255, 255, 255, 200))
    s.rect([734, 452, 740, 600], (255, 255, 255, 200))
    s.ellipse([330, 520, 470, 600], None, outline=(255, 255, 255, 200), width=5)
    s.pole(BLUE + (255,), BLUE_DK + (255,), stripe=(255, 255, 255, 255), shadow=(120, 80, 50, 70))
    return s


def bg_city_night():
    s = Scene([(0, (16, 20, 48)), (0.6, (52, 46, 104)), (1, (52, 46, 104))])
    s.stars(160, 260)
    s.ellipse([90, 60, 160, 130], (250, 240, 210, 255))
    s.ellipse([110, 54, 176, 120], (16, 20, 48, 0))
    rng = random.Random(3)
    for layer, (col, win, base) in enumerate([((44, 44, 92, 255), (120, 110, 180, 255), 330),
                                              ((30, 30, 70, 255), (255, 204, 110, 255), 360)]):
        x = L - 20
        while x < R + 20:
            w = rng.randint(50, 110)
            h = rng.randint(80, 220) - layer * 30
            top = base - h
            s.rect([x, top, x + w, 450], col)
            for wy in range(int(top) + 12, 430, 22):
                for wx in range(x + 8, x + w - 10, 16):
                    if rng.random() < (0.25 if layer == 0 else 0.35):
                        s.rect([wx, wy, wx + 8, wy + 10], win)
            x += w + rng.randint(4, 16)
    # rooftop floor
    s.band(440, 600, [(0, (86, 92, 120)), (1, (104, 110, 140))])
    s.rect([L, 440, R, 448], (130, 136, 168, 255))
    for x in range(L - 200, R + 200, 80):
        s.poly([(x, 448), (x + 3, 448), (x + 3 + (x - 400) * 0.6, 600), ((x - 400) * 0.6 + x, 600)], (90, 96, 126, 255))
    s.rect([L, 498, R, 503], (255, 214, 120, 200))
    s.pole(CORAL + (255,), CORAL_DK + (255,), shadow=(20, 20, 50, 80))
    return s


def bg_snow():
    s = Scene([(0, (120, 170, 226)), (0.7, (206, 228, 246)), (1, (206, 228, 246))])
    s.ridge(250, [(70, 0.008, 0.2), (30, 0.023, 1.2)], (164, 186, 222, 255))
    s.ridge(300, [(50, 0.011, 2.1), (20, 0.031, 0.4)], (128, 156, 204, 255))
    # snow caps
    s.ridge(318, [(46, 0.011, 2.1), (18, 0.031, 0.4)], (128, 156, 204, 255))
    s.ridge(370, [(16, 0.015, 0.8), (6, 0.05, 0.2)], (232, 240, 250, 255))
    for x in [-270, -220, -150, -90, 30, 70, 120, 640, 690, 740, 780, 880, 940, 1000, 1070]:
        h = 90 + (x * 37) % 50
        s.pine(x, 446, h, (40, 104, 110, 255), snow=(240, 246, 252, 255))
    s.ridge(440, [(4, 0.02, 0.3)], (244, 248, 254, 255))
    s.ridge(520, [(5, 0.013, 1.1)], (226, 236, 250, 255))
    rng = random.Random(9)
    l = s.layer()
    d = s.D(l)
    for _ in range(240):
        x, y, r = rng.uniform(L, R), rng.uniform(0, 600), rng.uniform(1, 2.6)
        d.ellipse([(x - r) * BS, (y - r) * BS, (x + r) * BS, (y + r) * BS], fill=(255, 255, 255, 180))
    s.put(l)
    s.pole(BLUE + (255,), BLUE_DK + (255,), stripe=(255, 255, 255, 255), shadow=(100, 130, 180, 60))
    return s


def bg_desert():
    s = Scene([(0, (255, 170, 104)), (0.6, (255, 222, 160)), (1, (255, 222, 160))])
    s.ellipse([500, 110, 640, 250], (255, 246, 210, 255))
    # mesas
    s.poly([(40, 300), (70, 250), (210, 250), (240, 300), (260, 380), (20, 380)], (214, 112, 86, 255))
    s.poly([(560, 330), (580, 280), (690, 280), (705, 330), (720, 390), (540, 390)], (214, 112, 86, 255))
    s.poly([(70, 250), (210, 250), (214, 262), (66, 262)], (236, 140, 102, 255))
    s.ridge(370, [(12, 0.012, 0.5), (5, 0.04, 1.0)], (232, 150, 100, 255))
    s.ridge(420, [(16, 0.008, 2.0), (6, 0.03, 0.4)], (244, 184, 116, 255))
    s.ridge(448, [(4, 0.02, 0.3)], (250, 208, 140, 255))
    s.ridge(530, [(6, 0.01, 1.5)], (244, 196, 128, 255))

    def cactus(x, y, h):
        c, cd = (64, 150, 110, 255), (46, 120, 92, 255)
        s.rect([x - 9, y - h, x + 9, y], c, radius=9)
        s.rect([x + 2, y - h + 4, x + 9, y], cd, radius=4)
        s.rect([x - 34, y - h * 0.62, x - 20, y - h * 0.3], c, radius=7)
        s.rect([x - 34, y - h * 0.38, x, y - h * 0.26], c, radius=6)
        s.rect([x + 20, y - h * 0.8, x + 34, y - h * 0.48], c, radius=7)
        s.rect([x, y - h * 0.58, x + 34, y - h * 0.46], c, radius=6)

    cactus(-170, 466, 100)
    cactus(80, 470, 120)
    cactus(730, 456, 90)
    cactus(980, 470, 115)
    s.pole(CORAL + (255,), CORAL_DK + (255,), stripe=(255, 255, 255, 255), shadow=(180, 110, 70, 70))
    return s


def bg_jungle():
    s = Scene([(0, (120, 210, 200)), (0.6, (200, 240, 210)), (1, (200, 240, 210))])
    s.ridge(230, [(40, 0.01, 0.5), (16, 0.03, 1.0)], (130, 200, 170, 255))
    # waterfall
    s.poly([(560, 150), (640, 150), (650, 380), (550, 380)], (110, 200, 230, 255))
    for x in range(566, 640, 16):
        s.rect([x, 160, x + 5, 370], (210, 240, 250, 200), radius=2)
    s.ridge(260, [(30, 0.013, 2.3), (12, 0.04, 0.6)], (76, 168, 136, 255), x0=-10, x1=560)
    s.ridge(250, [(30, 0.013, 2.3), (12, 0.04, 0.6)], (76, 168, 136, 255), x0=640, x1=810)
    s.band(380, 440, [(0, (90, 190, 210)), (1, (120, 210, 220))])
    s.ellipse([520, 368, 680, 396], (230, 250, 255, 200))
    rng = random.Random(5)
    l = s.layer()
    d = s.D(l)
    for i in range(120):
        x = rng.uniform(L - 20, R + 20)
        if 510 < x < 690:
            continue
        y = rng.uniform(330, 400)
        r = rng.uniform(22, 44)
        c = rng.choice([(46, 140, 104), (56, 156, 112), (40, 124, 96)])
        d.ellipse([(x - r) * BS, (y - r) * BS, (x + r) * BS, (y + r) * BS], fill=c + (255,))
    s.put(l)
    s.ridge(444, [(3, 0.03, 0.3)], (124, 196, 96, 255))
    s.ridge(520, [(4, 0.02, 1.3)], (110, 182, 86, 255))
    s.palm(-210, 474, 220, 50)
    s.palm(30, 470, 200, 60)
    s.palm(780, 470, 230, -70)
    s.palm(1020, 470, 200, -60)
    s.pole(YELLOW + (255,), YELLOW_DK + (255,), shadow=(40, 90, 50, 70))
    return s


def bg_space():
    s = Scene([(0, (10, 12, 34)), (0.7, (40, 30, 86)), (1, (40, 30, 86))])
    s.stars(260, 440)
    s.ellipse([560, 60, 740, 240], (240, 120, 140, 255))
    s.ellipse([590, 60, 760, 230], (210, 90, 124, 255))
    l = s.layer()
    s.D(l).ellipse([500 * BS, 135 * BS, 800 * BS, 170 * BS], outline=(255, 210, 170, 220), width=6 * BS)
    s.put(l)
    s.ellipse([110, 110, 160, 160], (120, 200, 240, 255))
    s.ellipse([122, 116, 166, 154], (90, 170, 220, 255))
    s.ridge(400, [(26, 0.012, 1.0), (10, 0.04, 0.2)], (70, 64, 120, 255))
    s.ridge(446, [(3, 0.03, 0.3)], (150, 146, 180, 255))
    s.ridge(520, [(4, 0.02, 1.3)], (132, 128, 166, 255))
    for x, y, r in [(90, 480, 30), (230, 560, 20), (620, 470, 26), (720, 560, 34), (520, 540, 14)]:
        s.ellipse([x - r, y - r * 0.4, x + r, y + r * 0.4], (112, 108, 148, 255))
        s.ellipse([x - r * 0.8, y - r * 0.32, x + r * 0.8, y + r * 0.2], (96, 92, 132, 255))
    s.pole((200, 210, 240, 255), (150, 160, 200, 255), stripe=(120, 220, 240, 255), shadow=(20, 16, 50, 90))
    return s



# Soccer rules (rules/soccer.lua): crossbar at y = 600 - GOAL_HEIGHT = 320,
# GOAL_DEPTH = 56 from each wall, no net in the middle.
G_CORAL, G_BLUE, G_YELLOW = CORAL, BLUE, YELLOW
SOCCER_BAR_Y = 320
SOCCER_GOAL_DEPTH = 56


def bg_soccer():
    s = Scene([(0, (10, 14, 40)), (0.55, (40, 34, 86)), (1, (40, 34, 86))])
    s.stars(80, 120)
    # stands: three tiers with a crowd
    rng = random.Random(11)
    tiers = [(120, 190, (36, 40, 74, 255)), (190, 265, (46, 50, 88, 255)), (265, 340, (56, 60, 100, 255))]
    crowd = [(240, 90, 80), (250, 200, 70), (90, 160, 240), (240, 240, 240), (120, 210, 120), (230, 120, 200)]
    l = s.layer()
    d = s.D(l)
    for y0, y1, col in tiers:
        d.rectangle([L * BS, y0 * BS, R * BS, y1 * BS], fill=col)
        for _ in range(int((R - L) * (y1 - y0) / 140)):
            x, y = rng.uniform(L, R), rng.uniform(y0 + 6, y1 - 4)
            c = rng.choice(crowd)
            d.ellipse([(x - 3) * BS, (y - 4) * BS, (x + 3) * BS, (y + 2) * BS], fill=c + (220,))
        d.rectangle([L * BS, (y1 - 3) * BS, R * BS, y1 * BS], fill=(20, 22, 46, 255))
    s.put(l)
    # floodlight towers
    for x in (-180, 980):
        s.rect([x - 6, 20, x + 6, 340], (70, 74, 100, 255))
        s.rect([x - 50, 10, x + 50, 52], (60, 64, 92, 255), radius=4)
        for i in range(4):
            s.rect([x - 44 + i * 23, 16, x - 26 + i * 23, 46], (255, 250, 220, 255), radius=3)
        s.poly([(x - 50, 52), (x + 50, 52), (400 + (x - 400) * 0.2 + 260, 420), (400 + (x - 400) * 0.2 - 260, 420)],
               (255, 250, 220, 16))
    # advertising boards (generic, no brands)
    s.rect([L, 340, R, 384], (24, 28, 56, 255))
    board_cols = [G_CORAL, G_BLUE, G_YELLOW, (60, 190, 110)]
    for i, x in enumerate(range(L, R, 150)):
        c = board_cols[i % len(board_cols)]
        s.rect([x + 6, 346, x + 144, 378], c + (255,), radius=4)
        s.rect([x + 24, 357, x + 126, 367], (255, 255, 255, 200), radius=4)
    # pitch with mowing stripes
    s.band(384, 600, [(0, (58, 150, 72)), (1, (70, 170, 84))])
    for i, x in enumerate(range(L - 400, R + 400, 90)):
        if i % 2 == 0:
            s.poly([(x, 384), (x + 90, 384), (x + 90 + (x + 45 - 400) * 0.9, 600), (x + (x + 45 - 400) * 0.9, 600)],
                   (255, 255, 255, 18))
    line = (245, 250, 245, 230)
    s.rect([L, 496, R, 501], line)                       # touch line (blobs stand on it)
    s.rect([L, 392, R, 395], (245, 250, 245, 120))       # far line
    s.poly([(398, 395), (402, 395), (404, 600), (396, 600)], line)   # halfway line
    s.ellipse([300, 520, 500, 584], None, outline=line, width=4)     # centre circle
    s.ellipse([395, 548, 405, 556], line)

    # goals: wall = back of the goal, crossbar from the wall to GOAL_DEPTH
    bar, depth, ground = SOCCER_BAR_Y, SOCCER_GOAL_DEPTH, 500
    post = (250, 250, 250, 255)
    for side in (0, 1):
        x_wall = 0 if side == 0 else 800
        sign = 1 if side == 0 else -1
        x_front = x_wall + sign * depth
        x0, x1 = min(x_wall, x_front), max(x_wall, x_front)
        # net: translucent panel + mesh
        s.rect([x0, bar, x1, ground], (255, 255, 255, 40))
        nl = s.layer()
        nd = s.D(nl)
        for x in range(int(x0), int(x1) + 1, 9):
            nd.line([(x * BS, bar * BS), (x * BS, ground * BS)], fill=(255, 255, 255, 110), width=BS)
        for y in range(bar, ground + 1, 9):
            nd.line([(x0 * BS, y * BS), (x1 * BS, y * BS)], fill=(255, 255, 255, 110), width=BS)
        s.put(nl)
        # frame: crossbar, front post, back post (on the wall), with a dark outline
        for box in ([x0 - 2, bar - 6, x1 + 2, bar + 6],
                    [x_front - 6, bar - 6, x_front + 6, ground + 2],
                    [x_wall - 4 if side == 0 else x_wall - 4, bar - 6, x_wall + 4, ground + 2]):
            s.rect([box[0] - 2, box[1] - 2, box[2] + 2, box[3] + 2], INK + (255,), radius=4)
            s.rect(box, post, radius=3)
        # goal shadow on the grass
        s.poly([(x0, ground), (x1, ground), (x1 + 30, ground + 40), (x0 + 30, ground + 40)], (0, 0, 0, 45))
    return s


BACKGROUNDS = {
    "strand2.bmp": bg_beach_day,       # engine fallback name, keep it
    "sunset.bmp": bg_beach_sunset,
    "gym.bmp": bg_gym,
    "rooftop.bmp": bg_city_night,
    "snow.bmp": bg_snow,
    "desert.bmp": bg_desert,
    "jungle.bmp": bg_jungle,
    "space.bmp": bg_space,
    "soccer.bmp": bg_soccer,   # stadium for rules/soccer.lua (no pole)
}


def make_backgrounds(out: Path, clean: bool):
    bdir = out / "backgrounds"
    if clean:
        for f in bdir.glob("*.bmp"):
            if f.name not in BACKGROUNDS:
                f.unlink()
    for name, fn in BACKGROUNDS.items():
        fn().save(bdir / name)


# ============================================================== ICONS =======
def make_icons(out: Path, res: Path | None):
    from generate_pixel_icon import make_all_icons
    make_all_icons()


# =========================================================== ABILITIES ======
# 96x96 icons for the special abilities (engine: gfx/ability_<id>.bmp)
def _ability_icon(kind: str) -> Image.Image:
    n, s = 96, SS
    img = Image.new("RGB", (n * s, n * s), (0, 0, 0))
    d = ImageDraw.Draw(img)
    S = lambda *v: [x * s for x in v]
    offensive = kind in ("power", "spin", "jump", "shrink", "heavy")
    base, dark = ((CORAL, CORAL_DK) if offensive else (BLUE, BLUE_DK))
    d.ellipse(S(4, 4, 92, 92), fill=INK)
    d.ellipse(S(8, 8, 88, 88), fill=base)
    d.chord(S(8, 8, 88, 88), 20, 200, fill=dark)
    d.ellipse(S(14, 12, 82, 80), fill=base)
    w = WHITE
    if kind == "power":
        # ball with speed lines
        for i, y in enumerate((36, 50, 64)):
            d.rounded_rectangle(S(14 + i * 4, y - 3, 44, y + 3), radius=3 * s, fill=YELLOW_LT)
        ball = render_ball(40, 0.5, outline=0.08)
        img.paste(ball.resize((40 * s, 40 * s), Image.LANCZOS), (40 * s, 28 * s),
                  ball.convert("L").point(lambda v: 255 if v else 0).resize((40 * s, 40 * s)))
    elif kind == "spin":
        # ball flying on a curved, dipping path
        d.arc(S(14, 18, 74, 86), 200, 320, fill=w, width=5 * s)
        d.polygon(S(64, 26, 76, 36, 62, 40), fill=w, outline=INK, width=1 * s)
        ball = render_ball(36, 0.5, outline=0.08)
        img.paste(ball.resize((36 * s, 36 * s), Image.LANCZOS), (48 * s, 46 * s),
                  ball.convert("L").point(lambda v: 255 if v else 0).resize((36 * s, 36 * s)))
    elif kind == "jump":
        # jetpack: two tanks with flames
        for x in (30, 52):
            d.polygon(S(x + 7, 76, x + 2, 66, x + 7, 60, x + 12, 66), fill=YELLOW)
            d.polygon(S(x + 7, 72, x + 4, 66, x + 7, 63, x + 10, 66), fill=w)
            d.rounded_rectangle(S(x, 20, x + 14, 60), radius=6 * s, fill=w, outline=INK, width=3 * s)
            d.rectangle(S(x + 2, 52, x + 12, 58), fill=INK)
        d.rectangle(S(44, 30, 52, 36), fill=INK)
    elif kind == "shrink":
        # a big blob outline, an arrow and a small blob
        d.ellipse(S(14, 22, 52, 70), outline=w, width=4 * s)
        d.polygon(S(64, 46, 54, 40, 54, 52), fill=YELLOW, outline=INK, width=1 * s)
        d.ellipse(S(64, 50, 82, 70), fill=w, outline=INK, width=2 * s)
        for ex in (70, 76):
            d.ellipse(S(ex - 2, 56, ex + 2, 60), fill=INK)
    elif kind == "wall":
        # brick wall floating in mid-air
        for row, y in enumerate(range(22, 70, 12)):
            off = 0 if row % 2 == 0 else 9
            for x in range(26 - off, 70, 18):
                x0, x1 = max(x, 26), min(x + 16, 70)
                if x1 - x0 >= 6:
                    d.rectangle(S(x0, y, x1, y + 10), fill=w, outline=INK, width=2 * s)
        d.rectangle(S(24, 72, 72, 76), fill=YELLOW)
    elif kind == "giant":
        # small blob next to a giant one
        d.ellipse(S(16, 58, 34, 80), fill=w, outline=INK, width=2 * s)
        d.ellipse(S(36, 16, 80, 80), fill=w, outline=INK, width=3 * s)
        for ex in (50, 64):
            d.ellipse(S(ex - 4, 32, ex + 4, 42), fill=INK)
        d.polygon(S(22, 50, 28, 40, 34, 50), fill=YELLOW, outline=INK, width=2 * s)
    elif kind == "heavy":
        # a gym weight with "kg"
        from PIL import ImageFont
        d.ellipse(S(36, 14, 60, 38), outline=INK, width=6 * s)
        d.ellipse(S(36, 14, 60, 38), outline=w, width=3 * s)
        d.polygon(S(28, 32, 68, 32, 78, 80, 18, 80), fill=(70, 66, 86), outline=INK, width=3 * s)
        font = ImageFont.truetype(str(FONT_PATH), 22 * s)
        d.text((48 * s, 60 * s), "kg", font=font, fill=w, anchor="mm")
    elif kind == "orbs":
        # guardian orbs: three glowing orbs on an orbit around a small blob
        d.ellipse(S(14, 22, 82, 74), outline=(150, 220, 255), width=3 * s)
        d.rounded_rectangle(S(34, 38, 62, 70), radius=13 * s, fill=w, outline=INK, width=2 * s)
        for ex in (43, 53):
            d.ellipse(S(ex - 2, 47, ex + 2, 54), fill=INK)
        for cx, cy in ((48, 22), (20, 60), (76, 60)):
            d.ellipse(S(cx - 11, cy - 11, cx + 11, cy + 11), fill=(150, 225, 255))
            d.ellipse(S(cx - 8, cy - 8, cx + 8, cy + 8), fill=w, outline=INK, width=2 * s)
            d.ellipse(S(cx - 4, cy - 5, cx, cy - 1), fill=(150, 225, 255))
    elif kind == "super":
        # super blob: a blob in a spiky golden aura of rising flames
        import math as _m
        cx, cy = 48, 54
        pts = []
        for i in range(26):
            ang = -_m.pi + i * 2 * _m.pi / 26
            up = max(0.0, _m.cos(ang))          # taller flames on top
            r = (27 + 15 * up ** 1.4) if i % 2 == 0 else (21 + 6 * up)
            pts.append((cx + r * _m.sin(ang) * 0.92, cy - 4 - r * _m.cos(ang)))
        d.polygon([v * s for p_ in pts for v in p_], fill=YELLOW, outline=INK)
        inner = [(cx + (x - cx) * 0.78, cy - 4 + (y - cy + 4) * 0.78) for x, y in pts]
        d.polygon([v * s for p_ in inner for v in p_], fill=YELLOW_LT)
        d.rounded_rectangle(S(34, 40, 62, 74), radius=13 * s, fill=w, outline=INK, width=2 * s)
        # determined eyes
        d.line(S(38, 48, 46, 51), fill=INK, width=2 * s)
        d.line(S(58, 48, 50, 51), fill=INK, width=2 * s)
        for ex in (43, 53):
            d.ellipse(S(ex - 2, 52, ex + 2, 59), fill=INK)
    elif kind == "extra":
        # "+2" in the style font
        from PIL import ImageFont
        font = ImageFont.truetype(str(FONT_PATH), 46 * s)
        d.text((48 * s, 50 * s), "+2", font=font, fill=w, anchor="mm", stroke_width=3 * s, stroke_fill=INK)
    return downsample(img, (n, n))


# 96x96 icons of the main menu tiles (engine: gfx/menu_<id>.bmp)
MENU_BASE = {
    "bot": (36, 168, 178), "player": BLUE, "tournament": (150, 104, 220), "stats": (60, 176, 110),
    "options": (98, 116, 150), "exit": (190, 72, 72), "online": BLUE, "lan": (60, 176, 110),
    "back": (98, 116, 150), "training": (232, 128, 46),
}


def _menu_icon(kind: str) -> Image.Image:
    n, s = 96, SS
    img = Image.new("RGB", (n * s, n * s), (0, 0, 0))
    d = ImageDraw.Draw(img)
    S = lambda *v: [x * s for x in v]
    base = MENU_BASE[kind]
    dark = tuple(int(c * 0.78) for c in base)
    d.ellipse(S(4, 4, 92, 92), fill=INK)
    d.ellipse(S(8, 8, 88, 88), fill=base)
    d.chord(S(8, 8, 88, 88), 20, 200, fill=dark)
    d.ellipse(S(14, 12, 82, 80), fill=base)
    w = WHITE

    def blob(x0, y0, x1, y1, eyes=True):
        d.chord(S(x0, y0, x1, y1 + (y1 - y0) * 0.35), 180, 360, fill=w, outline=INK, width=2 * s)
        d.rectangle(S(x0 + 1, (y0 + y1) / 2, x1 - 1, y1 - 2), fill=w)
        d.line(S(x0, y1 - 1, x1, y1 - 1), fill=INK, width=2 * s)
        d.line(S(x0, (y0 + y1) / 2, x0, y1), fill=INK, width=2 * s)
        d.line(S(x1, (y0 + y1) / 2, x1, y1), fill=INK, width=2 * s)
        if eyes:
            cx, ey, r = (x0 + x1) / 2, y0 + (y1 - y0) * 0.42, max(2, (x1 - x0) / 12)
            for ex in (cx - (x1 - x0) * 0.16, cx + (x1 - x0) * 0.16):
                d.ellipse(S(ex - r, ey - r * 1.4, ex + r, ey + r * 1.4), fill=INK)

    if kind == "bot":
        d.line(S(48, 22, 48, 32), fill=INK, width=3 * s)
        d.ellipse(S(43, 15, 53, 25), fill=YELLOW, outline=INK, width=2 * s)
        blob(24, 30, 72, 76, eyes=False)
        for ex in (38, 58):
            d.rectangle(S(ex - 5, 44, ex + 5, 54), fill=INK)
            d.rectangle(S(ex - 2, 47, ex + 2, 51), fill=YELLOW)
    elif kind == "player":
        blob(14, 36, 50, 74)
        blob(46, 30, 84, 74)
    elif kind == "tournament":
        d.polygon(S(30, 22, 66, 22, 62, 52, 34, 52), fill=YELLOW, outline=INK, width=2 * s)
        d.arc(S(20, 24, 38, 44), 90, 270, fill=INK, width=3 * s)
        d.arc(S(58, 24, 76, 44), 270, 90, fill=INK, width=3 * s)
        d.rectangle(S(44, 52, 52, 64), fill=YELLOW_DK, outline=INK, width=2 * s)
        d.rounded_rectangle(S(32, 64, 64, 74), radius=2 * s, fill=YELLOW, outline=INK, width=2 * s)
    elif kind == "stats":
        for x, h in ((24, 22), (42, 38), (60, 30)):
            d.rectangle(S(x, 74 - h, x + 13, 74), fill=w, outline=INK, width=2 * s)
        d.line(S(20, 76, 78, 76), fill=INK, width=3 * s)
    elif kind == "options":
        import math as _m
        cx, cy = 48, 48
        for i in range(8):
            a = i * _m.pi / 4
            pts = []
            for da, r in ((-0.22, 22), (0.22, 22), (0.16, 30), (-0.16, 30)):
                pts += [cx + r * _m.cos(a + da), cy + r * _m.sin(a + da)]
            d.polygon(S(*pts), fill=w, outline=INK, width=2 * s)
        d.ellipse(S(26, 26, 70, 70), fill=w, outline=INK, width=2 * s)
        d.ellipse(S(40, 40, 56, 56), fill=base, outline=INK, width=2 * s)
    elif kind == "exit":
        d.rectangle(S(28, 18, 56, 78), fill=w, outline=INK, width=2 * s)
        d.ellipse(S(48, 46, 52, 50), fill=INK)
        d.polygon(S(58, 42, 70, 42, 70, 34, 84, 48, 70, 62, 70, 54, 58, 54), fill=YELLOW, outline=INK, width=2 * s)
    elif kind == "online":
        d.ellipse(S(20, 20, 76, 76), fill=w, outline=INK, width=3 * s)
        d.ellipse(S(36, 20, 60, 76), outline=INK, width=2 * s)
        d.line(S(20, 48, 76, 48), fill=INK, width=2 * s)
        d.arc(S(24, 22, 72, 44), 0, 180, fill=INK, width=2 * s)
        d.arc(S(24, 52, 72, 74), 180, 360, fill=INK, width=2 * s)
    elif kind == "lan":
        nodes = ((48, 24), (24, 70), (72, 70))
        d.line(S(48, 24, 48, 50), fill=INK, width=3 * s)
        d.line(S(24, 50, 72, 50), fill=INK, width=3 * s)
        d.line(S(24, 50, 24, 70), fill=INK, width=3 * s)
        d.line(S(72, 50, 72, 70), fill=INK, width=3 * s)
        for x, y in nodes:
            d.rounded_rectangle(S(x - 11, y - 9, x + 11, y + 9), radius=3 * s, fill=w, outline=INK, width=2 * s)
    elif kind == "training":
        # a coach's whistle on its cord
        d.arc(S(20, 14, 62, 56), 200, 340, fill=INK, width=3 * s)
        d.ellipse(S(30, 40, 70, 80), fill=w, outline=INK, width=2 * s)
        d.rounded_rectangle(S(54, 40, 84, 54), radius=3 * s, fill=w, outline=INK, width=2 * s)
        d.ellipse(S(42, 52, 58, 68), fill=YELLOW, outline=INK, width=2 * s)
        d.line(S(66, 44, 66, 50), fill=INK, width=2 * s)
    elif kind == "back":
        d.polygon(S(22, 48, 46, 26, 46, 38, 74, 38, 74, 58, 46, 58, 46, 70), fill=w, outline=INK, width=2 * s)
    return downsample(img, (n, n))


MENU_IDS = list(MENU_BASE)


def _menu_tile(w: int = 224, h: int = 136) -> Image.Image:
    """menu panel in the flat style: ink rim, one flat colour, yellow foot"""
    s = SS
    W, H = w * s, h * s
    img = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(img)
    r, rim = 16 * s, 4 * s
    d.rounded_rectangle((0, 0, W - 1, H - 1), radius=r, fill=INK)
    inner = (rim, rim, W - 1 - rim, H - 1 - rim)
    d.rounded_rectangle(inner, radius=r - rim, fill=INK_SOFT)
    # yellow foot inside the rim (clipped to the rounded shape)
    foot = Image.new("L", (W, H), 0)
    ImageDraw.Draw(foot).rectangle((0, H - 1 - rim - 7 * s, W, H), fill=255)
    clip = Image.new("L", (W, H), 0)
    ImageDraw.Draw(clip).rounded_rectangle(inner, radius=r - rim, fill=255)
    img.paste(YELLOW, (0, 0), ImageChops.multiply(foot, clip))
    return downsample(img, (w, h))


def make_menu_icons(out: Path):
    for kind in MENU_IDS:
        save_bmp(_menu_icon(kind), out / "gfx" / f"menu_{kind}.bmp")
    save_bmp(_menu_tile(), out / "gfx" / "menu_tile.bmp")


# the ninja icon (in place of the old spin shot) is drawn by tools/assets/TabIcons.java
ABILITY_IDS = ["power", "jump", "shrink", "heavy", "orbs", "shield", "wall", "giant", "super", "extra"]


def make_fx(out: Path):
    """gfx/fx_glow.bmp: radial white glow on black, drawn with additive blending
    and tinted by the engine (ability effects). Not part of the styles."""
    n = 128
    yy, xx = np.mgrid[0:n, 0:n].astype(float)
    r = np.sqrt((xx + 0.5 - n / 2) ** 2 + (yy + 0.5 - n / 2) ** 2) / (n / 2)
    v = np.clip(1 - r, 0, 1) ** 2 * 255
    img = Image.fromarray(np.stack([v] * 3, -1).astype(np.uint8), "RGB")
    save_bmp(img, out / "gfx" / "fx_glow.bmp")
    make_fx_sprites(out)


def make_fx_sprites(out: Path):
    """flat effect sprites in the style of the blobs (white fill, ink outline):
    the engine tints the fill (RenderManager::drawSprite), black is the key.
    fx_star: impact star, fx_ring: shock ring, fx_spark: a spark pointing
    right (rotated by the engine), fx_puff: a round puff (trails)."""
    s = SS
    W = WHITE

    def canvas(n):
        img = Image.new("RGB", (n * s, n * s), (0, 0, 0))
        return img, ImageDraw.Draw(img), (lambda *v: [x * s for x in v])

    img, d, S = canvas(96)
    pts = []
    for i in range(16):
        a = -math.pi / 2 + i * math.pi / 8
        r = 45 if i % 2 == 0 else 26
        pts += [48 + r * math.cos(a), 48 + r * math.sin(a)]
    d.polygon(S(*pts), fill=W, outline=INK, width=3 * s)
    save_bmp(downsample(img, (96, 96)), out / "gfx" / "fx_star.bmp")

    img, d, S = canvas(96)
    d.ellipse(S(3, 3, 93, 93), fill=INK)
    d.ellipse(S(8, 8, 88, 88), fill=W)
    d.ellipse(S(19, 19, 77, 77), fill=INK)
    d.ellipse(S(24, 24, 72, 72), fill=(0, 0, 0))
    save_bmp(downsample(img, (96, 96)), out / "gfx" / "fx_ring.bmp")

    img, d, S = canvas(48)
    d.polygon(S(3, 24, 20, 15, 45, 24, 20, 33), fill=W, outline=INK, width=3 * s)
    save_bmp(downsample(img, (48, 48)), out / "gfx" / "fx_spark.bmp")

    img, d, S = canvas(64)
    d.ellipse(S(4, 4, 60, 60), fill=INK)
    d.ellipse(S(9, 9, 55, 55), fill=W)
    save_bmp(downsample(img, (64, 64)), out / "gfx" / "fx_puff.bmp")


def make_ability_icons(out: Path):
    for kind in ABILITY_IDS:
        save_bmp(_ability_icon(kind), out / "gfx" / f"ability_{kind}.bmp")
    # the heavy ball ability draws the ball as a steel ball (16 rotation frames)
    for i in range(16):
        save_bmp(render_ball(128, -i * 2 * math.pi / 16, pattern="steel"), out / HEAVY_BALL_FILE.format(i + 1))


# ================================================================ COIN ======
# Coin toss before a match (engine: LocalGameState::stepCoinToss). Two faces,
# 128x128: "blob" (heads) and "ball" (tails), plus "edge", the reeded rim the
# engine stacks under a face to give the flipping coin its thickness.
COIN_FILE = "gfx/coin_{}.bmp"
COIN_FACES = ("blob", "ball", "edge")
GOLD_LT = (255, 240, 156)
GOLD = (250, 198, 58)
GOLD_MD = (230, 162, 36)
GOLD_DK = (186, 114, 24)
GOLD_DEEP = (124, 70, 18)


def _gold(lum: np.ndarray) -> np.ndarray:
    """0..1 brightness -> gold (dark brown-gold .. pale yellow)"""
    stops = [(0.0, GOLD_DEEP), (0.35, GOLD_DK), (0.62, GOLD_MD), (0.82, GOLD), (1.0, GOLD_LT)]
    out = np.zeros(lum.shape + (3,))
    for c in range(3):
        out[..., c] = np.interp(lum, [p for p, _ in stops], [col[c] for _, col in stops])
    return out


def _coin_motif(face: str, box: int):
    """the embossed picture of a face: (brightness 0..1, mask) on a box x box grid"""
    if face == "ball":
        img = render_ball(box, 0.5, outline=0.07, ss=2)
        rgb = np.asarray(img).astype(float)
        mask = rgb.max(axis=2) > 0
        lum = (rgb @ np.array([0.299, 0.587, 0.114])) / 255
        return lum, mask
    body, big = shade_blob(1, 6, eyes=True)
    bb = big.getbbox()
    body, big = body.crop(bb), big.crop(bb)
    k = box / max(body.width, body.height)
    size = (max(1, int(body.width * k)), max(1, int(body.height * k)))
    lum_img = Image.new("L", (box, box), 0)
    mask_img = Image.new("L", (box, box), 0)
    off = ((box - size[0]) // 2, (box - size[1]) // 2)
    lum_img.paste(body.resize(size, Image.LANCZOS), off)
    mask_img.paste(big.resize(size, Image.LANCZOS), off)
    return np.asarray(lum_img) / 255, np.asarray(mask_img) > 127


def _coin(face: str) -> Image.Image:
    n, s = 128, SS
    N = n * s
    c = N / 2
    yy, xx = np.mgrid[0:N, 0:N].astype(float)
    dx, dy = (xx + 0.5 - c) / c, (yy + 0.5 - c) / c
    r = np.sqrt(dx * dx + dy * dy)
    # light from the top left, like every other sprite
    lit = np.clip(0.5 - 0.5 * (dx + dy) / np.maximum(r, 1e-6) * np.minimum(r * 4, 1), 0, 1)
    col = np.zeros((N, N, 3))

    if face == "edge":
        # the rim seen from the side: dark gold with vertical reeding
        reed = (np.floor(xx / (3 * s)) % 2 == 0)
        col[:] = np.where(reed[..., None], GOLD_DK, GOLD_DEEP)
        col[r > 0.955] = INK
        col[r > 0.99] = 0
        return downsample(Image.fromarray(col.clip(0, 255).astype(np.uint8), "RGB"), (n, n))

    col[:] = INK
    # bevelled rim: the outer half lit at the top left, the inner half at the
    # bottom right (a raised edge around a sunken field)
    rim = (r <= 0.955) & (r > 0.80)
    outer = rim & (r > 0.875)
    col[outer] = _gold(0.38 + 0.6 * lit[outer])
    inner = rim & ~outer
    col[inner] = _gold(0.85 - 0.55 * lit[inner])
    groove = (r <= 0.80) & (r > 0.775)
    col[groove] = GOLD_DEEP
    field = r <= 0.775
    # the field: a soft dome of light towards the top left
    hl = np.sqrt((dx + 0.32) ** 2 + (dy + 0.36) ** 2)
    col[field] = _gold(np.clip(0.92 - 0.38 * hl[field], 0.45, 1))
    col[r > 0.99] = 0

    img = Image.fromarray(col.clip(0, 255).astype(np.uint8), "RGB")
    d = ImageDraw.Draw(img)
    # beads on the rim
    for i in range(30):
        a = i * 2 * math.pi / 30
        bx, by = c + 0.877 * c * math.cos(a), c + 0.877 * c * math.sin(a)
        br = 2.2 * s
        d.ellipse((bx - br + s, by - br + s, bx + br + s, by + br + s), fill=GOLD_DEEP)
        d.ellipse((bx - br, by - br, bx + br, by + br), fill=GOLD_LT)

    # the embossed picture: a dark outline and drop below, a light edge above
    box = int(N * (0.60 if face == "blob" else 0.54))
    lum, mask = _coin_motif(face, box)
    arr = np.asarray(img).astype(float).copy()
    ox, oy = int(c - box / 2), int(c - box / 2 + (2 * s if face == "blob" else 0))

    def place(m, dxp, dyp):
        full = np.zeros((N, N), bool)
        full[oy + dyp:oy + dyp + box, ox + dxp:ox + dxp + box] = m
        return full

    big_mask = np.asarray(Image.fromarray(mask.astype(np.uint8) * 255)
                          .filter(ImageFilter.MaxFilter(2 * int(1.5 * s) + 1))) > 0
    arr[place(big_mask, 3 * s, 3 * s)] = GOLD_DEEP
    arr[place(big_mask, 0, 0)] = GOLD_DEEP
    arr[place(mask, -int(0.75 * s), -int(0.75 * s))] = GOLD_LT
    m = place(mask, 0, 0)
    full_lum = np.zeros((N, N))
    full_lum[oy:oy + box, ox:ox + box] = lum
    arr[m] = _gold(np.clip(0.18 + 0.86 * full_lum[m], 0, 1))
    img = Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGB")

    # a glint on the rim
    d = ImageDraw.Draw(img)
    gx, gy, gr = c - 0.62 * c, c - 0.62 * c, 9 * s
    d.polygon([(gx, gy - gr), (gx + gr * 0.22, gy - gr * 0.22), (gx + gr, gy), (gx + gr * 0.22, gy + gr * 0.22),
               (gx, gy + gr), (gx - gr * 0.22, gy + gr * 0.22), (gx - gr, gy), (gx - gr * 0.22, gy - gr * 0.22)],
              fill=WHITE)
    return downsample(img, (n, n))


def make_coins(out: Path):
    for face in COIN_FACES:
        save_bmp(_coin(face), out / COIN_FILE.format(face))


# ========================================================== BLOB PARTS ======
def make_blobparts(out: Path):
    import sys
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import blobparts
    d = out / "gfx" / "blob"
    if d.exists():
        for f in d.glob("*.bmp"):
            f.unlink()
    blobparts.generate_all(lambda path, img: save_bmp(img, out / path))


# =============================================================== MAIN =======

# ============================================================ GAME GUIDE =====
# 520x200 illustrations of the game guide (engine: gfx/guide_<id>.bmp), drawn
# with the real game sprites over a slice of the beach background.
GUIDE_W, GUIDE_H = 520, 200
_GK = 0.65            # game pixels -> guide pixels
_GY0 = 222            # game y at the top of the slice


def _g(x, y):
    """game coordinates -> guide image coordinates"""
    return (x * _GK, (y - _GY0) * _GK)


def _guide_canvas(out: Path) -> Image.Image:
    bg = Image.open(out / "backgrounds" / "strand2.bmp").convert("RGB")
    frame = bg.crop((300, 0, 1100, 600))          # the 800x600 game frame
    frame = frame.crop((0, _GY0, 800, _GY0 + int(GUIDE_H / _GK) + 1))
    img = frame.resize((GUIDE_W, GUIDE_H), Image.LANCZOS)
    # never pure black (colour key)
    arr = np.asarray(img).copy()
    arr[arr.sum(axis=2) == 0] = (1, 1, 1)
    return Image.fromarray(arr, "RGB")


def _paste_keyed(dst, im, xy):
    m = im.convert("L").point(lambda v: 255 if v > 0 else 0)
    dst.paste(im, (int(round(xy[0])), int(round(xy[1]))), m)


def _guide_blob(out: Path, color, parts=("eyes_round",), scale=_GK) -> Image.Image:
    """blob sprite tinted like in the game, with its face / hat parts"""
    body = np.asarray(Image.open(out / "gfx" / "blobbym1.bmp").convert("L"), dtype=np.float64) / 255
    rgb = (body[..., None] * np.array(color)).clip(0, 255).astype(np.uint8)
    canvas = Image.new("RGB", (99, 119), (0, 0, 0))
    _paste_keyed(canvas, Image.fromarray(rgb, "RGB"), (12, 30))
    for part in parts:
        p = out / "gfx" / "blob" / f"{part}_1.bmp"
        if p.exists():
            _paste_keyed(canvas, Image.open(p).convert("RGB"), (0, 0))
    return canvas.resize((int(99 * scale), int(119 * scale)), Image.LANCZOS)


def _guide_put_blob(img, blob, gx, gy, scale=_GK):
    """blob centred at game position (gx, gy) like the engine (37 / 44 px from the frame corner)"""
    x, y = _g(gx, gy)
    _paste_keyed(img, blob, (x - (37 + 12) * scale, y - (44 + 30) * scale))


def _guide_ball(img, gx, gy, size=42, frame=0):
    ball = render_ball(size, -frame * 2 * math.pi / 16)
    x, y = _g(gx, gy)
    _paste_keyed(img, ball, (x - size / 2, y - size / 2))


def _dots(d, pts, color=WHITE, r=3):
    for x, y in pts:
        d.ellipse((x - r, y - r, x + r, y + r), fill=color, outline=INK)


def _parabola(g0, v, steps, every=3, wall=False):
    """game-space flight of the ball (gravity 0.287), sampled for dots"""
    x, y = g0
    vx, vy = v
    pts = []
    for t in range(steps):
        x += vx
        y += vy + 0.1435
        vy += 0.287
        if wall and x > 768:
            x, vx = 768, -vx
            _parabola.bounce = _g(x, y)
        if t % every == 0:
            pts.append(_g(x, y))
    return pts


def _badge(d, xy, text, fill=YELLOW):
    x, y = xy
    d.ellipse((x - 12, y - 12, x + 12, y + 12), fill=fill, outline=INK, width=2)
    f = ImageFont.truetype(str(FONT_PATH), 17)
    d.text((x, y + 1), text, font=f, fill=INK, anchor="mm")


def _arrow(d, a, b, color=YELLOW, width=5):
    d.line((a, b), fill=INK, width=width + 4)
    d.line((a, b), fill=color, width=width)
    ang = math.atan2(b[1] - a[1], b[0] - a[0])
    tip = [b, (b[0] - 14 * math.cos(ang - 0.5), b[1] - 14 * math.sin(ang - 0.5)),
           (b[0] - 14 * math.cos(ang + 0.5), b[1] - 14 * math.sin(ang + 0.5))]
    d.polygon(tip, fill=color, outline=INK)


def guide_rules(out: Path) -> Image.Image:
    img = _guide_canvas(out)
    d = ImageDraw.Draw(img)
    _guide_put_blob(img, _guide_blob(out, BLUE), 200, 455)
    _guide_put_blob(img, _guide_blob(out, CORAL), 640, 455)
    # three touches on the own side, then over the net
    for i, (gx, gy) in enumerate(((150, 360), (230, 300), (320, 330))):
        _badge(d, _g(gx, gy - 52), str(i + 1))
    _dots(d, _parabola((330, 330), (6.2, -6.6), 70))
    _guide_ball(img, 330, 330)
    # the ball on the floor over there: a point
    x, y = _g(742, 468)
    d.line((x - 12, y - 12, x + 12, y + 12), fill=(230, 60, 60), width=6)
    d.line((x - 12, y + 12, x + 12, y - 12), fill=(230, 60, 60), width=6)
    _badge(d, _g(742, 405), "+1", fill=(120, 220, 140))
    return img


def guide_controls(out: Path) -> Image.Image:
    img = _guide_canvas(out)
    over = Image.new("RGB", img.size, BLUE)
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).rectangle((0, 0, int(GUIDE_W * 0.6), GUIDE_H), fill=90)
    img.paste(over, (0, 0), mask)
    over = Image.new("RGB", img.size, CORAL)
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).rectangle((int(GUIDE_W * 0.7), 0, GUIDE_W, GUIDE_H), fill=90)
    img.paste(over, (0, 0), mask)
    d = ImageDraw.Draw(img)
    _guide_put_blob(img, _guide_blob(out, BLUE), 220, 455)
    # finger on the move zone with a double arrow
    fx, fy = 190, 70
    _arrow(d, (fx, fy), (fx - 60, fy))
    _arrow(d, (fx, fy), (fx + 60, fy))
    d.ellipse((fx - 16, fy - 16, fx + 16, fy + 16), fill=WHITE, outline=INK, width=3)
    # jump zone with an up arrow
    _arrow(d, (452, 150), (452, 50), color=WHITE)
    # the power button over the net post
    icon = Image.open(out / "gfx" / "ability_power.bmp").convert("RGB").resize((44, 44))
    bx, by = GUIDE_W / 2, GUIDE_H - 30
    d.rectangle((bx - 26, by - 26, bx + 26, by + 26), fill=(10, 10, 24), outline=YELLOW, width=3)
    _paste_keyed(img, icon, (bx - 22, by - 22))
    return img


def guide_physics(out: Path) -> Image.Image:
    img = _guide_canvas(out)
    d = ImageDraw.Draw(img)
    # a jumping blob hits the ball with the top of its head
    _guide_put_blob(img, _guide_blob(out, BLUE, ("eyes_happy", "mouth_smile")), 300, 380)
    hx, hy = _g(300, 380 - 19)
    bx, by = _g(318, 300)
    _arrow(d, (hx, hy), (bx + (bx - hx) * 1.2, by + (by - hy) * 1.2), color=YELLOW, width=4)
    _dots(d, _parabola((318, 300), (8.6, -5.2), 90, wall=True), color=WHITE, r=3)
    _guide_ball(img, 318, 300)
    # bounce on the wall, where the flight meets it
    x, y = getattr(_parabola, "bounce", _g(768, 300))
    d.arc((x - 30, y - 30, x + 10, y + 30), 100, 260, fill=YELLOW, width=4)
    return img


def guide_modes(out: Path) -> Image.Image:
    img = _guide_canvas(out)
    for i, kind in enumerate(("bot", "player", "tournament", "stats")):
        icon = _menu_icon(kind).resize((92, 92), Image.LANCZOS)
        _paste_keyed(img, icon, (36 + i * 120, 54))
    return img


TOURNAMENT_LOOKS = [   # guide illustration (the story opponents are in engine/src/Story.cpp)
    ((80, 190, 90), ("eyes_happy", "mouth_smile", "extra_blush", "hat_cap")),
    ((240, 140, 40), ("eyes_round", "mouth_grin", "extra_glasses", "hat_headband")),
    ((150, 90, 210), ("eyes_sleepy", "nose_dot", "mouth_flat", "hat_beanie")),
    ((70, 80, 110), ("eyes_angry", "mouth_fangs", "extra_sunglasses", "hat_tophat")),
    ((230, 190, 40), ("eyes_big", "mouth_grin", "extra_moustache", "hat_crown")),
]


def guide_bots(out: Path) -> Image.Image:
    img = _guide_canvas(out)
    for i, (color, parts) in enumerate(TOURNAMENT_LOOKS):
        _guide_put_blob(img, _guide_blob(out, color, parts, scale=0.85), 110 + i * 145, 452, scale=0.85)
    return img


GUIDE_PAGES = {"rules": guide_rules, "controls": guide_controls, "physics": guide_physics,
               "modes": guide_modes, "bots": guide_bots}


def make_guide(out: Path):
    for name, fn in GUIDE_PAGES.items():
        save_bmp(fn(out), out / "gfx" / f"guide_{name}.bmp")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=ROOT / "assets")
    ap.add_argument("--res", type=Path, default=ROOT / "android" / "app" / "src" / "main" / "res")
    ap.add_argument("--only", nargs="*", default=None,
                    help="subset: balls blobs shadows blobparts abilities font ui trophy title backgrounds icons")
    ap.add_argument("--keep-old-backgrounds", action="store_true")
    a = ap.parse_args()
    steps = {
        "balls": lambda: make_balls(a.out),
        "blobs": lambda: make_blobs(a.out),
        "shadows": lambda: make_shadows(a.out),
        "blobparts": lambda: make_blobparts(a.out),
        "abilities": lambda: make_ability_icons(a.out),
        "menu": lambda: make_menu_icons(a.out),
        "guide": lambda: make_guide(a.out),
        "fx": lambda: make_fx(a.out),
        "coins": lambda: make_coins(a.out),
        "font": lambda: make_font(a.out),
        "ui": lambda: make_ui(a.out),
        "trophy": lambda: make_trophy(a.out),
        "title": lambda: make_title(a.out),
        "backgrounds": lambda: make_backgrounds(a.out, clean=not a.keep_old_backgrounds),
        "icons": lambda: make_icons(a.out, a.res),
    }
    for name, fn in steps.items():
        if a.only is None or name in a.only:
            print(f"  {name}")
            fn()


if __name__ == "__main__":
    main()
