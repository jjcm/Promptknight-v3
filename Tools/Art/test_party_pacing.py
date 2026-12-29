"""Timing analysis must reject incomplete traces or unmatched teams."""
from hashlib import sha256
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import party_pacing


class PartyStart(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def make_run(self, folder, seed=53, variant=""):
        home = self.root / folder / "0"
        home.mkdir(parents=True)
        log = (f"LogCsvProfiler: commandline= -NightNoFrames -NightSeed={seed} -ResX=2100 -ResY=900 "
               "-RenderOffscreen -NoSound t.MaxFPS 54\n"
               f"not for export {variant}\n"
               "[2026.12.29-12.00.16:000] Night reserved slot 0, humans 2, party 2\n"
               f"[2026.12.29-12.00.18:000] Night launch 2 humans on seed {seed}\n"
               "[2026.12.29-12.00.21:000] Night cast ready 32 in 3.00 s\n"
               "[2026.12.29-12.00.29:012] Night online test phase 3 net 2\n"
               "Night rescue verified glider above blocked doors\n").encode()
        (home / "game.log").write_bytes(log)
        (home / "timers.csv").write_text("Id,Name\n4,FEngineLoop::Tick\n")
        (home / "threads.csv").write_text("Id,Name\n7,GameThread\n8,RenderThread\n")
        cuts = list(range(5000, 18001, 20)) + list(range(18100, 30001, 20))
        (home / "game.csv").write_text("ThreadId,TimerId,StartTime,EndTime,Depth\n8,4,12,26,0\n7,4,12,16,1\n"
                                       + "".join(f"7,4,{s/1000},{e/1000},0\n" for s,e in zip(cuts, cuts[1:])))
        phase = dict(frames=300, over25=1, over50=0, over100=0, peak=34.2)
        timing = dict.fromkeys(["countdown", "drop", "battle"], phase)
        common = dict(rank=1, rescue=True, team=dict(revives=1, returns=1))
        clients = [dict(platform="Mac arm64", slot=0, signature=sha256(log).hexdigest(),
                        traced=True, timing=timing, **common),
                   dict(platform="Linux x86_64", slot=1, dropSeconds=8, **common)]
        (home.parent / "verified.json").write_text(json.dumps(
            dict(fighters=32, humans=2, groupSize=2, seed=seed, clients=clients)))
        return home

    def test_no_untrusted_log_text_or_nested_timers(self):
        self.make_run('a')
        self.make_run('b', variant="private")
        result = party_pacing.compare(self.root, [('a', 'b')])
        self.assertNotIn("private", json.dumps(result))
        sample = result[0]['after']
        self.assertEqual(sample['peak_ms'], 100)
        self.assertEqual(sample['p95_ms'], 20)
        self.assertEqual(sample['over_50_ms'], 1)
        self.assertEqual(sample['reserve_to_drop_s'], 13.012)

    def make_guest(self, folder, immediate=False):
        host = self.make_run(folder)
        guest = host.parent / "1"
        guest.mkdir()
        for name in ("game.csv", "timers.csv", "threads.csv"):
            (guest / name).write_bytes((host / name).read_bytes())
        log = ((host / "game.log").read_text()
               .replace("ResX=2100", "ResX=1600").replace("slot 0", "slot 1")
               .replace("Night launch 2 humans on seed 53", "Night online test phase 2 net 3")
               .replace("phase 3 net 2", "phase 3 net 3"))
        if immediate:
            log = log.replace("-NightNoFrames", "-NightNoFrames -NightImmediateSites")
        else:
            log += "Night staged 20 incoming sites\nNight staged 31 incoming sites\n"
        raw = log.encode()
        (guest / "game.log").write_bytes(raw)
        path = guest.parent / "verified.json"
        run = json.loads(path.read_text())
        local, visitor = run["clients"]
        visitor.update(traced=True, platform="Mac arm64", signature=sha256(raw).hexdigest(),
                       timing=local.pop("timing"), sharedArt=True)
        local.update(traced=False, platform="Linux x86_64")
        path.write_text(json.dumps(run))
        return host

    def test_guest_uses_the_entire_available_connection_window(self):
        self.make_guest("control")
        self.make_guest("travel")

        def update(key, change):
            root = self.root / key
            path = root / "1/game.log"
            raw = change(path.read_text()).encode()
            path.write_bytes(raw)
            run = json.loads((root / "verified.json").read_bytes())
            run["clients"][1]["signature"] = sha256(raw).hexdigest()
            (root / "verified.json").write_text(json.dumps(run))

        update("control", lambda s: s.replace("-NightNoFrames", "-NightNoFrames -NightKeepLobbyBodies"))
        message = ("Night travel bodies 0 to 3 target 7 in 1.230 ms\n"
                   "Night travel bodies 3 to 6 target 7 in 2.385 ms\n"
                   "Night travel sent 12 mesh sections for disposal\n")
        update("travel", lambda s: s.replace("[2026.12.29-12.00.18", message + "[2026.12.29-12.00.18"))
        pair = [("control", "travel")]
        for name, rows in [("timers.csv", "9,NightGuestCleanup\n"),
                           ("game.csv", "7,9,17,17.00123,4\n7,9,17.1,17.102385,4\n")]:
            with (self.root / "travel" / "1" / name).open("a") as f:
                f.write(rows)
        result, = party_pacing.compare(self.root, pair, travel=True)
        self.assertEqual(result["after"]["over_25_ms"], 1)
        self.assertEqual(result["after"]["excess_25_ms"], 75)
        self.assertEqual(result["after"]["cleanup"], dict(groups=7, retired=6, steps=2, sections=12,
                         tracker=False, kept=False, cap=54, during_queue=False, peak_ms=2.385, total_ms=3.615))
        path = self.root / "travel/1/game.csv"
        raw = path.read_text()
        path.write_text(raw.replace("7,9,17,", "7,9,4,"))
        with self.assertRaisesRegex(ValueError, "every step"):
            party_pacing.compare(self.root, pair, travel=True)
        path.write_text(raw)
        update("travel", lambda s: "Night travel queued teammate\n" + s.replace("3 to 6", "3 to 7"))
        with self.assertRaisesRegex(ValueError, "guest graphics"):
            party_pacing.compare(self.root, pair, travel=True)
        update("travel", lambda s: s.replace("Night travel sent", "Night travel hidden meshes 9 of 9\nNight travel sent"))
        stats = party_pacing.compare(self.root, pair, travel=True)[0]["after"]["cleanup"]
        self.assertTrue(stats["during_queue"])
        self.assertEqual(stats["hidden_meshes"], 9)
        with self.assertRaisesRegex(ValueError, "intact collision"):
            party_pacing.compare(self.root, [("travel", "control")], travel=True)
        update("travel", lambda s: s.replace("MaxFPS 54", "MaxFPS 120"))
        with self.assertRaisesRegex(ValueError, "frame caps"):
            party_pacing.compare(self.root, pair, travel=True)
        update("control", lambda s: s.replace("MaxFPS 54", "MaxFPS 120"))
        self.assertEqual(party_pacing.compare(self.root, pair, travel=True)[0]["after"]["cleanup"]["cap"],120)
        for key in ("control","travel"):
            update(key, lambda s: s.replace("MaxFPS 120", "MaxFPS 54"))
        update("travel", lambda s: s.replace("-NightNoFrames", "-NightNoFrames -LLM"))
        with self.assertRaisesRegex(ValueError, "memory trackers"):
            party_pacing.compare(self.root, pair, travel=True)
        update("travel", lambda s: s.replace("3 to 7", "2 to 5"))
        with self.assertRaisesRegex(ValueError, "Nonconsecutive"):
            party_pacing.compare(self.root, pair, travel=True)

    def test_guest_order_and_site_counts(self):
        self.make_guest("revised")
        host = self.make_guest("old", immediate=True)
        rows = party_pacing.compare(self.root, [("old", "revised")], True)
        self.assertEqual(rows[0]["after"]["sites"], 51)
        with self.assertRaisesRegex(ValueError, "immediate baseline"):
            party_pacing.compare(self.root, [("revised", "old")], True)
        (host / "game.log").write_text("unverified")
        with self.assertRaisesRegex(ValueError, "Changed host log"):
            party_pacing.read(host.parent, True)

    def test_distinct_matching_runs(self):
        self.make_run('a')
        self.make_run('b', seed=10)
        with self.assertRaisesRegex(ValueError, "Mismatched"):
            party_pacing.compare(self.root, [('a','b')])
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            party_pacing.compare(self.root, [('a','a')])

    def test_missing_interval_or_changed_log(self):
        home = self.make_run('a')
        path = home / "game.csv"
        path.write_text(path.read_text().replace("7,4,18.0,18.1,0\n", ""))
        with self.assertRaisesRegex(ValueError, "Missing or overlapping"):
            party_pacing.read(home.parent)
        (home / "game.log").write_text("changed")
        with self.assertRaisesRegex(ValueError, "Changed host log"):
            party_pacing.read(home.parent)


if __name__ == "__main__":
    unittest.main()
