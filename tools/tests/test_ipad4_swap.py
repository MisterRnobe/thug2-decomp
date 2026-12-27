from pathlib import Path
import runpy
from types import SimpleNamespace
import unittest

attach = runpy.run_path(str(Path(__file__).parents[1]/'ipad4-swap.py'))['attach']


class SwapProbe(unittest.TestCase):
    def test_schedules(self):
        for mode, reverse in [('swapA',0),('swapB',1)]:
            frames, lines = [], []
            for index in range(15):
                tick = 360 + index*240
                frames.append(SimpleNamespace(tick=tick,phase=(12.,)))
                lines.extend([f'phase {tick} '+'0 0 '*6+'12 2',
                              f'swapcheck {tick} {reverse} {(index+reverse)%2} 0.0001 11.99 1 0'])
            attach(frames,lines,mode)
            self.assertEqual(sum(f.sync for f in frames),7+reverse)
            self.assertEqual(frames[0].present_cpu,2)

    def test_bad_samples(self):
        phase = 'phase 360 '+'0 0 '*6+'5 1'
        row = 'swapcheck 360 0 0 0 4 1 0'
        for bad in ([],[row,row],[row[:-1]+'1'],[row[:-3]+'0 0'],
                    [row.replace('4 1','nan 1')],[row.replace('4 1','9 1')],
                    ['swapcheck 360 0 1 0 4 1 0'],['swapcheck 360 1 0 0 4 1 0']):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                attach([SimpleNamespace(tick=360,phase=(5.,))],[phase]+bad,'swapA')

    def test_pixel_mode_requires_reduced_viewport(self):
        lines = ['phase 600 '+'0 0 '*6+'5 1','swapcheck 600 2 0 0 4 1 0']
        frames = [SimpleNamespace(tick=600,phase=(5.,))]
        for extra in ([],['swapview 600 0']):
            with self.assertRaises(ValueError):
                attach(frames,lines+extra,'swapPixels')
        attach(frames,lines+['swapview 600 3'],'swapPixels')
        self.assertEqual(frames[0].sync,0)
