"""Regression cases for wrong-map and stationary iPad runs."""
from importlib.util import module_from_spec, spec_from_file_location
from pathlib import Path
import unittest

spec = spec_from_file_location("trace", Path(__file__).resolve().parents[1] / "ipad4-trace.py")
trace = module_from_spec(spec)
spec.loader.exec_module(trace)


class RouteTests(unittest.TestCase):
    def test_map_and_lap(self):
        for city, names in trace.ROUTES.items():
            legs = [(name, 360 + 240*i, 540 + 240*i) for i, name in enumerate(names * 2)]
            trace.validate_route(city, legs)
            for other in trace.ROUTES.keys() - {city}:
                with self.assertRaises(ValueError):
                    trace.validate_route(other, legs)
            with self.assertRaises(ValueError):
                trace.validate_route(city, legs[:-1])

    def test_staging_memory(self):
        names = trace.ROUTES["BA"]
        legs = [(name, 360 + 240*i, 540 + 240*i) for i, name in enumerate(names)]
        samples = [dict(leg=name, footprint=5000+i, resident=4000+i) for i,name in enumerate(names)]
        uploads = [dict(vertices=10), dict(vertices=100)]
        def report(released, memory=samples):
            return trace.staging_summary("BA", legs, memory, released, uploads)
        base = report([0, 0])
        self.assertEqual(base["samples"]["footprint"], list(range(5001, 5015)))
        trace.staging_suite([report([256, 4096]), base])
        for bad in ([0], [240, 2399], [-1, 0]):
            with self.assertRaises(ValueError):
                report(bad)
        with self.assertRaises(ValueError):
            report([0, 0], samples[::-1])
        with self.assertRaises(ValueError):
            trace.staging_suite([base, base])

    def test_rig_comparison(self):
        batch = dict(calls=512, bones=1024, errors=0, base_ns=1024000, direct_ns=512000)
        self.assertIn("us/pose=2.000->1.000 faster=2/2", trace.rig_summary([batch, batch]))
        for field, value in (("calls", 511), ("bones", 0), ("errors", 1), ("direct_ns", 0)):
            with self.assertRaises(ValueError):
                trace.rig_summary([batch, dict(batch, **{field: value})])

    def test_skin_comparison(self):
        legs = [(name, 360 + 240*i, 540 + 240*i) for i, name in enumerate(trace.ROUTES["BA"] * 2)]
        for order in (["skin", "baseline"], ["baseline", "skin"]):
            variants = order * 15
            counts = [dict(vertices=50, single=42, checked=12, errors=0, ms=1.5,
                           compact=50 if mode == "skin" else 0) for mode in variants]
            self.assertEqual(trace.validate_skin("BA", legs, variants, counts)["skin"]["compact"], 750)
            for key, value in (("compact", 49), ("checked", 0), ("errors", 1), ("ms", float("nan")), ("single", 51)):
                bad = [dict(c) for c in counts]
                bad[variants.index("skin")][key] = value
                with self.assertRaises(ValueError):
                    trace.validate_skin("BA", legs, variants, bad)

    def test_particle_programs(self):
        legs = [(name, 360 + 240*i, 540 + 240*i) for i, name in enumerate(trace.ROUTES["BE"] * 2)]
        for order in (["baseline", "particle"], ["particle", "baseline"]):
            variants = order * 15
            counts = [dict(full=0, reduced=7, specialized=7 if mode == "particle" else 0, errors=0)
                      for mode in variants]
            self.assertEqual(trace.validate_particle("BE", legs, variants, counts)["particle"]["reduced"], 105)
            for field, value in (("specialized", 6), ("errors", 1), ("full", 1)):
                bad = [dict(c) for c in counts]
                bad[variants.index("particle")][field] = value
                with self.assertRaises(ValueError):
                    trace.validate_particle("BE", legs, variants, bad)

    def test_discard_counts(self):
        legs = [(name, 360 + 240*i, 540 + 240*i) for i, name in enumerate(trace.ROUTES["BA"] * 2)]
        for order in (["baseline", "discard"], ["discard", "baseline"]):
            variants = order * 15
            counts = [dict(draws=10, tested=8, skipped=6 if mode == "discard" else 0, errors=0)
                      for mode in variants]
            self.assertEqual(trace.validate_discard("BA", legs, variants, counts)["skipped"], 90)
            for field, value in (("skipped", 9), ("tested", 11), ("errors", 1)):
                bad = [dict(c) for c in counts]
                bad[variants.index("discard")][field] = value
                with self.assertRaises(ValueError):
                    trace.validate_discard("BA", legs, variants, bad)
            counts[variants.index("baseline")]["skipped"] = 1
            with self.assertRaises(ValueError):
                trace.validate_discard("BA", legs, variants, counts)

    def test_stationary_and_vertical_cut(self):
        ride = [dict(tick=i, x=i*7, riderY=-3273, z=0) for i in range(180)]
        self.assertTrue(trace.continuous_ride(ride))
        self.assertTrue(trace.continuous_ride(ride[::2]))
        self.assertFalse(trace.continuous_ride([dict(frame, x=0) for frame in ride]))
        ride[-1]["riderY"] = 10
        self.assertFalse(trace.continuous_ride(ride))


if __name__ == "__main__":
    unittest.main()
