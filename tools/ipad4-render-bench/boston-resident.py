"""Audit BO.scn meshes and weld identical QEM corners without crossing UV seams."""
import csv
import math
import re
import struct
import sys
from collections import Counter
from pathlib import Path


def check(ok, label):
    if not ok:
        raise ValueError(label)


def build(groups, source, output, folder):
    data = source.read_bytes()
    tag, side, count, size = struct.unpack_from('<4I', data)
    start = 16 + 28 * count
    check(tag == 0x31444c42 and side in (1024, 2048) and len(data) == start + 20*size, source)
    with groups.open() as f:
        rows = list(csv.DictReader(f))
    ranges = {}
    for i in range(count):
        mesh, *levels = struct.unpack_from('<7I', data, 16+28*i)
        check(mesh < len(rows) and mesh not in ranges, mesh)
        for offset, length in zip(levels[::2], levels[1::2]):
            check(length and length % 3 == 0 and offset+length <= size, mesh)
        ranges[mesh] = levels
    vertices, indices = {}, bytearray()
    for i in range(size):
        corner = data[start+i*20:start+i*20+20]
        x, y, z, u, v = struct.unpack('<5f', corner)
        check(all(map(math.isfinite, (x,y,z))) and 0 <= u <= 1 and 0 <= v <= 1, i)
        index = vertices.setdefault(corner, len(vertices))
        check(index <= 65535, 'ES2 index overflow')
        indices.extend(struct.pack('<H', index))
    pool = b''.join(vertices)
    check(b''.join(pool[20*n:20*n+20] for n, in struct.iter_unpack('<H',indices)) == data[start:], 'round trip')
    output.write_bytes(struct.pack('<4I',0x314f4247,side,len(vertices),size)+pool+indices)
    print(f'QEM {size} corners -> {len(vertices)} vertices, {len(pool)} VBO bytes, {len(indices)} index bytes')
    summary = Counter()
    for i,r in enumerate(rows):
        check(int(r['index']) == i, i)
        candidate = r['group'] in ('office','library','church','statehouse','other_buildings')
        check(candidate or i not in ranges, i)
        r['path'] = 'lod' if i in ranges else 'fallback' if candidate else 'original'
        r['backdrop_hint'] = int(bool(re.search('skyline|far_view|periph|river|harbor|_per_', r['name'], re.I)))
        r['state_hint'] = 'night' if 'nighton' in r['name'].lower() else 'day' if 'nightoff' in r['name'].lower() else ''
        r['review'] = ','.join(k for k in ('sort','blend','bias','alpha') if int(r[k]) > (1 if k=='alpha' else 0))
        for k in range(3):
            r[f'lod{k+1}'] = ranges[i][2*k+1]//3 if i in ranges else ''
        summary[r['group'],r['path']] += 1
    for name,subset in [('inventory',rows),('backdrops',[r for r in rows if r['backdrop_hint']])]:
        with (folder/(name+'.csv')).open('w',newline='') as f:
            w=csv.DictWriter(f,fieldnames=rows[0].keys())
            w.writeheader()
            w.writerows(subset)
        print(name,len(subset),Counter(r['path'] for r in subset))
    with (folder/'coverage.csv').open('w',newline='') as f:
        w=csv.writer(f)
        w.writerow(['group','path','meshes','sectors','faces','review','backdrop_hint'])
        for (group,path),n in sorted(summary.items()):
            subset=[r for r in rows if r['group']==group and r['path']==path]
            w.writerow([group,path,n,len({r['sector'] for r in subset}),sum(int(r['faces']) for r in subset),
                        sum(bool(r['review']) for r in subset),sum(r['backdrop_hint'] for r in subset)])


if __name__ == '__main__':
    build(*map(Path,sys.argv[1:]))
