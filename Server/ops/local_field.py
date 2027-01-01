"""Run private Unreal clients against a throwaway loopback-only test server."""
import contextlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time
from unittest.mock import patch

import requests
import smoke


def run(driver,opts):
    if opts.remotes or opts.peer_app or opts.insights:
        raise ValueError("Loopback requires local Development clients")
    if opts.app:
        # Only the Development binary honors NightLocalRelay. An installed
        # Shipping app would ignore it and contact the public service.
        mac=opts.app.resolve()/"Contents"/"MacOS"
        if (opts.app.resolve().parent.name!="Development" or
                not (mac/"PromptsNight").is_file() or (mac/"PromptsNight-Mac-Shipping").exists()):
            raise ValueError("Use a packaged Development build or leave out --app")
    size=max(opts.clients,12 if opts.friends else 2 if opts.quit_party or opts.update_party else 1)
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="pk-loop-") as scratch:
        base=Path(scratch)
        executable=base/"service"
        subprocess.run(["go","test","-c","-o",str(executable),"."],cwd=smoke.ROOT/"Server",check=True)
        proc=subprocess.Popen([str(executable),"-test.run=^TestLocalRehearsal$"],stdin=subprocess.PIPE,
                              cwd=base,env={"PK_LOCAL_PLAYTEST":str(size),"TMPDIR":str(base),
                                            "PK_INTERRUPT_SKIN":"1" if opts.interrupt_skin else "",
                                            "PK_INTERRUPT_RELAY":"1" if opts.interrupt_relay else "",
                                            "PK_RELAY_OUTAGE_MS":str(opts.relay_outage_ms) if opts.interrupt_relay else "",
                                            "PK_CHECK_TRIAL":str(smoke.ROOT/"Content") if opts.imperfect_trial else "",
                                            "PK_CHECK_WEAPONS":"1" if opts.weapon_check else ""})
        try:
            receipt=base/"session.json"
            for _ in range(200):
                if receipt.exists():break
                if proc.poll() is not None:raise RuntimeError("Loopback service did not start")
                time.sleep(.05)
            record=json.loads(receipt.read_bytes())
            receipt.unlink()
            origin=record['url']
            if not re.fullmatch(r"http://127\.0\.0\.1:[0-9]{4,5}",origin):
                raise ValueError("The fixture must be a loopback service")
            opts.local_port=int(origin.rsplit(":",1)[1])
            fixtures=dict(zip(driver.fixture_names(size),record['users'],strict=True))

            def local_user(name,create):
                row=fixtures[name].copy()
                session=requests.Session()
                session.trust_env=False
                session.headers["Authorization"]="Bearer "+row.pop('token')
                return row,session

            with contextlib.ExitStack() as overrides:
                for owner,key,value in [(smoke,"URL",origin),(driver,"URL",origin),(driver,"login",local_user)]:
                    overrides.enter_context(patch.object(owner,key,value))
                driver.main(opts)
        finally:
            proc.stdin.close()
            try:proc.wait(timeout=8)
            except subprocess.TimeoutExpired:
                proc.terminate()
                proc.wait(timeout=10)
        if proc.returncode:raise RuntimeError("Local relay failed")
