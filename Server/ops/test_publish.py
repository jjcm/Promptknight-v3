"""Offline checks for independent, tested client releases. No upload credentials needed."""
import hashlib
import json
import shlex
import subprocess
import sys
import tempfile
import unittest
import zipfile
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
        (self.root / "Config/DefaultGame.ini").write_text("ProjectVersion=0.7.0\n")
        values = patch.multiple(publish, ROOT=self.root, OUTPUT=self.root / "staged")
        values.start()
        self.addCleanup(values.stop)
        version, src, self.dest = publish.desktop_product('linux')
        self.src = src
        blob = bytes(range(256)) * 64
        src.write_bytes(blob)
        self.receipt = src.with_name(src.name + ".json")
        self.checksum = src.with_name(src.name + ".sha256")
        self.item = dict(version=version, bytes=len(blob), sha256=hashlib.sha256(blob).hexdigest())
        self.checksum.write_text(self.item["sha256"] + "  " + src.name + "\n")
        self.report = dict(self.item, platform="Linux x86_64", build="Shipping", archive=src.name,
                           trial_count=1, loaded=True, renderer="Default Vulkan", ran_seconds=17,
                           update_receipt=True, lobby_seconds=14.5,
                           assets={"pak": 1, "utoc": 1, "ucas": 1})
        self.receipt.write_text(json.dumps(self.report))

    def test_archive_matches_playtest(self):
        publish.stage_desktop('linux')
        self.assertEqual(publish.desktop_meta('linux'), (self.dest, self.item))
        self.dest.write_bytes(b"X" * self.item["bytes"])
        with self.assertRaisesRegex(RuntimeError, "Staged Linux build changed"):
            publish.desktop_meta('linux')

    def test_signed_windows_gate(self):
        from Windows import authenticode
        with patch.dict("os.environ", clear=True):
            publish.check_publisher(self.src, "windows", "0.8.5")
            publish.check_publisher(self.src, "linux", "0.8.6")
            with self.assertRaisesRegex(RuntimeError, "PK_WINDOWS_SIGNING_TOOLS"):
                publish.check_publisher(self.src, "windows", "0.8.6")
        with patch.dict("os.environ", PK_WINDOWS_SIGNING_TOOLS=str(self.root)), \
                patch.object(authenticode, "verify_archive") as verify:
            verify.return_value = {authenticode.GAME: {}}
            with self.assertRaisesRegex(RuntimeError, "Incomplete Authenticode"):
                publish.check_publisher(self.src, "windows", "0.8.6")
            verify.return_value = {name: {} for name in authenticode.PROGRAMS}
            publish.check_publisher(self.src, "windows", "0.9.0")
            verify.assert_called_with(self.src, self.root.resolve())

    def test_windows_staging_and_update_root(self):
        _, src, dest = publish.desktop_product('windows')
        src.write_bytes(self.src.read_bytes())
        receipt = src.with_name(src.name + ".json")
        report = dict(self.report, platform="Windows x86_64", archive=src.name)
        receipt.write_text(json.dumps(report))
        src.with_name(src.name+".sha256").write_text(self.item["sha256"]+"  "+src.name+"\n")
        with self.assertRaisesRegex(RuntimeError, "Missing packaged Windows"):
            publish.stage_desktop('windows')
        receipt.write_text(json.dumps(dict(report, renderer="Direct3D 11")))
        publish.stage_desktop('windows')
        self.assertEqual(publish.desktop_meta('windows',"0.7.0"), (dest,self.item))
        self.assertFalse(self.dest.exists())
        root=self.root / "unpacked"
        members=["PromptKnight/PromptKnight.exe", "PromptKnight/Game/Version.txt",
                 "PromptKnight/Game/PromptsNight.exe",
                 "PromptKnight/Game/PromptsNight/Binaries/Win64/PromptsNight-Win64-Shipping.exe"]
        def fixture(names):
            with zipfile.ZipFile(src,"w") as z:
                for name in names:
                    z.writestr(name,b"test")
        fixture(members)
        self.assertEqual(publish.unpack(src,root,"windows"),root/"PromptKnight/Game")
        bad=["PromptKnight/Game/../../escape", "PromptKnight/Game/vErsion.txt",
             "PromptKnight/Game/D:bad", "PromptKnight/Game/foo\\..\\bad", "/tmp/game", "extra"]
        for i,name in enumerate(bad):
            with self.subTest(name=name), self.assertRaises(RuntimeError):
                fixture(members+[name])
                publish.unpack(src,self.root/str(i),"windows")
        with self.assertRaisesRegex(RuntimeError,"Missing Windows launcher"):
            fixture(members[1:])
            publish.unpack(src,self.root/"missing","windows")

    def test_resume_pins_linux_version_after_new_cook(self):
        publish.stage_desktop('linux')
        (self.root / "Config/DefaultGame.ini").write_text("ProjectVersion=0.7.1\n")
        with self.assertRaises(FileNotFoundError):
            publish.desktop_meta('linux')
        self.assertEqual(publish.desktop_meta('linux',"0.7.0"), (self.dest, self.item))
        with self.assertRaises(RuntimeError):
            publish.desktop_meta('linux',"../0.7.0")
        for action, platform in (("publish","mac"), ("stage","linux")):
            with self.assertRaises(RuntimeError):
                publish.main(action, platform, "0.7.0")
        self.dest.write_bytes(b"unexpected")
        with self.assertRaisesRegex(RuntimeError, "Staged Linux build changed"):
            publish.desktop_meta('linux',"0.7.0")

    def test_invalid_build_cannot_replace_staged_copy(self):
        publish.stage_desktop('linux')
        for field, violation in (("version", "0.4.1"), ("platform", "Mac arm64"),
                                 ("build", "Development"), ("renderer", "NullRHI"),
                                 ("trial_count", 0), ("loaded", False), ("ran_seconds", 0),
                                 ("update_receipt", False), ("lobby_seconds", 0),
                                 ("bytes", 3), ("sha256", "0" * 64)):
            with self.subTest(field=field):
                self.receipt.write_text(json.dumps({**self.report, field: violation}))
                with self.assertRaises(RuntimeError):
                    publish.stage_desktop('linux')
        self.receipt.write_text(json.dumps(self.report))
        self.checksum.write_text(self.item["sha256"] + "  different.tar.gz\n")
        with self.assertRaisesRegex(RuntimeError, "Incorrect Linux checksum"):
            publish.stage_desktop('linux')
        self.src.write_bytes(b"Y" * self.item["bytes"])
        with self.assertRaisesRegex(RuntimeError, "changed since testing"):
            publish.stage_desktop('linux')
        self.assertEqual(publish.desktop_meta('linux'), (self.dest, self.item))

    def test_delta_required_for_current_clients(self):
        live = self.root / "live"

        def local(command, *, input):
            args = shlex.split(command)
            if "-c" in args:
                code = args[-1].replace("/var/lib/promptknight", str(live))
                call = ["-c", code]
            else:
                input = input.replace(b"/var/lib/promptknight", bytes(live))
                call = ["-", *args[-2:]]
            subprocess.run([sys.executable, "-I", *call], input=input, check=True, capture_output=True)

        with patch.object(publish, "run", local):
            for platform in ("mac", "linux", "windows"):
                base = dict(self.item)
                if platform == "mac":
                    base["notarized"] = True
                publish.promote(base, platform)
                other = dict(base, version="0.7.1")
                with self.assertRaises(subprocess.CalledProcessError):
                    publish.promote(other, platform)
                manifest = {"format": "PromptKnight/delta-1", "platform": platform,
                            "from": base["version"], "to": other["version"],
                            "sha256": "0"*64, "bytes": 140, "installed": 14000,
                            "base": "1"*64, "target": "2"*64, "notarized": platform == "mac"}
                record = {"release": manifest, "signature": "x"*86 + "=="}
                for fields in ({"to": "0.7.0"}, {"from": "0.6.1"}, {"bytes": 0},
                               {"notarized": platform != "mac"}, {"platform": "darwin"}):
                    with self.assertRaises(subprocess.CalledProcessError):
                        publish.promote_delta(dict(record, release={**manifest, **fields}))
                publish.promote_delta(record)
                publish.promote_delta(record)
                with self.assertRaises(subprocess.CalledProcessError):
                    publish.promote_delta(dict(record, release=dict(manifest, sha256="9"*64)))
                with self.assertRaises(subprocess.CalledProcessError):
                    publish.promote(dict(other, version="0.7.2"), platform)
                publish.promote(other, platform)
                publish.promote(other, platform)
                with self.assertRaises(subprocess.CalledProcessError):
                    publish.promote_delta(record)
                self.assertEqual(json.loads((live / f"delta-{platform}-0.7.0.json").read_text()), record)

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
