#!/usr/bin/env python3
"""Convert the AliceHub launcher PNG into a macOS .icns icon."""
import sys

from PIL import Image


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: make_icns.py <input.png> <output.icns>", file=sys.stderr)
        return 2
    with Image.open(sys.argv[1]) as im:
        im.convert("RGBA").resize((1024, 1024), Image.LANCZOS).save(sys.argv[2], format="ICNS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
