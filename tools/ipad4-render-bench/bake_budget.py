"""Estimate extra level-zero RGBA8 bytes per loaded city. No driver overhead."""
import csv
import math
import sys
import struct
import hashlib
from collections import Counter, defaultdict
from pathlib import Path

def dimensions(row, scale, cap):
    spans = [float(row[k]) for k in ('width', 'height')]
    factor = min(scale, (cap-4)/max(spans)) if cap else scale
    return tuple(min(cap or math.inf, 4 + math.ceil(x*factor)) for x in spans)

def verify_pack(city, rows, directory):
    header = struct.Struct('<QII5fIII')
    seen = {}
    count = 0
    with (directory / (city+'.bin')).open('rb') as pack, (directory / (city+'.rgba')).open('rb') as raw:
        if pack.read(4) != b'TBK1':
            raise ValueError(f"{city}: incorrect pack version")
        for r in rows:
            if int(r['missed_faces']) or float(r['mean_abs_rgb']) > .05:
                continue
            record = pack.read(header.size)
            key = header.unpack(record)[0]
            w, h = int(r['width']), int(r['height'])
            transform = [float(r[k]) for k in ('scale_u','scale_v','bias_u','bias_v','gain')]
            expected = header.pack(key, w, h, *transform, int(r['alpha_ref']), int(r['texture_alpha']), 0)
            raw.seek(int(r['offset']))
            pixels = pack.read(4*w*h)
            if record != expected or pixels != raw.read(4*w*h):
                raise ValueError(f"{city}: pack mismatch for {key}")
            digest = hashlib.sha256(record + pixels).digest()
            if seen.setdefault(key,digest) != digest:
                raise ValueError(f"{city}: conflicting entries for {key}")
            count += 1
        if pack.read(1):
            raise ValueError(f"{city}: trailing pack data")
    print(f"pack {city}: {count} meshes, {len(seen)} unique textures")

def verify(city, keep, directory):
    with (directory / (city+'.csv')).open(newline='') as src:
        baked = list(csv.DictReader(src))
    offset = 0
    for row, output in zip(keep, baked, strict=True):
        size = dimensions(row, .5, 512)
        if (tuple(int(output[k]) for k in ('width','height')) != size or
                int(output['offset']) != offset or int(output['samples']) != 4*int(row['faces']) or
                not 0 < int(output['covered']) <= math.prod(size) or
                any(int(output[k],16) != int(row[k],16) for k in ('sector','mesh','material'))):
            raise ValueError(f"{city}: inconsistent metadata for {output}")
        offset += 4*math.prod(size)
    if offset != (directory / (city+'.rgba')).stat().st_size:
        raise ValueError(f"{city}: incorrect output byte count")
    verify_pack(city, baked, directory)
    samples = sum(int(r['samples']) for r in baked)
    def error(key):
        return sum(float(r[key])*int(r['samples']) for r in baked)/max(1,samples)
    print(f"verified {len(baked)} textures, {offset} bytes, {samples} samples, "
          f"RGB MAE={error('mean_abs_rgb'):.5f}, alpha MAE={error('mean_abs_alpha'):.5f}, "
          f"missed faces={sum(int(r['missed_faces']) for r in baked)}")
    print("Inspect (mesh mean absolute RGB error > 0.05, or missed faces):")
    for r in sorted(baked,key=lambda r: -float(r['mean_abs_rgb'])):
        if float(r['mean_abs_rgb']) > .05 or int(r['missed_faces']):
            print(f"  sector={r['sector']} mesh={r['mesh']} material={r['material']} "
                  f"size={r['width']}x{r['height']} RGB={float(r['mean_abs_rgb']):.4f}")

def report(city, rows, directory):
    counts = Counter(r['status'] for r in rows)
    keep = [r for r in rows if r['status'] in {'shared','small','large'}]
    print(f'{city} multi={len(rows)} candidates={len(keep)} compatible_overlaps='
          f'{sum(int(r["overlap_pairs"]) > 0 for r in keep)}')
    print(' '.join(f'{k}={v}' for k,v in sorted(counts.items())))
    print('scale cap RGBA8_MiB two_copies_MiB capped_meshes')
    for scale in (1, .5, .25):
        for cap in (0, 1024, 512, 256):
            dims = [dimensions(r,scale,cap) for r in keep]
            size = sum(w*h*4 for w,h in dims)/2**20
            changed = sum(d != dimensions(r,scale,0) for r,d in zip(keep,dims))
            print(f'{scale:5.2f} {cap or "none":>4} {size:9.2f} {2*size:14.2f} {changed:5d}')
    if directory:
        verify(city,keep,directory)

if __name__ == '__main__':
    cities = defaultdict(list)
    with open(sys.argv[1], newline='') as src:
        for row in csv.DictReader(src):
            cities[row['city']].append(row)
    for city, rows in cities.items():
        report(city, rows, Path(sys.argv[2]) if len(sys.argv)>2 else None)
