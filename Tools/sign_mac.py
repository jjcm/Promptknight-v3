"""Sign the Mac Shipping app for direct download. Run doctor or rehearse offline.

The output lives beside the local playtest build. Only the submit command
contacts Apple's notary service with a new ZIP. Never supply passwords here.
"""
import argparse, json, os, plistlib, re, shutil, subprocess, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Builds/PromptKnight.app"
CANDIDATE = ROOT / "Saved/Tests/Candidates/PromptKnight.app"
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


def available(keychain=None):
    args = [str(keychain)] if keychain else []
    return output("security", "find-identity", "-v", "-p", "codesigning", *args)


def identities(team=None, table=None, *, keychain=None):
    if table is None:
        table = available(keychain)
    matches = re.findall(r'^\s*\d+\)\s+([A-Fa-f0-9]{40})\s+"Developer ID Application: .* \(([A-Z0-9]{10})\)"', table, re.M)
    return [pair for pair in matches if not team or pair[1] == team]


def diagnose(table, team=None):
    # Report certificate purposes without putting account names, serials or
    # team identifiers in a public build log.
    kinds = re.findall(r'^\s*\d+\)\s+[A-Fa-f0-9]{40}\s+"([^":]+):', table, re.M)
    print("Apple Development for local testing:", kinds.count("Apple Development"))
    print("Apple Distribution for App Store Connect:", kinds.count("Apple Distribution"))
    usable = identities(team, table)
    print("Valid Developer ID Application identities for direct download:", len(usable))
    if not usable:
        print("In Xcode → Settings → Accounts, select your developer team.")
        print("The Account Holder can use Manage Certificates → + → Developer ID Application.")
    elif len(usable) > 1:
        print("Use --team to select a single signing identity.")
    else:
        print("Use probe to sign and verify a disposable copy before notarization.")
    return len(usable) == 1


def keychain_status(path):
    """Read the lock bit of a specified file. No credentials, unlock or search list changes."""
    import ctypes as c
    try:
        security = c.CDLL("/System/Library/Frameworks/Security.framework/Security")
        cf = c.CDLL("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation")
        ref = c.c_void_p()
        bits = c.c_uint32()
        if security.SecKeychainOpen(os.fsencode(path), c.byref(ref)) != 0 or not ref.value:
            return "unknown"
        try:
            if security.SecKeychainGetStatus(ref, c.byref(bits)) == 0:
                return "unlocked" if bits.value & 1 else "locked"
        finally:
            cf.CFRelease(ref)
    except (OSError, AttributeError):
        pass
    return "unknown"


def signing_ready(table, team, keychain):
    # A valid public certificate can still be present when macOS has
    # locked its private key. Check the selected file separately.
    if not keychain:
        return diagnose(table, team)
    status = keychain_status(keychain)
    print("Signing keychain:", status)
    if status == "locked":
        print("Unlock the Mac, then unlock the selected signing keychain in Keychain Access.")
        print("Enter its local password in the macOS dialog. Leave your Apple account credentials unchanged.")
        return False
    return diagnose(table, team)


def profile_status(profile):
    # Authenticate with a read-only call. Never send a ZIP or print the
    # team's submission history, Apple Account or a keychain error payload.
    try:
        result = subprocess.run(["xcrun", "notarytool", "history", "--keychain-profile", profile,
                                 "--output-format", "json", "--no-progress"],
                                stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                                timeout=30, text=True)
    except subprocess.TimeoutExpired:
        return "timed out"
    if result.returncode == 0:
        return "authenticated"
    if "no keychain password item found" in result.stderr.lower():
        return "missing from Keychain"
    return "could not authenticate with Apple"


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


def sign_copy(app, cert=None, *, keychain=None, source=SOURCE):
    run("codesign", "--verify", "--deep", "--strict", source)
    run("ditto", source, app)
    libs = list(libraries(app))
    require(libs, "Expected Unreal runtime libraries")
    print("Embedded libraries:", len(libs), flush=True)
    flags = ["--sign", cert[0], "--timestamp"] if cert else ["--sign", "-", "--timestamp=none"]
    if keychain and cert:
        # Restrict private-key lookup to the chosen file. The App Store
        # account and notarytool profile stay in their normal locations.
        flags += ["--keychain", str(keychain)]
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
    p.add_argument("action", choices=["doctor","rehearse","probe","submit","resume","verify"])
    p.add_argument("--candidate", action="store_true", help="Sign the isolated Shipping candidate, preserving the installed build")
    p.add_argument("--keychain", type=Path, help="Restrict code signing to a particular keychain file")
    p.add_argument("--team", help="Apple team ID if more than one team is installed")
    p.add_argument("--profile", default="PromptKnight", help="notarytool Keychain profile name")
    p.add_argument("--check-profile", action="store_true", help="With doctor, check Apple access without submitting")
    a = p.parse_args()
    if a.candidate and a.action in ("verify", "resume"):
        p.error("verify and resume operate on the signed build")
    source = CANDIDATE if a.candidate else SOURCE
    if a.check_profile and a.action != "doctor":
        p.error("--check-profile is for doctor")
    if a.keychain:
        a.keychain = a.keychain.expanduser().resolve(strict=True)
        if not a.keychain.is_file():
            p.error("--keychain needs a keychain file")
    os.umask(0o077)
    if a.action == "doctor":
        for tool in ("notarytool","stapler"):
            print(output("xcrun","--find",tool).strip())
        table = available(a.keychain)
        found = signing_ready(table, a.team, a.keychain)
        if source.is_dir():
            print("Embedded Mach-O files apart from the game:", len(list(libraries(source))))
        if a.check_profile:
            status = profile_status(a.profile)
            print("Notarization profile:", status)
            if not found or status != "authenticated":
                raise SystemExit(1)
        return
    if a.action == "verify":
        verify(SIGNED, ticket=True, team=a.team)
        return
    if a.action in ("rehearse", "probe"):
        cert = None
        if a.action == "probe":
            matches = identities(a.team, keychain=a.keychain)
            require(len(matches) == 1, "Select one installed Developer ID Application identity with --team")
            cert = matches[0]
        with tempfile.TemporaryDirectory(dir=ROOT/"Builds") as folder:
            sign_copy(Path(folder)/source.name, cert, keychain=a.keychain, source=source)
        if cert:
            print("Developer ID and timestamp verified on a disposable copy. No app submitted.")
        return
    parent = SIGNED.parent
    job = parent/"submission.json"
    if a.action == "submit":
        matches = identities(a.team, keychain=a.keychain)
        require(len(matches) == 1, "Select one installed Developer ID Application identity with --team")
        require(not SIGNED.exists() and not job.exists(), "A signed build already exists. Resume it or move its directory before submitting another build.")
        parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=parent) as folder:
            copy = Path(folder)/source.name
            sign_copy(copy, matches[0], keychain=a.keychain, source=source)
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
