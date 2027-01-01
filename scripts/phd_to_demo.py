#!/usr/bin/env python3
"""Take the recorded demos out of the original levels (LEVEL2.PHD -> LEVEL2.DEM).

usage: phd_to_demo.py <folder with the .PHD files> <output folder>

Only LEVEL2 and LEVEL3A have one. Copy the .DEM files next to the .PKD files.
"""
import struct
import sys
from pathlib import Path


class Reader:
    def __init__(self, data):
        self.data = data
        self.pos = 4

    def value(self, fmt):
        v = struct.unpack_from(fmt, self.data, self.pos)[0]
        self.pos += struct.calcsize(fmt)
        return v

    def skip(self, fmt, size):
        count = self.value(fmt)
        self.pos += count * size
        return count


def demo_range(data):
    f = Reader(data)
    f.skip("<I", 65536)  # tiles
    f.pos += 4
    for _ in range(f.value("<H")):  # rooms
        f.pos += 16
        f.skip("<I", 2)
        f.skip("<H", 32)
        z = f.value("<H")
        x = f.value("<H")
        f.pos += z * x * 8 + 2
        f.skip("<H", 18)
        f.skip("<H", 18)
        f.pos += 4
    # floors, meshes, mesh offsets, animations, states, ranges, commands, nodes, frames,
    # models, static meshes, textures, sprites, sequences, cameras, sound sources
    for size in (2, 2, 4, 32, 6, 8, 2, 4, 2, 18, 32, 20, 16, 8, 16, 16):
        f.skip("<I", size)
    boxes = f.skip("<I", 20)
    f.skip("<I", 2)
    f.pos += boxes * 12
    f.skip("<I", 2)   # animated textures
    f.skip("<I", 22)  # items
    f.pos += 32 * 256 + 768
    f.skip("<H", 16)  # camera frames
    size = f.value("<H")
    return f.pos, f.pos + size


def demo_data(data):
    start, end = demo_range(data)
    return data[start:end]


def demo_end(data):
    return demo_range(data)[1]


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    for path in sorted(Path(sys.argv[1]).iterdir()):
        if path.suffix.upper() != ".PHD":
            continue
        try:
            demo = demo_data(path.read_bytes())
        except struct.error:
            print(f"{path.name}: not a level of Tomb Raider 1")
            continue
        if len(demo) > 28:
            name = path.stem.upper() + ".DEM"
            (out / name).write_bytes(demo)
            print(f"{name}: {(len(demo) - 28) // 4 / 30:.0f} seconds")


if __name__ == "__main__":
    main()
