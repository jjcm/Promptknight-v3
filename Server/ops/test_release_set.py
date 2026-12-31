"""Exercise coordinated publishing against local files only."""
import copy
import fcntl
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import activate_set
import publish
import release_set


class DesktopRelease(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.live = self.root / "live"
        self.live.mkdir()
        self.start(patch.object(publish, "OUTPUT", self.root))
        self.packet = {}
        for i, (platform, suffix) in enumerate(publish.SUFFIX.items()):
            mac = platform == "mac"

            def archive(version):
                file = self.root / f"PromptKnight-{version}-{suffix}"
                file.write_bytes(f"{platform} {version}".encode() * 25)
                item = dict(version=version, bytes=file.stat().st_size, sha256=publish.digest(file))
                if mac:
                    item["notarized"] = True
                file.with_suffix(".json").write_text(json.dumps(item))
                return item

            old, new = archive("0.7.8"), archive("0.7.9")
            self.pointer(platform).write_text(json.dumps(old))
            file = self.root / f"PromptKnight-{platform}-0.7.8-to-0.7.9.pkd"
            file.write_bytes(platform.encode())
            step = {"format": "PromptKnight/delta-1", "platform": platform,
                    "from": "0.7.8", "to": "0.7.9", "base": str(i)*64, "target": "a"*64,
                    "sha256": publish.digest(file), "bytes": file.stat().st_size,
                    "installed": 4096, "notarized": mac}
            index = dict(release=step, signature="A"*86+"==")
            file.with_suffix(".pkd.json").write_text(json.dumps(index))
            (self.root / f"verified-0.7.9-{platform}.json").write_text(json.dumps([new, step]))
            self.packet[platform] = [old, new, index]
        self.upload = self.start(patch.object(publish, "upload"))
        self.public = self.start(patch.object(publish, "public"))
        self.delta = self.start(patch.object(publish, "check_delta"))
        self.signature = self.start(patch.object(release_set, "verify_index"))
        get = self.start(patch.object(publish.requests, "get"))
        get.return_value.__enter__.return_value.json.side_effect = self.state
        self.apply = self.start(patch.object(publish, "run", side_effect=self.remote))

    def start(self, stub):
        self.addCleanup(stub.stop)
        return stub.start()

    def pointer(self, platform):
        return self.live / ("release.json" if platform == "mac" else f"release-{platform}.json")

    def state(self):
        return {k: json.loads(self.pointer(k).read_text()) for k in publish.SUFFIX}

    def remote(self, command, *, input):
        # Exercise the exact command passed over SSH without using the network.
        argv = shlex.split(command)
        self.assertEqual(argv[:-1], ["sudo", "-nu", "promptknight", "/usr/bin/python3", "-I", "-c"])
        code = argv[-1].replace("/var/lib/promptknight", str(self.live))
        self.assertEqual(json.loads(input), self.packet)
        subprocess.run([sys.executable, "-I", "-c", code], input=input, capture_output=True, check=True)

    def publish(self):
        release_set.main("publish", "0.7.8", "0.7.9")

    def test_per_platform_bases_use_their_own_delta_and_one_target(self):
        # Our test set has one platform behind the others.
        platform = "linux"
        old, new, index = self.packet[platform]
        old["version"] = "0.7.7"
        old_file = self.root / ("PromptKnight-0.7.7-" + publish.SUFFIX[platform])
        old_file.write_bytes(b"old-linux" * 20)
        old.update(sha256=publish.digest(old_file), bytes=old_file.stat().st_size)
        old_file.with_suffix(".json").write_text(json.dumps(old))
        self.pointer(platform).write_text(json.dumps(old))
        step = index["release"]
        step["from"] = "0.7.7"
        file = self.root / "PromptKnight-linux-0.7.7-to-0.7.9.pkd"
        file.write_bytes(platform.encode())
        file.with_suffix(".pkd.json").write_text(json.dumps(index))
        (self.root / "verified-0.7.9-linux.json").write_text(json.dumps([new, step]))
        args = dict(base_for=["linux=0.7.7"])
        release_set.main("check", "0.7.8", "0.7.9", **args)
        self.apply.assert_not_called()
        self.upload.assert_not_called()
        release_set.main("publish", "0.7.8", "0.7.9", **args)
        self.apply.assert_called_once()
        self.assertEqual(self.state(), {k: v[1] for k, v in self.packet.items()})
        for name, (previous, _, idx) in self.packet.items():
            path = self.live / f"delta-{name}-{previous['version']}.json"
            self.assertEqual(json.loads(path.read_bytes()), idx)
        self.assertFalse((self.live / "delta-linux-0.7.8.json").exists())
        release_set.main("publish", "0.7.8", "0.7.9", **args)
        self.assertEqual(self.apply.call_count, 1)

    def test_platform_base_validation_precedes_preparation(self):
        self.assertEqual(release_set.platform_bases("0.8.5", "0.8.7", ["windows=0.8.6"]),
                         dict(windows="0.8.6", linux="0.8.5", mac="0.8.5"))
        with patch.object(release_set, "prepare") as prepare:
            for overrides in [["windows=0.8.7"], ["linux=0.8.9"], ["unknown=0.8.6"],
                              ["windows=0.8.6", "windows=0.8.4"], ["mac="], ["mac"]]:
                with self.subTest(overrides=overrides), self.assertRaises(RuntimeError):
                    release_set.main("prepare", "0.8.5", "0.8.7", base_for=overrides)
            prepare.assert_not_called()
            release_set.main("prepare", "0.8.5", "0.8.7", "windows", ["windows=0.8.6"])
            prepare.assert_called_once_with("windows", "0.8.6", "0.8.7")

    def test_no_substituted_platform_base(self):
        invalid = copy.deepcopy(self.packet)
        invalid["windows"][2]["release"]["from"] = "0.7.6"
        with self.assertRaisesRegex(ValueError, "Invalid windows update"):
            activate_set.activate(self.live, invalid)
        self.assertEqual(self.state(), {k: v[0] for k, v in self.packet.items()})
        self.assertFalse(list(self.live.glob("delta-*")))

    def test_one_platform_can_prepare_but_never_switch(self):
        old = self.state()
        target = self.root / "verified-0.7.9-windows.json"
        file = self.root / "PromptKnight-windows-0.7.8-to-0.7.9.pkd"
        target.unlink()
        _, new, index = self.packet["windows"]
        with patch.object(publish, "make_delta", return_value=(file, index)):
            release_set.main("prepare", "0.7.8", "0.7.9", "windows")
        self.assertEqual(json.loads(target.read_bytes()), [new, index["release"]])
        self.assertEqual(self.upload.call_count, 2)
        with self.assertRaises(RuntimeError):
            release_set.main("publish", "0.7.8", "0.7.9", "windows")
        self.apply.assert_not_called()
        self.assertEqual(self.state(), old)

    def test_verify_only_accepts_complete_release_and_never_publishes(self):
        with self.assertRaises(RuntimeError):
            release_set.main("verify", "0.7.8", "0.7.9")
        for k, v in self.packet.items():
            self.pointer(k).write_text(json.dumps(v[1]))
        release_set.main("verify", "0.7.8", "0.7.9")
        self.assertEqual(self.public.call_count, 3)
        self.assertEqual(self.delta.call_count, 3)
        self.upload.assert_not_called()
        self.apply.assert_not_called()

    def test_single_request_and_safe_retry(self):
        release_set.main("check", "0.7.8", "0.7.9")
        self.upload.assert_not_called()
        self.apply.assert_not_called()
        self.assertEqual(self.signature.call_count, 3)
        self.publish()
        self.assertEqual(self.upload.call_count, 6)
        self.assertEqual(self.state(), {k: v[1] for k, v in self.packet.items()})
        for k, v in self.packet.items():
            self.assertEqual(json.loads((self.live / f"delta-{k}-0.7.8.json").read_bytes()), v[2])
        self.publish()
        self.apply.assert_called_once()
        self.assertEqual(self.upload.call_count, 6)
        self.assertEqual(self.public.call_count, 6)
        self.assertEqual(self.delta.call_count, 6)

    def test_already_live_windows_is_preserved(self):
        windows = self.pointer("windows")
        windows.write_text(json.dumps(self.packet["windows"][1]))
        inode = windows.stat().st_ino
        self.publish()
        self.assertEqual(windows.stat().st_ino, inode)
        self.assertEqual(self.state(), {k: v[1] for k, v in self.packet.items()})

    def test_bad_local_inputs_never_start_upload(self):
        for file in ("PromptKnight-0.7.9-Windows-x86_64.zip", "verified-0.7.9-linux.json",
                     "PromptKnight-linux-0.7.8-to-0.7.9.pkd"):
            with self.subTest(file=file):
                original = (self.root / file).read_bytes()
                (self.root / file).write_bytes(b"{}")
                with self.assertRaises(RuntimeError):
                    self.publish()
                (self.root / file).write_bytes(original)
        self.signature.side_effect = [None, None, ValueError("invalid signature")]
        with self.assertRaises(ValueError):
            self.publish()
        self.upload.assert_not_called()
        self.apply.assert_not_called()

    def test_last_origin_check_fails_before_any_change(self):
        old = self.state()
        self.upload.side_effect = [None]*5 + [OSError("wrong checksum")]
        with self.assertRaises(OSError):
            self.publish()
        self.apply.assert_not_called()
        self.assertEqual(self.state(), old)

    def test_no_partial_set_or_conflicting_step(self):
        old = self.state()
        wrong = copy.deepcopy(self.packet)
        wrong["linux"][1]["version"] = "0.7.10"
        wrong["linux"][2]["release"]["to"] = "0.7.10"
        invalid = copy.deepcopy(self.packet)
        invalid["mac"][1]["notarized"] = False
        for bad in (wrong, invalid, {"mac": self.packet["mac"]}):
            with self.assertRaises(ValueError):
                activate_set.activate(self.live, bad)
        (self.live / "delta-windows-0.7.8.json").write_text("{}")
        with self.assertRaisesRegex(ValueError, "Conflicting"):
            activate_set.activate(self.live, self.packet)
        self.assertEqual(self.state(), old)

    def test_remote_base_changes_after_preflight(self):
        self.pointer("linux").write_text(json.dumps(dict(self.packet["linux"][0], version="0.8.0")))
        old = self.state()
        with self.assertRaisesRegex(ValueError, "Stale"):
            activate_set.activate(self.live, self.packet)
        self.assertEqual(self.state(), old)

    def test_missing_archive_or_wrong_live_hash_stops_before_upload(self):
        archive = self.root / "PromptKnight-0.7.9-Windows-x86_64.zip"
        self.pointer("linux").write_text(json.dumps(dict(self.packet["linux"][0], sha256="e"*64)))
        with self.assertRaisesRegex(RuntimeError, "checksum changed"):
            self.publish()
        archive.unlink()
        with self.assertRaises(FileNotFoundError):
            self.publish()
        self.upload.assert_not_called()
        self.apply.assert_not_called()

    def test_mid_switch_failure_rolls_back_and_can_resume(self):
        old = self.state()
        replace = os.replace
        calls = []

        def fail_once(src, dest):
            calls.append(dest.name)
            if len(calls) == 3:
                raise OSError("simulated write failure")
            return replace(src, dest)

        with patch.object(activate_set.os, "replace", fail_once), self.assertRaises(OSError):
            activate_set.activate(self.live, self.packet)
        self.assertEqual(self.state(), old)
        self.assertEqual(len(calls), 5)
        activate_set.activate(self.live, self.packet)
        self.assertEqual(self.state(), {k: v[1] for k, v in self.packet.items()})

    def test_parallel_writer_cannot_enter(self):
        fd = os.open(self.live, os.O_RDONLY | os.O_DIRECTORY)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX)
            with self.assertRaises(BlockingIOError):
                activate_set.activate(self.live, self.packet)
        finally:
            os.close(fd)


if __name__ == "__main__":
    unittest.main()
