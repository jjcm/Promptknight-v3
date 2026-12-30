"""Terminal retention, with synthetic local files. No game server or GPU."""
import hashlib
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import poller
import retention as r


class Retention(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.home = Path(folder.name).resolve()
        self.root = self.home / "prompts-night"
        self.cache = self.home / "sabin-assets"
        self.settings = self.home / "settings"
        self.jobs = self.root / "jobs"
        for p in (self.cache, self.settings, self.jobs):
            p.mkdir(parents=True)
        self.old = self.add(1)
        self.last = [self.add(i) for i in (4, 2, 3)]  # Deliberately out of order.

    def add(self, i, state="ready", delivered=True):
        d = self.jobs / f"p{i:032x}"
        d.mkdir(mode=0o700)
        for sub in ["runs", "Export", "Portraits", "Concepts", "Readers", "Art", "Binds"]:
            (d / sub).mkdir()
        (d / "runs/movie.mp4").write_bytes(b"movie")
        (d / "Concepts/1.png").write_bytes(b"drawing")
        (d / "Readers/people.pt").write_bytes(b"learned")
        (d / "Export/source.glb").write_bytes(b"mesh")
        (d / "preview.png").write_bytes(b"preview")
        (d / "request.json").write_text("{}")
        (d / "distribution").write_text("pinned")
        payload = dict(stage=state)
        if state == "ready":
            for place, ext, kind in (("Export", ".pns", "result"), ("Portraits", ".png", "portrait")):
                data = (d.name + kind).encode()
                (d / place / (d.name + ext)).write_bytes(data)
                payload[kind] = hashlib.sha256(data).hexdigest()
        p = d / "state.json"
        p.write_text(json.dumps(payload))
        os.utime(p, (1000 + i, 1000 + i))
        if delivered:
            r.acknowledged(d)
        return d

    def scratch(self, d):
        tag = d.name[-16:]
        record = dict(id=tag, name=d.name, host="sabin", action="prop")
        tmp = self.cache / tag
        tmp.mkdir()
        r.write(tmp / "job.json", record)
        (tmp / "source.png").write_bytes(b"rebuild")
        r.write(d / "build-0.json", record)
        return tmp

    def run_trim(self):
        return r.sweep(self.root, self.settings)

    def intact(self, d):
        self.assertTrue((d / "runs/movie.mp4").exists())
        self.assertTrue((d / "Export/source.glb").exists())
        self.assertFalse((d / r.CLEAN).exists())

    def removed(self, d):
        for name in ("runs", "Readers", "Concepts", "Binds", "Export/source.glb"):
            self.assertFalse(os.path.lexists(d / name))
        self.assertEqual(r.read(d / r.CLEAN), r.describe(d))
        r.outputs(d, r.describe(d))
        self.assertEqual((d / "preview.png").read_bytes(), b"preview")
        self.assertEqual((d / "request.json").read_text(), "{}")

    def test_last_three_by_generation_across_both_queues(self):
        scratch = self.scratch(self.old)
        recent = self.scratch(self.last[0])
        legacy = dict(r.read(scratch / "job.json"), host="j@sabin")
        r.write(scratch / "job.json", legacy)
        r.write(self.old / "build-0.json", legacy)
        (scratch / "shortcut").symlink_to(recent)
        (self.old / "Art/link").symlink_to(self.last[0])
        (self.old / "assets").symlink_to(self.home)
        protected = self.home / "never-remove"
        protected.write_bytes(b"unrelated")
        working = self.add(5, "track", False)
        pending = self.add(6, "ready", False)
        failed = self.add(7, "failed")
        canceled = self.add(8, "canceled")
        self.assertEqual(self.run_trim(), dict(retained=4, trimmed=2, sculpts=1, deferred=0))
        for d in (self.old, canceled):
            self.removed(d)
        for d in (*self.last, working, pending, failed):
            self.intact(d)
        self.assertFalse(scratch.exists())
        self.assertTrue((recent / "source.png").is_file())
        self.assertEqual(protected.read_bytes(), b"unrelated")
        self.assertFalse((self.old / "assets").is_symlink())
        self.assertEqual(self.run_trim()["trimmed"], 0)
        # A late upload acknowledgement uses the original generation time.
        r.acknowledged(pending)
        r.acknowledged(self.old)
        self.assertEqual(self.run_trim()["trimmed"], 1)
        self.removed(self.last[1])
        self.intact(pending)

    def test_three_failures_survive_successes_restarts_and_delayed_settlement(self):
        failures = {i: self.add(i, "failed", delivered=i != 6) for i in (8, 5, 7, 6)}
        oldest = self.scratch(failures[5])
        latest = self.scratch(failures[8])
        self.assertEqual(self.run_trim(), dict(retained=6, trimmed=1, sculpts=0, deferred=0))
        for d in failures.values():
            self.intact(d)
        newer = self.add(9)
        self.assertEqual(self.run_trim()["trimmed"], 1)
        self.removed(self.last[1])
        self.assertTrue(oldest.exists())
        r.acknowledged(failures[6])
        self.assertEqual(self.run_trim(), dict(retained=6, trimmed=1, sculpts=1, deferred=0))
        self.removed(failures[5])
        self.assertFalse(oldest.exists())
        self.assertTrue(latest.exists())
        for d in (newer, self.last[0], self.last[2], failures[6], failures[7], failures[8]):
            self.intact(d)
        self.assertEqual(self.run_trim()["trimmed"], 0)

    def test_failed_settlement_removes_input_photo_and_keeps_generated_files(self):
        failure = self.add(5, "failed", delivered=False)
        (failure / "reference.jpg").write_bytes(b"private")
        with patch.multiple(poller, ROOT=self.root, SETTINGS=self.settings):
            w = poller.Worker("free", dict(key="unused", release="unused"))
            poller.safe_json(w.journal, dict(id=failure.name, lease="unused"))
            w.settle(failure.name)
        self.assertFalse((failure / "reference.jpg").exists())
        self.intact(failure)
        kept, pending = r.plan(self.jobs)
        self.assertEqual(kept, {*self.last, failure})
        self.assertFalse(pending)
        # Simulate an old worker which had already trimmed this failure.
        r.clean_one(failure, r.describe(failure), self.settings, self.cache)
        self.assertEqual(r.plan(self.jobs), (set(self.last), {}))

    def test_read_only_inventory_shows_partial_failures_separately(self):
        f = self.add(5, "failed")
        self.add(6, "canceled")
        self.add(7, "failed", delivered=False)
        r.write(f / "spec.json", {"name": "Tide Bell", "original": "private description"})
        for role in (f.name, "eyes_" + f.name):
            d = f / "runs" / role / "films"
            d.mkdir(parents=True)
            (d / "filmed.mp4").write_bytes(b"tracked")
            (d / "empty.mp4").touch()
        before = set(self.jobs.rglob("*"))
        public = r.inventory(self.jobs)
        self.assertEqual(len(public["ready"]), 3)
        self.assertEqual(len(public["failed"]), 1)
        self.assertNotIn("Tide Bell", str(public))
        private = r.inventory(self.jobs, titles=True)
        self.assertEqual(private["failed"][0]["title"], "Tide Bell")
        self.assertEqual(private["failed"][0]["films"], 2)
        self.assertNotIn("private description", str(private))
        self.assertNotIn(f.name, str(private))
        self.assertEqual(before, set(self.jobs.rglob("*")))

    def test_active_failure_is_not_retired_while_either_lane_has_a_claim(self):
        failed = self.add(5, "failed")
        held = [self.add(i, "failed") for i in (6, 7, 8)]
        journal = self.settings / "rapid-claim.json"
        r.write(journal, {"id": failed.name})
        self.assertEqual(self.run_trim()["deferred"], 1)
        self.intact(failed)
        journal.unlink()
        self.assertEqual(self.run_trim()["trimmed"], 1)
        self.removed(failed)
        for d in held:
            self.intact(d)

    def test_new_delivery_triggers_cleanup_without_another_claim(self):
        newer = self.add(5, delivered=False)
        with patch.multiple(poller, ROOT=self.root, SETTINGS=self.settings):
            w = poller.Worker("rapid", dict(key="unused", release="unused"))
            poller.safe_json(w.journal, dict(id=newer.name, lease="unused"))
            w.settle(newer.name)
            self.assertFalse(w.journal.exists())
        self.removed(self.old)
        self.removed(self.last[1])
        self.intact(newer)

    def test_render_and_submission_locks_protect_old_job(self):
        for name in ("run.lock", "entry.lock"):
            with r.exclusive(self.old / name):
                self.assertEqual(self.run_trim()["deferred"], 1)
                self.intact(self.old)
        for lane in poller.LANES:
            journal = self.settings / (lane + "-claim.json")
            r.write(journal, {"id": self.old.name})
            self.assertEqual(self.run_trim()["deferred"], 1)
            self.intact(self.old)
            journal.unlink()
        self.assertEqual(self.run_trim()["trimmed"], 1)

    def test_stale_and_partial_records_fail_closed(self):
        (self.last[0] / "state.json").write_text('{"stage":"queue"}')
        with self.assertRaises(ValueError):
            self.run_trim()
        self.intact(self.old)

    def test_corrupt_artifact_never_loses_sources(self):
        (self.old / "Export" / (self.old.name + ".pns")).write_bytes(b"corrupt")
        self.assertEqual(self.run_trim()["deferred"], 1)
        self.intact(self.old)

    def test_no_shared_or_unknown_cache_removal(self):
        scratch = self.scratch(self.old)
        r.write(scratch / "job.json", dict(name=self.last[0].name))
        self.assertEqual(self.run_trim()["deferred"], 1)
        self.intact(self.old)
        self.assertTrue((scratch / "source.png").exists())
        r.write(self.old / "build-0.json", dict(id="../../unrelated"))
        self.assertEqual(self.run_trim()["deferred"], 1)
        self.intact(self.old)

    def test_linked_root_and_external_files(self):
        other = self.home / "model"
        other.write_bytes(b"shared")
        os.link(other, self.old / "Binds/piece")
        self.assertEqual(self.run_trim()["deferred"], 1)
        self.intact(self.old)
        (self.jobs / ("p" + "e"*32)).symlink_to(self.home)
        with self.assertRaises(ValueError):
            self.run_trim()
        self.assertEqual(other.read_bytes(), b"shared")

    def test_other_lane_and_interrupted_sweep(self):
        with r.exclusive(self.jobs, directory=True):
            with self.assertRaises(BlockingIOError):
                self.run_trim()
        scratch = self.scratch(self.old)
        remove = r.discard
        def stop(p):
            if p == self.old / "runs":
                raise OSError("reboot")
            remove(p)
        with patch.object(r, "discard", side_effect=stop):
            self.assertEqual(self.run_trim()["deferred"], 1)
        self.assertFalse((self.old / r.CLEAN).exists())
        self.assertFalse(scratch.exists())
        self.assertEqual(self.run_trim()["trimmed"], 1)
        self.removed(self.old)


if __name__ == "__main__":
    unittest.main()
