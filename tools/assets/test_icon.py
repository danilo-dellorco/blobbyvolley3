"""Stamps a red "TEST" band on the launcher icons of an Android res/ folder,
so the test app is told apart from the real game at a glance on the home
screen. The icons of the test app (it.sixpain.blobby3.test,
android/app/src/debug/res) were stamped with it.

    python -I tools/assets/test_icon.py <res folder>
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

RED = (220, 30, 40, 255)
WHITE = (255, 255, 255, 255)


def font(size):
    for name in ("arialbd.ttf", "DejaVuSans-Bold.ttf", "LiberationSans-Bold.ttf"):
        for base in ("C:/Windows/Fonts", "/usr/share/fonts/truetype/dejavu", "/usr/share/fonts/truetype/liberation", ""):
            try:
                return ImageFont.truetype(str(Path(base) / name) if base else name, size)
            except OSError:
                pass
    return ImageFont.load_default(size=size)


def stamp(path, box, mono=False):
    """the band in the box (fractions of the icon: x0, y0, x1, y1)"""
    im = Image.open(path).convert("RGBA")
    w, h = im.size
    x0, y0, x1, y1 = int(box[0] * w), int(box[1] * h), int(box[2] * w), int(box[3] * h)
    band = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(band)
    d.rounded_rectangle((x0, y0, x1, y1), radius=(y1 - y0) // 4, fill=WHITE if mono else RED)
    f = font(int((y1 - y0) * 0.78))
    tx0, ty0, tx1, ty1 = d.textbbox((0, 0), "TEST", font=f)
    tx = (x0 + x1 - (tx1 - tx0)) / 2 - tx0
    ty = (y0 + y1 - (ty1 - ty0)) / 2 - ty0
    # monochrome icons only have a shape: the letters cut out of the band
    d.text((tx, ty), "TEST", font=f, fill=(0, 0, 0, 0) if mono else WHITE)
    if mono:
        im.paste(band.crop((x0, y0, x1, y1)), (x0, y0))   # replace: the letters stay holes
    else:
        im = Image.alpha_composite(im, band)
    im.save(path, "WEBP", lossless=True)


def main(res):
    res = Path(res)
    dirs = sorted(res.glob("mipmap-*dpi"))
    if not dirs:
        sys.exit(f"no mipmap-*dpi folders in {res}")
    for d in dirs:
        # legacy and round icons: the whole picture is visible
        for name in ("ic_launcher.webp", "ic_launcher_round.webp"):
            if (d / name).exists():
                stamp(d / name, (0.12, 0.66, 0.88, 0.86))
        # adaptive foreground: keep inside the safe zone (the middle 66 %)
        if (d / "ic_launcher_foreground.webp").exists():
            stamp(d / "ic_launcher_foreground.webp", (0.22, 0.60, 0.78, 0.74))
        if (d / "ic_launcher_monochrome.webp").exists():
            stamp(d / "ic_launcher_monochrome.webp", (0.22, 0.60, 0.78, 0.74), mono=True)
    print(f"TEST icons in {len(dirs)} folders")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
