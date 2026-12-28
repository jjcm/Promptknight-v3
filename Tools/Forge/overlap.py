"""Start fitting completed body movies while Sabin is still filming.

One foreground production, one bounded worker group. The process owns no
queue or GPU claim outside that production. A failed speculative pass is
re-checked on the normal foreground path after the camera returns.
"""
import os
from pathlib import Path
import signal
import subprocess
import time

import process


class ReadAhead:
    def __init__(self,env,timeout=3600):
        self.env=env
        self.timeout=timeout
        self.worker=None
        self.start=None
        self.completed=False

    def open(self,takes,free,*,remote_camera=False):
        if self.worker is not None or self.completed:return False
        # H3 uses up to 61 GiB. Require room for its remaining peak, the
        # reader and at least 16 GiB after both allocations. Called before
        # camera initialization, while holding the per-GPU production lock.
        needed=(20 if remote_camera else 84)*1024
        if free()<needed or len(takes)<4:return False
        self.start=time.monotonic()
        with open('solve.log','ab') as log:
            cmd=[process.PY,'-u',Path(__file__).with_name('stream_solve.py'),
                 'session.list','--report','solve.json','--timeout',str(self.timeout)]
            self.worker=subprocess.Popen(cmd,env=self.env,stdin=subprocess.DEVNULL,
                    stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
        return True

    def finish(self):
        if self.worker is None:return False
        try:
            code=self.worker.wait(timeout=max(15.,self.timeout+30.-(time.monotonic()-self.start)))
            if code==0:
                self.completed=True
        except subprocess.TimeoutExpired:
            self.close()
        if not self.completed:
            print('Finishing any missing poses after filming',flush=True)
        self.worker=None
        return self.completed

    def close(self):
        if self.worker is None:return
        if self.worker.poll() is None:
            # Only the private group created above can be stopped here.
            try:os.killpg(self.worker.pid,signal.SIGTERM)
            except ProcessLookupError:pass
            try:self.worker.wait(timeout=8)
            except subprocess.TimeoutExpired:
                try:os.killpg(self.worker.pid,signal.SIGKILL)
                except ProcessLookupError:pass
                self.worker.wait()
        self.worker=None

    def __enter__(self):return self
    def __exit__(self,*_):self.close()
