"""Worker protocol tests. No public queue requests, GPU work or payment credentials."""
import base64
from contextlib import contextmanager
import fcntl
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import Mock, patch

import poller


def job():
    return dict(id="p"+secrets.token_hex(16), lane="free", lease=secrets.token_hex(32),
                prompt="A bird", rig="radial", reference=base64.b64encode(b"\xff\xd8example").decode())


def server(body, status=409):
    response = Mock(status_code=status)
    response.json.return_value=body
    return response


class CancelTest(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name).resolve()
        (self.root/"jobs").mkdir()
        folders=patch.multiple(poller, ROOT=self.root, SETTINGS=self.root)
        folders.start()
        self.addCleanup(folders.stop)
        self.settings=dict(key="unused",release="forge-"+"9"*20+"-cold")
        self.w=poller.Worker("free",self.settings)
        self.w.http=Mock()
        self.message=job()
        self.key=self.message["id"]
        self.lease=dict(id=self.key,lease=self.message["lease"])
        self.response=server(dict(id=self.key,code="canceled"))

    def test_private_sketch_uses_only_the_latest_generated_png(self):
        folder=self.root/"jobs"/self.key
        folder.mkdir()
        raw=b"\x89PNG\r\n\x1a\n"+b"test"*20
        (folder/"reference.jpg").write_bytes(b"never served")
        self.w.call=Mock()
        self.assertIsNone(self.w.send_preview(self.message,folder,{"art":"concept"},None))
        (folder/"preview.png").write_bytes(raw)
        info={"art":"concept"}
        version=self.w.send_preview(self.message,folder,info,None)
        self.w.call.assert_called_once_with("store/"+self.key+"/concept",data=raw,headers={"X-PK-Lease":self.message["lease"]})
        self.assertEqual(version,self.w.send_preview(self.message,folder,info,version))
        self.w.send_preview(self.message,folder,{"art":"reference"},version)
        self.w.call.assert_called_once()
        self.w.send_preview(self.message,folder,{"art":"bind"},version)
        self.assertEqual(self.w.call.call_count,2)
        (folder/"preview.png").unlink()
        (folder/"preview.png").symlink_to(folder/"reference.jpg")
        self.w.send_preview(self.message,folder,info,None)
        self.assertEqual(self.w.call.call_count,2)

    def test_verified_selection_wins_over_first_sketch_and_model(self):
        work=self.root/"jobs"/self.key
        (work/'Concepts').mkdir(parents=True)
        png=b"\x89PNG\r\n\x1a\n"+b"sample"*6
        img=work/'Concepts/12.png'
        for path,tag in ((work/'Concepts/1.png', b"first"),(img,b"chosen"),(work/'preview.png',b"model")):
            path.write_bytes(png+tag)
        ready=dict(stage="ready",art="bind")
        receipt=work/"binding.json"
        self.assertIsNone(poller.selected_sketch(work,ready))
        self.assertEqual(poller.selected_sketch(work,dict(stage='failed')),png+b"first")
        self.assertEqual(poller.selected_sketch(work,dict(stage='failed',art="concept")),png+b"model")
        for idx in ("../reference",0,True,19,26,1.0,None):
            poller.safe_json(receipt,dict(id=self.key,verified=True,index=idx))
            self.assertIsNone(poller.selected_sketch(work,ready))
        poller.safe_json(receipt,dict(id='different',verified=True,index=12))
        self.assertIsNone(poller.selected_sketch(work,ready))
        poller.safe_json(receipt,dict(id=self.key,verified=True,index=12))
        self.assertEqual(poller.selected_sketch(work,ready),png+b"chosen")
        (work/"Concepts").rename(work/"real")
        (work/"Concepts").symlink_to(work/"real")
        self.assertIsNone(poller.selected_sketch(work,ready))
        (work/"Concepts").unlink()
        (work/"real").rename(work/"Concepts")
        img.unlink()
        img.symlink_to(work/'preview.png')
        self.assertIsNone(poller.selected_sketch(work,ready))

    def test_previous_sketch_stays_with_its_own_free_retry(self):
        command=dict(self.message,reference=None)
        work=self.root/'jobs'/self.key
        prior=work/'Repair/Previous'/self.key
        (prior/'Concepts').mkdir(parents=True)
        raw=b"\x89PNG\r\n\x1a\n"+b"guide"*20
        (prior/'Concepts/1.png').write_bytes(raw)
        poller.safe_json(prior/'request.json',dict(prompt=command['prompt'],id=self.key,rig='auto'))
        poller.safe_json(prior/'state.json',dict(stage='failed'))
        poller.safe_json(prior/'.settled.json',dict(stage='failed',version=1,key=self.key,
            generated_ns=(prior/'state.json').stat().st_mtime_ns))
        stamp=work/'.retry-prepared.json'
        tag=dict(ticket=dict(id=self.key,prompt=poller.hashlib.sha256(command["prompt"].encode()).hexdigest()))
        guide=work/'Repair/guide.png'
        poller.carry_drawing(work,command)
        self.assertFalse(guide.exists())
        for flag in (dict(sculpt=0),dict(motion=True),dict(plate=True)):
            poller.safe_json(stamp,dict(tag,**flag))
            poller.carry_drawing(work,command)
            self.assertFalse(guide.exists())
        poller.safe_json(stamp,tag)
        for overrides in (dict(lane='rapid'),dict(prompt='Other'),dict(reference='something'),dict(id='other')):
            poller.carry_drawing(work,dict(command,**overrides))
            self.assertFalse(guide.exists())
        (prior/'declined.json').touch()
        poller.carry_drawing(work,command)
        self.assertFalse(guide.exists())
        (prior/'declined.json').unlink()
        poller.carry_drawing(work,command)
        self.assertEqual(guide.read_bytes(),raw)
        (prior/'Concepts/1.png').unlink()
        packet=dict(command,retrySketch=base64.b64encode(raw+b'first').decode())
        poller.carry_drawing(work,packet)
        self.assertEqual(guide.read_bytes(),raw+b'first')
        self.assertEqual(poller.read(guide.with_suffix('.json'))['source'],'thumbnail')
        (work/'state.json').touch()
        poller.carry_drawing(work,dict(command,retrySketch=base64.b64encode(raw).decode()))
        self.assertEqual(guide.read_bytes(),raw+b'first')
        self.assertFalse((work/'reference.jpg').exists())

    def test_only_this_job(self):
        self.w.http.request.return_value=self.response
        with self.assertRaises(poller.Canceled):
            self.w.call("tick",json=self.lease)
        with self.assertRaises(poller.Canceled):
            self.w.call("store/"+self.key+"/skin",data=b"unused")
        with self.assertRaises(RuntimeError):
            self.w.call("tick",json=dict(self.lease,id=job()["id"]))
        self.w.lane="rapid"
        with self.assertRaises(poller.LeaseExpired):
            self.w.call("claim",json=self.lease)
        with self.assertRaises(RuntimeError):
            self.w.cancel(self.key)

    def test_generic_revocation_or_network_failure_never_stops_render(self):
        self.w.http.request.return_value=server(dict(error="Inactive lease."))
        poller.safe_json(self.w.journal,self.lease)
        with patch.object(self.w, "cancel") as stop:
            with self.assertRaises(poller.LeaseExpired):
                self.w.cycle()
            self.w.http.request.side_effect=poller.requests.ConnectionError()
            with self.assertRaises(poller.requests.ConnectionError):
                self.w.cycle()
            stop.assert_not_called()
        self.assertTrue(self.w.journal.is_file())

    def test_resume_cancellation_when_no_child_was_launched(self):
        self.w.http.request.return_value=self.response
        poller.safe_json(self.w.journal,self.lease)
        self.assertEqual(self.w.cycle(),0)
        self.assertFalse(self.w.journal.exists())

    def test_work_must_stop_before_we_forget_the_claim(self):
        dest=self.root/"jobs"/self.key
        dest.mkdir()
        poller.safe_json(self.w.journal,self.lease)
        self.w.http.request.return_value=self.response
        with patch.object(subprocess,"run",return_value=Mock(returncode=0,stdout="inactive\n")):
            with (dest/"run.lock").open("a") as lock:
                fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
                with self.assertRaises(BlockingIOError):
                    self.w.cycle()
                self.assertTrue(self.w.journal.is_file())
            self.assertEqual(self.w.cycle(),0)
        self.assertEqual(poller.read(dest/"state.json")["stage"],"canceled")
        self.assertFalse(self.w.journal.exists())

    def test_mismatched_stop_does_not_touch_another_job(self):
        poller.safe_json(self.w.journal,self.lease)
        with patch.object(subprocess,"run") as call:
            for key in (job()["id"],"../jobs","x.scope"):
                with self.assertRaises(RuntimeError):
                    self.w.cancel(key)
            call.assert_not_called()
        self.assertTrue(self.w.journal.is_file())

    @unittest.skipUnless(sys.platform=="linux" and os.environ.get("PK_TEST_SCOPES")=="1",
                         "Use PK_TEST_SCOPES=1 on a Linux user manager")
    def test_real_scope_with_reconnect_and_unrelated_task(self):
        # Use two independent disposable units. The first spawns a second
        # process in its own POSIX session as motion tools sometimes do.
        entry=self.root/self.w.release/"Tools/Forge/produce.py"
        entry.parent.mkdir(parents=True)
        entry.write_text("""from pathlib import Path
import os,subprocess,sys,time
assert os.path.samestat(os.fstat(int(sys.argv[1])),Path("run.lock").stat())
assert os.environ.get("NIGHT_FREE_WORKER")=="1" and "FAL_KEY" not in os.environ
child=subprocess.Popen([sys.executable,"-I","-c","import time;time.sleep(25)"],start_new_session=True)
Path("started").write_text(str(child.pid))
time.sleep(25)
""")
        @contextmanager
        def started(worker,data):
            work=worker.submit(data)
            child=worker.child
            try:
                for _ in range(100):
                    if (work/"started").exists():break
                    if child.poll() is not None:self.fail((work/"work.log").read_text()[-280:])
                    time.sleep(.04)
                self.assertEqual(poller.read(work/"request.json")["rig"],"auto")
                sub=int((work/"started").read_text())
                self.assertIn(poller.scope(data["id"]),Path(f"/proc/{sub}/cgroup").read_text())
                yield work,child,sub
            finally:
                if child.poll() is None:
                    subprocess.run(["systemctl","--user","stop",poller.scope(data["id"])],
                                   capture_output=True,timeout=10)
                child.wait(timeout=6)
        sibling=poller.Worker("free",self.settings)
        with started(sibling,job()) as (_,independent,_), started(self.w,self.message) as (work,child,descendant):
            # The controller that receives the cancellation has no Popen handle.
            resumed=poller.Worker("free",self.settings)
            resumed.http=Mock()
            resumed.http.request.return_value=self.response
            poller.safe_json(resumed.journal,self.lease)
            self.assertEqual(resumed.cycle(),0)
            child.wait(timeout=6)
            self.assertIsNone(independent.poll())
            self.assertFalse((work/"reference.jpg").exists())
            self.assertEqual(poller.read(work/"state.json")["stage"],"canceled")
            self.assertFalse(resumed.journal.exists())
            self.assertFalse(Path(f"/proc/{descendant}").exists())


if __name__=="__main__":
    unittest.main()
