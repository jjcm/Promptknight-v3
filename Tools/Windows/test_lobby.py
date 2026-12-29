"""Check Windows release diagnostics without starting the engine or Wine."""
from pathlib import Path
import tempfile
import unittest

from check import MOUNT_CHECK, RUN, player_command


class MountedGameTests(unittest.TestCase):
    def setUp(self):
        self.env = {'Path': Path}
        exec(MOUNT_CHECK, self.env)
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        self.paks = self.base / 'game' / 'Content' / 'Paks'
        self.paks.mkdir(parents=True)
        self.fd = self.base / 'proc' / '400' / 'fd' / '5'
        self.fd.parent.mkdir(parents=True)
        self.file = self.paks / 'PromptsNight-Windows.ucas'
        self.file.touch()
        self.fd.symlink_to(self.file)
        self.profile = self.base / 'Saved'
        self.profile.mkdir()
        self.driver = self.base / 'game_d3d11.log'
        self.driver.write_text('NVIDIA\nPresent mode: VK_PRESENT_MODE_IMMEDIATE_KHR')

    def verify(self):
        open_now = self.env['open_game_files'](self.paks, self.base / 'proc')
        self.env['check_survival'](open_now, [self.profile], self.base)

    def test_check_current_process_handles_after_receipt(self):
        (self.profile / 'PromptKnight-Crash.log').write_text('phase=lobby')
        self.verify()
        self.fd.unlink()
        # An old client with the right filenames must not count.
        self.fd.symlink_to(self.base / 'previous' / self.file.name)
        with self.assertRaisesRegex(RuntimeError, 'No live'):
            self.verify()

    def test_crash_after_first_frame(self):
        for name, text, message in [
                ('PromptKnight-Crash.log', 'phase=lobby\n*** CRASH - Unreal system error ***', 'crash'),
                ('CrashContext.runtime-xml', '<CrashType>Assert</CrashType>', 'Crash report')]:
            with self.subTest(name=name):
                output = self.profile / name
                output.write_text(text)
                with self.assertRaisesRegex(RuntimeError, message):
                    self.verify()
                output.unlink()

    def test_missing_display_mode(self):
        self.driver.write_text('NVIDIA')
        with self.assertRaisesRegex(RuntimeError, 'display mode'):
            self.verify()

    def test_windowed_launch_and_docker_display(self):
        from unittest.mock import patch

        with patch('check.container', return_value=['docker']) as builder:
            cmd = player_command(self.base, self.profile, self.base, RUN, 'test')
        self.assertIn('NVIDIA_DRIVER_CAPABILITIES=graphics,utility,compute,display', cmd)
        self.assertIn('xvfb-run', cmd)
        self.assertNotIn('-RenderOffscreen', RUN)
        self.assertIn("'-windowed'", RUN)
        self.assertEqual(builder.call_count, 1)

    def test_bad_presentation_even_if_the_bootstrap_succeeded(self):
        self.driver.write_text('err:   Presenter: Failed to query present modes: -13')
        with self.assertRaisesRegex(RuntimeError, 'DXVK'):
            self.verify()


if __name__ == '__main__':
    unittest.main()
