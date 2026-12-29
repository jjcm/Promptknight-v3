"""Linux release checks that do not require an engine installation."""

from pathlib import Path
import os
import subprocess
import tarfile
import tempfile
import unittest
from unittest.mock import patch

import check_linux as check
from Network import linux_focus


class ReleaseTests(unittest.TestCase):
    def test_lobby_cap_on_focus_change(self):
        def sample(n):
            return dict(frames=n * 3, seconds=3.0, fps=n)

        report = dict(cap=60, default=False, lobby=sample(60), background=sample(15),
                      refocus=sample(60), clicked=sample(60), gliderBackground=sample(58))
        linux_focus.validate(report)
        for phase in ("lobby", "refocus", "clicked", "gliderBackground"):
            changed = {**report, phase: sample(15)}
            with self.subTest(phase=phase), self.assertRaisesRegex(ValueError, phase):
                linux_focus.validate(changed)
            if phase == "refocus":
                linux_focus.validate(changed, previous=True)
        with self.assertRaisesRegex(ValueError, "background"):
            linux_focus.validate({**report, "background": sample(60)})
        with self.assertRaisesRegex(ValueError, "count"):
            linux_focus.validate({**report, "refocus": dict(frames=45, seconds=3.0, fps=60.)})

    def test_private_files_denied(self):
        check.check_member(check.CA_BUNDLE)
        for path in ('PromptsNight/Saved/Locker/player.json', 'PromptsNight/Content/Forge/client.py',
                     'Engine/Config/.env', 'Source/Game.cpp', 'Engine/Config/certificate.pem',
                     'PromptsNight/Content/Wardrobe/request.json',
                     'Engine/../Server/keys', '/etc/passwd', 'Engine/Binaries/Linux/Editor.debug'):
            with self.subTest(path=path), self.assertRaises(RuntimeError):
                check.check_member(path)

    def test_cooked_data_and_version(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            asset = root / 'Content/Ink/Brand.png'
            asset.parent.mkdir(parents=True)
            asset.touch()
            pak = [check.CA_BUNDLE, 'PromptsNight/Content/Ink/Brand.png']
            utoc = ['../../../Engine/Content/Maps/Entry.umap']
            utoc += [f'../../../PromptsNight/Content/ShaderArchive-{lib}-SF_VULKAN_SM{i}-VULKAN_SM{i}.ushaderbytecode'
                     for lib in ('Global', 'PromptsNight') for i in (5, 6)]

            def unreal_pak(args, **kwargs):
                if args[2] == '-Extract':
                    config = Path(args[3]) / 'PromptsNight/Config/DefaultGame.ini'
                    config.parent.mkdir(parents=True)
                    config.write_text('ProjectVersion=0.5.0\n')
                    return
                paths = pak if args[1].suffix == '.pak' else utoc
                listing = ''.join(f'Display: "{path}" offset: 0, size: 1\n' for path in paths)
                return subprocess.CompletedProcess(args, 0, stdout=listing)

            with patch.object(check, 'ROOT', root), patch.object(subprocess, 'run', unreal_pak):
                self.assertEqual(check.check_assets('UnrealPak', '0.5.0'), {'pak': 2, 'utoc': 5})
                with self.assertRaisesRegex(RuntimeError, 'Wrong version'):
                    check.check_assets('UnrealPak', '0.4.1')
                pak.append('PromptsNight/Saved/locker.json')
                with self.assertRaisesRegex(RuntimeError, 'Unexpected game file'):
                    check.check_assets('UnrealPak', '0.5.0')
                pak.clear()
                with self.assertRaisesRegex(RuntimeError, 'missing'):
                    check.check_assets('UnrealPak', '0.5.0')

    def test_only_staged_runtime_files(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(check, 'STAGE', Path(tmp)):
            stage = Path(tmp)
            game = stage / check.GAME
            game.parent.mkdir(parents=True)
            game.write_bytes(b'\x7fELF\x02\x01' + bytes(12) + b'\x3e\x00')
            names = [str(check.GAME)]
            for folder in ('Pointers', 'Splash', 'Credits'):
                for source in (check.ROOT / 'Content' / folder).iterdir():
                    if not source.name.startswith('.'):
                        target = stage / check.CONTENT / folder / source.name
                        target.parent.mkdir(parents=True, exist_ok=True)
                        target.write_bytes(source.read_bytes())
                        names.append(str(target.relative_to(stage)))
            (stage / check.PAKS).mkdir()
            for name in ('global.ucas', 'global.utoc', 'PromptsNight-Linux.pak',
                         'PromptsNight-Linux.ucas', 'PromptsNight-Linux.utoc'):
                (stage / check.PAKS / name).write_bytes(b'x')
            manifest = stage / 'Manifest_NonUFSFiles_Linux.txt'
            manifest.write_text('\n'.join(names))
            (stage / 'private.txt').touch()
            self.assertNotIn(Path('private.txt'), check.archive_files())
            (stage / 'Engine').mkdir()
            (stage / 'Engine/external').symlink_to(check.ROOT / 'PromptsNight.uproject')
            manifest.write_text('\n'.join(names + ['Engine/external']))
            with self.assertRaisesRegex(RuntimeError, 'external file'):
                check.archive_files()
            manifest.write_text('\n'.join(names))
            game.write_bytes(b'wrong architecture')
            with self.assertRaisesRegex(RuntimeError, 'ELF'):
                check.archive_files()

    def test_launch_from_path_with_spaces(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            probe = root / 'probe'
            probe.write_text('#!/bin/sh\nprintf "%s\\n" "$@"\n')
            archive = root / 'release.tar.gz'
            launcher = Path('PromptKnight.sh')
            check.pack(archive, {check.GAME: probe, launcher: check.ROOT / 'Build/Linux' / launcher})
            with tarfile.open(archive) as packed:
                self.assertEqual({item.mode for item in packed}, {0o755})
            game = root / 'A path with spaces'
            game.mkdir()
            subprocess.run(['tar', '-xzf', archive, '-C', game], check=True)
            def launch(home, cache):
                env = dict(os.environ, HOME=str(home), XDG_CACHE_HOME=str(cache))
                result = subprocess.run([game / check.APP / launcher, '-Title=A B'], text=True,
                                        capture_output=True, check=True, env=env, cwd=game)
                self.assertEqual(result.stdout, 'PromptsNight\n-Title=A B\n')
                self.assertEqual(result.stderr, '')

            # A clean profile and an explicit cache both start empty. The
            # launcher leaves existing permissions and contents alone.
            home = root / 'Local Player'
            home.mkdir()
            custom = home / 'Data' / 'Shader cache'
            launch(home, custom)
            self.assertEqual(custom.stat().st_mode & 0o777, 0o700)
            self.assertFalse((home / '.cache').exists())
            custom.chmod(0o750)
            (custom / 'existing').write_text('keep')
            launch(home, custom)
            self.assertEqual(custom.stat().st_mode & 0o777, 0o750)
            self.assertEqual((custom / 'existing').read_text(), 'keep')
            launch(home, '')
            self.assertTrue((home / '.cache').is_dir())

            # Existing files, inaccessible parents and invalid relative cache
            # paths must never prevent launch or create files in the install.
            blocked = root / 'blocked'
            blocked.write_text('keep')
            launch(home, blocked)
            launch(home, blocked / 'missing')
            launch(home, 'relative')
            self.assertEqual(blocked.read_text(), 'keep')
            self.assertFalse((game / 'relative').exists())


if __name__ == '__main__':
    unittest.main()
