"""Regenerate the simulator's RGB wallpaper and 1x/2x text masks with Pillow."""

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def make_glyphs(font_file, size):
    width, height = 16 * size, 32 * size
    # Match the 8:16 desktop cell, reserving a little descent and side bearing.
    font = ImageFont.truetype(font_file, 25 * size)
    x = (width - font.getlength("M")) / 2
    for code in range(32, 127):
        glyph = Image.new("L", (width, height))
        ImageDraw.Draw(glyph).text((x, 23 * size), chr(code), font=font, anchor="ls", fill=255)
        yield glyph.tobytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wallpaper", type=Path)
    parser.add_argument("font", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with Image.open(args.wallpaper) as image:
        image.convert("RGB").save(args.output / "desktop-wallpaper.bmp")
    with (args.output / "desktop-glyphs.a8").open("wb") as atlas:
        for size in (1, 2):
            atlas.writelines(make_glyphs(args.font, size))


if __name__ == "__main__":
    main()
