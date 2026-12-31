"""Sign PromptKnight's three Windows programs, or independently verify a release ZIP.

The build host never sees an Azure credential. The signing machine uses a short-lived
delegated token and a private staging directory. See Docs/Windows.md for setup.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import ssl
import struct
import subprocess
import tempfile
import zipfile

LAUNCHER = "PromptKnight.exe"
BOOT = "PromptsNight.exe"
GAME = "PromptsNight-Win64-Shipping.exe"
PROGRAMS = {
    LAUNCHER: "PromptKnight/" + LAUNCHER,
    BOOT: "PromptKnight/Game/" + BOOT,
    GAME: "PromptKnight/Game/PromptsNight/Binaries/Win64/" + GAME,
}
REDISTS = {"PromptKnight/Game/Engine/Extras/Redist/en-us/vc_redist." + arch + ".exe"
           for arch in ("arm64", "x64")}

# Microsoft's Identity Verification Root CA 2020 also anchors the timestamp.
ROOT_SHA = "5367f20c7ade0e2bca790915056d086b720c33c1fa2a2661acf787e3292e1270"
JSIGN_SHA = "61045bff112a523422fc0a8aa90b45c3606666608ad07b180809adc25dea4db1"
SUBJECT = r"CN=Diffui\, Inc.,O=Diffui\, Inc.,L=Portland,ST=Oregon,C=US"

# UE 5.9 CL 61469031 copies a template and updates its icon and launch target
# under Wine. The resources grow by a sector, while the certificate directory
# still points into .reloc. Only recognize this exact generated game stub.
WINE_BOOT_SHA = "6f9e7056a447ca74206850d44e40540493e8edb1e67a95bc9899a864a65065aa"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(path):
    with path.open("rb") as src:
        return hashlib.file_digest(src, "sha256").hexdigest()


def pe_fields(data):
    """Return the checksum field, security directory, and end of mapped file data."""
    require(len(data) >= 64 and data[:2] == b"MZ", "Expected a Windows executable")
    pos = struct.unpack_from("<I", data, 60)[0]
    require(64 <= pos <= len(data) - 24 and data[pos:pos+6] == b"PE\0\0\x64\x86", "Expected Win64")
    count, size = struct.unpack_from("<H12xH", data, pos+6)
    hdr = pos+24
    sections = hdr+size
    require(1 <= count <= 96 and size >= 152 and sections+40*count <= len(data)
            and struct.unpack_from("<H", data, hdr)[0] == 0x20b
            and struct.unpack_from("<I", data, hdr+108)[0] >= 5, "Invalid PE headers")
    end = max(sum(struct.unpack_from("<II", data, sections+40*i+16)) for i in range(count))
    require(sections+count*40 <= end <= len(data), "Invalid PE section range")
    return hdr+64, hdr+144, end


def unsigned_bytes(name, data):
    """Prepare a new, unsigned copy. Never modify a vendor file or an existing signature."""
    require(name in PROGRAMS, "Not a PromptKnight program")
    checksum, directory, end = pe_fields(data)
    offset, size = struct.unpack_from("<II", data, directory)
    if offset == size == 0:
        return data
    require(name == BOOT and hashlib.sha256(data).hexdigest() == WINE_BOOT_SHA
            and end == offset+512 and len(data) == end+size
            and struct.unpack_from("<IHH", data, end) == (size, 0x200, 2),
            "Unexpected certificate directory. Recheck the generated Windows program")
    stage = bytearray(data[:end])
    struct.pack_into("<II", stage, directory, 0, 0)
    struct.pack_into("<I", stage, checksum, 0)
    return bytes(stage)


def check_payload(before, after):
    """Only the PE checksum, security directory, alignment and signature may differ."""
    check, directory, end = pe_fields(before)
    require((check, directory, end) == pe_fields(after), "Changed executable layout")
    start, length = struct.unpack_from("<II", after, directory)
    require(start == (len(before)+7) & ~7 and 8 <= length <= 1024*1024
            and start+length == len(after) and not any(after[len(before):start])
            and struct.unpack_from("<IHH", after, start) == (length, 0x200, 2),
            "Missing or malformed Authenticode certificate")
    old, new = memoryview(before), memoryview(after)
    for a, b in ((0, check), (check+4, directory), (directory+8, len(old))):
        require(old[a:b] == new[a:b], "Signing changed program bytes")


def receipt(text):
    lines = [line.strip() for line in text.splitlines()]
    require(lines and lines[-1] == "Succeeded" and "Number of verified signatures: 1" in lines,
            "Expected one valid Authenticode signature")
    required = {"Signature verification: ok", "Timestamp Server Signature verification: ok",
                "Signature CRL verification: ok", "Timestamp Server Signature CRL verification: ok",
                "Message digest algorithm: SHA256", "Hash Algorithm: sha256",
                "Text description: PromptKnight", "URL description: https://promptknight.fun"}
    require(required.issubset(lines), "Publisher, timestamp or revocation verification incomplete")
    subjects = [line.removeprefix("Subject: ") for line in lines if line.startswith("Subject: ")]
    require(subjects and subjects[0] == SUBJECT, "Unexpected publisher or public address fields")
    times = [line.split(": ", 1)[1] for line in lines if line.startswith("Timestamp time: ")]
    require(len(times) == 1 and "Signature verification time: " + times[0] in lines,
            "Expected a verified RFC 3161 timestamp")
    return {"publisher": "Diffui, Inc.", "timestamp": times[0], "digest": "SHA256"}


def verify(path, tools):
    root = (tools/"microsoft.crt").read_bytes()
    require(hashlib.sha256(root).hexdigest() == ROOT_SHA, "Unexpected Microsoft root certificate")
    with tempfile.TemporaryDirectory() as scratch:
        ca = Path(scratch)/"identity.pem"
        ca.write_text(ssl.DER_cert_to_PEM_cert(root), encoding="ascii")
        command = [tools/"verifier/osslsigncode", "verify", "-CAfile", ca, "-TSA-CAfile", ca, "-in", path]
        run = subprocess.run(command, capture_output=True, timeout=100, text=True)
        require(run.returncode == 0, f"Signature check failed for {path.name}: {run.stderr[-400:]}")
        return dict(receipt(run.stdout), sha256=digest(path))


def sign(files, tools):
    jar = tools/"jsign-7.7.jar"
    require(digest(jar) == JSIGN_SHA, "Unexpected Jsign executable")
    java = os.environ.get("PK_SIGN_JAVA", str(tools/"runtime/Contents/Home/bin/java"))
    token = subprocess.check_output(
        ["az", "account", "get-access-token", "--resource", "https://codesigning.azure.net",
         "--query", "accessToken", "-o", "tsv"], text=True, timeout=40).strip()
    require(len(token) > 100, "Sign in to Azure CLI on the signing host")
    args = [java, "-jar", jar, "sign", "--storetype", "TRUSTEDSIGNING",
            "--keystore", "eus.codesigning.azure.net", "--alias", "promptknight/promptknight-release",
            "--storepass", "env:PK_TOKEN", "--alg", "SHA-256", "--tsmode", "RFC3161",
            "--tsaurl", "http://timestamp.acs.microsoft.com", "--name", "PromptKnight",
            "--url", "https://promptknight.fun", *files]
    # The short-lived token is never put in an argument, shared with the builder or logged.
    with tempfile.TemporaryDirectory() as home:
        result = subprocess.run(args, timeout=300, capture_output=True,
                                env={"HOME": home, "PATH": os.defpath, "PK_TOKEN": token})
        if result.returncode:
            status = re.search(rb"\b(401|403|404|429|5[0-9]{2})\b", result.stderr)
            detail = status[1].decode() if status else "check Azure CLI, profile access and timestamp service"
            raise RuntimeError(f"Azure Artifact Signing failed ({detail})")


def released_launchers(archive):
    """Consider only the two small, stable entry points. Ignore all game code."""
    with zipfile.ZipFile(archive) as package:
        contents = {}
        for name in (LAUNCHER, BOOT):
            member = PROGRAMS[name]
            matches = [item for item in package.infolist() if item.filename.casefold() == member.casefold()]
            require(len(matches) == 1 and matches[0].filename == member
                    and 0 < matches[0].file_size < 32*1024**2, "Missing or ambiguous previous launcher")
            contents[name] = package.read(matches[0])
        return contents


def sign_release(source, output, tools, reuse=None, *, previous=None):
    """Keep source bytes intact. Install only three fully verified copies."""
    output.mkdir(parents=True, exist_ok=True)
    require(not output.is_symlink() and not any(output.iterdir()), "Use an empty output directory")
    require(source.resolve() != output.resolve(), "Source and output must differ")
    require(not (reuse and previous), "Select only one previous release source")
    # The RFC 3161 timestamp changes the file hash on every signature.
    # Preserve an exact previously verified file whenever its code and all
    # resources are identical. No executable is run from the input ZIP.
    cached = released_launchers(previous) if previous else {}
    with tempfile.TemporaryDirectory(dir=output.parent) as work:
        work = Path(work)
        pending = []
        for name in PROGRAMS:
            src, target = source/name, work/name
            require(src.is_file() and not src.is_symlink(), f"Expected regular input {name}")
            clean = unsigned_bytes(name, src.read_bytes())
            candidate = cached.get(name)
            if name == LAUNCHER and reuse:
                candidate = reuse.read_bytes()
            if candidate is not None:
                try:
                    check_payload(clean, candidate)
                except ValueError:
                    if reuse:
                        raise
                    # This version actually changed. Sign only the current build.
                    candidate = None
            if candidate is None:
                target.write_bytes(clean)
                pending.append(target)
            else:
                target.write_bytes(candidate)
                # Fail closed on an invalid, revoked or foreign signature,
                # before requesting a signing operation from Azure.
                verify(target, tools)
            del clean
        sign(pending, tools)
        report = {}
        for name in PROGRAMS:
            target = work/name
            check_payload(unsigned_bytes(name, (source/name).read_bytes()), target.read_bytes())
            report[name] = verify(target, tools)
        for name in PROGRAMS:
            (work/name).replace(output/name)
        return report


def verify_archive(archive, tools):
    """Inspect the actual distributed ZIP without extracting any arbitrary member path."""
    with zipfile.ZipFile(archive) as package, tempfile.TemporaryDirectory() as work:
        programs = [entry.filename for entry in package.infolist() if entry.filename.lower().endswith(".exe")]
        require(len(programs) == len(set(programs)) and set(PROGRAMS.values()) <= set(programs)
                and set(programs) <= set(PROGRAMS.values()) | REDISTS, "Unexpected Windows executable list")
        report = {}
        for name, member in PROGRAMS.items():
            file = Path(work)/name
            require(0 < package.getinfo(member).file_size < 512*1024**2, "Unexpected executable size")
            with package.open(member) as stream, file.open("xb") as target:
                shutil.copyfileobj(stream, target, 1 << 20)
            report[name] = verify(file, tools)
        return report


def latest_signed_release(folder):
    versions = {}
    for path in folder.glob("PromptKnight-*-Windows-x86_64.zip"):
        match = re.fullmatch(r"PromptKnight-([0-9]+\.[0-9]+\.[0-9]+)-Windows-x86_64\.zip", path.name)
        if match and path.is_file() and not path.is_symlink():
            version = tuple(map(int, match[1].split(".")))
            if version >= (0, 8, 6):
                versions[version] = path
    return versions[max(versions)] if versions else None


def main():
    os.umask(0o077)
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--tools", type=Path, required=True)
    modes = cli.add_subparsers(dest="action", required=True)
    build = modes.add_parser("sign")
    build.add_argument("source", type=Path)
    build.add_argument("output", type=Path)
    prev = build.add_mutually_exclusive_group()
    prev.add_argument("--reuse-launcher", type=Path, help="Verified signed copy of this same launcher")
    prev.add_argument("--previous-release", type=Path, help="Reuse identical signed launchers from a prior ZIP")
    modes.add_parser("verify").add_argument("archive", type=Path)
    args = cli.parse_args()
    tools = args.tools.resolve(strict=True)
    if args.action == "sign":
        previous = args.previous_release
        if not previous and not args.reuse_launcher:
            previous = latest_signed_release(Path(__file__).resolve().parents[2]/"Saved/QA/Ops/archives")
        report = sign_release(args.source, args.output, tools, args.reuse_launcher, previous=previous)
    else:
        report = verify_archive(args.archive, tools)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
