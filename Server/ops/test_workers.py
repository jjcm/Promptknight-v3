"""Offline release checks. No system services, network access or credentials."""
import json
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import workers

OLD = "forge-" + "a"*20 + "-trellis03"
NEW = "forge-" + "b"*20 + "-trellis03"
QUEUES = ["free", "rapid"]


class QueueRelease(unittest.TestCase):
    def setUp(self):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.home = Path(home.name)
        self.settings = self.home / ".config/promptknight"
        self.settings.mkdir(parents=True)
        for lane in QUEUES:
            path = self.settings / (lane + ".json")
            path.write_text(json.dumps(dict(key="k"*32, release=OLD, extra=lane)))
            path.chmod(0o600)
        (self.settings / "fal.key").write_text("test")
        for script in ("poller.py", "retention.py"):
            shutil.copy(workers.ROOT / "Server/worker" / script, self.home)
        # Give the shell check a PATH containing only these fixtures.
        self.running = OLD
        self.fake("seq", "echo 30")
        self.fake("systemctl", 'case "$2" in show) echo qa-instance ;; is-active) exit 0 ;; *) exit 1 ;; esac')
        self.fake("journalctl", """
case "$*" in
  *'_SYSTEMD_INVOCATION_ID=qa-instance') ;;
  *) exit 1 ;;
esac
for q in free rapid; do echo "PromptKnight queue $q loaded $RUNNING"; done
""")
        (self.home / "grep").symlink_to(shutil.which("grep"))
        ssh = patch.object(workers, "ssh", side_effect=self.local)
        self.mock = ssh.start()
        self.addCleanup(ssh.stop)

    def fake(self, name, body):
        path = self.home / name
        path.write_text("#!/bin/sh\n" + body + "\n")
        path.chmod(0o700)

    def local(self, command, data=None):
        env = dict(HOME=str(self.home), PATH=str(self.home), RUNNING=self.running)
        if data:
            # Execute the same remote pin helper against the temporary home.
            argv = [sys.executable, *shlex.split(command.split("python3 ", 1)[1])]
        else:
            argv = ["/bin/sh", "-eu", "-c", command]
        result = subprocess.run(argv, input=data, cwd=self.home, env=env,
                                capture_output=True, timeout=5, umask=0o077)
        self.assertNotIn(b"k"*32, result.stdout+result.stderr)
        result.check_returncode()

    def test_both_pins_and_running_processes_must_agree(self):
        workers.verify(OLD, QUEUES)
        workers.pins(NEW, QUEUES, update=True)
        with self.assertRaises(subprocess.CalledProcessError):
            workers.verify(OLD, QUEUES)
        with self.assertRaises(subprocess.CalledProcessError):
            workers.verify(NEW, QUEUES)
        self.running = NEW
        workers.verify(NEW, QUEUES)
        for lane in QUEUES:
            path = self.settings / (lane + ".json")
            self.assertEqual(json.loads(path.read_bytes()),
                             dict(key="k"*32, release=NEW, extra=lane))
            self.assertEqual(path.stat().st_mode & 0o077, 0)

    def test_busy_second_queue_does_not_update_first(self):
        (self.settings / "rapid-claim.json").touch()
        with self.assertRaises(subprocess.CalledProcessError):
            workers.pins(NEW, QUEUES, update=True)
        workers.verify(OLD, QUEUES)

    def test_camera_key_required_only_for_rapid(self):
        (self.settings / "fal.key").unlink()
        with self.assertRaises(subprocess.CalledProcessError):
            workers.pins(NEW, QUEUES, update=True)
        workers.verify(OLD, ["free"])

    def test_invalid_selection_rejected_before_connection(self):
        for version, lanes in [(NEW, []), (NEW, ["inactive"]), ("latest", QUEUES)]:
            with self.assertRaises(ValueError):
                workers.verify(version, lanes)
        self.mock.assert_not_called()


if __name__ == "__main__":
    unittest.main()
