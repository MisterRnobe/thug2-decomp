import contextlib
import io
from pathlib import Path
import runpy
import struct
import tempfile
import unittest

snapshot = runpy.run_path(str(Path(__file__).parents[1] / "ipad4-snapshot.py"))


class SnapshotTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.path = self.root / 'inside.bin'
        self.header = struct.pack('<3I26f', 0x314a4457, 461, 2, *([1.] * 26))
        self.data = self.header + b''.join(struct.pack('<4I', i, 1, i, 1) + bytes(96) for i in range(2))
        self.path.write_bytes(self.data)

    def test_screen_area(self):
        area = snapshot['area']
        for z, expected in ((-4,0), (1,0), (2,1), (4,1), (8,.25)):
            quad = [(-4,-4,z), (4,-4,z), (4,4,z), (-4,4,z)]
            self.assertAlmostEqual(area(quad), expected)

    def test_roundtrip(self):
        with contextlib.redirect_stdout(io.StringIO()):
            info = snapshot['inspect'](self.path, self.root)
            self.assertEqual(info, (461, 2, [1, 1, 0]))
            log = self.root / 'run.log'
            lines = ['snapshot load ok=1 tick=461 batches=2', 'retina60 2048 1536 1 60']
            for i in range(480):
                mask = (3,1,2,0,0,2,1,3)[i//60]
                lines.append(f'snapshot sample {i} {mask} 2 0 {bin(mask).count("1")} 16.7 3.2')
            lines.append('snapshot replayed')
            log.write_text('\n'.join(lines))
            snapshot['report'](log, *info)
            lines[20] = 'snapshot sample 18 3 1 0 1 16.7 3.2'
            log.write_text('\n'.join(lines))
            with self.assertRaisesRegex(ValueError, 'matched'):
                snapshot['report'](log, *info)

    def test_corruption(self):
        for data in (self.data[:-1], self.data + b'!', bytes(116), self.header + struct.pack('<4I',1,1,0,99999)):
            self.path.write_bytes(data)
            with contextlib.redirect_stdout(io.StringIO()), self.assertRaises(ValueError):
                snapshot['inspect'](self.path, self.root)
