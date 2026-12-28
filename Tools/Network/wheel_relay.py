"""Run the Development driving relay on loopback with two rendered Mac clients.

Uses the built-in Sol test skin. No crew account, personal locker or QA skins.
Each case is three bits in prediction, flush, brake refresh order.
"""
import argparse
import json
import re
import subprocess
import tempfile
import time
from pathlib import Path

from driving import measure, read

SWITCHES = ["WheelPrediction", "WheelFlush", "BrakeRefresh"]


def launch(args, folder, role, flags):
    home = folder / role
    home.mkdir()
    tag = "wheel" + role
    level = "/Engine/Maps/Entry?listen" if role == "host" else f"127.0.0.1:{args.port}"
    commands = [f"t.MaxFPS {args.fps}"]
    if role == "guest" and flags != "000":
        commands += [f"Night.{name} {bit}" for name, bit in zip(SWITCHES, flags)]
    command = [
        str(args.app.resolve() / "Contents/MacOS/PromptsNight"), level,
        "-game", "-RenderOffscreen", "-NoFocus", "-NoSound", "-unattended", "-unattendedscript",
        "-windowed", "-ResX=1280", "-ResY=720", "-NoScreenMessages", "-stdout", "-NoSplash",
        "-NoCrashReports", "-NightSandbox", "-NightSkin=sol", "-MULTIHOME=127.0.0.1",
        f"-port={args.port}", "-NightCrew=2", f"-NightExercise={role}", f"-NightCache={tag}",
        f"-NightOut={tag}", "-ExecCmds=" + ",".join(commands), f"-UserDir={home}/",
        f"-abslog={home}/ue.log", "-NightDriveTrace", "-NightRelay", "-NightSeed=36",
        "-NightTempo=7", "-NightLimit=140", "-PktLag=55", "-PktLagVariance=15", "-PktLoss=2",
    ]
    with (home / "game.log").open("xb") as log:
        return subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)


def score(folder, flags, logs):
    if flags != "000":
        engine = (folder / "guest/ue.log").read_text(errors="replace")
        for name, bit in zip(SWITCHES, flags):
            if f'Night.{name} = "{bit}"' not in engine:
                raise RuntimeError(f"Missing confirmation for Night.{name} {bit} in {folder}")
    if "Night steering replay ticket" in logs["host"]:
        raise RuntimeError(f"Host unexpectedly predicted in {folder}")
    owners = [re.findall(r"Relay owner PASS lane (\d+)", log) for log in logs.values()]
    authority = re.findall(r"Relay authority PASS lane (\d+)", logs["host"])
    if sorted(owners) != [["0"], ["1"]] or sorted(authority) != ["0", "1"]:
        raise RuntimeError(f"Incomplete driving relay in {folder}")
    plans = re.findall(r"Night steering replay ticket \d+ age -?\d+ generated ([01])", logs["guest"])
    if (flags[0] == "1" and "1" not in plans) or (flags[0] == "0" and plans):
        raise RuntimeError(f"Unexpected predictor selection in {folder}")
    stats = measure(read(folder / "guest/game.log"))
    if stats["trips"] != 2 or not stats["steering_frames"] or stats["reverse_kmh"] >= 0:
        raise RuntimeError(f"Missing driving samples in {folder}")
    return dict(flags=flags, generated=plans.count("1"), fallbacks=plans.count("0"), **stats)


def run(args, folder, flags):
    peers = {}
    print(f"Starting {flags} in {folder}", flush=True)
    try:
        peers["host"] = launch(args, folder, "host", flags)
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            logs = {}
            for role, process in peers.items():
                log = (folder / role / "game.log").read_text(errors="replace")
                if process.poll() is not None or re.search("Fatal error:|Ensure condition failed:|Guest exercise left", log):
                    raise RuntimeError(f"{role} failed, see {folder / role / 'game.log'}")
                logs[role] = log
            if len(peers) == 1 and "Night exercise host " in logs["host"]:
                peers["guest"] = launch(args, folder, "guest", flags)
            if (len(logs) == 2 and all("Relay owner " in log for log in logs.values())
                    and logs["host"].count("Relay authority ") >= 2):
                break
            time.sleep(.25)
        else:
            raise TimeoutError(f"Relay timed out in {folder}")
        # End after the two driving trips. Match results and skin settlement
        # are outside this exercise.
        result = score(folder, flags, logs)
        print(json.dumps(result), flush=True)
        (folder / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    finally:
        for peer in peers.values():
            if peer.poll() is None:
                peer.terminate()
        for peer in peers.values():
            try:
                peer.wait(timeout=10)
            except subprocess.TimeoutExpired:
                peer.kill()
                peer.wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path, help="Mac Development app bundle")
    parser.add_argument("cases", nargs="+", choices=[f"{i:03b}" for i in range(8)])
    parser.add_argument("--port", type=int, default=18382)
    parser.add_argument("--fps", type=int, default=120)
    args = parser.parse_args()
    saved = Path(__file__).resolve().parents[2] / "Saved/Tests"
    saved.mkdir(parents=True, exist_ok=True)
    for case in args.cases:
        run(args, Path(tempfile.mkdtemp(prefix=f"Wheels-{case}-", dir=saved)), case)
