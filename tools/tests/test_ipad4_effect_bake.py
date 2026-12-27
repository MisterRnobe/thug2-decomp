import runpy
import struct
import unittest
from pathlib import Path

bake = runpy.run_path(str(Path(__file__).parents[1]/'ipad4-effect-bake.py'))


class EffectBake(unittest.TestCase):
    def test_indexed_sprite(self):
        for size,palette in ((16,64),(32,1024)):
            header = struct.pack('<8I',2,8,size,size,19,0,0,palette)
            colours = bytes([0,0,0,0,3,2,1,128])+bytes(palette-8)
            ids = bytearray(size*size)
            ids[6] = 1  # Morton (2,1)
            sprite = bake['decode'](header+colours+ids)
            self.assertEqual(sprite[1][2],(1,2,3,128))
            self.assertEqual(sprite[2][1],(0,0,0,0))
            with self.assertRaises(ValueError):
                bake['decode'](header+colours+ids[:-1])

    def test_rectangle_and_bgra(self):
        palette = bytes([0,0,0,0,30,20,10,255])+bytes(56)
        header = struct.pack('<8I',2,8,64,32,19,0,0,64)
        ids = bytearray(64*32)
        ids[1024+6]=1
        self.assertEqual(bake['decode'](header+palette+ids)[1][34],(10,20,30,255))
        header = struct.pack('<8I',2,8,16,16,0,0,0,0)
        data = bytearray(16*16*4)
        data[24:28]=bytes([5,4,3,200])
        self.assertEqual(bake['decode'](header+data)[1][2],(3,4,5,200))

    def test_group_tile(self):
        sprite = [[(100,50,10,200) for i in range(16)] for j in range(16)]
        tile = bake['group_tile']
        self.assertEqual(tile(sprite,None),bytes([100,50,10,200])*256)
        self.assertEqual(tile(sprite,0),tile(sprite,7))
        self.assertEqual(len(set(bytes(tile(sprite,i)) for i in range(7))),7)

    def test_clouds(self):
        for steam in (False,True):
            frames = [bake['cloud'](i,steam) for i in range(16)]
            self.assertEqual(len(set(map(bytes,frames))),16)
            self.assertEqual(frames[0],bake['cloud'](16,steam))
            for frame in frames:
                alpha = frame[3::4]
                self.assertGreater(max(alpha),100)
                self.assertFalse(any(alpha[:32]+alpha[-32:]+alpha[::32]+alpha[31::32]))

    def test_plume(self):
        frames = [bake['plume'](i) for i in range(16)]
        self.assertEqual(len(set(map(bytes,frames))),16)
        self.assertEqual(frames[0],bake['plume'](16))
        for frame in frames:
            alpha = frame[3::4]
            self.assertEqual(len(alpha),1024)
            self.assertEqual(max(alpha),255)
            self.assertFalse(any(alpha[:32]+alpha[-32:]+alpha[::32]+alpha[31::32]))

    def test_animation(self):
        sprite = [[(i*10,j*10,0,255) for i in range(16)] for j in range(16)]
        for kind in {s[1] for s in bake['SOURCES']}:
            frame = bake['frame'](sprite,kind,0)
            self.assertEqual(len(frame),32*32*4)
            self.assertEqual(frame,bake['frame'](sprite,kind,16))
            self.assertNotEqual(frame,bake['frame'](sprite,kind,4))
            self.assertFalse(any(frame[3::128]))
            self.assertFalse(any(frame[127::128]))
