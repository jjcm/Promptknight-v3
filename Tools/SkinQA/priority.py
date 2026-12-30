"""Give the shared GPU back at the first player request, even during a long study.

Only installed for the lifetime of one offline study process. There is no
signal to a queue owner, shared worker, GPU daemon or process discovered by
name. The only disposable process group is created here for one private
attempt. The studio lock is released after its children have stopped.
"""
from contextlib import contextmanager,ExitStack
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time


class InterruptedSculpt(Exception):
    pass


class InterruptedTake(Exception):
    pass


def stop(child):
    """The child has its own session. Reap it after closing the entire group."""
    if child.returncode is not None:return
    try:
        os.killpg(child.pid,signal.SIGTERM)
        # A data loader or nested sculptor can survive a parent exit.
        # Keep our process group leader unreaped until all signals are sent.
        time.sleep(.35)
        os.killpg(child.pid,signal.SIGKILL)
    except ProcessLookupError:pass
    except PermissionError:
        # Darwin can report EPERM for an already exited process group
        # consisting only of a defunct leader. Never ignore a live one.
        if sys.platform!='darwin' or child.poll() is None:raise
    child.wait()


def attempt(command,waiting,*,env,cwd=None,log=None,poll=None,interval=.75):
    """False means player preemption. Do not count it as a bad model or take."""
    argv=[str(p) for p in command]
    with ExitStack() as stack:
        dest=stack.enter_context(Path(log).open('ab')) if log else None
        child=stack.enter_context(subprocess.Popen(argv,env=env,cwd=cwd,stdin=subprocess.DEVNULL,
                                  stdout=dest,stderr=subprocess.STDOUT,start_new_session=True))
        try:
            last=time.monotonic()
            while True:
                try:
                    code=child.wait(timeout=interval)
                    break
                except subprocess.TimeoutExpired:
                    if waiting():
                        stop(child)
                        return False
                    if poll and time.monotonic()-last>=4.:
                        poll()
                        last=time.monotonic()
        except BaseException:
            stop(child)
            raise
    if code in (-2,-9,-15,130,137,143):raise InterruptedError('Private study command interrupted')
    if code:raise subprocess.CalledProcessError(code,argv)
    return True


def retire_camera(job):
    """Release a private active or parked lens without its idle timeout."""
    if job.camera_pool is not None:raise ValueError('Private H3 camera required')
    lens=job.camera
    if lens is None:return
    if lens.live():
        lens.worker.terminate()
        try:lens.worker.wait(timeout=1.)
        except subprocess.TimeoutExpired:
            lens.worker.kill()
            lens.worker.wait()
    lens.release()


def camera(job,waiting,shoot,jobs,poll):
    """Stop only the current local H3 worker. Retry only uncommitted movies."""
    from footage import delivered
    if job.camera_pool is not None:raise ValueError('Private H3 camera required')
    def progress():
        if waiting():raise InterruptedTake()
        if poll:poll()
    while True:
        try:
            shoot(jobs,progress)
            return
        except InterruptedTake:
            retire_camera(job)
            job.yield_priority()
            remaining=[]
            for line in Path(jobs).read_text().splitlines():
                if not line:continue
                cue=Path(line)
                if delivered(cue):continue
                movie=cue.parent.parent/'films'/cue.with_suffix('.mp4').name
                if movie.exists():movie.replace(movie.with_suffix('.interrupted'))
                remaining.append(line)
            if not remaining:
                if poll:poll()
                return
            jobs=Path('interrupted-camera.list')
            jobs.write_text('\n'.join(remaining)+'\n')


def category(cmd):
    if tuple(cmd[1:])==('worker.py','run'):return 'sculpt'
    if 'mocap.train' in cmd:return 'reader'
    scripts={Path(arg).name for arg in cmd[1:] if isinstance(arg,(Path,str))}
    if 'adapt.py' in scripts:return 'reader'
    if 'artist.py' in scripts:return 'concept'
    if 'camera.py' in scripts and 'samples' in cmd:return 'samples'
    if 'renew.py' in scripts:return 'contour'
    if 'pigment.py' in scripts:
        if 'extract' in cmd:return 'extract'
        if 'bake' in cmd:return 'atlas'
    if 'stream_solve.py' in scripts and '--recut' not in cmd:return 'solve'
    if scripts & {'findeyes.py','facemarks.py','blinkjudge.py'}:return 'face'


def incomplete_samples(folder):
    """Re-render just the pairs interrupted while their final metadata was written."""
    for path in folder.glob('[0-9][0-9][0-9][0-9][0-9]_meta.json'):
        try:json.loads(path.read_bytes())
        except (ValueError,UnicodeError):
            path.replace(path.with_suffix('.interrupted'))


@contextmanager
def command_gate(produce,job,masters,waiting):
    """Intercept only the private process's local commands, preserving normal failures."""
    original=produce.run
    def run(*cmd,cwd=None,env=None,poll=None,log=None):
        # Final CPU checks may run in threads. Never let a helper thread
        # unlock the parent's GPU lease while its siblings are working.
        if threading.current_thread() is not threading.main_thread():
            return original(*cmd,cwd=cwd,env=env,poll=poll,log=log)
        job.yield_priority()
        kind=category(cmd)
        if not kind:return original(*cmd,cwd=cwd,env=env,poll=poll,log=log)
        if kind=='reader' and '--checkpoint' not in cmd:
            # Older pinned builds and the cold external trainer do not
            # understand the optional continuation protocol.
            if any(isinstance(arg,(Path,str)) and Path(arg).name=='adapt.py' and
                   Path(arg).with_name('reader_resume.py').is_file() for arg in cmd):
                cmd=(*cmd,'--checkpoint')
        if kind=='sculpt':
            # Keep large private masters on the study disk on both older
            # and newer pinned sculptors. Do not follow a stale job link.
            info=produce.read(cwd/'job.json')
            if (cwd.is_symlink() or cwd.parent!=Path.home()/'demoBuild/sabin-assets' or
                    cwd.name!=info['id'] or info['name']!=job.key or info['action']!='prop'):
                raise ValueError('Unexpected asset job')
            master=masters/cwd.name
            master.mkdir(mode=0o700)
            (cwd/'Master').symlink_to(master,target_is_directory=True)
        # Production.draw now passes Path('.') explicitly for the first
        # sketch. Keep nested redraws and user-supplied photos out of this
        # text-only study. Never resolve a foreign cwd through a symlink.
        if kind=='concept' and ((cwd is not None and Path(cwd)!=Path('.')) or
                                Path('reference.jpg').exists() or Path('reference.jpg').is_symlink()):
            raise ValueError('Expected an isolated study prompt')
        if kind=='extract':
            material=Path(cmd[cmd.index('extract')+3])
            if cwd or material.exists():raise ValueError('Expected a fresh study material field')
        while True:
            with ExitStack() as stack:
                source=cwd
                if kind=='concept':
                    # Metadata is normally atomic but PNG writes need their
                    # own staging area when a first sketch is preempted.
                    source=Path(stack.enter_context(tempfile.TemporaryDirectory(dir=Path.cwd())))
                    shutil.copyfile('request.json',source/'request.json')
                    if Path('spec.json').exists():shutil.copyfile('spec.json',source/'spec.json')
                ok=attempt(cmd,waiting,env=dict(produce.ENV,**(env or {})),cwd=source,poll=poll,log=log)
                if ok:
                    if kind=='concept':
                        for name in ('Concepts','Plates'):
                            if (source/name).is_dir():shutil.copytree(source/name,name,dirs_exist_ok=True)
                        for name in ('spec.json','declined.json','state.json','choices.json'):
                            if (source/name).is_file():(source/name).replace(name)
                    return
            print('Releasing private',kind,'for a player',flush=True)
            job.yield_priority()
            if kind=='sculpt':raise InterruptedSculpt()
            if kind=='samples':
                incomplete_samples(Path('Samples')/job.family)
                continue
            if kind=='extract' and material.is_file():
                # material_plate.store publishes only by atomic rename.
                # The next bake independently checks the field and source.
                return
            # Replay this one process with the same study inputs. Completed
            # samples, readers, films and per-take fits remain in place.
            job.gpu({'concept':76000,'reader':41400,'solve':18000,'face':26500,
                     'contour':17500,'atlas':15500,'extract':65000}[kind])
    produce.run=run
    try:yield
    finally:produce.run=original
