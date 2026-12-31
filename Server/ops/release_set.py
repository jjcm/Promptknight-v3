"""Prepare and publish multiplayer-compatible Mac, Windows and Linux releases together.

Stage the three tested archives with publish.py first. Only publish changes the
public versions. A check never uploads, signs, or changes a release.
"""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess

import direct
import publish


def verify_index(index):
    step = index["release"]
    args = ["go", "run", "./cmd/pkdelta", "-verify", "-platform", step["platform"],
            "-from", step["from"], "-to", step["to"]]
    if step["notarized"]:
        args.append("-notarized")
    subprocess.run(args, input=json.dumps(index).encode(), cwd=publish.ROOT / "Server", check=True)


def archives(platform, base, version):
    # Both versions are explicit so a concurrent cook cannot retarget a release.
    _, previous = direct.archive(platform, base)
    path, item = direct.archive(platform, version)
    publish.check_publisher(path, platform, version)
    publish.check(item.get("notarized", False) is (platform == "mac"),
                  f"Expected a notarized Mac archive and standard desktop archives for {version}")
    return previous, path, item


def prepare(platform, base, version):
    previous, path, item = archives(platform, base, version)
    patch, index = publish.make_delta(path, item, platform, previous)
    step = index["release"]
    publish.upload(path, item, platform)
    publish.upload(patch, step, platform, delta=True)
    publish.atomic(publish.OUTPUT / f"verified-{version}-{platform}.json", [item, step])
    print(f"Prepared {platform} {version} privately. The {base} update is {step['bytes']} bytes.")


def inspect_set(base, version):
    result = {}
    for platform in publish.SUFFIX:
        previous, path, item = archives(platform, base, version)
        patch = publish.OUTPUT / f"PromptKnight-{platform}-{base}-to-{version}.pkd"
        index = json.loads(Path(str(patch) + ".json").read_bytes())
        step = index["release"]
        receipt = publish.OUTPUT / f"verified-{version}-{platform}.json"
        publish.check(json.loads(receipt.read_bytes()) == [item, step],
                      f"Private upload did not match {platform} artifacts")
        publish.check((step["platform"], step["from"], step["to"]) == (platform, base, version)
                      and step["notarized"] is (platform == "mac")
                      and patch.stat().st_size == step["bytes"] < item["bytes"]
                      and publish.digest(patch) == step["sha256"], f"Unexpected {platform} update")
        verify_index(index)
        result[platform] = (previous, item, index, path, patch)
    return result


def versions(plan):
    with publish.requests.get(publish.ORIGIN + "/v1/release", timeout=30, allow_redirects=False) as r:
        r.raise_for_status()
        live = r.json()
    current = set()
    for platform, (previous, item, *_) in plan.items():
        publish.check(live.get(platform) in (previous, item),
                      f"The live {platform} version or checksum changed")
        if live[platform] == item:
            current.add(platform)
    print("Live versions", {k: live[k]["version"] for k in plan}, flush=True)
    return current


def activate(plan):
    # One remote process owns all pointer changes. No archive or store
    # credential crosses SSH. The receiving process checks the base again.
    script = Path(__file__).with_name("activate_set.py").read_text()
    packet = {platform: entry[:3] for platform, entry in plan.items()}
    publish.run("sudo -nu promptknight /usr/bin/python3 -I -c " + shlex.quote(script),
                input=json.dumps(packet).encode())


def main(action, base, version, platform=None):
    publish.check(publish.version_tuple(version) > publish.version_tuple(base), "Release must advance")
    if action == "prepare":
        for target in ([platform] if platform else publish.SUFFIX):
            prepare(target, base, version)
        return
    publish.check(platform is None and action in ("check", "publish", "verify"),
                  "Only private preparation can select a platform")
    plan = inspect_set(base, version)
    current = versions(plan)
    if action == "check":
        return
    if action == "publish" and current != plan.keys():
        # Confirm every byte still exists at the private origin before the
        # single cutover. Existing objects are read back without reupload.
        for target, (_, item, index, path, patch) in plan.items():
            publish.upload(path, item, target)
            publish.upload(patch, index["release"], target, delta=True)
        activate(plan)
        current = versions(plan)
    publish.check(current == plan.keys(), "Not all public downloads match the target version")
    for target, (_, item, index, path, _) in plan.items():
        publish.check_delta(index)
        publish.public(path, item, target)


if __name__ == "__main__":
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "check", "publish", "verify"))
    parser.add_argument("base", help="Previous public version")
    parser.add_argument("version", help="Tested target version")
    parser.add_argument("--platform", choices=tuple(publish.SUFFIX), help="Prepare one platform privately")
    args = parser.parse_args()
    main(args.action, args.base, args.version, args.platform)
