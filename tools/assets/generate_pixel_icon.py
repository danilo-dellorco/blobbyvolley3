"""Pixel-art launcher icon generator for Blobby Volley 3.
Generates all Android adaptive icon densities, legacy squircle/round icons,
Android 13+ Material You monochrome themed icons, and in-game/store icons.
"""
from pathlib import Path
import math
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
RES = ROOT / "android" / "app" / "src" / "main" / "res"
ASSETS = ROOT / "assets"
ART = ROOT / "art"

W, H = 54, 54

P_INK = (24, 20, 44)
P_BLUE_DK = (24, 64, 150)
P_BLUE = (50, 132, 238)
P_BLUE_LT = (130, 205, 255)
P_WHITE = (255, 255, 255)
P_GOLD = (255, 196, 56)
P_GOLD_LT = (255, 232, 140)
P_GOLD_DK = (212, 130, 36)
P_CORAL = (246, 94, 84)


def generate_pixel_layers():
    # 1. Background (54x54)
    bg = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    bd = ImageDraw.Draw(bg)

    sky_bands = [
        (0, 9, (26, 22, 58)),
        (10, 17, (40, 52, 120)),
        (18, 24, (54, 120, 224)),
        (25, 30, (246, 134, 100)),
        (31, 35, (255, 204, 76)),
    ]
    for y0, y1, col in sky_bands:
        bd.rectangle([0, y0, W - 1, y1], fill=col)

    # Checkerboard dither between color bands
    for x in range(W):
        if (x + 24) % 2 == 0:
            bd.point((x, 24), fill=(246, 134, 100))
        if (x + 30) % 2 == 0:
            bd.point((x, 30), fill=(255, 204, 76))

    # Beach volleyball court (sand)
    for x in range(W):
        sy = 36 + int(math.sin(x / W * math.pi) * 1.5)
        for y in range(sy, 44):
            bd.point((x, y), fill=P_GOLD)
        for y in range(44, H):
            bd.point((x, y), fill=P_GOLD_DK)
        if (x + sy) % 2 == 0:
            bd.point((x, sy), fill=P_GOLD_LT)
        if (x + 44) % 2 == 0:
            bd.point((x, 44), fill=P_GOLD)

    # 2. Foreground (Blobby + Ball + Action sparkles)
    fg = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    fd = ImageDraw.Draw(fg)

    # 15 wide x 15 high blob silhouette
    blob_map = [
        ".....#####.....",
        "...#########...",
        "..###########..",
        ".#############.",
        ".#############.",
        "###############",
        "###############",
        "###############",
        "###############",
        "###############",
        "###############",
        ".#############.",
        "..###########..",
        "...#########...",
        ".....#####.....",
    ]
    bx0, by0 = 17, 23
    bw, bh = len(blob_map[0]), len(blob_map)

    # Ground shadow
    for sx in range(bx0 + 2, bx0 + bw - 2):
        fd.point((sx, by0 + bh), fill=(18, 16, 36, 150))
        fd.point((sx, by0 + bh + 1), fill=(18, 16, 36, 90))

    # Blob body pixels
    for r, row in enumerate(blob_map):
        for c, ch in enumerate(row):
            if ch == '#':
                x, y = bx0 + c, by0 + r
                is_edge = (c == 0 or c == bw - 1 or r == 0 or r == bh - 1 or
                           row[max(0, c - 1)] == '.' or row[min(bw - 1, c + 1)] == '.' or
                           (r > 0 and blob_map[r - 1][c] == '.') or
                           (r < bh - 1 and blob_map[r + 1][c] == '.'))
                if is_edge:
                    fd.point((x, y), fill=P_INK)
                elif c < 5 and r < 5:
                    fd.point((x, y), fill=P_BLUE_LT)
                elif c > 9 or r > 9:
                    fd.point((x, y), fill=P_BLUE_DK)
                else:
                    fd.point((x, y), fill=P_BLUE)

    # Specular glint
    fd.point((bx0 + 4, by0 + 3), fill=P_WHITE)
    fd.point((bx0 + 5, by0 + 3), fill=P_WHITE)

    # Left eye
    fd.rectangle([bx0 + 5, by0 + 5, bx0 + 6, by0 + 7], fill=P_WHITE)
    fd.point((bx0 + 6, by0 + 5), fill=P_INK)
    fd.point((bx0 + 6, by0 + 6), fill=P_WHITE) # sparkle

    # Right eye
    fd.rectangle([bx0 + 9, by0 + 5, bx0 + 10, by0 + 7], fill=P_WHITE)
    fd.point((bx0 + 10, by0 + 5), fill=P_INK)
    fd.point((bx0 + 10, by0 + 6), fill=P_WHITE) # sparkle

    # Smile
    fd.point((bx0 + 7, by0 + 10), fill=P_INK)
    fd.point((bx0 + 8, by0 + 10), fill=P_INK)

    # 9 wide x 9 high volleyball
    ball_map = [
        "..#####..",
        ".#######.",
        "#########",
        "#########",
        "#########",
        "#########",
        "#########",
        ".#######.",
        "..#####..",
    ]
    vx0, vy0 = 26, 12
    bw_b, bh_b = len(ball_map[0]), len(ball_map)

    for r, row in enumerate(ball_map):
        for c, ch in enumerate(row):
            if ch == '#':
                x, y = vx0 + c, vy0 + r
                is_edge = (c == 0 or c == bw_b - 1 or r == 0 or r == bh_b - 1 or
                           row[max(0, c - 1)] == '.' or row[min(bw_b - 1, c + 1)] == '.' or
                           (r > 0 and ball_map[r - 1][c] == '.') or
                           (r < bh_b - 1 and ball_map[r + 1][c] == '.'))
                if is_edge:
                    fd.point((x, y), fill=P_INK)
                else:
                    diag = c - r
                    if diag < -1:
                        fd.point((x, y), fill=P_BLUE)
                    elif diag < 2:
                        fd.point((x, y), fill=P_WHITE)
                    else:
                        fd.point((x, y), fill=P_GOLD)

    # Ball seam line
    fd.point((vx0 + 3, vy0 + 3), fill=P_INK)
    fd.point((vx0 + 4, vy0 + 4), fill=P_INK)
    fd.point((vx0 + 5, vy0 + 5), fill=P_INK)

    # Action sparkles
    fd.point((vx0 + bw_b + 2, vy0 + 1), fill=P_GOLD_LT)
    fd.point((vx0 + bw_b + 3, vy0 + 1), fill=P_GOLD)
    fd.point((vx0 + bw_b + 2, vy0), fill=P_GOLD)
    fd.point((vx0 + bw_b + 2, vy0 + 2), fill=P_GOLD)

    fd.point((vx0 + bw_b + 1, vy0 + 5), fill=P_GOLD_LT)
    fd.point((vx0 + bw_b + 2, vy0 + 5), fill=P_GOLD)

    # 3. Monochrome icon (Android 13+ Themed Icon)
    mono = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    md = ImageDraw.Draw(mono)
    for r, row in enumerate(blob_map):
        for c, ch in enumerate(row):
            if ch == '#':
                md.point((bx0 + c, by0 + r), fill=(255, 255, 255, 255))
    # Eye cuts
    md.rectangle([bx0 + 5, by0 + 6, bx0 + 6, by0 + 7], fill=(0, 0, 0, 0))
    md.rectangle([bx0 + 9, by0 + 6, bx0 + 10, by0 + 7], fill=(0, 0, 0, 0))
    md.point((bx0 + 7, by0 + 10), fill=(0, 0, 0, 0))
    md.point((bx0 + 8, by0 + 10), fill=(0, 0, 0, 0))

    # Ball silhouette
    for r, row in enumerate(ball_map):
        for c, ch in enumerate(row):
            if ch == '#':
                md.point((vx0 + c, vy0 + r), fill=(255, 255, 255, 255))
    # Seam cuts
    md.point((vx0 + 3, vy0 + 3), fill=(0, 0, 0, 0))
    md.point((vx0 + 4, vy0 + 4), fill=(0, 0, 0, 0))
    md.point((vx0 + 5, vy0 + 5), fill=(0, 0, 0, 0))

    return bg, fg, mono


def make_all_icons():
    bg, fg, mono = generate_pixel_layers()
    comp = Image.alpha_composite(bg, fg)

    # Inset for 72/108 visible area (36x36 at 54 base, inset = 9px)
    vis_base = comp.crop((9, 9, 45, 45))

    def masked(img, shape):
        n = img.width * 4
        m = Image.new('L', (n, n), 0)
        d = ImageDraw.Draw(m)
        if shape == 'round':
            d.ellipse([0, 0, n - 1, n - 1], fill=255)
        else:
            d.rounded_rectangle([0, 0, n - 1, n - 1], radius=n * 0.22, fill=255)
        m = m.resize(img.size, Image.LANCZOS)
        o = img.copy()
        o.putalpha(m)
        return o

    # Save in-game assets
    vis_256 = vis_base.resize((256, 256), Image.NEAREST)
    vis_64 = vis_base.resize((64, 64), Image.NEAREST)
    vis_64.convert('RGB').save(ASSETS / 'Icon.bmp', format='BMP')
    vis_256.convert('RGB').save(ASSETS / 'Icon.jpg', quality=95)

    # Save art store assets
    comp.resize((512, 512), Image.NEAREST).save(ART / 'icon_512.png')
    comp.resize((1024, 1024), Image.NEAREST).save(ART / 'icon_1024.png')

    # Save all Android densities
    dens = {'mdpi': 1, 'hdpi': 1.5, 'xhdpi': 2, 'xxhdpi': 3, 'xxxhdpi': 4}
    for dname, k in dens.items():
        d = RES / f'mipmap-{dname}'
        d.mkdir(parents=True, exist_ok=True)
        a = int(108 * k)
        bg.resize((a, a), Image.NEAREST).save(d / 'ic_launcher_background.webp', lossless=True)
        fg.resize((a, a), Image.NEAREST).save(d / 'ic_launcher_foreground.webp', lossless=True)
        mono.resize((a, a), Image.NEAREST).save(d / 'ic_launcher_monochrome.webp', lossless=True)

        L = int(48 * k)
        vis_L = vis_base.resize((L, L), Image.NEAREST)
        masked(vis_L, 'square').save(d / 'ic_launcher.webp', lossless=True)
        masked(vis_L, 'round').save(d / 'ic_launcher_round.webp', lossless=True)

    print('All pixel art launcher icons built successfully!')


if __name__ == '__main__':
    make_all_icons()
