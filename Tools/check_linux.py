"""Verify a cooked Linux Shipping build, then test the extracted player archive."""

import argparse
import build_update
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import subprocess
import tarfile
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
STAGE = ROOT / 'Saved/StagedBuilds/Linux'
CONTENT = Path('PromptsNight/Content')
PAKS = CONTENT / 'Paks'
GAME = Path('PromptsNight/Binaries/Linux/PromptsNight-Linux-Shipping')
CA_BUNDLE = 'Engine/Content/Certificates/ThirdParty/cacert.pem'
APP = 'PromptKnight'


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def check_member(name):
    """Reject private material both inside game containers and in loose files."""
    path = Path(name.lower())
    forbidden = {'saved', 'locker', 'source', 'server', 'intermediate', 'forge', 'tools',
                 'deriveddatacache', 'private', '.git', '.aws', '..'}
    extensions = {'.py', '.pyc', '.cpp', '.cs', '.h', '.mm', '.key', '.p8', '.p12',
                  '.pfx', '.db', '.sqlite', '.session', '.debug', '.sym', '.pdb', '.log'}
    require(not path.is_absolute() and not forbidden.intersection(path.parts)
            and not path.name.startswith('.env') and path.suffix not in extensions
            and (path.suffix != '.pem' or name == CA_BUNDLE), f'Unexpected game file: {name}')
    if path.parts[:2] == ('promptsnight', 'content'):
        allowed = {'.uasset', '.ubulk', '.uexp', '.ushaderbytecode', '.stinfo', '.ttf',
                   '.pnf', '.pnh', '.pni', '.pnm', '.pns', '.pnt', '.pnv', '.pnw',
                   '.png', '.bmp', '.tiff'}
        require(path.suffix in allowed or name == 'PromptsNight/Content/Credits/Type.txt',
                f'Unexpected game file: {name}')


def version_in(config):
    text = config.read_text(encoding='utf-8-sig')
    match = re.search(r'^ProjectVersion=(\d+\.\d+\.\d+)$', text, re.MULTILINE)
    require(match, f'Missing ProjectVersion in {config}')
    return match.group(1)


def check_assets(unreal_pak, version):
    # Use actual container listings. A manifest alone cannot prove files were packed.
    expected = {'pak': {CA_BUNDLE}, 'utoc': {'Engine/Content/Maps/Entry.umap'}}
    for library in ('Global', 'PromptsNight'):
        for model in ('SM5', 'SM6'):
            name = f'ShaderArchive-{library}-SF_VULKAN_{model}-VULKAN_{model}.ushaderbytecode'
            expected['utoc'].add(str(CONTENT / name))
    for path in (ROOT / 'Content').rglob('*'):
        if not path.is_file() or path.name.startswith('.'):
            continue
        item = path.relative_to(ROOT / 'Content')
        if path.suffix == '.uasset':
            expected['utoc'].add(str(CONTENT / item))
        elif item.parts[0] in ('Ink', 'Type', 'Wardrobe', 'Archipelago'):
            expected['pak'].add(str(CONTENT / item))
    for kind, required in expected.items():
        data = subprocess.run(
            [unreal_pak, STAGE / PAKS / f'PromptsNight-Linux.{kind}', '-List',
             '-unattended', '-NoCore', '-NoSound', '-NoSplash', '-stdout'],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=120)
        listing = {name.removeprefix('../../../')
                   for name in re.findall(r'"([^"\n]+)" offset:', data.stdout)}
        for name in listing:
            check_member(name)
        missing = required - listing
        require(not missing, f'{kind} missing {len(missing)} assets: {sorted(missing)[:8]}')
    config = 'PromptsNight/Config/DefaultGame.ini'
    with tempfile.TemporaryDirectory() as extracted:
        # UE 5.9's ExtractFilesFromPak first tests the normal path, then joins
        # its directory and filename with a literal backslash even on Linux.
        source = STAGE / PAKS / 'PromptsNight-Linux.pak'
        alias = Path(extracted) / 'in/game.pak'
        alias.parent.mkdir()
        alias.symlink_to(source)
        (Path(extracted) / r'in\game.pak').symlink_to(source)
        subprocess.run([unreal_pak, alias, '-Extract', extracted,
                        '-Filter=' + config, '-unattended', '-NoCore', '-NoSound', '-NoSplash'],
                       check=True, stdout=subprocess.DEVNULL, timeout=120)
        require(version_in(Path(extracted) / config) == version, 'Wrong version in cooked game')
    return {kind: len(files) for kind, files in expected.items()}


def archive_files():
    # Start from UAT's runtime manifest. Never walk an entire workspace or stage.
    manifest = STAGE / 'Manifest_NonUFSFiles_Linux.txt'
    files = {}
    for line in manifest.read_text(encoding='utf-8-sig').splitlines():
        name = line.split('\t', 1)[0]
        if name in ('UECommandLine.txt', 'PromptsNight.sh'):
            continue
        check_member(name)
        path = Path(name)
        require(path.parts[0] in ('Engine', 'PromptsNight') or name == 'NOTICES.txt',
                f'Unexpected stage root: {name}')
        files[path] = STAGE / path
    require(GAME in files, 'Expected the Linux Shipping executable in the stage manifest')
    with files[GAME].open('rb') as data:
        header = data.read(20)
        require(header[:6] == b'\x7fELF\x02\x01' and header[18:20] == b'\x3e\x00',
                'Expected a 64-bit x86 Linux ELF executable')
    for name in ('global.ucas', 'global.utoc', 'PromptsNight-Linux.pak',
                 'PromptsNight-Linux.utoc', 'PromptsNight-Linux.ucas'):
        path = PAKS / name
        files[path] = STAGE / path
        require(files[path].stat().st_size > 0, f'Empty {path}')
    loose = ['Splash/Splash.bmp', 'Credits/Type.txt']
    loose += [f'Pointers/{cursor}{suffix}' for cursor in ('Arrow', 'Press', 'Ready')
              for suffix in ('.png', '@2x.png', '.tiff')]
    for name in loose:
        path = CONTENT / name
        require(path in files and files[path].read_bytes() == (ROOT / 'Content' / name).read_bytes(),
                f'Staged copy missing or out of date: {path}')
    for path, source in files.items():
        require(source.is_file() and source.resolve().is_relative_to(STAGE.resolve()),
                f'Missing or external file: {path}')
    for name in ('PromptKnight.sh', 'README.txt'):
        files[Path(name)] = ROOT / 'Build/Linux' / name
    return files


def pack(archive, files):
    with tarfile.open(archive, 'x:gz', compresslevel=3) as output:
        for name, path in sorted(files.items()):
            info = tarfile.TarInfo(str(Path(APP) / name))
            info.size = path.stat().st_size
            info.mode = 0o755 if name in (GAME, Path("PromptKnightUpdate")) or name.suffix == '.sh' else 0o644
            with path.open('rb') as source:
                output.addfile(info, source)


def check_locker(data):
    registry = (ROOT / 'Content/Wardrobe/Samples.pnt').read_text().splitlines()
    expected = ['sol', 'sumi', 'dash', 'kiko', 'kite']
    expected += [line.split('\t')[0] for line in registry if line.strip()]
    require([slot['skin'] for slot in data['skins']] == expected, 'Incomplete trial roster')
    require(data['assigned'] in expected and not data['assigned'].endswith('_meshy')
            and data['selected'] == data['assigned'] and data['games'] == 0
            and all(slot['state'] == 0 and slot['wins'] == 0 for slot in data['skins']),
            'Unexpected initial locker state')
    return len(expected)


def run_player(archive, scratch, null_rhi, software_vulkan):
    # Exercise the exact bytes the player will receive, including spaces in the path.
    install = scratch / 'Extracted game'
    install.mkdir()
    subprocess.run(['tar', '-xzf', archive, '-C', install], check=True)
    user = scratch / 'profile'
    user.mkdir()
    env = dict(os.environ, HOME=str(user), XDG_CONFIG_HOME=str(user / '.config'),
               XDG_CACHE_HOME=str(user / '.cache'), XDG_DATA_HOME=str(user / '.local/share'))
    profile = 'release' + secrets.token_hex(6)
    args = [install / APP / 'PromptKnight.sh', '-RenderOffscreen', '-windowed', '-NoSound',
            '-NoFocus', '-NoSplash', '-NoCrashReports', '-unattended', '-ResX=960', '-ResY=540',
            '-NightProfile=' + profile, '-UserDir=' + str(user)]
    if null_rhi:
        args.append('-NullRHI')
    if software_vulkan:
        driver = str(software_vulkan.resolve(strict=True))
        env.update(VK_DRIVER_FILES=driver, VK_ICD_FILENAMES=driver, LP_NUM_THREADS='4')
        args += ['-vulkan', '-sm5', '-AllowCPUDevices']
    logdir = ROOT / 'Saved/Tests/Linux'
    logdir.mkdir(parents=True, exist_ok=True)
    ack = None if null_rhi else build_update.expect_lobby(
        install / APP, version_in(ROOT / 'Config/DefaultGame.ini'), env, args)
    started = time.monotonic()
    with tempfile.NamedTemporaryFile(dir=logdir, suffix='.log', delete=False) as log:
        print(f'Checking player launch, log in {log.name}', flush=True)
        process = subprocess.Popen(args, env=env, cwd=user, stdout=log, stderr=log)
        try:
            loaded = set()
            arrived = None
            lobby = None
            while time.monotonic() - started < 240:
                require(process.poll() is None, f'Shipping exited early, see {log.name}')
                for fd in Path(f'/proc/{process.pid}/fd').iterdir():
                    try:
                        path = fd.readlink()
                    except FileNotFoundError:
                        continue
                    if path.parent == install / APP / PAKS and path.name.startswith('PromptsNight-Linux.'):
                        loaded.add(path.name)
                if arrived is None:
                    locker = next(user.rglob(profile + '.json'), None)
                    if locker:
                        trials = check_locker(json.loads(locker.read_text(encoding='utf-8-sig')))
                        arrived = time.monotonic()
                if arrived is not None and lobby is None and ack and ack():
                    lobby = time.monotonic()
                if arrived is not None and (null_rhi or lobby is not None) and time.monotonic() - arrived >= 10:
                    require(loaded, 'Could not confirm mounted game containers')
                    require((user / '.cache').is_dir(), 'Launcher did not prepare the fresh driver cache directory')
                    return dict(trial_count=trials, loaded=sorted(loaded), update_receipt=lobby is not None,
                                lobby_seconds=round(lobby - started, 2) if lobby else None,
                                locker_seconds=round(arrived - started, 2),
                                ran_seconds=round(time.monotonic() - started, 2))
                time.sleep(.4)
            raise TimeoutError(f'No confirmed lobby and locker, see {log.name}')
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    renderer = parser.add_mutually_exclusive_group()
    renderer.add_argument('--null-rhi', action='store_true',
                          help='Test startup without rendering. Never creates a release.')
    renderer.add_argument('--software-vulkan', type=Path, metavar='ICD_JSON',
                          help='Render the launch test using a Mesa lavapipe ICD manifest.')
    args = parser.parse_args()
    version = version_in(ROOT / 'Config/DefaultGame.ini')
    out = ROOT / 'Builds'
    out.mkdir(exist_ok=True)
    filename = f'{APP}-{version}-Linux-x86_64.tar.gz'
    if not args.null_rhi:
        for suffix in ('', '.sha256', '.json'):
            require(not (out / (filename + suffix)).exists(), f'Existing release: {filename + suffix}')
    files = archive_files()
    assets = check_assets(Path(os.environ['UE_ROOT']) / 'Engine/Binaries/Linux/UnrealPak', version)
    print(f'Checked game assets {assets}', flush=True)
    with tempfile.TemporaryDirectory(dir=out) as work:
        scratch = Path(work)
        archive = scratch / filename
        helper = Path('PromptKnightUpdate')
        build_update.build('linux',scratch/helper)
        files[helper] = scratch/helper
        pack(archive, files)
        report = run_player(archive, scratch, args.null_rhi, args.software_vulkan)
        if args.null_rhi:
            print('Passed startup without rendering', report)
            return
        with archive.open('rb') as data:
            digest = hashlib.file_digest(data, 'sha256').hexdigest()
        report.update(version=version, platform='Linux x86_64', build='Shipping',
                      renderer='Software Vulkan SM5' if args.software_vulkan else 'Default Vulkan',
                      archive=filename, bytes=archive.stat().st_size, sha256=digest, assets=assets)
        (scratch / (filename + '.sha256')).write_text(f'{digest}  {filename}\n')
        (scratch / (filename + '.json')).write_text(json.dumps(report, indent=2) + '\n')
        for suffix in ('.json', '.sha256', ''):
            os.link(scratch / (filename + suffix), out / (filename + suffix))
        print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
