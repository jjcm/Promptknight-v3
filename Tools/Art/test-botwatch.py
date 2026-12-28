"""Regression checks for the offline rival telemetry report."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from botwatch import stationary, summarize, verify_rate


def tick(dt):
    return f"Night exercise sights 23s phase 4 dt {dt} roster 100 alive 87\n"


def census(t, actor=1, status=8, target=-1, x=0, y=0):
    return (f"Night census {t} 1 0 0 191500 26348 937 134000 "
            f"{actor},{x},{y},2200,100,50,-1,{status},{target},0\n")


class BotwatchTest(unittest.TestCase):
    def test_actual_step(self):
        for hz, dt in [(24, ".0417"), (30, "0.0333"), (60, "0.0167"), (120, "0.0083")]:
            with self.subTest(hz=hz):
                verify_rate(tick(dt) * 2, hz)
        for sample in ("", tick(".0083"), tick(".0333") + tick(".0083")):
            with self.assertRaises(ValueError):
                verify_rate(sample, 30)

    def test_resets(self):
        first = "".join(census(t) for t in range(11))
        last = "".join(census(t) for t in range(12, 23))
        self.assertEqual(stationary(first + census(11) + last), {"longest_sec": 22, "over_20_sec": 1})
        for interrupt in ("", census(11, status=1), census(11, status=2), census(11, status=4),
                          census(11, target=0), census(11, x=301), census(11, y=-301)):
            with self.subTest(interrupt=interrupt):
                self.assertEqual(stationary(first + interrupt + last), {"longest_sec": 10, "over_20_sec": 0})

    def test_idle_and_player_are_excluded_from_sprints(self):
        samples = "".join(census(t, status=0) + census(t, actor=0) for t in range(28))
        self.assertEqual(stationary(samples, 1300, sprinting=True), {})
        self.assertEqual(stationary(samples)["over_20_sec"], 1)
        # A switchback can leave the small square while still looping.
        samples = "".join(census(t, x=(t % 2)*1200) for t in range(27))
        self.assertEqual(stationary(samples)["longest_sec"], 0)
        self.assertEqual(stationary(samples, 1300, sprinting=True)["longest_sec"], 26)

    def test_exercises(self):
        with TemporaryDirectory() as d:
            log = Path(d) / "run.log"
            flags = "-NightSandbox -NightSeed=8179 -NightHz=30 -NightRivals -NightFront=5 "
            log.write_text(flags + "-NightBotParcels\n" + tick("0.0333") +
                           "Night bot parcels passed: 7 deliveries, 56 reachable positions\n")
            self.assertEqual(summarize(log), {"fixture": "NightBotParcels", "seed": 8179, "weather": "snow",
                                               "hz": 30, "drops": {"deliveries": 7, "approaches": 56}})
            run = flags + "-NightBotMill -NightMillHeading=-45\n" + tick("0.0333")
            run += "Night bot mill passed: cleared tea mill and reached the street in 3.73 s\n"
            log.write_text(run)
            self.assertEqual(summarize(Path(d))["heading_deg"], 315)
            self.assertEqual(summarize(log)["elapsed_sec"], 3.73)
            for bad in (run.replace("-NightSandbox", ""), run.replace("passed", "stopped"),
                        run.replace("Front=5", "Front=8"), run + "Fatal error: abort"):
                log.write_text(bad)
                with self.assertRaises(ValueError):
                    summarize(log)


if __name__ == "__main__":
    unittest.main()
