"""Server half of release_set.py. Runs as the game service account over SSH."""
import fcntl
import json
import os
from pathlib import Path
import re
import sys
import tempfile


def require(condition, message):
    if not condition:
        raise ValueError(message)


def manifest(path):
    require(not path.is_symlink(), "Unexpected release symlink")
    return json.loads(path.read_bytes()) if path.exists() else None


def validate(root, plan):
    require(set(plan) == {"mac", "linux", "windows"}, "Need all three platforms")
    patches, changes = [], []
    versions = set()
    for platform, (old, new, index) in plan.items():
        target = root / ("release.json" if platform == "mac" else f"release-{platform}.json")
        current = manifest(target)
        require(current in (old, new), f"Stale {platform} base")
        for item in (old, new):
            require(re.fullmatch(r"[0-9]{1,7}\.[0-9]{1,7}\.[0-9]{1,7}", item["version"])
                    and re.fullmatch("[0-9a-f]{64}", item["sha256"])
                    and type(item["bytes"]) is int and item["bytes"] > 0, "Invalid archive")
        keys = {"version", "bytes", "sha256"}
        if platform == "mac":
            keys.add("notarized")
        require(set(new) == keys and new.get("notarized", False) is (platform == "mac"),
                "Invalid target signing status")
        base, goal = old["version"], new["version"]
        require(tuple(map(int, base.split("."))) < tuple(map(int, goal.split("."))), "Release must advance")
        # Each base must match its live pointer and signed step. Targets must agree.
        versions.add(goal)
        step = index["release"]
        require(set(index) == {"signature", "release"} and re.fullmatch("[A-Za-z0-9+/]{86}==", index["signature"])
                and step["format"] == "PromptKnight/delta-1" and step["platform"] == platform
                and step["from"] == base and step["to"] == goal
                and all(re.fullmatch("[0-9a-f]{64}", step[k]) for k in ("base", "target", "sha256"))
                and step["notarized"] is (platform == "mac")
                and 0 < step["bytes"] < new["bytes"] and 0 < step["installed"] <= 12 << 30,
                f"Invalid {platform} update")
        patch = root / f"delta-{platform}-{base}.json"
        existing = manifest(patch)
        require(existing in (None, index), f"Conflicting {platform} update")
        if existing is None:
            patches.append((patch, index))
        if current != new:
            changes.append((target, new))
    require(len(versions) == 1, "Different target versions across platforms")
    return patches, changes


def activate(root, plan):
    fd = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        patches, changes = validate(root, plan)
        # The existing server has three release files. Prepare every file
        # beside its destination before replacing any public version.
        with tempfile.TemporaryDirectory(dir=root) as folder:
            scratch = Path(folder)
            for dest, value in patches + changes:
                with (scratch / dest.name).open("xb") as f:
                    f.write(json.dumps(value).encode())
                    f.flush()
                    os.fsync(f.fileno())
            for dest, _ in changes:
                os.link(dest, scratch / (dest.name + ".old"))
            # A step can never be served ahead of its release. Keep exact
            # signed steps on retry so an in-progress download can resume.
            for dest, _ in patches:
                os.link(scratch / dest.name, dest)
            os.fsync(fd)
            switched = []
            try:
                for dest, _ in changes:
                    os.replace(scratch / dest.name, dest)
                    switched.append(dest)
                os.fsync(fd)
            except BaseException:
                for dest in reversed(switched):
                    os.replace(scratch / (dest.name + ".old"), dest)
                os.fsync(fd)
                raise
    finally:
        os.close(fd)


if __name__ == "__main__":
    os.umask(0o077)
    activate(Path("/var/lib/promptknight"), json.load(sys.stdin))
