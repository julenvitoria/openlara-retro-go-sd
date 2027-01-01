#!/usr/bin/env python3
"""
Convert the credits of Tomb Raider 1 (PC) for the end of the game.

  python3 scripts/credits_to_scr.py /path/to/DATA -o sd_assets/openlara

Reads END.PCX and CRED0..CRED3.PCX (640x480) and writes END.SCR and
CRED0..CRED3.SCR: a palette of 256 RGB555 colours and 240x160 pixels. The
screen shows the 214 in the middle, so the picture goes there.
Copy them next to TITLE.PKD. Without them the credits are skipped.
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

NAMES = ("END", "CRED0", "CRED1", "CRED2", "CRED3")
SIZE = (240, 160)
VISIBLE = (214, 160)


def convert(src: Path, dst: Path) -> None:
    from PIL import Image

    small = Image.open(src).convert("RGB").resize(VISIBLE, Image.LANCZOS)
    img = Image.new("RGB", SIZE)
    img.paste(small, ((SIZE[0] - VISIBLE[0]) // 2, 0))
    img = img.quantize(256, dither=Image.Dither.NONE)
    pal = (img.getpalette() or []) + [0] * 768
    words = [
        (pal[i * 3] >> 3) | (pal[i * 3 + 1] >> 3) << 5 | (pal[i * 3 + 2] >> 3) << 10
        for i in range(256)
    ]
    dst.write_bytes(struct.pack("<256H", *words) + img.tobytes())


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("data", type=Path, help="folder with the .PCX files of the game")
    ap.add_argument("-o", "--out", type=Path, default=Path("sd_assets/openlara"))
    args = ap.parse_args()

    files = {f.name.upper(): f for f in args.data.iterdir()}
    args.out.mkdir(parents=True, exist_ok=True)
    done = 0
    for name in NAMES:
        src = files.get(name + ".PCX")
        if not src:
            print(f"missing {name}.PCX")
            continue
        convert(src, args.out / (name + ".SCR"))
        print(f"{src.name} -> {name}.SCR")
        done += 1
    return 0 if done else 1


if __name__ == "__main__":
    sys.exit(main())
