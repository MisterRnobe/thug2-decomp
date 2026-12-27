from pathlib import Path
import runpy
import unittest

report = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'ipad4-isolation.py'))['report']


def fixture(mode):
    rows = [f'isolate start {mode} BO']
    for leg in range(15):
        tag = f'{mode} {leg} Hospital'
        if mode in 'AE':
            rows.append(f'isolate ticks {tag} steps=240 pictures={0 if mode=="A" else 156} ms=6.01')
            continue
        rows.append(f'isolate snapshot {tag} draws=673 commands={int(mode=="B")} pixelDiff=0 w=2048 h=1536 errors=0')
        sizes = [(2048,1),(2048,0)]
        if mode == 'B':
            sizes.extend([(640,0),(1024,0),(1536,0)])
        for w,p in sizes:
            rows.append(f'isolate sample {tag} width={w} present={p} frames=32 draws=300 hits=50 misses=5 ms=12 errors=0')
        rows.append(f'isolate finish {mode} {leg} errors=0')
    rows.append(f'isolate done {mode} 15')
    return '\n'.join(rows)


class Isolation(unittest.TestCase):
    def test_complete(self):
        for mode in 'ABCDE':
            self.assertEqual(report(fixture(mode))[:2], ('BO',mode))

    def test_invalid(self):
        for mode, old, new in [('B','pixelDiff=0','pixelDiff=1'),('B','width=640','width=1024'),
                               ('A','pictures=0','pictures=1'),('C','hits=50','hits=0'),
                               ('D','errors=0','errors=1'),('E','ms=6.01','ms=nan')]:
            with self.assertRaises(ValueError):
                report(fixture(mode).replace(old,new,1))

    def test_incomplete(self):
        for mode in 'ABCDE':
            rows = fixture(mode).splitlines()
            with self.assertRaises(ValueError):
                report('\n'.join(rows[:3]+rows[4:]))
