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

    def fixture(self, path, mode="full", value=7.5, project=None, control=7.5):
        (path / "Saved/Views").mkdir(parents=True)
        (path / "Saved/QA/Timing").mkdir(parents=True)
        plan = []
        log = ["-NightNoFrames -NightTiming -NoVSync -NightStocked=8179 -NightQuality=0 "
               f"-ResX={pace.detail.WIDTH} -ResY={pace.detail.HEIGHT} -NightStillFrames={pace.HOLD}",
               "Night scale settings group=100.00 render=100.00"]
        if project:
            log.append(str(project / "PromptsNight.uproject"))
        cameras = pace.BUILD_VIEWS if project else pace.VIEWS
        fixed = pace.BUILD_CONTROL if project else pace.CONTROL
        if mode == "full":
            log.append("-NightOriginalTrim")
        data = ["wall_ms,game,render,rhi,gpu", "0,1,1,1,1"]
        for camera, label, pose in pace.views(cameras):
            plan.append(",".join(map(str, (label, *pose))))
            log.append(f"Night survey timing {label} rows {len(data)}-{len(data)+pace.HOLD-1} cap 0.00")
            for i in range(pace.HOLD):
                frame = len(data) - 1
                duration = control if camera in fixed else value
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

    def test_two_builds_separate_control_drift_from_hotel_cost(self):
        old = self.root / "old"
        for i, mode in enumerate(pace.BUILD_ORDER):
            project = old if mode == "before" else pace.detail.ROOT
            # The second pair has +1.5 ms of ambient drift on top of
            # a genuine +0.25 ms change at the ten hotel cameras.
            self.fixture(self.root / f"{i}-{mode}", mode, [8, 8.25, 9.75, 8][i],
                         project, [8, 8, 9.5, 8][i])
        report = pace.run(self.root, pace.BUILD_ORDER, True, old)
        self.assertEqual(report["controls"], ["Fields", "Uphill"])
        self.assertEqual(report["paired_median_ms_after_minus_before"]["hotel"]["gpu"], [.25, 1.75])
        self.assertEqual(report["above_control_ms"]["gpu"], [.25, .25])
        self.assertEqual(sum(sum(run["gpu_samples"].values()) for run in report["runs"]), 7920)
        with self.assertRaisesRegex(ValueError, "different project"):
            pace.run(self.root, pace.BUILD_ORDER, True, pace.detail.ROOT)
        with self.assertRaisesRegex(ValueError, "Unexpected project"):
            pace.run(self.root, pace.BUILD_ORDER, True, self.root / "wrong")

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
