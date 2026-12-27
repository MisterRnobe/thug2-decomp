"""Offline grid coverage check. Historical logs have skater X/Z, not camera X/Z."""
import math
from pathlib import Path
import struct
from statistics import mean
import sys


def replay(path, trace):
    data = path.read_bytes()
    magic, meshes, walls, *fields = struct.unpack_from('<III3f4I',data)
    origin, dims = fields[:3], fields[3:6]
    stride = 4*((meshes+31)//32)
    start = 40+meshes*16+walls*52
    if magic != 0x31535650 or start+stride*math.prod(dims) != len(data):
        raise ValueError(f"{path}: invalid table")
    counts = []
    outside = 0
    cells = set()
    legs = []
    for line in trace.read_text().splitlines():
        if line.startswith("city map ") and line.split()[2] != path.stem:
            raise ValueError(f"{trace}: wrong map")
        if line.startswith("city leg "):
            legs.append(tuple(map(int,line.split()[3:5])))
        if line.startswith('jump tick '):
            names = line.split()[1:]
        elif line.startswith('jump '):
            row = dict(zip(names,map(float,line.split()[1:]),strict=True))
            if not any(a <= row['tick'] < b for a,b in legs):
                continue
            pos = (row['x'], row['cameraY'], row['z'])
            ijk = [math.floor((x-y)/step) for x,y,step in zip(pos,origin,(630,315,630))]
            if any(i<0 or i>=d for i,d in zip(ijk,dims)):
                outside += 1
                continue
            cell = ijk[0]+dims[0]*(ijk[1]+dims[1]*ijk[2])
            cells.add(cell)
            off = start+cell*stride
            counts.append(int.from_bytes(data[off:off+stride],'little').bit_count())
    if len(legs)!=15 or not counts:
        raise ValueError(f"{trace}: incomplete route")
    print(f"{path.stem} samples={len(counts)+outside} outside={outside} cells={len(cells)} "
          f"nonempty={mean(n>0 for n in counts):.1%} mean_hidden_spheres={mean(counts):.1f}")


if __name__ == '__main__':
    folder = Path('out/ipad4')
    for city in sys.argv[1:] or ('BE','BA','BO'):
        replay(folder/'bench'/'pvs'/(city+'.mvis'),folder/f'geomlod-{city}-probe.log')
