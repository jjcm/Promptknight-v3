"""Sign the Mac Shipping app for direct download. Run doctor or rehearse offline.

The output lives beside the local playtest build. Only the submit command
contacts Apple's notary service with a new ZIP. Never supply passwords here.
"""
import argparse, json, os, plistlib, re, shutil, subprocess, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Builds/PromptKnight.app"
SIGNED = ROOT / "Builds/DeveloperID/PromptKnight.app"
MACH = {bytes.fromhex(v) for v in (
    "feedface","cefaedfe","feedfacf","cffaedfe","cafebabe","bebafeca","cafebabf","bfbafeca")}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def run(*command):
    subprocess.run(command, check=True)


def output(*command):
    return subprocess.check_output(command, stderr=subprocess.STDOUT, text=True)


def identities(team=None, table=None):
    if table is None:
        table = output("security", "find-identity", "-v", "-p", "codesigning")
    matches = re.findall(r'^\s*\d+\)\s+([A-Fa-f0-9]{40})\s+"Developer ID Application: .* \(([A-Z0-9]{10})\)"', table, re.M)
    return [pair for pair in matches if not team or pair[1] == team]


def main_binary(app):
    info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
    name = info["CFBundleExecutable"]
    require(info["CFBundleName"] == "PromptKnight" and name == "PromptsNight-Mac-Shipping",
            "Run bash Tools/archive.sh Shipping first")
    return app / "Contents/MacOS" / name


def libraries(app):
    # This cook uses loose dylibs in Contents/UE. Stop for review if Unreal
    # starts adding XPC helpers, frameworks or other executable bundles.
    main = main_binary(app)
    for path in sorted(app.rglob("*")):
        if path.is_symlink():
            require(path.resolve(strict=True).is_relative_to(app.resolve()), "Link points outside app")
            continue
        if path.is_dir():
            require(path.suffix.lower() not in {".app",".appex",".framework",".xpc",".bundle"},
                    f"Handle new nested code before signing: {path.name}")
            continue
        require(path.is_file(), "Unexpected device or pipe in app")
        lower = path.name.lower()
        require(not lower.startswith(".env") and lower not in {"client.py","id_rsa",".git","cloud.env"}
                and path.suffix.lower() not in {".key",".pem",".p8",".p12",".session",".sqlite",".log"}
                and not ({"Saved",".git","Source","Server","Forge"} & set(path.relative_to(app).parts)),
                f"Unexpected file in app: {path.name}")
        if path == main:
            continue
        with path.open("rb") as stream:
            if stream.read(4) not in MACH:
                continue
        require(path.suffix == ".dylib" or path == app/"Contents/Helpers/PromptKnightUpdate",
                f"Unreviewed executable: {path.name}")
        yield path


def check_permissions(app):
    result = subprocess.run(["codesign", "-d", "--entitlements", "-", "--xml", app],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
    entitlements = plistlib.loads(result.stdout) if result.stdout else {}
    require(not entitlements.get("com.apple.security.get-task-allow"), "Debugger access is enabled")
    require(not entitlements.get("com.apple.security.cs.disable-library-validation"),
            "Library validation is disabled")


def verify(app, *, ticket=False, team=None):
    run("codesign", "--verify", "--deep", "--strict", app)
    check_permissions(app)
    for code in [app, *libraries(app)]:
        desc = output("codesign", "--display", "--verbose=4", code)
        match = re.search(r"^TeamIdentifier=([A-Z0-9]{10})$", desc, re.M)
        require("Authority=Developer ID Application:" in desc and match and
                "Timestamp=" in desc and re.search(r"flags=.*\bruntime\b", desc),
                f"Missing Developer ID, timestamp or runtime on {code.name}")
        team = team or match[1]
        require(match[1] == team, "Mixed signing teams")
        if code != app:
            run("codesign", "--verify", "--strict", code)
    if ticket:
        run("xcrun", "stapler", "validate", app)
        run("spctl", "--assess", "--type", "execute", "--verbose", app)
        if shutil.which("syspolicy_check"):
            run("syspolicy_check", "distribution", app)


def sign_copy(app, cert=None):
    run("codesign", "--verify", "--deep", "--strict", SOURCE)
    run("ditto", SOURCE, app)
    libs = list(libraries(app))
    require(libs, "Expected Unreal runtime libraries")
    print("Embedded libraries:", len(libs), flush=True)
    flags = ["--sign", cert[0], "--timestamp"] if cert else ["--sign", "-", "--timestamp=none"]
    # No --deep signing, entitlement inheritance or validation exceptions.
    for target in [*libs, app]:
        run("codesign", "--force", "--options", "runtime", *flags, target)
    if cert:
        verify(app, team=cert[1])
    else:
        run("codesign", "--verify", "--deep", "--strict", app)
        check_permissions(app)
        for target in [*libs, app]:
            require("runtime" in output("codesign", "--display", "--verbose=4", target), "Missing runtime flag")
        print("Local signing rehearsal passed. No certificate used or upload performed.")


def notary(action, subject, profile):
    out = subprocess.check_output(["xcrun","notarytool",action,subject,"--keychain-profile",profile,
                                   "--no-progress","--output-format","json"], text=True)
    return json.loads(out)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("action", choices=["doctor","rehearse","submit","resume","verify"])
    p.add_argument("--team", help="Apple team ID if more than one team is installed")
    p.add_argument("--profile", default="PromptKnight", help="notarytool Keychain profile name")
    a = p.parse_args()
    os.umask(0o077)
    if a.action == "doctor":
        for tool in ("notarytool","stapler"):
            print(output("xcrun","--find",tool).strip())
        table = output("security", "find-identity", "-v", "-p", "codesigning")
        local = re.findall(r'^\s*\d+\)\s+[A-Fa-f0-9]{40}\s+"Apple Development:', table, re.M)
        usable = identities(a.team, table)
        print("Apple Development identities for local testing:", len(local))
        print("Valid Developer ID Application identities for direct download:", len(usable))
        if not usable:
            print("Select your Apple Developer Program team in Xcode and open Manage Certificates.")
            print("The Account Holder can add a Developer ID Application certificate using +.")
        elif len(usable) > 1:
            print("Use --team to select a single signing identity.")
        else:
            print("The distribution identity is available. Notarization needs a separate notarytool profile.")
        if SOURCE.is_dir():
            print("Embedded Mach-O libraries:", len(list(libraries(SOURCE))))
        return
    if a.action == "verify":
        verify(SIGNED, ticket=True, team=a.team)
        return
    if a.action == "rehearse":
        with tempfile.TemporaryDirectory(dir=ROOT/"Builds") as folder:
            sign_copy(Path(folder)/SOURCE.name)
        return
    parent = SIGNED.parent
    job = parent/"submission.json"
    if a.action == "submit":
        matches = identities(a.team)
        require(len(matches) == 1, "Select one installed Developer ID Application identity with --team")
        require(not SIGNED.exists() and not job.exists(), "A signed build already exists. Resume it or move its directory before submitting another build.")
        parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=parent) as folder:
            copy = Path(folder)/SOURCE.name
            sign_copy(copy, matches[0])
            zipped = Path(folder)/"PromptKnight.zip"
            run("ditto", "-c", "-k", "--keepParent", copy, zipped)
            submission = notary("submit", zipped, a.profile)
            require(re.fullmatch(r"[0-9a-fA-F-]{36}", submission["id"]), "Invalid submission receipt")
            job.write_text(json.dumps({"id":submission["id"]}))
            copy.rename(SIGNED)
    else:
        verify(SIGNED, team=a.team)
    request = json.loads(job.read_text())["id"]
    require(re.fullmatch(r"[0-9a-fA-F-]{36}", request), "Invalid submission ID")
    print("Waiting for Apple. Use resume if interrupted.", flush=True)
    result = notary("wait", request, a.profile)
    if result["status"] != "Accepted":
        run("xcrun","notarytool","log",request,"--keychain-profile",a.profile,parent/"log.json")
        raise RuntimeError("Apple did not accept this build. See Builds/DeveloperID/log.json")
    run("xcrun", "stapler", "staple", SIGNED)
    verify(SIGNED, ticket=True, team=a.team)
    print("Ready to test", SIGNED)


if __name__ == "__main__":
    main()
