"""Exercise the motion audit without storing player keys or game files."""
from io import StringIO
import unittest

from check_recovery import RATES, verify


def take(rates=(60,), edit=None):
    rows = StringIO()
    print("skin,hz,t,knocked,gun,low,high,root_step,head_speed,turn,change", file=rows)
    for hz in rates:
        for tick in range(-(hz // 10), 10 * hz + 1):
            t = tick / hz
            down = int(0 <= t < 8.6)
            row = dict(skin="private-example", hz=hz, t=f"{t:.5f}", knocked=down, gun=-down,
                       low=-.2, high=94., root_step=180. / hz, head_speed=128., turn=1., change=42. * down)
            if edit is not None and edit(tick, row):
                continue
            print(*row.values(), file=rows, sep=",")
    rows.seek(0)
    return rows


class RecoveryTest(unittest.TestCase):
    def test_full_sweep(self):
        result = verify(take(RATES), 1)
        self.assertEqual(result["samples"], 3732)
        self.assertEqual(result["peak_prone_root_cm_per_60hz"], 3.)
        self.assertNotIn("private-example", str(result))

    def test_missing_sample_rate_or_skin(self):
        for n, rates in ((1, RATES), (2, (60,)), (0, (60,)), (1, (60, 60)), (1, (45,))):
            with self.subTest(n=n, rates=rates), self.assertRaises(ValueError):
                verify(take(), n, rates)

    def test_clock(self):
        for missing in (-6, 0, 220, 600):
            with self.subTest(missing=missing), self.assertRaises(ValueError):
                verify(take(edit=lambda t, _: t == missing), 1, (60,))

    def test_pose_errors(self):
        for tick, field, value in [(0, "gun", 0), (515, "knocked", 0), (516, "gun", -1),
                                   (214, "low", -1.51), (34, "turn", 46), (600, "change", .6),
                                   (205, "root_step", 9), (312, "head_speed", "nan")]:
            def edit(t, row):
                if t == tick:
                    row[field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                verify(take(edit=edit), 1, (60,))

    def test_static_crawl_and_motion(self):
        for key in ("turn", "change"):
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify(take(edit=lambda _, row: row.update({key: 0})), 1, (60,))


if __name__ == "__main__":
    unittest.main()
