"""Report paired Boston offline-world trials from a THUG2 iPad engine log."""
import runpy
import sys
from pathlib import Path
from statistics import mean

read = runpy.run_path('tools/ipad4-world.py')['read']
for arg in sys.argv[1:]:
    path = Path(arg)
    lines = path.read_text().splitlines()
    excluded = set()
    city, frames = read(path, excluded=excluded, short_effects=True, effect_ticks=True, skip_bad_profiles=True)
    assert not excluded - {"BO/Warm"}, excluded
    samples = [list(map(int, s.split()[2:])) for s in lines if s.startswith('Boston sample ')]
    legs = [s.split()[2] for s in lines if s.startswith('city leg ')]
    assert city == 'BO' and len(samples) == len(legs) == 9
    config = next(s for s in lines if s.startswith('Boston config'))
    lod = config.split()[4:] == ['1']
    print(path, config, 'full vs reduced' if lod else 'original vs atlas')
    metrics = {}
    for (i, n, meshes, tris, layered, batches), leg in zip(samples, legs):
        if not i:
            continue
        assert leg == legs[i] and bool(meshes) == (lod or leg.endswith('1')), (leg, meshes)
        if lod:
            assert n and meshes and tris
            metrics[leg] = (meshes/n, tris/n, batches/n)
        if n:
            print(leg, 'meshes/triangles/layered/batches per frame',
                  *(round(x/n, 1) for x in (meshes, tris, layered, batches)))
    if lod:
        for name, (m, t, b) in metrics.items():
            if name.endswith('0'):
                m1, t1, b1 = metrics[name[:-1]+'1']
                assert m == m1 and b == b1 and t1 <= t, name
                print(name[:-1], 'triangle reduction %.2f%%' % (100*(1-t1/t)))
    print('view variant frames fps ms thread_ms world_ms calls swap_ms')
    for view in ('Hospital', 'Street'):
        for mode in '01':
            group = [f for f in frames if f.leg.startswith('BO/'+view) and f.leg.endswith(mode)]
            ms = mean(f.wall for f in group)
            print(view, mode, len(group), *(round(x,2) for x in
                  (1000/ms, ms, mean(f.cpu for f in group), mean(f.world for f in group),
                   mean(f.counters['calls'] for f in group), mean(f.counters['swap_ms'] for f in group))))
