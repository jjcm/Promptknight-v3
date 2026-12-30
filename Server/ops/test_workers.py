"""Offline release checks. No system services, network access or credentials."""
import json
import os
from types import SimpleNamespace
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
            path.write_text(json.dumps(dict(key="k"*32, release=OLD, extra=lane, role="dedicated-rapid" if lane=="rapid" else "free")))
            path.chmod(0o600)
        (self.settings / "fal.key").write_text("test")
        for script in ("poller.py", "retention.py", "studio_receipt.py"):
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

    def local(self, command, data=None, *, lane):
        self.assertIn(lane, QUEUES)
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

    def test_running_free_process_must_agree(self):
        workers.verify(OLD, ["free"])
        workers.pins(NEW, ["free"], update=True)
        for version in (OLD, NEW):
            with self.assertRaises(subprocess.CalledProcessError):
                workers.verify(version, ["free"])
        self.running = NEW
        workers.verify(NEW, ["free"])
        path = self.settings / "free.json"
        self.assertEqual(json.loads(path.read_bytes()), dict(key="k"*32,release=NEW,extra="free",role="free"))
        self.assertEqual(path.stat().st_mode & 0o077, 0)
        self.assertEqual(json.loads((self.settings/"rapid.json").read_bytes())["release"], OLD)

    def test_rapid_refuses_shared_configuration(self):
        with self.assertRaises(subprocess.CalledProcessError):
            workers.pins(NEW, ["rapid"], update=True)
        (self.settings/"free.json").unlink()
        workers.pins(NEW, ["rapid"], update=True)
        self.running = NEW
        workers.verify(NEW, ["rapid"])
        (self.settings/"rapid-claim.json").touch()
        with self.assertRaises(subprocess.CalledProcessError):
            workers.pins(OLD, ["rapid"], update=True)
        workers.verify(NEW, ["rapid"])

    def test_missing_or_aliased_destination_is_blocked_before_deploy(self):
        with patch.object(workers,"OPS",self.home), patch.dict(os.environ, SABIN_HOST="sabin"):
            for host in ("sabin", "someone@sabin.local", "SABIN.", "no name", "-mock"):
                with patch.object(workers,"operator",return_value=host),self.assertRaises(SystemExit):
                    workers.main(SimpleNamespace(release=NEW, lane="both"))
            with patch.object(workers,"operator",return_value="alias"),patch.object(workers,"fingerprint",return_value="a"*64):
                with self.assertRaises(SystemExit):workers.main(SimpleNamespace(release=NEW,lane="rapid"))
            self.mock.assert_not_called()

    def test_free_worker_never_needs_rapid_and_rapid_has_no_free_runtime_dependency(self):
        (self.home/"free-host.sha256").write_text("a"*64)
        with patch.object(workers,"OPS",self.home),patch.object(workers,"operator",return_value="gpu-host") as operator,patch.object(workers,"fingerprint",return_value="b"*64) as fingerprint:
            workers.main(SimpleNamespace(release=OLD, lane="free",check=True))
            operator.assert_not_called()
            fingerprint.assert_not_called()
            (self.settings/"free.json").unlink()
            workers.main(SimpleNamespace(release=OLD, lane="rapid",check=True))
            fingerprint.assert_called_once_with("gpu-host")
            self.assertEqual({call.kwargs["lane"] for call in self.mock.call_args_list},set(QUEUES))

    def test_handover_keeps_live_claim_and_job_pin(self):
        key="p"+"0"*32
        claim=self.settings/"free-claim.json"
        text=json.dumps(dict(id=key,lease="a"*64))
        claim.write_text(text)
        home=self.home/"demoBuild/prompts-night"
        work=home/"jobs"/key
        work.mkdir(parents=True)
        with self.assertRaises(subprocess.CalledProcessError):
            workers.pins(NEW,["free"],update=True,handover=True)
        (work/"distribution").write_text(OLD)
        with self.assertRaises(subprocess.CalledProcessError):
            workers.pins(NEW,["free"],update=True,handover=True)
        code=home/OLD/"Tools/Forge"
        code.mkdir(parents=True)
        (code/"produce.py").touch()
        workers.pins(NEW,["free"],update=True,handover=True)
        self.assertEqual((work/"distribution").read_text(),OLD)
        self.assertEqual(claim.read_text(),text)
        self.running=NEW
        workers.verify(NEW,["free"])

    def test_camera_key_required_only_for_rapid(self):
        (self.settings / "fal.key").unlink()
        workers.verify(OLD, ["free"])
        (self.settings/"free.json").unlink()
        with self.assertRaises(subprocess.CalledProcessError):
            workers.pins(NEW, ["rapid"], update=True)

    def test_invalid_selection_rejected_before_connection(self):
        for version, lanes in [(NEW, []), (NEW, QUEUES), (NEW, ["inactive"]), ("latest", QUEUES)]:
            with self.assertRaises(ValueError):
                workers.verify(version, lanes)
        self.mock.assert_not_called()


if __name__ == "__main__":
    unittest.main()
