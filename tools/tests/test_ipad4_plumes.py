from pathlib import Path
import runpy
import unittest

plumes = runpy.run_path(str(Path(__file__).parents[1]/'ipad4_plumes.py'))


class Plumes(unittest.TestCase):
    def test_select(self):
        row = dict(name='Ground_Smoke_A', texture='APM_spray_01', type='NEWFLAT',
                   blendmode='Blend', startradius=25, emitrate=50, lifetime=2)
        self.assertEqual(plumes['classify'](row),'plume')
        self.assertEqual(plumes['classify'](row|dict(name='BA_SE_Particle_SpoutA_Start',
                                                     texture='dt_nj_waterdrop05')),'jet')
        for change in (dict(name='JOW_DJ_DamSpurt01_fast_particle_params'),
                       dict(texture='apm_spark_01'),dict(emitrate=1),dict(texture=''),
                       dict(type='Ribbon'),dict(blendmode='FixAdd'),
                       dict(name='ParticleBox_10',startradius=5)):
            self.assertNotEqual(plumes['classify'](row|change),'plume')

    def test_tiles(self):
        sprite = [[(200,100,60,150) for _ in range(16)] for _ in range(8)]
        for kind in set(plumes['SOURCES'].values()):
            frames=[bytes(plumes['tile'](sprite,kind,i)) for i in range(17)]
            self.assertEqual(frames[0],frames[16])
            self.assertEqual(len(set(frames)),16)
            for image in frames:
                a=image[3::4]
                self.assertEqual(len(a),1024)
                self.assertGreater(max(a),0)
                self.assertFalse(any(a[:32]+a[-32:]+a[::32]+a[31::32]))
