"""Regression tests for the countdown profiler and numeric placement receipts."""
from pathlib import Path
import tempfile
import unittest

import numpy as np

import boarding
import formation


class Boarding(unittest.TestCase):
    def test_measures_full_engine_frames_and_ticks_separately(self):
        source = "Night cast ready 100 in 1.71 s"
        trace = np.rec.fromarrays([[0, 2, 2, 2, 3], [0, 100, 100, 100, 100], [0., 55., 93., 113., 133.]],
                                  names="phase,active,wall_ms")
        keys = "EVENTS,FrameTime,PromptKnight/Sample,PromptKnight/GameThread/Simulation\n"
        data = ",21,1,0\n,11,2,2\n,92,3,56\n,10,4,1\n,18,5,0\n"
        with tempfile.TemporaryDirectory() as private:
            p = Path(private) / "engine.csv"
            p.write_text(keys + data + keys)
            report = boarding.frames(source, trace, p)
            self.assertEqual(report["frames"], 3)
            self.assertEqual(report["peak_ms"], 92)
            self.assertEqual(report["peak_tick_ms"], 55)
            self.assertEqual(report["section_peaks_ms"]["Simulation"], 56)
            self.assertEqual(report["over_50_ms"], 1)
            for bad in (data.replace("92,3", "92,2"), data.replace("92,3", "NaN,3"),
                        data.replace("92,3", "292,3"), data.replace(",10,4,1\n", "")):
                p.write_text(keys + bad + keys)
                with self.assertRaises(ValueError):
                    boarding.frames(source, trace, p)

    def test_layout_uses_all_fields(self):
        data = ",".join(formation.HEADER) + "\n"
        data += "".join(k + ",0,6,7,8,9,0,1,2,3,4\n" for k in ("start", "motor", "chest", "event"))
        with tempfile.TemporaryDirectory() as private:
            a = Path(private) / "reference"
            b = Path(private) / "candidate"
            for folder in (a, b):
                folder.mkdir()
                (folder / "p111.csv").write_text(data)
            self.assertEqual(formation.compare(a, b)["total"], 4)
            with self.assertRaises(ValueError):
                formation.compare(a, a)
            for bad in (data.replace(",6,", ",nan,"), data.replace(",2,3,", ",2,4,"),
                        data.replace("chest,0", "chest,1"), data.replace("chest,0", "clinic,0")):
                (b / "p111.csv").write_text(bad)
                with self.assertRaises(ValueError):
                    formation.compare(a, b)


if __name__ == "__main__":
    unittest.main()
