"""Summarize IPAD_RESIDENCY_AUDIT frame counts, excluding route warm-up."""
from pathlib import Path
import sys

# Same order as render_mobile/gles/residency_probe.h. Counts are per draw,
# not per mesh. Dynamic layers are included only to validate drawLayer.
KINDS = "page resident solo stale unprepared missed direct dynamicLayer".split()
LAYERS = KINDS[1:6]
STATIC = KINDS[:-1]


def read(path):
    frames, profiles, ticks = {}, {}, set()
    bridges = {}
    materials = {}
    normal_bytes = source_bytes = 0
    packed = pages = uploaded = original = 0
    legs = []
    for line in path.read_text().splitlines():
        if line.startswith("strip_normals "):
            packed_size, source_size = map(int, line.split("bytes=")[1].split("/"))
            if not (0 < packed_size <= source_size and (source_size - packed_size) % 12 == 0):
                raise ValueError(f"{path}: invalid normal packing totals")
            normal_bytes += packed_size
            source_bytes += source_size
        elif line.startswith("prepared_material "):
            tick, lookups, hits = map(int, line.split()[1:])
            if tick in materials or not 0 <= hits <= lookups:
                raise ValueError(f"{path}: invalid material sample {tick}")
            materials[tick] = (lookups, hits)
        elif line.startswith("layer_fixed_uv "):
            _, page_pair, byte_pair = line.split()
            used, count = map(int, page_pair.removeprefix("pages=").split("/"))
            size, source = map(int, byte_pair.removeprefix("bytes=").split("/"))
            if not (0 <= used <= count and 0 < size <= source):
                raise ValueError(f"{path}: invalid layer upload {line}")
            packed += used
            pages += count
            uploaded += size
            original += source
        elif line.startswith("city leg "):
            _, _, _, start, stop, end = line.split()
            legs.append((int(start), int(stop)))
        elif line.startswith("worldprofile tick "):
            stages = line.split()[2:]
        elif line.startswith("worldprofile "):
            _, tick, *values = line.split()
            profiles[int(tick)] = dict(zip(stages, map(int, values[1::2]), strict=True))
        elif line.startswith("jump ") and line.split()[1].isdigit():
            ticks.add(int(line.split()[1]))
        elif line.startswith("layer_gaps "):
            _, tick, count = line.split()
            if int(tick) in bridges or int(count) < 0:
                raise ValueError(f"{path}: invalid gap sample {tick}")
            bridges[int(tick)] = int(count)
        elif line.startswith("residency "):
            _, tick, *values = line.split()
            if int(tick) in frames or len(values) != 4 * len(KINDS):
                raise ValueError(f"{path}: invalid residency sample {tick}")
            frames[int(tick)] = {k: tuple(map(int, values[i*4:i*4+4])) for i, k in enumerate(KINDS)}
    if legs != [(360+i*240, 540+i*240) for i in range(15)] or not ticks or max(ticks) < 3900:
        raise ValueError(f"{path}: incomplete route")
    selected = sorted(t for t in ticks if any(a <= t < b for a, b in legs))
    if not any(t in profiles for t in selected) or not all(any(a <= t < b for t in selected) for a,b in legs):
        raise ValueError(f"{path}: missing measurements")
    for t in selected:
        f = frames[t]
        if t in profiles:
            calls = sum(f[k][0] for k in LAYERS + ["dynamicLayer"])
            if calls != profiles[t]["drawLayer"] or f["page"][0] != profiles[t]["drawStatic"]:
                raise ValueError(f"{path}: draw count mismatch {t}: {calls} vs {profiles[t]['drawLayer']}, "
                                 f"{f['page'][0]} vs {profiles[t]['drawStatic']}")
    print(path.stem, "checked", sum(t in profiles for t in selected))
    if source_bytes:
        print(f"Static layer vertices: {normal_bytes}/{source_bytes} bytes, "
              f"removed {(source_bytes-normal_bytes)//12} normals, saved {1-normal_bytes/source_bytes:.2%}")
    if materials:
        attempts, hits = map(sum, zip(*(materials[t] for t in selected)))
        print(f"Prepared materials: {hits}/{attempts} hits ({hits/max(1,attempts):.2%}), "
              f"{hits/len(selected):.2f} hits/frame")
    if bridges:
        saved = [bridges[t] for t in selected]
        index_bytes = sum(frames[t]["resident"][3] for t in selected)
        print(f"Layer gaps: saved {sum(saved)} draws in {sum(bool(v) for v in saved)}/{len(saved)} frames, "
              f"{sum(saved)/len(saved):.3f} draws/frame, peak {max(saved)}, "
              f"{index_bytes/len(saved):.1f} client index bytes/frame")
    if original:
        print(f"Layer VBO uploads: {packed}/{pages} pages packed, "
              f"{uploaded}/{original} bytes, saved {1-uploaded/original:.2%}")
    return [frames[t] for t in selected]


def report(frames):
    n = len(frames)
    def total(keys, field=0):
        return sum(f[k][field] for f in frames for k in keys)
    print(f"{n} frames; per frame: draws, indices, client vertex KiB, client index KiB")
    for k in KINDS:
        print(f"{k:14}", *(f"{total([k], i)/n/scale:.2f}" for i,scale in enumerate((1,1,1024,1024))))
    for keys in (LAYERS, STATIC):
        client = [k for k in keys if k not in ('page','resident')]
        print("layers" if keys == LAYERS else "world", "client vertex draws / index share",
              *(f"{total(client,i)/max(1,total(keys,i)):.2%}" for i in (0,1)),
              "client vertex and index KiB/frame",
              *(f"{total(keys,i)/n/1024:.2f}" for i in (2,3)))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("usage: python3 tools/ipad4-residency.py LOG ...")
    combined = []
    for file in sys.argv[1:]:
        data = read(Path(file))
        report(data)
        combined.extend(data)
    if len(sys.argv) > 2:
        print("Overall")
        report(combined)
