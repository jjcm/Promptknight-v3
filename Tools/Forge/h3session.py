"""Borrow the same H3 camera for one actor's takes and retakes on Sabin.

A private socket connects two processes inside an existing production lease.
EOF releases all resources, even if the parent disappears. No service, port,
shared queue or idle reservation between characters.
"""
import gc
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import time

import filmwire
import lens_loader

HOME = Path.home()
STAGE = HOME / "demoBuild/petalwake-mocap/motion/film.py"
LENS = HOME / "code/LakonLab/.venv/bin/python"


def checked(paths):
    if not 1 <= len(paths) <= 64:
        raise ValueError("Unexpected number of takes")
    for name in paths:
        if not re.fullmatch(r"runs/[a-z0-9_]+/cues/[a-z0-9_]+\.json", name):
            raise ValueError("Unexpected path for the camera")
        cue = Path(name)
        data = json.loads(cue.read_bytes())
        if data["role"] != cue.parts[1] or data["name"] != cue.stem:
            raise ValueError("Cue and camera disagree")
    return paths


def shoot(fd, stage=STAGE):
    # Use the normal film.py argument interface for the first full list.
    # Its render function and components remain valid for further takes.
    model = None
    with socket.socket(fileno=fd) as link, link.makefile("rb") as messages:
        link.set_inheritable(False)
        for batch in messages:
            paths = checked(json.loads(batch))
            if model is None:
                sys.argv = [str(stage), *paths]
                sys.path.insert(0, str(stage.parent))
                model = lens_loader.run_stage(stage, int(os.environ["H3_STEPS"]))
            else:
                for path in paths:
                    model["render"](Path(path))
                    model["torch"].cuda.empty_cache()
            gc.collect()
            model["torch"].cuda.empty_cache()
            link.sendall(b"+")
    print("Camera returned", time.ctime(), flush=True)


class Camera:
    def __init__(self, env, *, interpreter=LENS, program=Path(__file__).resolve()):
        self.cmd = [str(interpreter), "-u", str(program)]
        self.env = dict(env, H3_STEPS=str(filmwire.steps()), PI_H3_ROOT=str(HOME/"models/pi-h3"),
                        OMP_NUM_THREADS="6", OPENBLAS_NUM_THREADS="1")
        self.link = self.worker = None

    def live(self):
        return self.worker is not None and self.worker.poll() is None

    def release(self):
        if self.link:
            self.link.close()
            self.link = None
        if self.worker:
            try:
                self.worker.wait(timeout=15)
            except subprocess.TimeoutExpired:
                self.worker.terminate()
                try:
                    self.worker.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    self.worker.kill()
                    self.worker.wait()
            self.worker = None

    def prepare(self, free):
        # H3 reserves ~55.4 GiB. A take peaks at ~61 GiB. Keep 16 GiB
        # additional headroom between takes and return the full reservation
        # if somebody on the workstation needs the space.
        if self.live() and free() >= 16384:
            return True
        self.release()
        return False

    def open(self):
        self.release()
        parent, child = socket.socketpair()
        with child, open("film.log", "ab") as log:
            self.link = parent
            parent.settimeout(4)
            fd = child.fileno()
            self.worker = subprocess.Popen([*self.cmd, str(fd)], env=self.env, pass_fds=(fd,),
                    stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)

    def film(self, cue_list, poll=None):
        paths = checked([s for s in Path(cue_list).read_text().splitlines() if s])
        if not self.live():
            self.open()
        started = time.monotonic()
        self.link.sendall(json.dumps(paths).encode() + b"\n")
        while True:
            try:
                if self.link.recv(1) != b"+":
                    raise RuntimeError("Sabin stopped filming. Check film.log.")
                print("Camera batch", len(paths), "in", round(time.monotonic()-started, 2), "s", flush=True)
                return
            except socket.timeout:
                if poll:
                    poll()
                if time.monotonic()-started > 600+len(paths)*180:
                    raise TimeoutError("Waiting for H3")


if __name__ == "__main__":
    shoot(int(sys.argv[1]))
