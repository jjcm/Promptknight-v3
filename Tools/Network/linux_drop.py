"""Run a 100-fighter solo drop in the Linux player via linux_drop.sh.

Select the same point on the snow line and hold forward for 30 seconds in
battle. Only the drop and inputs are fixed. Random draws, weather, other
fighters and their actions are part of each ordinary Shipping match.
"""
from pathlib import Path
import os
import re
import subprocess
import sys
from time import monotonic, sleep


def control(*args):
    command = ["xdotool", *map(str, args)]
    return subprocess.run(command, text=True, check=True, capture_output=True, timeout=4).stdout.strip()


def wait_for(process, delay, description, check):
    deadline = monotonic() + delay
    while monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"Game exited with {process.returncode} while waiting for {description}")
        result = check()
        if result:
            return result
        sleep(.2)
    raise TimeoutError(description)


def game_window(process):
    try:
        wins = control("search", "--onlyvisible", "--pid", process.pid).splitlines()
        for win in wins:
            raw = control("getwindowgeometry", "--shell", win)
            props = dict(line.split("=", 1) for line in raw.splitlines())
            if (int(props["WIDTH"]), int(props["HEIGHT"])) == (1600, 900):
                return win, int(props["X"]), int(props["Y"])
    except subprocess.CalledProcessError:
        pass


def log_text():
    paths = list(Path("/qa/profile").rglob("PromptKnight-Crash.log"))
    if not paths:
        return ""
    if len(paths) != 1:
        raise ValueError("Expected exactly one test profile")
    return paths[0].read_text(errors="replace")


def timings(text):
    """Keep only the Shipping header and the first complete solo intervals."""
    stamp = r"^20\d\d-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z \+\d+\.\d+s pid=\d+ "
    header, = re.findall(stamp + r"=== PromptKnight \d+\.\d+\.\d+ Linux Shipping image=0x[\da-fA-F]+ ===$", text, re.M)
    if not re.search(r"phase=drop screen=field panel=0 net=solo player=gliding alive=100/100 crew=1", text):
        raise ValueError("Missing 100-player glide")
    rows = re.findall(stamp + r"pacing (?:countdown|drop|battle) [a-z0-9. =>]+$", text, re.M)
    phases = [line.split(" pacing ")[1].split()[0] for line in rows]
    if not re.fullmatch("(?:countdown )+(?:drop )+battle battle", " ".join(phases)):
        raise ValueError("Expected countdown, glide and two full combat windows")
    if any(float(re.search(r" ms=([\d.]+)", line)[1]) < 14999 for line in rows[-2:]):
        raise ValueError("Incomplete combat interval")
    return "\n".join([re.sub(r"image=0x[\da-fA-F]+", "image=0x0", header), *rows]) + "\n"


def play(game, mode, limit):
    photos = mode == 'photos'
    from PIL import ImageGrab

    win, x, y = wait_for(game, 70, "1600 × 900 window", lambda: game_window(game))
    control("windowfocus", win)

    def grab():
        return ImageGrab.grab(bbox=(x, y, x + 1600, y + 900), xdisplay=os.environ["DISPLAY"])

    def click(u, v):
        control("mousemove", "--window", win, u, v)
        sleep(.25)
        control("mousedown", "1")
        sleep(.09)
        control("mouseup", "1")

    def ready():
        if "phase=lobby" not in log_text():
            return False
        r, g, b = grab().getpixel((184, 666))[:3]
        return r > 178 and g > 202 and b < 125

    control("mousemove", "--window", win, 1430, 95)
    wait_for(game, 45, "Play Solo", ready)
    if mode in ("focus", "idle"):
        from linux_focus import focus_test
        return focus_test(game, win, limit, control, wait_for, log_text, click, idle=mode == "idle")
    sleep(2)
    if photos:
        grab().save("lobby.png")
    click(304, 684)
    wait_for(game, 10, "countdown", lambda: "phase=countdown" in log_text())
    # Let the map open. The board is 780 px across with origin at (598,450).
    # The first amber squad marker should now be over Tea Terraces in E5.
    sleep(5.95)
    click(659, 467)
    sleep(.55)
    chart = grab()
    amber = sum(r > 220 and 156 < g < 224 and b < 130
                for r, g, b in (chart.getpixel((u, v))[:3]
                                for u in range(656, 663) for v in range(464, 471)))
    if amber < 30 or "phase=drop" in log_text():
        chart.save("missed.png")
        raise ValueError("Selection did not land on the snow line")
    if photos:
        chart.save("map.png")
    wait_for(game, 16, "glider", lambda: "phase=drop" in log_text())
    glide = monotonic()
    first = None
    recorded = set()
    while monotonic() - glide < 70:
        if game.poll() is not None:
            raise RuntimeError("Game exited mid-match")
        text = log_text()
        if "phase=battle" in text:
            if first is None:
                first = monotonic()
                control("keydown", "w", "keydown", "d")
            if "strafe" not in recorded and monotonic() - first >= 1.1:
                control("keyup", "d")
                recorded.add("strafe")
            if text.count("pacing battle ") >= 2:
                control("keyup", "w")
                return timings(text)
            if "phase=results" in text:
                raise ValueError("Round ended early")
        if photos:
            start = glide if first is None else first
            beats = [6, 12, 15.75] if first is None else [1.2, 3, 5, 8, 16, 22]
            for beat in beats:
                if beat not in recorded and monotonic() - start >= beat:
                    grab().save(f"view-{beat}.png")
                    recorded.add(beat)
        sleep(.1)
    raise TimeoutError("30 seconds in battle")


def main(mode, baseline):
    if (Path.cwd() != Path("/qa") or not os.environ.get("DISPLAY", "").startswith(":")
            or Path("/proc/net/dev").read_text().count(":") != 1
            or mode not in ("measure", "photos", "focus", "idle")):
        raise RuntimeError("Use the isolated linux_drop.sh fixture")
    limit = 0
    if mode == "focus":
        limit = int(baseline)
        if limit not in (0, 30, 45, 60, 75, 90, 120):
            raise ValueError("Invalid cap")
        if limit:
            settings = Path("/qa/profile/Saved/Config/Linux/GameUserSettings.ini")
            settings.parent.mkdir(parents=True)
            settings.write_text("[/Script/Engine.GameUserSettings]\nVersion=5\nbUseVSync=False\n"
                                f"FrameRateLimit={limit}.000000\nResolutionSizeX=1600\n"
                                "ResolutionSizeY=900\nFullscreenMode=2\n")
    elif baseline not in ("cold", "warm"):
        raise ValueError("Expected a cold or warm launch")
    os.environ.pop("__EGL_VENDOR_LIBRARY_FILENAMES", None)
    os.environ.pop("LIBGL_ALWAYS_SOFTWARE", None)
    args = ["/game/PromptKnight.sh", "-windowed", "-NoSound", "-NoSplash", "-NoCore",
            "-NoTraceServer", "-NoMessaging", "-NoCrashReports", "-UserDir=/qa/profile/",
            "-NightProfile=qa_first", "-vulkan", "-ResX=1600", "-ResY=900"]
    with open("player.log", "wb") as stream:
        game = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=stream, stderr=stream)
        try:
            summary = play(game, mode, limit)
        finally:
            if game.poll() is None:
                game.terminate()
                try:
                    game.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    game.kill()
                    game.wait()
    # Keep screenshots out of the performance comparison.
    if mode in ("focus", "idle"):
        Path(mode + ".json").write_text(summary)
    else:
        Path(("photos" if mode == "photos" else baseline) + ".txt").write_text(summary)
    print(summary, end="")


if __name__ == "__main__":
    main(*sys.argv[1:])
