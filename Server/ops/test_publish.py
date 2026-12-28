"""Offline checks for independent, tested client releases. No upload credentials needed."""
import hashlib
import json
import shlex
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import publish


class Release(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        for name in ("Config", "Builds", "staged", "live"):
            (self.root / name).mkdir()
        (self.root / "Config/DefaultGame.ini").write_text("ProjectVersion=0.5.0\n")
        values = patch.multiple(publish, ROOT=self.root, OUTPUT=self.root / "staged")
        values.start()
        self.addCleanup(values.stop)
        version, src, self.dest = publish.linux_product()
        self.src = src
        blob = bytes(range(256)) * 64
        src.write_bytes(blob)
        self.receipt = src.with_name(src.name + ".json")
        self.checksum = src.with_name(src.name + ".sha256")
        self.item = dict(version=version, bytes=len(blob), sha256=hashlib.sha256(blob).hexdigest())
        self.checksum.write_text(self.item["sha256"] + "  " + src.name + "\n")
        self.report = dict(self.item, platform="Linux x86_64", build="Shipping", archive=src.name,
                           trial_count=1, loaded=True, renderer="Default Vulkan", ran_seconds=17,
                           assets={"pak": 1, "utoc": 1, "ucas": 1})
        self.receipt.write_text(json.dumps(self.report))

    def test_archive_matches_playtest(self):
        publish.stage_linux()
        self.assertEqual(publish.linux_meta(), (self.dest, self.item))
        self.dest.write_bytes(b"X" * self.item["bytes"])
        with self.assertRaisesRegex(RuntimeError, "Staged Linux build changed"):
            publish.linux_meta()

    def test_invalid_build_cannot_replace_staged_copy(self):
        publish.stage_linux()
        for field, violation in (("version", "0.4.1"), ("platform", "Mac arm64"),
                                 ("build", "Development"), ("renderer", "NullRHI"),
                                 ("trial_count", 0), ("loaded", False), ("ran_seconds", 0),
                                 ("bytes", 3), ("sha256", "0" * 64)):
            with self.subTest(field=field):
                self.receipt.write_text(json.dumps({**self.report, field: violation}))
                with self.assertRaises(RuntimeError):
                    publish.stage_linux()
        self.receipt.write_text(json.dumps(self.report))
        self.checksum.write_text(self.item["sha256"] + "  different.tar.gz\n")
        with self.assertRaisesRegex(RuntimeError, "Incorrect Linux checksum"):
            publish.stage_linux()
        self.src.write_bytes(b"Y" * self.item["bytes"])
        with self.assertRaisesRegex(RuntimeError, "changed since testing"):
            publish.stage_linux()
        self.assertEqual(publish.linux_meta(), (self.dest, self.item))

    def test_separate_immutable_manifests(self):
        live = self.root / "live"

        def local(command, *, input):
            # Execute the publication script exactly as on the relay, in a private directory.
            args = shlex.split(command)[-2:]
            script = input.replace(b"/var/lib/promptknight", bytes(live))
            subprocess.run([sys.executable, "-I", "-", *args], input=script,
                           check=True, capture_output=True)

        mac = dict(self.item, version="0.4.1", notarized=False)
        with patch.object(publish, "run", local):
            publish.promote(mac)
            publish.promote(self.item, "linux")
            publish.promote(self.item, "linux")
            for bad in (dict(self.item, version="0.3.1"), dict(self.item, bytes=1), mac):
                with self.assertRaises(subprocess.CalledProcessError):
                    publish.promote(bad, "linux")
            self.assertEqual(json.loads((live / "release.json").read_text()), mac)
            self.assertEqual(json.loads((live / "release-linux.json").read_text()), self.item)


if __name__ == "__main__":
    unittest.main()
