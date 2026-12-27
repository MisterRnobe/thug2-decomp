from pathlib import Path
import runpy
import unittest

stats = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-retina.py'))['texture_stats']


class TextureStats(unittest.TestCase):
    def test_uploads(self):
        rows = ['scene 2048x1536 particles limited sprites 200',
                'rgb565 0 0 0 0 0.000', 'rgb565 2 128 256 0 0.015']
        self.assertEqual(stats(rows), (2,128,256,.015))
        for bad in ['rgb565 2 128 256 1 0.015', 'rgb565 2 257 256 0 0.016',
                    'rgb565 2 128 256 0 nan', 'rgb565 1 64 128 0 0.002',
                    'scene 2048x1536 particles quarter sprites 200']:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                stats(rows+[bad])
        with self.assertRaises(ValueError):
            stats(rows[:-1])


class IndexStats(unittest.TestCase):
    def test_ring(self):
        check = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-retina.py'))['check_indices']
        control = ['index control GL=0']
        ring = ['indexring 960 8192 192000 0 GL=0', 'indexring 1910 16384 384000 0 GL=0']
        self.assertIsNone(check(control,'control'))
        self.assertEqual(check(ring,'ring'), (1910,16384,384000))
        for lines in ([], control, ring+control, ring[::-1], ['indexring 2 8192 192000 0 GL=0'],
                      ring+['index upload failed GL=505'], ['indexring 960 8192 192000 1 GL=0'],
                      ['indexring 960 8192 192000 0 GL=502']):
            with self.subTest(lines=lines), self.assertRaises(ValueError):
                check(lines,'ring')
        with self.assertRaises(ValueError):
            check(ring,'control')


class Scheduling(unittest.TestCase):
    def test_accounting(self):
        from types import SimpleNamespace
        check = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-retina.py'))['schedule_stats']
        f = SimpleNamespace(tick=361, counters=dict(steps=2,ticks=2,skips=1))
        sample = 'schedule 361 3 4000 0 1'
        check([sample],[f],'tickbase')
        self.assertEqual(f.lag,4.)
        for data in [[],[sample,sample],['schedule 361 4 4000 0 1'],
                     ['schedule 361 3 4000 1 1'],['schedule 361 3 4000 0 0']]:
            with self.subTest(data=data), self.assertRaises(ValueError):
                check(data,[f],'tickbase')
        f.counters['ticks'] = 1
        with self.assertRaises(ValueError):
            check([sample],[f],'tickbase')


class Pvrtc(unittest.TestCase):
    def test_compressed_uploads(self):
        check = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-retina.py'))['pv_stats']
        base = ['pvbase GL=0']
        rows = ['pvrtc 0 0 1536 0 GL=0','pvrtc 1 256 1792 0 GL=0']
        self.assertIsNone(check(base,'pvbase'))
        self.assertEqual(check(rows,'pvrtc'),(1,256,1792))
        for bad in ([],base+rows,rows[:1],rows[::-1],['pvrtc 1 128 64 0 GL=0'],
                    ['pvrtc 1 256 1792 1 GL=0'],['pvrtc 1 256 1792 0 GL=502']):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                check(bad,'pvrtc')


class EntityWalk(unittest.TestCase):
    def test_samples(self):
        check = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-retina.py'))['entity_stats']
        rows = [f'entitywalk 1 {240*i} {480*i} 1 0 {4*i} {8*i} 0 {70*i} {50*i} {99*i}' for i in range(1,17)]
        self.assertEqual(check(rows,'entity-dense')[0][:6],[3600,7200,0,0,60,120])
        for bad in [rows[:4],rows[1:],rows+[rows[-1]],rows[:-1]+[rows[-1].replace('128 0','128 1')]]:
            with self.assertRaises(ValueError):
                check(bad,'entity-dense')
        with self.assertRaises(ValueError):
            check(rows,'entity-list')


class CompiledMaterials(unittest.TestCase):
    def test_validation(self):
        check = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-retina.py'))['material_stats']
        base = ['matbase GL=0']
        rows = ['matcache 10 5 5 1 1 5 0 GL=0','matcache 20 9 10 2 3 6 0 GL=0']
        self.assertIsNone(check(base,'matbase'))
        self.assertEqual(check(rows,'compiled'),(20,9,10,2,3,6,0))
        for bad in ([],base+rows,rows[::-1],['matcache 10 5 5 1 1 0 0 GL=0'],
                    ['matcache 10 5 5 1 1 5 1 GL=0'],['matcache 10 5 6 2 3 6 0 GL=0']):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                check(bad,'compiled')


class PositionFormat(unittest.TestCase):
    def test_packed(self):
        check = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-retina.py'))['position_stats']
        sample='positionprobe 20 2 45678 887 0 1.3748 GL=0'
        self.assertEqual(check([sample],'pos16'),(20,2,45678,887,1.3748))
        for bad in [[],[sample.replace('20 ','24 ')],[sample.replace('1.3748','1.38')],
                    [sample.replace('0 1.3748','1 1.3748')],[sample.replace('GL=0','GL=502')]]:
            with self.assertRaises(ValueError):
                check(bad,'pos16')


class SizeStats(unittest.TestCase):
    def test_batch_counts(self):
        from types import SimpleNamespace
        parse = runpy.run_path(str(Path(__file__).parents[1] / 'ipad4-retina.py'))['size_stats']
        frames = [SimpleNamespace(tick=1)]
        row = 'sizeprobe 1 4 6 2 0 0 0 1 1 0 2 3 1 3 4 1 3 4 1'
        self.assertEqual(parse([row],frames)[-3:], [3,4,1])
        for rows in ([], [row,row], [row[:-2]], [row.replace('2 3 1','2 3 3')],
                     [row.replace('1 1 0','3 3 0')], [row.replace('1 1 0','1 0 0')]):
            with self.assertRaises(ValueError):
                parse(rows,frames)
