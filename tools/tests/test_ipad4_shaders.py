"""Small synthetic checks for paired shader traces without device data."""
import contextlib
import io
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ipad4_shaders as trace


class ShaderReportTests(unittest.TestCase):
    def setUp(self):
        self.legs = [(str(i % 15), 360 + 240*i, 540 + 240*i) for i in range(30)]
        self.variants = ["baseline"]*15 + ["revisit"]*15
        ticks = [75, 330] + [leg[1] for leg in self.legs]
        self.rows = [dict(tick=t, pre_ms=5, draw_ms=100 if t in (330, 360) else 12, swap_ms=2, thread_ms=15)
                     for t in ticks]
        self.frames = [f"shader_frame {t} 0 0 0 0 1 .01 0 0 {int(t == 330)} 0 10 1 4 .01" for t in ticks]
        self.events = ["shader_event 330 5 first glDrawElements 0"]

    def report(self):
        stream = io.StringIO()
        with contextlib.redirect_stdout(stream):
            trace.report("BE", self.rows, self.legs, self.variants, self.frames, self.events)
        return stream.getvalue()

    def test_cut_is_separate(self):
        text = self.report()
        self.assertIn("cut tick=330", text)
        self.assertIn("timed tick=360", text)
        self.assertIn("1 over 100ms", text)

    def test_unmatched_cities_do_not_pool(self):
        with contextlib.redirect_stdout(io.StringIO()) as stream:
            cold = trace.report("BE", self.rows, self.legs, self.variants, self.frames, self.events)
            warm = trace.report("BO", self.rows, self.legs, self.variants, self.frames, self.events, [(1, 5)])
            trace.suite([cold, warm])
        self.assertIn("Skipping pooled results", stream.getvalue())

    def test_wrong_order(self):
        self.variants[4] = "revisit"
        with self.assertRaises(ValueError):
            self.report()

    def test_missing_event(self):
        self.events[0] = "shader_event 330 7 repeat glDrawArrays 1"
        with self.assertRaises(ValueError):
            self.report()

    def test_missing_frame(self):
        self.frames.pop()
        with self.assertRaises(ValueError):
            self.report()


if __name__ == "__main__":
    unittest.main()
