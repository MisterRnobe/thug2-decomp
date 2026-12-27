import runpy
import struct
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

scanner = runpy.run_path(str(Path(__file__).parents[1]/'ipad4-particle-inventory.py'))


class ParticleInventory(unittest.TestCase):
    def test_tables_and_nested_values(self):
        names = ['Class','ParticleObject','Name','Example','Type','Default','NewFlat','texture','spray']
        def token(key):
            return b'\x16'+struct.pack('<I',key)
        def pair(a,b):
            return token(a)+b'\x07'+token(b)
        table = b''.join(b'\x2b'+struct.pack('<I',i)+name.encode()+b'\0' for i,name in enumerate(names))
        body = pair(0,1)+pair(2,3)+pair(4,5)+pair(4,6)+b'\x03'+pair(7,8)+b'\x04'
        with TemporaryDirectory() as root:
            p = Path(root)/'test.qb'
            p.write_bytes(b'\x03'+body+b'\x04'+table+b'\x00')
            row, = scanner['definitions'](p,{})
            self.assertEqual((row['name'],row['type'],row['texture']),('Example','NewFlat',''))

    def test_skip_payloads(self):
        payload = b'\x1b'+struct.pack('<I',3)+b'\x16\x00\x03'
        payload += b'\x2f'+struct.pack('<I',1)+bytes(6)+b'\x04\x00'
        self.assertEqual([x[0] for x in scanner['tokens'](payload,{})],[27,47,4])
        with self.assertRaises(ValueError):
            list(scanner['tokens'](payload[:7],{}))

    def test_group_lookup(self):
        import zlib
        with TemporaryDirectory() as root:
            directory = Path(root)
            atlas = directory/'clips.inc'
            csv = directory/'emitters.csv'
            key = zlib.crc32(b'spray')^0xffffffff
            atlas.write_text(f'static constexpr uint32_t groupKeys[]{{0x{key:08x}u,0}};\n')
            csv.write_text('type,texture\nNewFlat,Spray\nFlat,\n')
            scanner['check_groups'](directory,atlas)
            for record in ['Flat,missing','unknown,spray']:
                csv.write_text('type,texture\n'+record+'\n')
                with self.assertRaises(ValueError):
                    scanner['check_groups'](directory,atlas)
