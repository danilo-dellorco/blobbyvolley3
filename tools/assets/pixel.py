"""Retro pixel-art graphic style for Blobby Volley Enhanced.

Builds themes/pixel.zip: the same file names as the base (flat) data, so the
engine's GraphicStyle mounts it in front and every sprite/background is
replaced. Engine constraints are the ones documented in generate.py.

Design rules:
  * every asset lives on a coarse grid (x2 .. x4) and is upscaled with
    nearest neighbour -> crisp square pixels, no antialiasing;
  * small, per-asset palettes (gradients turn into retro colour bands);
  * hand-made 5x7 bitmap font with outline and two-tone fill;
  * geometry identical to the flat style (pole, floor, blob silhouettes).

Usage: python -I tools/assets/pixel.py --out assets/themes/pixel.zip
"""
from __future__ import annotations

import argparse
import io
import math
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))  # sibling module, also under python -I
import generate as G  # noqa: E402

KEY = (0, 0, 0)

# ------------------------------------------------------------------ palette ---
P_INK = (24, 20, 44)
P_INK2 = (52, 46, 90)
P_GOLD_LT = (255, 236, 140)
P_GOLD = (255, 196, 64)
P_GOLD_DK = (214, 128, 40)
P_WHITE = (248, 246, 236)
P_CORAL = (240, 92, 84)
P_BLUE = (64, 140, 230)


# ------------------------------------------------------------------ helpers ---
def up(img: Image.Image, k: int) -> Image.Image:
    return img.resize((img.width * k, img.height * k), Image.NEAREST)


def fit(img: Image.Image, size) -> Image.Image:
    """crop/pad (top-left anchored) to an exact size on the black key."""
    out = Image.new("RGB", size, KEY)
    out.paste(img.crop((0, 0, min(img.width, size[0]), min(img.height, size[1]))), (0, 0))
    return out


def quantize(img: Image.Image, colors: int) -> Image.Image:
    return img.convert("RGB").quantize(colors=colors, method=Image.MEDIANCUT, dither=Image.NONE).convert("RGB")


def pixelize_sprite(img: Image.Image, k: int, colors: int = 12, size=None) -> Image.Image:
    """Antialiased sprite on black -> k-times coarser pixel sprite, upscaled back.
    Pixels with < ~50% coverage become transparent; opaque pixels never turn
    into the colour key."""
    w, h = img.size
    sw, sh = max(1, round(w / k)), max(1, round(h / k))
    small = img.convert("RGB").resize((sw, sh), Image.BOX)
    arr = np.asarray(small).astype(int)
    # coverage estimate: compare against the same sprite with a white background
    mask = arr.max(axis=2) > 22
    q = np.asarray(quantize(small, colors)).copy()
    black = (q.sum(axis=2) == 0) & mask
    q[black] = P_INK
    q[~mask] = KEY
    out = up(Image.fromarray(q.astype(np.uint8), "RGB"), k)
    return fit(out, size or (w, h))


def save(zf: zipfile.ZipFile, name: str, img: Image.Image, mode="RGB"):
    img = img.convert("RGB")
    if mode == "P":
        img = img.quantize(colors=256, method=Image.MEDIANCUT, dither=Image.NONE)
    buf = io.BytesIO()
    img.save(buf, format="BMP")
    zf.writestr(name, buf.getvalue())


# ===================================================================== FONT ===
# 5x7 glyphs; optional row "^" (accent row above) and "_" (descender below).
GLYPHS = {
    "0": [".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."],
    "1": ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "2": [".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"],
    "3": ["####.", "....#", "....#", ".###.", "....#", "....#", "####."],
    "4": ["...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."],
    "5": ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
    "6": ["..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."],
    "7": ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
    "8": [".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."],
    "9": [".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."],
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    "C": [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
    "D": ["###..", "#..#.", "#...#", "#...#", "#...#", "#..#.", "###.."],
    "E": ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
    "F": ["#####", "#....", "#....", "####.", "#....", "#....", "#...."],
    "G": [".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"],
    "H": ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "I": [".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "J": ["..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."],
    "K": ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    "L": ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
    "M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    "N": ["#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#"],
    "O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "P": ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    "Q": [".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
    "R": ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
    "S": [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
    "T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "V": ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
    "W": ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."],
    "X": ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    "Z": ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
    ".": [".....", ".....", ".....", ".....", ".....", ".##..", ".##.."],
    ",": [".....", ".....", ".....", ".....", ".....", ".##..", ".##..", "_.#..."],
    "(": ["...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."],
    ")": [".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."],
    "?": [".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."],
    "'": ["..#..", "..#..", ".#...", ".....", ".....", ".....", "....."],
    ":": [".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."],
    ";": [".....", ".##..", ".##..", ".....", ".....", ".##..", ".##..", "_.#..."],
    "/": ["....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."],
    "_": [".....", ".....", ".....", ".....", ".....", ".....", "#####"],
    "-": [".....", ".....", ".....", "####.", ".....", ".....", "....."],
    "%": ["##..#", "##..#", "...#.", "..#..", ".#...", "#..##", "#..##"],
    "+": [".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."],
    "!": ["..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."],
    "Ì": [".#...", "..#..", ".###.", "..#..", "..#..", "..#..", ".###."],
    "¿": ["..#..", ".....", "..#..", ".#...", "#....", "#...#", ".###."],
    "ß": [".##..", "#..#.", "#..#.", "#.##.", "#...#", "#...#", "#.##."],
    # umlauts fit in the 7 rows (the big in-game font has no room above)
    "Ä": [".#.#.", ".....", ".###.", "#...#", "#####", "#...#", "#...#"],
    "Ö": [".#.#.", ".....", ".###.", "#...#", "#...#", "#...#", ".###."],
    "Ü": [".#.#.", ".....", "#...#", "#...#", "#...#", "#...#", ".###."],
}


def glyph_grid(ch: str):
    """-> 10x5 bool grid: row 0 accent, rows 1..7 body, row 8 spare, row 9 descender."""
    grid = np.zeros((10, 5), bool)
    body = 1
    for row in GLYPHS[ch]:
        if row.startswith("^"):
            grid[0] = [c == "#" for c in row[1:]]
        elif row.startswith("_"):
            grid[9] = [c == "#" for c in row[1:]]
        else:
            grid[body] = [c == "#" for c in row]
            body += 1
    return grid


def render_glyph(grid: np.ndarray, scale: int, fill_top, fill_bot, outline=P_INK, shadow=True, pad=1):
    """Draw a bool grid as pixel text: outline 1 unit, optional drop shadow 1 unit."""
    h, w = grid.shape
    H, W = h + 2 * pad + (1 if shadow else 0), w + 2 * pad + (1 if shadow else 0)
    canvas = np.zeros((H, W, 3), np.uint8)
    g = np.zeros((H, W), bool)
    g[pad:pad + h, pad:pad + w] = grid
    dil = g.copy()
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            dil |= np.roll(np.roll(g, dy, 0), dx, 1)
    if shadow:
        sh = np.roll(np.roll(dil, 1, 0), 1, 1)
        canvas[sh] = P_INK2
    canvas[dil] = outline
    rows = np.arange(H)[:, None].repeat(W, 1)
    split = pad + int(h * 0.45)
    canvas[g & (rows < split)] = fill_top
    canvas[g & (rows >= split)] = fill_bot
    return up(Image.fromarray(canvas, "RGB"), scale)


def font_cell(ch: str) -> Image.Image:
    """24x24 cell: 5x7 glyph at 3 px per pixel (15x21) + 1 px outline.
    Body rows start at y=1, so a capital spans y 0..22 with its outline;
    descenders (, ;) use the last row."""
    cell = np.zeros((24, 24, 3), np.uint8)
    if ch == " ":
        return Image.fromarray(cell, "RGB")
    grid = glyph_grid(ch)
    body = grid[1:8]
    big = np.zeros((24, 24), bool)
    x0 = (24 - 15) // 2
    big[1:22, x0:x0 + 15] = np.kron(body, np.ones((3, 3), bool))
    if grid[9].any():  # descender: 2 px below the body
        big[22:24, x0:x0 + 15] |= np.kron(grid[9][None, :], np.ones((2, 3), bool))
    dil = big.copy()
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            sh = np.zeros_like(big)
            sh[max(dy, 0):24 + min(dy, 0), max(dx, 0):24 + min(dx, 0)] =                 big[max(-dy, 0):24 + min(-dy, 0), max(-dx, 0):24 + min(-dx, 0)]
            dil |= sh
    cell[dil] = P_INK
    rows = np.arange(24)[:, None].repeat(24, 1)
    cell[big & (rows < 10)] = P_GOLD_LT
    cell[big & (rows >= 10)] = P_GOLD
    return Image.fromarray(cell, "RGB")


def make_font(zf):
    for idx, ch in G.FONT_CHARS.items():
        save(zf, f"gfx/font{idx:02d}.bmp", font_cell(ch.upper() if ch != "ß" else ch))
    # 57 (eye) and 58 (lock) are UI icons, pixelized from the flat ones
    for idx, fn in {57: G._eye, 58: G._lock}.items():
        save(zf, f"gfx/font{idx:02d}.bmp", pixelize_sprite(G._icon(fn), 2, colors=6))


# ===================================================================== BALL ===
def render_pixel_ball(n: int, spin: float, pattern: str = "default") -> Image.Image:
    """n x n ball, no antialiasing, few colours."""
    img = G.render_ball(n, spin, outline=1.2 / (n / 2), ss=1, pattern=pattern)
    arr = np.asarray(img).copy()
    yy, xx = np.mgrid[0:n, 0:n]
    r = (n - 1) / 2
    inside = (xx - r) ** 2 + (yy - r) ** 2 <= (r + 0.35) ** 2
    q = np.asarray(quantize(Image.fromarray(arr), 9)).copy()
    q[(q.sum(axis=2) == 0) & inside] = P_INK
    q[~inside] = KEY
    return Image.fromarray(q.astype(np.uint8), "RGB")


def make_balls(zf):
    for name in G.BALL_PATTERNS:
        for i in range(16):
            save(zf, G.ball_file(name, i + 1), up(render_pixel_ball(32, -i * 2 * math.pi / 16, name), 4))


# ===================================================================== BLOB ===
def make_blobs(zf):
    k = 3
    for i in range(1, 6):
        src = Image.open(G.MASK_DIR / f"blobbym{i}.bmp").convert("L")
        w, h = src.size
        gw, gh = math.ceil(w / k), math.ceil(h / k)
        m = src.point(lambda x: 255 if x > 8 else 0).resize((gw, gh), Image.BOX)
        mask = np.asarray(m) > 110
        ys, xs = np.nonzero(mask)
        x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
        bw, bh = x1 - x0 + 1, y1 - y0 + 1

        g = np.zeros((gh, gw), np.uint8)
        g[mask] = 228
        # crescent shadow (bottom-right), 2 cells deep
        sh = mask & ~np.roll(np.roll(mask, -2, 1), -2, 0)
        g[sh] = 176
        # highlight: small block top-left + 1 sparkle
        hx, hy = x0 + int(bw * 0.25), y0 + int(bh * 0.18)
        g[hy:hy + 2, hx:hx + 3][mask[hy:hy + 2, hx:hx + 3]] = 255
        if mask[hy - 1, hx + 4]:
            g[hy - 1, hx + 4] = 255
        # no eyes: the face is a customisable overlay (blobparts.py)
        # outline: mask cells with an empty 4-neighbour
        edge = mask & ~(np.roll(mask, 1, 0) & np.roll(mask, -1, 0) & np.roll(mask, 1, 1) & np.roll(mask, -1, 1))
        g[edge] = 86
        g[~mask] = 0
        rgb = Image.fromarray(np.stack([g] * 3, -1), "RGB")
        save(zf, f"gfx/blobbym{i}.bmp", fit(up(rgb, k), (w, h)), mode="P")


def make_blobparts(zf):
    import blobparts
    blobparts.generate_all(lambda path, img: save(zf, path, img), pixel=True)


def make_menu_icons(zf):
    for kind in G.MENU_IDS:
        save(zf, f"gfx/menu_{kind}.bmp", pixelize_sprite(G._menu_icon(kind), 3, colors=8))
    save(zf, "gfx/menu_tile.bmp", pixel_tile(224, 136, 4))


def pixel_tile(w: int, h: int, k: int) -> Image.Image:
    """menu panel of the pixel style: stepped corners, 1 px ink rim, flat
    fill and a gold foot, drawn on a w/k x h/k grid and scaled up"""
    gw, gh = w // k, h // k
    a = np.zeros((gh, gw, 3), np.uint8)
    a[...] = KEY
    cut = (3, 2, 1)   # corner steps: pixels cut from the first rows
    for y in range(gh):
        inset = cut[y] if y < len(cut) else (cut[gh - 1 - y] if gh - 1 - y < len(cut) else 0)
        a[y, inset:gw - inset] = P_INK
    for y in range(1, gh - 1):
        inset = cut[y - 1] if y - 1 < len(cut) else (cut[gh - 2 - y] if gh - 2 - y < len(cut) else 0)
        a[y, inset + 1:gw - inset - 1] = (52, 62, 102)
    a[gh - 4:gh - 2, 3:gw - 3] = P_GOLD
    return up(Image.fromarray(a, "RGB"), k)


def make_guide(zf):
    out = G.ROOT / "assets"
    for name, fn in G.GUIDE_PAGES.items():
        save(zf, f"gfx/guide_{name}.bmp", pixelize_sprite(fn(out), 2, colors=24))


def make_ability_icons(zf):
    for i in range(16):
        save(zf, G.HEAVY_BALL_FILE.format(i + 1), up(render_pixel_ball(32, -i * 2 * math.pi / 16, "steel"), 4))
    for kind in G.ABILITY_IDS:
        save(zf, f"gfx/ability_{kind}.bmp", pixelize_sprite(G._ability_icon(kind), 3, colors=8))


P_GOLD_DEEP = (130, 72, 24)


def pixel_coin(face: str, n: int = 32) -> np.ndarray:
    """the toss coin drawn on an n x n grid (same layout as generate._coin)"""
    yy, xx = np.mgrid[0:n, 0:n].astype(float)
    dx, dy = xx + 0.5 - n / 2, yy + 0.5 - n / 2
    r = np.sqrt(dx * dx + dy * dy) / (n / 2)
    out = np.zeros((n, n, 3), np.uint8)
    if face == "edge":
        out[:] = np.where((xx % 2 == 0)[..., None], P_GOLD_DK, P_GOLD_DEEP)
        out[r > 0.9] = P_INK
        out[r > 1.0] = KEY
        return out
    lit = (dx + dy) < 0
    out[:] = P_GOLD
    out[(r > 0.8) & lit] = P_GOLD_LT
    out[(r > 0.8) & ~lit] = P_GOLD_DK
    out[(r > 0.72) & (r <= 0.8)] = P_GOLD_DEEP
    # a light band across the top left of the field
    band = (r <= 0.72) & (dx + dy < -n * 0.42)
    out[band] = P_GOLD_LT
    out[r > 0.9] = P_INK
    out[r > 1.0] = KEY

    if face == "blob":
        box = 18
        lum, mask = G._coin_motif(face, box * 8)
        m = np.asarray(Image.fromarray(mask.astype(np.uint8) * 255).resize((box, box), Image.BOX)) > 110
        lum = np.asarray(Image.fromarray((lum * 255).astype(np.uint8)).resize((box, box), Image.BOX)) / 255
        light = m & (lum > 0.8)
    else:
        # a volleyball: round, three curved seams
        box = 16
        img = Image.new("L", (box, box), 0)
        d = ImageDraw.Draw(img)
        d.ellipse((0, 0, box - 1, box - 1), fill=255)
        m = np.asarray(img) > 0
        seams = Image.new("L", (box, box), 0)
        sd = ImageDraw.Draw(seams)
        sd.arc((-9, 3, 9, 21), 270, 360, fill=255)
        sd.arc((5, -12, 25, 8), 90, 180, fill=255)
        sd.arc((3, 7, 23, 27), 180, 270, fill=255)
        seam = np.asarray(seams) > 0
        yy2, xx2 = np.mgrid[0:box, 0:box]
        light = m & ~seam & ((xx2 + yy2) < box * 0.9)
    o = (n - box) // 2
    oy = o + (1 if face == "blob" else 0)

    def place(mm, d=0):
        full = np.zeros((n, n), bool)
        full[oy + d:oy + d + box, o + d:o + d + box] = mm
        return full

    out[place(m, 1)] = P_GOLD_DEEP
    full = place(m)
    edge = full & ~(np.roll(full, 1, 0) & np.roll(full, -1, 0) & np.roll(full, 1, 1) & np.roll(full, -1, 1))
    out[full] = P_GOLD
    out[place(light)] = P_GOLD_LT
    out[edge] = P_GOLD_DK
    if face == "blob":
        ys, xs = np.nonzero(m)
        cx, top, h = (xs.min() + xs.max()) / 2, ys.min(), ys.max() - ys.min()
        ey = oy + int(top + h * 0.36)
        for ex in (cx - 2.5, cx + 2.5):
            x = o + int(round(ex))
            out[ey:ey + 3, x] = P_INK
    else:
        out[place(seam & m)] = P_GOLD_DK
    # glint
    gx, gy = int(n * 0.22), int(n * 0.22)
    for ddx, ddy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)):
        out[gy + ddy, gx + ddx] = P_WHITE
    return out


def make_coins(zf):
    for face in G.COIN_FACES:
        save(zf, G.COIN_FILE.format(face), up(Image.fromarray(pixel_coin(face), "RGB"), 4))


def make_shadows(zf):
    for i, box in enumerate(G.SHADOW_BOXES, start=1):
        small = Image.new("RGB", (32, 8), KEY)
        b = [v / 4 for v in box]
        ImageDraw.Draw(small).ellipse([b[0], b[1], b[2] - 1, b[3] - 1], fill=G.SHADOW_COL)
        save(zf, f"gfx/sch1{i}.bmp", up(small, 4))
    small = Image.new("RGB", (23, 6), KEY)
    ImageDraw.Draw(small).ellipse([0, 0, 22, 5], fill=G.SHADOW_COL)
    save(zf, "gfx/schball.bmp", fit(up(small, 3), (69, 17)))


# ======================================================================= UI ===
ICONS = {
    "arrow": ["....#.....", "...##.....", "..###.....", ".#########", "##########",
              ".#########", "..###.....", "...##.....", "....#....."],
    "play": ["##.......", "####.....", "######...", "########.", "#########",
             "########.", "######...", "####.....", "##......."],
    "pause": ["###..###"] * 9,
    "fast": ["#....#....", "##...##...", "###..###..", "####.####.", "##########",
             "####.####.", "###..###..", "##...##...", "#....#...."],
}


def icon_grid(name, flip=False):
    rows = ICONS[name]
    g = np.array([[c == "#" for c in r] for r in rows], bool)
    return g[:, ::-1] if flip else g


def icon_cell(grid, light, base, size=(24, 24)):
    img = render_glyph(grid, 2, light, base, shadow=False)
    cell = Image.new("RGB", size, KEY)
    cell.paste(img, ((size[0] - img.width) // 2, (size[1] - img.height) // 2))
    return cell


def make_ui(zf):
    left = icon_cell(icon_grid("arrow"), P_GOLD_LT, P_GOLD)
    arrows = {"links": left, "rechts": left.transpose(Image.FLIP_LEFT_RIGHT),
              "oben": left.transpose(Image.ROTATE_270), "unten": left.transpose(Image.ROTATE_90)}
    for name, img in arrows.items():
        save(zf, f"gfx/pfeil_{name}.bmp", img, mode="P")
    save(zf, "gfx/btn_play.bmp", icon_cell(icon_grid("play"), P_GOLD_LT, P_GOLD))
    save(zf, "gfx/btn_pause.bmp", icon_cell(icon_grid("pause"), P_GOLD_LT, P_GOLD))
    save(zf, "gfx/btn_fast.bmp", icon_cell(icon_grid("fast"), (255, 160, 150), P_CORAL))
    save(zf, "gfx/btn_slow.bmp", icon_cell(icon_grid("fast", flip=True), (150, 200, 255), P_BLUE))
    # scrollbar knob 22x24: rounded block with three grip lines
    g = np.ones((10, 9), bool)
    g[0, 0] = g[0, -1] = g[-1, 0] = g[-1, -1] = False
    knob = render_glyph(g, 2, P_GOLD_LT, P_GOLD, shadow=False)
    arr = np.asarray(knob).copy()
    for row in (8, 12, 16):
        arr[row:row + 2, 8:arr.shape[1] - 8] = P_GOLD_DK
    cell = Image.new("RGB", (22, 24), KEY)
    k = Image.fromarray(arr, "RGB")
    cell.paste(k, ((22 - k.width) // 2, 0))
    save(zf, "gfx/scrollbar.bmp", cell)


def make_trophy(zf):
    tmp = Path(__file__).resolve().parent / "_pixel_tmp"
    G.make_trophy(tmp)
    img = Image.open(tmp / "gfx" / "pokal.bmp").convert("RGB")
    save(zf, "gfx/pokal.bmp", pixelize_sprite(img, 4, colors=10))
    (tmp / "gfx" / "pokal.bmp").unlink()
    (tmp / "gfx").rmdir()
    tmp.rmdir()


# ==================================================================== TITLE ===
def word_grid(text: str) -> np.ndarray:
    grids = [glyph_grid(c) for c in text]
    w = sum(g.shape[1] for g in grids) + (len(grids) - 1)
    out = np.zeros((10, w), bool)
    x = 0
    for g in grids:
        out[:, x:x + g.shape[1]] = g
        x += g.shape[1] + 1
    return out[1:8]  # body rows only


def make_title(zf):
    W, H, u = 426, 246, 3  # 1 unit = 3 px
    gw, gh = W // u, H // u
    canvas = Image.new("RGB", (W, H), KEY)

    F = 3 * u  # one font pixel = 9 px; outline and shadow are one font pixel too
    top = render_glyph(word_grid("BLOBBY"), F, P_GOLD_LT, P_GOLD)
    bot = render_glyph(word_grid("VOLLEY"), F, P_WHITE, (210, 214, 230))

    # badge "3": pixel circle
    d = 19
    yy, xx = np.mgrid[0:d, 0:d]
    c = (d - 1) / 2
    disc = (xx - c) ** 2 + (yy - c) ** 2 <= (c + 0.3) ** 2
    ring = disc & ((xx - c) ** 2 + (yy - c) ** 2 > (c - 1.2) ** 2)
    badge = np.zeros((d + 1, d + 1, 3), np.uint8)
    sh = np.zeros((d + 1, d + 1), bool)
    sh[1:, 1:] = disc
    badge[sh] = P_INK2
    badge[:d, :d][disc] = P_CORAL
    badge[:d, :d][ring] = P_INK
    two = glyph_grid("3")[1:8]
    two = np.kron(two, np.ones((2, 2), bool))
    ty, tx = (d - two.shape[0]) // 2, (d - two.shape[1]) // 2
    badge[ty:ty + two.shape[0], tx:tx + two.shape[1]][two] = P_WHITE
    badge_img = up(Image.fromarray(badge, "RGB"), u)

    gap = 2 * u
    row1 = top.width + gap + badge_img.width
    y1 = 4 * u
    canvas.paste(top, ((W - row1) // 2, y1))
    canvas.paste(badge_img, ((W - row1) // 2 + top.width + gap, y1 + (top.height - badge_img.height) // 2),
                 Image.fromarray((np.asarray(badge_img).sum(axis=2) > 0).astype(np.uint8) * 255))
    y2 = y1 + top.height + 1 * u
    x2 = (W - bot.width) // 2
    canvas.paste(bot, (x2, y2))

    # ball over the O of VOLLEY (second glyph: pad 1 + 5 cols + 1 gap)
    o_x = x2 + F * (1 + 6)
    o_w = 5 * F
    ball = up(render_pixel_ball(7 * F // u, 0.3), u)  # as tall as the letters
    by = y2 + F + (7 * F - ball.height) // 2
    m = Image.fromarray((np.asarray(ball).sum(axis=2) > 0).astype(np.uint8) * 255)
    canvas.paste(ball, (o_x + (o_w - ball.width) // 2, by), m)
    save(zf, "gfx/titel.bmp", canvas)


# ============================================================== BACKGROUNDS ===
PW, PH = G.BW // 4, G.BH // 4  # pixel grid of the backgrounds (x4 = 1400x600)
PX = G.OX // 4                 # frame x 0 on the pixel grid


def pixel_pole(img: np.ndarray, style):
    col = style["col"][:3]
    dk = style["col_dk"][:3]
    stripe = style["stripe"][:3] if style["stripe"] else None
    sh = style["shadow"]
    # floor shadow: 1px-wide stepped diagonal band to the upper right
    for i in range(0, 38):
        y = PH - 1 - i
        x = PX + 102 + int(i * 0.8)
        if 0 <= y < PH and x + 2 < PW:
            a = sh[3] / 255
            img[y, x:x + 3] = (img[y, x:x + 3] * (1 - a) + np.array(sh[:3]) * a).astype(np.uint8)
    top = 69
    x0 = PX + 98  # frame x 392..408
    img[top + 1:, x0] = P_INK
    img[top + 1:, x0 + 3] = P_INK
    img[top, x0 + 1:x0 + 3] = P_INK
    img[top + 1:, x0 + 1] = col
    img[top + 1:, x0 + 2] = dk
    if stripe:
        for y in range(75, PH, 11):
            img[y:y + 4, x0 + 1] = stripe
            img[y:y + 4, x0 + 2] = G.mix(stripe, P_INK, 0.25)
    img[top + 2:top + 3, x0 + 1] = G.mix(col, (255, 255, 255), 0.5)


def make_backgrounds(zf):
    G.Scene.DRAW_POLE = False
    try:
        for name, fn in G.BACKGROUNDS.items():
            scene = fn()
            hi = scene.img.convert("RGB")
            small = hi.resize((PW, PH), Image.BOX)
            small = quantize(small, 22)
            arr = np.asarray(small).copy()
            if getattr(scene, "pole_style", None):
                pixel_pole(arr, scene.pole_style)
            save(zf, f"backgrounds/{name}", up(Image.fromarray(arr, "RGB"), 4))
    finally:
        G.Scene.DRAW_POLE = True


# ===================================================================== MAIN ===
STEPS = ("balls", "blobs", "blobparts", "ability_icons", "menu_icons", "guide", "shadows", "font", "ui",
         "trophy", "title", "coins", "backgrounds")


def build(out: Path, only=None):
    out.parent.mkdir(parents=True, exist_ok=True)
    steps = [s for s in STEPS if not only or s in only]
    old = {}
    if only and out.exists():
        # partial build: keep the other entries of the existing archive
        with zipfile.ZipFile(out) as zin:
            old = {n: zin.read(n) for n in zin.namelist()}
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for step in steps:
            print(f"  pixel: {step}")
            globals()[f"make_{step}"](zf)
        fresh = set(zf.namelist())
        for n, data in old.items():
            if n not in fresh:
                zf.writestr(n, data)
    out.write_bytes(buf.getvalue())
    print(f"  -> {out} ({out.stat().st_size / 1e6:.1f} MB)")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=G.ROOT / "assets" / "themes" / "pixel.zip")
    ap.add_argument("--only", nargs="*", choices=STEPS, help="rebuild only these parts")
    a = ap.parse_args()
    build(a.out, a.only)
