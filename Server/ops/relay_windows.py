"""Run a cooked Windows Development client under Wine for a private cross-play check."""
from pathlib import PurePosixPath
import re
import shlex
import subprocess

# All private session files are confined to this disposable container.
# Never place the linked QA credential in argv, the image, a bind or the log.
LAUNCH = r"""
import os, pathlib, re, sys
tag,*args=sys.argv[1:]
assert re.fullmatch('[a-z0-9_]{1,24}',tag)
os.umask(0o077)
folder=pathlib.Path(os.environ["WINEPREFIX"])/"drive_c/qa/Saved/QA/Online"
folder.mkdir(mode=0o700,parents=True)
token=sys.stdin.buffer.read(65)
assert re.fullmatch(b'[a-f0-9]{64}',token)
(folder/(tag+'.session')).write_bytes(token)
sys.stdin.close()
exe="C:/stage/PromptsNight/Binaries/Win64/PromptsNight.exe"
os.execvp("xvfb-run",["xvfb-run","-a","wine",exe,*args])
"""


def validate(stage, cpus):
    if not re.fullmatch(r'/[a-zA-Z0-9_./-]+/Saved/Development/Windows',stage) or '..' in PurePosixPath(stage).parts:
        raise ValueError('Expected an absolute staged Windows Development path')
    if not re.fullmatch(r'\d+(?:-\d+)?(?:,\d+(?:-\d+)?)*',cpus):
        raise ValueError('Use a CPU list such as 4-7')


def launch(stage, cpus, tag, command, token, log):
    validate(stage,cpus)
    flags=[s for s in command[1:] if not s.startswith(('-UserDir=', '-abslog=', '-LLM', '-nullrhi'))]
    flags+=['-nullrhi','-UserDir=C:/qa/','-abslog=C:/qa/ue.log','-MULTIHOME=127.0.0.1',
            '-NoCore','-NoTraceServer','-NoMessaging','-corelimit=4','-FullStdOutLogOutput',
            '-ini:Engine:[/Script/Engine.UserInterfaceSettings]:HardwareCursors=()']
    assert '-NightSandbox' in flags and '-NightExercise=online' in flags
    drive='/home/nonroot/.local/share/wineprefixes/prefix/drive_c'
    args=['sudo','-n','docker','run','--rm','--init','-i','--cap-drop=ALL','--security-opt=no-new-privileges',
          '--memory=10g','--cpuset-cpus='+cpus,'--shm-size=400m','--log-driver=none',
          '--mount',f'type=bind,source={stage},target={drive}/stage,readonly',
          '-e','WINEDEBUG=-all','promptknight/ue-autosdk:5.9-72777b0',
          'timeout','270','python3','-I','-B','-c',LAUNCH,tag,*flags]
    guard=['flock','--shared','--nonblock','--close','-E','75',str(PurePosixPath(stage).parents[2])]
    with token.open('rb') as stream:
        return subprocess.Popen(['ssh','-T','-o','BatchMode=yes','-o','ConnectTimeout=10',
                                 '-o','StrictHostKeyChecking=yes','sabin','exec '+shlex.join(guard+args)],
                                stdin=stream,stdout=log,stderr=subprocess.STDOUT)
