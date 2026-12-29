"""Check entry, replication and settlement between packaged Mac and Linux clients.

Run both directions with separate temporary profiles. The Linux stage must
be built with Tools/linux.sh development. The Mac needs a Development app.
Only the sanitized aggregate JSON is suitable for inclusion in a report.
"""

import argparse
import json
import os
from pathlib import Path
import re
import secrets
import shlex
import subprocess
import time

from loopback_peer import bridge, close, launch, wait_host

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def start_remote(opts, qa, host):
    stage = str(opts.linux_project / 'Saved/Development/Linux')
    remote = str(opts.linux_project / 'Saved/Tests' / qa.name)
    cmd = ['ionice', '-c3', 'nice', '-n', '19']
    if opts.cpus:
        cmd.extend(['taskset', '-c', opts.cpus])
    cmd.extend([
        'bwrap', '--unshare-net', '--unshare-pid', '--new-session', '--die-with-parent',
        '--ro-bind', '/usr', '/usr', '--ro-bind', '/etc', '/etc', '--ro-bind', '/sys', '/sys',
        '--symlink', 'usr/bin', '/bin', '--symlink', 'usr/lib', '/lib', '--symlink', 'usr/lib64', '/lib64',
        '--proc', '/proc', '--dev', '/dev', '--tmpfs', '/tmp', '--tmpfs', '/dev/shm',
        '--ro-bind', stage, stage, '--bind', remote, remote, '--chdir', remote,
        '/usr/bin/python3', '-u', '-c', (HERE / 'loopback_peer.py').read_text(),
        remote, stage, str(int(host))])
    command = 'set -eu; umask 077; ulimit -c 0; mkdir -p ' + shlex.quote(str(Path(remote).parent))
    command += '; mkdir ' + shlex.quote(remote) + '; exec ' + shlex.join(cmd)
    with (qa / 'remote.log').open('wb') as log:
        return subprocess.Popen(['ssh', '-T', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=8',
                                 opts.host, command],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log)


def trial(opts, mac_host):
    qa = ROOT / 'Saved/Tests/Rooms' / ('xplay' + secrets.token_hex(4))
    qa.mkdir(mode=0o700, parents=True)
    program = opts.app.resolve() / 'Contents/MacOS/PromptsNight'
    print('Hosting on', 'Mac' if mac_host else 'Linux', 'in', qa.name, flush=True)
    peer = mac = None

    def launch_mac():
        return launch(mac_host, qa, program, ['sandbox-exec', '-f', HERE / 'loopback.sb'], qa)

    try:
        if mac_host:
            mac = launch_mac()
            wait_host(mac, qa)
            sockets = subprocess.run(['lsof', '-nP', '-a', '-p', str(mac.pid), '-i'],
                                     text=True, capture_output=True, check=True).stdout
            if '127.0.0.1:28411' not in sockets or '*:' in sockets:
                raise RuntimeError('Unexpected Mac game binding')
        peer = start_remote(opts, qa, not mac_host)
        if not mac_host:
            timeout = time.monotonic() + 75
            while 'HOST_READY' not in (qa / 'remote.log').read_text(errors='replace'):
                if peer.poll() is not None or time.monotonic() > timeout:
                    raise RuntimeError('Linux host failed to start')
                time.sleep(.2)
            mac = launch_mac()
        bridge(mac_host, qa, mac, peer.stdout.fileno(), peer.stdin.fileno())
        peer.stdin.close()
        if peer.wait(timeout=40):
            raise RuntimeError('Remote player failed, check ' + str(qa / 'remote.log'))
    finally:
        if mac:
            close(mac)
        if peer:
            if not peer.stdin.closed:
                peer.stdin.close()
            try:
                peer.wait(timeout=22)
            except subprocess.TimeoutExpired:
                close(peer)
    return qa


def handshake(version):
    # The patch keeps wire 4 and the exact Unreal serializers from 0.7.0.
    return "0.7.0" if version in ("0.7.1","0.7.2","0.7.3","0.7.4","0.7.5","0.7.6") else version


def audit(path, version):
    mac = json.loads((path / 'summary.json').read_text())
    rows = (path / 'remote.log').read_text(errors='replace').splitlines()
    linux = json.loads(next(l for l in rows if l.startswith('CLIENT_RESULT ')).removeprefix('CLIENT_RESULT '))
    assert mac['host'] != linux['host']
    assert mac['sent'] == linux['received'] > 0 and linux['sent'] == mac['received'] > 0
    seats = {}
    versions = set()
    for platform, item in [('Mac arm64', mac), ('Linux x86_64', linux)]:
        assert item['code'] == 0 and item['clean'] and item['ended'], (platform, item)
        text = '\n'.join(item['lines'])
        role = 'host' if item['host'] else 'guest'
        assert 'Set ProjectVersion to ' + version + '.' in text, 'Unexpected packaged game version'
        code = re.search(r'PromptsNight ' + re.escape(handshake(version)) +
            r', NetCL: (\d+), EngineNetworkVersion: (\d+), GameNetworkVersion: (\d+) \(Checksum: (\d+)\)', text)
        assert code, 'Network version did not match the release'
        versions.add(tuple(map(int, code.groups())))
        assert 'Night exercise settled ' + role in text
        assert ('Night session. Role 2' if item['host'] else 'Night session. Role 3') in text
        if item['host']:
            assert 'Night launch 2 humans on seed 36' in text
        rank, tags, wins, blended = map(int, re.search(
            r'Night result #(\d+) of 32, (\d+) tags. Wins (\d+) Blender (\d+)', text).groups())
        assert 1 <= rank <= 32
        seats[role] = dict(platform=platform, exit_code=0, settled=True,
                           datagrams_sent=item['sent'], datagrams_received=item['received'],
                           placement=rank, tags=tags, wins=wins, blended=blended)
    assert seats['host']['placement'] != seats['guest']['placement'] and len(versions) == 1
    print('Completed', seats['host']['platform'], 'hosting, both players settled', flush=True)
    return versions.pop(), dict(seed=36, players=32, human_seats=2, **seats)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', required=True, help='SSH alias for the Linux machine')
    parser.add_argument('--linux-project', type=Path, required=True)
    parser.add_argument('--cpus', help='optional Linux taskset list, e.g. 12-15')
    parser.add_argument('--app', type=Path, default=ROOT / 'Builds/Development/PromptKnight.app')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--audit', nargs=2, type=str, metavar=('MAC_HOST', 'LINUX_HOST'),
                        help='only audit two existing private QA profiles')
    opts = parser.parse_args()
    if not __debug__:
        parser.error('do not disable Python assertions')
    if not re.fullmatch(r'[a-zA-Z0-9_][a-zA-Z0-9._@-]*', opts.host):
        parser.error('expected an SSH host alias')
    if not opts.linux_project.is_absolute() or '..' in opts.linux_project.parts:
        parser.error('provide an absolute Linux project directory')
    if opts.cpus and not re.fullmatch('[0-9][0-9,-]*', opts.cpus):
        parser.error('invalid Linux CPU list')
    if opts.audit and any(not re.fullmatch('xplay[0-9a-f]{8}', name) for name in opts.audit):
        parser.error('invalid QA profile name')
    if opts.output.exists():
        parser.error('choose a new output file')
    os.umask(0o077)
    version = re.search(r'^ProjectVersion=([0-9.]+)$',
                        (ROOT / 'Config/DefaultGame.ini').read_text(), re.M).group(1)
    profiles = ([ROOT / 'Saved/Tests/Rooms' / name for name in opts.audit] if opts.audit
                else (trial(opts, mac_host) for mac_host in (True, False)))
    runs = [audit(path, version) for path in profiles]
    assert runs[0][0] == runs[1][0] and runs[0][1]['host']['platform'] != runs[1][1]['host']['platform']
    cl, engine, game, checksum = runs[0][0]
    report = dict(game='PromptKnight', version=version, handshake=handshake(version), build='Packaged Development',
                  net_changelist=cl, engine_network_version=engine, game_network_version=game,
                  net_checksum=checksum, rounds=[r[1] for r in runs],
                  scope='Two independent clients with separate QA profiles in private LAN matches over SSH.',
                  limits='Headless simulation. Rendering, public matchmaking and the public relay have their own tests.')
    with opts.output.open('x') as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')


if __name__ == '__main__':
    main()
