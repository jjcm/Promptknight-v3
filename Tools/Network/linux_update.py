"""Click Restart in a real Linux lobby inside linux_update.sh's disposable namespace."""
import hashlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import shutil
import subprocess
import threading
import time

from PIL import ImageGrab

ROOT = Path('/qa')
INPUT = Path('/release')
FIXTURE = Path('/fixture')
GAME = ROOT / 'Install with spaces'
BEGAN = time.monotonic()
REQUESTS = []
RECORD = json.loads((FIXTURE / 'lobby.pkd.json').read_bytes())['release']


def note(*fields):
    print(round(time.monotonic() - BEGAN, 2), *fields, flush=True)


class Host(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        base = '/v1/updates/linux/' + RECORD['from']
        if self.path == base:
            path = FIXTURE / 'lobby.pkd.json'
        elif self.path == base + '/' + RECORD['sha256']:
            path = FIXTURE / 'lobby.pkd'
        else:
            self.send_error(404)
            return
        REQUESTS.append(path.name)
        note('Request', path.name)
        self.send_response(200)
        self.send_header('Content-Length', str(path.stat().st_size))
        self.send_header('Connection', 'close')
        self.end_headers()
        with path.open('rb') as payload:
            shutil.copyfileobj(payload, self.wfile)


def ctl(*args):
    result = subprocess.run(['xdotool', *map(str, args)], capture_output=True, text=True)
    return result.stdout.strip() if result.returncode == 0 else ''


def window(pid=None):
    args = ['--pid', pid] if pid is not None else ['--name', '.+']
    for win in ctl('search', '--onlyvisible', *args).splitlines():
        geo = dict(s.split('=', 1) for s in ctl('getwindowgeometry', '--shell', win).splitlines())
        if int(geo.get('WIDTH', 0)) >= 880 and int(geo.get('HEIGHT', 0)) >= 480:
            return win, tuple(int(geo[k]) for k in ('X', 'Y', 'WIDTH', 'HEIGHT'))
    return None, None


def lobby(geo):
    x, y, w, h = geo
    frame = ImageGrab.grab(xdisplay=os.environ['DISPLAY']).crop((x, y, x+w, y+h))
    # Wait for both the playable lobby and the highlighted update button.
    def green(i, j):
        r, g, b = frame.getpixel((i, j))[:3]
        return r > 174 and g > 202 and b < 130 and g > b + 93
    play = sum(green(x, round(h * .74)) for x in range(round(w*.06), round(w*.31), 4))
    band = [(sum(green(i, j) for j in range(round(h*.031), round(h*.088))), i)
            for i in range(round(.52*w), round(.76*w), 2)]
    columns = [i for weight, i in band if weight > h*.017]
    return frame, play > w * .009, columns


def wait_for_button(proc):
    until = time.monotonic() + 165
    last = None
    while time.monotonic() < until:
        if proc.poll() is not None:
            raise RuntimeError(f'First game exited with {proc.returncode}')
        win, geo = window(proc.pid)
        if win:
            last, live, band = lobby(geo)
            if live and len(band) > geo[2]*.04 and list(ROOT.glob('profile/**/ready.json')):
                time.sleep(4.25)  # let the opening curtain clear on software Vulkan
                lobby(geo)[0].save('Ready.png')
                return win, geo, (min(band) + max(band)) // 2
        time.sleep(.6)
    if last is not None:
        last.save('Missing.png')
    raise TimeoutError('Restart button did not appear')


def tree(path):
    values = {}
    for entry in sorted(path.rglob('*')):
        if entry.is_symlink():
            raise ValueError('unexpected link')
        if entry.is_file():
            digest = hashlib.sha256()
            with entry.open('rb') as f:
                for block in iter(lambda: f.read(1 << 20), b''):
                    digest.update(block)
            values[entry.relative_to(path)] = (bool(entry.stat().st_mode & 0o111), digest.digest())
    return values


def test():
    if ROOT != Path.cwd() or [line.split(':')[0].strip() for line in Path('/proc/net/dev').read_text().splitlines()[2:]] != ['lo']:
        raise RuntimeError('Run in linux_update.sh with only loopback available')
    if subprocess.check_output([INPUT / 'PromptKnightUpdate', '-version'], text=True).strip() != RECORD['to']:
        raise RuntimeError('Fixture is for a different target')
    shutil.copytree(INPUT, GAME)
    shutil.copyfile(FIXTURE / 'lobby-probe', GAME / 'PromptKnightUpdate')
    abort = (FIXTURE / 'rollback').is_file()
    release = tree(GAME if abort else INPUT)
    with HTTPServer(('127.0.0.1', 18483), Host) as httpd, open('client.log', 'wb') as log:
        threading.Thread(target=httpd.serve_forever, daemon=True).start()
        proc = subprocess.Popen([GAME / 'PromptKnight.sh', '-windowed', '-NoSound', '-NoSplash',
                                 '-NoCore', '-NoTraceServer', '-NoMessaging', '-NoCrashReports',
                                 '-ResX=960', '-ResY=540', '-vulkan', '-sm5', '-AllowCPUDevices'],
                                stdin=subprocess.DEVNULL, stdout=log, stderr=log)
        win, geo, x = wait_for_button(proc)
        note('Restart is visible', geo)
        ctl('windowfocus', win)
        ctl('mousemove', '--window', win, x, round(geo[3]*.058))
        time.sleep(1.2)
        ctl('click', 1)
        time.sleep(.54)
        ImageGrab.grab(xdisplay=os.environ['DISPLAY']).save('Restart.png')
        try:
            rc = proc.wait(timeout=95)
        except subprocess.TimeoutExpired:
            ImageGrab.grab(xdisplay=os.environ['DISPLAY']).save('Timeout.png')
            raise
        if rc != 0:
            raise RuntimeError(f'Old game exit code {rc}')
        note('Old game exited')
        until = time.monotonic() + 185
        clean = False
        observed = False
        while time.monotonic() < until:
            receipts = list(ROOT.glob('profile/**/reached-*'))
            if receipts and not observed:
                note('New build waiting for lobby receipt')
                observed = True
            failed = list(ROOT.glob('profile/**/failed-*'))
            if failed and not abort:
                raise RuntimeError('New game rolled back')
            if abort and (len(failed) != 1 or failed[0].name != 'failed-' + RECORD['sha256']):
                time.sleep(.3)
                continue
            win, geo = window()
            if not receipts and not list(ROOT.glob('profile/**/ready.json')) and not list(ROOT.glob('.PromptKnight-*')):
                clean = True
            if clean and win:
                frame, live, _ = lobby(geo)
                if live:
                    time.sleep(2.25)
                    time.sleep(2.)
                    final, playable, retry = lobby(geo)
                    final.save('Restored.png' if abort else 'Updated.png')
                    if not playable or (not abort and len(retry) > geo[2]*.04) or geo[2:] != (960,540):
                        raise RuntimeError('Wrong mode, retry loop or missing Play button')
                    note('Previous lobby restored' if abort else 'New lobby visible', geo)
                    break
            time.sleep(.3)
        else:
            ImageGrab.grab(xdisplay=os.environ['DISPLAY']).save('NoReceipt.png')
            raise TimeoutError('Missing confirmed second lobby')
        if not observed or not clean or list(ROOT.glob('profile/**/*.pkd*')):
            raise RuntimeError('Missing receipt or pending patch')
        expected = ['lobby.pkd.json', 'lobby.pkd'] + (['lobby.pkd.json'] if abort else [])
        if REQUESTS != expected:
            raise RuntimeError(f'Unexpected requests {REQUESTS}')
        if release != tree(GAME):
            raise RuntimeError('Installed bytes or modes differ')
        note('PASS', len(release), 'files, delta bytes', RECORD['bytes'])
        result = dict(target=RECORD['to'], files=len(release), requested=REQUESTS,
                      verified=True, receipt=not abort, restored=abort, temporaryRemoved=True,
                      deltaBytes=RECORD['bytes'])
        (ROOT / 'receipt.json').write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    test()
