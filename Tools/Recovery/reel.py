"""Compose the Motion Lab's eight actual 30 Hz gameplay takes in two panels.

With --app /path/to/PromptsNight, the positional directory is a new
isolated user directory. Otherwise it is an existing 920 x 456 plate
folder with cues.txt. Run from the project root. Titles and timing are
the only overlays. Unreal renders every pose.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import sys

from playwright.sync_api import sync_playwright


CAST = [
    ("Sol", "Knight"), ("Sumi", "Octopus"), ("Dash", "Corgi"),
    ("Star Jumper", "Spider"), ("Pixel Jet", "Hover"), ("Viper Ring", "Cobra"),
    ("Kite", "Manta ray"), ("Glimmer Courier", "Beetle"),
]
HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent


def film(user, exe):
    """Record the packaged Development game with its own private save path."""
    if not exe.is_file() or Path.cwd() != ROOT:
        raise ValueError("Run from the project root with the path to a Development executable")
    sys.path.insert(0, str(ROOT / "Tools"))
    from plates import series
    user = user.resolve()
    user.mkdir(mode=0o700)
    folder = user / "Saved/Plates/rescuereel"
    folder.mkdir(parents=True)
    if series(json.loads((HERE / "reel.json").read_text()), folder, 30, False) != 2640:
        raise ValueError("Unexpected number of frames")
    flags = ("-RenderOffscreen -DefaultViewportMouseCaptureMode=NoCapture -NoFocus -NoSound "
             "-unattended -unattendedscript -windowed -ResX=920 -ResY=456 -NoScreenMessages "
             "-stdout -NoSplash -NoCrashReports -installed -NightSandbox -NightFilm "
             "-NightExercise=cinema -NightOut=rescuereel -NightCache=rescuereel -NightHz=30 "
             "-NightLimit=800 -NoVSync -ini:GameUserSettings:[ScalabilityGroups]:sg.ResolutionQuality=100 "
             "-NightQuality=0")
    with (user / "film.log").open("wb") as log:
        subprocess.run([str(exe.resolve()), *flags.split(), f"-UserDir={user}/"],
                       stdout=log, stderr=subprocess.STDOUT, check=True, timeout=1800)
    return folder


def verify(path):
    sheet = json.loads((HERE / "reel.json").read_text())
    shots = []
    for r in (path / 'cues.txt').read_text().splitlines():
        values = r.split()
        if int(values[8]) < 0:
            continue
        i = len(shots)
        if (values[0] != sheet[i // 330]["actor"] or values[1:3] != ["rescue", "clean"]
                or int(values[8]) != i or abs(float(values[3]) - (i % 330) / 30.) > .00001):
            raise ValueError("The selected takes do not match the rehearsal")
        file = path / f"{i:06d}.png"
        with file.open("rb") as f:
            png = f.read(24)
            if png[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", png[16:]) != (920, 456):
                raise ValueError(f"Unexpected film dimensions at frame {i}")
        shots.append(file)
    if len(shots) != 2640:
        raise ValueError("Missing game frames")


def graphics(folder):
    with sync_playwright() as ctx:
        browser = ctx.chromium.launch(channel='chrome', args=['--disable-background-networking', '--mute-audio'])
        p = browser.new_page(offline=True, viewport={'width': 1920, 'height': 1080})
        errors = []
        p.on('pageerror', lambda ex: errors.append(str(ex)))
        p.goto((HERE / 'reel.html').as_uri())
        for part in range(2):
            for stage in range(5):
                p.evaluate("data=>shot(data)", [CAST[4*part:4*part+4], part, stage])
                p.evaluate("document.fonts.ready")
                if errors or not p.evaluate("document.querySelector('img').naturalHeight"):
                    raise ValueError("Title assets did not load")
                p.screenshot(path=folder / f"captions{part}-{stage}.png", omit_background=True)
        browser.close()


def encode(folder, part):
    base = ['ffmpeg', '-y', '-v', 'error', '-filter_complex_threads', '2']
    for i in range(part*4, part*4+4):
        base.extend(['-threads', '1', '-framerate', '30', '-start_number', str(330*i),
                     '-t', '11', '-i', str(folder/'%06d.png')])
    # Time boundaries are exact 30 Hz frame indices from NightTravelLab.
    base.extend(['-framerate', '30', '-i', str(folder/f'captions{part}-%d.png')])
    start = [0, 30, 90, 138, 288]
    change = str(start[-1])
    for i in reversed(range(4)):
        change = f'if(eq(N,{i}),{start[i]},{change})'
    filters = ("[0:v][1:v][2:v][3:v]xstack=inputs=4:layout=0_0|940_0|0_472|940_472:fill=black,"
               "pad=1920:1080:30:102:color=0x0a162c,format=rgb24[game];"
               f"[4:v]setpts='{change}',format=rgba[ui];"
               "[game][ui]overlay=format=rgb,scale=out_color_matrix=bt709,format=yuv420p[scene];"
               "color=c=0x72e7ff:s=1920x6:r=30:d=11[progress];"
               "[scene][progress]overlay=format=yuv420:x='min(0,1920*(t-11)/11)':y=1074")
    base.extend(['-filter_complex', filters, '-frames:v', '330', '-an', '-threads', '6',
                 '-c:v', 'libx264', '-preset', 'medium', '-crf', '15', '-colorspace', 'bt709',
                 '-color_primaries', 'bt709', '-color_trc', 'bt709', str(folder/f'group{part}.mp4')])
    subprocess.run(base, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--app', type=Path, help="Capture a new take with the Development executable")
    parser.add_argument('--out', type=Path, default=ROOT / "Proof/DownAndRevive.mp4")
    args = parser.parse_args()
    folder = film(args.folder, args.app) if args.app else args.folder
    verify(folder)
    graphics(folder)
    for part in range(2):
        encode(folder, part)
    playlist = folder/'groups.txt'
    playlist.write_text("file 'group0.mp4'\nfile 'group1.mp4'\n")
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "concat", "-i", str(playlist),
                    "-c", "copy", "-movflags", "+faststart", str(args.out)], check=True)
    result = subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "v",
        "-count_frames", "-show_entries", "stream=nb_read_frames,width,height,avg_frame_rate,duration",
        "-of", "json", str(args.out)])
    stream, = json.loads(result)["streams"]
    if ((stream["width"], stream["height"], stream["avg_frame_rate"]) != (1920, 1080, "30/1")
            or int(stream["nb_read_frames"]) != 660 or abs(float(stream["duration"]) - 22) > .001):
        raise ValueError("Incomplete edit")
    print(args.out, "660 frames")


if __name__ == "__main__":
    main()
