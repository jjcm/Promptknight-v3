"""Offline worker recovery. Optional real systemd units run tiny, synthetic jobs only."""
import contextlib
import fcntl
import hashlib
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

import poller
from test_poller import job


class RestartTest(unittest.TestCase):
    def setUp(self):
        folder=tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root=Path(folder.name).resolve()
        (self.root/"jobs").mkdir()
        paths=patch.multiple(poller,ROOT=self.root,SETTINGS=self.root)
        paths.start()
        self.addCleanup(paths.stop)
        self.cfg=dict(key="unused",role="dedicated-rapid",release="forge-"+"7"*20+"-cold")
        self.entry=self.root/self.cfg["release"]/"Tools/Forge/produce.py"
        self.entry.parent.mkdir(parents=True)
        self.entry.touch()
        self.request=job()
        self.work=self.root/"jobs"/self.request["id"]
        self.ticket={k:self.request[k] for k in ("id","lease")}
        self.w=poller.Worker("free",self.cfg)
        space=patch.object(poller.shutil,"disk_usage")
        self.space=space.start()
        self.space.return_value.free=poller.ADMISSION_SPACE
        self.addCleanup(space.stop)

    def test_hybrid_requires_explicit_role_and_hosted_artist(self):
        info=dict(self.cfg,role='hybrid-rapid')
        self.assertNotIn("X-PK-Worker",poller.Worker("rapid",info).http.headers)
        (self.root/"free.json").touch()
        self.assertNotIn("X-PK-Worker",poller.Worker("rapid",info).http.headers)
        self.entry.with_name("fal_sketch.py").touch()
        self.assertEqual(poller.Worker("rapid",info).http.headers['X-PK-Worker'],'hybrid-rapid')
        self.assertNotIn('X-PK-Worker',poller.Worker("free",info).http.headers)

    def test_only_dedicated_worker_advertises_rapid(self):
        self.assertNotIn("X-PK-Worker",self.w.http.headers)
        fresh=poller.Worker("rapid",self.cfg)
        self.assertEqual(fresh.http.headers["X-PK-Worker"],"dedicated-rapid")
        (self.root/"free-claim.json").touch()
        with patch.object(fresh,"call") as claim:
            fresh.cycle()
            claim.assert_not_called()
        self.assertNotIn("X-PK-Worker",fresh.http.headers)
        self.assertNotIn("X-PK-Worker",poller.Worker("rapid",self.cfg).http.headers)

    def test_never_advertise_rapid_from_free_host(self):
        for role,other in (("",False),("dedicated-rapid",True)):
            w=poller.Worker("rapid",dict(self.cfg,role=role))
            if other:(self.root/"free.json").touch()
            with patch.object(w,"call",return_value=dict(job=None,poll=12)) as call:
                # A held lease may be reconciled even while draining.
                poller.safe_json(w.journal,self.ticket)
                self.assertEqual(w.cycle(),0)
                call.assert_called_once_with("claim",json=self.ticket)
                self.assertFalse(w.stopping.is_set())
                self.assertEqual(w.cycle(),0)
                self.assertTrue(w.stopping.is_set())
                self.assertEqual(call.call_count,1)

    def test_queue_keeps_position_until_there_is_room(self):
        for lane in poller.LANES:
            with self.subTest(lane=lane):
                w=poller.Worker(lane,self.cfg)
                with patch.object(w,"call",return_value=dict(job=None,poll=12)) as call:
                    self.space.return_value.free=poller.ADMISSION_SPACE-1
                    self.assertEqual(w.cycle(),15)
                    self.assertEqual(w.cycle(),15)
                    call.assert_not_called()
                    self.assertFalse(w.journal.exists())
                    self.space.return_value.free=poller.ADMISSION_SPACE
                    self.assertEqual(w.cycle(),12)
                    call.assert_called_once_with("claim",json={})

    def test_unlaunched_claim_renews_then_resumes_when_space_returns(self):
        self.space.return_value.free=21<<30
        poller.safe_json(self.w.journal,self.ticket)
        self.work.mkdir()
        poller.safe_json(self.work/"state.json",dict(stage="track",fraction=.72))
        def heartbeat(action,json):
            if action=="claim":
                self.assertEqual(json,self.ticket)
                return dict(job=self.request)
            self.assertEqual(action,"tick")
            self.assertEqual((json["state"],json["progress"],json["seconds"]),("working",.72,0))
            self.assertEqual(json["message"],"Waiting for studio space")
            self.space.return_value.free=poller.ADMISSION_SPACE
        self.w.call=heartbeat
        with patch.object(subprocess,"Popen") as start,patch.object(self.w.stopping,"wait") as wait:
            with self.assertRaises(poller.Paused):self.w.cycle()
            start.assert_not_called()
            wait.assert_called_once_with(15)
            self.assertEqual(poller.read(self.w.journal),self.ticket)
            self.w.submit(self.request)
            start.assert_called_once()

    def test_active_worker_keeps_its_progress_even_when_space_drops(self):
        self.space.return_value.free=21<<30
        self.work.mkdir()
        poller.safe_json(self.work/"state.json",dict(stage="video",fraction=.67,message="Filming"))
        def heartbeat(action,json):
            self.assertEqual(action,"tick")
            self.assertEqual((json["step"],json["progress"],json["message"]),("video",.67,"Filming"))
            self.w.stop()
        self.w.call=heartbeat
        with (self.work/"run.lock").open("a") as f, patch.object(subprocess,"Popen") as start:
            fcntl.flock(f,fcntl.LOCK_EX)
            self.w.process(self.request)
            start.assert_not_called()

    def test_interrupts_before_and_after_claim(self):
        with patch.object(self.w,"call") as call:
            self.w.stop()
            self.w.cycle()
            call.assert_not_called()
        w=poller.Worker("free",self.cfg)
        def reply(*a,**kw):
            w.stop()
            return dict(job=self.request)
        w.call=reply
        w.cycle()
        self.assertEqual(poller.read(w.journal),self.ticket)
        self.assertFalse(self.work.exists())

    def test_interrupted_unlocked_and_damaged_state_are_not_failed_jobs(self):
        with patch.object(self.w,"call") as call, patch.object(self.w,"start"):
            with self.assertRaises(poller.Paused):
                self.w.process(self.request)
            note=self.work/"request.json"
            self.assertEqual(poller.read(note)["rig"],"auto")
            stamp=note.stat().st_mtime_ns
            ref=self.work/"reference.jpg"
            data=ref.read_bytes()
            ref.unlink()
            (self.work/"state.json").write_bytes(b'{')
            with self.assertRaises(ValueError):
                self.w.process(self.request)
            self.assertEqual(ref.read_bytes(),data)
            self.assertEqual(note.stat().st_mtime_ns,stamp)
            self.assertEqual(poller.read(self.w.journal),self.ticket)
            call.assert_not_called()

    def test_worker_reconnect_retains_pin_and_heartbeat(self):
        with patch.object(self.w,"start"):
            self.w.submit(self.request)
        next_worker=poller.Worker("free",dict(self.cfg,release="forge-"+"8"*20+"-cold"))
        poller.safe_json(self.work/"state.json",dict(stage="video",fraction=.55))
        calls=[]
        def heartbeat(action,json):
            self.assertEqual(action,"tick")
            calls.append(json)
            next_worker.stop()
        next_worker.call=heartbeat
        with (self.work/"run.lock").open("a") as f,patch.object(subprocess,"Popen") as launch:
            fcntl.flock(f,fcntl.LOCK_EX)
            next_worker.process(self.request)
            launch.assert_not_called()
        self.assertEqual(calls[0]["state"],"working")
        self.assertEqual(calls[0]["progress"],.55)
        self.assertEqual((self.work/"distribution").read_text(),self.cfg["release"])
        self.assertEqual(poller.read(next_worker.journal),self.ticket)

    def test_grade_contract_survives_older_worker_restarts(self):
        self.assertEqual(poller.publication(dict(revision=122)),{})
        for args in ({},dict(grade='imperfect',affected_animations=[]),
                 dict(grade='imperfect',affected_animations=['swing']*2),
                 dict(grade='normal',affected_animations=['idle']),
                 dict(grade='imperfect',affected_animations=['arm 1']),
                 dict(grade='imperfect',affected_animations=['run','aim_smg','swing'])):
            with self.assertRaises(poller.Paused):
                poller.publication(dict(revision=123,**args))
        self.assertEqual(poller.publication(dict(revision=123,grade='normal',affected_animations=[])),
                         dict(grade='normal',affectedAnimations=[]))

    def test_lost_completion_receipt(self):
        with patch.object(self.w,"start"):self.w.submit(self.request)
        key=self.request["id"]
        final=dict(stage="ready",title="Sandpiper",grade="imperfect",affected_animations=["swing"],revision=123)
        for folder,ext,prop in (("Export",".pns","result"),("Portraits",".png","portrait")):
            f=self.work/folder/(key+ext)
            f.parent.mkdir()
            f.write_bytes(prop.encode())
            final[prop]=hashlib.sha256(f.read_bytes()).hexdigest()
        final["intervention"]=dict(phase="recovered",model="gpt-6.3-astra",operations=["cannot_repair"])
        decision=dict(phase="exhausted",id=key,revision=123,calls=[dict(actor="astra",operation="cannot_repair")])
        with self.assertRaises(poller.Paused):poller.publication(final,self.work)
        evidence=self.work/"Export"/(key+".quality.json")
        poller.safe_json(evidence,dict(grade="imperfect",affected_animations=["swing"],passed=True))
        with self.assertRaises(poller.Paused):poller.publication(final,self.work)
        journal=self.work/"interventions.json"
        poller.safe_json(journal,dict(decision,id="wrong"))
        with self.assertRaises(poller.Paused):poller.publication(final,self.work)
        poller.safe_json(journal,decision)
        self.assertEqual(poller.publication(final,self.work)["grade"],"imperfect")
        poller.safe_json(journal,dict(decision,phase="recovered"))
        with self.assertRaises(poller.Paused):poller.publication(dict(final,affected_animations=["run"]),self.work)
        poller.safe_json(self.work/"state.json",final)
        events=[]
        def response(action,**kw):
            events.append(action)
            if action=="tick":
                self.assertEqual(kw["json"]["state"],"ready")
                self.assertEqual(kw["json"]["grade"],"imperfect")
                self.assertEqual(kw["json"]["affectedAnimations"],["swing"])
                raise poller.requests.ConnectionError()
            return {"digest":hashlib.sha256(kw["data"]).hexdigest()}
        self.w.call=response
        with self.assertRaises(poller.requests.ConnectionError):self.w.process(self.request)
        ref=self.work/"reference.jpg"
        self.assertTrue(ref.exists())
        self.assertEqual(poller.read(self.w.journal),self.ticket)
        self.assertEqual(events,["store/"+key+"/portrait","store/"+key+"/skin","tick"])
        after=poller.Worker("free",self.cfg)
        def replay(action,json):
            self.assertEqual(action,"claim")
            self.assertEqual(json,self.ticket)
            return dict(job=None,settled=key,poll=0)
        after.call=replay
        self.space.return_value.free=21<<30
        self.assertEqual(after.cycle(),0)
        self.assertFalse(ref.exists() or self.w.journal.exists())

    def test_studio_fields_never_contain_logs_or_paths(self):
        work=self.work
        work.mkdir()
        info=dict(stage="failed",revision=90,failed_step="rig",failure="rig",rig="biped",attempt=4,planned=44,
                  tracked=-1,message="a secret",fit_diagnostics=[dict(issues=["stretch","a secret"])],
                  intervention=dict(phase='exhausted',local=["open_pose","a secret"],
                                    operations=["retry_saved","cannot_repair","a secret"]))
        note=poller.studio_report(work,info)
        self.assertEqual(note,dict(step="rig",revision=90,failure="rig",rig="biped",meshes=4,
                                    planned=44,checks=["stretch"],phase="exhausted",local=["open_pose"],
                                    astra=["retry_saved","cannot_repair"]))
        poller.safe_json(work/'interventions.json',dict(reports=[dict(checks=["endpoint","file:///external"])]))
        self.assertEqual(poller.studio_report(work,info)["checks"],["endpoint"])

    def test_motion_gates_are_visible_once_and_never_include_raw_tracks(self):
        self.work.mkdir()
        info=dict(stage='failed',failure='motion',motion_checks=['gun_floor_cm','private'])
        self.assertEqual(poller.studio_report(self.work,info)['checks'],['gun_floor_cm'])
        rows=[dict(metric='palm_gap_cm',track='private',value=1000)]*12
        rows.extend([None,dict(metric='private'),dict(metric=['private']),dict(metric='front_grip_cm')])
        poller.safe_json(self.work/'interventions.json',dict(reports=[dict(checks=[],blockers=rows)]))
        result=poller.studio_report(self.work,info)
        self.assertEqual(result['checks'],['palm_gap_cm','front_grip_cm'])
        self.assertNotIn('private',str(result))

    def test_optional_motion_error_cannot_block_settlement(self):
        self.w.studio=True
        self.work.mkdir()
        poller.safe_json(self.work/'state.json',dict(stage='failed',failure='motion',
                   failed_step='track',revision=87,films=12,tracked=11))
        with patch.object(self.w,"call") as call,patch.object(poller,"fitted_take",side_effect=subprocess.TimeoutExpired('renderer',28)):
            self.w.process(self.request)
            call.assert_called_once_with("tick",json=dict(**self.ticket,state="failed",step="motion",
                    studio=dict(step="track",revision=87,failure="motion",films=12,tracked=11)))
        self.assertFalse(self.w.journal.exists())

    def test_failed_job_only_sends_safe_category(self):
        with patch.object(self.w,"start"):self.w.submit(self.request)
        poller.safe_json(self.work/"state.json",dict(stage="failed",revision=88,failure="swing",
                         message="private exception",failed_step="track"))
        with patch.object(self.w,"call") as call:
            self.w.process(self.request)
            call.assert_called_once_with("tick",json=dict(**self.ticket,state="failed",step="swing"))
        self.assertFalse(self.w.journal.exists())

    def test_unreviewed_failure_cannot_settle(self):
        with patch.object(self.w,"start"):self.w.submit(self.request)
        poller.safe_json(self.work/"state.json",dict(stage="failed",revision=89))
        with patch.object(self.w,"call") as call:
            with self.assertRaises(poller.Paused):self.w.process(self.request)
            call.assert_not_called()
        self.assertTrue(self.w.journal.exists())
        self.assertFalse((self.work/".settled.json").exists())

    def test_repair_backoff_releases_lane_without_settling(self):
        with patch.object(self.w,"start"):self.w.submit(self.request)
        poller.safe_json(self.work/"state.json",dict(stage="repair",revision=89,retry_at=1060))
        with patch.object(poller.time,"time",return_value=1000),patch.object(self.w,"call") as call:
            self.w.process(self.request)
            call.assert_called_once_with("tick",json=dict(**self.ticket,state="deferred",seconds=60,step="repair"))
        self.assertFalse(self.w.journal.exists())
        self.assertFalse((self.work/".settled.json").exists())
        self.assertTrue((self.work/"request.json").exists())

    def test_explicit_terminal_error_still_settles(self):
        with patch.object(self.w,"start"):self.w.submit(self.request)
        proof=dict(phase="exhausted",model="gpt-6.3-astra",operations=["retry_saved","cannot_repair"])
        info=dict(stage="failed",revision=89,intervention=proof)
        log=dict(id=self.work.name,phase="exhausted",revision=89,calls=[dict(actor="astra",operation=op) for op in proof["operations"]])
        poller.safe_json(self.work/"interventions.json",dict(log,id="wrong"))
        self.assertFalse(poller.reviewed(self.work,info))
        poller.safe_json(self.work/"interventions.json",log)
        poller.safe_json(self.work/"state.json",info)
        with patch.object(self.w,"call") as call:
            self.w.process(self.request)
            call.assert_called_once_with("tick",json=dict(**self.ticket,state="failed"))
        self.assertFalse(self.w.journal.exists())

    @unittest.skipUnless(sys.platform=="linux" and os.environ.get("PK_TEST_SCOPES")=="1",
                         "Requires a Linux systemd user manager")
    def test_systemd_service_restart_does_not_end_or_duplicate_either_lane(self):
        # Stop the poller's entire service cgroup, not just its Python PID.
        # Ensure the render's scope, file lock, claim and input survive.
        for lane in poller.LANES:
            with self.subTest(lane=lane):
                self.rehearse(lane)

    def rehearse(self,lane):
        request=dict(job(),lane=lane)
        unit="promptknight-test-"+secrets.token_hex(8)+".service"
        scope=poller.scope(request["id"],lane)
        work=self.root/"jobs"/request["id"]
        settings=self.root/(lane+"-claim.json")
        fake=self.root/("test-"+lane+".py")
        # No server, third-party services, GPU, customer files or real credentials.
        fake.write_text(f"""import sys,signal
from pathlib import Path
sys.path.insert(0,{str(Path(__file__).resolve().parent)!r})
import poller
poller.ROOT=poller.SETTINGS=Path(__file__).resolve().parent
poller.ADMISSION_SPACE=0  # A few bytes of synthetic markers, even on small test volumes.
worker=poller.Worker({lane!r},{self.cfg!r})
request={request!r}
def call(action,json):
    if action=="claim":
        if (poller.ROOT/"seen-{lane}").exists():
            assert json=={{k:request[k] for k in ("id","lease")}}
        return dict(job=request)
    assert action=="tick" and json["state"]=="working"
    with (poller.ROOT/"seen-{lane}").open("a") as f:f.write(str(json["progress"])+"\\n")
    return {{}}
worker.call=call
signal.signal(signal.SIGTERM,worker.stop)
worker.run()
""")
        self.entry.write_text("""from pathlib import Path
import os,time,sys
assert os.path.samestat(os.fstat(int(sys.argv[1])),Path("run.lock").stat())
assert ("NIGHT_RAPID" in os.environ)!=("NIGHT_FREE_WORKER" in os.environ)
assert "FAL_KEY" not in os.environ
assert os.environ["NIGHT_CPU_FINISH"]=="1"
with Path("starts").open("a") as out:out.write(str(os.getpid())+"\\n")
Path("state.partial").write_text('{"stage":"track","fraction":0.67}')
Path("state.partial").replace("state.json")
for _ in range(400):
    if Path("end").exists():break
    time.sleep(.1)
""")
        def start():
            subprocess.run(["systemd-run","--user","--quiet","--unit="+unit,"--collect",
                            "--property=TimeoutStopSec=7","--",sys.executable,"-I","-B",str(fake)],
                           check=True,timeout=10)
        def stop(name):
            subprocess.run(["systemctl","--user","stop",name],timeout=12,capture_output=True,check=True)
        def wait(test):
            for _ in range(220):
                if test():return
                time.sleep(.05)
            self.fail("Test worker did not reach the expected checkpoint")
        receipt=self.root/("seen-"+lane)
        try:
            start()
            wait(lambda:receipt.exists() and (work/"state.json").exists())
            stop(unit)
            first=poller.read(settings)
            self.assertEqual(first["id"],request["id"])
            pid=(work/"starts").read_text().strip()
            self.assertIn(scope,Path("/proc",pid,"cgroup").read_text())
            with (work/"run.lock").open("a") as lock:
                with self.assertRaises(BlockingIOError):fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            old=receipt.stat().st_size
            start()
            wait(lambda:receipt.stat().st_size>old)
            stop(unit)
            self.assertEqual(receipt.read_text().splitlines()[-1],"0.67")
            self.assertEqual(first,poller.read(settings))
            self.assertEqual((work/"starts").read_text().splitlines(),[pid])
            self.assertTrue((work/"reference.jpg").exists())
        finally:
            for name in (unit,scope):
                with contextlib.suppress(subprocess.CalledProcessError):stop(name)


if __name__=="__main__":
    unittest.main()
