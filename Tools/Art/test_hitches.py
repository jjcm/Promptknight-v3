"""Reject misleading frame comparisons and preserve captures with late CSV fields."""
from pathlib import Path
import tempfile
import unittest
import numpy as np

from hitches import dxvk_cache, flight_path, hardware, launch_rate, launcher_record, measure, scopes, settings


class Hitches(unittest.TestCase):
    @staticmethod
    def drive():
        rows = np.zeros(101, [(key, "f8") for key in
                            "wall_ms phase active elapsed game render rhi gpu wait".split()])
        rows["wall_ms"] = np.arange(101) * 9
        rows["phase"][1:] = 4
        rows["active"] = 1
        rows["elapsed"][1:] = np.round(np.arange(100) / 60, 4)
        return rows

    def test_first_frame_includes_interval_from_countdown(self):
        rows = self.drive()
        rows["wall_ms"][1:] += 18
        row = measure(rows, "first_hud")
        self.assertEqual((row["frames"], row["peak_tick"], row["peak_ms"]), (6, 0, 27))

    def test_no_outlier_filter(self):
        rows = self.drive()
        rows["wall_ms"][14:] += 270
        row = measure(rows, "garage")
        self.assertEqual((row["frames"], row["peak_tick"], row["peak_ms"]), (33, 13, 279))
        self.assertEqual(row["over_250_ms"], 1)

    def test_incomplete_or_mismatched_windows(self):
        for field, value in (("elapsed", .101), ("phase", 2), ("wall_ms", 9), ("gpu", np.nan), ("active", 99)):
            data = self.drive()
            data[field][8] = value
            with self.subTest(field), self.assertRaises(ValueError):
                measure(data, "garage")
        with self.assertRaises(ValueError):
            measure(self.drive()[:30], "garage")

    def test_audio_mode(self):
        args = ("LogCsvProfiler: Display: commandline= -ResX=2560 -ResY=1440 -NightQuality=0 "
                "-NightExercise=skipper -NightTiming -NightFly -NoVSync -RenderOffscreen "
                "-NightHz=60 -NightSkin=sol -NightRealtime -NonRealtimeAudio\n"
                "Night scale settings group=100.00 render=100.00\n")
        active = (args + "Initializing audio mixer using platform API: 'NonRealtime'\n"
                  "Audio device 1 render mode: NonRealtime\n")
        self.assertEqual(settings(active, True)["audio"], "offline")
        quoted = active.replace(" -NightQuality=0", "").replace("commandline=", 'commandline=""')
        quoted = quoted.replace("-NonRealtimeAudio\n", '-NonRealtimeAudio -NightQuality=0""\n')
        self.assertEqual(settings(quoted, True), settings(active, True))
        silent = args.replace("-NonRealtimeAudio", "-NoSound")
        self.assertNotIn("audio", settings(silent, True))
        self.assertNotIn("memory_tracker", settings(silent, True))
        self.assertTrue(settings(silent.replace("-NoSound", "-LLM -NoSound"), True)["memory_tracker"])
        for data in [args, active.replace("-NightFly", "-NightFly -NoSound"),
                     active.replace("-NonRealtimeAudio", "-DeterministicAudio")]:
            with self.assertRaises(ValueError):
                settings(data, True)

    def test_reported_hardware_uses_only_known_labels(self):
        def sample(system="Windows", api="D3D12", device="private player name"):
            return "".join(f'LogCsvProfiler: Display: Metadata set : {key}="{value}"\n'
                           for key, value in (("platform", system), ("rhiname", api), ("gpu", device)))
        self.assertEqual(hardware(sample()), dict(renderer="d3d12", device="Other GPU"))
        self.assertEqual(hardware(sample(api="Vulkan"))["renderer"], "windows-vulkan")
        self.assertEqual(hardware(sample("Linux", "Vulkan"))["renderer"], "vulkan")
        self.assertEqual(hardware(sample("Mac", "Metal", "Apple M2 Ultra"))["device"], "Apple M2 Ultra")
        for bad in (sample("Mac", "D3D11"), sample() + sample(), sample("Unknown", "API"), ""):
            with self.assertRaises(ValueError):
                hardware(bad)

    def test_vsync_off_is_independent_of_engine_limit(self):
        log = "-NoVSync\nLogWorld: Bringing World /Engine/Maps/Entry.Entry up for play (max tick rate 120) at 07:00"
        self.assertEqual(launch_rate(log), 120)
        self.assertEqual(launch_rate(log.replace("120", "0")), 0)
        for bad in ("-NoVSync", log + log, log + "\n-ExecCmds=t.MaxFPS 0", log + "\nt.maxfps=60",
                    log + "\nt.MaxFPS = 75", log + "\nt.MaxFPS=-1"):
            with self.assertRaises(ValueError):
                launch_rate(bad)

    def test_empty_and_fresh_driver_caches(self):
        prefix = 'b' * 64 + '  PromptKnight.sh\n'
        self.assertEqual(launcher_record(prefix + 'No NVIDIA disk cache\n')["cache_kib"], 0)
        self.assertEqual(launcher_record(prefix + 'driver cache KiB 64512\n')["cache_kib"], 64512)
        for wrong in ('driver cache KiB 0', 'driver cache KiB -2', 'driver cache KiB 12\nother', ''):
            with self.assertRaises(ValueError):
                launcher_record(prefix + wrong)

    def test_drop_covers_the_turn_and_first_local_lights(self):
        rows = np.zeros(1051, dtype=self.drive().dtype)
        rows["wall_ms"] = np.arange(len(rows)) * 11
        rows["phase"][1:] = 3
        rows["active"] = 100
        rows["elapsed"][1:] = np.round(np.arange(1050) / 60, 4)
        rows["wall_ms"][1:] += 28
        rows["wall_ms"][965:] += 192
        self.assertEqual(measure(rows, "flight")["over_25_ms"], 0)
        result = measure(rows, "drop")
        self.assertEqual((result["frames"], result["peak_tick"], result["over_25_ms"]), (1050, 964, 2))
        self.assertEqual([x["tick"] for x in result["long_frames"]], [0, 964])
        self.assertEqual(result["long_frames"][1]["duration_ms"], 203)
        with self.assertRaises(ValueError):
            measure(rows[:-1], "drop")

    def test_dxvk_uses_the_same_roof_tick_even_if_the_worst_frame_moves(self):
        rows = np.zeros(3, dtype=self.drive().dtype)
        rows["wall_ms"] = [100, 174, 187.5]
        rows["phase"] = 3
        rows["elapsed"] = np.round(np.arange(963, 966) / 60, 4)
        log = "Cache before 9156\nFinal driver cache bytes 7020\n"
        self.assertEqual(dxvk_cache(log, rows),
                         dict(starting_cache_bytes=9156, final_nvidia_bytes=7020, roof_ms=13.5))
        for bad in ("", log * 2, log.replace("7020", "0"), log.replace("9156", "-1")):
            with self.assertRaises(ValueError):
                dxvk_cache(bad, rows)
        with self.assertRaises(ValueError):
            dxvk_cache(log, rows[:-1])

    def test_glide_rejects_a_missed_turn_or_changed_route(self):
        ticks = (32, 37, 38, 39, 41, 42, 50, 72, 168, 300, 480, 720, 900)
        positions = "".join(f"Night glide {i} {tick/60:.3f} -2.0 3.0 {900-tick}.0\n"
                            for i, tick in enumerate(ticks))
        self.assertNotEqual(flight_path(positions), flight_path(positions.replace("3.0 ", "4.0 ", 1)))
        for changed in (positions.split("\n", 1)[1], positions.replace("0.617", "0.633"),
                        positions.replace("glide 8 ", "glide 9 "), positions * 2):
            with self.assertRaises(ValueError):
                flight_path(changed)

    def test_profile_header_growth(self):
        with tempfile.TemporaryDirectory() as folder:
            home = Path(folder)
            dest = home / "Saved/Profiling/CSV"
            dest.mkdir(parents=True)
            data = ("EVENTS,PromptKnight/Sample\n" + "a" * 180000 + ",1\n,2,3.7\n"
                    "EVENTS,PromptKnight/Sample,PromptKnight/GameThread/Cars\n[HasHeaderRowAtEnd],1\n")
            (dest / "example.csv").write_text(data)
            self.assertEqual(scopes(home, {0, 1})["peak_section_ms"], {"Cars": 3.7})
            with self.assertRaises(ValueError):
                scopes(home, {1, 2})


if __name__ == "__main__":
    unittest.main()
