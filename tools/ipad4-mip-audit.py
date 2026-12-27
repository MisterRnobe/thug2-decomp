"""Read-only inventory of THUG2 .tex.xbx headers and mip payload sizes."""
import argparse
from collections import Counter
from pathlib import Path
import struct


def inspect(path):
    data = path.read_bytes()
    pos = 0

    def take(size):
        nonlocal pos
        start = pos
        pos += size
        if pos > len(data):
            raise ValueError(f"{path}: truncated at {start}")
        return start

    _, count = struct.unpack_from("<Ii", data, take(8))
    if count < 0:
        raise ValueError(f"{path}: negative count")
    result = Counter()
    for _ in range(count):
        key, w, h, levels, depth, _, fmt, palette = struct.unpack_from("<8I", data, take(32))
        if not w or not h or not 1 <= levels <= max(w, h).bit_length():
            raise ValueError(f"{path}: invalid dimensions or mip count at {key:08x}")
        take(palette)
        result["textures"] += 1
        result["multi"] += levels > 1
        result["pot"] += (w & (w-1) == 0 and h & (h-1) == 0)
        result["rgba_base"] += 4*w*h
        full = max(w, h).bit_length()
        result["full"] += levels == full
        result["dxt"] += fmt in (1, 2, 5)
        for i in range(full):
            x, y = max(w >> i, 1), max(h >> i, 1)
            if i:
                result["rgba_extra"] += 4*x*y
            if i >= levels:
                result["rgba_missing"] += 4*x*y
                continue
            size, = struct.unpack_from("<I", data, take(4))
            take(size)
            result["payload"] += size
            if fmt in (1, 2, 5):
                expected = ((x+3)//4)*((y+3)//4)*(16 if fmt == 5 else 8)
                result["dxt_size_mismatch"] += size != expected
    if pos != len(data):
        raise ValueError(f"{path}: {len(data)-pos} trailing bytes")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", type=Path)
    for path in parser.parse_args().files:
        print(path.name, *[f"{k}={v}" for k, v in inspect(path).items()])
