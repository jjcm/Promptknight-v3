"""Play the identical, private synthetic packages on the Mac and Linux releases.

Mac captures use a fresh guest profile and verify the synthetic study's
native reports. Transfer just the test inputs (this script, manifest
and one verified PNS file per subject) to the isolated Linux test.
The Linux launcher limits the game to CPU Vulkan with no network access.
"""
from argparse import ArgumentParser
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

# Existing FNightDrive and NightTravelLab profiles, weapon, phase, number
# of frames, initial heading, sweep, pitch, zoom. No filming or new poses.
SHOTS = {
    'pistol':  (0, 0, 1.95, 42, -56, 36,  9, .84),
    'smg':     (0, 1, 4.10, 38,  62, 33,  5, .82),
    'rifle':   (0, 2, 5.50, 60, -65, 71, 10, .83),
    'shotgun': (2, 3, 2.15, 44, 105, 36,  8, .82),
    'sniper':  (5, 4, 8.15, 52, 160, 75,  5, .89),
    'hammer': (13, 0, 2.05, 45, -58,-56, 12, .61),
    'slide':  (20, 2, 0.05, 69, -29,-70,  9, .78),
    'mantle': (23, 0, 0.10, 63, -95, 12,  4, .65),
}
RATE = 30
WIDTH, HEIGHT = 960, 540


def file_hash(p):
    with p.open('rb') as f:
        return sha256(f.read()).hexdigest()


def check(path, fresh=False):
    if fresh:
        path.mkdir(mode=0o700, exist_ok=False)
    st = path.stat()
    if (path.is_symlink() or not path.is_dir() or st.st_uid != os.getuid() or st.st_mode & 0o077):
        raise ValueError("Expected a private folder")
    return path


def prepare(root, roles, dest):
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from actor_reel import ready, study
    inputs = check(dest, True)
    cast = {}
    for role in roles:
        run, key, path, digest = ready(study.private(root.resolve(strict=True)), role)
        name = role.partition('+')[0]
        if name in cast:
            raise ValueError("Select one take per synthetic actor")
        target = inputs / (key+'.pns')
        shutil.copyfile(path, target)
        if file_hash(target) != digest:
            raise ValueError("Package changed")
        cast[name] = dict(key=key, sha=digest)
    (inputs/'cast.json').write_text(json.dumps(cast, indent=2)+'\n')


def render(inputs, out, exe, platform, selected):
    from PIL import Image
    cast = json.loads((inputs/'cast.json').read_bytes())
    if not 1 <= len(cast) <= 15:
        raise ValueError("Test one to fifteen synthetic packages")
    guest = check(out / 'guest', True)
    local = guest/'Saved/Skins'
    local.mkdir(mode=0o700, parents=True)
    keys = []
    for name, item in cast.items():
        key = item['key']
        if not re.fullmatch('[a-z]{1,36}', name) or not re.fullmatch('p[0-9a-f]{32}', key) or key in keys:
            raise ValueError("Invalid package identity")
        source = inputs/(key+'.pns')
        if source.is_symlink() or not 1 < source.stat().st_size <= (44 << 20):
            raise ValueError("Invalid skin file")
        target = local/source.name
        shutil.copyfile(source,target)
        if file_hash(target) != item['sha']:
            raise ValueError("Private study copy changed")
        keys.append(key)
    output = check(out/'pictures',True)
    log = out / 'runtime.log'
    proof = dict(platform=platform, w=WIDTH, h=HEIGHT, fps=RATE, names=list(cast),
                 program=file_hash(Path(__file__)), cast=file_hash(inputs/'cast.json'), checked={})
    for shot in selected:
        task, gun, start, frames, yaw, sweep, pitch, zoom = SHOTS[shot]
        cmd = [exe, '-RenderOffscreen','-NoSound','-NoFocus','-NoSplash','-NoScreenMessages',
               '-NoCrashReports','-unattended','-windowed','-NoVSync','-NoSaveConfig','-NoUserSettings',
               f'-UserDir={guest}/',f'-ResX={WIDTH}',f'-ResY={HEIGHT}','-NightReview','-NightSandbox',
               '-NightOut='+shot,'-NightCast='+'+'.join(keys),'-NightShot=drive',f'-NightGun={gun}',
               f'-NightScenario={task}',f'-NightFrames={frames}',f'-NightHz={RATE}','-NightWarmup=18',
               f'-NightPhase={start}',f'-NightAngle={yaw}',f'-NightSweep={sweep}',f'-NightPitch={pitch}',
               f'-NightZoom={zoom}']
        if shot == 'mantle':
            # Follow the actor through the entire rise. A lens fixed at
            # the lip can cut off a short dog's approach to the same wall.
            cmd += ['-NightShelf','-NightFocus=head']
        if platform == "Linux":
            cmd += ['-vulkan','-sm5','-AllowCPUDevices']
        with log.open('ab') as stream:
            subprocess.run(cmd,cwd=guest,stdout=stream,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL,
                           timeout=1200,check=True)
        folder = guest/'Saved/Review'/shot
        fingerprints = set()
        for name, item in cast.items():
            key = item['key']
            for i in range(frames):
                f = folder / f'{key}_drive_{i:05d}.png'
                digest = file_hash(f)
                if digest in fingerprints:
                    raise ValueError("Repeated frame or wrong skin")
                fingerprints.add(digest)
                with Image.open(f) as frame:
                    frame.load()
                    if frame.format!='PNG' or frame.size!=(WIDTH,HEIGHT):
                        raise ValueError("Wrong render target")
                    if max(hi-lo for lo,hi in frame.convert('RGB').getextrema()) < 78:
                        raise ValueError("Empty stage")
                f.rename(output/f'{name}_{shot}_{i:03d}.png')
        proof['checked'][shot] = len(fingerprints)
        (output/'check.json').write_text(json.dumps(proof,indent=2)+'\n')
        print(platform,shot,'checked',len(fingerprints),flush=True)


if __name__ == '__main__':
    os.umask(0o077)
    p=ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest='action',required=True)
    src=sub.add_parser('stage')
    src.add_argument('study',type=Path)
    src.add_argument('out',type=Path)
    src.add_argument('actors',nargs='+')
    mac=sub.add_parser('mac')
    mac.add_argument('inputs',type=Path)
    mac.add_argument('out',type=Path)
    selection = mac.add_mutually_exclusive_group()
    selection.add_argument('--developer-id',action='store_true',help='Exercise the notarized release')
    selection.add_argument('--candidate',action='store_true',help='Use the local Shipping build before distribution signing')
    mac.add_argument('--shots',nargs='+',choices=SHOTS,default=list(SHOTS))
    linux=sub.add_parser('linux')
    linux.add_argument('--shots',nargs='+',choices=SHOTS,default=list(SHOTS))
    for target in (mac,linux):
        target.add_argument('--width', type=int, choices=(960,1024,1280,1600,1920), default=WIDTH)
    args=p.parse_args()
    if args.action in ('mac','linux'):
        WIDTH,HEIGHT=args.width,args.width*9//16
    if args.action=='stage':
        prepare(args.study,args.actors,args.out)
    elif args.action=='mac':
        folder=Path(__file__).resolve().parents[2]/'Builds'
        if args.candidate:
            folder=folder.parent/'Saved/Tests/Candidates'
            subprocess.run(['codesign','--verify','--strict','--deep',folder/'PromptKnight.app'],check=True)
        elif args.developer_id:
            folder=folder/'DeveloperID'
            subprocess.run(['codesign','--verify','--strict','--deep',folder/'PromptKnight.app'],check=True)
            subprocess.run(['xcrun','stapler','validate',folder/'PromptKnight.app'],check=True)
        game=folder/'PromptKnight.app/Contents/MacOS/PromptsNight-Mac-Shipping'
        render(check(args.inputs),check(args.out.absolute(),True),game,'Mac',args.shots)
    else:
        if Path.cwd()!=Path('/qa') or os.environ.get("VK_DRIVER_FILES")!='/usr/share/vulkan/icd.d/lvp_icd.json':
            p.error("Use actor_linux.sh for the isolated Vulkan test")
        render(check(Path('/inputs')),check(Path('/qa')),Path('/release/PromptKnight.sh'),'Linux',args.shots)
