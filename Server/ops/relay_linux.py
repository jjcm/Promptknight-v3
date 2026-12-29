"""Run one temporary Development client on a trusted Linux game builder.

Match traffic uses promptknight.fun directly. SSH carries process control and a
disposable fixture's linked game session. The Linux process has no access to a
worker home directory, GPU or real player profile.
"""
from pathlib import PurePosixPath
import re
import shlex
import subprocess


# Invoked inside the private mount namespace. Read the one-time fixture from
# stdin into a tmpfs file for the existing -NightSession test interface.
LAUNCH = r"""
import os, pathlib, re, sys
tag, *args = sys.argv[1:]
assert re.fullmatch('[a-z0-9_]{1,24}', tag)
os.umask(0o077)
path = pathlib.Path('/qa/Saved/QA/Online') / (tag+'.session')
path.parent.mkdir(parents=True)
token = sys.stdin.buffer.read(65)
assert re.fullmatch(b'[a-f0-9]{64}', token)
path.write_bytes(token)
sys.stdin.close()
exe = '/stage/PromptsNight/Binaries/Linux/PromptsNight'
os.execv(exe, [exe, *args])
"""


def validate(stage, cpus):
    if not re.fullmatch(r'/[a-zA-Z0-9_./-]+/Saved/Development/Linux', stage) or '..' in PurePosixPath(stage).parts:
        raise ValueError('Expected absolute staged Linux Development path')
    if not re.fullmatch(r'\d+(?:-\d+)?(?:,\d+(?:-\d+)?)*', cpus):
        raise ValueError('Use a CPU list such as 4-7')


def launch(stage, cpus, tag, command, token, log):
    validate(stage,cpus)
    flags = [s for s in command[1:] if not s.startswith(('-UserDir=', '-abslog=', '-LLM', '-nullrhi'))]
    flags += ['-nullrhi', '-UserDir=/qa/', '-abslog=/qa/ue.log', '-MULTIHOME=127.0.0.1',
              '-NoCore', '-NoTraceServer', '-NoMessaging',
              '-ini:Engine:[/Script/Engine.UserInterfaceSettings]:HardwareCursors=()']
    assert '-NightSandbox' in flags and '-NightExercise=online' in flags
    args = [
        'ionice', '-c3', 'nice', '-n', '15', 'taskset', '-c', cpus,
        'bwrap', '--unshare-pid', '--new-session', '--die-with-parent', '--clearenv',
        '--ro-bind', '/usr', '/usr', '--ro-bind', '/etc', '/etc', '--ro-bind', '/sys', '/sys',
        '--ro-bind-try', '/run/systemd/resolve', '/run/systemd/resolve',
        '--symlink', 'usr/bin', '/bin', '--symlink', 'usr/lib', '/lib', '--symlink', 'usr/lib64', '/lib64',
        '--proc', '/proc', '--dev', '/dev', '--tmpfs', '/tmp', '--tmpfs', '/dev/shm',
        '--tmpfs', '/qa', '--ro-bind', stage, '/stage', '--chdir', '/stage',
        '--setenv', 'HOME', '/qa', '--setenv', 'PATH', '/usr/bin:/bin',
        '--setenv', 'XDG_CACHE_HOME', '/qa/.cache', '--setenv', 'XDG_CONFIG_HOME', '/qa/.config',
        '--setenv', 'LANG', 'C.UTF-8', '--setenv', 'SDL_AUDIODRIVER', 'dummy',
        '/usr/bin/python3', '-I', '-B', '-c', LAUNCH, tag, *flags]
    # The session stays out of the process arguments, environment and logs.
    guard = ['flock', '--shared', '--nonblock', '--close', '-E', '75', str(PurePosixPath(stage).parents[2])]
    remote = 'ulimit -c 0; exec ' + shlex.join(guard + args)
    with token.open('rb') as stream:
        return subprocess.Popen(['ssh', '-T', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=8',
                                 '-o', 'StrictHostKeyChecking=yes', 'sabin', remote],
                                stdin=stream, stdout=log, stderr=subprocess.STDOUT)
