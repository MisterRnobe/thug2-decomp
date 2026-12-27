import runpy
import unittest
from pathlib import Path

baker = runpy.run_path(str(Path(__file__).parents[1]/'ipad4-water-bake.py'))


class WaterBake(unittest.TestCase):
    def test_loop_and_borders(self):
        bake = baker['bake_frame']
        tex = [.5]*1024
        frame = bake(tex, 0)
        self.assertEqual(len(frame), 64*512)
        self.assertTrue(any(frame))
        self.assertEqual(frame, bake(tex, 32))
        self.assertNotEqual(frame, bake(tex, 1))
        self.assertFalse(any(frame[::64]) or any(frame[63::64]))

    def test_bad_image(self):
        with self.assertRaises(ValueError):
            baker['sprite'](bytes(1120))
