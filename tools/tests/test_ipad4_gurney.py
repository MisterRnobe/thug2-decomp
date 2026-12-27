"""Synthetic fixture for the Gurney log reader. No device or game files required."""
import contextlib
import io
from pathlib import Path
import runpy
import unittest

probe = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-gurney.py'))


def fixture(layers=False, cost=False):
    layers = layers or cost
    yield 'diagnostic: THUG2 -level BO -at 3209,47,587,-90'
    yield 'city map BO'
    yield 'jump tick x z riderY cameraY pre_ms draw_ms swap_ms thread_ms steps sprites calls half layers'
    last = 0
    for i, v in enumerate(probe['ORDER']):
        scale = 16 if layers or v&2 else 8
        if scale != last:
            yield f'Display scale {scale}/8 drawable {128*scale}x{96*scale}'
            last = scale
        start = 360+240*i
        if cost:
            yield f'gurney cost {i} {v}'
        yield f'gurney run {i} {v}'
        yield f'city leg Gurney {start} {start+180} 4140'
        step = 2 if v == 3 else 1
        for t in range(0,180,step):
            mode = 'quarter' if cost else probe['LAYERS'][v] if layers else ('limited' if v&1 else 'off')
            reduced = mode in ('half','quarter')
            yield f'gurney sample {start+t} {scale} 60 1 1 {3100-7*t} 587 {mode}'
            yield f'jump {start+t} {3000-7*t} 587 42 100 5 7 {1000*step/60-12} 12 {step} {220*int(mode!="off")} 210 {220*reduced*int(not cost or v!=2)} {int(reduced and (not cost or v!=1))}'
    yield 'jump 4140 1800 587 42 100 5 7 5 12 1 0 210 0 0'


class TestGurney(unittest.TestCase):
    def test_balanced(self):
        order = probe['ORDER']
        for i in range(4):
            self.assertEqual(set(order[i::4]), set(range(4)))
            self.assertEqual(set(order[4*i:4*i+4]), set(range(4)))
        groups = probe['read'](fixture())
        with contextlib.redirect_stdout(io.StringIO()) as text:
            probe['report'](groups)
        self.assertIn('2048 limited minus 2048 off: median +16.67', text.getvalue())

    def test_layers(self):
        data = '\n'.join(fixture(True))
        groups = probe['read'](data.splitlines(),True)
        with contextlib.redirect_stdout(io.StringIO()) as text:
            probe['report'](groups,True)
        self.assertIn('limited minus quarter',text.getvalue())
        with self.assertRaisesRegex(ValueError, 'layer fallback'):
            probe['read'](data.replace('210 220 1','210 0 0').splitlines(),True)

    def test_cost(self):
        data = '\n'.join(fixture(cost=True))
        groups = probe['read'](data.splitlines(),cost=True)
        with contextlib.redirect_stdout(io.StringIO()) as text:
            probe['report'](groups,cost=True)
        self.assertIn('quarter minus no depth',text.getvalue())
        for old,new in [('210 220 0','210 220 1'),('210 0 1','210 220 1'),
                        ('cost 0 3','cost 0 2'),('quarter','limited')]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                probe['read'](data.replace(old,new).splitlines(),cost=True)
        with self.assertRaisesRegex(ValueError, 'cost experiment'):
            probe['read'](data.splitlines(),layers=True)

    def test_invalid(self):
        data = '\n'.join(fixture())
        for old,new in [('city map BO','city map BA'),('16 60 1 1','16 60 0 1'),
                        ('16 60 1 1','16 60 1 0'),('2048x1536','1024x768'),
                        ('run 0 3','run 0 1'),('220 210','0 210'),('jump 4140','missing 4140')]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                probe['read'](data.replace(old,new).splitlines())

    def test_camera_drift(self):
        groups = probe['read'](fixture())
        for row in groups[1].values():
            row['cx'] += 200
        with self.assertRaisesRegex(ValueError, 'divergent'):
            probe['check_path'](groups)


if __name__ == '__main__':
    unittest.main()
