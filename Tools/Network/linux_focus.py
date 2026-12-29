"""Measure the packaged game inside the isolated desktop from linux_drop.sh.

Xvfb may receive one frame in several horizontal strips. Subscribe to raw
window damage without coalescing updates. Count a frame only after all of
its rows have arrived. A compositing desktop would need a different probe.
"""
import ctypes as c
import json
import re
from pathlib import Path
import subprocess
from time import monotonic, sleep


class Rectangle(c.Structure):
    _fields_ = [("x", c.c_short), ("y", c.c_short),
                ("width", c.c_ushort), ("height", c.c_ushort)]


class Change(c.Structure):
    _fields_ = [("kind", c.c_int), ("serial", c.c_ulong), ("sent", c.c_int),
                ("display", c.c_void_p), ("window", c.c_ulong), ("damage", c.c_ulong),
                ("level", c.c_int), ("more", c.c_int), ("stamp", c.c_ulong),
                ("area", Rectangle), ("bounds", Rectangle)]


class Presents:
    def __init__(self, win):
        x = c.CDLL("libX11.so.6")
        d = c.CDLL("libXdamage.so.1")
        x.XOpenDisplay.argtypes = [c.c_char_p]
        x.XOpenDisplay.restype = c.c_void_p
        x.XCloseDisplay.argtypes = x.XPending.argtypes = [c.c_void_p]
        x.XSync.argtypes = [c.c_void_p, c.c_int]
        x.XNextEvent.argtypes = [c.c_void_p, c.c_void_p]
        d.XDamageQueryExtension.argtypes = [c.c_void_p, c.POINTER(c.c_int), c.POINTER(c.c_int)]
        d.XDamageCreate.argtypes = [c.c_void_p, c.c_ulong, c.c_int]
        d.XDamageCreate.restype = c.c_ulong
        d.XDamageDestroy.argtypes = [c.c_void_p, c.c_ulong]
        self.x, self.damage = x, d
        self.display = x.XOpenDisplay(None)
        base = c.c_int()
        if not self.display or not d.XDamageQueryExtension(self.display, c.byref(base), c.byref(c.c_int())):
            raise ValueError("XDamage unavailable")
        self.kind = base.value
        self.watch = d.XDamageCreate(self.display, int(win), 0)
        self.event = (c.c_long * 24)()  # XEvent
        self.change = c.cast(self.event, c.POINTER(Change))

    def close(self):
        self.damage.XDamageDestroy(self.display, self.watch)
        self.x.XCloseDisplay(self.display)

    def measure(self, duration=3):
        # Finish the change of focus and discard older, still in-flight
        # redraw messages before opening the measurement window.
        self.x.XSync(self.display, 1)
        stamps = []
        start = monotonic()
        frames, row = 0, None
        while monotonic() - start < duration:
            sleep(.01)
            while self.x.XPending(self.display):
                self.x.XNextEvent(self.display, self.event)
                event = self.change.contents
                if event.kind != self.kind or event.damage != self.watch:
                    continue
                area = event.area
                if row is None and area.y:
                    continue  # the first frame started before this interval
                if (area.x or area.width != 1600 or (row is not None and row != area.y)
                        or not area.height or area.y + area.height > 900):
                    raise RuntimeError("Expected complete frames on the private display")
                row = area.y + area.height
                if row == 900:
                    stamps.append(event.stamp)
                    frames += 1
                    row = 0
        elapsed = monotonic() - start
        if frames < 2:
            raise RuntimeError("No complete window updates")
        span = (stamps[-1] - stamps[0]) % 2**32 / 1000
        if abs(span - elapsed) > .16:
            raise RuntimeError("Window update timestamps disagree with the sampling interval")
        return {"frames": frames, "seconds": round(elapsed, 5), "fps": round(frames / elapsed, 2)}


def focus_test(game, win, rate, control, wait_for, log_text, click, idle=False):
    """Check keyboard return before any mouse input can reactivate Slate."""
    alt = subprocess.Popen(["xmessage", "-title", "PKFocusProbe", "-geometry", "106x40+0+0", "Focus test"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def window():
        try:
            return control("search", "--onlyvisible", "--name", "^PKFocusProbe$").splitlines()[0]
        except (subprocess.CalledProcessError, IndexError):
            return None

    meter = Presents(win)
    result = {"cap": rate or 120, "default": not rate}

    def measure(label, target):
        control("windowfocus", target)
        sleep(2)
        if control("getwindowfocus", "-f") != target:
            raise RuntimeError("Could not set focus for " + label)
        values = meter.measure()
        if control("getwindowfocus", "-f") != target or game.poll() is not None:
            raise ValueError("Lost test window")
        print(label, values)
        result[label] = values

    try:
        other = wait_for(alt, 8, "alternate window", window)
        if idle:
            # Let the island finish loading before switching away. Trigger
            # the active game only after a full sample in the background.
            sleep(8)
            control("windowfocus", other)
            sleep(3)
            samples = []
            stop = monotonic() + 166
            while not Path("finish").exists():
                if monotonic() >= stop:
                    raise TimeoutError("No signal from the active game")
                if game.poll() is not None or alt.poll() is not None or control("getwindowfocus", "-f") != other:
                    raise ValueError("Lost idle lobby")
                samples.append(meter.measure())
                if len(samples) == 1:
                    Path("ready").touch()
            version, = re.findall(r"=== PromptKnight (\d+\.\d+\.\d+) Linux Shipping ", log_text())
            if len(samples) < 2 or "phase=countdown" in log_text():
                raise ValueError("Expected an idle lobby throughout")
            return json.dumps(dict(version=version, samples=samples), indent=2) + "\n"
        # The lobby can accept input while the island is still assembling.
        # Let it spend ~720 frames on assembly, even at the 30 FPS setting.
        sleep(720 / result["cap"])
        measure("lobby", win)
        measure("background", other)
        measure("refocus", win)
        click(1360, 260)
        measure("clicked", win)
        click(304, 684)
        wait_for(game, 35, "glider", lambda: "phase=drop" in log_text())
        measure("gliderBackground", other)
        if "phase=battle" in log_text() or "alive=100/100" not in log_text():
            raise ValueError("Expected the 100-fighter glide")
    finally:
        meter.close()
        alt.terminate()
        alt.wait(timeout=3)
    return json.dumps(result, indent=2) + "\n"


def validate(result, previous=False):
    """A slow machine can use a lower cap. Distinguish a full-rate game
    from an inactive lobby before trusting the refocus measurement.
    """
    cap = result["cap"]
    if cap not in (30, 45, 60, 75, 90, 120) or type(result["default"]) is not bool:
        raise ValueError("Expected a capped lobby")
    for step in ("lobby", "background", "refocus", "clicked", "gliderBackground"):
        row = result[step]
        frames, seconds, fps = row["frames"], row["seconds"], row["fps"]
        if (type(frames) is not int or not 3 <= seconds <= 3.3
                or not abs(frames / seconds - fps) <= .01):
            raise ValueError("Invalid update count for " + step)
        target = 15 if step == "background" or (previous and step == "refocus") else cap
        # Allow small variations in actual frame delivery during the glide.
        if not target * .85 <= fps <= target + 2:
            raise ValueError(f"{step} ran at {fps} FPS, expected about {target}. "
                             "If the GPU cannot sustain the selected rate, try 30 FPS.")


if __name__ == "__main__":
    import sys
    if not sys.argv[1:]:
        raise SystemExit("Supply the focus.json files from linux_drop.sh")
    for name in sys.argv[1:]:
        result = json.loads(Path(name).read_text())
        validate(result)
        print(name, result["cap"], "FPS passed")
