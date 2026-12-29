"""Guard the less obvious assumptions behind the private performance viewer."""
from datetime import datetime, timedelta, timezone
from pathlib import Path
import tempfile
import unittest

import numpy as np

import frame_pacing
import lobby_load
import translucency
import world_setup


class Timing(unittest.TestCase):
    def test_distance(self):
        samples = "".join(f"Night journey {i/4} {x} 120 44 {hp} 0 17 2 {air}\n"
                          for i, (x, hp, air) in enumerate([(500, 100, 1), (0, 100, 0), (150, 100, 0),
                                                           (151, 100, 0), (850, 0, 0)]))
        result = frame_pacing.journey(samples)
        self.assertEqual(result["metres"], 2)
        self.assertEqual(result["sampled_seconds"], .5)
        self.assertGreater(result["still_seconds"], .1)

    def test_rollover(self):
        start = datetime(2026, 11, 23, 15, 19, 56, tzinfo=timezone.utc)
        log = []
        for i in range(9, 14):
            stamp = (start + timedelta(seconds=i)).strftime("%Y.%m.%d-%H.%M.%S:%f")
            log.append(f"[{stamp}][{100 * i % 1000:3d}]LogTemp: Night exercise skipper {i}s phase 4 x hp 95 gliding 0")
        rows = dict(wall_ms=np.arange(1600) * 10)
        frames = np.rec.fromarrays([rows['wall_ms']], names='wall_ms')
        ref, err, status = frame_pacing.sync(frames, "\n".join(log))
        self.assertEqual(ref, start.timestamp())
        self.assertEqual(err, 0)
        self.assertEqual(status[2], (1100, 4, 95))
        with self.assertRaises(ValueError):
            frame_pacing.sync(frames, log[0])

    def test_overlap_is_a_window(self):
        t = np.array([1., 2., 3.])
        dt = np.array([17., 8., 35.])
        ts = np.arange(0, 5., .05)
        flag = np.zeros(len(ts), dtype=bool)
        flag[[21, 59]] = True
        actual = frame_pacing.mark(t, dt, ts, flag)
        self.assertEqual(actual.tolist(), [True, False, True])
        with self.assertRaises(ValueError):
            frame_pacing.mark(t, dt, ts[:-54], flag[:-54])

    def test_cpu_file(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "meter"
            path.write_text("0.029 10 4 120 game/90 other/30\n0.078 49 5 205 compile/205\n")
            stamps, busy = frame_pacing.sidecar(path)
            self.assertEqual(stamps.tolist(), [.029, .078])
            self.assertEqual(busy.tolist(), [False, True])
            path.write_text("3 2 1 0\n1 2 1 0\n")
            with self.assertRaises(ValueError):
                frame_pacing.sidecar(path)

    def test_nested_spans(self):
        events = [("frame", 0., .02, 0), ("draw", 0., .02, 1),
                  ("lighting", .01, .02, 2), ("TranslucencyLightingVolume", .011, .0116, 3)]
        m = translucency.spans(events)
        self.assertAlmostEqual(m["lighting"], 10.)
        self.assertAlmostEqual(m["TranslucencyLightingVolume"], .6)
        for bad in [(.008, .011, 2), (.015, .03, 3), (.02, .019, 4), (.02, .02, 5)]:
            with self.assertRaises(ValueError):
                translucency.spans(events + [("invalid", *bad)])

    def test_one_lobby_event(self):
        tag = "Night lobby limit 1 cap 15"
        text = "[2026.12.28-23.59.55:012][ 39]LogTemp: " + tag + "\n"
        self.assertEqual(lobby_load.event(text, tag)[1], 39)
        for data in ["", text + text]:
            with self.assertRaises(ValueError):
                lobby_load.event(data, tag)

    def test_assembly(self):
        # New CSV events can first appear after the first header is written.
        labels = "Assemble WallBuild WallRegister WallSections Railroad Background Horizon Offshore"
        head = ["EVENTS", "FrameTime"] + ["PromptKnight/GameThread/" + n for n in labels.split()]
        rows = [head[:3], ["", "10"], ["", "10", "2", "1"], ["", "30", "4", "2"],
                ["", "13"], ["", "20", "4", "", "", "", "1"], ["", "10"], head]
        report = world_setup.metrics(rows, 6)
        self.assertEqual(report["work"]["Assemble"]["total_ms"], 10)
        self.assertEqual(report["work"]["WallBuild"]["frames"], 2)
        self.assertEqual(report["elapsed_ms"], 73)
        self.assertEqual(report["over_25_ms"], 1)
        window = report["entire_capture"]
        self.assertEqual(window["remaining_frames"], 4)
        self.assertEqual(window["peak_ms"], 30)
        self.assertEqual(window["through_assembly_ms"], 73)
        self.assertEqual(window["over_25_ms"], 1)
        with self.assertRaises(ValueError):
            world_setup.metrics(rows[:-1], 6)
        with self.assertRaises(ValueError):
            world_setup.metrics(rows, 5)


if __name__ == "__main__":
    unittest.main()
