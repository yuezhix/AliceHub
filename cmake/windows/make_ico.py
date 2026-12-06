#!/usr/bin/env python3
"""Convert the AliceHub launcher PNG into a multi-resolution Windows .ico."""
import sys

from PIL import Image


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: make_ico.py <input.png> <output.ico>", file=sys.stderr)
        return 2
    src, dst = sys.argv[1], sys.argv[2]
    with Image.open(src) as im:
        im = im.convert("RGBA")
        sizes = [(s, s) for s in (16, 24, 32, 48, 64, 128, 256) if s <= max(im.size)]
        im.save(dst, format="ICO", sizes=sizes)
    return 0


if __name__ == "__main__":
    sys.exit(main())
