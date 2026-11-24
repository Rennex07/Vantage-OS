"""Wrap both orientations of the little-endian RGB565 wallpaper for the linker."""

import argparse
import struct
from collections import Counter
from pathlib import Path


def channels(pixel):
    red, green, blue = pixel >> 11, (pixel >> 5) & 63, pixel & 31
    return (red << 3) | (red >> 2), (green << 2) | (green >> 4), (blue << 3) | (blue >> 2)


def distance(first, second):
    return sum((a - b) ** 2 for a, b in zip(first, second))


def write_wallpaper(output, name, source):
    pixels = [pixel for (pixel,) in struct.iter_unpack("<H", source)]
    counts = Counter(pixels)
    palette = [pixel for pixel, _ in counts.most_common(256)]
    colors = list(map(channels, palette))
    indices = {pixel: index for index, pixel in enumerate(palette)}
    for pixel in counts.keys() - indices.keys():
        color = channels(pixel)
        indices[pixel] = min(range(len(colors)), key=lambda index: distance(color, colors[index]))

    output.write(f"\nconst uint32_t {name}_palette[256] = {{\n")
    for red, green, blue in colors:
        output.write(f"    0x{red:02x}{green:02x}{blue:02x},\n")
    output.write(f"}};\n\nconst uint8_t {name}[] = {{\n")
    for offset in range(0, len(pixels), 24):
        output.write("    " + ", ".join(f"0x{indices[pixel]:02x}" for pixel in pixels[offset : offset + 24]) + ",\n")
    output.write("};\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("landscape", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with args.output.open("w", encoding="ascii") as output:
        output.write("#include <vantage/base.h>\n")
        for name, path in (("vantage_contours", args.source), ("vantage_contours_landscape", args.landscape)):
            source = path.read_bytes()
            if len(source) != 480 * 800 * 2:
                parser.error(f"incorrect RGB565 wallpaper length in {path}")
            write_wallpaper(output, name, source)


if __name__ == "__main__":
    main()
