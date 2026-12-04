"""Customisable blob face / accessories (Blobby Volley Enhanced).

Every part is an overlay sprite drawn by the engine on top of the tinted blob,
WITHOUT tinting, one per animation frame so it follows the squash/stretch:

    gfx/blob/<category>_<name>_<frame 1..5>.bmp      (99 x 119, black = transparent)

The sprite is the 75x89 blob frame padded by PAD_X left/right and PAD_Y on top
(room for hats). Categories are drawn in this order: eyes, nose, mouth, extra, hat.
The engine lists the available names from the files, "none" is implicit.
"""
from __future__ import annotations

import math
from typing import Callable, Dict

from PIL import Image, ImageDraw, ImageFilter

import generate as G

PAD_X, PAD_Y = 12, 30
BLOB_W, BLOB_H = 75, 89
CW, CH = BLOB_W + 2 * PAD_X, BLOB_H + PAD_Y
K = 8  # supersampling

INK = G.INK
DARK = (30, 30, 42)
WHITE = G.WHITE
RED = (226, 58, 58)
PINK = (255, 140, 170)
GOLD = G.YELLOW
GOLD_DK = G.YELLOW_DK
BROWN = (110, 66, 40)

CATEGORIES = ["eyes", "nose", "mouth", "extra", "hat"]


# ------------------------------------------------------------- geometry ---
class Geo:
    """Face anchors of one blob frame, in supersampled canvas pixels."""

    def __init__(self, frame: int, bold: float = 1.0):
        src = Image.open(G.MASK_DIR / f"blobbym{frame}.bmp").convert("L")
        w, h = src.size
        mask = src.point(lambda x: 255 if x > 8 else 0)
        big = mask.resize((w * K, h * K), Image.BILINEAR).filter(ImageFilter.GaussianBlur(K * 0.6))
        big = big.point(lambda x: 255 if x > 127 else 0)
        x0, y0, x1, y1 = big.getbbox()
        ox, oy = PAD_X * K, PAD_Y * K
        self.bw, self.bh = x1 - x0, y1 - y0
        self.cx = ox + x0 + self.bw / 2
        self.top = oy + y0
        self.u = self.bw / 100.0                       # size unit
        self.w = self.u * bold                         # stroke unit (thicker for pixel art)
        self.eye_y = self.top + self.bh * 0.36
        self.eye_gap = self.bw * 0.12
        self.eye_w, self.eye_h = self.bw * 0.085, self.bh * 0.15
        self.nose_y = self.top + self.bh * 0.50
        self.mouth_y = self.top + self.bh * 0.62
        # head width a little below the top (hats sit there)
        row = int(y0 + self.bh * 0.14)
        xs = [x for x in range(w * K) if big.getpixel((x, row))]
        self.head_l, self.head_r = ox + xs[0], ox + xs[-1]
        self.hat_y = oy + row


def _ell(d, cx, cy, rx, ry, fill, outline=None, width=0):
    d.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=fill, outline=outline, width=int(width))


def _eye_centres(g):
    return [(g.cx - g.eye_gap, g.eye_y), (g.cx + g.eye_gap, g.eye_y)]


# ----------------------------------------------------------------- eyes ---
def eyes_round(d, g):
    for cx, cy in _eye_centres(g):
        _ell(d, cx, cy, g.eye_w, g.eye_h, DARK)
        d.ellipse([cx - g.eye_w * 0.15, cy - g.eye_h * 0.72, cx + g.eye_w * 0.55, cy - g.eye_h * 0.12], fill=WHITE)


def eyes_big(d, g):
    for cx, cy in _eye_centres(g):
        _ell(d, cx, cy, g.eye_w * 1.55, g.eye_h * 1.15, WHITE, INK, 2.2 * g.w)
        _ell(d, cx + g.eye_w * 0.2, cy + g.eye_h * 0.15, g.eye_w * 0.85, g.eye_h * 0.7, DARK)
        _ell(d, cx + g.eye_w * 0.45, cy - g.eye_h * 0.15, g.eye_w * 0.3, g.eye_h * 0.22, WHITE)


def eyes_happy(d, g):
    for cx, cy in _eye_centres(g):
        r = g.eye_w * 1.2
        d.arc([cx - r, cy - r * 0.6, cx + r, cy + r * 1.4], 200, 340, fill=DARK, width=int(3.2 * g.w))


def eyes_angry(d, g):
    for i, (cx, cy) in enumerate(_eye_centres(g)):
        _ell(d, cx, cy + g.eye_h * 0.15, g.eye_w * 0.9, g.eye_h * 0.8, DARK)
        s = 1 if i == 0 else -1
        x_out, x_in = cx - s * g.eye_w * 1.6, cx + s * g.eye_w * 0.9
        d.line([(x_out, cy - g.eye_h * 1.25), (x_in, cy - g.eye_h * 0.55)], fill=DARK, width=int(3.4 * g.w))


def eyes_sleepy(d, g):
    # closed eyes: downward curves with lashes
    for cx, cy in _eye_centres(g):
        r = g.eye_w * 1.25
        d.arc([cx - r, cy - r * 1.1, cx + r, cy + r * 0.7], 20, 160, fill=DARK, width=int(3.0 * g.w))
        for t in (-0.6, 0.0, 0.6):
            x = cx + t * r * 0.9
            d.line([(x, cy + r * 0.62), (x + t * r * 0.25, cy + r * 1.0)], fill=DARK, width=int(1.8 * g.w))


def eyes_wink(d, g):
    (lx, ly), (rx_, ry_) = _eye_centres(g)
    eyes_round(_OnlyFirst(d), g)
    r = g.eye_w * 1.2
    d.arc([rx_ - r, ry_ - r * 0.6, rx_ + r, ry_ + r * 1.4], 200, 340, fill=DARK, width=int(3.2 * g.w))


class _OnlyFirst:
    """draw proxy that only forwards the first two calls (= the left eye)"""

    def __init__(self, d):
        self.d, self.n = d, 0

    def ellipse(self, *a, **k):
        if self.n < 2:
            self.d.ellipse(*a, **k)
        self.n += 1


def eyes_dizzy(d, g):
    for cx, cy in _eye_centres(g):
        r = g.eye_w * 0.95
        w = int(3.0 * g.u)
        d.line([(cx - r, cy - r), (cx + r, cy + r)], fill=DARK, width=w)
        d.line([(cx - r, cy + r), (cx + r, cy - r)], fill=DARK, width=w)


# ----------------------------------------------------------------- nose ---
def nose_dot(d, g):
    _ell(d, g.cx, g.nose_y, 2.6 * g.u, 2.0 * g.u, DARK)


def nose_clown(d, g):
    _ell(d, g.cx, g.nose_y, 6.5 * g.u, 6.5 * g.u, RED, INK, 1.8 * g.w)
    _ell(d, g.cx - 2 * g.u, g.nose_y - 2.2 * g.u, 1.8 * g.u, 1.5 * g.u, (255, 200, 200))


def nose_pig(d, g):
    _ell(d, g.cx, g.nose_y, 7 * g.u, 5 * g.u, PINK, INK, 1.6 * g.w)
    for sx in (-1, 1):
        _ell(d, g.cx + sx * 2.6 * g.u, g.nose_y, 1.3 * g.u, 1.9 * g.u, (150, 60, 90))


# ---------------------------------------------------------------- mouth ---
def mouth_smile(d, g):
    r = 11 * g.u
    d.arc([g.cx - r, g.mouth_y - r * 1.2, g.cx + r, g.mouth_y + r * 0.6], 25, 155, fill=DARK, width=int(3.2 * g.w))


def mouth_grin(d, g):
    r = 11 * g.u
    box = [g.cx - r, g.mouth_y - r * 0.9, g.cx + r, g.mouth_y + r * 0.9]
    d.chord(box, 0, 180, fill=(120, 30, 40), outline=DARK, width=int(2.2 * g.w))
    d.rectangle([g.cx - r * 0.75, g.mouth_y + 0.6 * g.u, g.cx + r * 0.75, g.mouth_y + 3.2 * g.u], fill=WHITE)


def mouth_surprised(d, g):
    _ell(d, g.cx, g.mouth_y + 3 * g.u, 4.2 * g.u, 5.5 * g.u, (120, 30, 40), DARK, 2.0 * g.w)


def mouth_flat(d, g):
    d.line([(g.cx - 8 * g.u, g.mouth_y + 2 * g.u), (g.cx + 8 * g.u, g.mouth_y + 2 * g.u)], fill=DARK, width=int(3 * g.w))


def mouth_tongue(d, g):
    r = 10 * g.u
    _ell(d, g.cx + 3 * g.u, g.mouth_y + 4.5 * g.u, 4 * g.u, 4.5 * g.u, PINK, DARK, 1.6 * g.w)
    d.arc([g.cx - r, g.mouth_y - r * 1.2, g.cx + r, g.mouth_y + r * 0.5], 25, 155, fill=DARK, width=int(3.2 * g.w))


def mouth_fangs(d, g):
    mouth_flat(d, g)
    for sx in (-1, 1):
        x = g.cx + sx * 4.5 * g.u
        y = g.mouth_y + 3.2 * g.u
        d.polygon([(x - 2.2 * g.u, y), (x + 2.2 * g.u, y), (x, y + 5 * g.u)], fill=WHITE, outline=DARK)


# ------------------------------------------------------------------ hat ---
def hat_cap(d, g):
    l, r, y = g.head_l + 2 * g.u, g.head_r - 2 * g.u, g.hat_y
    h = (r - l) * 0.55
    d.chord([l, y - h, r, y + h], 180, 360, fill=RED, outline=INK, width=int(2.2 * g.w))
    d.rounded_rectangle([r - 6 * g.u, y - 3 * g.u, r + 22 * g.u, y + 2 * g.u], radius=2.5 * g.u, fill=RED, outline=INK, width=int(2 * g.w))
    _ell(d, (l + r) / 2, y - h + 1.5 * g.u, 3 * g.u, 2.2 * g.u, WHITE, INK, 1.4 * g.w)


def hat_beanie(d, g):
    l, r, y = g.head_l, g.head_r, g.hat_y + 3 * g.u
    h = (r - l) * 0.62
    d.chord([l, y - h, r, y + h], 180, 360, fill=G.BLUE, outline=INK, width=int(2.2 * g.w))
    d.rounded_rectangle([l - 1 * g.u, y - 6 * g.u, r + 1 * g.u, y + 2 * g.u], radius=3 * g.u, fill=WHITE, outline=INK, width=int(2 * g.w))
    _ell(d, (l + r) / 2, y - h - 2 * g.u, 5.5 * g.u, 5.5 * g.u, WHITE, INK, 1.8 * g.w)


def hat_party(d, g):
    cx, y = g.cx, g.hat_y + 2 * g.u
    w, h = (g.head_r - g.head_l) * 0.32, 38 * g.u
    pts = [(cx - w, y), (cx + w, y), (cx, y - h)]
    d.polygon(pts, fill=G.CORAL, outline=INK, width=int(2 * g.w))
    for t in (0.3, 0.62):
        yy = y - h * t
        ww = w * (1 - t)
        d.line([(cx - ww, yy), (cx + ww, yy)], fill=GOLD, width=int(3.5 * g.w))
    _ell(d, cx, y - h, 4 * g.u, 4 * g.u, GOLD, INK, 1.6 * g.w)


def hat_crown(d, g):
    l, r, y = g.cx - 18 * g.u, g.cx + 18 * g.u, g.hat_y + 1 * g.u
    h = 16 * g.u
    pts = [(l, y), (l, y - h), (l + (r - l) * 0.25, y - h * 0.5), (g.cx, y - h * 1.15),
           (l + (r - l) * 0.75, y - h * 0.5), (r, y - h), (r, y)]
    d.polygon(pts, fill=GOLD, outline=INK, width=int(2 * g.w))
    for x in (l + 6 * g.u, g.cx, r - 6 * g.u):
        _ell(d, x, y - 4 * g.u, 2.2 * g.u, 2.2 * g.u, RED)


def hat_tophat(d, g):
    cx, y = g.cx, g.hat_y + 1 * g.u
    bw, cw, h = 26 * g.u, 15 * g.u, 30 * g.u
    grey = (54, 54, 66)
    d.rectangle([cx - cw, y - h, cx + cw, y], fill=grey, outline=INK, width=int(2 * g.w))
    d.rectangle([cx - cw, y - 9 * g.u, cx + cw, y - 4 * g.u], fill=RED)
    d.rounded_rectangle([cx - bw, y - 3 * g.u, cx + bw, y + 2 * g.u], radius=2 * g.u, fill=grey, outline=INK, width=int(2 * g.w))


def hat_graduate(d, g):
    """the mortarboard: the reward of the whole tutorial (challenge included);
    the engine lists it only once it is earned (Tutorial::allLearned)"""
    cx, y = g.cx, g.hat_y + 2 * g.u
    cloth = (48, 48, 64)
    cw = 17 * g.u
    d.rounded_rectangle([cx - cw, y - 9 * g.u, cx + cw, y + 2 * g.u], radius=2 * g.u, fill=cloth, outline=INK, width=int(2 * g.w))
    # the board: a flat square seen from the front and a little above
    bw, bh, top = 31 * g.u, 7 * g.u, y - 10 * g.u
    d.polygon([(cx - bw, top), (cx, top - bh), (cx + bw, top), (cx, top + bh)], fill=cloth, outline=INK, width=int(2 * g.w))
    # the button and the tassel hanging off the right corner
    tx = cx + bw * 0.8
    d.line([(cx, top), (tx, top + bh * 0.2)], fill=GOLD, width=int(2.6 * g.w))
    d.line([(tx, top + bh * 0.2), (tx, top + 14 * g.u)], fill=GOLD, width=int(2.6 * g.w))
    d.rounded_rectangle([tx - 2.6 * g.u, top + 12 * g.u, tx + 2.6 * g.u, top + 20 * g.u], radius=1.2 * g.u,
                        fill=GOLD, outline=INK, width=int(1.3 * g.w))
    _ell(d, cx, top, 2.6 * g.u, 2 * g.u, GOLD, INK, 1.3 * g.w)


def hat_headband(d, g):
    y = g.hat_y + 9 * g.u
    d.rounded_rectangle([g.head_l - 3 * g.u, y - 4 * g.u, g.head_r + 3 * g.u, y + 4 * g.u], radius=3 * g.u,
                        fill=RED, outline=INK, width=int(2 * g.w))
    d.line([(g.head_l, y), (g.head_r, y)], fill=WHITE, width=int(2 * g.w))


# ---------------------------------------------------------------- extra ---
def extra_glasses(d, g):
    r = g.eye_w * 1.9
    for cx, cy in _eye_centres(g):
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=INK, width=int(2.4 * g.w))
    (lx, ly), (rx, ry) = _eye_centres(g)
    d.line([(lx + r, ly), (rx - r, ry)], fill=INK, width=int(2.4 * g.w))


def extra_sunglasses(d, g):
    (lx, ly), (rx, ry) = _eye_centres(g)
    r = g.eye_w * 1.8
    for cx, cy in ((lx, ly), (rx, ry)):
        d.rounded_rectangle([cx - r, cy - r * 0.8, cx + r, cy + r * 0.8], radius=r * 0.5, fill=(40, 44, 60), outline=INK, width=int(2 * g.w))
        d.line([(cx - r * 0.5, cy - r * 0.3), (cx - r * 0.1, cy - r * 0.6)], fill=(170, 190, 230), width=int(2 * g.w))
    d.line([(lx + r, ly - r * 0.3), (rx - r, ry - r * 0.3)], fill=INK, width=int(2.6 * g.w))


def extra_moustache(d, g):
    y = (g.nose_y + g.mouth_y) / 2 + 1 * g.u
    for sx in (-1, 1):
        cx = g.cx + sx * 6 * g.u
        _ell(d, cx, y, 7 * g.u, 3.4 * g.u, BROWN, INK, 1.4 * g.w)
        _ell(d, g.cx + sx * 13 * g.u, y - 2.5 * g.u, 2.6 * g.u, 2.6 * g.u, BROWN, INK, 1.4 * g.w)


def extra_blush(d, g):
    for sx in (-1, 1):
        _ell(d, g.cx + sx * g.eye_gap * 1.85, g.eye_y + g.eye_h * 1.45, 5.5 * g.u, 3 * g.u, PINK)


def extra_bowtie(d, g):
    y = g.mouth_y + 16 * g.u
    cx = g.cx
    w, h = 11 * g.u, 6 * g.u
    d.polygon([(cx, y), (cx - w, y - h), (cx - w, y + h)], fill=RED, outline=INK, width=int(1.8 * g.w))
    d.polygon([(cx, y), (cx + w, y - h), (cx + w, y + h)], fill=RED, outline=INK, width=int(1.8 * g.w))
    _ell(d, cx, y, 2.8 * g.u, 2.8 * g.u, RED, INK, 1.6 * g.w)


PARTS: Dict[str, Dict[str, Callable]] = {
    "eyes": {"round": eyes_round, "big": eyes_big, "happy": eyes_happy, "angry": eyes_angry,
             "sleepy": eyes_sleepy, "wink": eyes_wink, "dizzy": eyes_dizzy},
    "nose": {"dot": nose_dot, "clown": nose_clown, "pig": nose_pig},
    "mouth": {"smile": mouth_smile, "grin": mouth_grin, "surprised": mouth_surprised,
              "flat": mouth_flat, "tongue": mouth_tongue, "fangs": mouth_fangs},
    "extra": {"glasses": extra_glasses, "sunglasses": extra_sunglasses, "moustache": extra_moustache,
              "blush": extra_blush, "bowtie": extra_bowtie},
    "hat": {"cap": hat_cap, "beanie": hat_beanie, "party": hat_party, "crown": hat_crown,
            "tophat": hat_tophat, "headband": hat_headband, "graduate": hat_graduate},
}


def render(category: str, name: str, frame: int, geo: Geo | None = None) -> Image.Image:
    geo = geo or Geo(frame)
    img = Image.new("RGB", (CW * K, CH * K), (0, 0, 0))
    PARTS[category][name](ImageDraw.Draw(img), geo)
    return G.downsample(img, (CW, CH))


def render_pixel(category: str, name: str, geo: Geo, k: int = 3, colors: int = 8) -> Image.Image:
    """Pixel-art version: k x k cells aligned with the blob body grid, coverage
    taken from a mask (dark strokes must not vanish), hard edges, few colours."""
    import numpy as np
    gw, gh = math.ceil(CW / k), math.ceil(CH / k)
    img = Image.new("RGB", (gw * k * K, gh * k * K), (0, 0, 0))
    PARTS[category][name](ImageDraw.Draw(img), geo)
    hi = np.asarray(img).astype(float)
    cov = (hi.max(axis=2) > 0).astype(float)
    # average colour of the covered sub-pixels of every cell
    cell = k * K
    cov_c = cov.reshape(gh, cell, gw, cell).mean(axis=(1, 3))
    col_c = (hi * cov[..., None]).reshape(gh, cell, gw, cell, 3).sum(axis=(1, 3))
    col_c /= np.maximum(cov.reshape(gh, cell, gw, cell).sum(axis=(1, 3)), 1)[..., None]
    small = Image.fromarray(col_c.clip(0, 255).astype(np.uint8), "RGB")
    q = np.asarray(small.quantize(colors=colors, method=Image.MEDIANCUT, dither=Image.NONE).convert("RGB")).copy()
    on = cov_c > 0.35
    q[(q.sum(axis=2) == 0) & on] = DARK
    q[~on] = 0
    out = Image.fromarray(q.astype(np.uint8), "RGB").resize((gw * k, gh * k), Image.NEAREST)
    return out.crop((0, 0, CW, CH))


def generate_all(write: Callable[[str, Image.Image], None], pixel: bool = False):
    """write(path, image) for every part and frame (flat, or pixel art)."""
    geos = {f: Geo(f, bold=2.2 if pixel else 1.0) for f in range(1, 6)}
    for cat, names in PARTS.items():
        for name in names:
            for f in range(1, 6):
                img = render_pixel(cat, name, geos[f]) if pixel else render(cat, name, f, geos[f])
                write(f"gfx/blob/{cat}_{name}_{f}.bmp", img)
