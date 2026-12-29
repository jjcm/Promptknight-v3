"""Export the island's ordered collision table from a cooked Windows client.

Run on the Linux builder. The offline Wine container gets read-only access
to the staged Windows build. Only the QA table leaves the container.
"""
import argparse
from pathlib import Path
import subprocess

COLLECT = r"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
exe = "C:/stage/PromptsNight/Binaries/Win64/PromptsNight.exe"
args = ["xvfb-run", "-a", "wine", exe,
        "-NullRHI", "-installed", "-NoSound", "-NoFocus", "-NoSplash",
        "-NoScreenMessages", "-NoCrashReports", "-unattended", "-unattendedscript",
        "-NoTraceServer", "-NoCore", "-NoMessaging", "-corelimit=6", "-stdout",
        "-FullStdOutLogOutput", "-MULTIHOME=127.0.0.1", "-UserDir=C:/qa/",
        "-ini:Engine:[/Script/Engine.UserInterfaceSettings]:HardwareCursors=()",
        "-NightSandbox", "-NightCheck", "-NightLandscape", "-NightOut=layout"]
# A Wine helper can outlive the game and keep a pipe open. Wait on the
# game process, then inspect its private transcript without waiting for EOF.
with tempfile.TemporaryFile() as transcript:
    p = subprocess.run(args, stdout=transcript, stderr=subprocess.STDOUT, timeout=230)
    transcript.seek(0)
    log = transcript.read()
for line in log.splitlines():
    if any(word in line for word in (b"Landscape layout digest", b"Night check", b"Error:", b"Trails. 6 gates")):
        print(line[:200].decode("utf8", errors="replace"), file=sys.stderr)
if p.returncode or b"Night check completed OK" not in log:
    print(log[-650:].decode("utf8", errors="replace"), file=sys.stderr)
    raise SystemExit(1)
file = Path(os.environ["WINEPREFIX"]) / "drive_c/qa/Saved/layout-solids.csv"
sys.stdout.buffer.write(file.read_bytes())
"""


def measure(stage):
    stage = stage.resolve()
    if (not stage.as_posix().endswith("/Saved/Development/Windows") or "," in str(stage)
            or not (stage / "PromptsNight/Binaries/Win64/PromptsNight.exe").is_file()):
        raise ValueError("Use a staged Windows Development build")
    drive = "/home/nonroot/.local/share/wineprefixes/prefix/drive_c"
    result = subprocess.check_output([
        "sudo", "-n", "docker", "run", "--rm", "--init", "--network=none",
        "--cap-drop=ALL", "--security-opt=no-new-privileges", "--memory=10g",
        "--cpus=6", "--shm-size=400m", "--log-driver=none",
        "--mount", f"type=bind,source={stage},target={drive}/stage,readonly",
        "-e", "WINEDEBUG=-all", "promptknight/ue-autosdk:5.9-72777b0",
        "timeout", "270", "python3", "-I", "-B", "-c", COLLECT])
    if not result.startswith(b"kind,index,panel,"):
        raise ValueError("Missing collision table")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    report = measure(args.stage)
    with args.output.open("xb") as f:
        f.write(report)
