"""Exercise all three hardware cursors in a private Xvfb instance.

Run via linux_cursor.sh. Checks the actual cursor pixels returned by the
X server against the art files. Uses only disposable test profiles.
"""
import ctypes as c
from pathlib import Path
import os
import subprocess
import sys
import time

from PIL import Image, ImageGrab, ImageChops

ROOT = Path.cwd()
GAME = Path(sys.argv[1])
ART = Path(sys.argv[2])


class XCursor(c.Structure):
    _fields_ = [('x', c.c_short), ('y', c.c_short), ('width', c.c_ushort),
                ('height', c.c_ushort), ('xhot', c.c_ushort), ('yhot', c.c_ushort),
                ('serial', c.c_ulong), ('pixels', c.POINTER(c.c_ulong))]


def cursor():
    p = fix.XFixesGetCursorImage(display)
    try:
        obj = p.contents
        raw = b''.join((obj.pixels[i] & 0xffffffff).to_bytes(4, 'little')
                       for i in range(obj.width * obj.height))
        return Image.frombytes('RGBA', (obj.width, obj.height), raw, 'raw', 'BGRA')
    finally:
        xlib.XFree(p)


def move(x, y):
    # XTest sends real motion events through the private X server,
    # including focus notifications on entry to the game window.
    xtest.XTestFakeMotionEvent(display, 0, int(geo['X'])+x, int(geo['Y'])+y, 0)
    xlib.XSync(display, 0)


def ctl(*args):
    return subprocess.run(['xdotool', *map(str, args)], check=True,
                          capture_output=True, text=True).stdout.strip()


def check_cursor(name, x, y, hold=False):
    move(x, y)
    time.sleep(1)
    if hold:
        ctl('mousedown', '1')
    image = cursor()
    try:
        for i in range(36):
            # Real mice generate successive motion events. Slate queries
            # the cursor on motion using the previous game frame's hover.
            move(x + i % 3 - 1, y)
            time.sleep(.35)
            image = cursor()
            if image.width not in (36, 72):
                continue
            src = Image.open(ART / (name + ('@2x' if image.width == 72 else '') + '.png')).convert('RGBA')
            if image.size != src.size:
                continue
            # XFixes may return associated alpha. The opaque pixels and
            # alpha mask still match our assets exactly.
            mask = src.getchannel('A')
            opaque = mask.point(lambda value: 255 if value == 255 else 0)
            delta = ImageChops.difference(image.convert('RGB'), src.convert('RGB'))
            equal = not Image.composite(delta, Image.new('RGB', src.size), opaque).getbbox()
            if equal and opaque.getbbox() and mask.tobytes() == image.getchannel('A').tobytes():
                print(name, image.size, 'matches', flush=True)
                break
        else:
            raise ValueError(f'{name} did not match, actual size {image.size} at {ctl("getmouselocation")}')
    finally:
        image.save(ROOT / f'{name}.png')
        ImageGrab.grab(xdisplay=os.environ['DISPLAY']).save(ROOT / f'window-{name}.png')
        if hold:
            ctl('mouseup', '1')


def wait_window(proc, start):
    while time.monotonic() - start < 160:
        if proc.poll() is not None:
            raise RuntimeError(f'Game exited with {proc.returncode}')
        try:
            wins = ctl('search', '--onlyvisible', '--pid', proc.pid).splitlines()
        except subprocess.CalledProcessError:
            wins = []
        for w in wins:
            geom = dict(l.split('=', 1) for l in ctl('getwindowgeometry', '--shell', w).splitlines())
            if int(geom['WIDTH']) >= 900 and int(geom['HEIGHT']) >= 450:
                return w, int(geom['WIDTH']), int(geom['HEIGHT'])
        time.sleep(.5)
    raise TimeoutError('Could not locate the game window')


if str(ROOT) != '/qa' or not os.environ['DISPLAY'].startswith(':'):
    sys.exit('Use the isolated test launcher')
xlib = c.CDLL('libX11.so.6')
xlib.XOpenDisplay.argtypes = [c.c_char_p]
xlib.XOpenDisplay.restype = c.c_void_p
xlib.XFree.argtypes = [c.c_void_p]
display = xlib.XOpenDisplay(None)
if not display:
    sys.exit('Xvfb did not start')
xtest = c.CDLL('libXtst.so.6')
xtest.XTestFakeMotionEvent.argtypes = [c.c_void_p, c.c_int, c.c_int, c.c_int, c.c_ulong]
xlib.XSync.argtypes = [c.c_void_p, c.c_int]
fix = c.CDLL('libXfixes.so.3')
fix.XFixesGetCursorImage.argtypes = [c.c_void_p]
fix.XFixesGetCursorImage.restype = c.POINTER(XCursor)
started = time.monotonic()
with (ROOT / 'qa.log').open('wb') as f:
    player = [GAME / 'PromptKnight.sh'] if (GAME / 'PromptKnight.sh').is_file() else [
        GAME / 'PromptsNight/Binaries/Linux/PromptsNight', 'PromptsNight', '-NightPointerTrace',
        '-NoScreenMessages', '-abslog=/qa/test.log', '-stdout']
    proc = subprocess.Popen([*player, '-windowed', '-NoSound', '-NoSplash',
                             '-NoCore', '-NoTraceServer', '-NoMessaging', '-NoCrashReports',
                             '-ResX=960', '-ResY=540', '-NightProfile=qa_mouse',
                             '-UserDir=/qa/profile/', '-vulkan', '-sm5', '-AllowCPUDevices'],
                            stdin=subprocess.DEVNULL, stdout=f, stderr=f)
    try:
        win, width, height = wait_window(proc, started)
        print('Window', width, height, flush=True)
        ctl('windowfocus', win)
        ctl('mousemove', '--window', win, width // 2, height // 2)
        # Wait for the animated entry wipe to finish on slow software renderers.
        geo = dict(l.split('=', 1) for l in ctl('getwindowgeometry', '--shell', win).splitlines())
        for _ in range(125):
            time.sleep(1)
            frame = ImageGrab.grab(xdisplay=os.environ['DISPLAY'])
            r, g, b = frame.getpixel((int(geo['X'])+round(width*.115), int(geo['Y'])+round(height*.74)))[:3]
            if r > 178 and g > 202 and b < 125:
                break
        else:
            frame.save('startup.png')
            raise TimeoutError('Lobby did not appear')
        time.sleep(2)
        move(int(width * .019), int(height * .4))
        ctl('click', 1)
        time.sleep(2)
        check_cursor('Arrow', int(width * .019), int(height * .40))
        check_cursor('Ready', int(width * .715), int(height * .53))
        check_cursor('Press', int(width * .715), int(height * .53), True)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
