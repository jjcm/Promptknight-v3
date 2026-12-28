"""Run one sandboxed Development client for cross_play.py.

The only external connection is the caller's SSH pipe. Each game sees one
UDP peer on localhost. This deliberately doesn't exercise public matchmaking.
"""

import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import threading
import time

LOOP = '127.0.0.1'
PORT = 28411


def launch(host, qa, program, prefix, cwd):
    tag = qa.name + ('h' if host else 'g')
    role = 'host' if host else 'guest'
    addr = '/Engine/Maps/Entry?listen' if host else f'{LOOP}:{PORT + 2}'
    flags = [
        addr, '-NullRHI', '-RenderOffscreen', '-NoSound', '-NoSplash', '-NoFocus',
        '-NoCore', '-NoScreenMessages', '-NoMessaging', '-NoTraceServer',
        # The isolated NullRHI client owns no pointer or window. Hardware
        # cursors are exercised separately on a rendered X11 desktop.
        '-ini:Engine:[/Script/Engine.UserInterfaceSettings]:HardwareCursors=()',
        '-NoCrashReports', '-unattended', '-unattendedscript', '-stdout',
        '-MULTIHOME=' + LOOP, f'-port={PORT if host else PORT + 3}',
        '-NightLimit=440', '-NightTempo=7', '-NightCrew=2', '-NightSeed=36',
        '-NightProfile=' + tag, '-NightCache=' + tag, '-NightOut=' + tag,
        '-NightExercise=' + role, '-UserDir=' + str(qa) + '/',
        '-abslog=' + str(qa / 'test.log'), '-ExecCmds=t.MaxFPS 75',
    ]
    env = dict(os.environ, HOME=str(qa), TMPDIR=str(qa) + '/', CFFIXED_USER_HOME=str(qa),
               XDG_RUNTIME_DIR=str(qa), XDG_CONFIG_HOME=str(qa / '.config'),
               XDG_CACHE_HOME=str(qa / '.cache'), SDL_AUDIO_DRIVER='dummy', SDL_AUDIODRIVER='dummy')
    with (qa / 'stdout.log').open('wb') as log:
        return subprocess.Popen([*prefix, program, *flags], env=env, cwd=cwd,
                                stdin=subprocess.DEVNULL, stdout=log, stderr=log)


def close(proc):
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=7)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()


def wait_host(proc, qa):
    end = time.monotonic() + 75
    while time.monotonic() < end:
        if proc.poll() is not None:
            raise RuntimeError('Host process exited early')
        if 'Night exercise host' in (qa / 'stdout.log').read_text(errors='replace'):
            return
        time.sleep(.2)
    raise RuntimeError('Host did not reach the room')


def bridge(server, qa, proc, src, dst):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((LOOP, PORT + (1 if server else 2)))
    sock.settimeout(.15)
    peer = (LOOP, PORT) if server else None
    count = [0, 0]
    done = threading.Event()

    def read_size(n):
        data = b''
        while len(data) < n:
            part = os.read(src, n - len(data))
            if not part:
                raise EOFError
            data += part
        return data

    def receive():
        try:
            while not done.is_set():
                length, = struct.unpack('!H', read_size(2))
                payload = read_size(length)
                if peer and length:
                    sock.sendto(payload, peer)
                    count[1] += 1
        except (OSError, EOFError):
            done.set()

    threading.Thread(target=receive, daemon=True).start()
    deadline = time.monotonic() + 460
    try:
        while time.monotonic() < deadline and proc.poll() is None and not done.is_set():
            try:
                payload, address = sock.recvfrom(65535)
            except socket.timeout:
                continue
            if address[0] != LOOP or not payload:
                continue
            if peer is None:
                peer = address
            if address != peer:
                continue
            frame = struct.pack('!H', len(payload)) + payload
            while frame:
                frame = frame[os.write(dst, frame):]
            count[0] += 1
    except BrokenPipeError:
        pass
    finally:
        done.set()
        sock.close()
    if proc.poll() is None:
        try:
            proc.wait(timeout=15)
        except subprocess.TimeoutExpired:
            close(proc)
    text = (qa / 'test.log').read_text(errors='replace')
    signals = ['Set ProjectVersion to', 'NetCL:', 'Night session.', 'Join succeeded',
               'Night launch ', 'Night result #', 'Night exercise settled', 'Network Failure:',
               'UNetConnection::Close:', 'Fatal error:', 'Ensure condition failed']
    report = dict(code=proc.returncode, host=server, sent=count[0], received=count[1],
                  ended='phase 5' in text and 'alive 1 ' in text,
                  clean=not any(k in text for k in ('Fatal error', 'Ensure condition failed', 'Error:', 'Network Failure:')),
                  lines=[line[:300] for line in text.splitlines() if any(k in line for k in signals)][:32])
    (qa / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    return report


def linux_peer():
    qa, stage = Path(sys.argv[1]), Path(sys.argv[2])
    host = bool(int(sys.argv[3]))
    if socket.if_nameindex() != [(1, 'lo')]:
        raise RuntimeError('Expected an isolated Linux loopback network')
    proc = launch(host, qa, stage / 'PromptsNight/Binaries/Linux/PromptsNight', [], stage)
    try:
        if host:
            wait_host(proc, qa)
        print('GUEST_READY' if not host else 'HOST_READY', file=sys.stderr, flush=True)
        report = bridge(host, qa, proc, 0, 1)
        print('CLIENT_RESULT', json.dumps(report), file=sys.stderr, flush=True)
    finally:
        close(proc)


if __name__ == '__main__':
    linux_peer()
