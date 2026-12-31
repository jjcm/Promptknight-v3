"""No Unreal, GPU or captured player data required."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sunspire_pacing as pace


class Timing(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def fixture(self, path, mode="full", value=7.5):
        (path / "Saved/Views").mkdir(parents=True)
        (path / "Saved/QA/Timing").mkdir(parents=True)
        plan = []
        log = ["-NightNoFrames -NightTiming -NoVSync -NightStocked=8179 -NightQuality=0 "
               f"-ResX={pace.detail.WIDTH} -ResY={pace.detail.HEIGHT} -NightStillFrames={pace.HOLD}",
               "Night scale settings group=100.00 render=100.00"]
        if mode == "full":
            log.append("-NightOriginalTrim")
        data = ["wall_ms,game,render,rhi,gpu", "0,1,1,1,1"]
        for camera, label, pose in pace.views():
            plan.append(",".join(map(str, (label, *pose))))
            log.append(f"Night survey timing {label} rows {len(data)}-{len(data)+pace.HOLD-1} cap 0.00")
            for i in range(pace.HOLD):
                frame = len(data) - 1
                duration = 7.5 if camera in pace.CONTROL else value
                if i < pace.WARM or i >= pace.HOLD-pace.TAIL:
                    duration = 250.
                data.append(f"{frame*8},1,2,3,{duration}")
        log.append("Night times recorded spiregpu")
        (path / "measure.log").write_text("\n".join(log))
        (path / "Saved/Views/bench.csv").write_text("\n".join(plan))
        (path / "Saved/QA/Timing/spiregpu.csv").write_text("\n".join(data))

    def test_paired_order_window_and_controls(self):
        for i, (mode, cost) in enumerate(zip(pace.ORDER, [7., 6., 8., 8.5], strict=True)):
            self.fixture(self.root / f"{i}-{mode}", mode, cost)
        report = pace.run(self.root, pace.ORDER, True)
        delta = report["paired_median_ms_adaptive_minus_full"]
        self.assertEqual(delta["wide"]["gpu"], [-1., -.5])
        self.assertEqual(delta["near_and_zoom"]["gpu"], [0., 0.])
        self.assertEqual(report["samples_per_view"], 165)
        self.assertEqual(report["runs"][1]["milliseconds"]["wide"]["gpu"], [6., 6.])

    def test_refuse_mismatched_or_contaminated_comparisons(self):
        self.fixture(self.root)
        path = self.root / "measure.log"
        good = path.read_text()
        for cause, bad in {
            "limiter": good.replace("cap 0.00", "cap 120.00", 1),
            "scale": good.replace("render=100", "render=85"),
            "missing": good.replace("Night survey timing Door0", "Lost"),
            "short": good.replace("rows 2-91", "rows 2-90"),
            "wrong build": good.replace("-NightOriginalTrim", ""),
            "readback": good + "\nTracing Screenshot",
        }.items():
            with self.subTest(cause=cause):
                self.assertNotEqual(bad, good)
                path.write_text(bad)
                with self.assertRaises(ValueError):
                    pace.parse(self.root, "full")
        path.write_text(good)
        sheet = self.root / "Saved/Views/bench.csv"
        sheet.write_text(sheet.read_text().replace(",water", ",land", 1))
        with self.assertRaises(ValueError):
            pace.parse(self.root, "full")


if __name__ == "__main__":
    unittest.main()
